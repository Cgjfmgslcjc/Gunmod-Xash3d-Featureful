// Render Build Blocks as six textured world-space faces.
// The server entity supplies origin and SOLID_BBOX collision; this client
// renderer uses the sprite only as a texture source, never as a billboard.
#include "hud.h"
#include "cl_util.h"
#include "const.h"
#include "triangleapi.h"

#include <cstring>

namespace
{
constexpr const char* BUILDBLOCK_TEXTURE = "sprites/buildblock.spr";
constexpr float HALF_SIZE = 19.0f;
model_t* g_buildBlockTexture = nullptr;

void Vertex(float x, float y, float z, float u, float v)
{
    gEngfuncs.pTriAPI->TexCoord2f(u, v);
    gEngfuncs.pTriAPI->Vertex3f(x, y, z);
}

void Face(float ox, float oy, float oz,
          const float a[3], const float b[3],
          const float c[3], const float d[3])
{
    Vertex(ox + a[0], oy + a[1], oz + a[2], 0.0f, 0.0f);
    Vertex(ox + b[0], oy + b[1], oz + b[2], 1.0f, 0.0f);
    Vertex(ox + c[0], oy + c[1], oz + c[2], 1.0f, 1.0f);
    Vertex(ox + d[0], oy + d[1], oz + d[2], 0.0f, 1.0f);
}
}

bool GunmodBuildBlock_AddEntity(cl_entity_t* ent, const char* modelname)
{
    if (!ent || !modelname || std::strcmp(modelname, BUILDBLOCK_TEXTURE) != 0)
        return false;

    if (!g_buildBlockTexture)
    {
        int modelIndex = 0;
        g_buildBlockTexture = gEngfuncs.CL_LoadModel(BUILDBLOCK_TEXTURE, &modelIndex);
    }
    if (!g_buildBlockTexture || !gEngfuncs.pTriAPI)
        return true; // Suppress the billboard even if texture loading failed.

    static const float p000[3] = {-HALF_SIZE, -HALF_SIZE, -HALF_SIZE};
    static const float p001[3] = {-HALF_SIZE, -HALF_SIZE,  HALF_SIZE};
    static const float p010[3] = {-HALF_SIZE,  HALF_SIZE, -HALF_SIZE};
    static const float p011[3] = {-HALF_SIZE,  HALF_SIZE,  HALF_SIZE};
    static const float p100[3] = { HALF_SIZE, -HALF_SIZE, -HALF_SIZE};
    static const float p101[3] = { HALF_SIZE, -HALF_SIZE,  HALF_SIZE};
    static const float p110[3] = { HALF_SIZE,  HALF_SIZE, -HALF_SIZE};
    static const float p111[3] = { HALF_SIZE,  HALF_SIZE,  HALF_SIZE};

    auto* tri = gEngfuncs.pTriAPI;
    tri->RenderMode(kRenderNormal);
    tri->CullFace(TRI_NONE);
    if (!tri->SpriteTexture(g_buildBlockTexture, 0))
        return true;

    const float x = ent->curstate.origin[0];
    const float y = ent->curstate.origin[1];
    const float z = ent->curstate.origin[2];
    tri->Color4ub(255, 255, 255, 255);
    tri->Begin(TRI_QUADS);
    Face(x,y,z,p001,p101,p111,p011); // +Z
    Face(x,y,z,p000,p010,p110,p100); // -Z
    Face(x,y,z,p001,p011,p010,p000); // -X
    Face(x,y,z,p101,p100,p110,p111); // +X
    Face(x,y,z,p001,p000,p100,p101); // -Y
    Face(x,y,z,p011,p111,p110,p010); // +Y
    tri->End();
    return true;
}
