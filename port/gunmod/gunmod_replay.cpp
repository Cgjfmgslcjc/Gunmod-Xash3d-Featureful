#include "extdll.h"
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <cerrno>
#include <cctype>
#include <sys/types.h>
#if XASH_WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#endif

#include "util.h"
#include "gunmod_replay.h"

namespace
{
static const uint16_t GMR_FORMAT_VERSION = 1;
static const uint32_t GMR_ENDIAN_MARKER = 0x01020304u;
FILE* g_replayFile = nullptr;
uint64_t g_replayFrame = 0;
uint64_t g_replayEntitySamples = 0;
char g_replayPath[MAX_PATH] = {};
char g_replayMap[64] = {};

bool WriteBytes(const void* data, size_t size)
{
    return g_replayFile && std::fwrite(data, 1, size, g_replayFile) == size;
}
bool WriteU16(uint16_t value)
{
    const uint8_t b[2] = {static_cast<uint8_t>(value), static_cast<uint8_t>(value >> 8)};
    return WriteBytes(b, sizeof(b));
}
bool WriteU32(uint32_t value)
{
    const uint8_t b[4] = {
        static_cast<uint8_t>(value), static_cast<uint8_t>(value >> 8),
        static_cast<uint8_t>(value >> 16), static_cast<uint8_t>(value >> 24)
    };
    return WriteBytes(b, sizeof(b));
}
bool WriteU64(uint64_t value)
{
    return WriteU32(static_cast<uint32_t>(value)) &&
        WriteU32(static_cast<uint32_t>(value >> 32));
}
bool WriteFloat(float value)
{
    uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    return WriteU32(bits);
}
bool WriteVector(const Vector& value)
{
    return WriteFloat(value.x) && WriteFloat(value.y) && WriteFloat(value.z);
}
bool WriteString(const char* value)
{
    if (!value) value = "";
    size_t length = std::strlen(value);
    if (length > 65535u) length = 65535u;
    return WriteU16(static_cast<uint16_t>(length)) &&
        (length == 0 || WriteBytes(value, length));
}
const char* EngineString(string_t value)
{
    return value && gpGlobals ? STRING(value) : "";
}
bool WriteEntityReference(const edict_t* entity)
{
    if (!entity || !g_engfuncs.pfnIndexOfEdict)
        return WriteU32(0xffffffffu) && WriteU32(0xffffffffu);
    const int index = g_engfuncs.pfnIndexOfEdict(entity);
    if (index < 0 || index >= gpGlobals->maxEntities)
        return WriteU32(0xffffffffu) && WriteU32(0xffffffffu);
    return WriteU32(static_cast<uint32_t>(index)) &&
        WriteU32(static_cast<uint32_t>(entity->serialnumber));
}
bool WriteEntity(const edict_t* entity, uint32_t index)
{
    const entvars_t& v = entity->v;
    if (!WriteU32(index) ||
        !WriteU32(static_cast<uint32_t>(entity->serialnumber)) ||
        !WriteString(EngineString(v.classname)) ||
        !WriteString(EngineString(v.globalname)) ||
        !WriteString(EngineString(v.model)) ||
        !WriteString(EngineString(v.viewmodel)) ||
        !WriteString(EngineString(v.weaponmodel)) ||
        !WriteString(EngineString(v.team)) ||
        !WriteString(EngineString(v.target)) ||
        !WriteString(EngineString(v.targetname)) ||
        !WriteString(EngineString(v.netname)) ||
        !WriteString(EngineString(v.message)) ||
        !WriteString(EngineString(v.noise)) ||
        !WriteString(EngineString(v.noise1)) ||
        !WriteString(EngineString(v.noise2)) ||
        !WriteString(EngineString(v.noise3)))
        return false;

#define GMR_WU(f) if (!WriteU32(static_cast<uint32_t>(v.f))) return false
#define GMR_WF(f) if (!WriteFloat(v.f)) return false
#define GMR_WV(f) if (!WriteVector(v.f)) return false
    GMR_WU(modelindex); GMR_WU(fixangle); GMR_WU(movetype); GMR_WU(solid);
    GMR_WU(skin); GMR_WU(body); GMR_WU(effects); GMR_WU(sequence);
    GMR_WU(gaitsequence); GMR_WU(rendermode); GMR_WU(renderfx); GMR_WU(deadflag);
    GMR_WU(weapons); GMR_WU(spawnflags); GMR_WU(flags); GMR_WU(colormap);
    GMR_WU(waterlevel); GMR_WU(watertype); GMR_WU(button); GMR_WU(impulse);
    GMR_WU(playerclass); GMR_WU(weaponanim); GMR_WU(pushmsec); GMR_WU(bInDuck);
    GMR_WU(flTimeStepSound); GMR_WU(flSwimTime); GMR_WU(flDuckTime); GMR_WU(iStepLeft);
    GMR_WU(gamestate); GMR_WU(oldbuttons); GMR_WU(groupinfo);
    GMR_WU(iuser1); GMR_WU(iuser2); GMR_WU(iuser3); GMR_WU(iuser4);

    GMR_WV(origin); GMR_WV(oldorigin); GMR_WV(velocity); GMR_WV(basevelocity);
    GMR_WV(clbasevelocity); GMR_WV(movedir); GMR_WV(angles); GMR_WV(avelocity);
    GMR_WV(punchangle); GMR_WV(v_angle); GMR_WV(endpos); GMR_WV(startpos);
    GMR_WV(absmin); GMR_WV(absmax); GMR_WV(mins); GMR_WV(maxs); GMR_WV(size);
    GMR_WV(view_ofs); GMR_WV(rendercolor); GMR_WV(vuser1); GMR_WV(vuser2);
    GMR_WV(vuser3); GMR_WV(vuser4);

    GMR_WF(impacttime); GMR_WF(starttime); GMR_WF(idealpitch); GMR_WF(pitch_speed);
    GMR_WF(ideal_yaw); GMR_WF(yaw_speed); GMR_WF(ltime); GMR_WF(nextthink);
    GMR_WF(gravity); GMR_WF(friction); GMR_WF(frame); GMR_WF(animtime);
    GMR_WF(framerate); GMR_WF(scale); GMR_WF(renderamt); GMR_WF(health);
    GMR_WF(frags); GMR_WF(takedamage); GMR_WF(max_health); GMR_WF(teleport_time);
    GMR_WF(armortype); GMR_WF(armorvalue); GMR_WF(dmg_take); GMR_WF(dmg_save);
    GMR_WF(dmg); GMR_WF(dmgtime); GMR_WF(speed); GMR_WF(air_finished);
    GMR_WF(pain_finished); GMR_WF(radsuit_finished); GMR_WF(maxspeed);
    GMR_WF(fov); GMR_WF(flFallVelocity); GMR_WF(fuser1); GMR_WF(fuser2);
    GMR_WF(fuser3); GMR_WF(fuser4);
#undef GMR_WU
#undef GMR_WF
#undef GMR_WV

    if (!WriteBytes(v.controller, sizeof(v.controller)) ||
        !WriteBytes(v.blending, sizeof(v.blending)))
        return false;
    return WriteEntityReference(v.chain) && WriteEntityReference(v.dmg_inflictor) &&
        WriteEntityReference(v.enemy) && WriteEntityReference(v.aiment) &&
        WriteEntityReference(v.owner) && WriteEntityReference(v.groundentity) &&
        WriteEntityReference(v.euser1) && WriteEntityReference(v.euser2) &&
        WriteEntityReference(v.euser3) && WriteEntityReference(v.euser4);
}
bool FileExists(const char* path)
{
    FILE* file = std::fopen(path, "rb");
    if (!file)
        return false;
    std::fclose(file);
    return true;
}

bool MakeDirectory(const char* path)
{
#if XASH_WIN32
    if (_mkdir(path) == 0 || errno == EEXIST)
#else
    if (mkdir(path, 0775) == 0 || errno == EEXIST)
#endif
        return true;
    return false;
}
void StopRecordingInternal(const char* reason, bool finalize = true)
{
    if (!g_replayFile) return;

    // Flush all frame data before writing END!. If the earlier writes failed,
    // leave the file as an interrupted recording instead of claiming it is
    // complete. Readers can still recover every complete FRAM chunk.
    bool clean = false;
    if (finalize && std::fflush(g_replayFile) == 0 &&
        WriteBytes("END!", 4) && WriteU64(g_replayFrame) &&
        std::fflush(g_replayFile) == 0)
    {
        clean = true;
    }

    if (std::fclose(g_replayFile) != 0)
        clean = false;
    g_replayFile = nullptr;

    ALERT(at_console, "Gunmod Replay: stopped (%s, %s), %llu frames, %llu entity samples. File: %s\n",
        reason ? reason : "stopped", clean ? "complete" : "incomplete",
        static_cast<unsigned long long>(g_replayFrame),
        static_cast<unsigned long long>(g_replayEntitySamples), g_replayPath);
}
void RecordStartCommand()
{
    if (g_replayFile)
    {
        ALERT(at_console, "Gunmod Replay: recording is already active.\n");
        return;
    }
    if (!gpGlobals || !g_engfuncs.pfnGetGameDir)
    {
        ALERT(at_error, "Gunmod Replay: engine game-directory API is unavailable.\n");
        return;
    }
    char gameDirectory[MAX_PATH] = {};
    g_engfuncs.pfnGetGameDir(gameDirectory);
    if (!gameDirectory[0])
    {
        ALERT(at_error, "Gunmod Replay: could not resolve the game directory.\n");
        return;
    }
    char recordingDirectory[MAX_PATH] = {};
    std::snprintf(recordingDirectory, sizeof(recordingDirectory), "%s/recordings", gameDirectory);
    if (!MakeDirectory(recordingDirectory))
    {
        ALERT(at_error, "Gunmod Replay: cannot create directory %s (errno %d).\n",
            recordingDirectory, errno);
        return;
    }

    char fileName[80] = {};
    if (CMD_ARGC() > 1 && CMD_ARGV(1) && CMD_ARGV(1)[0])
    {
        const char* requested = CMD_ARGV(1);
        size_t out = 0;
        for (size_t i = 0; requested[i] && out < sizeof(fileName) - 1; ++i)
        {
            const unsigned char c = static_cast<unsigned char>(requested[i]);
            fileName[out++] = (std::isalnum(c) || c == '_' || c == '-') ?
                static_cast<char>(c) : '_';
        }
        fileName[out] = '\0';
    }
    else
    {
        const char* map = EngineString(gpGlobals->mapname);
        std::snprintf(fileName, sizeof(fileName), "%s_%llu",
            map && map[0] ? map : "recording",
            static_cast<unsigned long long>(g_replayFrame));
        for (size_t i = 0; fileName[i]; ++i)
        {
            const unsigned char c = static_cast<unsigned char>(fileName[i]);
            if (!(std::isalnum(c) || c == '_' || c == '-')) fileName[i] = '_';
        }
    }
    if (!fileName[0]) std::strcpy(fileName, "recording");

    char baseName[sizeof(fileName)] = {};
    std::snprintf(baseName, sizeof(baseName), "%s", fileName);
    bool opened = false;
    for (unsigned int suffix = 0; suffix < 10000u; ++suffix)
    {
        if (suffix == 0)
            std::snprintf(fileName, sizeof(fileName), "%s", baseName);
        else
            std::snprintf(fileName, sizeof(fileName), "%.60s_%u", baseName, suffix);

        std::snprintf(g_replayPath, sizeof(g_replayPath), "%s/%s.gmr",
            recordingDirectory, fileName);
        if (FileExists(g_replayPath))
            continue;

        g_replayFile = std::fopen(g_replayPath, "wb");
        if (g_replayFile)
        {
            opened = true;
            break;
        }
        if (errno != EEXIST)
            break;
    }
    if (!opened)
    {
        ALERT(at_error, "Gunmod Replay: cannot create a unique file in %s (errno %d).\n",
            recordingDirectory, errno);
        g_replayPath[0] = '\0';
        return;
    }
    std::setvbuf(g_replayFile, nullptr, _IOFBF, 64 * 1024);
    g_replayFrame = 0;
    g_replayEntitySamples = 0;
    const char* map = EngineString(gpGlobals->mapname);
    std::snprintf(g_replayMap, sizeof(g_replayMap), "%s", map ? map : "");

    const bool headerOk = WriteBytes("GMR\0", 4) &&
        WriteU16(GMR_FORMAT_VERSION) && WriteU16(0) &&
        WriteU32(GMR_ENDIAN_MARKER) && WriteU32(0) && WriteString(g_replayMap);
    if (!headerOk)
    {
        StopRecordingInternal("header write failed", false);
        return;
    }
    ALERT(at_console, "Gunmod Replay: recording started: %s\n", g_replayPath);
}
void RecordStopCommand() { StopRecordingInternal("manual stop"); }
void RecordStatusCommand()
{
    if (g_replayFile)
        ALERT(at_console, "Gunmod Replay: recording, frame %llu, entities %llu, file %s\n",
            static_cast<unsigned long long>(g_replayFrame),
            static_cast<unsigned long long>(g_replayEntitySamples), g_replayPath);
    else
        ALERT(at_console, "Gunmod Replay: idle.\n");
}
void WriteMapChange(const char* map)
{
    if (!g_replayFile || !map) return;
    if (!WriteBytes("MAP ", 4) || !WriteString(map))
    {
        StopRecordingInternal("map marker write failed", false);
        return;
    }
    std::snprintf(g_replayMap, sizeof(g_replayMap), "%s", map);
}
}

void GunmodReplay_RegisterCommands()
{
    static bool registered = false;
    if (registered) return;
    registered = true;
    g_engfuncs.pfnAddServerCommand("gmr_record_start", RecordStartCommand);
    g_engfuncs.pfnAddServerCommand("gmr_record_stop", RecordStopCommand);
    g_engfuncs.pfnAddServerCommand("gmr_record_status", RecordStatusCommand);
}

extern "C" void GunmodReplay_RecordFrame()
{
    if (!g_replayFile || !gpGlobals || !g_engfuncs.pfnPEntityOfEntIndex)
        return;
    const char* map = EngineString(gpGlobals->mapname);
    if (map && std::strcmp(map, g_replayMap) != 0)
        WriteMapChange(map);
    if (!g_replayFile) return;

    uint32_t entityCount = 0;
    for (int index = 0; index < gpGlobals->maxEntities; ++index)
    {
        edict_t* entity = g_engfuncs.pfnPEntityOfEntIndex(index);
        if (entity && !entity->free) ++entityCount;
    }
    if (!WriteBytes("FRAM", 4) || !WriteU64(g_replayFrame) ||
        !WriteFloat(gpGlobals->time) || !WriteFloat(gpGlobals->frametime) ||
        !WriteU32(entityCount))
    {
        StopRecordingInternal("frame header write failed", false);
        return;
    }
    for (int index = 0; index < gpGlobals->maxEntities; ++index)
    {
        edict_t* entity = g_engfuncs.pfnPEntityOfEntIndex(index);
        if (!entity || entity->free) continue;
        if (!WriteEntity(entity, static_cast<uint32_t>(index)))
        {
            StopRecordingInternal("entity write failed", false);
            return;
        }
        ++g_replayEntitySamples;
    }
    ++g_replayFrame;
    if ((g_replayFrame % 60u) == 0u)
        std::fflush(g_replayFile);
}
