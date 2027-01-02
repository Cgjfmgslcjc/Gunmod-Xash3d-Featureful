// Server-side volumetric light shaft approximation using Featureful's native beam entity.
// No Xash3D engine or client-library changes are required.
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "effects.h"

#include <algorithm>
#include <cstdlib>

namespace
{
constexpr const char* VOLUMETRIC_BEAM_SPRITE = "sprites/laserbeam.spr";
constexpr int MAX_VOLUMETRIC_LAYERS = 3;
constexpr int WIDTH_SCALE[MAX_VOLUMETRIC_LAYERS] = { 200, 125, 70 };
constexpr int BRIGHTNESS_SCALE[MAX_VOLUMETRIC_LAYERS] = { 22, 42, 72 };

int ClampByte(float value)
{
    return std::max(0, std::min(255, static_cast<int>(value)));
}
}

class CEnvVolumetricLight : public CBaseEntity
{
public:
    CEnvVolumetricLight()
        : m_iszStartEntity(iStringNull),
          m_iszEndEntity(iStringNull),
          m_iWidth(48),
          m_iBrightness(100),
          m_iLayers(3),
          m_flLength(512.0f),
          m_vecColor(255, 238, 210),
          m_bEnabled(true)
    {
        for (int i = 0; i < MAX_VOLUMETRIC_LAYERS; ++i)
            m_pBeams[i] = nullptr;
    }

    void Spawn() override;
    void KeyValue(KeyValueData* pkvd) override;
    void Activate() override;
    void Use(CBaseEntity* pActivator, CBaseEntity* pCaller, USE_TYPE useType, float value) override;

    static TYPEDESCRIPTION m_SaveData[];
    int Save(CSave& save) override;
    int Restore(CRestore& restore) override;

private:
    void CreateBeams(const Vector& start, const Vector& end);
    void RemoveBeams();

    string_t m_iszStartEntity;
    string_t m_iszEndEntity;
    int m_iWidth;
    int m_iBrightness;
    int m_iLayers;
    float m_flLength;
    Vector m_vecColor;
    bool m_bEnabled;
    CBeam* m_pBeams[MAX_VOLUMETRIC_LAYERS];
};

LINK_ENTITY_TO_CLASS(env_volumetric_light, CEnvVolumetricLight)

TYPEDESCRIPTION CEnvVolumetricLight::m_SaveData[] =
{
    DEFINE_FIELD(CEnvVolumetricLight, m_iszStartEntity, FIELD_STRING),
    DEFINE_FIELD(CEnvVolumetricLight, m_iszEndEntity, FIELD_STRING),
    DEFINE_FIELD(CEnvVolumetricLight, m_iWidth, FIELD_INTEGER),
    DEFINE_FIELD(CEnvVolumetricLight, m_iBrightness, FIELD_INTEGER),
    DEFINE_FIELD(CEnvVolumetricLight, m_iLayers, FIELD_INTEGER),
    DEFINE_FIELD(CEnvVolumetricLight, m_flLength, FIELD_FLOAT),
    DEFINE_FIELD(CEnvVolumetricLight, m_vecColor, FIELD_VECTOR),
    DEFINE_FIELD(CEnvVolumetricLight, m_bEnabled, FIELD_BOOLEAN),
};

IMPLEMENT_SAVERESTORE(CEnvVolumetricLight, CBaseEntity)

void CEnvVolumetricLight::Spawn()
{
    pev->solid = SOLID_NOT;
    pev->movetype = MOVETYPE_NONE;
    pev->effects |= EF_NODRAW;
    m_iWidth = std::max(4, std::min(128, m_iWidth));
    m_iBrightness = ClampByte(static_cast<float>(m_iBrightness));
    m_iLayers = std::max(1, std::min(MAX_VOLUMETRIC_LAYERS, m_iLayers));
    SetUse(&CEnvVolumetricLight::Use);

    // ent_create may not invoke the map Activate pass. Create the directional
    // form immediately when no named endpoints were supplied.
    if (FStringNull(m_iszStartEntity) && FStringNull(m_iszEndEntity))
    {
        UTIL_MakeVectors(pev->angles);
        const Vector end = pev->origin + gpGlobals->v_forward * m_flLength;
        CreateBeams(pev->origin, end);
    }
}

void CEnvVolumetricLight::KeyValue(KeyValueData* pkvd)
{
    if (FStrEq(pkvd->szKeyName, "LightningStart") || FStrEq(pkvd->szKeyName, "start"))
    {
        m_iszStartEntity = ALLOC_STRING(pkvd->szValue);
        pkvd->fHandled = true;
    }
    else if (FStrEq(pkvd->szKeyName, "LightningEnd") || FStrEq(pkvd->szKeyName, "end"))
    {
        m_iszEndEntity = ALLOC_STRING(pkvd->szValue);
        pkvd->fHandled = true;
    }
    else if (FStrEq(pkvd->szKeyName, "width"))
    {
        m_iWidth = std::atoi(pkvd->szValue);
        pkvd->fHandled = true;
    }
    else if (FStrEq(pkvd->szKeyName, "brightness"))
    {
        m_iBrightness = std::atoi(pkvd->szValue);
        pkvd->fHandled = true;
    }
    else if (FStrEq(pkvd->szKeyName, "layers"))
    {
        m_iLayers = std::atoi(pkvd->szValue);
        pkvd->fHandled = true;
    }
    else if (FStrEq(pkvd->szKeyName, "length"))
    {
        m_flLength = std::max(1.0f, static_cast<float>(std::atof(pkvd->szValue)));
        pkvd->fHandled = true;
    }
    else if (FStrEq(pkvd->szKeyName, "color"))
    {
        m_vecColor = UTIL_StringToVector(pkvd->szValue);
        pkvd->fHandled = true;
    }
    else
    {
        CBaseEntity::KeyValue(pkvd);
    }
}

void CEnvVolumetricLight::Activate()
{
    CBaseEntity::Activate();
    RemoveBeams();

    if (!m_bEnabled)
        return;

    // Named endpoints are optional. Without them, the map entity's origin
    // and angles define a directional shaft, making placement in Hammer simple.
    if (!FStringNull(m_iszStartEntity) && !FStringNull(m_iszEndEntity))
    {
        CBaseEntity* startEntity = UTIL_FindEntityByTargetname(nullptr, STRING(m_iszStartEntity));
        CBaseEntity* endEntity = UTIL_FindEntityByTargetname(nullptr, STRING(m_iszEndEntity));
        if (!startEntity || !endEntity)
        {
            ALERT(at_console, "env_volumetric_light: could not resolve start/end target entities.\\n");
            return;
        }
        CreateBeams(startEntity->pev->origin, endEntity->pev->origin);
        return;
    }

    if (!FStringNull(m_iszStartEntity) || !FStringNull(m_iszEndEntity))
    {
        ALERT(at_console, "env_volumetric_light: set both LightningStart and LightningEnd, or neither.\\n");
        return;
    }

    UTIL_MakeVectors(pev->angles);
    const Vector end = pev->origin + gpGlobals->v_forward * m_flLength;
    CreateBeams(pev->origin, end);
}

void CEnvVolumetricLight::Use(CBaseEntity*, CBaseEntity*, USE_TYPE useType, float)
{
    bool enable = m_bEnabled;
    if (useType == USE_ON)
        enable = true;
    else if (useType == USE_OFF)
        enable = false;
    else if (useType == USE_TOGGLE)
        enable = !m_bEnabled;

    if (enable == m_bEnabled)
        return;

    m_bEnabled = enable;
    if (m_bEnabled)
        Activate();
    else
        RemoveBeams();
}

void CEnvVolumetricLight::CreateBeams(const Vector& start, const Vector& end)
{
    RemoveBeams();

    const int red = ClampByte(m_vecColor.x);
    const int green = ClampByte(m_vecColor.y);
    const int blue = ClampByte(m_vecColor.z);

    for (int i = 0; i < m_iLayers; ++i)
    {
        const int width = std::max(2, m_iWidth * WIDTH_SCALE[i] / 100);
        const int brightness = ClampByte(
            static_cast<float>(m_iBrightness * BRIGHTNESS_SCALE[i] / 100));

        CBeam* beam = CBeam::BeamCreate(VOLUMETRIC_BEAM_SPRITE, width);
        if (!beam)
            continue;

        // Temporary beams are recreated by Activate after loading a save.
        beam->pev->spawnflags |= SF_BEAM_TEMPORARY;
        beam->PointsInit(start, end);
        beam->SetColor(red, green, blue);
        beam->SetBrightness(brightness);
        beam->SetWidth(width);
        beam->SetNoise(0);
        beam->SetScrollRate(0);
        m_pBeams[i] = beam;
    }
}

void CEnvVolumetricLight::RemoveBeams()
{
    for (int i = 0; i < MAX_VOLUMETRIC_LAYERS; ++i)
    {
        if (m_pBeams[i])
        {
            UTIL_Remove(m_pBeams[i]);
            m_pBeams[i] = nullptr;
        }
    }
}
