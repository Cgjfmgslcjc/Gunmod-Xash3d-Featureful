/*
 * Xash3D Android hardware video recorder.
 * Captures the renderer's pre-touch-control frame through a shared EGL context
 * and encodes H.264 into MP4 using Android MediaCodec/MediaMuxer.
 */
#include "common.h"
#include "client.h"
#include "input.h"

#include <android/api-level.h>
#include <android/native_window.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaFormat.h>
#include <media/NdkMediaMuxer.h>

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#ifndef EGL_RECORDABLE_ANDROID
#define EGL_RECORDABLE_ANDROID 0x3142
#endif

typedef EGLBoolean (EGLAPIENTRYP PFN_XASH_EGL_PRESENTATION_TIME)(EGLDisplay, EGLSurface, EGLnsecsANDROID);

static qboolean s_requested;
static qboolean s_active;
static char s_requestedName[128];
static AMediaCodec *s_videoCodec;
static AMediaMuxer *s_muxer;
static ANativeWindow *s_inputWindow;
static EGLDisplay s_display = EGL_NO_DISPLAY;
static EGLContext s_encoderContext = EGL_NO_CONTEXT;
static EGLSurface s_encoderSurface = EGL_NO_SURFACE;
static PFN_XASH_EGL_PRESENTATION_TIME s_presentationTime;
static GLuint s_program;
static GLint s_positionLocation = -1;
static GLint s_texcoordLocation = -1;
static GLint s_samplerLocation = -1;
static int s_outputFd = -1;
static int s_width;
static int s_height;
static int s_videoTrack = -1;
static qboolean s_muxerStarted;
static int64_t s_startTimeNs;
static char s_outputPath[512];

static int64_t Recorder_MonotonicNs(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

static GLuint Recorder_CompileShader(GLenum type, const char *source)
{
    GLuint shader = glCreateShader(type);
    GLint compiled = GL_FALSE;
    glShaderSource(shader, 1, &source, NULL);
    glCompileShader(shader);
    glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (!compiled)
    {
        char log[1024] = {};
        glGetShaderInfoLog(shader, sizeof(log), NULL, log);
        Con_Printf("Recorder: shader compilation failed: %s\n", log);
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

static qboolean Recorder_CreateBlitProgram(void)
{
    static const char *vertexSource =
        "attribute vec2 aPosition;\n"
        "attribute vec2 aTexCoord;\n"
        "varying vec2 vTexCoord;\n"
        "void main() { gl_Position = vec4(aPosition, 0.0, 1.0); vTexCoord = aTexCoord; }\n";
    static const char *fragmentSource =
        "precision mediump float;\n"
        "varying vec2 vTexCoord;\n"
        "uniform sampler2D uTexture;\n"
        "void main() { gl_FragColor = texture2D(uTexture, vTexCoord); }\n";
    GLuint vertex = Recorder_CompileShader(GL_VERTEX_SHADER, vertexSource);
    GLuint fragment = Recorder_CompileShader(GL_FRAGMENT_SHADER, fragmentSource);
    if (!vertex || !fragment)
    {
        if (vertex) glDeleteShader(vertex);
        if (fragment) glDeleteShader(fragment);
        return false;
    }

    s_program = glCreateProgram();
    glAttachShader(s_program, vertex);
    glAttachShader(s_program, fragment);
    glBindAttribLocation(s_program, 0, "aPosition");
    glBindAttribLocation(s_program, 1, "aTexCoord");
    glLinkProgram(s_program);
    glDeleteShader(vertex);
    glDeleteShader(fragment);

    GLint linked = GL_FALSE;
    glGetProgramiv(s_program, GL_LINK_STATUS, &linked);
    if (!linked)
    {
        char log[1024] = {};
        glGetProgramInfoLog(s_program, sizeof(log), NULL, log);
        Con_Printf("Recorder: shader link failed: %s\n", log);
        glDeleteProgram(s_program);
        s_program = 0;
        return false;
    }

    s_positionLocation = glGetAttribLocation(s_program, "aPosition");
    s_texcoordLocation = glGetAttribLocation(s_program, "aTexCoord");
    s_samplerLocation = glGetUniformLocation(s_program, "uTexture");
    return s_positionLocation >= 0 && s_texcoordLocation >= 0 && s_samplerLocation >= 0;
}

static qboolean Recorder_CreateOutputPath(const char *requestedName)
{
    const char *directory = "/storage/emulated/0/xash/recordings";
    if (mkdir("/storage/emulated/0/xash", 0775) != 0 && errno != EEXIST)
        return false;
    if (mkdir(directory, 0775) != 0 && errno != EEXIST)
        return false;

    char base[128] = {};
    if (requestedName && requestedName[0])
    {
        size_t out = 0;
        for (size_t i = 0; requestedName[i] && out < sizeof(base) - 1; ++i)
        {
            unsigned char c = (unsigned char)requestedName[i];
            base[out++] = ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                (c >= '0' && c <= '9') || c == '_' || c == '-') ? (char)c : '_';
        }
    }
    else
    {
        time_t now = time(NULL);
        struct tm tmNow;
        localtime_r(&now, &tmNow);
        strftime(base, sizeof(base), "xash_%Y%m%d_%H%M%S", &tmNow);
    }
    if (!base[0])
        strcpy(base, "xash_recording");

    for (unsigned int suffix = 0; suffix < 10000; ++suffix)
    {
        char name[160];
        if (suffix == 0)
            snprintf(name, sizeof(name), "%s.mp4", base);
        else
            snprintf(name, sizeof(name), "%.120s_%u.mp4", base, suffix);
        snprintf(s_outputPath, sizeof(s_outputPath), "%s/%s", directory, name);
        s_outputFd = open(s_outputPath, O_CREAT | O_EXCL | O_WRONLY, 0664);
        if (s_outputFd >= 0)
            return true;
        if (errno != EEXIST)
            break;
    }
    return false;
}

static void Recorder_DrainVideo(qboolean waitForEos, qboolean *sawEos)
{
    if (!s_videoCodec)
        return;

    for (int attempt = 0; attempt < 32; ++attempt)
    {
        AMediaCodecBufferInfo info;
        ssize_t index = AMediaCodec_dequeueOutputBuffer(s_videoCodec, &info,
            waitForEos ? 10000 : 0);
        if (index == AMEDIACODEC_INFO_TRY_AGAIN_LATER)
            break;

        if (index == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED)
        {
            AMediaFormat *format = AMediaCodec_getOutputFormat(s_videoCodec);
            if (!format)
                continue;
            s_videoTrack = AMediaMuxer_addTrack(s_muxer, format);
            AMediaFormat_delete(format);
            if (s_videoTrack < 0)
            {
                Con_Printf("Recorder: failed to add H.264 track to MP4 muxer.\n");
                continue;
            }
            if (AMediaMuxer_start(s_muxer) != AMEDIA_OK)
            {
                Con_Printf("Recorder: failed to start MP4 muxer.\n");
                continue;
            }
            s_muxerStarted = true;
            Con_Printf("Recorder: MP4 muxer started.\n");
            continue;
        }

        if (index == AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED)
            continue;
        if (index < 0)
            break;

        size_t capacity = 0;
        uint8_t *buffer = AMediaCodec_getOutputBuffer(s_videoCodec, (size_t)index, &capacity);
        if (buffer && info.size > 0 && s_muxerStarted &&
            !(info.flags & AMEDIACODEC_BUFFER_FLAG_CODEC_CONFIG))
        {
            if (AMediaMuxer_writeSampleData(s_muxer, (size_t)s_videoTrack, buffer, &info) != AMEDIA_OK)
                Con_Printf("Recorder: failed to write an encoded video sample.\n");
        }
        if (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM)
        {
            if (sawEos)
                *sawEos = true;
        }
        AMediaCodec_releaseOutputBuffer(s_videoCodec, (size_t)index, false);
        if (sawEos && *sawEos)
            break;
    }
}

static qboolean Recorder_CreateEncoder(int width, int height, const char *name)
{
    if (android_get_device_api_level() < 26)
    {
        Con_Printf("Recorder: Android 8.0 / API 26 or newer is required.\n");
        return false;
    }

    s_width = width & ~1;
    s_height = height & ~1;
    if (s_width < 2 || s_height < 2)
        return false;

    if (!Recorder_CreateOutputPath(name))
    {
        Con_Printf("Recorder: cannot create output file (errno %d).\n", errno);
        return false;
    }

    s_muxer = AMediaMuxer_new(s_outputFd, AMEDIAMUXER_OUTPUT_FORMAT_MPEG_4);
    s_videoCodec = AMediaCodec_createEncoderByType("video/avc");
    if (!s_muxer || !s_videoCodec)
    {
        Con_Printf("Recorder: MediaCodec or MediaMuxer creation failed.\n");
        return false;
    }

    AMediaFormat *format = AMediaFormat_new();
    AMediaFormat_setString(format, AMEDIAFORMAT_KEY_MIME, "video/avc");
    AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_WIDTH, s_width);
    AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_HEIGHT, s_height);
    AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_BIT_RATE, s_width * s_height * 5);
    AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_FRAME_RATE, 30);
    AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_I_FRAME_INTERVAL, 1);
    AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_COLOR_FORMAT, AMEDIACODEC_COLOR_FORMAT_SURFACE);

    media_status_t status = AMediaCodec_configure(s_videoCodec, format, NULL, NULL,
        AMEDIACODEC_CONFIGURE_FLAG_ENCODE);
    AMediaFormat_delete(format);
    if (status != AMEDIA_OK ||
        AMediaCodec_createInputSurface(s_videoCodec, &s_inputWindow) != AMEDIA_OK ||
        !s_inputWindow ||
        AMediaCodec_start(s_videoCodec) != AMEDIA_OK)
    {
        Con_Printf("Recorder: failed to configure H.264 encoder.\n");
        return false;
    }

    s_display = eglGetCurrentDisplay();
    EGLContext mainContext = eglGetCurrentContext();
    EGLSurface mainSurface = eglGetCurrentSurface(EGL_DRAW);
    if (s_display == EGL_NO_DISPLAY || mainContext == EGL_NO_CONTEXT || mainSurface == EGL_NO_SURFACE)
    {
        Con_Printf("Recorder: current EGL context is unavailable.\n");
        return false;
    }

    const EGLint configAttributes[] = {
        EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
        EGL_RECORDABLE_ANDROID, 1,
        EGL_NONE
    };
    EGLConfig config = NULL;
    EGLint configCount = 0;
    if (!eglChooseConfig(s_display, configAttributes, &config, 1, &configCount) || configCount < 1)
    {
        Con_Printf("Recorder: no recordable EGL configuration is available.\n");
        return false;
    }

    const EGLint contextAttributes[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
    s_encoderContext = eglCreateContext(s_display, config, mainContext, contextAttributes);
    s_encoderSurface = eglCreateWindowSurface(s_display, config, s_inputWindow, NULL);
    if (s_encoderContext == EGL_NO_CONTEXT || s_encoderSurface == EGL_NO_SURFACE)
    {
        Con_Printf("Recorder: failed to create the encoder EGL surface/context (0x%x).\n", eglGetError());
        return false;
    }

    if (!eglMakeCurrent(s_display, s_encoderSurface, s_encoderSurface, s_encoderContext))
    {
        Con_Printf("Recorder: failed to bind the encoder EGL context (0x%x).\n", eglGetError());
        return false;
    }
    qboolean shaderOk = Recorder_CreateBlitProgram();
    eglMakeCurrent(s_display, mainSurface, mainSurface, mainContext);
    if (!shaderOk)
        return false;

    s_presentationTime = (PFN_XASH_EGL_PRESENTATION_TIME)eglGetProcAddress("eglPresentationTimeANDROID");
    s_videoTrack = -1;
    s_muxerStarted = false;
    s_startTimeNs = Recorder_MonotonicNs();
    s_active = true;
    Con_Printf("Recorder: started %dx%d H.264 capture: %s\n", s_width, s_height, s_outputPath);
    return true;
}

static void Recorder_DestroyEncoder(void)
{
    if (s_videoCodec)
    {
        AMediaCodec_signalEndOfInputStream(s_videoCodec);
        qboolean sawEos = false;
        for (int i = 0; i < 200 && !sawEos; ++i)
            Recorder_DrainVideo(true, &sawEos);
    }

    if (s_muxer)
    {
        if (s_muxerStarted)
            AMediaMuxer_stop(s_muxer);
        AMediaMuxer_delete(s_muxer);
        s_muxer = NULL;
    }
    if (s_videoCodec)
    {
        AMediaCodec_stop(s_videoCodec);
        AMediaCodec_delete(s_videoCodec);
        s_videoCodec = NULL;
    }

    EGLContext mainContext = eglGetCurrentContext();
    EGLSurface mainSurface = eglGetCurrentSurface(EGL_DRAW);
    if (s_display != EGL_NO_DISPLAY)
    {
        if (s_encoderSurface != EGL_NO_SURFACE)
        {
            if (mainContext != EGL_NO_CONTEXT && mainSurface != EGL_NO_SURFACE)
                eglMakeCurrent(s_display, mainSurface, mainSurface, mainContext);
            eglDestroySurface(s_display, s_encoderSurface);
            s_encoderSurface = EGL_NO_SURFACE;
        }
        if (s_encoderContext != EGL_NO_CONTEXT)
        {
            eglDestroyContext(s_display, s_encoderContext);
            s_encoderContext = EGL_NO_CONTEXT;
        }
    }
    if (s_inputWindow)
    {
        ANativeWindow_release(s_inputWindow);
        s_inputWindow = NULL;
    }
    if (s_outputFd >= 0)
    {
        close(s_outputFd);
        s_outputFd = -1;
    }

    s_program = 0;
    s_active = false;
    s_requested = false;
    s_muxerStarted = false;
    s_videoTrack = -1;
    s_display = EGL_NO_DISPLAY;
}

static void Recorder_Start_f(void)
{
    if (s_requested || s_active)
    {
        Con_Printf("Recorder: recording is already active or pending.\n");
        return;
    }
    s_requestedName[0] = '\0';
    if (Cmd_Argc() > 1 && Cmd_Argv(1))
        snprintf(s_requestedName, sizeof(s_requestedName), "%s", Cmd_Argv(1));
    s_requested = true;
    Con_Printf("Recorder: waiting for the next rendered frame to initialize H.264 encoding.\n");
}

static void Recorder_Stop_f(void)
{
    if (!s_requested && !s_active)
    {
        Con_Printf("Recorder: idle.\n");
        return;
    }
    if (s_active)
        Recorder_DestroyEncoder();
    else
        s_requested = false;
    Con_Printf("Recorder: stopped.\n");
}

static void Recorder_Status_f(void)
{
    if (s_active)
        Con_Printf("Recorder: recording %dx%d, %.1f seconds, %s\n",
            s_width, s_height, (Recorder_MonotonicNs() - s_startTimeNs) / 1000000000.0,
            s_outputPath);
    else if (s_requested)
        Con_Printf("Recorder: start pending.\n");
    else
        Con_Printf("Recorder: idle.\n");
}

void Android_RecorderInit(void)
{
    Cmd_AddCommand("xash_record_start", Recorder_Start_f, "start H.264 video recording");
    Cmd_AddCommand("xash_record_stop", Recorder_Stop_f, "stop and finalize the MP4 recording");
    Cmd_AddCommand("xash_record_status", Recorder_Status_f, "show video recorder status");
}

qboolean Android_RecorderIsActive(void)
{
    return s_requested || s_active;
}

void Android_RecorderSubmitTexture(unsigned int texture, int width, int height)
{
    if (!s_requested && !s_active)
        return;

    if (!s_active)
    {
        if (!Recorder_CreateEncoder(width, height, s_requestedName[0] ? s_requestedName : NULL))
        {
            Recorder_DestroyEncoder();
            Con_Printf("Recorder: failed to initialize video encoder.\n");
            return;
        }
    }

    EGLContext mainContext = eglGetCurrentContext();
    EGLSurface mainDraw = eglGetCurrentSurface(EGL_DRAW);
    EGLSurface mainRead = eglGetCurrentSurface(EGL_READ);
    if (mainContext == EGL_NO_CONTEXT || mainDraw == EGL_NO_SURFACE ||
        !eglMakeCurrent(s_display, s_encoderSurface, s_encoderSurface, s_encoderContext))
    {
        Con_Printf("Recorder: lost EGL context; stopping capture.\n");
        Recorder_DestroyEncoder();
        return;
    }

    static const GLfloat vertices[] = {
        -1.0f, -1.0f, 0.0f, 1.0f,
         1.0f, -1.0f, 1.0f, 1.0f,
        -1.0f,  1.0f, 0.0f, 0.0f,
         1.0f,  1.0f, 1.0f, 0.0f
    };
    glViewport(0, 0, s_width, s_height);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glUseProgram(s_program);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, (GLuint)texture);
    glUniform1i(s_samplerLocation, 0);
    glEnableVertexAttribArray((GLuint)s_positionLocation);
    glEnableVertexAttribArray((GLuint)s_texcoordLocation);
    glVertexAttribPointer((GLuint)s_positionLocation, 2, GL_FLOAT, GL_FALSE,
        4 * sizeof(GLfloat), vertices);
    glVertexAttribPointer((GLuint)s_texcoordLocation, 2, GL_FLOAT, GL_FALSE,
        4 * sizeof(GLfloat), vertices + 2);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

    int64_t ptsNs = Recorder_MonotonicNs() - s_startTimeNs;
    if (s_presentationTime)
        s_presentationTime(s_display, s_encoderSurface, (EGLnsecsANDROID)ptsNs);
    if (!eglSwapBuffers(s_display, s_encoderSurface))
    {
        Con_Printf("Recorder: encoder surface swap failed (0x%x).\n", eglGetError());
        eglMakeCurrent(s_display, mainDraw, mainRead, mainContext);
        Recorder_DestroyEncoder();
        return;
    }

    eglMakeCurrent(s_display, mainDraw, mainRead, mainContext);
    Recorder_DrainVideo(false, NULL);
}
