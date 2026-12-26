#!/usr/bin/env python3
"""Apply the recorder capture integration to the pinned Xash3D FWGS source tree."""
from __future__ import annotations

import argparse
from pathlib import Path
import shutil


def replace_once(path: Path, old: str, new: str, label: str) -> None:
    source = path.read_text(encoding="utf-8")
    if new in source:
        return
    if source.count(old) != 1:
        raise SystemExit(f"{label}: expected one exact source anchor, found {source.count(old)}")
    path.write_text(source.replace(old, new, 1), encoding="utf-8")


def append_once(path: Path, anchor: str, addition: str, marker: str, label: str) -> None:
    source = path.read_text(encoding="utf-8")
    if marker in source:
        return
    if source.count(anchor) != 1:
        raise SystemExit(f"{label}: expected one exact source anchor, found {source.count(anchor)}")
    path.write_text(source.replace(anchor, anchor + addition, 1), encoding="utf-8")


def apply(root: Path, recorder_source: Path) -> None:
    ref_api = root / "engine/ref_api.h"
    append_once(
        ref_api,
        "\tstruct mspriteframe_s *(*R_GetSpriteFrame)( const struct model_s *pModel, int frame, float yaw );",
        "\n\t// Android game-frame recorder hooks.\n\tqboolean (*Recorder_IsActive)( void );\n\tvoid (*Recorder_SubmitTexture)( unsigned int texture, int width, int height );",
        "Recorder_SubmitTexture",
        "ref_api_t",
    )
    append_once(
        ref_api,
        "\tvoid\t(*VGUI_SetupDrawing)( qboolean rect );",
        "\n\t// Called after the game HUD is drawn but before engine touch controls.\n\tvoid (*R_CaptureFrame)( void );",
        "R_CaptureFrame",
        "ref_interface_t",
    )

    ref_common = root / "engine/client/dll_int/ref_common.c"
    anchor = "static const ref_api_t gEngfuncs =\n{"
    declaration = """#if XASH_ANDROID
extern qboolean Android_RecorderIsActive(void);
extern void Android_RecorderSubmitTexture(unsigned int texture, int width, int height);
#else
static qboolean Android_RecorderIsActive(void) { return false; }
static void Android_RecorderSubmitTexture(unsigned int texture, int width, int height)
{
\t(void)texture; (void)width; (void)height;
}
#endif

"""
    replace_once(
        ref_common,
        anchor,
        declaration + anchor,
        "ref_common declarations",
    )
    append_once(
        ref_common,
        "\tR_GetWindowHandle,\n\tR_GetSpriteFrame,",
        "\n\tAndroid_RecorderIsActive,\n\tAndroid_RecorderSubmitTexture,",
        "Android_RecorderSubmitTexture,",
        "ref_api_t initializer",
    )

    android_c = root / "engine/platform/android/android.c"
    append_once(
        android_c,
        "#include <sys/prctl.h>",
        "\n\n#if !XASH_DEDICATED\nvoid Android_RecorderInit(void);\n#endif",
        "Android_RecorderInit(void);",
        "android.c declaration",
    )
    replace_once(
        android_c,
        "\tmemset( &jni, 0, sizeof( jni ));",
        "\tmemset( &jni, 0, sizeof( jni ));\n#if !XASH_DEDICATED\n\tAndroid_RecorderInit();\n#endif",
        "Android_Init",
    )

    cl_view = root / "engine/client/cl_view.c"
    replace_once(
        cl_view,
        "\t\tTouch_Draw();",
        "\t\tif (ref.dllFuncs.R_CaptureFrame)\n\t\t\tref.dllFuncs.R_CaptureFrame();\n\t\tTouch_Draw();",
        "pre-touch capture hook",
    )

    gl_local = root / "ref/gl/gl_local.h"
    append_once(
        gl_local,
        "void R_EndFrame( void );",
        "\nvoid R_CaptureFrame( void );",
        "void R_CaptureFrame( void );",
        "GL renderer declaration",
    )

    gl_context = root / "ref/gl/gl_context.c"
    append_once(
        gl_context,
        "\tVGUI_SetupDrawing,\n};",
        "\n\tR_CaptureFrame,",
        "\tR_CaptureFrame,",
        "renderer callback table",
    )

    gl_main = root / "ref/gl/gl_rmain.c"
    append_once(
        gl_main,
        "ref_instance_t\tRI;",
        "\nstatic qboolean g_screenTargetPresented;\nstatic GLuint g_recorderTexture;",
        "g_screenTargetPresented",
        "renderer capture state",
    )
    replace_once(
        gl_main,
        "void R_BeginFrame( qboolean clearScene )\n{",
        "void R_BeginFrame( qboolean clearScene )\n{\n\tg_screenTargetPresented = false;",
        "frame presentation state reset",
    )
    replace_once(
        gl_main,
        "void R_EndFrame( void )\n{\n\tGL_PresentScreenTarget();",
        "void R_EndFrame( void )\n{\n\tif( !g_screenTargetPresented )\n\t\tGL_PresentScreenTarget();\n\tg_screenTargetPresented = false;",
        "avoid double screen-target presentation",
    )
    capture_function = """
void R_CaptureFrame( void )
{
\tif( !gEngfuncs.Recorder_IsActive || !gEngfuncs.Recorder_IsActive() )
\t\treturn;

\tif( !g_screenTargetPresented )
\t{
\t\tGL_PresentScreenTarget();
\t\tg_screenTargetPresented = true;
\t}

\tint width = gp_cl->width & ~1;
\tint height = gp_cl->height & ~1;
\tif( width < 2 || height < 2 )
\t\treturn;

\tGLint oldActiveTexture = GL_TEXTURE0;
\tGLint oldTexture = 0;
\tpglGetIntegerv( GL_ACTIVE_TEXTURE, &oldActiveTexture );
\tpglActiveTexture( GL_TEXTURE0 );
\tpglGetIntegerv( GL_TEXTURE_BINDING_2D, &oldTexture );

\tif( !g_recorderTexture )
\t{
\t\tpglGenTextures( 1, &g_recorderTexture );
\t\tpglBindTexture( GL_TEXTURE_2D, g_recorderTexture );
\t\tpglTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR );
\t\tpglTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR );
\t\tpglTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE );
\t\tpglTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE );
\t}
\telse
\t{
\t\tpglBindTexture( GL_TEXTURE_2D, g_recorderTexture );
\t}

\tpglCopyTexImage2D( GL_TEXTURE_2D, 0, GL_RGBA, 0, 0, width, height, 0 );
\tpglFlush();
\tgEngfuncs.Recorder_SubmitTexture( g_recorderTexture, width, height );

\tpglBindTexture( GL_TEXTURE_2D, oldTexture );
\tpglActiveTexture( oldActiveTexture );
}

"""
    gl_main_source = gl_main.read_text(encoding="utf-8")
    if "void R_CaptureFrame( void )\n{" not in gl_main_source:
        anchor = "/*\n===============\nR_EndFrame\n"
        if gl_main_source.count(anchor) != 1:
            raise SystemExit("gl_rmain.c: R_EndFrame insertion anchor is not unique")
        gl_main.write_text(gl_main_source.replace(anchor, capture_function + anchor, 1), encoding="utf-8")

    wscript = root / "engine/wscript"
    replace_once(
        wscript,
        "\t\tif bld.env.DEST_OS == 'android':\n\t\t\tf = bld.shlib",
        "\t\tif bld.env.DEST_OS == 'android':\n\t\t\tlibs += ['mediandk', 'EGL', 'GLESv2', 'android']\n\t\t\tf = bld.shlib",
        "Android recorder link libraries",
    )

    gradle = root / "android/app/build.gradle.kts"
    replace_once(
        gradle,
        'setOf("armeabi-v7a", "arm64-v8a", "x86")',
        'setOf("arm64-v8a")',
        "Android ABI restriction",
    )

    destination = root / "engine/client/recorder_android.c"
    if not destination.exists():
        shutil.copyfile(recorder_source, destination)

    print("Applied Xash3D Android pre-touch frame capture and H.264 recorder hooks.")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("xash_root", type=Path)
    parser.add_argument("recorder_source", type=Path)
    args = parser.parse_args()
    apply(args.xash_root, args.recorder_source)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
