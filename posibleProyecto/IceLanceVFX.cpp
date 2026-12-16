// Adaptacion a OpenGL 3.3 C++ del VFX procedural de Ice Lance e Impact Shards de GLACILUX Lite.
// Basado en glacilux_meshes.gd, glacilux_projectile_3d.gd, glacilux_impact_3d.gd y glacilux_noise.gdshaderinc
// Copyright (c) 2026 gennai (https://gennai.itch.io) — MIT License.

#include "IceLanceVFX.h"
#include "tiny_obj_loader.h"
#include "CombatSimulation.h"
#include <algorithm>
#include <cmath>

namespace {

constexpr float GX_PI  = 3.14159265358979323846f;
constexpr float GX_TAU = 6.28318530717958647692f;

// Kinds de shader en shaders.cpp
constexpr int KIND_ICE_CRYSTAL = 2;
constexpr int KIND_COLD_MIST   = 3;
constexpr int KIND_SPARKLE     = 4;
constexpr int KIND_FROST_PATCH = 5;
constexpr int KIND_FIRE_ORB    = 6;
constexpr int KIND_FIRE_FLAME  = 7;
constexpr int KIND_FIRE_FLASH  = 8;
constexpr int KIND_FIRE_SMOKE     = 9;
constexpr int KIND_FIRE_DECAL     = 10;
constexpr int KIND_LIGHTNING_BOLT = 11;
constexpr int KIND_WIND_ORB       = 12;
constexpr int KIND_WIND_STREAK    = 13;
constexpr int KIND_WIND_DECAL     = 14;
constexpr int KIND_WATER_ORB      = 15;
constexpr int KIND_WATER_DROP     = 16;
constexpr int KIND_WATER_MIST     = 17;
constexpr int KIND_BOMB_RING       = 18;
constexpr int KIND_BOMB_SCORCH     = 19;
constexpr int KIND_FIRE_WALL_FLAME = 20;
constexpr int KIND_FIRE_WALL_BASE  = 21;
constexpr int KIND_TORNADO_BODY    = 22;
constexpr int KIND_TORNADO_RIBBON  = 23;
constexpr int KIND_TORNADO_BASE    = 24;
constexpr int KIND_METEOR_ROCK     = 25;
constexpr int KIND_METEOR_FLAME    = 26;
constexpr int KIND_METEOR_WARNING  = 27;
constexpr int KIND_METEOR_CRATER   = 28;
constexpr int KIND_THUNDER_CLOUD   = 29;
constexpr int KIND_THUNDER_GROUND  = 30;
constexpr int KIND_DRAGON_CONE     = 31;
constexpr int KIND_DRAGON_TONGUE   = 32;
constexpr int KIND_ARCANE_CIRCLE   = 33;
constexpr int KIND_ARCANE_DOME     = 34;
constexpr int KIND_ARCANE_RING     = 35;
constexpr int KIND_ARCANE_GLOW     = 36;
constexpr int KIND_FROST_NOVA_RING = 37;
constexpr int KIND_ARCANE_RAY_CORE  = 38;
constexpr int KIND_ARCANE_RAY_HELIX = 39;

// Paleta original de GlaciluxEffect3D
const glm::vec4 ICE_TINT(0.75f, 0.90f, 1.0f, 1.0f);
const glm::vec3 ICE_EMISSION(0.33f, 0.51f, 0.60f);
const glm::vec3 ICE_LIGHT_COLOR(0.45f, 0.72f, 1.0f);
const glm::vec3 FIRE_LIGHT_COLOR(1.0f, 0.50f, 0.15f);
const glm::vec3 FIRE_CAST_LIGHT_COLOR(1.0f, 0.55f, 0.20f);
const glm::vec3 LIGHTNING_LIGHT_COLOR(0.60f, 0.75f, 1.0f);
const glm::vec3 EARTH_LIGHT_COLOR(1.0f, 0.69f, 0.38f);
const glm::vec3 WIND_LIGHT_COLOR(0.75f, 0.88f, 1.0f);

float gx_fract(float x) {
    return x - std::floor(x);
}

glm::vec3 gx_fract(const glm::vec3& v) {
    return glm::vec3(gx_fract(v.x), gx_fract(v.y), gx_fract(v.z));
}

float gx_clamp(float v, float lo, float hi) {
    return (std::max)(lo, (std::min)(v, hi));
}

float gx_smoothstep(float edge0, float edge1, float x) {
    const float t = gx_clamp((x - edge0) / (std::max)(edge1 - edge0, 0.0001f), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// Funciones deterministas de glacilux_noise.gdshaderinc
float gx_hash11(float p) {
    p = gx_fract(p * 0.1031f);
    p *= p + 33.33f;
    p *= p + p;
    return gx_fract(p);
}

glm::vec3 gx_hash33(glm::vec3 p) {
    glm::vec3 p3 = gx_fract(p * glm::vec3(0.1031f, 0.1030f, 0.0973f));
    const float d = glm::dot(p3, glm::vec3(p3.y, p3.x, p3.z) + glm::vec3(33.33f));
    p3 += glm::vec3(d);
    return gx_fract((glm::vec3(p3.x, p3.x, p3.y) + glm::vec3(p3.y, p3.x, p3.x)) * glm::vec3(p3.z, p3.y, p3.x));
}

glm::vec3 gx_unit_from_index(float idx, float salt) {
    const glm::vec3 h = gx_hash33(glm::vec3(idx, salt, idx * 0.37f + salt));
    const glm::vec3 v = h * 2.0f - glm::vec3(1.0f);
    const float len = glm::length(v);
    return len > 0.0001f ? (v / len) : glm::vec3(0.0f, 1.0f, 0.0f);
}

float gx_overshoot(float t, float amount) {
    t = gx_clamp(t, 0.0f, 1.0f);
    const float inv = 1.0f - t;
    const float s = 1.0f - inv * inv * inv;
    return s + amount * std::sin(t * GX_PI) * (1.0f - t);
}

// Construye una base ortonormal cuyo eje +Y es la normal de la superficie `n`
glm::mat3 gx_basis_from_normal(const glm::vec3& normal) {
    const glm::vec3 n = glm::length(normal) > 0.0001f ? glm::normalize(normal) : glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::vec3 up = std::abs(n.y) < 0.95f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
    const glm::vec3 t = glm::normalize(glm::cross(up, n));
    const glm::vec3 b = glm::cross(n, t);
    return glm::mat3(t, n, b);
}

glm::mat3 gx_rot_axis(const glm::vec3& axis, float ang) {
    const float c = std::cos(ang);
    const float s = std::sin(ang);
    const float k = 1.0f - c;
    const glm::vec3 a = glm::length(axis) > 0.0001f ? glm::normalize(axis) : glm::vec3(0.0f, 1.0f, 0.0f);
    return glm::mat3(
        glm::vec3(c + a.x * a.x * k, a.x * a.y * k + a.z * s, a.x * a.z * k - a.y * s),
        glm::vec3(a.x * a.y * k - a.z * s, c + a.y * a.y * k, a.y * a.z * k + a.x * s),
        glm::vec3(a.x * a.z * k + a.y * s, a.y * a.z * k - a.x * s, c + a.z * a.z * k)
    );
}

// Constructor de geometria procedural con normales planas por cara
struct MeshBuilder {
    std::vector<float> verts;
    std::vector<unsigned> idx;

    void addVertex(const glm::vec3& p, const glm::vec3& n, const glm::vec2& uv) {
        verts.insert(verts.end(), { p.x, p.y, p.z, n.x, n.y, n.z, uv.x, uv.y });
    }

    void addTriangle(
        const glm::vec3& p0, const glm::vec3& p1, const glm::vec3& p2,
        float crackAmount, float tip0, float tip1, float tip2)
    {
        glm::vec3 fn = glm::cross(p1 - p0, p2 - p0);
        const float len = glm::length(fn);
        fn = len > 1e-6f ? (fn / len) : glm::vec3(0.0f, 1.0f, 0.0f);
        const unsigned base = static_cast<unsigned>(verts.size() / FLOATS_PER_VERTEX);
        addVertex(p0, fn, glm::vec2(crackAmount, tip0));
        addVertex(p1, fn, glm::vec2(crackAmount, tip1));
        addVertex(p2, fn, glm::vec2(crackAmount, tip2));
        idx.insert(idx.end(), { base, base + 1, base + 2 });
    }

    void addQuad(
        const glm::vec3& p0, const glm::vec3& p1, const glm::vec3& p2, const glm::vec3& p3,
        float crackAmount, float tip0, float tip1, float tip2, float tip3)
    {
        glm::vec3 fn = glm::cross(p1 - p0, p2 - p0);
        const float len = glm::length(fn);
        fn = len > 1e-6f ? (fn / len) : glm::vec3(0.0f, 1.0f, 0.0f);
        const unsigned base = static_cast<unsigned>(verts.size() / FLOATS_PER_VERTEX);
        addVertex(p0, fn, glm::vec2(crackAmount, tip0));
        addVertex(p1, fn, glm::vec2(crackAmount, tip1));
        addVertex(p2, fn, glm::vec2(crackAmount, tip2));
        addVertex(p3, fn, glm::vec2(crackAmount, tip3));
        idx.insert(idx.end(), { base, base + 1, base + 2, base, base + 2, base + 3 });
    }
};

// Construye la lanza de cristal de 6 caras (orientada hacia +Z) con punta alargada, cola facetada y aletas laterales
MeshId buildIceLanceBodyMesh(MeshLibrary& meshes) {
    MeshBuilder b;
    constexpr int SIDES = 6;
    constexpr float CRACK = 0.6f;

    // Cuerpo principal (basado en body_length = 1.68, body_radius = 0.15225, escalado a la arena de BattleMage)
    const glm::vec3 tailTip(0.0f, 0.0f, -1.05f);
    const glm::vec3 headTip(0.0f, 0.0f,  1.45f);
    std::array<glm::vec3, SIDES> rearRing;
    std::array<glm::vec3, SIDES> midRing;
    std::array<glm::vec3, SIDES> frontRing;

    for (int k = 0; k < SIDES; ++k) {
        const float a = GX_TAU * static_cast<float>(k) / static_cast<float>(SIDES);
        const float ca = std::cos(a);
        const float sa = std::sin(a);
        rearRing[k]  = glm::vec3(ca * 0.20f, sa * 0.20f, -0.45f);
        midRing[k]   = glm::vec3(ca * 0.27f, sa * 0.27f,  0.05f);
        frontRing[k] = glm::vec3(ca * 0.19f, sa * 0.19f,  0.68f);
    }

    for (int k = 0; k < SIDES; ++k) {
        const int k2 = (k + 1) % SIDES;
        // Cono trasero (cola del cristal)
        b.addTriangle(tailTip, rearRing[k2], rearRing[k], CRACK, 0.85f, 0.20f, 0.20f);
        // Tramo trasero-medio
        b.addQuad(rearRing[k], rearRing[k2], midRing[k2], midRing[k], CRACK, 0.20f, 0.20f, 0.40f, 0.40f);
        // Tramo medio-delantero
        b.addQuad(midRing[k], midRing[k2], frontRing[k2], frontRing[k], CRACK, 0.40f, 0.40f, 0.68f, 0.68f);
        // Punta delantera de la lanza
        b.addTriangle(frontRing[k], frontRing[k2], headTip, CRACK, 0.68f, 0.68f, 1.0f);
    }

    // 4 puas laterales de cristal adheridas al collar de la lanza para una silueta mas agresiva
    for (int f = 0; f < 4; ++f) {
        const float a = GX_TAU * static_cast<float>(f) / 4.0f + 0.35f;
        const glm::vec3 dir(std::cos(a), std::sin(a), 0.0f);
        const glm::vec3 side(-dir.y, dir.x, 0.0f);
        const glm::vec3 b0 = dir * 0.14f + glm::vec3(0.0f, 0.0f, -0.42f);
        const glm::vec3 b1 = dir * 0.18f + side * 0.09f + glm::vec3(0.0f, 0.0f, -0.12f);
        const glm::vec3 b2 = dir * 0.18f - side * 0.09f + glm::vec3(0.0f, 0.0f, -0.12f);
        const glm::vec3 barbTip = dir * 0.42f + glm::vec3(0.0f, 0.0f, -0.58f);
        const glm::vec3 fwdTip  = dir * 0.36f + glm::vec3(0.0f, 0.0f,  0.42f);

        b.addTriangle(b0, b1, barbTip, CRACK, 0.3f, 0.4f, 0.95f);
        b.addTriangle(b2, b0, barbTip, CRACK, 0.4f, 0.3f, 0.95f);
        b.addTriangle(b1, b2, fwdTip,  CRACK, 0.4f, 0.4f, 0.92f);
        b.addTriangle(b2, b1, barbTip, CRACK, 0.4f, 0.4f, 0.95f);
    }

    return meshes.add("glacilux_ice_lance_body", b.verts, b.idx);
}

// Prisma apuntado de 5 caras para la corona de impacto (GlaciluxMeshes.surface_prisms)
MeshId buildCrownSpikeMesh(MeshLibrary& meshes) {
    MeshBuilder b;
    constexpr int SIDES = 5;
    constexpr float CRACK = 0.4f;
    std::array<glm::vec3, SIDES> baseRing;
    std::array<glm::vec3, SIDES> midRing;

    for (int k = 0; k < SIDES; ++k) {
        const float a = GX_TAU * static_cast<float>(k) / static_cast<float>(SIDES);
        baseRing[k] = glm::vec3(std::cos(a), 0.0f, std::sin(a));
        midRing[k]  = glm::vec3(std::cos(a) * 0.74f, 0.58f, std::sin(a) * 0.74f);
    }
    const glm::vec3 tip(0.15f, 1.0f, 0.05f);

    for (int k = 0; k < SIDES; ++k) {
        const int k2 = (k + 1) % SIDES;
        b.addQuad(baseRing[k], midRing[k], midRing[k2], baseRing[k2], CRACK, 0.0f, 0.58f, 0.58f, 0.0f);
        b.addTriangle(midRing[k], tip, midRing[k2], CRACK, 0.58f, 1.0f, 0.58f);
    }
    return meshes.add("glacilux_crown_spike", b.verts, b.idx);
}

// Fragmento irregular de 6 caras (GlaciluxMeshes._emit_box con jitter)
MeshId buildShardBoxMesh(MeshLibrary& meshes) {
    MeshBuilder b;
    constexpr float CRACK = 0.35f;
    const std::array<glm::vec3, 8> c = {
        glm::vec3(-0.56f, -0.44f, -0.48f),
        glm::vec3( 0.52f, -0.52f, -0.42f),
        glm::vec3( 0.46f,  0.55f, -0.54f),
        glm::vec3(-0.48f,  0.46f, -0.44f),
        glm::vec3(-0.45f, -0.53f,  0.54f),
        glm::vec3( 0.58f, -0.46f,  0.48f),
        glm::vec3( 0.51f,  0.49f,  0.52f),
        glm::vec3(-0.54f,  0.52f,  0.45f)
    };
    const int faces[6][4] = {
        {0, 3, 2, 1},
        {4, 5, 6, 7},
        {0, 1, 5, 4},
        {3, 7, 6, 2},
        {0, 4, 7, 3},
        {1, 2, 6, 5}
    };
    for (int f = 0; f < 6; ++f) {
        b.addQuad(
            c[faces[f][0]], c[faces[f][1]], c[faces[f][2]], c[faces[f][3]],
            CRACK, 0.35f, 0.75f, 0.85f, 0.45f
        );
    }
    return meshes.add("glacilux_shard_box", b.verts, b.idx);
}

// Fragmento en forma de cuna triangular (GlaciluxMeshes._emit_wedge)
MeshId buildShardWedgeMesh(MeshLibrary& meshes) {
    MeshBuilder b;
    constexpr float CRACK = 0.35f;
    const std::array<glm::vec3, 3> top = {
        glm::vec3( 0.55f,  0.58f,  0.08f),
        glm::vec3(-0.32f,  0.52f,  0.48f),
        glm::vec3(-0.28f,  0.62f, -0.52f)
    };
    const std::array<glm::vec3, 3> bot = {
        glm::vec3( 0.62f, -0.56f,  0.05f),
        glm::vec3(-0.38f, -0.60f,  0.54f),
        glm::vec3(-0.34f, -0.52f, -0.58f)
    };
    b.addTriangle(top[0], top[1], top[2], CRACK, 0.85f, 0.85f, 0.85f);
    b.addTriangle(bot[0], bot[2], bot[1], CRACK, 0.25f, 0.25f, 0.25f);
    for (int k = 0; k < 3; ++k) {
        const int k2 = (k + 1) % 3;
        b.addQuad(bot[k], bot[k2], top[k2], top[k], CRACK, 0.25f, 0.25f, 0.85f, 0.85f);
    }
    return meshes.add("glacilux_shard_wedge", b.verts, b.idx);
}

// Quad plano en XZ (y = 0) para el parche de escarcha sobre superficies
MeshId buildFrostQuadMesh(MeshLibrary& meshes) {
    MeshBuilder b;
    const glm::vec3 n(0.0f, 1.0f, 0.0f);
    b.addVertex(glm::vec3(-1.0f, 0.0f, -1.0f), n, glm::vec2(0.0f, 0.0f));
    b.addVertex(glm::vec3( 1.0f, 0.0f, -1.0f), n, glm::vec2(1.0f, 0.0f));
    b.addVertex(glm::vec3( 1.0f, 0.0f,  1.0f), n, glm::vec2(1.0f, 1.0f));
    b.addVertex(glm::vec3(-1.0f, 0.0f,  1.0f), n, glm::vec2(0.0f, 1.0f));
    b.idx = { 0, 2, 1, 0, 3, 2, 0, 1, 2, 0, 2, 3 };
    return meshes.add("glacilux_frost_quad", b.verts, b.idx);
}

// Quad camera-facing en XY [-0.5, 0.5] para niebla fria y sparkles
MeshId buildBillboardQuadMesh(MeshLibrary& meshes, const std::string& name) {
    MeshBuilder b;
    const glm::vec3 n(0.0f, 0.0f, 1.0f);
    b.addVertex(glm::vec3(-0.5f, -0.5f, 0.0f), n, glm::vec2(0.0f, 0.0f));
    b.addVertex(glm::vec3( 0.5f, -0.5f, 0.0f), n, glm::vec2(1.0f, 0.0f));
    b.addVertex(glm::vec3( 0.5f,  0.5f, 0.0f), n, glm::vec2(1.0f, 1.0f));
    b.addVertex(glm::vec3(-0.5f,  0.5f, 0.0f), n, glm::vec2(0.0f, 1.0f));
    b.idx = { 0, 1, 2, 0, 2, 3 };
    return meshes.add(name, b.verts, b.idx);
}

// Esfera UV para el nucleo Core del proyectil de fuego (sp_orb.gdshader)
MeshId buildFireOrbMesh(MeshLibrary& meshes) {
    MeshBuilder b;
    constexpr int RINGS = 12;
    constexpr int SEGMENTS = 20;
    for (int r = 0; r <= RINGS; ++r) {
        const float v = static_cast<float>(r) / static_cast<float>(RINGS);
        const float phi = v * GX_PI;
        const float sp = std::sin(phi);
        const float cp = std::cos(phi);
        for (int s = 0; s <= SEGMENTS; ++s) {
            const float u = static_cast<float>(s) / static_cast<float>(SEGMENTS);
            const float theta = u * GX_TAU;
            const glm::vec3 n(sp * std::cos(theta), cp, sp * std::sin(theta));
            b.addVertex(n, n, glm::vec2(u, v));
        }
    }
    const int stride = SEGMENTS + 1;
    for (int r = 0; r < RINGS; ++r) {
        for (int s = 0; s < SEGMENTS; ++s) {
            const unsigned i0 = static_cast<unsigned>(r * stride + s);
            const unsigned i1 = i0 + 1;
            const unsigned i2 = static_cast<unsigned>((r + 1) * stride + s);
            const unsigned i3 = i2 + 1;
            b.idx.insert(b.idx.end(), { i0, i2, i1, i1, i2, i3 });
        }
    }
    return meshes.add("reeboo_fire_orb", b.verts, b.idx);
}

// Geometria low-poly exacta de rock.obj (Lowpoly Nature & Earth VFX, Copyright (c) 2026 Laonion)
MeshId buildEarthRockMesh(MeshLibrary& meshes) {
    MeshBuilder b;
    const std::array<glm::vec3, 12> v = {
        glm::vec3(-0.656171f,  0.764429f,  0.000000f),
        glm::vec3(-0.839768f,  0.000000f,  0.467104f),
        glm::vec3( 0.000000f,  0.352345f,  0.712632f),
        glm::vec3( 0.529066f,  0.616354f,  0.000000f),
        glm::vec3( 0.000000f,  0.309535f, -0.626047f),
        glm::vec3(-1.042252f,  0.000000f, -0.579732f),
        glm::vec3( 0.871583f,  0.000000f,  0.484801f),
        glm::vec3( 0.000000f, -0.401283f,  0.811612f),
        glm::vec3(-0.665942f, -0.775812f,  0.000000f),
        glm::vec3( 0.000000f, -0.442522f, -0.895019f),
        glm::vec3( 1.027685f,  0.000000f, -0.571630f),
        glm::vec3( 0.402325f, -0.468703f,  0.000000f)
    };
    const int faces[20][3] = {
        {0, 1, 2}, {0, 2, 3}, {0, 3, 4}, {0, 4, 5}, {0, 5, 1},
        {3, 2, 6}, {2, 1, 7}, {1, 5, 8}, {5, 4, 9}, {4, 3, 10},
        {11, 6, 7}, {11, 7, 8}, {11, 8, 9}, {11, 9, 10}, {11, 10, 6},
        {7, 6, 2}, {8, 7, 1}, {9, 8, 5}, {10, 9, 4}, {6, 10, 3}
    };
    for (int f = 0; f < 20; ++f) {
        b.addTriangle(v[faces[f][0]], v[faces[f][1]], v[faces[f][2]], 0.0f, 0.5f, 0.5f, 0.5f);
    }
    return meshes.add("lowpoly_earth_rock", b.verts, b.idx);
}

// Billboard libre orientado en GPU hacia la camara activa de cada render pass (iModel[0][3] = 1.0)
glm::mat4 makeBillboardMatrix(
    const glm::vec3& pos,
    const glm::vec3& camRight,
    const glm::vec3& camUp,
    const glm::vec3& camForward,
    float size)
{
    glm::mat4 m(1.0f);
    m[0] = glm::vec4(camRight * size, 1.0f);   // w = 1.0 -> modo billboard libre/rotado en vertex shader
    m[1] = glm::vec4(camUp * size, size);      // w = cos(0) * size
    m[2] = glm::vec4(camForward * size, 0.0f); // w = sin(0) * size
    m[3] = glm::vec4(pos, 1.0f);
    return m;
}

// Billboard rotado en el plano de la camara activa en GPU (facing == 0 en sp_particle.gdshaderinc)
glm::mat4 makeRotatedBillboardMatrix(
    const glm::vec3& pos,
    const glm::vec3& camRight,
    const glm::vec3& camUp,
    const glm::vec3& camForward,
    float size,
    float angleRad)
{
    const float c = std::cos(angleRad);
    const float s = std::sin(angleRad);
    const glm::vec3 r = (camRight * c + camUp * s) * size;
    const glm::vec3 u = (-camRight * s + camUp * c) * size;
    glm::mat4 m(1.0f);
    m[0] = glm::vec4(r, 1.0f);                 // w = 1.0 -> modo billboard libre/rotado en vertex shader
    m[1] = glm::vec4(u, c * size);             // w = cos(angle) * size
    m[2] = glm::vec4(camForward * size, s * size); // w = sin(angle) * size
    m[3] = glm::vec4(pos, 1.0f);
    return m;
}

// Billboard estirado a lo largo de un eje 3D y orientado hacia cada camara en GPU (iModel[0][3] = 2.0)
glm::mat4 makeAlignedBillboardMatrix(
    const glm::vec3& pos,
    const glm::vec3& axisDir,
    const glm::vec3& camPos,
    const glm::vec3& camRight,
    float width,
    float length)
{
    const float axLen = glm::length(axisDir);
    const glm::vec3 axis = axLen > 0.0001f ? (axisDir / axLen) : glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::vec3 toCam = glm::length(camPos - pos) > 0.0001f
        ? glm::normalize(camPos - pos)
        : glm::vec3(0.0f, 0.0f, 1.0f);
    glm::vec3 side = glm::cross(axis, toCam);
    const float sideLen = glm::length(side);
    side = sideLen > 0.0001f ? (side / sideLen) : camRight;
    const glm::vec3 fwd = glm::cross(side, axis);
    glm::mat4 m(1.0f);
    m[0] = glm::vec4(side * width, 2.0f);      // w = 2.0 -> modo billboard alineado a eje 3D en vertex shader
    m[1] = glm::vec4(axis, length);            // xyz = eje 3D normalizado, w = length
    m[2] = glm::vec4(fwd * width, width);      // w = width
    m[3] = glm::vec4(pos, 1.0f);
    return m;
}

// Reconstruye el vector de direccion 3D a partir de (pitch = rot.x, yaw = rot.y) grabados en el replay
glm::vec3 directionFromPitchYaw(const glm::vec3& rot) {
    const float cp = std::cos(rot.x);
    const glm::vec3 d(std::sin(rot.y) * cp, -std::sin(rot.x), std::cos(rot.y) * cp);
    return glm::length(d) > 0.0001f ? glm::normalize(d) : glm::vec3(0.0f, 0.0f, 1.0f);
}

// Desplazamiento con amortiguamiento exponencial (damping de ParticleProcessMaterial en Godot)
float dampedDistance(float speed, float damping, float age) {
    if (damping <= 0.001f) return speed * age;
    return speed * (1.0f - std::exp(-damping * age)) / damping;
}

// Rampa de color de llamas de REEBOO (amarillo-blanco -> naranja intenso -> rojo brasa)
glm::vec3 evalFireFlameRamp(float u, float seedFrac) {
    u = gx_clamp(u, 0.0f, 1.0f);
    glm::vec3 c;
    if (u < 0.30f) {
        c = glm::mix(glm::vec3(1.0f, 0.94f, 0.72f), glm::vec3(1.0f, 0.62f, 0.18f), u / 0.30f);
    } else if (u < 0.70f) {
        c = glm::mix(glm::vec3(1.0f, 0.62f, 0.18f), glm::vec3(0.95f, 0.26f, 0.04f), (u - 0.30f) / 0.40f);
    } else {
        c = glm::mix(glm::vec3(0.95f, 0.26f, 0.04f), glm::vec3(0.45f, 0.05f, 0.01f), (u - 0.70f) / 0.30f);
    }
    // Codifica una pequena variacion de semilla en B sin alterar el tono visual
    c.b = gx_clamp(c.b + seedFrac * 0.04f, 0.0f, 1.0f);
    return c;
}

// Direccion determinista dentro de un cono alrededor de `axis` (GlaciluxSamples.in_cone)
glm::vec3 sampleDirectionInCone(int index, const glm::vec3& axis, float degrees, float seedSalt) {
    const glm::mat3 basis = gx_basis_from_normal(axis);
    const float h1 = gx_hash11(static_cast<float>(index) * 1.37f + seedSalt);
    const float h2 = gx_hash11(static_cast<float>(index) * 2.71f + seedSalt + 11.0f);
    const float cosMin = std::cos(glm::radians(gx_clamp(degrees, 1.0f, 360.0f) * 0.5f));
    const float cz = 1.0f + (cosMin - 1.0f) * h1;
    const float sz = std::sqrt((std::max)(1.0f - cz * cz, 0.0f));
    const float a  = h2 * GX_TAU;
    const glm::vec3 localDir(std::cos(a) * sz, cz, std::sin(a) * sz);
    return glm::normalize(basis * localDir);
}

// Matriz de una malla con su eje local +Y alineado con `axis` (esfera de aire con las corrientes rodeando el vuelo)
glm::mat4 makeAxisAlignedMatrix(const glm::vec3& pos, const glm::vec3& axis, float scale) {
    const glm::mat3 b = gx_basis_from_normal(axis);
    glm::mat4 m(1.0f);
    m[0] = glm::vec4(b[0] * scale, 0.0f);
    m[1] = glm::vec4(b[1] * scale, 0.0f);
    m[2] = glm::vec4(b[2] * scale, 0.0f);
    m[3] = glm::vec4(pos, 1.0f);
    return m;
}

// Calcula la posicion y orientacion para decals planos de impacto (escarcha, quemaduras, anillos, crateres).
// Si el impacto ocurre sobre el suelo (normal +Y), mantiene la superficie real; si impacta contra un personaje
// (normal horizontal), proyecta el decal sobre el suelo debajo del impacto para evitar planos verticales flotando en el aire.
bool resolveImpactDecalSurface(
    const glm::vec3& impactPos,
    const glm::vec3& impactNormal,
    float lift,
    glm::vec3& outPos,
    glm::mat3& outBasis,
    glm::vec3& outNormal)
{
    if (impactNormal.y >= 0.65f) {
        outNormal = impactNormal;
        outBasis = gx_basis_from_normal(impactNormal);
        outPos = impactPos + impactNormal * lift;
        return true;
    }
    if (impactPos.y > 2.6f) {
        return false;
    }
    outNormal = glm::vec3(0.0f, 1.0f, 0.0f);
    outBasis = glm::mat3(1.0f);
    outPos = glm::vec3(impactPos.x, lift, impactPos.z);
    return true;
}

} // namespace

void IceLanceVFX::init(MeshLibrary& meshes, const TextureLibrary& textures, MaterialLibrary& matLib) {
    m_whiteTexture    = textures.white();

    Material whiteMat;
    whiteMat.name = "vfx_white";
    whiteMat.albedoTexture = m_whiteTexture;
    whiteMat.albedoColor = glm::vec4(1.0f);
    whiteMat.emissive = glm::vec3(0.0f);
    whiteMat.roughness = 1.0f;
    whiteMat.metallic = 0.0f;
    whiteMat.opacity = 1.0f;

    m_whiteMaterial = matLib.add(whiteMat, "vfx/white");

    // Orden de creacion: primero opacos (kind=2), luego transparentes en orden de prioridad
    m_lanceBodyMesh   = buildIceLanceBodyMesh(meshes);
    m_crownSpikeMesh  = buildCrownSpikeMesh(meshes);
    m_shardBoxMesh    = buildShardBoxMesh(meshes);
    m_shardWedgeMesh  = buildShardWedgeMesh(meshes);
    m_frostQuadMesh   = buildFrostQuadMesh(meshes);
    m_mistQuadMesh    = buildBillboardQuadMesh(meshes, "glacilux_mist_quad");
    m_sparkleQuadMesh = buildBillboardQuadMesh(meshes, "glacilux_sparkle_quad");

    // Meshes compartidos para Fire VFX (REEBOO Stylized Projectiles) en orden de renderizado:
    // Decals de superficie -> Humo -> Nucleo Orb 3D -> Llamas/Trail -> Flash/Brasas
    m_fireDecalMesh   = buildFrostQuadMesh(meshes);
    m_fireSmokeMesh   = buildBillboardQuadMesh(meshes, "reeboo_fire_smoke_quad");
    m_fireOrbMesh     = buildFireOrbMesh(meshes);
    m_fireFlameMesh   = buildBillboardQuadMesh(meshes, "reeboo_fire_flame_quad");
    m_fireFlashMesh   = buildBillboardQuadMesh(meshes, "reeboo_fire_flash_quad");
    m_earthRockMesh   = buildEarthRockMesh(meshes);
    
    m_daggerTexture = const_cast<TextureLibrary&>(textures).load("assets/dagger/throwing-knife_body_basecolor.jpg");

    if (m_daggerTexture == 0) {
        m_daggerTexture = m_whiteTexture;
    }
    
    Material daggerMat;

    daggerMat.name = "vfx_dagger";
    daggerMat.albedoTexture = m_daggerTexture;
    daggerMat.albedoColor = glm::vec4(1.0f);
    daggerMat.emissive = glm::vec3(0.0f);
    daggerMat.roughness = 0.8f;
    daggerMat.metallic = 0.0f;
    daggerMat.opacity = 1.0f;

    m_daggerMaterial = matLib.add(daggerMat, "vfx/dagger");

    Material bombMat;
    bombMat.name = "vfx_bomb";
    bombMat.albedoTexture = m_whiteTexture;
    bombMat.albedoColor = glm::vec4(0.14f, 0.15f, 0.18f, 1.0f);
    bombMat.emissive = glm::vec3(0.0f);
    bombMat.roughness = 0.35f;
    bombMat.metallic = 0.78f;
    bombMat.opacity = 1.0f;
    m_bombMaterial = matLib.add(bombMat, "vfx/bomb");

    // Geometria procedural del cuello y mecha de la bomba clasica (cartoon/fantasia)
    auto addCylinderSegment = [](std::vector<float>& v, std::vector<uint32_t>& idx,
        const glm::vec3& p0, const glm::vec3& p1, float r0, float r1, int segs) {
        glm::vec3 axis = p1 - p0;
        float len = glm::length(axis);
        if (len < 1e-5f) return;
        glm::vec3 up = axis / len;
        glm::vec3 ref = (std::abs(up.y) > 0.9f) ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
        glm::vec3 right = glm::normalize(glm::cross(ref, up));
        glm::vec3 fwd = glm::normalize(glm::cross(up, right));
        uint32_t base = static_cast<uint32_t>(v.size() / 8);
        for (int i = 0; i <= segs; ++i) {
            float a = GX_TAU * static_cast<float>(i) / static_cast<float>(segs);
            glm::vec3 n = std::cos(a) * right + std::sin(a) * fwd;
            glm::vec3 b0 = p0 + n * r0;
            glm::vec3 b1 = p1 + n * r1;
            float u = static_cast<float>(i) / static_cast<float>(segs);
            v.insert(v.end(), { b0.x, b0.y, b0.z, n.x, n.y, n.z, u, 0.0f });
            v.insert(v.end(), { b1.x, b1.y, b1.z, n.x, n.y, n.z, u, 1.0f });
        }
        for (int i = 0; i < segs; ++i) {
            uint32_t i0 = base + i * 2;
            idx.insert(idx.end(), { i0, i0 + 1, i0 + 2, i0 + 1, i0 + 3, i0 + 2 });
        }
    };
    {
        std::vector<float> v; std::vector<uint32_t> idx;
        addCylinderSegment(v, idx, glm::vec3(0.0f, 0.86f, 0.0f), glm::vec3(0.0f, 1.12f, 0.0f), 0.30f, 0.28f, 14);
        m_bombNeckMesh = meshes.add("bomb_neck_procedural", v, idx);
    }
    {
        std::vector<float> v; std::vector<uint32_t> idx;
        addCylinderSegment(v, idx, glm::vec3(0.0f, 1.10f, 0.0f), glm::vec3(0.0f, 1.32f, 0.08f), 0.065f, 0.055f, 10);
        addCylinderSegment(v, idx, glm::vec3(0.0f, 1.32f, 0.08f), glm::vec3(0.0f, 1.48f, 0.22f), 0.055f, 0.042f, 10);
        m_bombFuseMesh = meshes.add("bomb_fuse_procedural", v, idx);
    }

    // Malla 3D multicapa para fire_wall: 3 laminas longitudinales en Z + 5 laminas cruzadas en X
    // dentro de [-0.5, +0.5] x [0, 1] x [-0.5, +0.5] para visibilidad desde cualquier angulo y camara.
    {
        std::vector<float> v; std::vector<uint32_t> idx;
        auto addWallQuad = [&](const glm::vec3& p0, const glm::vec3& p1, const glm::vec3& p2, const glm::vec3& p3, const glm::vec3& n) {
            uint32_t base = static_cast<uint32_t>(v.size() / 8);
            v.insert(v.end(), { p0.x, p0.y, p0.z, n.x, n.y, n.z, 0.0f, 0.0f });
            v.insert(v.end(), { p1.x, p1.y, p1.z, n.x, n.y, n.z, 1.0f, 0.0f });
            v.insert(v.end(), { p2.x, p2.y, p2.z, n.x, n.y, n.z, 1.0f, 1.0f });
            v.insert(v.end(), { p3.x, p3.y, p3.z, n.x, n.y, n.z, 0.0f, 1.0f });
            idx.insert(idx.end(), { base, base + 1, base + 2, base, base + 2, base + 3 });
        };
        const float zLayers[] = { -0.34f, 0.0f, 0.34f };
        for (float z : zLayers) {
            addWallQuad({ -0.5f, 0.0f, z }, { 0.5f, 0.0f, z }, { 0.5f, 1.0f, z }, { -0.5f, 1.0f, z }, { 0.0f, 0.0f, 1.0f });
        }
        const float xCross[] = { -0.36f, -0.18f, 0.0f, 0.18f, 0.36f };
        for (float x : xCross) {
            addWallQuad({ x - 0.06f, 0.0f, -0.45f }, { x + 0.06f, 0.0f, 0.45f }, { x + 0.06f, 1.0f, 0.45f }, { x - 0.06f, 1.0f, -0.45f }, { 1.0f, 0.0f, 0.0f });
        }
        m_fireWallMesh = meshes.add("fire_wall_3d_multilayer", v, idx);
    }

    // Malla 3D procedural de embudo para tornado (r(y) = rBase + (rTop - rBase) * pow(y, 1.38))
    // Altura normalizada y in [0, 1], radio superior normalizado = 1.0, doble cara para cualquier camara.
    {
        constexpr int RINGS = 18;
        constexpr int SEGS  = 28;
        constexpr float R_BASE = 0.14f;
        constexpr float R_TOP  = 1.00f;
        std::vector<float> v;
        std::vector<uint32_t> idx;
        v.reserve((RINGS + 1) * (SEGS + 1) * 8);
        idx.reserve(RINGS * SEGS * 12);

        auto funnelRadius = [](float y) -> float {
            const float baseR = R_BASE + (R_TOP - R_BASE) * std::pow(y, 1.38f);
            // Variacion organica sutil de anchura a distintas alturas
            return baseR * (1.0f + 0.055f * std::sin(y * 3.0f * GX_PI));
        };

        for (int iy = 0; iy <= RINGS; ++iy) {
            const float y = static_cast<float>(iy) / static_cast<float>(RINGS);
            const float r = funnelRadius(y);
            const float dy = 0.01f;
            const float dr = (funnelRadius(gx_clamp(y + dy, 0.0f, 1.0f)) - funnelRadius(gx_clamp(y - dy, 0.0f, 1.0f))) / (2.0f * dy);
            for (int is = 0; is <= SEGS; ++is) {
                const float u = static_cast<float>(is) / static_cast<float>(SEGS);
                const float theta = u * GX_TAU;
                const float ct = std::cos(theta);
                const float st = std::sin(theta);
                const glm::vec3 n = glm::normalize(glm::vec3(ct, -dr * 0.45f, st));
                v.insert(v.end(), { r * ct, y, r * st, n.x, n.y, n.z, u, y });
            }
        }
        const uint32_t stride = static_cast<uint32_t>(SEGS + 1);
        for (int iy = 0; iy < RINGS; ++iy) {
            for (int is = 0; is < SEGS; ++is) {
                const uint32_t a = static_cast<uint32_t>(iy) * stride + static_cast<uint32_t>(is);
                const uint32_t b = a + 1;
                const uint32_t c = a + stride;
                const uint32_t d = c + 1;
                // Cara exterior e interior para visibilidad completa desde cualquier perspectiva
                idx.insert(idx.end(), { a, b, d, a, d, c });
                idx.insert(idx.end(), { a, d, b, a, c, d });
            }
        }
        m_tornadoFunnelMesh = meshes.add("tornado_funnel_3d", v, idx);
    }

    // Malla 3D procedural de corriente/banda helicoidal ascendente alrededor del embudo
    // theta(y) = 2.2 * TAU * y, r(y) = 0.18 + 0.88 * pow(y, 1.32), doble cara.
    {
        constexpr int STEPS = 48;
        constexpr float TURNS = 2.20f;
        constexpr float BAND_HALF_H = 0.068f;
        std::vector<float> v;
        std::vector<uint32_t> idx;
        v.reserve((STEPS + 1) * 2 * 8);
        idx.reserve(STEPS * 12);

        for (int i = 0; i <= STEPS; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(STEPS);
            const float yCenter = 0.04f + t * 0.92f;
            const float theta = t * TURNS * GX_TAU;
            const float r = 0.18f + 0.88f * std::pow(yCenter, 1.32f);
            // Afinamiento suave en ambos extremos de la banda
            const float halfH = BAND_HALF_H * std::pow((std::max)(0.0f, std::sin(t * GX_PI)), 0.65f) * (0.65f + 0.55f * yCenter);
            const float ct = std::cos(theta);
            const float st = std::sin(theta);
            const glm::vec3 n = glm::normalize(glm::vec3(ct, 0.18f, st));

            const float yLow  = gx_clamp(yCenter - halfH, 0.0f, 1.0f);
            const float yHigh = gx_clamp(yCenter + halfH, 0.0f, 1.0f);
            const float rLow  = r * 0.97f;
            const float rHigh = r * 1.03f;

            v.insert(v.end(), { rLow  * ct, yLow,  rLow  * st, n.x, n.y, n.z, t, 0.0f });
            v.insert(v.end(), { rHigh * ct, yHigh, rHigh * st, n.x, n.y, n.z, t, 1.0f });
        }
        for (int i = 0; i < STEPS; ++i) {
            const uint32_t a = static_cast<uint32_t>(i * 2);
            const uint32_t b = a + 1;
            const uint32_t c = a + 2;
            const uint32_t d = a + 3;
            idx.insert(idx.end(), { a, c, d, a, d, b });
            idx.insert(idx.end(), { a, d, c, a, b, d });
        }
        m_tornadoRibbonMesh = meshes.add("tornado_helix_ribbon_3d", v, idx);
    }

    // Malla 3D de roca volcanica esculpida con placas tectonicas Voronoi y crateres
    // (adaptada de createHeroMeteorGeometry en Meteor Strike, 00GameDevs, MIT)
    {
        constexpr int LAT = 18;
        constexpr int LON = 26;
        constexpr int PLATE_COUNT = 14;
        glm::vec3 plateDirs[PLATE_COUNT];
        float plateHeights[PLATE_COUNT];
        const float goldenAngle = GX_PI * (3.0f - std::sqrt(5.0f));
        for (int k = 0; k < PLATE_COUNT; ++k) {
            const float y = 1.0f - (static_cast<float>(k) / 13.0f) * 2.0f;
            const float r = std::sqrt((std::max)(0.0f, 1.0f - y * y));
            const float theta = goldenAngle * static_cast<float>(k);
            const float jx = (gx_hash11(static_cast<float>(k) * 7.13f + 1.0f) - 0.5f) * 0.34f;
            const float jy = (gx_hash11(static_cast<float>(k) * 11.71f + 2.0f) - 0.5f) * 0.34f;
            const float jz = (gx_hash11(static_cast<float>(k) * 17.37f + 3.0f) - 0.5f) * 0.34f;
            plateDirs[k] = glm::normalize(glm::vec3(std::cos(theta) * r + jx, y + jy, std::sin(theta) * r + jz));
            plateHeights[k] = 0.94f + gx_hash11(static_cast<float>(k) * 23.11f) * 0.18f;
        }

        std::vector<float> v;
        std::vector<uint32_t> idx;
        v.reserve((LAT + 1) * (LON + 1) * 8);
        idx.reserve(LAT * LON * 6);
        for (int il = 0; il <= LAT; ++il) {
            const float vf = static_cast<float>(il) / static_cast<float>(LAT);
            const float phi = vf * GX_PI;
            const float sp = std::sin(phi);
            const float cp = std::cos(phi);
            for (int io = 0; io <= LON; ++io) {
                const float uf = static_cast<float>(io) / static_cast<float>(LON);
                const float theta = uf * GX_TAU;
                const glm::vec3 d(sp * std::cos(theta), cp, sp * std::sin(theta));

                float d1 = 99.0f, d2 = 99.0f;
                int best = 0;
                for (int k = 0; k < PLATE_COUNT; ++k) {
                    const float dist = glm::length(d - plateDirs[k]);
                    if (dist < d1) { d2 = d1; d1 = dist; best = k; }
                    else if (dist < d2) { d2 = dist; }
                }
                const float crevice = gx_clamp(1.0f - (d2 - d1) / 0.16f, 0.0f, 1.0f);
                const float creviceCurve = crevice * crevice * (3.0f - 2.0f * crevice);
                const float crag = (std::abs(std::sin(d.x * 4.7f + d.y * 3.1f - d.z * 2.4f)) - 0.5f) * 0.09f
                                 + (std::abs(std::cos(d.y * 6.3f - d.z * 5.2f + d.x * 3.8f)) - 0.5f) * 0.055f;
                const float rScale = gx_clamp(plateHeights[best] + crag - creviceCurve * 0.20f, 0.68f, 1.24f);
                const glm::vec3 p(d.x * rScale * 1.05f, d.y * rScale * 1.08f, d.z * rScale * 0.96f);
                const glm::vec3 n = glm::normalize(d);
                v.insert(v.end(), { p.x, p.y, p.z, n.x, n.y, n.z, uf, vf });
            }
        }
        const uint32_t stride = static_cast<uint32_t>(LON + 1);
        for (int il = 0; il < LAT; ++il) {
            for (int io = 0; io < LON; ++io) {
                const uint32_t a = static_cast<uint32_t>(il) * stride + static_cast<uint32_t>(io);
                const uint32_t b = a + 1;
                const uint32_t c = a + stride;
                const uint32_t d = c + 1;
                idx.insert(idx.end(), { a, c, b, b, c, d });
            }
        }
        m_meteorRockMesh = meshes.add("meteor_hero_rock_3d", v, idx);
    }

    // Malla 3D de cono de llamas Mach (fluted) orientado a lo largo de -Z (opuesto a direccion de vuelo +Z)
    // Adaptada de createMachConeGeometry en Meteor Strike (00GameDevs, MIT)
    {
        constexpr int RAD_SEGS = 32;
        constexpr int H_SEGS   = 16;
        std::vector<float> v;
        std::vector<uint32_t> idx;
        v.reserve((H_SEGS + 1) * (RAD_SEGS + 1) * 8);
        idx.reserve(H_SEGS * RAD_SEGS * 12);

        for (int j = 0; j <= H_SEGS; ++j) {
            const float t = static_cast<float>(j) / static_cast<float>(H_SEGS);
            const float z = 0.35f - t * 5.8f; // envuelve la punta (+0.35) y se extiende detras (-5.45)
            const float env = (1.0f - std::pow(t, 1.25f)) * (0.86f + 0.34f * std::sin((std::min)(1.0f, t * 2.4f) * (GX_PI * 0.5f)));
            const float baseR = (std::max)(0.05f, 1.15f * env);
            const float fluteAmp = 0.16f * std::sin(t * GX_PI) * (1.0f - t * 0.3f);
            for (int i = 0; i <= RAD_SEGS; ++i) {
                const float u = static_cast<float>(i) / static_cast<float>(RAD_SEGS);
                const float theta = u * GX_TAU;
                const float r = baseR * (1.0f + fluteAmp * std::cos(theta * 6.0f + t * 4.2f));
                const float ct = std::cos(theta);
                const float st = std::sin(theta);
                const glm::vec3 n = glm::normalize(glm::vec3(ct, st, 0.25f));
                v.insert(v.end(), { r * ct, r * st, z, n.x, n.y, n.z, u, t });
            }
        }
        const uint32_t stride = static_cast<uint32_t>(RAD_SEGS + 1);
        for (int j = 0; j < H_SEGS; ++j) {
            for (int i = 0; i < RAD_SEGS; ++i) {
                const uint32_t a = static_cast<uint32_t>(j) * stride + static_cast<uint32_t>(i);
                const uint32_t b = a + 1;
                const uint32_t c = a + stride;
                const uint32_t d = c + 1;
                idx.insert(idx.end(), { a, b, c, b, d, c });
                idx.insert(idx.end(), { a, c, b, b, c, d });
            }
        }
        m_meteorConeMesh = meshes.add("meteor_mach_cone_3d", v, idx);
    }

    // Malla 3D de cono acanalado/espiral para dragon_breath (EmberForge heat_sheath / vortex_cone_spiral)
    // Eje +Z en [0, 1] con apertura agresiva tipo llamarada (r = 0.22 + 0.78 * z^0.60), doble cara.
    {
        constexpr int RAD_SEGS = 30;
        constexpr int AX_SEGS  = 18;
        constexpr float R_THROAT = 0.22f;
        std::vector<float> v;
        std::vector<uint32_t> idx;
        v.reserve((AX_SEGS + 1) * (RAD_SEGS + 1) * 8);
        idx.reserve(AX_SEGS * RAD_SEGS * 12);

        for (int j = 0; j <= AX_SEGS; ++j) {
            const float z = static_cast<float>(j) / static_cast<float>(AX_SEGS);
            const float baseR = R_THROAT + (1.0f - R_THROAT) * std::pow(z, 0.60f);
            const float flute = 0.16f * std::sin(z * GX_PI);
            for (int i = 0; i <= RAD_SEGS; ++i) {
                const float u = static_cast<float>(i) / static_cast<float>(RAD_SEGS);
                const float theta = u * GX_TAU;
                const float r = baseR * (1.0f + flute * std::cos(theta * 7.0f + z * 5.0f));
                const float ct = std::cos(theta);
                const float st = std::sin(theta);
                const glm::vec3 n = glm::normalize(glm::vec3(ct, st, -0.35f));
                v.insert(v.end(), { r * ct, r * st, z, n.x, n.y, n.z, u, z });
            }
        }
        const uint32_t stride = static_cast<uint32_t>(RAD_SEGS + 1);
        for (int j = 0; j < AX_SEGS; ++j) {
            for (int i = 0; i < RAD_SEGS; ++i) {
                const uint32_t a = static_cast<uint32_t>(j) * stride + static_cast<uint32_t>(i);
                const uint32_t b = a + 1;
                const uint32_t c = a + stride;
                const uint32_t d = c + 1;
                idx.insert(idx.end(), { a, b, c, b, d, c });
                idx.insert(idx.end(), { a, c, b, b, c, d });
            }
        }
        m_dragonConeMesh = meshes.add("dragon_breath_cone_3d", v, idx);
    }

    // Malla 3D de lengua de fuego curva esculpida y ancha (adaptada de flame_tongue_curved en EmberForge)
    // Eje +Z en [0, 1], perfil cruzado en X/Y con curvatura organica marcada, doble cara.
    {
        constexpr int STEPS = 18;
        std::vector<float> v;
        std::vector<uint32_t> idx;
        v.reserve((STEPS + 1) * 4 * 8);
        idx.reserve(STEPS * 24);

        auto addStrip = [&](bool vertical) {
            const uint32_t baseV = static_cast<uint32_t>(v.size() / 8);
            for (int s = 0; s <= STEPS; ++s) {
                const float t = static_cast<float>(s) / static_cast<float>(STEPS);
                const float halfW = 0.42f * std::pow((std::max)(0.0f, std::sin(t * GX_PI)), 0.48f) * (1.0f - 0.18f * t);
                const float curlX = std::sin(t * 4.5f) * 0.22f * t;
                const float curlY = std::sin(t * 3.4f) * 0.16f * t;
                const glm::vec3 p0 = vertical
                    ? glm::vec3(curlX, curlY - halfW, t)
                    : glm::vec3(curlX - halfW, curlY, t);
                const glm::vec3 p1 = vertical
                    ? glm::vec3(curlX, curlY + halfW, t)
                    : glm::vec3(curlX + halfW, curlY, t);
                const glm::vec3 n = vertical ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
                v.insert(v.end(), { p0.x, p0.y, p0.z, n.x, n.y, n.z, 0.0f, t });
                v.insert(v.end(), { p1.x, p1.y, p1.z, n.x, n.y, n.z, 1.0f, t });
            }
            for (int s = 0; s < STEPS; ++s) {
                const uint32_t a = baseV + static_cast<uint32_t>(s * 2);
                const uint32_t b = a + 1;
                const uint32_t c = a + 2;
                const uint32_t d = a + 3;
                idx.insert(idx.end(), { a, c, d, a, d, b });
                idx.insert(idx.end(), { a, d, c, a, b, d });
            }
        };
        addStrip(false);
        addStrip(true);
        m_dragonTongueMesh = meshes.add("dragon_flame_tongue_3d", v, idx);
    }

    // Cargar throwing-knife.obj una sola vez con tinyobjloader
    {
        tinyobj::ObjReader reader;
        tinyobj::ObjReaderConfig cfg;
        cfg.triangulate = true;
        if (reader.ParseFromFile("assets/dagger/throwing-knife.obj", cfg)) {
            const auto& attrib = reader.GetAttrib();
            std::vector<float> verts;
            std::vector<uint32_t> indices;
            for (const auto& shape : reader.GetShapes()) {
                for (const auto& idx : shape.mesh.indices) {
                    float px = 0.0f, py = 0.0f, pz = 0.0f;
                    float nx = 0.0f, ny = 1.0f, nz = 0.0f;
                    float u = 0.0f, v = 0.0f;
                    if (idx.vertex_index >= 0) {
                        // Rotar -90 deg en Y para alinear eje largo (+X) con +Z forward
                        const float ox = attrib.vertices[3 * idx.vertex_index + 0];
                        const float oy = attrib.vertices[3 * idx.vertex_index + 1];
                        const float oz = attrib.vertices[3 * idx.vertex_index + 2];
                        px = -oz; py = oy; pz = ox;
                    }
                    if (idx.normal_index >= 0) {
                        const float onx = attrib.normals[3 * idx.normal_index + 0];
                        const float ony = attrib.normals[3 * idx.normal_index + 1];
                        const float onz = attrib.normals[3 * idx.normal_index + 2];
                        nx = -onz; ny = ony; nz = onx;
                    }
                    if (idx.texcoord_index >= 0) {
                        u = attrib.texcoords[2 * idx.texcoord_index + 0];
                        v = 1.0f - attrib.texcoords[2 * idx.texcoord_index + 1];
                    }
                    indices.push_back(static_cast<uint32_t>(verts.size() / 8));
                    verts.push_back(px); verts.push_back(py); verts.push_back(pz);
                    verts.push_back(nx); verts.push_back(ny); verts.push_back(nz);
                    verts.push_back(u);  verts.push_back(v);
                }
            }
            if (!verts.empty()) {
                m_daggerMesh = meshes.add("dagger_barrage_knife", verts, indices);
            }
        }
        if (m_daggerMesh == INVALID_MESH) {
            m_daggerMesh = m_earthRockMesh;
        }
    }

    // Malla toroidal 3D procedural para ondas expansivas tridimensionales de arcane_nova (radio mayor 1.0, tubo 0.095)
    {
        constexpr int MAJOR_SEGS = 32;
        constexpr int MINOR_SEGS = 14;
        constexpr float R_MAJOR = 1.0f;
        constexpr float R_MINOR = 0.095f;
        std::vector<float> v;
        std::vector<uint32_t> idx;
        v.reserve((MAJOR_SEGS + 1) * (MINOR_SEGS + 1) * 8);
        idx.reserve(MAJOR_SEGS * MINOR_SEGS * 6);
        for (int i = 0; i <= MAJOR_SEGS; ++i) {
            const float u = static_cast<float>(i) / static_cast<float>(MAJOR_SEGS);
            const float theta = u * GX_TAU;
            const float ct = std::cos(theta);
            const float st = std::sin(theta);
            for (int j = 0; j <= MINOR_SEGS; ++j) {
                const float w = static_cast<float>(j) / static_cast<float>(MINOR_SEGS);
                const float phi = w * GX_TAU;
                const float cp = std::cos(phi);
                const float sp = std::sin(phi);
                const float r = R_MAJOR + R_MINOR * cp;
                const float px = r * ct;
                const float py = R_MINOR * sp;
                const float pz = r * st;
                const float nx = cp * ct;
                const float ny = sp;
                const float nz = cp * st;
                v.push_back(px); v.push_back(py); v.push_back(pz);
                v.push_back(nx); v.push_back(ny); v.push_back(nz);
                v.push_back(u);  v.push_back(w);
            }
        }
        const uint32_t stride = static_cast<uint32_t>(MINOR_SEGS + 1);
        for (int i = 0; i < MAJOR_SEGS; ++i) {
            for (int j = 0; j < MINOR_SEGS; ++j) {
                const uint32_t a = static_cast<uint32_t>(i) * stride + static_cast<uint32_t>(j);
                const uint32_t b = a + stride;
                const uint32_t c = b + 1;
                const uint32_t d = a + 1;
                idx.push_back(a); idx.push_back(b); idx.push_back(c);
                idx.push_back(a); idx.push_back(c); idx.push_back(d);
            }
        }
        m_arcaneTorusMesh = meshes.add("arcane_nova_torus_3d", v, idx);
    }

    // Malla 3D alargada en forma de lagrima/lanza para el nucleo de arcane_ray (punta en +Z, cola afinada en -Z)
    {
        constexpr int RINGS = 16;
        constexpr int SEGS  = 14;
        std::vector<float> v;
        std::vector<uint32_t> idx;
        v.reserve((RINGS + 1) * (SEGS + 1) * 8);
        idx.reserve(RINGS * SEGS * 6);
        for (int i = 0; i <= RINGS; ++i) {
            const float u = static_cast<float>(i) / static_cast<float>(RINGS); // 0 = punta (+Z), 1 = cola (-Z)
            const float z = 0.58f - u * 1.56f;                                 // +0.58 .. -0.98
            // Perfil de lagrima: cabeza redondeada en u=0..0.28, cola larga afinada hacia u=1
            const float r = (u < 0.25f)
                ? (0.34f * std::sin((u / 0.25f) * (GX_PI * 0.5f)))
                : (0.34f * std::pow(1.0f - (u - 0.25f) / 0.75f, 1.35f));
            for (int j = 0; j <= SEGS; ++j) {
                const float w = static_cast<float>(j) / static_cast<float>(SEGS);
                const float ang = w * GX_TAU;
                const float ca = std::cos(ang);
                const float sa = std::sin(ang);
                const float px = r * ca;
                const float py = r * sa;
                const float nz = (u < 0.25f) ? (1.0f - u * 4.0f) * 0.85f : -0.30f;
                const glm::vec3 nrm = glm::normalize(glm::vec3(ca, sa, nz));
                v.push_back(px); v.push_back(py); v.push_back(z);
                v.push_back(nrm.x); v.push_back(nrm.y); v.push_back(nrm.z);
                v.push_back(w); v.push_back(u);
            }
        }
        const uint32_t stride = static_cast<uint32_t>(SEGS + 1);
        for (int i = 0; i < RINGS; ++i) {
            for (int j = 0; j < SEGS; ++j) {
                const uint32_t a = static_cast<uint32_t>(i) * stride + static_cast<uint32_t>(j);
                const uint32_t b = a + stride;
                const uint32_t c = b + 1;
                const uint32_t d = a + 1;
                idx.push_back(a); idx.push_back(b); idx.push_back(c);
                idx.push_back(a); idx.push_back(c); idx.push_back(d);
            }
        }
        m_arcaneBoltCoreMesh = meshes.add("arcane_ray_core_3d", v, idx);
    }

    // Malla helicoidal 3D (banda de energia enrollada alrededor del eje +Z para capas contrarrotantes de arcane_ray)
    {
        constexpr int STEPS = 32;
        constexpr float TURNS = 1.75f;
        std::vector<float> v;
        std::vector<uint32_t> idx;
        v.reserve((STEPS + 1) * 2 * 8);
        idx.reserve(STEPS * 6);
        for (int i = 0; i <= STEPS; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(STEPS); // 0 = frente (+Z), 1 = cola (-Z)
            const float z = 0.50f - t * 1.65f;
            const float theta = t * TURNS * GX_TAU;
            const float radius = 0.14f + 0.36f * std::sin(t * GX_PI * 0.85f) + 0.10f * t;
            const float halfW = (0.08f + 0.10f * std::sin(t * GX_PI)) * (1.0f - 0.35f * t);
            const glm::vec3 radial(std::cos(theta), std::sin(theta), 0.0f);
            const glm::vec3 tang = glm::normalize(glm::vec3(-std::sin(theta) * radius * TURNS * GX_TAU,
                                                            std::cos(theta) * radius * TURNS * GX_TAU,
                                                            -1.65f));
            const glm::vec3 side = glm::normalize(glm::cross(tang, radial));
            const glm::vec3 center = radial * radius + glm::vec3(0.0f, 0.0f, z);
            const glm::vec3 pL = center - side * halfW;
            const glm::vec3 pR = center + side * halfW;
            v.push_back(pL.x); v.push_back(pL.y); v.push_back(pL.z);
            v.push_back(radial.x); v.push_back(radial.y); v.push_back(radial.z);
            v.push_back(0.0f); v.push_back(t);
            v.push_back(pR.x); v.push_back(pR.y); v.push_back(pR.z);
            v.push_back(radial.x); v.push_back(radial.y); v.push_back(radial.z);
            v.push_back(1.0f); v.push_back(t);
        }
        for (int i = 0; i < STEPS; ++i) {
            const uint32_t a = static_cast<uint32_t>(i * 2);
            const uint32_t b = a + 1;
            const uint32_t c = a + 2;
            const uint32_t d = a + 3;
            idx.push_back(a); idx.push_back(c); idx.push_back(b);
            idx.push_back(b); idx.push_back(c); idx.push_back(d);
        }
        m_arcaneHelixMesh = meshes.add("arcane_ray_helix_3d", v, idx);
    }
}

void IceLanceVFX::submitFrame(
    Renderer& renderer,
    const std::vector<std::vector<Entidad>>& combatFrames,
    const std::vector<ImpactVFX>& impacts,
    int currentFrame,
    const glm::mat4& view,
    double timeSeconds,
    bool hasFireBallRelease) const
{
    if (m_lanceBodyMesh == INVALID_MESH || combatFrames.empty())
        return;

    const int clampedFrame = std::clamp(currentFrame, 0, static_cast<int>(combatFrames.size() - 1));
    const glm::mat3 viewRot(view);
    const glm::mat3 invViewRot = glm::transpose(viewRot);
    const glm::vec3 camRight   = glm::normalize(invViewRot[0]);
    const glm::vec3 camUp      = glm::normalize(invViewRot[1]);
    const glm::vec3 camForward = glm::normalize(invViewRot[2]);
    const glm::vec3 camPos     = -(invViewRot * glm::vec3(view[3]));

    submitFlightAndTrails(renderer, combatFrames, clampedFrame, camPos, camRight, camUp, camForward, timeSeconds);
    if (!hasFireBallRelease)
        submitLegacyFireRelease(renderer, combatFrames, clampedFrame, camPos, camRight, camUp, camForward);
    submitFireFlight(renderer, combatFrames, clampedFrame, camPos, camRight, camUp, camForward, timeSeconds);
    submitLightningCastAndFlight(renderer, combatFrames, clampedFrame, camPos, camRight, camUp, camForward, timeSeconds);
    submitEarthCastAndFlight(renderer, combatFrames, clampedFrame, camPos, camRight, camUp, camForward, timeSeconds);
    submitWindCastAndFlight(renderer, combatFrames, clampedFrame, camPos, camRight, camUp, camForward, timeSeconds);
    submitWaterCastAndFlight(renderer, combatFrames, clampedFrame, camPos, camRight, camUp, camForward, timeSeconds);
    submitDaggerCastAndFlight(renderer, combatFrames, clampedFrame, camPos, camRight, camUp, camForward, timeSeconds);
    submitBombCastAndFlight(renderer, combatFrames, clampedFrame, camPos, camRight, camUp, camForward, timeSeconds);
    submitFireWall(renderer, combatFrames, clampedFrame, camPos, camRight, camUp, camForward, timeSeconds);
    submitTornado(renderer, combatFrames, clampedFrame, camPos, camRight, camUp, camForward, timeSeconds);
    submitMeteorCastAndFlight(renderer, combatFrames, clampedFrame, camPos, camRight, camUp, camForward, timeSeconds);
    submitThunderStorm(renderer, combatFrames, clampedFrame, camPos, camRight, camUp, camForward, timeSeconds);
    submitDragonBreath(renderer, combatFrames, clampedFrame, camPos, camRight, camUp, camForward, timeSeconds);
    submitArcaneNova(renderer, combatFrames, clampedFrame, camPos, camRight, camUp, camForward, timeSeconds);
    submitFrostNova(renderer, combatFrames, clampedFrame, camPos, camRight, camUp, camForward, timeSeconds);
    submitArcaneRayCastAndFlight(renderer, combatFrames, clampedFrame, camPos, camRight, camUp, camForward, timeSeconds);
    submitImpacts(renderer, combatFrames, impacts, clampedFrame, camPos, camRight, camUp, camForward, timeSeconds);
}

void IceLanceVFX::submitFlightAndTrails(
    Renderer& renderer,
    const std::vector<std::vector<Entidad>>& combatFrames,
    int currentFrame,
    const glm::vec3& camPos,
    const glm::vec3& camRight,
    const glm::vec3& camUp,
    const glm::vec3& camForward,
    double timeSeconds) const
{
    // Configuración de projectile_ice_lance.tscn adaptada a la escala de BattleMage:
    // trail = 36 elementos, trail_span = 0.6 s (36 ticks a 60 Hz)
    constexpr int   TRAIL_TICKS     = 36;
    constexpr float TRAIL_SPAN      = 0.60f;
    constexpr float TRAIL_SIZE      = 0.42f;
    constexpr float TRAIL_SPREAD    = 0.48f;
    constexpr float TRAIL_SINK      = 0.65f;
    constexpr float SPARKLE_TWINKLE = 11.0f;
    constexpr float LANCE_SPIN_RAD  = 8.5f;

    // 1. Proyectiles Ice Lance activos en el frame actual
    for (const Entidad& e : combatFrames[currentFrame]) {
        if (!e.isIceLance)
            continue;

        const float age = static_cast<float>(e.animationAge >= 0.0 ? e.animationAge : timeSeconds);
        // Aparicion con overshoot rapido como en glacilux_projectile_3d.gd (rise_time = 0.07, overshoot = 0.4)
        const float grow = gx_overshoot(gx_clamp(age / 0.07f, 0.0f, 1.0f), 0.40f);

        Transform bodyTransform = e.transform;
        bodyTransform.scale = glm::vec3(1.10f, 1.10f, 1.15f) * grow;
        bodyTransform.rot.z = std::fmod(age * LANCE_SPIN_RAD, GX_TAU);

        const float seedFrac = gx_hash11(static_cast<float>(e.poolIndex >= 0 ? e.poolIndex * 19 + 7 : 17));
        // Luz puntual fria que acompana al Ice Lance en vuelo
        const int shadowLight = renderer.submitLight({
            e.transform.pos,
            4.5f,
            ICE_LIGHT_COLOR,
            1.25f * grow
        });

        renderer.submit(
            m_lanceBodyMesh,
            m_whiteMaterial,
            bodyTransform.toMatrix(),
            glm::vec4(0.75f, seedFrac, 1.0f, 1.0f),
            KIND_ICE_CRYSTAL, true, shadowLight
        );

        // Nucleo cristalino interior rotado 30 grados para mayor riqueza visual
        Transform coreTransform = bodyTransform;
        coreTransform.scale *= glm::vec3(0.62f, 0.62f, 0.82f);
        coreTransform.rot.z += GX_PI / 6.0f;
        renderer.submit(
            m_lanceBodyMesh,
            m_whiteMaterial,
            coreTransform.toMatrix(),
            glm::vec4(0.95f, gx_fract(seedFrac + 0.37f), 1.0f, 1.0f),
            KIND_ICE_CRYSTAL, true, shadowLight
        );
    }

    // 2. Estela de vuelo: sigue la trayectoria REAL (lineal, parabolica o con rebotes)
    // recorriendo el historial de los ultimos 36 ticks (0.6 segundos)
    const int startFrame = (std::max)(0, currentFrame - TRAIL_TICKS + 1);
    for (int t = startFrame; t <= currentFrame; ++t) {
        const int lagTicks = currentFrame - t;
        const float puffAge = static_cast<float>(lagTicks) * CombatSimulation::SECONDS_PER_TICK;
        const float frac = gx_clamp(puffAge / TRAIL_SPAN, 0.0f, 1.0f);

        for (size_t eIdx = 0; eIdx < combatFrames[t].size(); ++eIdx) {
            const Entidad& sample = combatFrames[t][eIdx];
            if (!sample.isIceLance)
                continue;

            const float elemIdx = static_cast<float>(t * 17 + (sample.poolIndex >= 0 ? sample.poolIndex * 53 : static_cast<int>(eIdx) * 29));
            const float h1 = gx_hash11(elemIdx * 1.23f + 19.0f);
            const float h2 = gx_hash11(elemIdx * 2.47f + 23.0f);

            // Posicion real por donde paso el proyectil en el tick t + deriva fria (glacilux_trail.gdshader)
            const glm::vec3 randOffset = gx_hash33(glm::vec3(elemIdx, 19.0f, 3.0f)) - glm::vec3(0.5f);
            glm::vec3 puffPos = sample.transform.pos + randOffset * TRAIL_SPREAD * (0.22f + frac);
            puffPos.y -= TRAIL_SINK * puffAge * puffAge;

            const float baseAlpha = 1.0f - gx_smoothstep(0.12f, 1.0f, frac);
            if (baseAlpha <= 0.01f)
                continue;

            // Niebla fria (part 0)
            const float mistSize = TRAIL_SIZE * (0.72f + 0.56f * h1) * (0.55f + 1.10f * frac + puffAge * 0.35f);
            const float mistAlpha = baseAlpha * 0.54f;
            renderer.submit(
                m_mistQuadMesh,
                m_whiteMaterial,
                makeBillboardMatrix(puffPos, camRight, camUp, camForward, mistSize),
                glm::vec4(1.0f, h1, 1.0f, mistAlpha),
                KIND_COLD_MIST
            );

            // Sparkles / destellos (part 1)
            const float ph = static_cast<float>(timeSeconds) * SPARKLE_TWINKLE * (0.6f + h2) + h1 * 41.0f;
            const float sSin = (std::max)(std::sin(ph), 0.0f);
            const float twinkle = sSin * sSin * sSin;
            const float sparkleAlpha = baseAlpha * twinkle * 0.95f;
            if (sparkleAlpha > 0.03f) {
                const glm::vec3 spOffset = (gx_hash33(glm::vec3(elemIdx, 41.0f, 7.0f)) - glm::vec3(0.5f)) * (TRAIL_SPREAD * 0.7f);
                const glm::vec3 spPos = puffPos + spOffset;
                const float dist = glm::length(spPos - camPos);
                const float spSize = (std::max)(TRAIL_SIZE * 0.38f * (0.7f + 0.6f * h2), 0.0045f * dist);
                renderer.submit(
                    m_sparkleQuadMesh,
                    m_whiteMaterial,
                    makeBillboardMatrix(spPos, camRight, camUp, camForward, spSize),
                    glm::vec4(1.0f, h2, 1.0f, sparkleAlpha),
                    KIND_SPARKLE
                );
            }
        }
    }
}

void IceLanceVFX::submitImpacts(
    Renderer& renderer,
    const std::vector<std::vector<Entidad>>& combatFrames,
    const std::vector<ImpactVFX>& impacts,
    int currentFrame,
    const glm::vec3& camPos,
    const glm::vec3& camRight,
    const glm::vec3& camUp,
    const glm::vec3& camForward,
    double timeSeconds) const
{
    for (const ImpactVFX& impact : impacts) {
        const float age = static_cast<float>(currentFrame - impact.startTick) * CombatSimulation::SECONDS_PER_TICK;
        if (age < 0.0f || age > impact.duration)
            continue;

        if (impact.type == "fire_ball" || impact.type == "fire_ball_bounce") {
            const bool isBounceOnly = (impact.type == "fire_ball_bounce");
            submitFireImpact(renderer, impact, age, isBounceOnly, camPos, camRight, camUp, camForward);
        } else if (impact.type == "lightning_bolt" || impact.type == "lightning_bolt_bounce") {
            const bool isBounceOnly = (impact.type == "lightning_bolt_bounce");
            submitLightningImpact(renderer, impact, age, isBounceOnly, camPos, camRight, camUp, camForward, timeSeconds);
        } else if (impact.type == "earth_spike" || impact.type == "earth_spike_bounce") {
            const bool isBounceOnly = (impact.type == "earth_spike_bounce");
            submitEarthImpact(renderer, impact, age, isBounceOnly, camPos, camRight, camUp, camForward);
        } else if (impact.type == "wind_blade" || impact.type == "wind_blade_bounce") {
            const bool isBounceOnly = (impact.type == "wind_blade_bounce");
            submitWindImpact(renderer, impact, age, isBounceOnly, camPos, camRight, camUp, camForward);
        } else if (impact.type == "water_jet" || impact.type == "water_jet_bounce") {
            const bool isBounceOnly = (impact.type == "water_jet_bounce");
            submitWaterImpact(renderer, impact, age, isBounceOnly, camPos, camRight, camUp, camForward);
        } else if (impact.type == "dagger_barrage" || impact.type == "dagger_barrage_bounce") {
            const bool isBounceOnly = (impact.type == "dagger_barrage_bounce");
            submitDaggerImpact(renderer, impact, age, isBounceOnly, camPos, camRight, camUp, camForward);
        } else if (impact.type == "bomb" || impact.type == "bomb_bounce") {
            const bool isBounceOnly = (impact.type == "bomb_bounce");
            submitBombImpact(renderer, impact, age, isBounceOnly, camPos, camRight, camUp, camForward);
        } else if (impact.type == "meteor" || impact.type == "meteor_bounce") {
            const bool isBounceOnly = (impact.type == "meteor_bounce");
            submitMeteorImpact(renderer, impact, age, isBounceOnly, camPos, camRight, camUp, camForward);
        } else if (impact.type == "arcane_ray" || impact.type == "arcane_ray_bounce") {
            const bool isBounceOnly = (impact.type == "arcane_ray_bounce");
            submitArcaneRayImpact(renderer, impact, age, isBounceOnly, camPos, camRight, camUp, camForward);
        } else {
            const bool isBounceOnly = (impact.type == "ice_lance_bounce");
            submitSingleImpact(renderer, impact, age, isBounceOnly, camPos, camRight, camUp, camForward, timeSeconds);
        }
    }
}

void IceLanceVFX::submitSingleImpact(
    Renderer& renderer,
    const ImpactVFX& impact,
    float age,
    bool isBounceOnly,
    const glm::vec3& camPos,
    const glm::vec3& camRight,
    const glm::vec3& camUp,
    const glm::vec3& camForward,
    double timeSeconds) const
{
    // Parametros de impact_shards (glacilux_impact_3d.gd) adaptados a la escala visual de BattleMage
    const float impactRadius  = isBounceOnly ? 0.55f : 1.45f;
    const float spreadTime    = isBounceOnly ? 0.12f : 0.40f;
    const float holdTime      = isBounceOnly ? 0.18f : 1.10f;
    const int   crownCount    = isBounceOnly ? 0     : 14;
    const float crownSize     = 0.78f;
    const int   shardCount    = isBounceOnly ? 7     : 56;
    const float shardForce    = isBounceOnly ? 3.2f  : 6.2f;
    const float shardLifetime = isBounceOnly ? 0.42f : 1.35f;
    const float shardGravity  = 9.5f;
    const float shardBaseSize = isBounceOnly ? 0.11f : 0.18f;
    const int   mistCount     = isBounceOnly ? 5     : 18;
    const int   sparkleCount  = isBounceOnly ? 8     : 24;
    const float frostOpacity  = isBounceOnly ? 0.65f : 0.92f;
    constexpr float GROUND_Y  = 0.0f;

    const glm::vec3 normal = glm::length(impact.normal) > 0.0001f
        ? glm::normalize(impact.normal)
        : glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::mat3 surfaceBasis = gx_basis_from_normal(normal);
    const float seedSalt = static_cast<float>((impact.startTick * 73) % 997) +
        std::abs(impact.position.x * 13.0f + impact.position.z * 17.0f);

    // 1. Parche de escarcha sobre la superficie del suelo (evita planos verticales flotando al impactar un personaje)
    const float fill = gx_clamp(age / (std::max)(spreadTime, 0.02f), 0.0f, 1.0f);
    const float fade = 1.0f - gx_clamp((age - spreadTime - holdTime) / (isBounceOnly ? 0.20f : 0.80f), 0.0f, 1.0f);
    glm::vec3 decalPos(0.0f);
    glm::mat3 decalBasis(1.0f);
    glm::vec3 decalNormal(0.0f, 1.0f, 0.0f);
    if (fill > 0.01f && fade > 0.01f &&
        resolveImpactDecalSurface(impact.position, normal, 0.025f, decalPos, decalBasis, decalNormal))
    {
        const float patchRad = impactRadius * 0.95f * std::sqrt(fill);
        glm::mat4 frostModel(1.0f);
        frostModel[0] = glm::vec4(decalBasis[0] * patchRad, 0.0f);
        frostModel[1] = glm::vec4(decalBasis[1] * patchRad, 0.0f);
        frostModel[2] = glm::vec4(decalBasis[2] * patchRad, 0.0f);
        frostModel[3] = glm::vec4(decalPos, 1.0f);

        const float frostRand = gx_hash11(seedSalt + 17.0f);
        renderer.submit(
            m_frostQuadMesh,
            m_whiteMaterial,
            frostModel,
            glm::vec4(fill, frostRand, 1.0f, frostOpacity * fade),
            KIND_FROST_PATCH, false
        );
    }

    // 2. Corona de cristales de hielo orientada con la normal del impacto (glacilux_spike.gdshader)
    const float crownStagger   = spreadTime * 0.35f;
    const float crownRiseTime  = (std::max)(spreadTime * 0.35f, 0.05f);
    const float crownHoldTime  = holdTime * 0.60f;
    const float crownLeaveTime = (std::max)(holdTime * 0.50f, 0.25f);

    for (int i = 0; i < crownCount; ++i) {
        const float fi = static_cast<float>(i);
        const float r1 = gx_hash11(fi * 1.43f + seedSalt + 71.0f);
        const float r2 = gx_hash11(fi * 2.91f + seedSalt + 83.0f);
        const float r3 = gx_hash11(fi * 3.73f + seedSalt + 97.0f);

        const float staggerOrder = r1 * 0.22f;
        const float spikeAge = age - staggerOrder * crownStagger;
        if (spikeAge <= 0.0f)
            continue;

        const float g = gx_overshoot(gx_clamp(spikeAge / crownRiseTime, 0.0f, 1.0f), 0.70f);
        const float leave = gx_clamp((spikeAge - crownRiseTime - crownHoldTime) / crownLeaveTime, 0.0f, 1.0f);
        if (g < 0.02f || leave >= 1.0f)
            continue;

        const float angle = GX_TAU * fi / static_cast<float>(crownCount) + r1 * 0.40f;
        const float ringDist = impactRadius * (0.24f + r2 * 0.28f);
        const glm::vec3 localOut(std::cos(angle), 0.0f, std::sin(angle));
        const glm::vec3 worldOut = surfaceBasis * localOut;
        const glm::vec3 spikePos = impact.position + worldOut * ringDist;

        // Cada cristal de la corona se inclina hacia fuera alrededor de la normal de impacto
        const glm::vec3 spikeUp = glm::normalize(normal * 1.55f + worldOut);
        const glm::mat3 spikeBasis = gx_basis_from_normal(spikeUp);

        const float shrink = 1.0f - leave;
        const float sizeScale = (0.65f + r3 * 0.65f);
        const float hh = crownSize * sizeScale * g * shrink;
        const float rr = crownSize * 0.22f * (0.80f + 0.40f * r2) * g * shrink;

        glm::mat4 spikeModel(1.0f);
        spikeModel[0] = glm::vec4(spikeBasis[0] * rr, 0.0f);
        spikeModel[1] = glm::vec4(spikeBasis[1] * hh, 0.0f);
        spikeModel[2] = glm::vec4(spikeBasis[2] * rr, 0.0f);
        spikeModel[3] = glm::vec4(spikePos, 1.0f);

        renderer.submit(
            m_crownSpikeMesh,
            m_whiteMaterial,
            spikeModel,
            glm::vec4(0.80f, r1, 1.0f, 1.0f - leave * 0.85f),
            KIND_ICE_CRYSTAL
        );
    }

    // 3. Fragmentos / Shards con trayectoria balistica analitica, gravedad y rebotes (glacilux_shards.gdshader)
    for (int i = 0; i < shardCount; ++i) {
        const float fi = static_cast<float>(i);
        const float h1 = gx_hash11(fi * 1.17f + seedSalt + 109.0f);
        const float h2 = gx_hash11(fi * 2.53f + seedSalt + 113.0f);
        const float life = (std::max)(shardLifetime * (0.75f + 0.50f * h1), 0.08f);
        if (age > life)
            continue;

        const glm::vec3 coneDir = sampleDirectionInCone(i, normal, 135.0f, seedSalt + 97.0f);
        const glm::vec3 wp = impact.position + coneDir * (impactRadius * 0.18f * std::pow(h1, 0.35f));
        const glm::vec3 launchDir = glm::normalize(glm::mix(coneDir, normal, 0.42f) + gx_unit_from_index(fi, seedSalt) * 0.30f);
        glm::vec3 v = launchDir * (shardForce * (0.55f + 0.90f * h2));

        // Trayectoria balistica analitica con hasta 3 rebotes sobre el suelo (y = 0)
        glm::vec3 p = wp;
        float t = age;
        constexpr float RESTITUTION = 0.34f;
        constexpr float FRICTION    = 0.72f;
        for (int b = 0; b < 3; ++b) {
            const float disc = v.y * v.y + 2.0f * shardGravity * (p.y - GROUND_Y);
            if (disc <= 0.0f)
                break;
            const float th = (v.y + std::sqrt(disc)) / (std::max)(shardGravity, 0.0001f);
            if (th <= 0.0005f || th >= t)
                break;
            p += v * th;
            p.y = GROUND_Y;
            v.y = -(v.y - shardGravity * th) * RESTITUTION;
            v.x *= FRICTION;
            v.z *= FRICTION;
            t -= th;
        }
        p += v * t;
        p.y -= 0.5f * shardGravity * t * t;
        p.y = (std::max)(p.y, GROUND_Y + 0.02f);

        // Si el impacto fue contra una pared o personaje, mantener los shards delante del plano de impacto
        const float planeDist = glm::dot(p - impact.position, normal);
        if (planeDist < 0.02f) {
            p += normal * (0.02f - planeDist);
        }

        const float u = age / life;
        const float settle = 1.0f - gx_smoothstep(0.35f, 0.85f, u);
        const glm::mat3 rot = gx_rot_axis(
            gx_unit_from_index(fi, seedSalt + 9.0f),
            7.0f * (0.5f + h1) * age * (0.3f + 0.7f * settle)
        );
        const float shrink = 1.0f - gx_smoothstep(0.72f, 1.0f, u);
        const float sz = shardBaseSize * (0.60f + 0.80f * h2) * shrink;
        const float shardFade = gx_smoothstep(0.0f, 0.04f, u) * (1.0f - gx_smoothstep(0.74f, 1.0f, u));
        if (shardFade <= 0.01f || sz <= 0.002f)
            continue;

        const glm::mat3 mRot = rot * surfaceBasis;
        glm::mat4 shardModel(1.0f);
        shardModel[0] = glm::vec4(mRot[0] * sz, 0.0f);
        shardModel[1] = glm::vec4(mRot[1] * sz, 0.0f);
        shardModel[2] = glm::vec4(mRot[2] * sz, 0.0f);
        shardModel[3] = glm::vec4(p, 1.0f);

        const MeshId shardMesh = (i % 3 == 0) ? m_shardWedgeMesh : m_shardBoxMesh;
        renderer.submit(
            shardMesh,
            m_whiteMaterial,
            shardModel,
            glm::vec4(0.85f, h1, 1.0f, shardFade),
            KIND_ICE_CRYSTAL
        );
    }

    // 4. Niebla fria del impacto (glacilux_mist.gdshader)
    const float mistBaseLife = (std::max)(spreadTime * 2.2f, 0.75f);
    const float mistSpeed    = impactRadius * 1.55f + shardForce * 0.12f;
    for (int i = 0; i < mistCount; ++i) {
        const float fi = static_cast<float>(i);
        const float h1 = gx_hash11(fi * 1.31f + seedSalt + 131.0f);
        const float h2 = gx_hash11(fi * 2.17f + seedSalt + 138.0f);
        const float h3 = gx_hash11(fi * 3.71f + seedSalt + 144.0f);

        const float puffAge = age - 0.05f * h1 * 0.35f;
        const float life = mistBaseLife * (0.70f + 0.60f * h2) * 0.85f;
        const float u = puffAge / (std::max)(life, 0.001f);
        if (u < 0.0f || u > 1.0f)
            continue;

        const glm::vec3 coneDir = sampleDirectionInCone(i, normal, 150.0f, seedSalt + 131.0f);
        glm::vec3 pos = impact.position + coneDir * (impactRadius * 0.25f * std::pow(h1, 0.35f));
        pos += coneDir * (mistSpeed * puffAge * 0.85f);
        pos += normal * (0.04f + impactRadius * 0.35f * u);
        pos.y += mistSpeed * puffAge * 0.22f - 0.70f * puffAge * puffAge * 0.5f;
        pos.y = (std::max)(pos.y, GROUND_Y + 0.08f);

        const float sz = glm::mix(impactRadius * 0.32f, impactRadius * 1.05f, u) * (0.75f + 0.55f * h3);
        const float alpha = gx_smoothstep(0.0f, 0.18f, u) * (1.0f - gx_smoothstep(0.48f, 1.0f, u)) * 0.52f;
        if (alpha <= 0.01f)
            continue;

        renderer.submit(
            m_mistQuadMesh,
            m_whiteMaterial,
            makeBillboardMatrix(pos, camRight, camUp, camForward, sz),
            glm::vec4(1.0f, h1, 1.0f, alpha),
            KIND_COLD_MIST
        );
    }

    // 5. Sparkles del impacto (glacilux_sparkle.gdshader)
    const float sparkleLife = spreadTime + holdTime;
    for (int i = 0; i < sparkleCount; ++i) {
        const float fi = static_cast<float>(i);
        const float h = gx_hash11(fi * 1.91f + seedSalt + 149.0f);
        const float bage = age - h * spreadTime * 0.65f;
        if (bage <= 0.0f || bage >= sparkleLife)
            continue;

        float born = gx_smoothstep(0.0f, 0.25f, bage);
        born *= 1.0f - gx_smoothstep(sparkleLife * 0.55f, sparkleLife, bage);

        const float ph = static_cast<float>(timeSeconds) * 6.5f * (0.6f + h) + h * 41.0f;
        const float sSin = (std::max)(std::sin(ph), 0.0f);
        const float tw = sSin * sSin * sSin * sSin;
        const float a = born * tw;
        if (a < 0.02f)
            continue;

        const glm::vec3 coneDir = sampleDirectionInCone(i, normal, 160.0f, seedSalt + 149.0f);
        glm::vec3 wp = impact.position + coneDir * (impactRadius * (0.25f + 0.65f * h)) + normal * 0.08f;
        wp.y = (std::max)(wp.y, GROUND_Y + 0.06f);
        const float dist = glm::length(wp - camPos);
        const float sz = (std::max)(impactRadius * 0.12f * (0.6f + 0.8f * h), 0.005f * dist);

        renderer.submit(
            m_sparkleQuadMesh,
            m_whiteMaterial,
            makeBillboardMatrix(wp, camRight, camUp, camForward, sz),
            glm::vec4(1.0f, h, 1.0f, a),
            KIND_SPARKLE
        );
    }

    // 6. Destello de luz breve en el momento del impacto (_update_light en glacilux_impact_3d.gd)
    const float flashDuration = (std::max)(spreadTime * 1.4f, 0.12f);
    if (age < flashDuration) {
        const float flash = (std::max)(1.0f - age / flashDuration, 0.0f);
        renderer.submitLight({
            impact.position + normal * 0.40f,
            isBounceOnly ? 3.5f : 6.8f,
            ICE_LIGHT_COLOR,
            (isBounceOnly ? 1.4f : 3.2f) * flash * flash
        });
    }
}

void IceLanceVFX::submitLegacyFireRelease(
    Renderer& renderer,
    const std::vector<std::vector<Entidad>>& combatFrames,
    int currentFrame,
    const glm::vec3& camPos,
    const glm::vec3& camRight,
    const glm::vec3& camUp,
    const glm::vec3& camForward) const
{
    // =========================================================================
    // FASE 1 — FIRE CAST (fire_cast.tscn)
    // Detectado automaticamente en el primer tick de vida del fire_ball (animationAge == 0)
    // =========================================================================
    constexpr int CAST_WINDOW_TICKS = 60; // ~1.0 s de duracion visible del cast
    const int castStartFrame = (std::max)(0, currentFrame - CAST_WINDOW_TICKS);
    for (int t = castStartFrame; t <= currentFrame; ++t) {
        const float castAge = static_cast<float>(currentFrame - t) * CombatSimulation::SECONDS_PER_TICK;
        for (size_t eIdx = 0; eIdx < combatFrames[t].size(); ++eIdx) {
            const Entidad& e = combatFrames[t][eIdx];
            if (!e.isFireBall || e.animationAge < 0.0 || e.animationAge > 0.008)
                continue;

            const glm::vec3 castPos = e.transform.pos;
            const glm::vec3 castDir = directionFromPitchYaw(e.transform.rot);
            const glm::mat3 castBasis = gx_basis_from_normal(castDir);
            const float seedSalt = static_cast<float>(t * 31 + (e.poolIndex >= 0 ? e.poolIndex * 67 : static_cast<int>(eIdx) * 43));

            // 1.1 Flash inicial (lifetime = 0.10 s, size = 1.1 -> escalado a 1.85)
            if (castAge <= 0.12f) {
                const float u = castAge / 0.12f;
                const float curve = (u < 0.3f) ? glm::mix(0.5f, 1.0f, u / 0.3f) : glm::mix(1.0f, 0.3f, (u - 0.3f) / 0.7f);
                const float alpha = 1.0f - u;
                const glm::vec3 col = glm::mix(glm::vec3(1.0f, 0.95f, 0.80f), glm::vec3(1.0f, 0.50f, 0.10f), u);
                renderer.submit(
                    m_fireFlashMesh,
                    m_whiteMaterial,
                    makeBillboardMatrix(castPos, camRight, camUp, camForward, 1.95f * curve),
                    glm::vec4(col, alpha),
                    KIND_FIRE_FLASH
                );
            }

            // 1.2 Ring (lifetime = 0.25 s, facing = Mesh perpendicular a la direccion de disparo)
            if (castAge <= 0.25f) {
                const float u = castAge / 0.25f;
                const float ringRad = glm::mix(0.22f, 0.90f, u);
                const float ringScale = 1.15f;
                const glm::vec3 ringPos = castPos + castDir * 0.15f;
                glm::mat4 ringModel(1.0f);
                ringModel[0] = glm::vec4(castBasis[0] * ringScale, 0.0f);
                ringModel[1] = glm::vec4(castBasis[1] * ringScale, 0.0f);
                ringModel[2] = glm::vec4(castBasis[2] * ringScale, 0.0f);
                ringModel[3] = glm::vec4(ringPos, 1.0f);
                renderer.submit(
                    m_fireDecalMesh,
                    m_whiteMaterial,
                    ringModel,
                    glm::vec4(ringRad, gx_hash11(seedSalt + 5.0f), 0.85f, (1.0f - u) * 0.95f),
                    KIND_FIRE_DECAL, false
                );
            }

            // 1.3 Flames (amount = 14, lifetime = 0.38 s, spread = 28 deg, speed = 3.0..6.5, damping = 10)
            if (castAge <= 0.40f) {
                for (int i = 0; i < 14; ++i) {
                    const float fi = static_cast<float>(i);
                    const float h1 = gx_hash11(fi * 1.37f + seedSalt + 11.0f);
                    const float h2 = gx_hash11(fi * 2.59f + seedSalt + 19.0f);
                    const float life = 0.38f * (1.0f - 0.30f * h1);
                    if (castAge > life) continue;
                    const float u = castAge / life;
                    const glm::vec3 dir = sampleDirectionInCone(i, castDir, 56.0f, seedSalt + 23.0f);
                    const float spd = glm::mix(3.2f, 6.8f, h2);
                    const glm::vec3 pos = castPos + dir * dampedDistance(spd, 9.5f, castAge);
                    const float scaleCurve = (u < 0.35f) ? glm::mix(0.4f, 1.0f, u / 0.35f) : glm::mix(1.0f, 0.2f, (u - 0.35f) / 0.65f);
                    const float sz = 0.72f * glm::mix(0.8f, 1.25f, h1) * scaleCurve;
                    const float alpha = (1.0f - gx_smoothstep(0.55f, 1.0f, u)) * 0.92f;
                    const float angle = h2 * GX_TAU + (h1 - 0.5f) * 3.0f * castAge;
                    renderer.submit(
                        m_fireFlameMesh,
                        m_whiteMaterial,
                        makeRotatedBillboardMatrix(pos, camRight, camUp, camForward, sz, angle),
                        glm::vec4(evalFireFlameRamp(u, h1), alpha),
                        KIND_FIRE_FLAME
                    );
                }
            }

            // 1.4 Embers (amount = 18, lifetime = 0.60 s, spread = 35 deg, speed = 3..7, gravity_y = -3)
            if (castAge <= 0.62f) {
                for (int i = 0; i < 18; ++i) {
                    const float fi = static_cast<float>(i);
                    const float h1 = gx_hash11(fi * 1.71f + seedSalt + 31.0f);
                    const float h2 = gx_hash11(fi * 2.83f + seedSalt + 41.0f);
                    const float life = 0.60f * (1.0f - 0.40f * h1);
                    if (castAge > life) continue;
                    const float u = castAge / life;
                    const glm::vec3 dir = sampleDirectionInCone(i, castDir, 70.0f, seedSalt + 47.0f);
                    const float spd = glm::mix(3.2f, 7.2f, h2);
                    const float dmp = glm::mix(4.0f, 7.0f, h1);
                    glm::vec3 pos = castPos + dir * dampedDistance(spd, dmp, castAge);
                    pos.y -= 0.5f * 3.0f * castAge * castAge;
                    const glm::vec3 vel = dir * (spd * std::exp(-dmp * castAge)) + glm::vec3(0.0f, -3.0f * castAge, 0.0f);
                    const float scale = glm::mix(0.55f, 1.45f, h1) * (1.0f - u);
                    const glm::vec3 col = glm::mix(glm::vec3(1.0f, 0.95f, 0.70f), glm::vec3(1.0f, 0.45f, 0.10f), u);
                    renderer.submit(
                        m_fireFlashMesh,
                        m_whiteMaterial,
                        makeAlignedBillboardMatrix(pos, vel, camPos, camRight, 0.09f * scale, 0.34f * scale),
                        glm::vec4(col, 1.0f - u),
                        KIND_FIRE_FLASH
                    );
                }
            }

            // 1.5 Smoke (amount = 6, delay = 0.05 s, lifetime = 0.90 s, gravity_y = +0.8)
            if (castAge >= 0.05f && castAge <= 0.98f) {
                for (int i = 0; i < 6; ++i) {
                    const float fi = static_cast<float>(i);
                    const float h1 = gx_hash11(fi * 1.93f + seedSalt + 59.0f);
                    const float h2 = gx_hash11(fi * 3.11f + seedSalt + 67.0f);
                    const float pAge = castAge - 0.05f - h1 * 0.12f;
                    const float life = 0.85f * (1.0f - 0.25f * h2);
                    if (pAge <= 0.0f || pAge > life) continue;
                    const float u = pAge / life;
                    const glm::vec3 dir = sampleDirectionInCone(i, castDir, 60.0f, seedSalt + 71.0f);
                    const float spd = glm::mix(1.0f, 2.0f, h2);
                    glm::vec3 pos = castPos + dir * dampedDistance(spd, 3.5f, pAge);
                    pos.y += 0.8f * pAge;
                    const float sz = 0.65f * glm::mix(0.8f, 1.25f, h1) * glm::mix(0.4f, 1.6f, u);
                    const float alpha = gx_smoothstep(0.0f, 0.25f, u) * (1.0f - gx_smoothstep(0.35f, 1.0f, u)) * 0.42f;
                    const glm::vec3 smokeCol = glm::mix(glm::vec3(0.32f, 0.23f, 0.18f), glm::vec3(0.17f, 0.15f, 0.16f), u);
                    renderer.submit(
                        m_fireSmokeMesh,
                        m_whiteMaterial,
                        makeRotatedBillboardMatrix(pos, camRight, camUp, camForward, sz, h2 * GX_TAU + pAge * 1.2f),
                        glm::vec4(smokeCol, alpha),
                        KIND_FIRE_SMOKE
                    );
                }
            }

            // 1.6 Luz de lanzamiento (flash = 0.35 s, energy = 3.0)
            if (castAge <= 0.35f) {
                const float lFade = 1.0f - castAge / 0.35f;
                renderer.submitLight({
                    castPos,
                    4.5f,
                    FIRE_CAST_LIGHT_COLOR,
                    3.0f * lFade * lFade
                });
            }
        }
    }

}

void IceLanceVFX::submitFireFlight(
    Renderer& renderer,
    const std::vector<std::vector<Entidad>>& combatFrames,
    int currentFrame,
    const glm::vec3& camPos,
    const glm::vec3& camRight,
    const glm::vec3& camUp,
    const glm::vec3& camForward,
    double timeSeconds) const
{
    for (size_t eIdx = 0; eIdx < combatFrames[currentFrame].size(); ++eIdx) {
        const Entidad& e = combatFrames[currentFrame][eIdx];
        if (!e.isFireBall)
            continue;

        const glm::vec3 pos = e.transform.pos;
        const float age = static_cast<float>(e.animationAge >= 0.0 ? e.animationAge : timeSeconds);
        const float seedSalt = static_cast<float>(e.poolIndex >= 0 ? e.poolIndex * 47 + 13 : static_cast<int>(eIdx) * 31 + 13);

        // 2.1 Halo (QuadMesh 0.9 -> escalado a 1.85, color (1, 0.3, 0.05, 0.25))
        renderer.submit(
            m_fireFlameMesh,
            m_whiteMaterial,
            makeBillboardMatrix(pos, camRight, camUp, camForward, 1.85f),
            glm::vec4(1.0f, 0.35f, 0.06f, 0.36f),
            KIND_FIRE_FLAME
        );

        // 2.2 Core (SphereMesh con sp_orb.gdshader style = 1 Flame)
        Transform orbTransform;
        orbTransform.pos = pos;
        orbTransform.rot = e.transform.rot;
        orbTransform.scale = glm::vec3(0.46f);
        renderer.submit(
            m_fireOrbMesh,
            m_whiteMaterial,
            orbTransform.toMatrix(),
            glm::vec4(1.0f, age * 2.2f, 0.4f, 0.96f),
            KIND_FIRE_ORB, false
        );

        // Capa exterior envolvente del Orb para darle volumen de plasma ardiente
        orbTransform.scale = glm::vec3(0.64f);
        renderer.submit(
            m_fireOrbMesh,
            m_whiteTexture,
            orbTransform.toMatrix(),
            glm::vec4(1.0f, age * 2.2f + 1.7f, 0.2f, 0.68f),
            KIND_FIRE_ORB, false
        );

        // 2.3 CoreFlames (amount = 8, lifetime = 0.25 s en bucle continuo alrededor del nucleo)
        for (int i = 0; i < 8; ++i) {
            const float fi = static_cast<float>(i);
            const float h1 = gx_hash11(fi * 1.53f + seedSalt);
            const float h2 = gx_hash11(fi * 2.77f + seedSalt + 7.0f);
            const float cycle = gx_fract(age / 0.25f + fi / 8.0f);
            const glm::vec3 offsetDir = gx_unit_from_index(fi, seedSalt + std::floor(age / 0.25f + fi / 8.0f));
            const glm::vec3 flamePos = pos + offsetDir * (0.08f + 0.28f * cycle);
            const float scaleCurve = (cycle < 0.4f)
                ? glm::mix(0.6f, 1.0f, cycle / 0.4f)
                : glm::mix(1.0f, 0.4f, (cycle - 0.4f) / 0.6f);
            const float sz = 1.05f * glm::mix(0.8f, 1.25f, h1) * scaleCurve;
            const float alpha = (1.0f - gx_smoothstep(0.60f, 1.0f, cycle)) * 0.85f;
            const float spinDir = (i % 2 == 0) ? 1.0f : -1.0f;
            const float angle = h2 * GX_TAU + spinDir * 4.0f * cycle;
            renderer.submit(
                m_fireFlameMesh,
                m_whiteTexture,
                makeRotatedBillboardMatrix(flamePos, camRight, camUp, camForward, sz, angle),
                glm::vec4(evalFireFlameRamp(cycle * 0.85f, h1), alpha),
                KIND_FIRE_FLAME
            );
        }

        // 2.4 Luz puntual calida con parpadeo (sp_flicker = 0.45 en fire_projectile.tscn)
        const float wave = std::sin(age * 23.0f) * 0.5f + std::sin(age * 7.3f + 1.7f) * 0.5f;
        const float energy = 2.2f * (1.0f - 0.225f + 0.225f * wave);
        renderer.submitLight({
            pos,
            5.5f,
            FIRE_LIGHT_COLOR,
            energy
        });
    }

    // =========================================================================
    // 2.5 ESTELA Y PARTICULAS DE VUELO (FlameTrail, HotTrail, Flames, Smoke, Embers)
    // Reutiliza las posiciones REALES del replay (curva parabolica, gravedad y rebotes)
    // =========================================================================
    constexpr int FIRE_TRAIL_TICKS = 54; // 0.90 s a 60 Hz (cubre Smoke 0.9s, Embers 0.8s, Flames 0.35s, Trails 0.28s)
    const int trailStartFrame = (std::max)(0, currentFrame - FIRE_TRAIL_TICKS);
    for (int t = trailStartFrame; t <= currentFrame; ++t) {
        const int lagTicks = currentFrame - t;
        const float lagAge = static_cast<float>(lagTicks) * CombatSimulation::SECONDS_PER_TICK;

        for (size_t eIdx = 0; eIdx < combatFrames[t].size(); ++eIdx) {
            const Entidad& sample = combatFrames[t][eIdx];
            if (!sample.isFireBall)
                continue;

            const glm::vec3 histPos = sample.transform.pos;
            const glm::vec3 histDir = directionFromPitchYaw(sample.transform.rot);
            const float elemIdx = static_cast<float>(t * 19 + (sample.poolIndex >= 0 ? sample.poolIndex * 61 : static_cast<int>(eIdx) * 37));
            const float h1 = gx_hash11(elemIdx * 1.31f + 13.0f);
            const float h2 = gx_hash11(elemIdx * 2.63f + 29.0f);
            const float h3 = gx_hash11(elemIdx * 3.89f + 43.0f);

            // A) HotTrail (lifetime = 0.09..0.14 s, width = 0.24 -> 0.45): nucleo incandescente de la estela
            if (lagTicks > 0 && lagAge <= 0.14f) {
                const float u = lagAge / 0.14f;
                const float w = 0.44f * (1.0f - 0.65f * u);
                const glm::vec3 col = glm::mix(glm::vec3(1.0f, 0.88f, 0.55f), glm::vec3(1.0f, 0.38f, 0.05f), u);
                renderer.submit(
                    m_fireFlashMesh,
                    m_whiteMaterial,
                    makeAlignedBillboardMatrix(histPos, histDir, camPos, camRight, w, 0.65f),
                    glm::vec4(col, (1.0f - u) * 0.92f),
                    KIND_FIRE_FLASH
                );
            }

            // B) FlameTrail (lifetime = 0.28 s, width = 0.62 -> 0.95) + Flames (lifetime = 0.35 s, gravity_y = +1.5)
            if (lagAge <= 0.36f) {
                const float u = lagAge / 0.36f;
                const float widthCurve = (u < 0.25f)
                    ? glm::mix(0.8f, 1.0f, u / 0.25f)
                    : glm::mix(1.0f, 0.35f, (u - 0.25f) / 0.75f);

                // Segmento de ribbon FlameTrail alineado con la tangente real de la trayectoria
                if (lagTicks > 0 && lagAge <= 0.28f) {
                    const float tu = lagAge / 0.28f;
                    renderer.submit(
                        m_fireFlameMesh,
                        m_whiteMaterial,
                        makeAlignedBillboardMatrix(histPos, histDir, camPos, camRight, 0.92f * widthCurve, 0.78f),
                        glm::vec4(evalFireFlameRamp(tu, h1), (1.0f - tu * 0.85f) * 0.82f),
                        KIND_FIRE_FLAME
                    );
                }

                // Particula de llama (Flames: gravity_y = +1.5, damping = 16, scale 1.0 -> 0.2)
                const glm::vec3 randOff = (gx_hash33(glm::vec3(elemIdx, 17.0f, 5.0f)) - glm::vec3(0.5f)) * 0.45f;
                glm::vec3 flamePos = histPos + randOff * (0.25f + u);
                flamePos.y += 1.5f * lagAge * lagAge * 0.5f;
                const float flameSz = 0.86f * glm::mix(0.8f, 1.25f, h1) * glm::mix(1.0f, 0.22f, u);
                const float flameAlpha = (1.0f - gx_smoothstep(0.35f, 1.0f, u)) * 0.75f;
                const float angle = h2 * GX_TAU + (h1 - 0.5f) * 4.0f * lagAge;
                renderer.submit(
                    m_fireFlameMesh,
                    m_whiteMaterial,
                    makeRotatedBillboardMatrix(flamePos, camRight, camUp, camForward, flameSz, angle),
                    glm::vec4(evalFireFlameRamp(u, h2), flameAlpha),
                    KIND_FIRE_FLAME
                );
            }

            // C) Embers (amount = 30, lifetime = 0.80 s, gravity_y = +1.2, turbulence)
            if (lagAge <= 0.80f) {
                const float emberLife = 0.80f * (0.65f + 0.35f * h1);
                if (lagAge <= emberLife) {
                    const float u = lagAge / emberLife;
                    const glm::vec3 spreadDir = (gx_hash33(glm::vec3(elemIdx, 31.0f, 9.0f)) - glm::vec3(0.5f)) * 2.0f;
                    const float spd = glm::mix(0.6f, 3.2f, h2);
                    glm::vec3 emberPos = histPos + spreadDir * dampedDistance(spd, 4.5f, lagAge);
                    emberPos.y += 1.2f * lagAge * lagAge * 0.5f;
                    // Turbulencia sinusoidal como turbulence_enabled en fire_projectile.tscn
                    emberPos.x += std::sin(lagAge * 9.0f + h1 * 17.0f) * 0.14f * u;
                    emberPos.z += std::cos(lagAge * 8.5f + h2 * 19.0f) * 0.14f * u;
                    const float emberSz = 0.16f * glm::mix(0.55f, 1.45f, h3) * glm::mix(1.0f, 0.2f, u);
                    const glm::vec3 emberCol = (u < 0.6f)
                        ? glm::mix(glm::vec3(1.0f, 0.85f, 0.45f), glm::vec3(1.0f, 0.42f, 0.08f), u / 0.6f)
                        : glm::mix(glm::vec3(1.0f, 0.42f, 0.08f), glm::vec3(0.8f, 0.12f, 0.0f), (u - 0.6f) / 0.4f);
                    renderer.submit(
                        m_fireFlashMesh,
                        m_whiteMaterial,
                        makeBillboardMatrix(emberPos, camRight, camUp, camForward, emberSz),
                        glm::vec4(emberCol, 1.0f - gx_smoothstep(0.6f, 1.0f, u)),
                        KIND_FIRE_FLASH
                    );
                }
            }

            // D) Smoke (amount = 20, lifetime = 0.90 s, gravity_y = +1.0, scale 0.5 -> 1.8)
            if (t % 2 == 0 && lagAge <= 0.90f) {
                const float smokeLife = 0.90f * (0.75f + 0.25f * h2);
                if (lagAge <= smokeLife) {
                    const float u = lagAge / smokeLife;
                    // Gradient_37: el humo aparece detras de las llamas a partir de u ~ 0.18
                    float smokeAlpha = gx_smoothstep(0.15f, 0.42f, u) * (1.0f - gx_smoothstep(0.48f, 1.0f, u)) * 0.36f;
                    if (smokeAlpha > 0.01f) {
                        const glm::vec3 drift = (gx_hash33(glm::vec3(elemIdx, 53.0f, 11.0f)) - glm::vec3(0.5f)) * 0.65f;
                        glm::vec3 smokePos = histPos + drift * u;
                        smokePos.y += 1.0f * lagAge;
                        const float smokeSz = 0.72f * glm::mix(0.8f, 1.25f, h1) * glm::mix(0.5f, 1.8f, u);
                        const glm::vec3 smokeCol = glm::mix(glm::vec3(0.24f, 0.19f, 0.16f), glm::vec3(0.26f, 0.24f, 0.22f), u);
                        renderer.submit(
                            m_fireSmokeMesh,
                            m_whiteMaterial,
                            makeRotatedBillboardMatrix(smokePos, camRight, camUp, camForward, smokeSz, h3 * GX_TAU + lagAge * 0.9f),
                            glm::vec4(smokeCol, smokeAlpha),
                            KIND_FIRE_SMOKE
                        );
                    }
                }
            }
        }
    }
}

void IceLanceVFX::submitFireImpact(
    Renderer& renderer,
    const ImpactVFX& impact,
    float age,
    bool isBounceOnly,
    const glm::vec3& camPos,
    const glm::vec3& camRight,
    const glm::vec3& camUp,
    const glm::vec3& camForward) const
{
    // =========================================================================
    // FASE 3 — FIRE IMPACT (fire_impact.tscn, duration = 3.18 s) y rebote corto
    // Orientado usando la normal real de colision (suelo, pared o personaje)
    // =========================================================================
    constexpr float GROUND_Y = 0.0f;
    const glm::vec3 normal = glm::length(impact.normal) > 0.0001f
        ? glm::normalize(impact.normal)
        : glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::mat3 surfaceBasis = gx_basis_from_normal(normal);
    const float seedSalt = static_cast<float>((impact.startTick * 89) % 997) +
        std::abs(impact.position.x * 19.0f + impact.position.z * 23.0f);
    const float randSeed = gx_hash11(seedSalt + 13.0f);

    // 1. Marcas sobre la superficie proyectadas en el suelo (evita planos verticales flotando al impactar personajes)
    glm::vec3 decalBasePos(0.0f);
    glm::mat3 decalBasis(1.0f);
    glm::vec3 decalNormal(0.0f, 1.0f, 0.0f);
    const bool hasGroundDecal = resolveImpactDecalSurface(impact.position, normal, 0.0f, decalBasePos, decalBasis, decalNormal);

    if (!isBounceOnly && hasGroundDecal) {
        // 1.1 Scorch (lifetime = 3.0 s, PlaneMesh 1.9, grow_time = 0.08, fade_out = 0.3)
        if (age <= 3.0f) {
            const float u = age / 3.0f;
            const float grow = 1.0f - std::pow(1.0f - gx_smoothstep(0.0f, 0.08f, u), 3.0f);
            const float fade = gx_smoothstep(0.0f, 0.01f, u) * (1.0f - gx_smoothstep(0.70f, 1.0f, u));
            const float hotCore = 1.0f - gx_smoothstep(0.0f, 0.45f, age);
            const float scorchScale = 1.45f * grow;
            const glm::vec3 scorchPos = decalBasePos + decalNormal * 0.022f;
            glm::mat4 scorchModel(1.0f);
            scorchModel[0] = glm::vec4(decalBasis[0] * scorchScale, 0.0f);
            scorchModel[1] = glm::vec4(decalBasis[1] * scorchScale, 0.0f);
            scorchModel[2] = glm::vec4(decalBasis[2] * scorchScale, 0.0f);
            scorchModel[3] = glm::vec4(scorchPos, 1.0f);
            renderer.submit(
                m_fireDecalMesh,
                m_whiteMaterial,
                scorchModel,
                glm::vec4(hotCore, randSeed, 0.10f, 0.88f * fade),
                KIND_FIRE_DECAL, false
            );
        }

        // 1.2 Glow (lifetime = 1.2 s, grow_time = 0.1, fade_out = 0.7)
        if (age <= 1.2f) {
            const float u = age / 1.2f;
            const float grow = 1.0f - std::pow(1.0f - gx_smoothstep(0.0f, 0.10f, u), 3.0f);
            const float fade = 1.0f - gx_smoothstep(0.30f, 1.0f, u);
            const float glowScale = 1.55f * grow;
            const glm::vec3 glowPos = decalBasePos + decalNormal * 0.030f;
            glm::mat4 glowModel(1.0f);
            glowModel[0] = glm::vec4(decalBasis[0] * glowScale, 0.0f);
            glowModel[1] = glm::vec4(decalBasis[1] * glowScale, 0.0f);
            glowModel[2] = glm::vec4(decalBasis[2] * glowScale, 0.0f);
            glowModel[3] = glm::vec4(glowPos, 1.0f);
            renderer.submit(
                m_fireDecalMesh,
                m_whiteMaterial,
                glowModel,
                glm::vec4(grow, randSeed, 0.45f, fade * 0.90f),
                KIND_FIRE_DECAL, false
            );
        }
    }

    // 1.3 Ring (lifetime = 0.40 s en impacto completo, 0.22 s en rebote, PlaneMesh 2.6)
    const float ringLife = isBounceOnly ? 0.22f : 0.40f;
    if (hasGroundDecal && age <= ringLife) {
        const float u = age / ringLife;
        const float grow = 1.0f - std::pow(1.0f - gx_smoothstep(0.0f, 0.80f, u), 3.0f);
        const float ringRad = glm::mix(0.12f, 0.92f, grow);
        const float fade = 1.0f - gx_smoothstep(0.35f, 1.0f, u);
        const float ringScale = isBounceOnly ? 0.95f : 1.95f;
        const glm::vec3 ringPos = decalBasePos + decalNormal * 0.038f;
        glm::mat4 ringModel(1.0f);
        ringModel[0] = glm::vec4(decalBasis[0] * ringScale, 0.0f);
        ringModel[1] = glm::vec4(decalBasis[1] * ringScale, 0.0f);
        ringModel[2] = glm::vec4(decalBasis[2] * ringScale, 0.0f);
        ringModel[3] = glm::vec4(ringPos, 1.0f);
        renderer.submit(
            m_fireDecalMesh,
            m_whiteMaterial,
            ringModel,
            glm::vec4(ringRad, randSeed, 0.85f, fade),
            KIND_FIRE_DECAL, false
        );
    }

    const glm::vec3 blastCenter = impact.position + normal * (isBounceOnly ? 0.20f : 0.42f);

    // 2. Flash (lifetime = 0.10..0.12 s, QuadMesh size = 2.0 -> 2.8)
    if (age <= 0.12f) {
        const float u = age / 0.12f;
        const float curve = (u < 0.25f) ? glm::mix(0.5f, 1.0f, u / 0.25f) : glm::mix(1.0f, 0.3f, (u - 0.25f) / 0.75f);
        const float flashSize = (isBounceOnly ? 1.4f : 2.8f) * curve;
        const glm::vec3 col = glm::mix(glm::vec3(1.0f, 0.88f, 0.58f), glm::vec3(1.0f, 0.40f, 0.05f), u);
        renderer.submit(
            m_fireFlashMesh,
            m_whiteMaterial,
            makeBillboardMatrix(blastCenter, camRight, camUp, camForward, flashSize),
            glm::vec4(col, 1.0f - u),
            KIND_FIRE_FLASH
        );
    }

    // 3. Core (amount = 6, lifetime = 0.35 s, QuadMesh size = 1.1 -> 1.55)
    const int coreCount = isBounceOnly ? 2 : 6;
    if (age <= 0.38f) {
        for (int i = 0; i < coreCount; ++i) {
            const float fi = static_cast<float>(i);
            const float h1 = gx_hash11(fi * 1.41f + seedSalt + 17.0f);
            const float h2 = gx_hash11(fi * 2.73f + seedSalt + 29.0f);
            const float life = (isBounceOnly ? 0.22f : 0.35f) * (1.0f - 0.20f * h1);
            if (age > life) continue;
            const float u = age / life;
            const float curve = (u < 0.35f) ? glm::mix(0.3f, 1.0f, u / 0.35f) : glm::mix(1.0f, 0.8f, (u - 0.35f) / 0.65f);
            const glm::vec3 pos = blastCenter + gx_unit_from_index(fi, seedSalt) * (0.20f * h2);
            const float sz = (isBounceOnly ? 0.75f : 1.50f) * glm::mix(0.8f, 1.25f, h1) * curve;
            const float alpha = (1.0f - gx_smoothstep(0.45f, 1.0f, u)) * 0.92f;
            renderer.submit(
                m_fireFlameMesh,
                m_whiteMaterial,
                makeRotatedBillboardMatrix(pos, camRight, camUp, camForward, sz, h2 * GX_TAU + age * 1.5f),
                glm::vec4(evalFireFlameRamp(u * 0.9f, h1), alpha),
                KIND_FIRE_FLAME
            );
        }
    }

    // 4. Burst (amount = 30, lifetime = 0.95 s, spread = 90 deg around normal, speed = 1.5..4.5, gravity_y = +1.8)
    const int burstCount = isBounceOnly ? 5 : 30;
    const float maxBurstLife = isBounceOnly ? 0.35f : 0.95f;
    if (age <= maxBurstLife) {
        for (int i = 0; i < burstCount; ++i) {
            const float fi = static_cast<float>(i);
            const float h1 = gx_hash11(fi * 1.33f + seedSalt + 43.0f);
            const float h2 = gx_hash11(fi * 2.67f + seedSalt + 59.0f);
            const float life = maxBurstLife * (1.0f - 0.35f * h1);
            if (age > life) continue;
            const float u = age / life;
            const glm::vec3 dir = sampleDirectionInCone(i, normal, 150.0f, seedSalt + 61.0f);
            const float spd = glm::mix(1.8f, 5.2f, h2) * (isBounceOnly ? 0.65f : 1.0f);
            const float dmp = glm::mix(5.0f, 8.0f, h1);
            glm::vec3 pos = blastCenter + dir * (0.20f * h1 + dampedDistance(spd, dmp, age));
            pos.y += 1.8f * age * age * 0.5f;
            pos.y = (std::max)(pos.y, GROUND_Y + 0.12f);

            const float curve = (u < 0.30f) ? glm::mix(0.35f, 1.0f, u / 0.30f) : glm::mix(1.0f, 1.25f, (u - 0.30f) / 0.70f);
            const float sz = (isBounceOnly ? 0.55f : 1.12f) * glm::mix(0.8f, 1.25f, h1) * curve;
            const float alpha = (1.0f - gx_smoothstep(0.50f, 1.0f, u)) * 0.88f;
            const float angle = h2 * GX_TAU + (h1 - 0.5f) * 3.0f * age;
            renderer.submit(
                m_fireFlameMesh,
                m_whiteMaterial,
                makeRotatedBillboardMatrix(pos, camRight, camUp, camForward, sz, angle),
                glm::vec4(evalFireFlameRamp(u, h2), alpha),
                KIND_FIRE_FLAME
            );
        }
    }

    // 5. Smoke (amount = 14, delay = 0.12 s, lifetime = 1.8 s, explosiveness = 0.3 -> dura hasta ~3.0 s)
    if (!isBounceOnly && age >= 0.12f) {
        const glm::vec3 smokeOrigin = impact.position + normal * 0.60f;
        for (int i = 0; i < 14; ++i) {
            const float fi = static_cast<float>(i);
            const float h1 = gx_hash11(fi * 1.49f + seedSalt + 83.0f);
            const float h2 = gx_hash11(fi * 2.81f + seedSalt + 97.0f);
            // explosiveness = 0.3 escalona el nacimiento de las nubes de humo hasta ~0.9 s
            const float spawnDelay = 0.12f + (fi / 14.0f) * 0.85f;
            const float pAge = age - spawnDelay;
            const float life = 1.85f * (1.0f - 0.25f * h1);
            if (pAge <= 0.0f || pAge > life) continue;

            const float u = pAge / life;
            const glm::vec3 dir = sampleDirectionInCone(i, normal, 115.0f, seedSalt + 103.0f);
            const float spd = glm::mix(0.7f, 1.8f, h2);
            glm::vec3 pos = smokeOrigin + dir * (0.35f * h1 + dampedDistance(spd, 1.5f, pAge));
            pos.y += 1.05f * pAge;
            pos.y = (std::max)(pos.y, GROUND_Y + 0.20f);

            const float sz = 1.15f * glm::mix(0.8f, 1.25f, h1) * glm::mix(0.4f, 1.9f, u);
            // Gradient_29 de fire_impact.tscn: pico de opacidad 0.60 en u = 0.12..0.60, cae a 0 en u = 1.0
            const float alpha = gx_smoothstep(0.0f, 0.15f, u) * (1.0f - gx_smoothstep(0.55f, 1.0f, u)) * 0.56f;
            const glm::vec3 smokeCol = glm::mix(glm::vec3(0.38f, 0.29f, 0.23f), glm::vec3(0.18f, 0.16f, 0.17f), u);
            renderer.submit(
                m_fireSmokeMesh,
                m_whiteMaterial,
                makeRotatedBillboardMatrix(pos, camRight, camUp, camForward, sz, h2 * GX_TAU + pAge * 0.5f),
                glm::vec4(smokeCol, alpha),
                KIND_FIRE_SMOKE
            );
        }
    }

    // 6. Embers (amount = 44, lifetime = 1.0 s, spread = 80 deg, speed = 3..8, gravity_y = -7.0)
    const int emberCount = isBounceOnly ? 12 : 44;
    const float maxEmberLife = isBounceOnly ? 0.42f : 1.05f;
    if (age <= maxEmberLife) {
        for (int i = 0; i < emberCount; ++i) {
            const float fi = static_cast<float>(i);
            const float h1 = gx_hash11(fi * 1.19f + seedSalt + 127.0f);
            const float h2 = gx_hash11(fi * 2.41f + seedSalt + 139.0f);
            const float life = maxEmberLife * (1.0f - 0.45f * h1);
            if (age > life) continue;

            const float u = age / life;
            const glm::vec3 dir = sampleDirectionInCone(i, normal, 155.0f, seedSalt + 149.0f);
            const float spd = glm::mix(3.2f, 8.5f, h2) * (isBounceOnly ? 0.65f : 1.0f);
            const float dmp = glm::mix(1.2f, 2.8f, h1);
            glm::vec3 pos = blastCenter + dir * dampedDistance(spd, dmp, age);
            pos.y -= 0.5f * 7.0f * age * age;
            if (pos.y < GROUND_Y + 0.03f) {
                pos.y = GROUND_Y + 0.03f + std::abs(pos.y - GROUND_Y) * 0.25f;
            }
            const glm::vec3 vel = dir * (spd * std::exp(-dmp * age)) + glm::vec3(0.0f, -7.0f * age, 0.0f);
            const float scale = glm::mix(0.55f, 1.45f, h1) * (1.0f - u);
            const glm::vec3 col = (u < 0.4f)
                ? glm::mix(glm::vec3(1.0f, 0.90f, 0.60f), glm::vec3(1.0f, 0.50f, 0.12f), u / 0.4f)
                : glm::mix(glm::vec3(1.0f, 0.50f, 0.12f), glm::vec3(0.90f, 0.20f, 0.0f), (u - 0.4f) / 0.6f);
            renderer.submit(
                m_fireFlashMesh,
                m_whiteMaterial,
                makeAlignedBillboardMatrix(pos, vel, camPos, camRight, 0.09f * scale, 0.36f * scale),
                glm::vec4(col, 1.0f - u),
                KIND_FIRE_FLASH
            );
        }
    }

    // 7. Luz de explosion (OmniLight3D en fire_impact.tscn: color = (1, 0.5, 0.15), energy = 6.0, range = 7.0, flash = 0.8 s)
    const float flashDur = isBounceOnly ? 0.25f : 0.80f;
    if (age < flashDur) {
        const float lFade = 1.0f - age / flashDur;
        renderer.submitLight({
            impact.position + normal * 0.70f,
            isBounceOnly ? 4.0f : 7.5f,
            FIRE_LIGHT_COLOR,
            (isBounceOnly ? 2.2f : 5.8f) * lFade * lFade
        });
    }
}

void IceLanceVFX::submitLightningCastAndFlight(
    Renderer& renderer,
    const std::vector<std::vector<Entidad>>& combatFrames,
    int currentFrame,
    const glm::vec3& camPos,
    const glm::vec3& camRight,
    const glm::vec3& camUp,
    const glm::vec3& camForward,
    double timeSeconds) const
{
    // =========================================================================
    // FASE 1 — LIGHTNING CAST (lightning_cast.tscn, duration = 0.35 s)
    // =========================================================================
    constexpr int CAST_WINDOW_TICKS = 22; // ~0.36 s a 60 Hz
    const int castStartFrame = (std::max)(0, currentFrame - CAST_WINDOW_TICKS);
    for (int t = castStartFrame; t <= currentFrame; ++t) {
        const float castAge = static_cast<float>(currentFrame - t) * CombatSimulation::SECONDS_PER_TICK;
        if (castAge > 0.35f) continue;

        for (size_t eIdx = 0; eIdx < combatFrames[t].size(); ++eIdx) {
            const Entidad& e = combatFrames[t][eIdx];
            if (!e.isLightningBolt || e.animationAge < 0.0 || e.animationAge > 0.008)
                continue;

            const glm::vec3 castPos = e.transform.pos;
            const glm::vec3 castDir = directionFromPitchYaw(e.transform.rot);
            const glm::mat3 castBasis = gx_basis_from_normal(castDir);
            const float seedSalt = static_cast<float>(t * 41 + (e.poolIndex >= 0 ? e.poolIndex * 73 : static_cast<int>(eIdx) * 53));

            // 1.1 Flash (lifetime = 0.10 s)
            if (castAge <= 0.10f) {
                const float u = castAge / 0.10f;
                const float curve = (u < 0.3f) ? glm::mix(0.6f, 1.0f, u / 0.3f) : glm::mix(1.0f, 0.3f, (u - 0.3f) / 0.7f);
                const glm::vec3 col = glm::mix(glm::vec3(1.0f, 1.0f, 1.0f), glm::vec3(0.5f, 0.7f, 1.0f), u);
                renderer.submit(
                    m_fireFlashMesh,
                    m_whiteMaterial,
                    makeBillboardMatrix(castPos, camRight, camUp, camForward, 1.85f * curve),
                    glm::vec4(col, 1.0f - u),
                    KIND_FIRE_FLASH
                );
            }

            // 1.2 Ring (lifetime = 0.20 s)
            if (castAge <= 0.20f) {
                const float u = castAge / 0.20f;
                const float ringRad = glm::mix(0.20f, 0.90f, u);
                const float ringScale = 1.10f;
                glm::mat4 ringModel(1.0f);
                ringModel[0] = glm::vec4(castBasis[0] * ringScale, 0.0f);
                ringModel[1] = glm::vec4(castBasis[1] * ringScale, 0.0f);
                ringModel[2] = glm::vec4(castBasis[2] * ringScale, 0.0f);
                ringModel[3] = glm::vec4(castPos + castDir * 0.12f, 1.0f);
                renderer.submit(
                    m_fireDecalMesh,
                    m_whiteMaterial,
                    ringModel,
                    glm::vec4(ringRad, gx_hash11(seedSalt + 3.0f), 0.85f, (1.0f - u) * 0.90f),
                    KIND_FIRE_DECAL, false
                );
            }

            // 1.3 6 Arcs radiales (flicker_rate = 24.0, duty = 0.8)
            const float stepId = std::floor(static_cast<float>(timeSeconds) * 24.0f);
            for (int i = 0; i < 6; ++i) {
                const float fi = static_cast<float>(i);
                const float arcSeed = stepId * 0.37f + seedSalt + fi * 13.7f;
                if (gx_hash11(stepId * 1.91f + fi * 7.3f + seedSalt) > 0.80f) continue;
                const glm::vec3 arcDir = gx_unit_from_index(fi, stepId * 0.37f + seedSalt);
                const glm::vec3 arcMid = castPos + arcDir * 0.45f;
                renderer.submit(
                    m_fireFlashMesh,
                    m_whiteMaterial,
                    makeAlignedBillboardMatrix(arcMid, arcDir, camPos, camRight, 0.55f, 0.90f),
                    glm::vec4(stepId + fi * 11.3f, 0.35f, 0.45f, 1.0f - castAge / 0.35f),
                    KIND_LIGHTNING_BOLT
                );
            }

            // 1.4 22 Sparks (lifetime = 0.35 s, speed = 4..9)
            for (int i = 0; i < 22; ++i) {
                const float fi = static_cast<float>(i);
                const float h1 = gx_hash11(fi * 1.57f + seedSalt + 17.0f);
                const float h2 = gx_hash11(fi * 2.93f + seedSalt + 29.0f);
                const float life = 0.35f * (1.0f - 0.40f * h1);
                if (castAge > life) continue;
                const float u = castAge / life;
                const glm::vec3 dir = sampleDirectionInCone(i, castDir, 80.0f, seedSalt + 31.0f);
                const float spd = glm::mix(4.0f, 9.0f, h2);
                const glm::vec3 pos = castPos + dir * dampedDistance(spd, 4.5f, castAge);
                const glm::vec3 vel = dir * (spd * std::exp(-4.5f * castAge));
                const float sc = glm::mix(0.55f, 1.45f, h1) * (1.0f - u);
                const glm::vec3 col = glm::mix(glm::vec3(1.0f, 1.0f, 1.0f), glm::vec3(0.45f, 0.65f, 1.0f), u);
                renderer.submit(
                    m_fireFlashMesh,
                    m_whiteMaterial,
                    makeAlignedBillboardMatrix(pos, vel, camPos, camRight, 0.08f * sc, 0.32f * sc),
                    glm::vec4(col, 1.0f - u),
                    KIND_FIRE_FLASH
                );
            }

            // 1.5 Luz de cast (flash = 0.30 s, energy = 3.0)
            if (castAge <= 0.30f) {
                const float lFade = 1.0f - castAge / 0.30f;
                renderer.submitLight({
                    castPos,
                    4.5f,
                    LIGHTNING_LIGHT_COLOR,
                    3.0f * lFade * lFade
                });
            }
        }
    }

    // =========================================================================
    // FASE 2 — LIGHTNING PROJECTILE EN VUELO (lightning_projectile.tscn)
    // =========================================================================
    for (size_t eIdx = 0; eIdx < combatFrames[currentFrame].size(); ++eIdx) {
        const Entidad& e = combatFrames[currentFrame][eIdx];
        if (!e.isLightningBolt)
            continue;

        const glm::vec3 pos = e.transform.pos;
        const float age = static_cast<float>(e.animationAge >= 0.0 ? e.animationAge : timeSeconds);
        const float seedSalt = static_cast<float>(e.poolIndex >= 0 ? e.poolIndex * 59 + 19 : static_cast<int>(eIdx) * 37 + 19);

        // 2.1 Halo electrico azul
        renderer.submit(
            m_fireFlashMesh,
            m_whiteMaterial,
            makeBillboardMatrix(pos, camRight, camUp, camForward, 1.55f),
            glm::vec4(0.40f, 0.58f, 1.0f, 0.42f),
            KIND_FIRE_FLASH
        );

        // 2.2 Nucleo electrico (SphereMesh con KIND_FIRE_ORB)
        Transform orbTransform;
        orbTransform.pos = pos;
        orbTransform.rot = e.transform.rot;
        orbTransform.scale = glm::vec3(0.38f);
        renderer.submit(
            m_fireOrbMesh,
            m_whiteMaterial,
            orbTransform.toMatrix(),
            glm::vec4(0.55f, age * 3.0f, 0.95f, 0.95f),
            KIND_FIRE_ORB, false
        );

        // 2.3 5 Arcs radiales alrededor del nucleo (flicker_rate = 18.0, duty = 0.55)
        const float stepId = std::floor(static_cast<float>(timeSeconds) * 18.0f);
        for (int i = 0; i < 5; ++i) {
            const float fi = static_cast<float>(i);
            if (gx_hash11(stepId * 1.91f + fi * 7.3f + seedSalt) > 0.55f) continue;
            const glm::vec3 arcDir = gx_unit_from_index(fi, stepId * 0.37f + seedSalt);
            const glm::vec3 arcMid = pos + arcDir * 0.35f;
            renderer.submit(
                m_fireFlashMesh,
                m_whiteMaterial,
                makeAlignedBillboardMatrix(arcMid, arcDir, camPos, camRight, 0.48f, 0.72f),
                glm::vec4(stepId + fi * 13.1f, 0.40f, 0.50f, 0.95f),
                KIND_LIGHTNING_BOLT
            );
        }

        // 2.4 14 Crackle + 40 Sparks en vuelo alrededor del proyectil
        for (int i = 0; i < 14; ++i) {
            const float fi = static_cast<float>(i);
            const float cycle = gx_fract(age / 0.18f + fi / 14.0f);
            const glm::vec3 offsetDir = gx_unit_from_index(fi, seedSalt + std::floor(age / 0.18f + fi / 14.0f));
            const glm::vec3 pPos = pos + offsetDir * (0.12f + 0.32f * cycle);
            const float sz = 0.22f * (1.0f - cycle);
            renderer.submit(
                m_fireFlashMesh,
                m_whiteMaterial,
                makeBillboardMatrix(pPos, camRight, camUp, camForward, sz),
                glm::vec4(0.85f, 0.92f, 1.0f, 1.0f - cycle),
                KIND_FIRE_FLASH
            );
        }

        // 2.5 Luz puntual azul/blanca (energy ~ 2.2)
        const float wave = std::sin(age * 31.0f) * 0.5f + std::sin(age * 11.3f + 2.1f) * 0.5f;
        renderer.submitLight({
            pos,
            5.0f,
            LIGHTNING_LIGHT_COLOR,
            2.2f * (0.85f + 0.15f * wave)
        });
    }

    // =========================================================================
    // 2.6 DOBLE TRAIL ELECTRICO + SPARKS EN ESTELA (0.14 s outer / 0.10 s inner)
    // =========================================================================
    constexpr int LIGHTNING_TRAIL_TICKS = 18; // 0.30 s cubre ambos trails y sparks
    const int trailStartFrame = (std::max)(0, currentFrame - LIGHTNING_TRAIL_TICKS);
    for (int t = trailStartFrame; t <= currentFrame; ++t) {
        const int lagTicks = currentFrame - t;
        const float lagAge = static_cast<float>(lagTicks) * CombatSimulation::SECONDS_PER_TICK;

        for (size_t eIdx = 0; eIdx < combatFrames[t].size(); ++eIdx) {
            const Entidad& sample = combatFrames[t][eIdx];
            if (!sample.isLightningBolt)
                continue;

            const glm::vec3 histPos = sample.transform.pos;
            const glm::vec3 histDir = directionFromPitchYaw(sample.transform.rot);
            const float elemIdx = static_cast<float>(t * 23 + (sample.poolIndex >= 0 ? sample.poolIndex * 67 : static_cast<int>(eIdx) * 41));
            const float h1 = gx_hash11(elemIdx * 1.37f + 17.0f);
            const float h2 = gx_hash11(elemIdx * 2.71f + 31.0f);

            // Outer trail: lifetime = 0.14 s, width = 0.60, arco electrico a lo largo de la trayectoria
            if (lagTicks > 0 && lagAge <= 0.14f) {
                const float u = lagAge / 0.14f;
                const float stepId = std::floor(static_cast<float>(timeSeconds) * 20.0f);
                renderer.submit(
                    m_fireFlashMesh,
                    m_whiteMaterial,
                    makeAlignedBillboardMatrix(histPos, histDir, camPos, camRight, 0.60f * (1.0f - 0.5f * u), 0.72f),
                    glm::vec4(stepId + elemIdx * 0.31f, 0.32f, 0.55f, (1.0f - u) * 0.92f),
                    KIND_LIGHTNING_BOLT
                );
            }

            // Inner trail: lifetime = 0.10 s, width = 0.22, nucleo blanco-azul brillante
            if (lagTicks > 0 && lagAge <= 0.10f) {
                const float u = lagAge / 0.10f;
                renderer.submit(
                    m_fireFlashMesh,
                    m_whiteMaterial,
                    makeAlignedBillboardMatrix(histPos, histDir, camPos, camRight, 0.22f * (1.0f - 0.4f * u), 0.68f),
                    glm::vec4(0.90f, 0.96f, 1.0f, (1.0f - u) * 0.95f),
                    KIND_FIRE_FLASH
                );
            }

            // Sparks en la estela (lifetime = 0.30 s)
            if (lagAge <= 0.30f) {
                const float u = lagAge / 0.30f;
                const glm::vec3 spread = (gx_hash33(glm::vec3(elemIdx, 19.0f, 7.0f)) - glm::vec3(0.5f)) * 0.75f;
                const glm::vec3 spPos = histPos + spread * (0.2f + u);
                const float sc = 0.14f * (0.55f + 0.90f * h1) * (1.0f - u);
                renderer.submit(
                    m_fireFlashMesh,
                    m_whiteMaterial,
                    makeBillboardMatrix(spPos, camRight, camUp, camForward, sc),
                    glm::vec4(glm::mix(glm::vec3(1.0f), glm::vec3(0.45f, 0.65f, 1.0f), u), (1.0f - u) * (0.6f + 0.4f * h2)),
                    KIND_FIRE_FLASH
                );
            }
        }
    }
}

void IceLanceVFX::submitLightningImpact(
    Renderer& renderer,
    const ImpactVFX& impact,
    float age,
    bool isBounceOnly,
    const glm::vec3& camPos,
    const glm::vec3& camRight,
    const glm::vec3& camUp,
    const glm::vec3& camForward,
    double timeSeconds) const
{
    // =========================================================================
    // FASE 3 — LIGHTNING IMPACT (lightning_impact.tscn, duration = 2.50 s) y rebote corto
    // =========================================================================
    constexpr float GROUND_Y = 0.0f;
    const glm::vec3 normal = glm::length(impact.normal) > 0.0001f
        ? glm::normalize(impact.normal)
        : glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::mat3 surfaceBasis = gx_basis_from_normal(normal);
    const float seedSalt = static_cast<float>((impact.startTick * 97) % 997) +
        std::abs(impact.position.x * 17.0f + impact.position.z * 29.0f);
    const float randSeed = gx_hash11(seedSalt + 19.0f);

    // 1. Marcas sobre la superficie proyectadas en el suelo (evita planos verticales flotando al impactar personajes)
    glm::vec3 decalBasePos(0.0f);
    glm::mat3 decalBasis(1.0f);
    glm::vec3 decalNormal(0.0f, 1.0f, 0.0f);
    const bool hasGroundDecal = resolveImpactDecalSurface(impact.position, normal, 0.0f, decalBasePos, decalBasis, decalNormal);

    if (!isBounceOnly && hasGroundDecal) {
        // Scorch (lifetime = 2.5 s)
        if (age <= 2.5f) {
            const float u = age / 2.5f;
            const float grow = 1.0f - std::pow(1.0f - gx_smoothstep(0.0f, 0.08f, u), 3.0f);
            const float fade = 1.0f - gx_smoothstep(0.70f, 1.0f, u);
            const float scScale = 1.35f * grow;
            glm::mat4 scModel(1.0f);
            scModel[0] = glm::vec4(decalBasis[0] * scScale, 0.0f);
            scModel[1] = glm::vec4(decalBasis[1] * scScale, 0.0f);
            scModel[2] = glm::vec4(decalBasis[2] * scScale, 0.0f);
            scModel[3] = glm::vec4(decalBasePos + decalNormal * 0.022f, 1.0f);
            renderer.submit(
                m_fireDecalMesh,
                m_whiteMaterial,
                scModel,
                glm::vec4(1.0f - gx_smoothstep(0.0f, 0.35f, age), randSeed, 0.10f, 0.85f * fade),
                KIND_FIRE_DECAL, false
            );
        }

        // Burn / Glow electrico en superficie (lifetime = 1.0 s)
        if (age <= 1.0f) {
            const float u = age / 1.0f;
            const float grow = 1.0f - std::pow(1.0f - gx_smoothstep(0.0f, 0.10f, u), 3.0f);
            const float fade = 1.0f - gx_smoothstep(0.30f, 1.0f, u);
            const float burnScale = 1.45f * grow;
            glm::mat4 burnModel(1.0f);
            burnModel[0] = glm::vec4(decalBasis[0] * burnScale, 0.0f);
            burnModel[1] = glm::vec4(decalBasis[1] * burnScale, 0.0f);
            burnModel[2] = glm::vec4(decalBasis[2] * burnScale, 0.0f);
            burnModel[3] = glm::vec4(decalBasePos + decalNormal * 0.030f, 1.0f);
            renderer.submit(
                m_fireDecalMesh,
                m_whiteMaterial,
                burnModel,
                glm::vec4(grow, randSeed, 0.45f, fade * 0.75f),
                KIND_FIRE_DECAL, false
            );
        }
    }

    // Ring (lifetime = 0.35 s en impacto, 0.20 s en rebote)
    const float ringLife = isBounceOnly ? 0.20f : 0.35f;
    if (hasGroundDecal && age <= ringLife) {
        const float u = age / ringLife;
        const float grow = 1.0f - std::pow(1.0f - gx_smoothstep(0.0f, 0.80f, u), 3.0f);
        const float ringRad = glm::mix(0.12f, 0.92f, grow);
        const float fade = 1.0f - gx_smoothstep(0.35f, 1.0f, u);
        const float ringScale = isBounceOnly ? 0.90f : 1.85f;
        glm::mat4 ringModel(1.0f);
        ringModel[0] = glm::vec4(decalBasis[0] * ringScale, 0.0f);
        ringModel[1] = glm::vec4(decalBasis[1] * ringScale, 0.0f);
        ringModel[2] = glm::vec4(decalBasis[2] * ringScale, 0.0f);
        ringModel[3] = glm::vec4(decalBasePos + decalNormal * 0.038f, 1.0f);
        renderer.submit(
            m_fireDecalMesh,
            m_whiteMaterial,
            ringModel,
            glm::vec4(ringRad, randSeed, 0.85f, fade),
            KIND_FIRE_DECAL, false
        );
    }

    const glm::vec3 blastCenter = impact.position + normal * (isBounceOnly ? 0.20f : 0.45f);

    // 2. Flash inicial (lifetime = 0.12 s)
    if (age <= 0.12f) {
        const float u = age / 0.12f;
        const float curve = (u < 0.25f) ? glm::mix(0.5f, 1.0f, u / 0.25f) : glm::mix(1.0f, 0.3f, (u - 0.25f) / 0.75f);
        const float flashSize = (isBounceOnly ? 1.3f : 2.9f) * curve;
        const glm::vec3 col = glm::mix(glm::vec3(1.0f), glm::vec3(0.5f, 0.65f, 1.0f), u);
        renderer.submit(
            m_fireFlashMesh,
            m_whiteMaterial,
            makeBillboardMatrix(blastCenter, camRight, camUp, camForward, flashSize),
            glm::vec4(col, 1.0f - u),
            KIND_FIRE_FLASH
        );
    }

    // 3. Shock sphere (SphereMesh shell expandiendose durante 0.35 s)
    if (!isBounceOnly && age <= 0.35f) {
        const float u = age / 0.35f;
        const float sc = glm::mix(0.2f, 1.3f, u) * 0.85f;
        Transform shockT;
        shockT.pos = blastCenter;
        shockT.scale = glm::vec3(sc);
        renderer.submit(
            m_fireOrbMesh,
            m_whiteMaterial,
            shockT.toMatrix(),
            glm::vec4(0.55f, age * 3.0f, 0.95f, (1.0f - gx_smoothstep(0.4f, 1.0f, u)) * 0.75f),
            KIND_FIRE_ORB, false
        );
    }

    // 4. Arcs radiales (8 en impacto completo, 3 en rebote)
    const int arcCount = isBounceOnly ? 3 : 8;
    const float maxArcLife = isBounceOnly ? 0.30f : 0.65f;
    if (age <= maxArcLife) {
        const float stepId = std::floor(static_cast<float>(timeSeconds) * 16.0f);
        const float fade = 1.0f - gx_smoothstep(0.5f, 1.0f, age / maxArcLife);
        for (int i = 0; i < arcCount; ++i) {
            const float fi = static_cast<float>(i);
            if (gx_hash11(stepId * 1.91f + fi * 7.3f + seedSalt) > 0.75f) continue;
            const glm::vec3 arcDir = sampleDirectionInCone(i, normal, 150.0f, seedSalt + stepId * 0.37f);
            const float len = isBounceOnly ? 0.70f : 1.35f;
            const glm::vec3 arcMid = blastCenter + arcDir * (len * 0.5f);
            renderer.submit(
                m_fireFlashMesh,
                m_whiteMaterial,
                makeAlignedBillboardMatrix(arcMid, arcDir, camPos, camRight, 0.55f, len),
                glm::vec4(stepId + fi * 13.7f, 0.30f, 0.50f, fade),
                KIND_LIGHTNING_BOLT
            );
        }
    }

    // 5. Sparks (46 en impacto completo, 10 en rebote)
    const int sparkCount = isBounceOnly ? 10 : 46;
    const float maxSparkLife = isBounceOnly ? 0.35f : 0.85f;
    if (age <= maxSparkLife) {
        for (int i = 0; i < sparkCount; ++i) {
            const float fi = static_cast<float>(i);
            const float h1 = gx_hash11(fi * 1.23f + seedSalt + 113.0f);
            const float h2 = gx_hash11(fi * 2.51f + seedSalt + 127.0f);
            const float life = maxSparkLife * (1.0f - 0.45f * h1);
            if (age > life) continue;
            const float u = age / life;
            const glm::vec3 dir = sampleDirectionInCone(i, normal, 155.0f, seedSalt + 131.0f);
            const float spd = glm::mix(3.5f, 9.0f, h2) * (isBounceOnly ? 0.65f : 1.0f);
            glm::vec3 pos = blastCenter + dir * dampedDistance(spd, 2.5f, age);
            pos.y -= 0.5f * 4.0f * age * age;
            pos.y = (std::max)(pos.y, GROUND_Y + 0.03f);
            const glm::vec3 vel = dir * (spd * std::exp(-2.5f * age)) + glm::vec3(0.0f, -4.0f * age, 0.0f);
            const float sc = glm::mix(0.55f, 1.45f, h1) * (1.0f - u);
            const glm::vec3 col = glm::mix(glm::vec3(1.0f), glm::vec3(0.45f, 0.65f, 1.0f), u);
            renderer.submit(
                m_fireFlashMesh,
                m_whiteMaterial,
                makeAlignedBillboardMatrix(pos, vel, camPos, camRight, 0.09f * sc, 0.36f * sc),
                glm::vec4(col, 1.0f - u),
                KIND_FIRE_FLASH
            );
        }
    }

    // 6. Luz intensa de impacto (energy ~ 7.0)
    const float flashDur = isBounceOnly ? 0.22f : 0.60f;
    if (age < flashDur) {
        const float lFade = 1.0f - age / flashDur;
        renderer.submitLight({
            impact.position + normal * 0.70f,
            isBounceOnly ? 4.0f : 7.5f,
            LIGHTNING_LIGHT_COLOR,
            (isBounceOnly ? 2.4f : 7.0f) * lFade * lFade
        });
    }
}

void IceLanceVFX::submitEarthCastAndFlight(
    Renderer& renderer,
    const std::vector<std::vector<Entidad>>& combatFrames,
    int currentFrame,
    const glm::vec3& camPos,
    const glm::vec3& camRight,
    const glm::vec3& camUp,
    const glm::vec3& camForward,
    double timeSeconds) const
{
    // =========================================================================
    // FASE 1 — EARTH CAST (0.30 s, reutilizando polvo, piedrecitas y flash)
    // =========================================================================
    constexpr int CAST_WINDOW_TICKS = 19; // ~0.31 s a 60 Hz
    const int castStartFrame = (std::max)(0, currentFrame - CAST_WINDOW_TICKS);
    for (int t = castStartFrame; t <= currentFrame; ++t) {
        const float castAge = static_cast<float>(currentFrame - t) * CombatSimulation::SECONDS_PER_TICK;
        if (castAge > 0.30f) continue;

        for (size_t eIdx = 0; eIdx < combatFrames[t].size(); ++eIdx) {
            const Entidad& e = combatFrames[t][eIdx];
            if (!e.isEarthSpike || e.animationAge < 0.0 || e.animationAge > 0.008)
                continue;

            const glm::vec3 castPos = e.transform.pos;
            const glm::vec3 castDir = directionFromPitchYaw(e.transform.rot);
            const float seedSalt = static_cast<float>(t * 37 + (e.poolIndex >= 0 ? e.poolIndex * 71 : static_cast<int>(eIdx) * 47));

            // Flash marron/naranja corto (0.12 s)
            if (castAge <= 0.12f) {
                const float u = castAge / 0.12f;
                renderer.submit(
                    m_fireFlashMesh,
                    m_whiteMaterial,
                    makeBillboardMatrix(castPos, camRight, camUp, camForward, 1.45f * (1.0f - 0.5f * u)),
                    glm::vec4(1.0f, 0.69f, 0.38f, 1.0f - u),
                    KIND_FIRE_FLASH
                );
            }

            // Nube de polvo (4 puffs)
            for (int i = 0; i < 4; ++i) {
                const float fi = static_cast<float>(i);
                const float h1 = gx_hash11(fi * 1.43f + seedSalt);
                const float u = castAge / 0.30f;
                const glm::vec3 dir = sampleDirectionInCone(i, castDir, 65.0f, seedSalt + 7.0f);
                const glm::vec3 pos = castPos + dir * (0.4f * castAge) + glm::vec3(0.0f, 0.3f * castAge, 0.0f);
                renderer.submit(
                    m_fireSmokeMesh,
                    m_whiteMaterial,
                    makeRotatedBillboardMatrix(pos, camRight, camUp, camForward, 0.75f * (0.5f + u), h1 * GX_TAU),
                    glm::vec4(0.40f, 0.33f, 0.27f, (1.0f - u) * 0.55f),
                    KIND_FIRE_SMOKE
                );
            }

            // 5 piedrecitas
            for (int i = 0; i < 5; ++i) {
                const float fi = static_cast<float>(i);
                const float h1 = gx_hash11(fi * 1.71f + seedSalt + 13.0f);
                const float u = castAge / 0.30f;
                const glm::vec3 dir = sampleDirectionInCone(i, castDir, 70.0f, seedSalt + 19.0f);
                glm::vec3 pos = castPos + dir * (2.6f * castAge);
                pos.y -= 0.5f * 6.0f * castAge * castAge;
                Transform pT;
                pT.pos = pos;
                pT.rot = glm::vec3(castAge * 6.0f, h1 * GX_TAU, castAge * 5.0f);
                pT.scale = glm::vec3(0.11f * (1.0f - u));
                renderer.submit(m_earthRockMesh, m_whiteMaterial, pT.toMatrix(), glm::vec4(0.45f, 0.37f, 0.30f, 1.0f), 0);
            }
        }
    }

    // =========================================================================
    // FASE 2 — EARTH PROJECTILE EN VUELO (rock_throw.tscn)
    // =========================================================================
    for (size_t eIdx = 0; eIdx < combatFrames[currentFrame].size(); ++eIdx) {
        const Entidad& e = combatFrames[currentFrame][eIdx];
        if (!e.isEarthSpike)
            continue;

        const glm::vec3 pos = e.transform.pos;
        const float age = static_cast<float>(e.animationAge >= 0.0 ? e.animationAge : timeSeconds);

        // Luz calida sutil acompaniando a la roca
        const int shadowLight = renderer.submitLight({
            pos,
            3.5f,
            EARTH_LIGHT_COLOR,
            1.1f
        });

        // Roca principal (rock.obj) con rotacion angular_velocity = 360 deg/s
        Transform rockT;
        rockT.pos = pos;
        rockT.rot = e.transform.rot;
        rockT.rot.z = std::fmod(age * GX_TAU, GX_TAU);
        rockT.rot.x += std::fmod(age * 2.5f, GX_TAU);
        rockT.scale = glm::vec3(0.68f);
        renderer.submit(
            m_earthRockMesh,
            m_whiteMaterial,
            rockT.toMatrix(),
            glm::vec4(0.42f, 0.34f, 0.28f, 1.0f),
            0, true, shadowLight
        );
    }

    // =========================================================================
    // 2.5 TRAIL DE ROCK THROW (Trail polvo, Pebbles, Streak)
    // =========================================================================
    constexpr int EARTH_TRAIL_TICKS = 36; // 0.60 s a 60 Hz
    const int trailStartFrame = (std::max)(0, currentFrame - EARTH_TRAIL_TICKS);
    for (int t = trailStartFrame; t <= currentFrame; ++t) {
        const int lagTicks = currentFrame - t;
        const float lagAge = static_cast<float>(lagTicks) * CombatSimulation::SECONDS_PER_TICK;

        for (size_t eIdx = 0; eIdx < combatFrames[t].size(); ++eIdx) {
            const Entidad& sample = combatFrames[t][eIdx];
            if (!sample.isEarthSpike)
                continue;

            const glm::vec3 histPos = sample.transform.pos;
            const glm::vec3 histDir = directionFromPitchYaw(sample.transform.rot);
            const float elemIdx = static_cast<float>(t * 29 + (sample.poolIndex >= 0 ? sample.poolIndex * 73 : static_cast<int>(eIdx) * 43));
            const float h1 = gx_hash11(elemIdx * 1.33f + 11.0f);
            const float h2 = gx_hash11(elemIdx * 2.57f + 23.0f);

            // A) Trail de polvo marron/gris (0.60 s)
            if (t % 2 == 0 && lagAge <= 0.60f) {
                const float u = lagAge / 0.60f;
                const glm::vec3 randOff = (gx_hash33(glm::vec3(elemIdx, 13.0f, 5.0f)) - glm::vec3(0.5f)) * 0.35f;
                glm::vec3 dustPos = histPos + randOff * (0.25f + u);
                dustPos.y += 0.4f * lagAge;
                const float sz = 0.65f * glm::mix(0.4f, 1.0f, gx_smoothstep(0.0f, 0.3f, u)) * (0.75f + 0.5f * h1);
                const float alpha = (1.0f - gx_smoothstep(0.35f, 1.0f, u)) * 0.52f;
                const glm::vec3 dustCol = glm::mix(glm::vec3(0.37f, 0.31f, 0.27f), glm::vec3(0.23f, 0.19f, 0.17f), u);
                renderer.submit(
                    m_fireSmokeMesh,
                    m_whiteMaterial,
                    makeRotatedBillboardMatrix(dustPos, camRight, camUp, camForward, sz, h2 * GX_TAU + lagAge * 0.7f),
                    glm::vec4(dustCol, alpha),
                    KIND_FIRE_SMOKE
                );
            }

            // B) Pebbles (piedritas que salen alrededor y caen ligeramente)
            if (t % 3 == 0 && lagAge <= 0.45f) {
                const float u = lagAge / 0.45f;
                const glm::vec3 spread = (gx_hash33(glm::vec3(elemIdx, 31.0f, 9.0f)) - glm::vec3(0.5f)) * 1.4f;
                glm::vec3 pebPos = histPos + spread * lagAge;
                pebPos.y -= 0.5f * 5.0f * lagAge * lagAge;
                Transform pebT;
                pebT.pos = pebPos;
                pebT.rot = glm::vec3(lagAge * 7.0f, h1 * GX_TAU, lagAge * 5.0f);
                pebT.scale = glm::vec3(0.11f * (1.0f - 0.7f * u));
                renderer.submit(m_earthRockMesh, m_whiteMaterial, pebT.toMatrix(), glm::vec4(0.48f, 0.40f, 0.32f, 1.0f), 0);
            }

            // C) Streak (lineas rapidas de movimiento detras del proyectil, 0.18 s)
            if (lagTicks > 0 && lagAge <= 0.18f) {
                const float u = lagAge / 0.18f;
                renderer.submit(
                    m_fireFlashMesh,
                    m_whiteMaterial,
                    makeAlignedBillboardMatrix(histPos, histDir, camPos, camRight, 0.24f * (1.0f - u), 0.75f),
                    glm::vec4(0.85f, 0.72f, 0.55f, (1.0f - u) * 0.65f),
                    KIND_FIRE_FLASH
                );
            }
        }
    }
}

void IceLanceVFX::submitEarthImpact(
    Renderer& renderer,
    const ImpactVFX& impact,
    float age,
    bool isBounceOnly,
    const glm::vec3& camPos,
    const glm::vec3& camRight,
    const glm::vec3& camUp,
    const glm::vec3& camForward) const
{
    // =========================================================================
    // FASE 3 — EARTH IMPACT (rock_hit.tscn, duration = 1.60 s) y rebote corto
    // =========================================================================
    constexpr float GROUND_Y = 0.0f;
    const glm::vec3 normal = glm::length(impact.normal) > 0.0001f
        ? glm::normalize(impact.normal)
        : glm::vec3(0.0f, 1.0f, 0.0f);
    const float seedSalt = static_cast<float>((impact.startTick * 83) % 997) +
        std::abs(impact.position.x * 13.0f + impact.position.z * 23.0f);
    const glm::vec3 blastCenter = impact.position + normal * (isBounceOnly ? 0.18f : 0.35f);

    // 1. Flash inicial corto (0.14 s)
    if (age <= 0.14f) {
        const float u = age / 0.14f;
        const float curve = (u < 0.3f) ? glm::mix(0.4f, 1.0f, u / 0.3f) : glm::mix(1.0f, 0.8f, (u - 0.3f) / 0.7f);
        const glm::vec3 col = glm::mix(glm::vec3(1.0f, 0.96f, 0.86f), glm::vec3(1.0f, 0.70f, 0.28f), u);
        renderer.submit(
            m_fireFlashMesh,
            m_whiteMaterial,
            makeBillboardMatrix(blastCenter, camRight, camUp, camForward, (isBounceOnly ? 1.1f : 2.1f) * curve),
            glm::vec4(col, 1.0f - u),
            KIND_FIRE_FLASH
        );
    }

    // 2. Burst (0.32 s)
    if (!isBounceOnly && age <= 0.32f) {
        const float u = age / 0.32f;
        const glm::vec3 col = glm::mix(glm::vec3(1.0f, 0.88f, 0.62f), glm::vec3(0.72f, 0.31f, 0.10f), u);
        renderer.submit(
            m_fireFlameMesh,
            m_whiteMaterial,
            makeBillboardMatrix(blastCenter, camRight, camUp, camForward, 1.85f * glm::mix(0.3f, 1.1f, u)),
            glm::vec4(col, (1.0f - u) * 0.85f),
            KIND_FIRE_FLAME
        );
    }

    // 3. Chips (fragmentos de roca low-poly orientados con la normal, con gravedad y rebote)
    const int chipCount = isBounceOnly ? 4 : 20;
    const float maxChipLife = isBounceOnly ? 0.38f : 1.10f;
    if (age <= maxChipLife) {
        for (int i = 0; i < chipCount; ++i) {
            const float fi = static_cast<float>(i);
            const float h1 = gx_hash11(fi * 1.29f + seedSalt + 17.0f);
            const float h2 = gx_hash11(fi * 2.53f + seedSalt + 29.0f);
            const float life = maxChipLife * (0.70f + 0.30f * h1);
            if (age > life) continue;

            const float u = age / life;
            const glm::vec3 dir = sampleDirectionInCone(i, normal, 130.0f, seedSalt + 41.0f);
            const float spd = glm::mix(3.0f, 7.5f, h2) * (isBounceOnly ? 0.6f : 1.0f);
            glm::vec3 pos = blastCenter + dir * (spd * age);
            pos.y -= 0.5f * 9.5f * age * age;
            if (pos.y < GROUND_Y + 0.05f) {
                pos.y = GROUND_Y + 0.05f + std::abs(pos.y - GROUND_Y) * 0.25f;
            }
            Transform chipT;
            chipT.pos = pos;
            chipT.rot = glm::vec3(age * 8.0f * (0.5f + h1), h2 * GX_TAU, age * 6.0f);
            chipT.scale = glm::vec3((isBounceOnly ? 0.14f : 0.22f) * (0.6f + 0.6f * h2) * (1.0f - gx_smoothstep(0.7f, 1.0f, u)));
            renderer.submit(m_earthRockMesh, m_whiteMaterial, chipT.toMatrix(), glm::vec4(0.45f, 0.36f, 0.29f, 1.0f), 0);
        }
    }

    // 4. Dust (polvo marron/gris que se expande y asciende)
    const int dustCount = isBounceOnly ? 3 : 12;
    const float maxDustLife = isBounceOnly ? 0.38f : 1.45f;
    if (age <= maxDustLife) {
        for (int i = 0; i < dustCount; ++i) {
            const float fi = static_cast<float>(i);
            const float h1 = gx_hash11(fi * 1.47f + seedSalt + 61.0f);
            const float h2 = gx_hash11(fi * 2.71f + seedSalt + 73.0f);
            const float life = maxDustLife * (0.70f + 0.30f * h1);
            if (age > life) continue;

            const float u = age / life;
            const glm::vec3 dir = sampleDirectionInCone(i, normal, 120.0f, seedSalt + 83.0f);
            glm::vec3 pos = blastCenter + dir * dampedDistance(glm::mix(1.2f, 2.8f, h2), 2.5f, age);
            pos.y += 0.6f * age;
            pos.y = (std::max)(pos.y, GROUND_Y + 0.15f);
            const float sz = (isBounceOnly ? 0.7f : 1.35f) * (0.8f + 0.45f * h1) * glm::mix(0.4f, 1.25f, u);
            const float alpha = gx_smoothstep(0.0f, 0.15f, u) * (1.0f - gx_smoothstep(0.45f, 1.0f, u)) * 0.58f;
            const glm::vec3 dustCol = glm::mix(glm::vec3(0.42f, 0.35f, 0.29f), glm::vec3(0.24f, 0.20f, 0.18f), u);
            renderer.submit(
                m_fireSmokeMesh,
                m_whiteMaterial,
                makeRotatedBillboardMatrix(pos, camRight, camUp, camForward, sz, h2 * GX_TAU + age * 0.5f),
                glm::vec4(dustCol, alpha),
                KIND_FIRE_SMOKE
            );
        }
    }

    // 5. Sparks (pequenas chispas calidas)
    const int sparkCount = isBounceOnly ? 4 : 18;
    const float maxSparkLife = isBounceOnly ? 0.30f : 0.70f;
    if (age <= maxSparkLife) {
        for (int i = 0; i < sparkCount; ++i) {
            const float fi = static_cast<float>(i);
            const float h1 = gx_hash11(fi * 1.19f + seedSalt + 101.0f);
            const float h2 = gx_hash11(fi * 2.41f + seedSalt + 113.0f);
            const float life = maxSparkLife * (0.65f + 0.35f * h1);
            if (age > life) continue;

            const float u = age / life;
            const glm::vec3 dir = sampleDirectionInCone(i, normal, 145.0f, seedSalt + 127.0f);
            const float spd = glm::mix(3.0f, 7.0f, h2);
            glm::vec3 pos = blastCenter + dir * dampedDistance(spd, 3.0f, age);
            pos.y -= 0.5f * 6.0f * age * age;
            const glm::vec3 vel = dir * (spd * std::exp(-3.0f * age)) + glm::vec3(0.0f, -6.0f * age, 0.0f);
            const float sc = (0.6f + 0.8f * h1) * (1.0f - u);
            renderer.submit(
                m_fireFlashMesh,
                m_whiteMaterial,
                makeAlignedBillboardMatrix(pos, vel, camPos, camRight, 0.07f * sc, 0.28f * sc),
                glm::vec4(1.0f, 0.75f, 0.35f, 1.0f - u),
                KIND_FIRE_FLASH
            );
        }
    }

    // 6. Luz breve (OmniLight3D)
    const float flashDur = isBounceOnly ? 0.18f : 0.45f;
    if (age < flashDur) {
        const float lFade = 1.0f - age / flashDur;
        renderer.submitLight({
            impact.position + normal * 0.55f,
            isBounceOnly ? 3.5f : 6.0f,
            EARTH_LIGHT_COLOR,
            (isBounceOnly ? 1.8f : 4.2f) * lFade * lFade
        });
    }
}

void IceLanceVFX::submitWindCastAndFlight(
    Renderer& renderer,
    const std::vector<std::vector<Entidad>>& combatFrames,
    int currentFrame,
    const glm::vec3& camPos,
    const glm::vec3& camRight,
    const glm::vec3& camUp,
    const glm::vec3& camForward,
    double timeSeconds) const
{
    if (currentFrame < 0 || currentFrame >= static_cast<int>(combatFrames.size())) return;
    if (!m_fireOrbMesh || !m_fireFlashMesh || !m_fireDecalMesh || !m_fireSmokeMesh || !m_whiteTexture) return;

    const auto& frameEntities = combatFrames[currentFrame];

    for (size_t eIdx = 0; eIdx < frameEntities.size(); ++eIdx) {
        const Entidad& e = frameEntities[eIdx];
        if (!e.isWindBlade) continue;

        const glm::vec3 pos = e.transform.pos;
        const glm::vec3 vel = directionFromPitchYaw(e.transform.rot);
        const float baseScale = (std::max)(0.55f, e.transform.scale.x * 0.50f);
        const float t = static_cast<float>(timeSeconds);
        const float seed = static_cast<float>(e.poolIndex >= 0 ? e.poolIndex * 73 : static_cast<int>(eIdx) * 43) * 0.37f;

        // ------------------------------------------------------------------
        // PHASE 1: CAST (primeros instantes del proyectil)
        // ------------------------------------------------------------------
        if (e.animationAge <= 0.008f) {
            const float castProgress = gx_clamp(e.animationAge / 0.008f, 0.0f, 1.0f);
            const float castFade = 1.0f - castProgress;

            // Anillo/remolino de aire comprimido en el punto de cast
            const glm::mat4 castSwirlMat = glm::rotate(
                makeAxisAlignedMatrix(pos, vel, baseScale * (0.85f + castProgress * 1.15f)),
                t * 10.0f + seed,
                glm::vec3(0.0f, 1.0f, 0.0f)
            );
            renderer.submit(
                m_fireDecalMesh,
                m_whiteMaterial,
                castSwirlMat,
                glm::vec4(0.82f, 0.96f, 0.92f, 0.72f * castFade),
                KIND_WIND_DECAL, false
            );

            // Líneas curvas de viento convergiendo
            const glm::vec3 upHint = (std::abs(vel.y) > 0.9f) ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
            const glm::vec3 right = glm::normalize(glm::cross(upHint, vel));
            const glm::vec3 up = glm::normalize(glm::cross(vel, right));
            for (int k = 0; k < 4; ++k) {
                const float angle = seed + static_cast<float>(k) * 1.5707963f + t * 8.0f;
                const glm::vec3 radial = std::cos(angle) * right + std::sin(angle) * up;
                const glm::vec3 streakPos = pos + radial * (baseScale * (0.9f - castProgress * 0.5f));
                const glm::mat4 streakMat = makeRotatedBillboardMatrix(
                    streakPos, camRight, camUp, camForward, baseScale * 0.75f, angle
                );
                renderer.submit(
                    m_fireFlashMesh,
                    m_whiteMaterial,
                    streakMat,
                    glm::vec4(0.88f, 0.98f, 0.95f, 0.75f * castFade),
                    KIND_WIND_STREAK
                );
            }
        }

        // ------------------------------------------------------------------
        // PHASE 2: PROJECTILE (Orbe de aire comprimido + corrientes en espiral)
        // ------------------------------------------------------------------
        // 2.1 Orbe interior de aire comprimido (Himmelblau wind preset: tint dff7ee / body 9ab0a8)
        glm::mat4 coreOrbMat = glm::translate(glm::mat4(1.0f), pos);
        coreOrbMat = glm::rotate(coreOrbMat, t * 5.2f + seed, vel);
        coreOrbMat = glm::scale(coreOrbMat, glm::vec3(baseScale * 0.68f));
        renderer.submit(
            m_fireOrbMesh,
            m_whiteMaterial,
            coreOrbMat,
            glm::vec4(0.87f, 0.97f, 0.93f, 0.88f),
            KIND_WIND_ORB, false
        );

        // 2.2 Capa exterior translúcida de aire giratorio
        glm::mat4 outerOrbMat = glm::translate(glm::mat4(1.0f), pos);
        outerOrbMat = glm::rotate(outerOrbMat, -t * 7.5f + seed, glm::normalize(vel + glm::vec3(0.2f, 0.3f, 0.1f)));
        outerOrbMat = glm::scale(outerOrbMat, glm::vec3(baseScale * 1.02f));
        renderer.submit(
            m_fireOrbMesh,
            m_whiteMaterial,
            outerOrbMat,
            glm::vec4(0.95f, 1.00f, 0.98f, 0.42f),
            KIND_WIND_ORB, false
        );

        // 2.3 Corrientes curvas / espirales rodeando el orbe
        for (int s = 0; s < 3; ++s) {
            const float phase = t * 6.5f + seed + static_cast<float>(s) * 2.094395f;
            const glm::vec3 offsetDir = glm::normalize(glm::vec3(std::cos(phase), std::sin(phase * 1.3f), std::sin(phase)));
            const glm::vec3 streakPos = pos + offsetDir * (baseScale * 0.42f);
            const glm::mat4 streakMat = makeRotatedBillboardMatrix(
                streakPos, camRight, camUp, camForward, baseScale * 0.95f, phase
            );
            renderer.submit(
                m_fireFlashMesh,
                m_whiteMaterial,
                streakMat,
                glm::vec4(0.90f, 0.98f, 0.95f, 0.72f),
                KIND_WIND_STREAK
            );
        }

        // ------------------------------------------------------------------
        // PHASE 2.4: TRAIL (Estela de remolinos y partículas de aire desde combatFrames)
        // ------------------------------------------------------------------
        constexpr int WIND_TRAIL_TICKS = 16;
        const int trailStart = (std::max)(0, currentFrame - WIND_TRAIL_TICKS);
        for (int f = currentFrame - 1; f >= trailStart; --f) {
            const int back = currentFrame - f;
            const float ratio = 1.0f - static_cast<float>(back) / static_cast<float>(WIND_TRAIL_TICKS + 1);
            for (size_t pIdx = 0; pIdx < combatFrames[f].size(); ++pIdx) {
                const Entidad& prevE = combatFrames[f][pIdx];
                if (!prevE.isWindBlade) continue;
                if (e.poolIndex >= 0 && prevE.poolIndex != e.poolIndex) continue;

                const float trailScale = baseScale * (0.80f * ratio + 0.15f);
                if (back % 2 == 1) {
                    const glm::mat4 trailStreakMat = makeRotatedBillboardMatrix(
                        prevE.transform.pos,
                        camRight,
                        camUp,
                        camForward,
                        trailScale * 1.15f,
                        t * 7.0f + static_cast<float>(back) * 0.85f + seed
                    );
                    renderer.submit(
                        m_fireFlashMesh,
                        m_whiteMaterial,
                        trailStreakMat,
                        glm::vec4(0.84f, 0.96f, 0.92f, 0.44f * ratio),
                        KIND_WIND_STREAK
                    );
                }

                if (back % 3 == 0) {
                    const glm::mat4 mistMat = makeRotatedBillboardMatrix(
                        prevE.transform.pos,
                        camRight,
                        camUp,
                        camForward,
                        trailScale * 0.85f,
                        seed + static_cast<float>(back) * 0.5f
                    );
                    renderer.submit(
                        m_fireSmokeMesh,
                        m_whiteMaterial,
                        mistMat,
                        glm::vec4(0.86f, 0.95f, 0.93f, 0.28f * ratio),
                        KIND_FIRE_SMOKE
                    );
                }
                break;
            }
        }

        // 2.5 Luz sutil del proyectil
        renderer.submitLight({
            pos,
            baseScale * 3.8f,
            WIND_LIGHT_COLOR,
            1.65f
        });
    }
}

void IceLanceVFX::submitWindImpact(
    Renderer& renderer,
    const ImpactVFX& impact,
    float age,
    bool isBounceOnly,
    const glm::vec3& camPos,
    const glm::vec3& camRight,
    const glm::vec3& camUp,
    const glm::vec3& camForward) const
{
    if (!m_fireOrbMesh || !m_fireFlashMesh || !m_fireDecalMesh || !m_fireSmokeMesh || !m_whiteTexture) return;
    (void)camPos;

    const float duration = isBounceOnly ? 0.40f : 1.20f;
    const float progress = gx_clamp(age / duration, 0.0f, 1.0f);
    if (progress >= 1.0f) return;

    const glm::vec3 normal = (glm::length(impact.normal) > 0.001f)
        ? glm::normalize(impact.normal)
        : glm::vec3(0.0f, 1.0f, 0.0f);

    const float scaleMult = isBounceOnly ? 0.58f : 1.0f;
    const float alphaMult = isBounceOnly ? 0.65f : 1.0f;
    const float seed = gx_hash11(impact.position.x * 13.7f + impact.position.z * 7.3f) * 100.0f;

    // 1. Onda expansiva / remolino superficial proyectado sobre el suelo (Himmelblau wind-hit)
    const float ringExpand = 0.45f + gx_smoothstep(0.0f, 0.65f, progress) * 2.45f;
    const float ringFade = 1.0f - gx_smoothstep(0.15f, 1.0f, progress);
    glm::vec3 decalPos(0.0f);
    glm::mat3 decalBasis(1.0f);
    glm::vec3 decalNormal(0.0f, 1.0f, 0.0f);
    if (resolveImpactDecalSurface(impact.position, normal, 0.04f, decalPos, decalBasis, decalNormal)) {
        const glm::mat4 decalMat = glm::rotate(
            makeAxisAlignedMatrix(decalPos, decalNormal, 1.35f * scaleMult * ringExpand),
            age * 6.5f + seed,
            glm::vec3(0.0f, 1.0f, 0.0f)
        );
        renderer.submit(
            m_fireDecalMesh,
            m_whiteMaterial,
            decalMat,
            glm::vec4(0.15f + progress * 0.78f, gx_fract(seed * 0.13f), 0.0f, 0.85f * ringFade * alphaMult),
            KIND_WIND_DECAL, false
        );
    }

    // 2. Esfera de aire comprimido que se expande y disipa rápidamente
    if (progress < 0.55f) {
        const float shellP = progress / 0.55f;
        const float shellScale = (0.45f + shellP * 1.85f) * scaleMult;
        const float shellFade = (1.0f - shellP) * (1.0f - shellP);
        glm::mat4 shellMat = glm::translate(glm::mat4(1.0f), impact.position + normal * 0.25f);
        shellMat = glm::rotate(shellMat, age * 8.0f + seed, normal);
        shellMat = glm::scale(shellMat, glm::vec3(shellScale));
        renderer.submit(
            m_fireOrbMesh,
            m_whiteMaterial,
            shellMat,
            glm::vec4(0.90f, 0.98f, 0.95f, 0.72f * shellFade * alphaMult),
            KIND_WIND_ORB, false
        );
    }

    const glm::vec3 upHint = (std::abs(normal.y) > 0.9f) ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::vec3 tangent = glm::normalize(glm::cross(upHint, normal));
    const glm::vec3 bitangent = glm::normalize(glm::cross(normal, tangent));

    // 3. Ráfagas curvas de viento saliendo hacia afuera
    const int streakCount = isBounceOnly ? 4 : 8;
    for (int i = 0; i < streakCount; ++i) {
        const float angle = seed + static_cast<float>(i) * (GX_TAU / static_cast<float>(streakCount));
        const glm::vec3 dir = glm::normalize(normal * 0.45f + (std::cos(angle) * tangent + std::sin(angle) * bitangent) * 0.9f);
        const float dist = dampedDistance(age, isBounceOnly ? 4.2f : 6.8f, 3.6f) * scaleMult;
        const glm::vec3 pos = impact.position + normal * 0.15f + dir * dist;
        const float streakFade = 1.0f - gx_smoothstep(0.08f, 0.75f, progress);
        if (streakFade <= 0.01f) continue;

        const glm::mat4 streakMat = makeRotatedBillboardMatrix(
            pos,
            camRight,
            camUp,
            camForward,
            (0.65f + progress * 0.75f) * scaleMult,
            static_cast<float>(i) * 0.9f + age * 5.0f
        );
        renderer.submit(
            m_fireFlashMesh,
            m_whiteMaterial,
            streakMat,
            glm::vec4(0.88f, 0.98f, 0.95f, 0.80f * streakFade * alphaMult),
            KIND_WIND_STREAK
        );
    }

    // 4. Partículas de polvo / aire disipándose
    const int dustCount = isBounceOnly ? 3 : 6;
    for (int i = 0; i < dustCount; ++i) {
        const float angle = seed + 0.5f + static_cast<float>(i) * (GX_TAU / static_cast<float>(dustCount));
        const glm::vec3 dir = glm::normalize(normal * 0.35f + (std::cos(angle) * tangent + std::sin(angle) * bitangent) * 0.95f);
        const float dist = dampedDistance(age, isBounceOnly ? 2.5f : 4.2f, 2.8f) * scaleMult;
        const glm::vec3 pos = impact.position + normal * 0.18f + dir * dist;
        const float dustFade = 1.0f - gx_smoothstep(0.20f, 1.0f, progress);
        if (dustFade <= 0.01f) continue;

        const glm::mat4 dustMat = makeRotatedBillboardMatrix(
            pos,
            camRight,
            camUp,
            camForward,
            (0.55f + progress * 0.85f) * scaleMult,
            seed + static_cast<float>(i)
        );
        renderer.submit(
            m_fireSmokeMesh,
            m_whiteMaterial,
            dustMat,
            glm::vec4(0.86f, 0.95f, 0.93f, 0.36f * dustFade * alphaMult),
            KIND_FIRE_SMOKE
        );
    }

    // 5. Luz breve de impacto
    const float flashDur = isBounceOnly ? 0.14f : 0.32f;
    if (age < flashDur) {
        const float lFade = 1.0f - age / flashDur;
        renderer.submitLight({
            impact.position + normal * 0.45f,
            isBounceOnly ? 3.2f : 5.5f,
            WIND_LIGHT_COLOR,
            (isBounceOnly ? 1.4f : 3.2f) * lFade * lFade
        });
    }
}

void IceLanceVFX::submitWaterCastAndFlight(
    Renderer& renderer,
    const std::vector<std::vector<Entidad>>& combatFrames,
    int currentFrame,
    const glm::vec3& camPos,
    const glm::vec3& camRight,
    const glm::vec3& camUp,
    const glm::vec3& camForward,
    double timeSeconds) const
{
    if (currentFrame < 0 || currentFrame >= static_cast<int>(combatFrames.size())) return;
    if (!m_fireOrbMesh || !m_fireFlashMesh || !m_fireDecalMesh || !m_fireSmokeMesh || !m_whiteTexture) return;
    (void)camPos;

    const glm::vec3 WATER_LIGHT_COLOR(0.32f, 0.78f, 0.96f);
    const auto& frameEntities = combatFrames[currentFrame];

    for (size_t eIdx = 0; eIdx < frameEntities.size(); ++eIdx) {
        const Entidad& e = frameEntities[eIdx];
        if (!e.isWaterBolt) continue;

        const glm::vec3 pos = e.transform.pos;
        const glm::vec3 vel = directionFromPitchYaw(e.transform.rot);
        const float baseScale = (std::max)(0.52f, e.transform.scale.x * 0.52f);
        const float t = static_cast<float>(timeSeconds);
        const float seed = static_cast<float>(e.poolIndex >= 0 ? e.poolIndex * 73 : static_cast<int>(eIdx) * 43) * 0.37f;

        // ------------------------------------------------------------------
        // PHASE 1: CAST (concentración de agua + anillo/remolino + gotas)
        // ------------------------------------------------------------------
        if (e.animationAge <= 0.008f) {
            const float castProgress = gx_clamp(e.animationAge / 0.008f, 0.0f, 1.0f);
            const float castFade = 1.0f - castProgress;

            const glm::mat4 castRingMat = glm::rotate(
                makeAxisAlignedMatrix(pos, vel, baseScale * (0.8f + castProgress * 1.1f)),
                t * 9.0f + seed,
                glm::vec3(0.0f, 1.0f, 0.0f)
            );
            renderer.submit(
                m_fireDecalMesh,
                m_whiteMaterial,
                castRingMat,
                glm::vec4(0.55f, 0.88f, 0.98f, 0.68f * castFade),
                KIND_WATER_MIST, false
            );

            const glm::vec3 upHint = (std::abs(vel.y) > 0.9f) ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
            const glm::vec3 right = glm::normalize(glm::cross(upHint, vel));
            const glm::vec3 up = glm::normalize(glm::cross(vel, right));
            for (int k = 0; k < 5; ++k) {
                const float angle = seed + static_cast<float>(k) * (GX_TAU / 5.0f) + t * 7.0f;
                const glm::vec3 radial = std::cos(angle) * right + std::sin(angle) * up;
                const glm::vec3 dropPos = pos + radial * (baseScale * (0.85f - castProgress * 0.45f));
                const glm::mat4 dropMat = makeRotatedBillboardMatrix(
                    dropPos, camRight, camUp, camForward, baseScale * 0.32f, angle
                );
                renderer.submit(
                    m_fireFlashMesh,
                    m_whiteMaterial,
                    dropMat,
                    glm::vec4(0.75f, 0.94f, 1.00f, 0.85f * castFade),
                    KIND_WATER_DROP
                );
            }
        }

        // ------------------------------------------------------------------
        // PHASE 2: PROJECTILE (Undalux aerated water bolt: core + outer shimmer)
        // ------------------------------------------------------------------
        glm::mat4 coreMat = glm::translate(glm::mat4(1.0f), pos);
        coreMat = glm::rotate(coreMat, t * 4.5f + seed, vel);
        coreMat = glm::scale(coreMat, glm::vec3(baseScale * 0.65f, baseScale * 0.65f, baseScale * 1.15f));
        renderer.submit(
            m_fireOrbMesh,
            m_whiteMaterial,
            coreMat,
            glm::vec4(0.78f, 0.94f, 1.00f, 0.92f),
            KIND_WATER_ORB, false
        );

        glm::mat4 outerMat = glm::translate(glm::mat4(1.0f), pos);
        outerMat = glm::rotate(outerMat, -t * 6.0f + seed, glm::normalize(vel + glm::vec3(0.15f, 0.25f, 0.1f)));
        outerMat = glm::scale(outerMat, glm::vec3(baseScale * 0.95f));
        renderer.submit(
            m_fireOrbMesh,
            m_whiteMaterial,
            outerMat,
            glm::vec4(0.85f, 0.96f, 1.00f, 0.48f),
            KIND_WATER_ORB, false
        );

        // ------------------------------------------------------------------
        // PHASE 2.3: TRAIL (Gotas de agua + bruma desde historial de combatFrames)
        // ------------------------------------------------------------------
        constexpr int WATER_TRAIL_TICKS = 16;
        const int trailStart = (std::max)(0, currentFrame - WATER_TRAIL_TICKS);
        for (int f = currentFrame - 1; f >= trailStart; --f) {
            const int back = currentFrame - f;
            const float ratio = 1.0f - static_cast<float>(back) / static_cast<float>(WATER_TRAIL_TICKS + 1);
            for (size_t pIdx = 0; pIdx < combatFrames[f].size(); ++pIdx) {
                const Entidad& prevE = combatFrames[f][pIdx];
                if (!prevE.isWaterBolt) continue;
                if (e.poolIndex >= 0 && prevE.poolIndex != e.poolIndex) continue;

                const float h = gx_hash11(static_cast<float>(back) * 3.17f + seed);
                const glm::vec3 jitter(
                    (h - 0.5f) * 0.22f,
                    -0.02f * static_cast<float>(back) * 0.35f,
                    (gx_hash11(static_cast<float>(back) * 7.13f + seed) - 0.5f) * 0.22f
                );

                // Gotas de spray
                const glm::mat4 dropMat = makeRotatedBillboardMatrix(
                    prevE.transform.pos + jitter,
                    camRight,
                    camUp,
                    camForward,
                    baseScale * (0.28f * ratio + 0.08f),
                    h * GX_TAU + t * 3.0f
                );
                renderer.submit(
                    m_fireFlashMesh,
                    m_whiteMaterial,
                    dropMat,
                    glm::vec4(0.80f, 0.95f, 1.00f, 0.78f * ratio),
                    KIND_WATER_DROP
                );

                // Bruma de agua en frames alternos
                if (back % 2 == 1) {
                    const glm::mat4 mistMat = makeRotatedBillboardMatrix(
                        prevE.transform.pos,
                        camRight,
                        camUp,
                        camForward,
                        baseScale * (0.75f * ratio + 0.15f),
                        seed + static_cast<float>(back) * 0.6f
                    );
                    renderer.submit(
                        m_fireSmokeMesh,
                        m_whiteMaterial,
                        mistMat,
                        glm::vec4(0.70f, 0.92f, 0.98f, 0.34f * ratio),
                        KIND_WATER_MIST
                    );
                }
                break;
            }
        }

        // Luz azulada del proyectil
        renderer.submitLight({
            pos,
            baseScale * 3.6f,
            WATER_LIGHT_COLOR,
            1.75f
        });
    }
}

void IceLanceVFX::submitWaterImpact(
    Renderer& renderer,
    const ImpactVFX& impact,
    float age,
    bool isBounceOnly,
    const glm::vec3& camPos,
    const glm::vec3& camRight,
    const glm::vec3& camUp,
    const glm::vec3& camForward) const
{
    if (!m_fireOrbMesh || !m_fireFlashMesh || !m_fireDecalMesh || !m_fireSmokeMesh || !m_whiteTexture) return;
    (void)camPos;

    const glm::vec3 WATER_LIGHT_COLOR(0.32f, 0.78f, 0.96f);
    const float duration = isBounceOnly ? 0.40f : 1.15f;
    const float progress = gx_clamp(age / duration, 0.0f, 1.0f);
    if (progress >= 1.0f) return;

    const glm::vec3 normal = (glm::length(impact.normal) > 0.001f)
        ? glm::normalize(impact.normal)
        : glm::vec3(0.0f, 1.0f, 0.0f);

    const float scaleMult = isBounceOnly ? 0.58f : 1.0f;
    const float alphaMult = isBounceOnly ? 0.65f : 1.0f;
    const float seed = gx_hash11(impact.position.x * 11.3f + impact.position.z * 19.7f) * 100.0f;

    // 1. Onda expansiva superficial de agua proyectada sobre el suelo
    const float ringExpand = 0.40f + gx_smoothstep(0.0f, 0.60f, progress) * 2.25f;
    const float ringFade = 1.0f - gx_smoothstep(0.15f, 1.0f, progress);
    glm::vec3 decalPos(0.0f);
    glm::mat3 decalBasis(1.0f);
    glm::vec3 decalNormal(0.0f, 1.0f, 0.0f);
    if (resolveImpactDecalSurface(impact.position, normal, 0.04f, decalPos, decalBasis, decalNormal)) {
        const glm::mat4 decalMat = glm::rotate(
            makeAxisAlignedMatrix(decalPos, decalNormal, 1.25f * scaleMult * ringExpand),
            age * 4.5f + seed,
            glm::vec3(0.0f, 1.0f, 0.0f)
        );
        renderer.submit(
            m_fireDecalMesh,
            m_whiteMaterial,
            decalMat,
            glm::vec4(0.68f, 0.92f, 0.98f, 0.75f * ringFade * alphaMult),
            KIND_WATER_MIST, false
        );
    }

    const glm::vec3 upHint = (std::abs(normal.y) > 0.9f) ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::vec3 tangent = glm::normalize(glm::cross(upHint, normal));
    const glm::vec3 bitangent = glm::normalize(glm::cross(normal, tangent));

    // 2. Abanico de gotas salpicando en parábola (undalux_splash.gdshader)
    const int dropCount = isBounceOnly ? 7 : 14;
    for (int i = 0; i < dropCount; ++i) {
        const float h1 = gx_hash11(seed + static_cast<float>(i) * 2.31f);
        const float h2 = gx_hash11(seed + static_cast<float>(i) * 5.73f);
        const float angle = h1 * GX_TAU;
        const float speed = (2.8f + h2 * 4.2f) * scaleMult;
        const glm::vec3 dir = glm::normalize(normal * (0.55f + h2 * 0.45f) + (std::cos(angle) * tangent + std::sin(angle) * bitangent) * 0.85f);
        glm::vec3 dropPos = impact.position + normal * 0.10f + dir * (speed * age);
        dropPos.y -= 0.5f * 7.0f * age * age;
        if (dropPos.y < impact.position.y - 0.05f && normal.y > 0.5f) continue;

        const float dropFade = 1.0f - gx_smoothstep(0.25f, 0.95f, progress);
        if (dropFade <= 0.01f) continue;

        const glm::mat4 dropMat = makeRotatedBillboardMatrix(
            dropPos,
            camRight,
            camUp,
            camForward,
            (0.20f + h1 * 0.24f) * scaleMult,
            angle + age * 4.0f
        );
        renderer.submit(
            m_fireFlashMesh,
            m_whiteMaterial,
            dropMat,
            glm::vec4(0.82f, 0.96f, 1.00f, 0.90f * dropFade * alphaMult),
            KIND_WATER_DROP
        );
    }

    // 3. Velo de bruma que persiste tras caer las gotas
    const int mistCount = isBounceOnly ? 2 : 5;
    for (int i = 0; i < mistCount; ++i) {
        const float angle = seed + static_cast<float>(i) * (GX_TAU / static_cast<float>(mistCount));
        const glm::vec3 dir = glm::normalize(normal * 0.40f + (std::cos(angle) * tangent + std::sin(angle) * bitangent) * 0.90f);
        const float dist = dampedDistance(age, isBounceOnly ? 1.8f : 3.2f, 2.5f) * scaleMult;
        const glm::vec3 mistPos = impact.position + normal * 0.16f + dir * dist;
        const float mistFade = 1.0f - gx_smoothstep(0.25f, 1.0f, progress);
        if (mistFade <= 0.01f) continue;

        const glm::mat4 mistMat = makeRotatedBillboardMatrix(
            mistPos,
            camRight,
            camUp,
            camForward,
            (0.60f + progress * 0.85f) * scaleMult,
            seed + static_cast<float>(i)
        );
        renderer.submit(
            m_fireSmokeMesh,
            m_whiteMaterial,
            mistMat,
            glm::vec4(0.76f, 0.94f, 0.99f, 0.42f * mistFade * alphaMult),
            KIND_WATER_MIST
        );
    }

    // 4. Luz breve de impacto
    const float flashDur = isBounceOnly ? 0.14f : 0.30f;
    if (age < flashDur) {
        const float lFade = 1.0f - age / flashDur;
        renderer.submitLight({
            impact.position + normal * 0.40f,
            isBounceOnly ? 3.0f : 5.2f,
            WATER_LIGHT_COLOR,
            (isBounceOnly ? 1.4f : 3.0f) * lFade * lFade
        });
    }
}

void IceLanceVFX::submitDaggerCastAndFlight(
    Renderer& renderer,
    const std::vector<std::vector<Entidad>>& combatFrames,
    int currentFrame,
    const glm::vec3& camPos,
    const glm::vec3& camRight,
    const glm::vec3& camUp,
    const glm::vec3& camForward,
    double timeSeconds) const
{
    if (currentFrame < 0 || currentFrame >= static_cast<int>(combatFrames.size())) return;
    if (m_daggerMesh == INVALID_MESH || !m_fireFlashMesh || !m_whiteTexture) return;
    (void)camPos;

    const glm::vec3 DAGGER_LIGHT_COLOR(0.92f, 0.95f, 1.00f);
    const auto& frameEntities = combatFrames[currentFrame];

    // Offsets de formación compacta para 7 cuchillos (1 central + 3 a cada lado)
    constexpr int KNIFE_COUNT = 7;
    static constexpr float kSideOffsets[KNIFE_COUNT] = { -0.52f, -0.35f, -0.18f, 0.0f, 0.18f, 0.35f, 0.52f };
    static constexpr float kUpOffsets[KNIFE_COUNT]   = { -0.10f,  0.14f, -0.06f, 0.10f, -0.06f, 0.14f, -0.10f };
    static constexpr float kBackOffsets[KNIFE_COUNT] = { -0.28f, -0.18f, -0.08f, 0.0f, -0.08f, -0.18f, -0.28f };

    for (size_t eIdx = 0; eIdx < frameEntities.size(); ++eIdx) {
        const Entidad& e = frameEntities[eIdx];
        if (!e.isDaggerBarrage) continue;

        const glm::vec3 pos = e.transform.pos;
        const glm::vec3 fwd = directionFromPitchYaw(e.transform.rot);
        const glm::vec3 upHint = (std::abs(fwd.y) > 0.9f) ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
        const glm::vec3 right = glm::normalize(glm::cross(upHint, fwd));
        const glm::vec3 up = glm::normalize(glm::cross(fwd, right));

        const float t = static_cast<float>(timeSeconds);
        const float seed = static_cast<float>(e.poolIndex >= 0 ? e.poolIndex * 73 : static_cast<int>(eIdx) * 43) * 0.37f;
        const float knifeScale = 3.2f;

        // ------------------------------------------------------------------
        // PHASE 1: CAST (destello blanco + líneas de salida)
        // ------------------------------------------------------------------
        if (e.animationAge <= 0.008f) {
            const float castProgress = gx_clamp(e.animationAge / 0.008f, 0.0f, 1.0f);
            const float castFade = 1.0f - castProgress;
            const glm::mat4 flashMat = makeRotatedBillboardMatrix(
                pos, camRight, camUp, camForward, 1.4f * (0.7f + castProgress * 0.6f), t * 6.0f + seed
            );
            renderer.submit(
                m_fireFlashMesh,
                m_whiteMaterial,
                flashMat,
                glm::vec4(0.95f, 0.97f, 1.00f, 0.90f * castFade),
                KIND_FIRE_FLASH
            );
        }

        // ------------------------------------------------------------------
        // PHASE 2: 7 CUCHILLOS EN FORMACIÓN + ROTACIÓN INDEPENDIENTE
        // ------------------------------------------------------------------
        const glm::mat4 orientMat(
            glm::vec4(right, 0.0f),
            glm::vec4(up,    0.0f),
            glm::vec4(fwd,   0.0f),
            glm::vec4(0.0f, 0.0f, 0.0f, 1.0f)
        );

        for (int k = 0; k < KNIFE_COUNT; ++k) {
            const glm::vec3 kPos = pos + right * kSideOffsets[k] + up * kUpOffsets[k] + fwd * kBackOffsets[k];
            const float roll = t * (12.0f + static_cast<float>(k) * 0.9f) + seed + static_cast<float>(k) * 1.1f;

            glm::mat4 model = glm::translate(glm::mat4(1.0f), kPos) * orientMat;
            model = glm::rotate(model, roll, glm::vec3(0.0f, 0.0f, 1.0f));
            model = glm::scale(model, glm::vec3(knifeScale));

            renderer.submit(
                m_daggerMesh,
                m_daggerMaterial,
                model,
                glm::vec4(1.0f, 1.0f, 1.0f, 1.0f),
                0
            );
        }

        // ------------------------------------------------------------------
        // PHASE 2.3: TRAIL PLATEADO POR CADA CUCHILLO (historial combatFrames)
        // ------------------------------------------------------------------
        constexpr int DAGGER_TRAIL_TICKS = 10;
        const int trailStart = (std::max)(0, currentFrame - DAGGER_TRAIL_TICKS);
        for (int f = currentFrame - 1; f >= trailStart; --f) {
            const int back = currentFrame - f;
            const float ratio = 1.0f - static_cast<float>(back) / static_cast<float>(DAGGER_TRAIL_TICKS + 1);
            for (size_t pIdx = 0; pIdx < combatFrames[f].size(); ++pIdx) {
                const Entidad& prevE = combatFrames[f][pIdx];
                if (!prevE.isDaggerBarrage) continue;
                if (e.poolIndex >= 0 && prevE.poolIndex != e.poolIndex) continue;

                const glm::vec3 pFwd = directionFromPitchYaw(prevE.transform.rot);
                const glm::vec3 pUpHint = (std::abs(pFwd.y) > 0.9f) ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
                const glm::vec3 pRight = glm::normalize(glm::cross(pUpHint, pFwd));
                const glm::vec3 pUp = glm::normalize(glm::cross(pFwd, pRight));

                for (int k = 0; k < KNIFE_COUNT; ++k) {
                    const glm::vec3 tPos = prevE.transform.pos + pRight * kSideOffsets[k] + pUp * kUpOffsets[k] + pFwd * kBackOffsets[k];
                    const glm::mat4 streakMat = makeRotatedBillboardMatrix(
                        tPos, camRight, camUp, camForward, 0.22f * ratio + 0.06f, seed + static_cast<float>(k)
                    );
                    renderer.submit(
                        m_fireFlashMesh,
                        m_whiteMaterial,
                        streakMat,
                        glm::vec4(0.85f, 0.90f, 0.98f, 0.55f * ratio),
                        KIND_FIRE_FLASH
                    );
                }
                break;
            }
        }

        renderer.submitLight({
            pos,
            3.2f,
            DAGGER_LIGHT_COLOR,
            1.4f
        });
    }
}

void IceLanceVFX::submitDaggerImpact(
    Renderer& renderer,
    const ImpactVFX& impact,
    float age,
    bool isBounceOnly,
    const glm::vec3& camPos,
    const glm::vec3& camRight,
    const glm::vec3& camUp,
    const glm::vec3& camForward) const
{
    if (!m_fireFlashMesh || !m_fireDecalMesh || !m_fireSmokeMesh || !m_whiteTexture) return;
    (void)camPos;

    const glm::vec3 DAGGER_LIGHT_COLOR(0.95f, 0.97f, 1.00f);
    const float duration = isBounceOnly ? 0.40f : 1.10f;
    const float progress = gx_clamp(age / duration, 0.0f, 1.0f);
    if (progress >= 1.0f) return;

    const glm::vec3 normal = (glm::length(impact.normal) > 0.001f)
        ? glm::normalize(impact.normal)
        : glm::vec3(0.0f, 1.0f, 0.0f);

    const float scaleMult = isBounceOnly ? 0.58f : 1.0f;
    const float alphaMult = isBounceOnly ? 0.65f : 1.0f;
    const float seed = gx_hash11(impact.position.x * 17.3f + impact.position.z * 23.1f) * 100.0f;

    // 1. Destello blanco intenso y breve
    if (progress < 0.22f) {
        const float fFade = 1.0f - (progress / 0.22f);
        const glm::mat4 flashMat = makeRotatedBillboardMatrix(
            impact.position + normal * 0.15f,
            camRight, camUp, camForward,
            1.6f * scaleMult * (0.7f + progress * 1.5f),
            seed + age * 8.0f
        );
        renderer.submit(
            m_fireFlashMesh,
            m_whiteMaterial,
            flashMat,
            glm::vec4(1.00f, 0.98f, 0.92f, 0.95f * fFade * alphaMult),
            KIND_FIRE_FLASH
        );
    }

    // 2. Onda expansiva superficial proyectada sobre el suelo
    const float ringExpand = 0.40f + gx_smoothstep(0.0f, 0.55f, progress) * 2.10f;
    const float ringFade = 1.0f - gx_smoothstep(0.12f, 0.90f, progress);
    glm::vec3 decalPos(0.0f);
    glm::mat3 decalBasis(1.0f);
    glm::vec3 decalNormal(0.0f, 1.0f, 0.0f);
    if (resolveImpactDecalSurface(impact.position, normal, 0.04f, decalPos, decalBasis, decalNormal)) {
        const glm::mat4 decalMat = glm::rotate(
            makeAxisAlignedMatrix(decalPos, decalNormal, 1.15f * scaleMult * ringExpand),
            age * 5.0f + seed,
            glm::vec3(0.0f, 1.0f, 0.0f)
        );
        renderer.submit(
            m_fireDecalMesh,
            m_whiteMaterial,
            decalMat,
            glm::vec4(0.15f + progress * 0.78f, gx_fract(seed * 0.13f), 0.0f, 0.72f * ringFade * alphaMult),
            KIND_WIND_DECAL, false
        );
    }

    // 3. Chispas metálicas y líneas cortantes
    const glm::vec3 upHint = (std::abs(normal.y) > 0.9f) ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::vec3 tangent = glm::normalize(glm::cross(upHint, normal));
    const glm::vec3 bitangent = glm::normalize(glm::cross(normal, tangent));

    const int sparkCount = isBounceOnly ? 6 : 12;
    for (int i = 0; i < sparkCount; ++i) {
        const float h1 = gx_hash11(seed + static_cast<float>(i) * 3.17f);
        const float angle = h1 * GX_TAU;
        const float speed = (3.5f + h1 * 4.5f) * scaleMult;
        const glm::vec3 dir = glm::normalize(normal * 0.55f + (std::cos(angle) * tangent + std::sin(angle) * bitangent) * 0.85f);
        const glm::vec3 sPos = impact.position + normal * 0.12f + dir * (speed * age);
        const float sFade = 1.0f - gx_smoothstep(0.15f, 0.85f, progress);
        if (sFade <= 0.01f) continue;

        const glm::mat4 sparkMat = makeRotatedBillboardMatrix(
            sPos, camRight, camUp, camForward,
            (0.28f + h1 * 0.25f) * scaleMult,
            angle + age * 6.0f
        );
        renderer.submit(
            m_fireFlashMesh,
            m_whiteMaterial,
            sparkMat,
            glm::vec4(1.00f, 0.90f, 0.68f, 0.90f * sFade * alphaMult),
            KIND_FIRE_FLASH
        );
    }

    // 4. Polvo breve
    const int dustCount = isBounceOnly ? 2 : 4;
    for (int i = 0; i < dustCount; ++i) {
        const float angle = seed + static_cast<float>(i) * (GX_TAU / static_cast<float>(dustCount));
        const glm::vec3 dir = glm::normalize(normal * 0.35f + (std::cos(angle) * tangent + std::sin(angle) * bitangent) * 0.90f);
        const glm::vec3 dPos = impact.position + normal * 0.15f + dir * (dampedDistance(age, 2.5f, 2.8f) * scaleMult);
        const float dFade = 1.0f - gx_smoothstep(0.20f, 1.0f, progress);
        if (dFade <= 0.01f) continue;

        const glm::mat4 dustMat = makeRotatedBillboardMatrix(
            dPos, camRight, camUp, camForward,
            (0.50f + progress * 0.70f) * scaleMult,
            seed + static_cast<float>(i)
        );
        renderer.submit(
            m_fireSmokeMesh,
            m_whiteMaterial,
            dustMat,
            glm::vec4(0.75f, 0.78f, 0.82f, 0.34f * dFade * alphaMult),
            KIND_FIRE_SMOKE
        );
    }

    // 5. Luz breve
    const float flashDur = isBounceOnly ? 0.12f : 0.24f;
    if (age < flashDur) {
        const float lFade = 1.0f - age / flashDur;
        renderer.submitLight({
            impact.position + normal * 0.40f,
            isBounceOnly ? 2.8f : 4.8f,
            DAGGER_LIGHT_COLOR,
            (isBounceOnly ? 1.5f : 3.2f) * lFade * lFade
        });
    }
}

void IceLanceVFX::submitBombCastAndFlight(
    Renderer& renderer,
    const std::vector<std::vector<Entidad>>& combatFrames,
    int currentFrame,
    const glm::vec3& camPos,
    const glm::vec3& camRight,
    const glm::vec3& camUp,
    const glm::vec3& camForward,
    double timeSeconds) const
{
    if (currentFrame < 0 || currentFrame >= static_cast<int>(combatFrames.size())) return;
    if (!m_fireOrbMesh || m_bombNeckMesh == INVALID_MESH || m_bombFuseMesh == INVALID_MESH ||
        !m_fireFlameMesh || !m_fireFlashMesh || !m_fireSmokeMesh) return;
    (void)camPos;

    const glm::vec3 BOMB_LIGHT_COLOR(1.0f, 0.65f, 0.28f);
    const glm::vec3 FUSE_TIP_LOCAL(0.0f, 1.48f, 0.22f);
    const auto& frameEntities = combatFrames[currentFrame];

    for (size_t eIdx = 0; eIdx < frameEntities.size(); ++eIdx) {
        const Entidad& e = frameEntities[eIdx];
        if (!e.isBomb) continue;

        const glm::vec3 pos = e.transform.pos;
        const float baseScale = (std::max)(0.42f, e.transform.scale.x * 0.95f);
        const float t = (e.animationAge >= 0.0) ? static_cast<float>(e.animationAge) : static_cast<float>(timeSeconds);
        const float seed = static_cast<float>(e.poolIndex >= 0 ? e.poolIndex * 73 : static_cast<int>(eIdx) * 43) * 0.37f;

        // Rotacion dinamica de la bomba durante el vuelo
        const glm::vec3 spinAxis = glm::normalize(glm::vec3(0.75f, 0.40f, 0.52f));
        glm::mat4 bombModel = glm::translate(glm::mat4(1.0f), pos);
        bombModel = glm::rotate(bombModel, t * 4.2f + seed, spinAxis);
        bombModel = glm::scale(bombModel, glm::vec3(baseScale));

        // 1. Cuerpo esferico oscuro metalico + cuello + mecha
        renderer.submit(m_fireOrbMesh, m_bombMaterial, bombModel, glm::vec4(0.16f, 0.17f, 0.20f, 1.0f), 0);
        renderer.submit(m_bombNeckMesh, m_bombMaterial, bombModel, glm::vec4(0.22f, 0.23f, 0.27f, 1.0f), 0);
        renderer.submit(m_bombFuseMesh, m_whiteMaterial, bombModel, glm::vec4(0.76f, 0.62f, 0.42f, 1.0f), 0);

        // 2. Posicion real de la punta de la mecha rotada en mundo
        const glm::vec3 fuseTipWorld = glm::vec3(bombModel * glm::vec4(FUSE_TIP_LOCAL, 1.0f));

        // Nucleo luminoso en la mecha
        const float pulse = 0.85f + 0.25f * std::sin(t * 28.0f + seed);
        renderer.submit(
            m_fireFlashMesh,
            m_whiteMaterial,
            makeRotatedBillboardMatrix(fuseTipWorld, camRight, camUp, camForward, baseScale * 0.45f * pulse, t * 9.0f),
            glm::vec4(1.0f, 0.92f, 0.55f, 0.95f),
            KIND_FIRE_FLASH
        );

        // Pequena llama animada mediante ruido procedural
        renderer.submit(
            m_fireFlameMesh,
            m_whiteMaterial,
            makeRotatedBillboardMatrix(fuseTipWorld + glm::vec3(0.0f, baseScale * 0.08f, 0.0f), camRight, camUp, camForward, baseScale * 0.52f, t * 5.0f + seed),
            glm::vec4(1.0f, 0.58f, 0.16f, 0.90f),
            KIND_FIRE_FLAME
        );

        // Chispas deterministicas saliendo de la mecha
        for (int s = 0; s < 4; ++s) {
            const float phase = gx_fract(t * 2.8f + static_cast<float>(s) * 0.25f + seed);
            const float h1 = gx_hash11(static_cast<float>(s) * 13.7f + std::floor(t * 2.8f + seed));
            const float h2 = gx_hash11(static_cast<float>(s) * 29.3f + std::floor(t * 2.8f + seed));
            const float ang = h1 * GX_TAU;
            const glm::vec3 sparkVel(std::cos(ang) * 0.9f, 0.7f + h2 * 0.9f, std::sin(ang) * 0.9f);
            const glm::vec3 sparkPos = fuseTipWorld + sparkVel * (phase * 0.45f * baseScale) - glm::vec3(0.0f, 0.5f * 3.5f * phase * phase * baseScale, 0.0f);
            renderer.submit(
                m_fireFlashMesh,
                m_whiteMaterial,
                makeRotatedBillboardMatrix(sparkPos, camRight, camUp, camForward, baseScale * 0.20f * (1.0f - phase), ang),
                glm::vec4(1.0f, 0.80f, 0.28f, (1.0f - phase) * 0.95f),
                KIND_FIRE_FLASH
            );
        }

        // 3. Estela de humo gris oscuro siguiendo posiciones historicas reales
        constexpr int BOMB_SMOKE_TICKS = 22;
        const int trailStart = (std::max)(0, currentFrame - BOMB_SMOKE_TICKS);
        for (int f = currentFrame - 1; f >= trailStart; --f) {
            const int back = currentFrame - f;
            if (back % 2 != 0) continue;
            const float ratio = 1.0f - static_cast<float>(back) / static_cast<float>(BOMB_SMOKE_TICKS + 1);
            for (size_t pIdx = 0; pIdx < combatFrames[f].size(); ++pIdx) {
                const Entidad& prevE = combatFrames[f][pIdx];
                if (!prevE.isBomb) continue;
                if (e.poolIndex >= 0 && prevE.poolIndex != e.poolIndex) continue;

                const float h = gx_hash11(static_cast<float>(f) * 3.17f + seed);
                const glm::vec3 drift((h - 0.5f) * 0.22f, 0.025f * static_cast<float>(back), (gx_hash11(static_cast<float>(f) * 7.13f + seed) - 0.5f) * 0.22f);
                renderer.submit(
                    m_fireSmokeMesh,
                    m_whiteMaterial,
                    makeRotatedBillboardMatrix(prevE.transform.pos + drift, camRight, camUp, camForward, baseScale * (0.45f + (1.0f - ratio) * 0.85f), h * GX_TAU + t * 0.6f),
                    glm::vec4(0.28f, 0.28f, 0.30f, 0.42f * ratio),
                    KIND_FIRE_SMOKE
                );
                break;
            }
        }

        // 4. Luz puntual calida moderada
        renderer.submitLight({
            fuseTipWorld,
            baseScale * 4.5f,
            BOMB_LIGHT_COLOR,
            1.45f
        });
    }
}

void IceLanceVFX::submitBombImpact(
    Renderer& renderer,
    const ImpactVFX& impact,
    float age,
    bool isBounceOnly,
    const glm::vec3& camPos,
    const glm::vec3& camRight,
    const glm::vec3& camUp,
    const glm::vec3& camForward) const
{
    if (!m_fireOrbMesh || !m_fireFlameMesh || !m_fireFlashMesh || !m_fireSmokeMesh ||
        !m_fireDecalMesh || m_earthRockMesh == INVALID_MESH) return;
    (void)camPos;

    const glm::vec3 BOMB_FLASH_COLOR(1.0f, 0.82f, 0.42f);
    const float duration = isBounceOnly ? 0.40f : 2.20f;
    const float progress = gx_clamp(age / duration, 0.0f, 1.0f);
    if (progress >= 1.0f) return;

    const glm::vec3 normal = (glm::length(impact.normal) > 0.001f)
        ? glm::normalize(impact.normal)
        : glm::vec3(0.0f, 1.0f, 0.0f);

    const float scaleMult = isBounceOnly ? 0.45f : 1.0f;
    const float alphaMult = isBounceOnly ? 0.60f : 1.0f;
    const float seed = static_cast<float>((impact.startTick * 79) % 997) +
        gx_hash11(impact.position.x * 13.7f + impact.position.z * 29.1f) * 100.0f;

    // 1. Destello inicial blanco-amarillo intenso (0..0.18 s)
    if (age < 0.18f) {
        const float fU = age / 0.18f;
        const float fFade = (1.0f - fU) * (1.0f - fU);
        renderer.submit(
            m_fireFlashMesh,
            m_whiteMaterial,
            makeRotatedBillboardMatrix(impact.position + normal * 0.35f, camRight, camUp, camForward, (1.8f + fU * 2.2f) * scaleMult, seed),
            glm::vec4(1.0f, 0.96f, 0.78f, 0.98f * fFade * alphaMult),
            KIND_FIRE_FLASH
        );
    }

    // 2. Explosion principal: esferas y llamas expansivas (0..0.85 s)
    if (age < 0.85f) {
        const float eU = age / 0.85f;
        const float grow = gx_smoothstep(0.0f, 0.30f, eU);
        const float fade = 1.0f - gx_smoothstep(0.35f, 1.0f, eU);

        glm::mat4 coreMat = glm::translate(glm::mat4(1.0f), impact.position + normal * (0.45f * scaleMult));
        coreMat = glm::rotate(coreMat, age * 2.5f + seed, glm::vec3(0.2f, 1.0f, 0.3f));
        coreMat = glm::scale(coreMat, glm::vec3((0.65f + grow * 1.95f) * scaleMult));
        renderer.submit(
            m_fireOrbMesh,
            m_whiteMaterial,
            coreMat,
            glm::vec4(1.0f, 0.52f * (1.0f - eU * 0.6f), 0.12f, 0.90f * fade * alphaMult),
            KIND_FIRE_ORB, false
        );

        const int flameCount = isBounceOnly ? 3 : 6;
        for (int i = 0; i < flameCount; ++i) {
            const float h1 = gx_hash11(seed + static_cast<float>(i) * 4.13f);
            const float h2 = gx_hash11(seed + static_cast<float>(i) * 9.71f);
            const float ang = h1 * GX_TAU;
            const glm::vec3 offset(std::cos(ang) * (0.4f + h2 * 0.8f) * grow, (0.3f + h1 * 0.9f) * grow, std::sin(ang) * (0.4f + h2 * 0.8f) * grow);
            renderer.submit(
                m_fireFlameMesh,
                m_whiteMaterial,
                makeRotatedBillboardMatrix(impact.position + normal * 0.25f + offset * scaleMult, camRight, camUp, camForward, (1.2f + grow * 1.8f) * scaleMult, ang + age * 2.0f),
                glm::vec4(1.0f, 0.65f - eU * 0.35f, 0.14f, 0.85f * fade * alphaMult),
                KIND_FIRE_FLAME
            );
        }
    }

    // 3. Doble onda expansiva proyectada sobre el suelo (blastlux_ring)
    glm::vec3 decalBasePos(0.0f);
    glm::mat3 decalBasis(1.0f);
    glm::vec3 decalNormal(0.0f, 1.0f, 0.0f);
    const bool hasGroundDecal = resolveImpactDecalSurface(impact.position, normal, 0.0f, decalBasePos, decalBasis, decalNormal);

    if (hasGroundDecal && age < 0.75f) {
        const float rU = age / 0.75f;
        const float rFade = 1.0f - gx_smoothstep(0.15f, 1.0f, rU);
        renderer.submit(
            m_fireDecalMesh,
            m_whiteMaterial,
            makeAxisAlignedMatrix(decalBasePos + decalNormal * 0.05f, decalNormal, (1.2f + rU * 5.2f) * scaleMult),
            glm::vec4(0.75f, 0.6f, 0.3f, 0.88f * rFade * alphaMult),
            KIND_BOMB_RING, false
        );
    }
    if (hasGroundDecal && !isBounceOnly && age > 0.08f && age < 0.90f) {
        const float r2U = (age - 0.08f) / 0.82f;
        const float r2Fade = 1.0f - gx_smoothstep(0.10f, 1.0f, r2U);
        renderer.submit(
            m_fireDecalMesh,
            m_whiteMaterial,
            makeAxisAlignedMatrix(decalBasePos + decalNormal * 0.07f, decalNormal, (0.9f + r2U * 4.4f) * scaleMult),
            glm::vec4(0.65f, 0.4f, 0.2f, 0.48f * r2Fade * alphaMult),
            KIND_BOMB_RING, false
        );
    }

    // 4. Marca oscura de quemadura sobre la superficie del suelo
    if (hasGroundDecal && !isBounceOnly) {
        const float sFade = 1.0f - gx_smoothstep(0.55f, 1.0f, progress);
        renderer.submit(
            m_fireDecalMesh,
            m_whiteMaterial,
            makeAxisAlignedMatrix(decalBasePos + decalNormal * 0.02f, decalNormal, 3.4f * scaleMult),
            glm::vec4(1.0f, gx_fract(seed * 0.13f), gx_fract(seed * 0.37f), 0.82f * sFade),
            KIND_BOMB_SCORCH, false
        );
    }

    // 5. Nubes de humo gris oscuro ascendiendo y expandiendose
    const int smokeCount = isBounceOnly ? 3 : 8;
    for (int i = 0; i < smokeCount; ++i) {
        const float h1 = gx_hash11(seed + static_cast<float>(i) * 5.17f);
        const float h2 = gx_hash11(seed + static_cast<float>(i) * 11.41f);
        const float ang = h1 * GX_TAU;
        const float rad = dampedDistance(age, 2.2f + h2 * 1.8f, 2.4f) * scaleMult;
        const glm::vec3 sPos = impact.position + normal * (0.25f + age * (0.85f + h1 * 0.55f)) + glm::vec3(std::cos(ang) * rad, 0.0f, std::sin(ang) * rad);
        const float sFade = 1.0f - gx_smoothstep(0.25f, 1.0f, progress);
        if (sFade <= 0.01f) continue;

        renderer.submit(
            m_fireSmokeMesh,
            m_whiteMaterial,
            makeRotatedBillboardMatrix(sPos, camRight, camUp, camForward, (1.1f + progress * 2.3f) * scaleMult, ang + age * 0.6f),
            glm::vec4(0.22f + h2 * 0.10f, 0.22f + h2 * 0.10f, 0.24f + h2 * 0.10f, 0.65f * sFade * alphaMult),
            KIND_FIRE_SMOKE
        );
    }

    // 6. Chispas radiales y fragmentos metalicos oscuros con parabola y rebote en suelo
    const glm::vec3 upHint = (std::abs(normal.y) > 0.9f) ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::vec3 tangent = glm::normalize(glm::cross(upHint, normal));
    const glm::vec3 bitangent = glm::normalize(glm::cross(normal, tangent));

    const int fragCount = isBounceOnly ? 5 : 12;
    constexpr float FRAG_GRAV = 9.8f;
    for (int i = 0; i < fragCount; ++i) {
        const float h1 = gx_hash11(seed + static_cast<float>(i) * 2.71f);
        const float h2 = gx_hash11(seed + static_cast<float>(i) * 6.19f);
        const float ang = h1 * GX_TAU;
        const float spd = (3.5f + h2 * 4.5f) * scaleMult;
        const glm::vec3 dir = glm::normalize(normal * (0.55f + h1 * 0.45f) + (std::cos(ang) * tangent + std::sin(ang) * bitangent) * 0.85f);
        const glm::vec3 v0 = dir * spd;
        glm::vec3 fPos = impact.position + normal * 0.12f + v0 * age;
        fPos.y -= 0.5f * FRAG_GRAV * age * age;
        // Rebote visual determinista contra el suelo y=0
        if (fPos.y < 0.05f) {
            fPos.y = std::abs(fPos.y - 0.05f) * 0.55f + 0.05f;
        }
        const float pFade = 1.0f - gx_smoothstep(0.20f, 0.90f, progress);
        if (pFade <= 0.01f) continue;

        // Chispa brillante
        renderer.submit(
            m_fireFlashMesh,
            m_whiteMaterial,
            makeRotatedBillboardMatrix(fPos, camRight, camUp, camForward, (0.28f + h2 * 0.22f) * pFade * scaleMult, ang + age * 8.0f),
            glm::vec4(1.0f, 0.78f, 0.28f, 0.95f * pFade * alphaMult),
            KIND_FIRE_FLASH
        );

        // Fragmento metalico oscuro (en la mitad de los indices)
        if (!isBounceOnly && (i % 2 == 0)) {
            Transform ft;
            ft.pos = fPos;
            ft.rot = glm::vec3(age * 9.0f + h1 * 6.0f, age * 7.0f, h2 * 6.0f);
            ft.scale = glm::vec3((0.12f + h1 * 0.08f) * (1.0f - 0.5f * progress));
            renderer.submit(m_earthRockMesh, m_bombMaterial, ft.toMatrix(), glm::vec4(0.18f, 0.19f, 0.22f, 1.0f), 0);
        }
    }

    // 7. Luz puntual intensa de la explosion
    const float lightDur = isBounceOnly ? 0.18f : 0.65f;
    if (age < lightDur) {
        const float lFade = 1.0f - age / lightDur;
        renderer.submitLight({
            impact.position + normal * 0.60f,
            isBounceOnly ? 4.5f : 11.0f,
            BOMB_FLASH_COLOR,
            (isBounceOnly ? 2.5f : 7.5f) * lFade * lFade
        });
    }
}

void IceLanceVFX::submitFireWall(
    Renderer& renderer,
    const std::vector<std::vector<Entidad>>& combatFrames,
    int currentFrame,
    const glm::vec3& camPos,
    const glm::vec3& camRight,
    const glm::vec3& camUp,
    const glm::vec3& camForward,
    double timeSeconds) const
{
    if (currentFrame < 0 || currentFrame >= static_cast<int>(combatFrames.size())) return;
    if (m_fireWallMesh == INVALID_MESH || !m_fireDecalMesh || !m_fireFlashMesh || !m_fireSmokeMesh) return;
    (void)camPos;

    constexpr float FIRE_WALL_DURATION = 5.0f;
    const auto& frameEntities = combatFrames[currentFrame];

    for (size_t eIdx = 0; eIdx < frameEntities.size(); ++eIdx) {
        const Entidad& e = frameEntities[eIdx];
        if (!e.isFireWall) continue;

        const float age = (e.animationAge >= 0.0) ? static_cast<float>(e.animationAge) : static_cast<float>(timeSeconds);
        const float seed = static_cast<float>(e.poolIndex >= 0 ? e.poolIndex * 53 : static_cast<int>(eIdx) * 37) * 0.19f;

        // Tres fases diferenciadas: aparicion (0..0.35s), activa (0.35..4.40s), desaparicion (4.40..5.0s)
        const float appear = gx_smoothstep(0.0f, 0.35f, age);
        const float disappear = 1.0f - gx_smoothstep(FIRE_WALL_DURATION - 0.60f, FIRE_WALL_DURATION, age);
        const float heightFactor = appear * disappear;
        const float fadeAlpha = appear * disappear;
        if (fadeAlpha <= 0.01f) continue;

        const glm::vec3 size = e.transform.scale; // [6.0, 2.0, 0.5] acorde al collider BoxZoneCollider
        const float yaw = e.transform.rot.y;
        const glm::vec3 rightDir(std::cos(yaw), 0.0f, -std::sin(yaw));
        const glm::vec3 groundCenter(e.transform.pos.x, 0.02f, e.transform.pos.z);

        // 1. Destello inicial al aparecer (0..0.25s)
        if (age < 0.25f) {
            const float fU = age / 0.25f;
            const float fFade = 1.0f - fU;
            renderer.submit(
                m_fireFlashMesh,
                m_whiteMaterial,
                makeRotatedBillboardMatrix(groundCenter + glm::vec3(0.0f, 0.45f, 0.0f), camRight, camUp, camForward, size.x * 0.55f * (0.7f + 0.5f * fU), seed),
                glm::vec4(1.0f, 0.85f, 0.42f, 0.85f * fFade),
                KIND_FIRE_FLASH
            );
        }

        // 2. Base incandescente en contacto con el suelo ajustada a [size.x, size.z] (m_fireDecalMesh ya es XZ)
        glm::mat4 baseMat = glm::translate(glm::mat4(1.0f), groundCenter);
        baseMat = glm::rotate(baseMat, yaw, glm::vec3(0.0f, 1.0f, 0.0f));
        baseMat = glm::scale(baseMat, glm::vec3(size.x, 1.0f, size.z * 1.6f));
        const float pulse = 0.85f + 0.15f * std::sin(age * 6.5f + seed);
        renderer.submit(
            m_fireDecalMesh,
            m_whiteMaterial,
            baseMat,
            glm::vec4(gx_fract(age * 0.25f), 0.0f, pulse, 0.88f * fadeAlpha),
            KIND_FIRE_WALL_BASE, false
        );

        // 3. Cuerpo principal 3D de llamas (superficies cruzadas y en profundidad)
        glm::mat4 wallMat = glm::translate(glm::mat4(1.0f), glm::vec3(e.transform.pos.x, 0.0f, e.transform.pos.z));
        wallMat = glm::rotate(wallMat, yaw, glm::vec3(0.0f, 1.0f, 0.0f));
        wallMat = glm::scale(wallMat, glm::vec3(size.x, size.y * (0.15f + 0.85f * heightFactor), size.z));
        renderer.submit(
            m_fireWallMesh,
            m_whiteMaterial,
            wallMat,
            glm::vec4(gx_fract(age * 0.12f), heightFactor, pulse, 0.92f * fadeAlpha),
            KIND_FIRE_WALL_FLAME, false
        );

        // 4. Chispas y brasas deterministas ascendiendo con turbulencia lateral (cesan al desaparecer)
        if (age < FIRE_WALL_DURATION - 0.45f) {
            constexpr int EMBER_COUNT = 14;
            for (int i = 0; i < EMBER_COUNT; ++i) {
                const float cycle = age * (0.9f + 0.35f * gx_hash11(static_cast<float>(i) * 3.1f + seed)) + static_cast<float>(i) * 0.17f;
                const float phase = gx_fract(cycle);
                const float cycleIdx = std::floor(cycle);
                const float hx = gx_hash11(static_cast<float>(i) * 11.3f + cycleIdx * 7.1f + seed);
                const float hz = gx_hash11(static_cast<float>(i) * 19.7f + cycleIdx * 5.3f + seed);

                const float localX = (hx - 0.5f) * size.x * 0.92f;
                const float turb = std::sin(phase * 9.0f + hx * GX_TAU) * 0.32f;
                const glm::vec3 ePos = groundCenter + rightDir * (localX + turb) + glm::vec3(0.0f, phase * (size.y * 1.35f), (hz - 0.5f) * size.z);
                const float eFade = (1.0f - gx_smoothstep(0.55f, 1.0f, phase)) * appear;
                if (eFade <= 0.01f) continue;

                renderer.submit(
                    m_fireFlashMesh,
                    m_whiteMaterial,
                    makeRotatedBillboardMatrix(ePos, camRight, camUp, camForward, 0.16f + 0.12f * (1.0f - phase), hx * GX_TAU + age * 4.0f),
                    glm::vec4(1.0f, 0.78f - 0.35f * phase, 0.22f, 0.95f * eFade),
                    KIND_FIRE_FLASH
                );
            }
        }

        // 5. Humo gris oscuro ascendente sobre las llamas
        constexpr int SMOKE_COUNT = 6;
        for (int i = 0; i < SMOKE_COUNT; ++i) {
            const float cycle = age * 0.55f + static_cast<float>(i) * (1.0f / static_cast<float>(SMOKE_COUNT));
            const float phase = gx_fract(cycle);
            const float cycleIdx = std::floor(cycle);
            const float hx = gx_hash11(static_cast<float>(i) * 17.3f + cycleIdx * 13.1f + seed);
            const float localX = (hx - 0.5f) * size.x * 0.85f;
            const glm::vec3 sPos = groundCenter + rightDir * localX + glm::vec3(0.0f, size.y * (0.65f + phase * 0.85f), 0.0f);
            const float sFade = gx_smoothstep(0.0f, 0.20f, phase) * (1.0f - gx_smoothstep(0.45f, 1.0f, phase)) * appear;
            if (sFade <= 0.01f) continue;

            renderer.submit(
                m_fireSmokeMesh,
                m_whiteMaterial,
                makeRotatedBillboardMatrix(sPos, camRight, camUp, camForward, 0.95f + phase * 1.25f, hx * GX_TAU + age * 0.5f),
                glm::vec4(0.24f, 0.24f, 0.26f, 0.36f * sFade),
                KIND_FIRE_SMOKE
            );
        }

        // 6. Luces calidas distribuidas a lo largo del muro (respetando limite de luces)
        const float lightOffsets[] = { -size.x * 0.32f, 0.0f, size.x * 0.32f };
        for (int l = 0; l < 3; ++l) {
            renderer.submitLight({
                groundCenter + rightDir * lightOffsets[l] + glm::vec3(0.0f, size.y * 0.45f, 0.0f),
                5.5f,
                glm::vec3(1.0f, 0.56f, 0.18f),
                2.2f * pulse * fadeAlpha
            });
        }
    }
}

void IceLanceVFX::submitTornado(
    Renderer& renderer,
    const std::vector<std::vector<Entidad>>& combatFrames,
    int currentFrame,
    const glm::vec3& camPos,
    const glm::vec3& camRight,
    const glm::vec3& camUp,
    const glm::vec3& camForward,
    double timeSeconds) const
{
    if (currentFrame < 0 || currentFrame >= static_cast<int>(combatFrames.size())) return;
    if (m_tornadoFunnelMesh == INVALID_MESH || m_tornadoRibbonMesh == INVALID_MESH ||
        !m_fireDecalMesh || !m_fireSmokeMesh || m_earthRockMesh == INVALID_MESH) return;
    (void)camPos;

    const auto& frameEntities = combatFrames[currentFrame];

    for (size_t eIdx = 0; eIdx < frameEntities.size(); ++eIdx) {
        const Entidad& e = frameEntities[eIdx];
        if (!e.isTornado) continue;

        // Duracion real observada en el replay (se adapta a modificadores de duracion; fallback 5.0 s de spells_zone.json)
        const float duration = (e.zoneDuration > 0.25) ? static_cast<float>(e.zoneDuration) : 5.0f;
        const float age = (e.animationAge >= 0.0) ? static_cast<float>(e.animationAge) : static_cast<float>(timeSeconds);
        const float seed = static_cast<float>(e.poolIndex >= 0 ? (e.poolIndex % 10007) * 37 : static_cast<int>(eIdx) * 53) * 0.17f;

        // Correspondencia exacta con el collider Tornado (radioArriba = 2.0, altura = 4.0, punta en z.posicion)
        // En entidadDeZona() se guarda pos.y = z.posicion.y + altura * 0.5 y scale = [2, 2, 2].
        // Anclamos la base al suelo (y = 0) cuando el lanzamiento parte a la altura del mago (~1.0 m).
        const float radiusTop = (e.transform.scale.x > 0.1f) ? e.transform.scale.x : 2.0f;
        const float height    = (e.transform.scale.y > 0.1f) ? (e.transform.scale.y * 2.0f) : 4.0f;
        const float rawBaseY  = e.transform.pos.y - height * 0.5f;
        const glm::vec3 basePos(
            e.transform.pos.x,
            (rawBaseY <= 1.25f) ? 0.02f : rawBaseY,
            e.transform.pos.z
        );

        // Tres fases visuales adaptadas a la duracion logica real
        const float spawnDur   = (std::min)(0.55f, duration * 0.18f);
        const float despawnDur = (std::min)(0.75f, duration * 0.22f);
        const float appear     = gx_smoothstep(0.0f, spawnDur, age);
        const float disappear  = 1.0f - gx_smoothstep(duration - despawnDur, duration, age);
        const float lifeAlpha  = appear * disappear;
        if (lifeAlpha <= 0.008f) continue;

        const float growH = 0.16f + 0.84f * gx_smoothstep(0.0f, spawnDur * 1.05f, age) * (0.28f + 0.72f * disappear);
        const float growR = 0.28f + 0.72f * appear * (0.35f + 0.65f * disappear);
        const float curHeight = height * growH;
        const float curRadius = radiusTop * growR;
        const float tAnim = age + seed * 0.35f;

        // ---------------------------------------------------------------------
        // 1. Base de contacto con el terreno: remolino de polvo y anillos de viento
        // ---------------------------------------------------------------------
        {
            const float baseRadius = curRadius * (1.28f + 0.10f * std::sin(tAnim * 5.0f));
            glm::mat4 baseMat = glm::translate(glm::mat4(1.0f), glm::vec3(basePos.x, basePos.y + 0.04f, basePos.z));
            baseMat = glm::rotate(baseMat, tAnim * 2.6f, glm::vec3(0.0f, 1.0f, 0.0f));
            baseMat = glm::scale(baseMat, glm::vec3(baseRadius * 2.0f, 1.0f, baseRadius * 2.0f));
            renderer.submit(
                m_fireDecalMesh,
                m_whiteMaterial,
                baseMat,
                glm::vec4(tAnim, 0.0f, 0.0f, 0.86f * lifeAlpha),
                KIND_TORNADO_BASE, false
            );
        }

        // ---------------------------------------------------------------------
        // 2. Cuerpo principal 3D en 3 capas concentricas (tecnica de tornado Blue / node_3d.tscn)
        //    - Capa 0 (nucleo interior): azul pizarra profundo, wobble moderado -> silueta y profundidad
        //    - Capa 1 (cuerpo medio): turquesa/azul cielo estilizado -> volumen principal
        //    - Capa 2 (envoltura exterior): franjas blancas luminosas -> contraste cartoon
        // ---------------------------------------------------------------------
        struct ShellSpec {
            float radiusMult;
            float heightMult;
            float spinSpeed;
            float wobbleAmp;
            float layerVal;
            float alpha;
        };
        const ShellSpec shells[3] = {
            { 0.56f, 0.94f,  4.4f, 0.11f, 0.00f, 0.80f },
            { 0.86f, 1.00f,  5.6f, 0.16f, 0.50f, 0.74f },
            { 1.05f, 1.05f,  6.8f, 0.20f, 1.00f, 0.68f }
        };
        for (int s = 0; s < 3; ++s) {
            const ShellSpec& sh = shells[s];
            glm::mat4 m = glm::translate(glm::mat4(1.0f), basePos);
            m = glm::rotate(m, tAnim * sh.spinSpeed + static_cast<float>(s) * 2.094f, glm::vec3(0.0f, 1.0f, 0.0f));
            m = glm::scale(m, glm::vec3(curRadius * sh.radiusMult, curHeight * sh.heightMult, curRadius * sh.radiusMult));
            renderer.submit(
                m_tornadoFunnelMesh,
                m_whiteMaterial,
                m,
                glm::vec4(tAnim + static_cast<float>(s) * 0.7f, sh.wobbleAmp * appear, sh.layerVal, sh.alpha * lifeAlpha),
                KIND_TORNADO_BODY, false
            );
        }

        // ---------------------------------------------------------------------
        // 3. Corrientes helicoidales 3D independientes (componente visual protagonista)
        //    5 bandas en espiral ascendente con distintas anchuras, velocidades y fases
        // ---------------------------------------------------------------------
        constexpr int RIBBON_COUNT = 5;
        for (int i = 0; i < RIBBON_COUNT; ++i) {
            const float fi = static_cast<float>(i);
            const float h1 = gx_hash11(seed + fi * 4.13f + 1.7f);
            const float h2 = gx_hash11(seed + fi * 9.27f + 3.1f);

            const float angVel   = 5.2f + 3.2f * h1;
            const float rScale   = (0.82f + 0.34f * h2) * curRadius;
            const float hScale   = (0.86f + 0.24f * h1) * curHeight;
            const float yOffset  = gx_fract(age * (0.35f + 0.18f * h2) + fi / static_cast<float>(RIBBON_COUNT)) * 0.12f * curHeight;
            const float phase    = (fi / static_cast<float>(RIBBON_COUNT)) * GX_TAU + tAnim * angVel;
            const float tiltX    = (h1 - 0.5f) * 0.14f;
            const float tiltZ    = (h2 - 0.5f) * 0.14f;

            glm::mat4 rMat = glm::translate(glm::mat4(1.0f), basePos + glm::vec3(0.0f, yOffset, 0.0f));
            rMat = glm::rotate(rMat, phase, glm::vec3(0.0f, 1.0f, 0.0f));
            rMat = glm::rotate(rMat, tiltX, glm::vec3(1.0f, 0.0f, 0.0f));
            rMat = glm::rotate(rMat, tiltZ, glm::vec3(0.0f, 0.0f, 1.0f));
            rMat = glm::scale(rMat, glm::vec3(rScale, hScale, rScale));

            const float ribbonTint = 0.35f + 0.65f * h2; // mezcla entre turquesa y blanco brillante
            renderer.submit(
                m_tornadoRibbonMesh,
                m_whiteMaterial,
                rMat,
                glm::vec4(tAnim * (0.9f + 0.3f * h1), 0.16f * appear, ribbonTint, 0.88f * lifeAlpha),
                KIND_TORNADO_RIBBON, false
            );
        }

        // ---------------------------------------------------------------------
        // 4. Pequenas piedras/fragmentos 3D orbitando en trayectoria helicoidal ascendente
        // ---------------------------------------------------------------------
        constexpr int ROCK_COUNT = 8;
        for (int i = 0; i < ROCK_COUNT; ++i) {
            const float fi = static_cast<float>(i);
            const float h1 = gx_hash11(seed + 31.0f + fi * 5.71f);
            const float h2 = gx_hash11(seed + 67.0f + fi * 8.33f);
            const float cycle = gx_fract(age * (0.42f + 0.25f * h1) + fi / static_cast<float>(ROCK_COUNT));
            const float rockFade = gx_smoothstep(0.0f, 0.15f, cycle) * (1.0f - gx_smoothstep(0.78f, 1.0f, cycle)) * lifeAlpha;
            if (rockFade <= 0.02f) continue;

            const float yNorm = 0.06f + cycle * 0.90f;
            const float orbitR = (0.28f + 0.92f * std::pow(yNorm, 1.25f)) * curRadius * (0.95f + 0.28f * h2);
            const float theta = h2 * GX_TAU + 8.5f * yNorm + tAnim * (4.6f + 2.4f * h1);
            const glm::vec3 rPos = basePos + glm::vec3(std::cos(theta) * orbitR, yNorm * curHeight, std::sin(theta) * orbitR);
            const float rockScale = (0.075f + 0.075f * h1) * (0.65f + 0.35f * appear) * rockFade;

            glm::mat4 dMat = glm::translate(glm::mat4(1.0f), rPos);
            dMat = glm::rotate(dMat, tAnim * (4.0f + 3.0f * h2) + fi, glm::vec3(0.6f, 1.0f, 0.3f));
            dMat = glm::scale(dMat, glm::vec3(rockScale * 1.15f, rockScale * 0.85f, rockScale));
            renderer.submit(
                m_earthRockMesh,
                m_whiteMaterial,
                dMat,
                glm::vec4(0.56f + 0.14f * h1, 0.54f + 0.12f * h2, 0.50f + 0.10f * h1, 0.92f * rockFade),
                0
            );
        }

        // ---------------------------------------------------------------------
        // 5. Polvo giratorio en la base y remolinos secundarios en suspension
        // ---------------------------------------------------------------------
        constexpr int DUST_COUNT = 8;
        for (int i = 0; i < DUST_COUNT; ++i) {
            const float fi = static_cast<float>(i);
            const float h1 = gx_hash11(seed + 113.0f + fi * 6.19f);
            const float h2 = gx_hash11(seed + 149.0f + fi * 11.41f);
            const float cycle = gx_fract(age * (0.62f + 0.28f * h1) + fi / static_cast<float>(DUST_COUNT));
            const float dFade = gx_smoothstep(0.0f, 0.18f, cycle) * (1.0f - gx_smoothstep(0.52f, 1.0f, cycle)) * lifeAlpha;
            if (dFade <= 0.015f) continue;

            // Polvo que sale radialmente en la base y sube ligeramente girando
            const float ang = h2 * GX_TAU + tAnim * (3.2f + 1.8f * h1);
            const float rad = (0.35f + cycle * 0.95f) * curRadius;
            const float yP  = (0.12f + cycle * 0.85f * (0.5f + 0.5f * h1)) * (curHeight * 0.38f);
            const glm::vec3 dPos = basePos + glm::vec3(std::cos(ang) * rad, yP, std::sin(ang) * rad);
            const float dSize = (0.55f + 0.75f * cycle) * (0.75f + 0.35f * h2);

            renderer.submit(
                m_fireSmokeMesh,
                m_whiteMaterial,
                makeRotatedBillboardMatrix(dPos, camRight, camUp, camForward, dSize, ang * 0.7f),
                glm::vec4(0.76f, 0.82f, 0.86f, 0.34f * dFade),
                KIND_FIRE_SMOKE
            );
        }

        // ---------------------------------------------------------------------
        // 6. Trazos de viento rapidos y pequenos remolinos secundarios en el borde
        // ---------------------------------------------------------------------
        constexpr int STREAK_COUNT = 6;
        for (int i = 0; i < STREAK_COUNT; ++i) {
            const float fi = static_cast<float>(i);
            const float h1 = gx_hash11(seed + 211.0f + fi * 7.87f);
            const float h2 = gx_hash11(seed + 257.0f + fi * 13.03f);
            const float cycle = gx_fract(age * (0.78f + 0.32f * h2) + fi / static_cast<float>(STREAK_COUNT));
            const float sFade = gx_smoothstep(0.0f, 0.16f, cycle) * (1.0f - gx_smoothstep(0.65f, 1.0f, cycle)) * lifeAlpha;
            if (sFade <= 0.015f) continue;

            const float yNorm = 0.15f + cycle * 0.82f;
            const float rad   = (0.30f + 0.95f * std::pow(yNorm, 1.3f)) * curRadius * 1.14f;
            const float ang   = h1 * GX_TAU + tAnim * (6.4f + 2.5f * h2);
            const glm::vec3 sPos = basePos + glm::vec3(std::cos(ang) * rad, yNorm * curHeight, std::sin(ang) * rad);

            // Quad inclinado tangente a la orbita (m_fireFlashMesh vive en plano XY -> estiramos en X)
            glm::mat4 sMat = glm::translate(glm::mat4(1.0f), sPos);
            sMat = glm::rotate(sMat, -ang + 1.5707963f, glm::vec3(0.0f, 1.0f, 0.0f));
            sMat = glm::rotate(sMat, 0.28f, glm::vec3(0.0f, 0.0f, 1.0f));
            sMat = glm::scale(sMat, glm::vec3(0.95f + 0.45f * h1, 0.18f + 0.06f * h2, 1.0f));
            renderer.submit(
                m_fireFlashMesh,
                m_whiteMaterial,
                sMat,
                glm::vec4(tAnim, 0.0f, 0.85f, 0.62f * sFade),
                KIND_TORNADO_RIBBON, false
            );
        }

        // ---------------------------------------------------------------------
        // 7. Luz ambiental turquesa suave acompañando al tornado
        // ---------------------------------------------------------------------
        const float pulse = 0.88f + 0.12f * std::sin(tAnim * 7.0f);
        renderer.submitLight({
            basePos + glm::vec3(0.0f, curHeight * 0.45f, 0.0f),
            curRadius * 3.0f,
            glm::vec3(0.42f, 0.82f, 1.0f),
            1.35f * pulse * lifeAlpha
        });
    }
}

void IceLanceVFX::submitMeteorWarning(
    Renderer& renderer,
    const glm::vec3& impactPos,
    float radius,
    float proximity,
    float age,
    float seed,
    const glm::vec3& camRight,
    const glm::vec3& camUp,
    const glm::vec3& camForward) const
{
    if (!m_fireDecalMesh || !m_fireFlashMesh) return;

    const float appear = gx_smoothstep(0.0f, 0.14f, age);
    const float prox = gx_clamp(proximity, 0.0f, 1.0f);
    const float scale = radius * 2.0f * (0.78f + 0.22f * appear);

    // Anillo runico naranja-rojizo en el suelo (m_fireDecalMesh ya esta en el plano horizontal XZ)
    glm::mat4 warnMat = glm::translate(glm::mat4(1.0f), glm::vec3(impactPos.x, 0.05f, impactPos.z));
    warnMat = glm::rotate(warnMat, age * (0.45f + 0.65f * prox) + seed, glm::vec3(0.0f, 1.0f, 0.0f));
    warnMat = glm::scale(warnMat, glm::vec3(scale, 1.0f, scale));
    renderer.submit(
        m_fireDecalMesh,
        m_whiteMaterial,
        warnMat,
        glm::vec4(age, prox, 0.0f, (0.68f + 0.28f * prox) * appear),
        KIND_METEOR_WARNING, false
    );

    // Pequenas particulas / brasas ascendentes alrededor del perimetro del indicador
    constexpr int WARN_SPARKS = 10;
    for (int i = 0; i < WARN_SPARKS; ++i) {
        const float fi = static_cast<float>(i);
        const float h1 = gx_hash11(seed + fi * 4.37f + 7.0f);
        const float h2 = gx_hash11(seed + fi * 8.91f + 13.0f);
        const float cycle = gx_fract(age * (1.15f + 0.75f * prox + 0.35f * h1) + fi / static_cast<float>(WARN_SPARKS));
        const float sFade = gx_smoothstep(0.0f, 0.18f, cycle) * (1.0f - gx_smoothstep(0.62f, 1.0f, cycle)) * appear;
        if (sFade <= 0.02f) continue;

        const float ang = h2 * GX_TAU + age * 1.4f;
        const float r = radius * (0.55f + 0.42f * h1);
        const glm::vec3 sPos(impactPos.x + std::cos(ang) * r, 0.12f + cycle * (1.45f + 1.1f * prox), impactPos.z + std::sin(ang) * r);
        renderer.submit(
            m_fireFlashMesh,
            m_whiteMaterial,
            makeRotatedBillboardMatrix(sPos, camRight, camUp, camForward, 0.20f + 0.16f * prox, ang),
            glm::vec4(1.0f, 0.65f + 0.30f * prox, 0.22f, 0.90f * sFade),
            KIND_FIRE_FLASH
        );
    }
}

void IceLanceVFX::submitMeteorCastAndFlight(
    Renderer& renderer,
    const std::vector<std::vector<Entidad>>& combatFrames,
    int currentFrame,
    const glm::vec3& camPos,
    const glm::vec3& camRight,
    const glm::vec3& camUp,
    const glm::vec3& camForward,
    double timeSeconds) const
{
    if (currentFrame < 0 || currentFrame >= static_cast<int>(combatFrames.size())) return;
    if (m_meteorRockMesh == INVALID_MESH || m_meteorConeMesh == INVALID_MESH ||
        !m_fireOrbMesh || !m_fireFlameMesh || !m_fireSmokeMesh || !m_fireFlashMesh) return;
    (void)camPos;

    constexpr float METEOR_AOE_RADIUS = 5.0f; // radio logico en db/spells.json ("zone": {"radius": 5.0})
    const auto& frameEntities = combatFrames[currentFrame];

    for (size_t eIdx = 0; eIdx < frameEntities.size(); ++eIdx) {
        const Entidad& e = frameEntities[eIdx];
        if (!e.isMeteor) continue;

        const float age = (e.animationAge >= 0.0) ? static_cast<float>(e.animationAge) : static_cast<float>(timeSeconds);
        const float seed = static_cast<float>(e.poolIndex >= 0 ? (e.poolIndex % 10007) * 41 : static_cast<int>(eIdx) * 61) * 0.13f;
        const glm::vec3 pos = e.transform.pos;

        // Direccion real de desplazamiento a partir del frame anterior (o rotacion del replay)
        glm::vec3 flightDir(0.0f, -1.0f, 0.0f);
        if (currentFrame > 0 && e.poolIndex >= 0) {
            for (const Entidad& prev : combatFrames[currentFrame - 1]) {
                if (prev.isMeteor && prev.poolIndex == e.poolIndex) {
                    const glm::vec3 d = pos - prev.transform.pos;
                    if (glm::length(d) > 1e-4f) flightDir = glm::normalize(d);
                    break;
                }
            }
        } else {
            const float cp = std::cos(e.transform.rot.x);
            const glm::vec3 d(std::sin(e.transform.rot.y) * cp, -std::sin(e.transform.rot.x), std::cos(e.transform.rot.y) * cp);
            if (glm::length(d) > 1e-4f) flightDir = glm::normalize(d);
        }

        // Proyeccion determinista del punto de impacto y proximidad (0..1) mirando adelante en el replay
        glm::vec3 landingPos(pos.x, 0.0f, pos.z);
        float proximity = 0.5f;
        if (e.poolIndex >= 0) {
            int lastSeenFrame = currentFrame;
            glm::vec3 lastSeenPos = pos;
            const int maxLookahead = (std::min)(static_cast<int>(combatFrames.size()) - 1, currentFrame + 180);
            for (int f = currentFrame + 1; f <= maxLookahead; ++f) {
                bool found = false;
                for (const Entidad& fut : combatFrames[f]) {
                    if (fut.isMeteor && fut.poolIndex == e.poolIndex) {
                        lastSeenFrame = f;
                        lastSeenPos = fut.transform.pos;
                        found = true;
                        break;
                    }
                }
                if (!found) break;
            }
            landingPos = glm::vec3(lastSeenPos.x, 0.0f, lastSeenPos.z);
            const float remainSec = static_cast<float>(lastSeenFrame - currentFrame) * CombatSimulation::SECONDS_PER_TICK;
            const float totalSec = (std::max)(0.25f, age + remainSec);
            proximity = gx_clamp(age / totalSec, 0.0f, 1.0f);
        }

        // 1. Indicador previo al impacto en el suelo (desaparece automaticamente al impactar)
        submitMeteorWarning(renderer, landingPos, METEOR_AOE_RADIUS, proximity, age, seed, camRight, camUp, camForward);

        // Luz puntual calida acompañando la caida del meteorito
        const int shadowLight = renderer.submitLight({
            pos,
            9.5f,
            glm::vec3(1.0f, 0.58f, 0.18f),
            3.2f
        });

        // 2. Cuerpo del meteorito: roca volcanica 3D con grietas Voronoi incandescentes y rotacion dinamica
        const float rockRadius = 1.05f; // acorde al collider esferico de vuelo (radious = 1.0)
        const glm::vec3 spinAxis = glm::normalize(glm::vec3(0.45f, 0.72f, 0.53f));
        glm::mat4 rockMat = glm::translate(glm::mat4(1.0f), pos);
        rockMat = glm::rotate(rockMat, age * 5.2f + seed, spinAxis);
        rockMat = glm::scale(rockMat, glm::vec3(rockRadius));
        renderer.submit(
            m_meteorRockMesh,
            m_whiteMaterial,
            rockMat,
            glm::vec4(age, 1.15f, seed, 1.0f),
            KIND_METEOR_ROCK, true, shadowLight
        );

        // 3. Envoltura de fuego 3D (cono Mach orientado en sentido contrario al desplazamiento)
        glm::vec3 upRef = (std::abs(flightDir.y) > 0.95f) ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
        const glm::vec3 sideX = glm::normalize(glm::cross(upRef, flightDir));
        const glm::vec3 sideY = glm::normalize(glm::cross(flightDir, sideX));
        glm::mat4 coneOrient(1.0f);
        coneOrient[0] = glm::vec4(sideX, 0.0f);
        coneOrient[1] = glm::vec4(sideY, 0.0f);
        coneOrient[2] = glm::vec4(flightDir, 0.0f);
        coneOrient[3] = glm::vec4(pos, 1.0f);

        glm::mat4 coneMat = glm::scale(coneOrient, glm::vec3(1.18f, 1.18f, 1.15f));
        renderer.submit(
            m_meteorConeMesh,
            m_whiteMaterial,
            coneMat,
            glm::vec4(age, 0.0f, 0.0f, 0.94f),
            KIND_METEOR_FLAME, false
        );

        // Nucleo incandescente rodeando el frente del meteorito
        glm::mat4 coreMat = glm::translate(glm::mat4(1.0f), pos + flightDir * 0.25f);
        coreMat = glm::scale(coreMat, glm::vec3(1.28f));
        renderer.submit(
            m_fireOrbMesh,
            m_whiteMaterial,
            coreMat,
            glm::vec4(1.0f, 0.72f, 0.25f, 0.42f),
            KIND_FIRE_ORB, false
        );

        // 4. Estela larga y dinamica siguiendo el historial REAL del replay (fuego, humo, brasas y fragmentos)
        constexpr int METEOR_TRAIL_TICKS = 28;
        const int trailStart = (std::max)(0, currentFrame - METEOR_TRAIL_TICKS);
        for (int f = currentFrame - 1; f >= trailStart; --f) {
            const int back = currentFrame - f;
            const float ratio = 1.0f - static_cast<float>(back) / static_cast<float>(METEOR_TRAIL_TICKS + 1);
            for (const Entidad& prevE : combatFrames[f]) {
                if (!prevE.isMeteor || prevE.poolIndex != e.poolIndex) continue;
                const glm::vec3 p = prevE.transform.pos;
                const float h1 = gx_hash11(static_cast<float>(f) * 3.17f + seed);
                const float h2 = gx_hash11(static_cast<float>(f) * 7.83f + seed);
                const glm::vec3 jitter = (sideX * (h1 - 0.5f) + sideY * (h2 - 0.5f)) * (0.85f * (1.0f - ratio));

                // Llamas de estela en los primeros 16 ticks
                if (back <= 16 && (back % 2 == 0)) {
                    const float fRatio = 1.0f - static_cast<float>(back) / 17.0f;
                    renderer.submit(
                        m_fireFlameMesh,
                        m_whiteMaterial,
                        makeRotatedBillboardMatrix(p + jitter * 0.5f, camRight, camUp, camForward, 1.55f * (0.45f + 0.75f * fRatio), h1 * GX_TAU + age * 6.0f),
                        glm::vec4(1.0f, 0.35f + 0.50f * fRatio, 0.12f, 0.72f * fRatio),
                        KIND_FIRE_FLAME
                    );
                }
                // Humo oscuro volcánico a lo largo de toda la estela
                if (back % 3 == 0) {
                    const float sSize = 1.20f + (1.0f - ratio) * 1.95f;
                    renderer.submit(
                        m_fireSmokeMesh,
                        m_whiteMaterial,
                        makeRotatedBillboardMatrix(p + jitter, camRight, camUp, camForward, sSize, h2 * GX_TAU + age * 0.8f),
                        glm::vec4(0.18f, 0.14f, 0.20f, 0.44f * ratio),
                        KIND_FIRE_SMOKE
                    );
                }
                // Brasas incandescentes
                if (back % 2 == 1) {
                    const glm::vec3 emberPos = p + jitter * 1.6f;
                    renderer.submit(
                        m_fireFlashMesh,
                        m_whiteMaterial,
                        makeRotatedBillboardMatrix(emberPos, camRight, camUp, camForward, 0.26f * ratio + 0.08f, h1 * GX_TAU),
                        glm::vec4(1.0f, 0.82f, 0.32f, 0.92f * ratio),
                        KIND_FIRE_FLASH
                    );
                }
                // Pequenos fragmentos de roca desprendidos
                if (back % 7 == 0 && m_earthRockMesh != INVALID_MESH) {
                    glm::mat4 shardMat = glm::translate(glm::mat4(1.0f), p + jitter * 1.4f);
                    shardMat = glm::rotate(shardMat, age * 6.0f + h1 * GX_TAU, spinAxis);
                    shardMat = glm::scale(shardMat, glm::vec3((0.14f + 0.12f * h2) * ratio));
                    renderer.submit(
                        m_earthRockMesh,
                        m_whiteMaterial,
                        shardMat,
                        glm::vec4(age, 0.75f * ratio, h1, 0.95f * ratio),
                        KIND_METEOR_ROCK
                    );
                }
                break;
            }
        }
    }
}

void IceLanceVFX::submitMeteorImpact(
    Renderer& renderer,
    const ImpactVFX& impact,
    float age,
    bool isBounceOnly,
    const glm::vec3& camPos,
    const glm::vec3& camRight,
    const glm::vec3& camUp,
    const glm::vec3& camForward) const
{
    if (!m_fireDecalMesh || !m_fireOrbMesh || !m_fireFlameMesh || !m_fireSmokeMesh || !m_fireFlashMesh) return;
    (void)camPos;

    const float duration = (impact.duration > 0.2f) ? impact.duration : 3.80f;
    const float progress = gx_clamp(age / duration, 0.0f, 1.0f);
    if (progress >= 1.0f) return;

    const glm::vec3 center = impact.position;
    const glm::vec3 groundCenter(center.x, 0.04f, center.z);
    const glm::vec3 normal = (glm::length(impact.normal) > 0.001f) ? glm::normalize(impact.normal) : glm::vec3(0.0f, 1.0f, 0.0f);
    const float seed = static_cast<float>((impact.startTick * 79) % 997) * 0.17f;
    constexpr float AOE_R = 5.0f; // corresponde al radio logico AoE de meteor

    // Orientacion siempre horizontal sobre el suelo para crater y ondas expansivas (evita planos verticales si golpea a un mago)
    const glm::vec3 groundNormal = (normal.y >= 0.65f) ? normal : glm::vec3(0.0f, 1.0f, 0.0f);
    glm::vec3 upRef = (std::abs(groundNormal.y) > 0.95f) ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::vec3 tanX = glm::normalize(glm::cross(upRef, groundNormal));
    const glm::vec3 tanZ = glm::normalize(glm::cross(tanX, groundNormal));
    glm::mat4 surfBasis(1.0f);
    surfBasis[0] = glm::vec4(tanX, 0.0f);
    surfBasis[1] = glm::vec4(groundNormal, 0.0f);
    surfBasis[2] = glm::vec4(tanZ, 0.0f);

    // -------------------------------------------------------------------------
    // 1. Destello inicial masivo blanco-amarillo + pilar vertical de plasma (0..0.42 s)
    // -------------------------------------------------------------------------
    if (age < 0.42f) {
        const float fU = age / 0.42f;
        const float fFade = 1.0f - gx_smoothstep(0.15f, 1.0f, fU);
        renderer.submit(
            m_fireFlashMesh,
            m_whiteMaterial,
            makeRotatedBillboardMatrix(center + glm::vec3(0.0f, 1.2f, 0.0f), camRight, camUp, camForward, (3.8f + 5.2f * fU), seed),
            glm::vec4(1.0f, 0.94f - 0.25f * fU, 0.68f, 0.98f * fFade),
            KIND_FIRE_FLASH
        );
        // Pilar vertical de impacto (como skyPillar en Meteor Strike)
        if (!isBounceOnly && m_meteorConeMesh != INVALID_MESH) {
            glm::mat4 pilMat = glm::translate(glm::mat4(1.0f), groundCenter);
            pilMat = glm::rotate(pilMat, 1.5707963f, glm::vec3(1.0f, 0.0f, 0.0f)); // apunta +Y hacia arriba
            pilMat = glm::scale(pilMat, glm::vec3(1.8f * (1.0f - 0.55f * fU), 1.8f * (1.0f - 0.55f * fU), 2.1f * (0.4f + 0.8f * fU)));
            renderer.submit(
                m_meteorConeMesh,
                m_whiteMaterial,
                pilMat,
                glm::vec4(age, fU * 0.75f, 0.0f, 0.88f * fFade),
                KIND_METEOR_FLAME, false
            );
        }
    }

    if (isBounceOnly) {
        renderer.submitLight({ center, 7.5f, glm::vec3(1.0f, 0.65f, 0.22f), 2.8f * (1.0f - progress) });
        return;
    }

    // -------------------------------------------------------------------------
    // 2. Explosion principal: domo de plasma 3D + multiples capas de llamas turbulentas
    // -------------------------------------------------------------------------
    if (age < 1.35f) {
        const float eU = age / 1.35f;
        const float domeScale = AOE_R * (0.28f + 0.78f * std::pow(eU, 0.48f));
        const float domeFade = 1.0f - gx_smoothstep(0.42f, 1.0f, eU);
        glm::mat4 domeMat = glm::translate(glm::mat4(1.0f), groundCenter + glm::vec3(0.0f, domeScale * 0.24f, 0.0f));
        domeMat = glm::scale(domeMat, glm::vec3(domeScale, domeScale * 0.82f, domeScale));
        renderer.submit(
            m_fireOrbMesh,
            m_whiteMaterial,
            domeMat,
            glm::vec4(age, gx_smoothstep(0.28f, 0.98f, eU), 0.0f, 0.88f * domeFade),
            KIND_METEOR_FLAME, false
        );

        // Capas de llamas turbulentas expandiendose dentro del radio AoE
        constexpr int FIRE_PLUMES = 12;
        for (int i = 0; i < FIRE_PLUMES; ++i) {
            const float fi = static_cast<float>(i);
            const float h1 = gx_hash11(seed + fi * 5.13f);
            const float h2 = gx_hash11(seed + fi * 11.73f);
            const float ang = (fi / static_cast<float>(FIRE_PLUMES)) * GX_TAU + h1 * 0.45f;
            const float dist = AOE_R * (0.18f + 0.68f * std::pow(eU, 0.55f)) * (0.75f + 0.35f * h2);
            const float yP = 0.55f + eU * (2.6f + 1.8f * h1);
            const glm::vec3 fPos = groundCenter + glm::vec3(std::cos(ang) * dist, yP, std::sin(ang) * dist);
            const float fSize = (2.1f + 1.6f * h2) * (0.65f + 0.65f * eU);
            const float fAlpha = (1.0f - gx_smoothstep(0.38f, 1.0f, eU)) * 0.82f;
            if (fAlpha <= 0.02f) continue;

            renderer.submit(
                m_fireFlameMesh,
                m_whiteMaterial,
                makeRotatedBillboardMatrix(fPos, camRight, camUp, camForward, fSize, ang + age * 2.5f),
                glm::vec4(1.0f, 0.45f + 0.45f * (1.0f - eU), 0.14f, fAlpha),
                KIND_FIRE_FLAME
            );
        }
    }

    // -------------------------------------------------------------------------
    // 3. Doble onda expansiva sobre la superficie de impacto
    // -------------------------------------------------------------------------
    if (age < 1.15f) {
        const float w1 = age / 1.15f;
        const float r1 = AOE_R * (0.35f + 1.15f * std::pow(w1, 0.62f));
        glm::mat4 m1 = glm::translate(glm::mat4(1.0f), groundCenter + groundNormal * 0.08f) * surfBasis;
        m1 = glm::scale(m1, glm::vec3(r1 * 2.0f));
        renderer.submit(
            m_fireDecalMesh,
            m_whiteMaterial,
            m1,
            glm::vec4(1.0f, 0.76f, 0.30f, 0.92f * (1.0f - gx_smoothstep(0.35f, 1.0f, w1))),
            KIND_BOMB_RING, false
        );
    }
    if (age >= 0.14f && age < 1.35f) {
        const float w2 = (age - 0.14f) / 1.21f;
        const float r2 = AOE_R * (0.28f + 1.40f * std::pow(w2, 0.68f));
        glm::mat4 m2 = glm::translate(glm::mat4(1.0f), groundCenter + groundNormal * 0.14f) * surfBasis;
        m2 = glm::scale(m2, glm::vec3(r2 * 2.0f));
        renderer.submit(
            m_fireDecalMesh,
            m_whiteMaterial,
            m2,
            glm::vec4(1.0f, 0.48f, 0.16f, 0.72f * (1.0f - gx_smoothstep(0.28f, 1.0f, w2))),
            KIND_BOMB_RING, false
        );
    }

    // -------------------------------------------------------------------------
    // 4. Fragmentos de roca volcanica con fisica parabolica y rebotes visuales
    // -------------------------------------------------------------------------
    if (age < 2.60f && m_earthRockMesh != INVALID_MESH) {
        constexpr int FRAG_COUNT = 18;
        constexpr float GRAV = 18.0f;
        for (int i = 0; i < FRAG_COUNT; ++i) {
            const float fi = static_cast<float>(i);
            const float h1 = gx_hash11(seed + 19.0f + fi * 4.71f);
            const float h2 = gx_hash11(seed + 53.0f + fi * 9.13f);
            const float h3 = gx_hash11(seed + 89.0f + fi * 13.37f);

            const float ang = (fi / static_cast<float>(FRAG_COUNT)) * GX_TAU + (h1 - 0.5f) * 0.4f;
            const float vHoriz = 3.2f + 5.8f * h2;
            const float vVert0 = 5.5f + 6.5f * h3;
            const float tHit1  = (2.0f * vVert0) / GRAV;
            const float bounceE = 0.42f;

            float yPos = 0.0f;
            float rDist = vHoriz * age;
            if (age <= tHit1) {
                yPos = vVert0 * age - 0.5f * GRAV * age * age;
            } else {
                // Primer rebote contra el suelo con restitucion y friccion horizontal
                const float dt1 = age - tHit1;
                const float vVert1 = vVert0 * bounceE;
                const float tHit2 = (2.0f * vVert1) / GRAV;
                rDist = vHoriz * tHit1 + (vHoriz * 0.58f) * (std::min)(dt1, tHit2 + 0.25f);
                if (dt1 <= tHit2) {
                    yPos = vVert1 * dt1 - 0.5f * GRAV * dt1 * dt1;
                } else {
                    yPos = 0.08f;
                }
            }
            const float fragAlpha = 1.0f - gx_smoothstep(1.75f, 2.55f, age);
            if (fragAlpha <= 0.02f) continue;

            const float fScale = (0.18f + 0.24f * h1) * (0.45f + 0.55f * fragAlpha);
            const glm::vec3 fPos = groundCenter + glm::vec3(std::cos(ang) * rDist, (std::max)(0.08f, yPos + fScale * 0.5f), std::sin(ang) * rDist);
            const float rockHeat = (1.0f - gx_smoothstep(0.0f, 1.55f, age)) * 0.95f;

            glm::mat4 rMat = glm::translate(glm::mat4(1.0f), fPos);
            rMat = glm::rotate(rMat, age * (4.5f + 5.0f * h2) + fi, glm::normalize(glm::vec3(h1 + 0.1f, h2 + 0.1f, h3 + 0.1f)));
            rMat = glm::scale(rMat, glm::vec3(fScale * 1.15f, fScale * 0.85f, fScale));
            renderer.submit(
                m_earthRockMesh,
                m_whiteMaterial,
                rMat,
                glm::vec4(age, rockHeat, h1, fragAlpha),
                KIND_METEOR_ROCK
            );
        }
    }

    // -------------------------------------------------------------------------
    // 5. Nubes de humo volcanico ascendente y polvo radial
    // -------------------------------------------------------------------------
    if (age < 3.10f) {
        const float sU = age / 3.10f;
        constexpr int SMOKE_CLOUDS = 14;
        for (int i = 0; i < SMOKE_CLOUDS; ++i) {
            const float fi = static_cast<float>(i);
            const float h1 = gx_hash11(seed + 131.0f + fi * 6.31f);
            const float h2 = gx_hash11(seed + 173.0f + fi * 10.17f);
            const float ang = (fi / static_cast<float>(SMOKE_CLOUDS)) * GX_TAU + h1 * 0.5f;
            const float rad = AOE_R * (0.22f + 0.88f * std::pow(sU, 0.55f)) * (0.65f + 0.50f * h2);
            const float yP  = (0.45f + sU * (3.6f + 2.2f * h1));
            const float sAlpha = gx_smoothstep(0.02f, 0.16f, sU) * (1.0f - gx_smoothstep(0.52f, 1.0f, sU)) * 0.52f;
            if (sAlpha <= 0.015f) continue;

            const glm::vec3 sPos = groundCenter + glm::vec3(std::cos(ang) * rad, yP, std::sin(ang) * rad);
            const float sSize = (1.8f + 2.4f * sU) * (0.75f + 0.45f * h1);
            renderer.submit(
                m_fireSmokeMesh,
                m_whiteMaterial,
                makeRotatedBillboardMatrix(sPos, camRight, camUp, camForward, sSize, ang + age * 0.45f),
                glm::vec4(0.20f + 0.12f * h2, 0.16f + 0.10f * h2, 0.22f + 0.10f * h1, sAlpha),
                KIND_FIRE_SMOKE
            );
        }
    }

    // -------------------------------------------------------------------------
    // 6. Crater de impacto temporal con grietas radiales de lava y brasas residuales
    // -------------------------------------------------------------------------
    {
        const float craterAppear = gx_smoothstep(0.0f, 0.12f, age);
        const float craterHeat = 1.0f - gx_smoothstep(0.18f, 0.88f, progress);
        const float craterDissolve = gx_smoothstep(0.68f, 1.0f, progress);
        const float craterSize = AOE_R * 2.15f * (0.65f + 0.35f * craterAppear);

        glm::mat4 crMat = glm::translate(glm::mat4(1.0f), groundCenter + groundNormal * 0.02f) * surfBasis;
        crMat = glm::scale(crMat, glm::vec3(craterSize));
        renderer.submit(
            m_fireDecalMesh,
            m_whiteMaterial,
            crMat,
            glm::vec4(age, craterHeat, craterDissolve, 0.96f * craterAppear),
            KIND_METEOR_CRATER, false
        );

        // Brasas residuales ascendiendo lentamente del crater
        constexpr int CRATER_EMBERS = 12;
        const float emberEnv = (1.0f - gx_smoothstep(0.65f, 1.0f, progress));
        if (emberEnv > 0.02f) {
            for (int i = 0; i < CRATER_EMBERS; ++i) {
                const float fi = static_cast<float>(i);
                const float h1 = gx_hash11(seed + 223.0f + fi * 5.87f);
                const float h2 = gx_hash11(seed + 271.0f + fi * 11.13f);
                const float cycle = gx_fract(age * (0.48f + 0.25f * h1) + fi / static_cast<float>(CRATER_EMBERS));
                const float eFade = gx_smoothstep(0.0f, 0.16f, cycle) * (1.0f - gx_smoothstep(0.58f, 1.0f, cycle)) * emberEnv;
                if (eFade <= 0.02f) continue;

                const float ang = h2 * GX_TAU;
                const float rad = AOE_R * (0.12f + 0.72f * h1);
                const glm::vec3 ePos = groundCenter + glm::vec3(std::cos(ang) * rad + std::sin(age * 3.0f + fi) * 0.25f, 0.15f + cycle * 2.8f, std::sin(ang) * rad);
                renderer.submit(
                    m_fireFlashMesh,
                    m_whiteMaterial,
                    makeRotatedBillboardMatrix(ePos, camRight, camUp, camForward, 0.20f + 0.14f * (1.0f - cycle), ang),
                    glm::vec4(1.0f, 0.62f + 0.30f * (1.0f - cycle), 0.18f, 0.92f * eFade),
                    KIND_FIRE_FLASH
                );
            }
        }
    }

    // -------------------------------------------------------------------------
    // 7. Luz puntual intensa que decae hacia el resplandor de las brasas del crater
    // -------------------------------------------------------------------------
    const float flashBoost = (age < 0.40f) ? (1.0f - age / 0.40f) * 5.2f : 0.0f;
    const float craterGlow = (1.0f - gx_smoothstep(0.25f, 0.95f, progress)) * 2.4f;
    renderer.submitLight({
        groundCenter + glm::vec3(0.0f, 1.8f, 0.0f),
        AOE_R * 2.8f,
        glm::vec3(1.0f, 0.56f + 0.28f * (age < 0.40f ? 1.0f : 0.0f), 0.18f),
        flashBoost + craterGlow
    });
}

void IceLanceVFX::submitThunderStorm(
    Renderer& renderer,
    const std::vector<std::vector<Entidad>>& combatFrames,
    int currentFrame,
    const glm::vec3& camPos,
    const glm::vec3& camRight,
    const glm::vec3& camUp,
    const glm::vec3& camForward,
    double timeSeconds) const
{
    if (currentFrame < 0 || currentFrame >= static_cast<int>(combatFrames.size())) return;
    if (!m_fireDecalMesh || !m_fireFlashMesh || !m_fireSmokeMesh) return;

    const auto& frameEntities = combatFrames[currentFrame];

    // Helper para dibujar un rayo electrico quebrado 3D entre p0 y p1 con jitter cuantizado estilo anime (18 Hz)
    auto submitElectricChain = [&](
        const glm::vec3& p0,
        const glm::vec3& p1,
        int segments,
        float jitterAmp,
        float width,
        float alpha,
        float chainSeed,
        float snapStep)
    {
        if (alpha <= 0.015f || segments < 1) return;
        const glm::vec3 delta = p1 - p0;
        const float totalLen = glm::length(delta);
        if (totalLen < 0.01f) return;
        const glm::vec3 dir = delta / totalLen;
        const glm::vec3 upRef = (std::abs(dir.y) > 0.92f) ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
        const glm::vec3 perpA = glm::normalize(glm::cross(dir, upRef));
        const glm::vec3 perpB = glm::normalize(glm::cross(dir, perpA));

        glm::vec3 prev = p0;
        for (int s = 1; s <= segments; ++s) {
            const float h = static_cast<float>(s) / static_cast<float>(segments);
            glm::vec3 cur = glm::mix(p0, p1, h);
            if (s < segments) {
                const float env = std::sin(h * GX_PI);
                const float jA = (gx_hash11(snapStep * 13.7f + chainSeed * 7.3f + static_cast<float>(s) * 5.1f) * 2.0f - 1.0f) * jitterAmp * env;
                const float jB = (gx_hash11(snapStep * 19.3f + chainSeed * 11.1f + static_cast<float>(s) * 8.9f) * 2.0f - 1.0f) * jitterAmp * env;
                cur += perpA * jA + perpB * jB;
            }
            const glm::vec3 segVec = cur - prev;
            const float segLen = glm::length(segVec);
            if (segLen > 0.005f) {
                const glm::vec3 mid = (prev + cur) * 0.5f;
                const float segWidth = width * (0.65f + 0.45f * std::sin(h * GX_PI));
                renderer.submit(
                    m_fireFlashMesh,
                    m_whiteMaterial,
                    makeAlignedBillboardMatrix(mid, segVec / segLen, camPos, camRight, segWidth, segLen * 1.18f),
                    glm::vec4(0.32f, 0.72f, 1.0f, alpha),
                    KIND_LIGHTNING_BOLT
                );
            }
            prev = cur;
        }
    };

    for (size_t eIdx = 0; eIdx < frameEntities.size(); ++eIdx) {
        const Entidad& e = frameEntities[eIdx];
        if (!e.isThunderStorm) continue;

        const float duration = (e.zoneDuration > 0.25) ? static_cast<float>(e.zoneDuration) : 4.5f;
        const float age = (e.animationAge >= 0.0) ? static_cast<float>(e.animationAge) : static_cast<float>(timeSeconds);
        const float seed = static_cast<float>(e.poolIndex >= 0 ? (e.poolIndex % 10007) * 43 : static_cast<int>(eIdx) * 59) * 0.19f;

        const float stormRadius = (e.transform.scale.x > 0.8f) ? e.transform.scale.x : 4.5f;
        const glm::vec3 groundCenter(e.transform.pos.x, 0.05f, e.transform.pos.z);
        const float cloudHeight = 6.4f;
        const glm::vec3 cloudCenter(e.transform.pos.x, cloudHeight, e.transform.pos.z);

        // Tres fases visuales adaptadas a la duracion logica real
        const float appearDur = (std::min)(0.60f, duration * 0.18f);
        const float fadeDur   = (std::min)(0.75f, duration * 0.22f);
        const float appear    = gx_smoothstep(0.0f, appearDur, age);
        const float disappear = 1.0f - gx_smoothstep(duration - fadeDur, duration, age);
        const float lifeAlpha = appear * disappear;
        if (lifeAlpha <= 0.01f) continue;

        // Pulsos electricos repetidos sincronizados con tick_interval = 0.75 s
        constexpr float STRIKE_PERIOD = 0.75f;
        const float activeAge = age - 0.35f; // breve fase de acumulacion de energia antes del 1er rayo
        const bool inActiveWindow = (activeAge >= 0.0f) && (age < duration - fadeDur * 0.55f);
        const int strikeIdx = inActiveWindow ? static_cast<int>(std::floor(activeAge / STRIKE_PERIOD)) : -1;
        const float strikeLocal = inActiveWindow ? std::fmod(activeAge, STRIKE_PERIOD) : 1.0f;

        // Envolvente del destello del rayo (golpe rapido 0..0.34 s + sobrecarga residual)
        const float strikePulse = inActiveWindow
            ? (gx_smoothstep(0.0f, 0.025f, strikeLocal) * (1.0f - gx_smoothstep(0.18f, 0.42f, strikeLocal)))
            : 0.0f;
        const float shockProg = inActiveWindow ? gx_clamp(strikeLocal / 0.58f, 0.0f, 1.0f) : 1.0f;

        // Posicion determinista del impacto dentro del area de tormenta para este pulso
        glm::vec3 strikeGroundPos = groundCenter;
        if (strikeIdx > 0) {
            const float hAng = gx_hash11(seed + static_cast<float>(strikeIdx) * 7.13f) * GX_TAU;
            const float hRad = (0.28f + 0.52f * gx_hash11(seed + static_cast<float>(strikeIdx) * 13.37f)) * stormRadius;
            strikeGroundPos = groundCenter + glm::vec3(std::cos(hAng) * hRad, 0.0f, std::sin(hAng) * hRad);
        }
        const glm::vec3 strikeSkyPos(strikeGroundPos.x, cloudHeight, strikeGroundPos.z);

        // ---------------------------------------------------------------------
        // 1. Vortice de nubes electricas superior (m_fireDecalMesh ya es horizontal XZ)
        // ---------------------------------------------------------------------
        {
            const float cloudScale = stormRadius * 2.25f * (0.45f + 0.55f * appear) * (0.55f + 0.45f * disappear);
            glm::mat4 cMat = glm::translate(glm::mat4(1.0f), cloudCenter);
            cMat = glm::rotate(cMat, age * 0.85f + seed, glm::vec3(0.0f, 1.0f, 0.0f));
            cMat = glm::scale(cMat, glm::vec3(cloudScale, 1.0f, cloudScale));
            renderer.submit(
                m_fireDecalMesh,
                m_whiteMaterial,
                cMat,
                glm::vec4(age, strikePulse, 0.0f, 0.90f * lifeAlpha),
                KIND_THUNDER_CLOUD, false
            );

            // 6 volutas de nube cargada rodeando el vortice superior
            constexpr int CLOUD_PUFFS = 6;
            for (int i = 0; i < CLOUD_PUFFS; ++i) {
                const float fi = static_cast<float>(i);
                const float ang = (fi / static_cast<float>(CLOUD_PUFFS)) * GX_TAU + age * 0.65f + seed;
                const float rad = stormRadius * (0.42f + 0.30f * gx_hash11(seed + fi * 5.7f));
                const glm::vec3 pPos = cloudCenter + glm::vec3(std::cos(ang) * rad, 0.25f * std::sin(age * 2.0f + fi), std::sin(ang) * rad);
                const float pSize = (2.1f + 0.9f * gx_hash11(seed + fi * 9.3f)) * (0.5f + 0.5f * appear);
                renderer.submit(
                    m_fireSmokeMesh,
                    m_whiteMaterial,
                    makeRotatedBillboardMatrix(pPos, camRight, camUp, camForward, pSize, ang),
                    glm::vec4(0.10f + 0.16f * strikePulse, 0.16f + 0.28f * strikePulse, 0.34f + 0.45f * strikePulse, 0.46f * lifeAlpha),
                    KIND_FIRE_SMOKE
                );
            }
        }

        // ---------------------------------------------------------------------
        // 2. Campo electrico en el suelo (m_fireDecalMesh ya es horizontal XZ)
        // ---------------------------------------------------------------------
        {
            const float gScale = stormRadius * 2.05f * (0.55f + 0.45f * appear);
            glm::mat4 gMat = glm::translate(glm::mat4(1.0f), groundCenter);
            gMat = glm::rotate(gMat, -age * 0.55f + seed, glm::vec3(0.0f, 1.0f, 0.0f));
            gMat = glm::scale(gMat, glm::vec3(gScale, 1.0f, gScale));
            renderer.submit(
                m_fireDecalMesh,
                m_whiteMaterial,
                gMat,
                glm::vec4(age, strikePulse, shockProg, 0.88f * lifeAlpha),
                KIND_THUNDER_GROUND, false
            );
        }

        // ---------------------------------------------------------------------
        // 3. Rayo principal, rayos gemelos, ramificaciones y arcos en el suelo (SPELL == 3)
        // ---------------------------------------------------------------------
        const float snapStep = std::floor(age * 18.0f); // jitter anime a 18 Hz
        if (strikePulse > 0.02f) {
            const float pSeed = seed + static_cast<float>(strikeIdx) * 19.7f;

            // Rayo principal cielo -> suelo (thunderMain)
            submitElectricChain(strikeSkyPos, strikeGroundPos, 10, 0.65f, 0.42f, 0.98f * strikePulse, pSeed + 1.0f, snapStep);

            // 2 rayos gemelos entrelazados alrededor del rayo principal
            for (int c = 0; c < 2; ++c) {
                const float ang = static_cast<float>(c) * GX_PI + age * 6.0f + pSeed;
                const glm::vec3 off(std::cos(ang) * 0.45f, 0.0f, std::sin(ang) * 0.45f);
                submitElectricChain(strikeSkyPos + off * 0.8f, strikeGroundPos + off * 0.5f, 8, 0.85f, 0.20f, 0.82f * strikePulse, pSeed + 11.0f + static_cast<float>(c) * 7.0f, snapStep);
            }

            // 4 ramificaciones diagonales en el aire (id = 3..10 en thunder-strike.js)
            for (int b = 0; b < 4; ++b) {
                const float fb = static_cast<float>(b);
                const float hRoot = 0.25f + 0.16f * fb;
                const glm::vec3 rootPos = glm::mix(strikeSkyPos, strikeGroundPos, hRoot);
                const float bAng = gx_hash11(pSeed + fb * 5.31f + snapStep * 0.13f) * GX_TAU;
                const float reach = 1.4f + 1.4f * gx_hash11(pSeed + fb * 9.73f);
                const glm::vec3 tipPos = rootPos + glm::vec3(std::cos(bAng) * reach, -(1.1f + reach * 0.45f), std::sin(bAng) * reach);
                submitElectricChain(rootPos, tipPos, 5, 0.38f, 0.15f, 0.78f * strikePulse, pSeed + 31.0f + fb * 4.0f, snapStep);
            }

            // 6 arcos electricos reptando radialmente por el suelo (thunderGround)
            for (int g = 0; g < 6; ++g) {
                const float fg = static_cast<float>(g);
                const float gAng = (fg / 6.0f) * GX_TAU + gx_hash11(pSeed + fg * 3.7f) * 0.5f;
                const float gReach = (1.6f + 1.4f * gx_hash11(pSeed + fg * 11.3f)) * (0.45f + 0.55f * gx_smoothstep(0.0f, 0.14f, strikeLocal));
                const glm::vec3 gTip = strikeGroundPos + glm::vec3(std::cos(gAng) * gReach, 0.18f, std::sin(gAng) * gReach);
                submitElectricChain(strikeGroundPos + glm::vec3(0.0f, 0.15f, 0.0f), gTip, 5, 0.30f, 0.16f, 0.85f * strikePulse, pSeed + 61.0f + fg * 5.0f, snapStep);
            }

            // Destello blanco-azul de sobrecarga en el punto de impacto y en el cielo
            renderer.submit(
                m_fireFlashMesh,
                m_whiteMaterial,
                makeRotatedBillboardMatrix(strikeGroundPos + glm::vec3(0.0f, 0.55f, 0.0f), camRight, camUp, camForward, 2.8f + 1.8f * strikePulse, pSeed + age * 8.0f),
                glm::vec4(0.65f, 0.90f, 1.0f, 0.98f * strikePulse),
                KIND_FIRE_FLASH
            );
            renderer.submit(
                m_fireFlashMesh,
                m_whiteMaterial,
                makeRotatedBillboardMatrix(strikeSkyPos, camRight, camUp, camForward, 3.2f * strikePulse, -age * 6.0f),
                glm::vec4(0.45f, 0.78f, 1.0f, 0.85f * strikePulse),
                KIND_FIRE_FLASH
            );
        }

        // Arcos estaticos ambientales en fase de aparicion y entre rayos
        if (lifeAlpha > 0.15f) {
            constexpr int AMBIENT_ARCS = 3;
            for (int a = 0; a < AMBIENT_ARCS; ++a) {
                const float fa = static_cast<float>(a);
                const float aCycle = gx_fract(age * 1.9f + fa * 0.33f + seed);
                const float aFade = gx_smoothstep(0.0f, 0.12f, aCycle) * (1.0f - gx_smoothstep(0.35f, 0.65f, aCycle)) * lifeAlpha;
                if (aFade <= 0.02f) continue;
                const float ang1 = gx_hash11(seed + fa * 17.3f + std::floor(age * 4.0f)) * GX_TAU;
                const float ang2 = ang1 + 0.9f;
                const float rad = stormRadius * (0.35f + 0.48f * gx_hash11(seed + fa * 23.1f));
                const glm::vec3 pA = groundCenter + glm::vec3(std::cos(ang1) * rad, 0.25f + aCycle * 1.4f, std::sin(ang1) * rad);
                const glm::vec3 pB = groundCenter + glm::vec3(std::cos(ang2) * rad * 0.85f, 0.65f + aCycle * 1.8f, std::sin(ang2) * rad * 0.85f);
                submitElectricChain(pA, pB, 4, 0.26f, 0.11f, 0.68f * aFade, seed + 120.0f + fa * 9.0f, snapStep);
            }
        }

        // ---------------------------------------------------------------------
        // 4. Chispas electricas azules/blancas ascendentes y explosivas
        // ---------------------------------------------------------------------
        constexpr int SPARK_COUNT = 14;
        for (int i = 0; i < SPARK_COUNT; ++i) {
            const float fi = static_cast<float>(i);
            const float h1 = gx_hash11(seed + 181.0f + fi * 5.47f);
            const float h2 = gx_hash11(seed + 227.0f + fi * 9.83f);
            const float cycle = gx_fract(age * (1.35f + 0.65f * h1) + fi / static_cast<float>(SPARK_COUNT));
            const float sFade = gx_smoothstep(0.0f, 0.14f, cycle) * (1.0f - gx_smoothstep(0.55f, 1.0f, cycle)) * lifeAlpha;
            if (sFade <= 0.02f) continue;

            const float ang = h2 * GX_TAU + age * 2.2f;
            const float rad = stormRadius * (0.18f + 0.78f * h1) * (0.65f + 0.45f * cycle);
            const float yP = 0.20f + cycle * (2.6f + 2.2f * h2);
            const glm::vec3 sPos = groundCenter + glm::vec3(std::cos(ang) * rad, yP, std::sin(ang) * rad);
            const float sSize = (0.18f + 0.18f * h2) * (1.0f + 0.45f * strikePulse);
            renderer.submit(
                m_fireFlashMesh,
                m_whiteMaterial,
                makeRotatedBillboardMatrix(sPos, camRight, camUp, camForward, sSize, ang * 2.0f),
                glm::vec4(0.55f + 0.40f * strikePulse, 0.88f, 1.0f, 0.95f * sFade),
                KIND_FIRE_FLASH
            );
        }

        // ---------------------------------------------------------------------
        // 5. Luz puntual azul/blanca electrica pulsante
        // ---------------------------------------------------------------------
        renderer.submitLight({
            strikeGroundPos + glm::vec3(0.0f, 2.2f, 0.0f),
            stormRadius * 2.8f,
            glm::vec3(0.32f + 0.40f * strikePulse, 0.70f + 0.25f * strikePulse, 1.0f),
            (1.75f + 4.0f * strikePulse) * lifeAlpha
        });
    }
}

void IceLanceVFX::submitDragonBreath(
    Renderer& renderer,
    const std::vector<std::vector<Entidad>>& combatFrames,
    int currentFrame,
    const glm::vec3& camPos,
    const glm::vec3& camRight,
    const glm::vec3& camUp,
    const glm::vec3& camForward,
    double timeSeconds) const
{
    if (currentFrame < 0 || currentFrame >= static_cast<int>(combatFrames.size())) return;
    if (m_dragonConeMesh == INVALID_MESH || m_dragonTongueMesh == INVALID_MESH ||
        !m_fireFlameMesh || !m_fireFlashMesh || !m_fireSmokeMesh) return;
    (void)camPos;

    const auto& frameEntities = combatFrames[currentFrame];

    for (size_t eIdx = 0; eIdx < frameEntities.size(); ++eIdx) {
        const Entidad& e = frameEntities[eIdx];
        if (!e.isDragonBreath) continue;

        // Fuente de verdad: dimensiones dinamicas de la hitbox conica (spells_zone.json / ConeCollider)
        // En Collision.cpp: halfAngleRad = radians(cone.angle * 0.5) -> angle es la apertura total del cono.
        const float range    = (e.coneRange > 0.1f) ? e.coneRange : ((e.transform.scale.z > 0.1f) ? e.transform.scale.z * 2.0f : 5.0f);
        const float angleDeg = (e.coneAngleDeg > 1.0f) ? e.coneAngleDeg : 45.0f;
        const float height   = (e.coneHeight > 0.1f) ? e.coneHeight : ((e.transform.scale.y > 0.1f) ? e.transform.scale.y * 2.0f : 2.0f);
        const float halfAngleRad = glm::radians(angleDeg * 0.5f);
        const float maxHalfWidth = range * std::tan(halfAngleRad);
        const float maxHalfHeight = height * 0.5f;

        const float duration = (e.zoneDuration > 0.15) ? static_cast<float>(e.zoneDuration) : 1.0f;
        const float age = (e.animationAge >= 0.0) ? static_cast<float>(e.animationAge) : static_cast<float>(timeSeconds);
        const float seed = static_cast<float>(e.poolIndex >= 0 ? (e.poolIndex % 10007) * 53 : static_cast<int>(eIdx) * 41) * 0.17f;

        // Direccion y origen real del cono (entidadDeZona desplaza pos medio alcance hacia delante)
        const float yaw = e.transform.rot.y;
        const glm::vec3 forward(std::sin(yaw), 0.0f, std::cos(yaw));
        const glm::vec3 right(std::cos(yaw), 0.0f, -std::sin(yaw));
        const glm::vec3 up(0.0f, 1.0f, 0.0f);
        const glm::vec3 origin = e.transform.pos - forward * (range * 0.5f);

        // Tres fases adaptadas a la duracion logica real:
        // 1. Aparicion explosiva rapida (0..0.11 s)
        // 2. Activa potente ocupando todo el cono
        // 3. Desaparicion progresiva (ultimos 0.22 s) dejando humo y llamas residuales
        const float spawnDur   = (std::min)(0.11f, duration * 0.14f);
        const float despawnDur = (std::min)(0.22f, duration * 0.24f);
        const float headExtent = gx_smoothstep(0.0f, spawnDur, age);
        const float tailCutoff = gx_smoothstep(duration - despawnDur, duration, age);
        const float activeEmit = gx_smoothstep(0.0f, spawnDur * 0.5f, age) * (1.0f - tailCutoff);
        const float overallAlpha = gx_smoothstep(0.0f, 0.04f, age) * (1.0f - gx_smoothstep(duration - 0.10f, duration, age));
        if (overallAlpha <= 0.01f) continue;

        // Base de orientacion del cono (+Z = forward, +X = right, +Y = up)
        glm::mat4 coneBasis(1.0f);
        coneBasis[0] = glm::vec4(right, 0.0f);
        coneBasis[1] = glm::vec4(up, 0.0f);
        coneBasis[2] = glm::vec4(forward, 0.0f);
        coneBasis[3] = glm::vec4(origin, 1.0f);

        // ---------------------------------------------------------------------
        // 1. Origen de la llamarada (throat_glow): destello potente + nucleo de ignicion
        // ---------------------------------------------------------------------
        if (activeEmit > 0.02f) {
            const float throatPulse = 0.88f + 0.12f * std::sin(age * 32.0f + seed);
            renderer.submit(
                m_fireFlashMesh,
                m_whiteMaterial,
                makeRotatedBillboardMatrix(origin + forward * 0.22f, camRight, camUp, camForward, 1.95f * throatPulse * (0.45f + 0.55f * headExtent), age * 12.0f + seed),
                glm::vec4(1.0f, 0.96f, 0.78f, 0.96f * activeEmit),
                KIND_FIRE_FLASH
            );
        }

        // ---------------------------------------------------------------------
        // 2. Cuerpo principal 3D en 3 capas concentricas superpuestas (EmberForge Dragon Breath + Flamethrower)
        //    Ocupan todo el volumen de la hitbox conica (maxHalfWidth, maxHalfHeight, range)
        // ---------------------------------------------------------------------
        {
            // Capa 1 (nucleo interior): chorro blanco-amarillo muy luminoso
            glm::mat4 coreMat = coneBasis;
            coreMat = glm::rotate(coreMat, age * 6.5f + seed, glm::vec3(0.0f, 0.0f, 1.0f));
            coreMat = glm::scale(coreMat, glm::vec3(maxHalfWidth * 0.52f, maxHalfHeight * 0.62f, range * 0.96f));
            renderer.submit(
                m_dragonConeMesh,
                m_whiteMaterial,
                coreMat,
                glm::vec4(age * 1.25f + seed * 0.1f, headExtent, tailCutoff, 0.96f * overallAlpha),
                KIND_DRAGON_CONE, false
            );

            // Capa 2 (cuerpo principal): llamas naranjas densas llenando el cono
            glm::mat4 midMat = coneBasis;
            midMat = glm::rotate(midMat, -age * 5.2f - seed, glm::vec3(0.0f, 0.0f, 1.0f));
            midMat = glm::scale(midMat, glm::vec3(maxHalfWidth * 0.88f, maxHalfHeight * 0.96f, range * 1.02f));
            renderer.submit(
                m_dragonConeMesh,
                m_whiteMaterial,
                midMat,
                glm::vec4(age * 1.05f + seed * 0.25f, headExtent, tailCutoff, 0.88f * overallAlpha),
                KIND_DRAGON_CONE, false
            );

            // Capa 3 (envoltura exterior heat_sheath): llamas rojizas turbulentas sobresaliendo sutilmente
            glm::mat4 outerMat = coneBasis;
            outerMat = glm::rotate(outerMat, age * 4.1f + seed * 1.7f, glm::vec3(0.0f, 0.0f, 1.0f));
            outerMat = glm::scale(outerMat, glm::vec3(maxHalfWidth * 1.12f, maxHalfHeight * 1.15f, range * 1.06f));
            renderer.submit(
                m_dragonConeMesh,
                m_whiteMaterial,
                outerMat,
                glm::vec4(age * 0.92f + seed * 0.45f, headExtent, tailCutoff, 0.72f * overallAlpha),
                KIND_DRAGON_CONE, false
            );
        }

        // ---------------------------------------------------------------------
        // 3. 10 Lenguas de fuego 3D curvas esculpidas y grandes (forked_tongues)
        // ---------------------------------------------------------------------
        constexpr int TONGUE_COUNT = 10;
        for (int i = 0; i < TONGUE_COUNT; ++i) {
            const float fi = static_cast<float>(i);
            const float h1 = gx_hash11(seed + fi * 4.71f + 3.0f);
            const float h2 = gx_hash11(seed + fi * 9.13f + 7.0f);
            const float cycle = gx_fract(age * (2.10f + 0.75f * h1) + fi / static_cast<float>(TONGUE_COUNT));
            const float zStart = cycle * range * 0.34f;
            const float tLen = range * (0.58f + 0.30f * h2) * (0.45f + 0.55f * headExtent);
            if (zStart > headExtent * range || zStart + tLen < tailCutoff * range) continue;

            const float spreadYaw   = (h1 - 0.5f) * 2.0f * halfAngleRad * 0.82f;
            const float spreadPitch = (h2 - 0.5f) * 0.30f;
            const float tAlpha = gx_smoothstep(0.0f, 0.10f, cycle) * (1.0f - gx_smoothstep(0.72f, 1.0f, cycle)) * overallAlpha;
            if (tAlpha <= 0.02f) continue;

            glm::mat4 tMat = coneBasis;
            tMat = glm::translate(tMat, glm::vec3(0.0f, 0.0f, zStart));
            tMat = glm::rotate(tMat, spreadYaw, glm::vec3(0.0f, 1.0f, 0.0f));
            tMat = glm::rotate(tMat, spreadPitch, glm::vec3(1.0f, 0.0f, 0.0f));
            tMat = glm::rotate(tMat, age * (4.2f + 2.8f * h2) + fi * 1.1f, glm::vec3(0.0f, 0.0f, 1.0f));
            tMat = glm::scale(tMat, glm::vec3(maxHalfWidth * 0.72f, maxHalfHeight * 0.82f, tLen));

            renderer.submit(
                m_dragonTongueMesh,
                m_whiteMaterial,
                tMat,
                glm::vec4(age, cycle * 0.75f, h1, 0.94f * tAlpha),
                KIND_DRAGON_TONGUE, false
            );
        }

        // ---------------------------------------------------------------------
        // 4. 26 Penachos densos de llamas turbulentas (bellows_fire) llenando el cono
        // ---------------------------------------------------------------------
        constexpr int PLUME_COUNT = 26;
        for (int i = 0; i < PLUME_COUNT; ++i) {
            const float fi = static_cast<float>(i);
            const float h1 = gx_hash11(seed + 41.0f + fi * 5.37f);
            const float h2 = gx_hash11(seed + 83.0f + fi * 8.71f);
            const float h3 = gx_hash11(seed + 127.0f + fi * 11.19f);
            const float cycle = gx_fract(age * (2.25f + 0.65f * h1) + fi / static_cast<float>(PLUME_COUNT));
            if (cycle > headExtent || cycle < tailCutoff) continue;

            const float zDist = cycle * range * 1.02f;
            const float coneW = (0.20f + zDist * std::tan(halfAngleRad)) * 0.86f;
            const float coneH = (0.20f + cycle * maxHalfHeight) * 0.85f;
            const float latX  = (h2 * 2.0f - 1.0f) * coneW + std::sin(age * 11.0f + fi) * 0.18f * cycle;
            const float latY  = (h3 * 2.0f - 1.0f) * coneH + cycle * 0.22f;
            const glm::vec3 pPos = origin + forward * zDist + right * latX + up * latY;

            const float pSize = (0.72f + 1.55f * cycle) * (0.80f + 0.45f * h1);
            const float pAlpha = gx_smoothstep(0.0f, 0.10f, cycle) * (1.0f - gx_smoothstep(0.65f, 1.0f, cycle)) * overallAlpha;
            if (pAlpha <= 0.02f) continue;

            renderer.submit(
                m_fireFlameMesh,
                m_whiteMaterial,
                makeRotatedBillboardMatrix(pPos, camRight, camUp, camForward, pSize, h2 * GX_TAU + age * 5.5f),
                glm::vec4(1.0f, 0.94f - 0.58f * cycle, 0.48f * (1.0f - cycle), 0.88f * pAlpha),
                KIND_FIRE_FLAME
            );
        }

        // ---------------------------------------------------------------------
        // 5. 10 Trazos estirados de alta presion (jet_spit de Flamethrower) + 22 brasas/chispas
        // ---------------------------------------------------------------------
        constexpr int JET_STREAKS = 10;
        for (int i = 0; i < JET_STREAKS; ++i) {
            const float fi = static_cast<float>(i);
            const float h1 = gx_hash11(seed + 353.0f + fi * 4.91f);
            const float h2 = gx_hash11(seed + 389.0f + fi * 8.23f);
            const float cycle = gx_fract(age * (2.85f + 0.90f * h1) + fi / static_cast<float>(JET_STREAKS));
            if (cycle > headExtent + 0.06f || cycle < tailCutoff) continue;

            const float zDist = cycle * range * 1.05f;
            const float spread = (h2 * 2.0f - 1.0f) * halfAngleRad * 0.85f;
            const glm::vec3 jetDir = glm::normalize(forward * std::cos(spread) + right * std::sin(spread) + up * ((h1 - 0.5f) * 0.22f));
            const glm::vec3 jPos = origin + jetDir * zDist;
            const float jFade = gx_smoothstep(0.0f, 0.10f, cycle) * (1.0f - gx_smoothstep(0.58f, 1.0f, cycle)) * overallAlpha;
            if (jFade <= 0.02f) continue;

            renderer.submit(
                m_fireFlashMesh,
                m_whiteMaterial,
                makeAlignedBillboardMatrix(jPos, jetDir, camPos, camRight, 0.18f + 0.12f * h1, 0.85f + 0.75f * h2),
                glm::vec4(1.0f, 0.90f - 0.35f * cycle, 0.35f, 0.95f * jFade),
                KIND_FIRE_FLASH
            );
        }

        constexpr int SPARK_COUNT = 22;
        for (int i = 0; i < SPARK_COUNT; ++i) {
            const float fi = static_cast<float>(i);
            const float h1 = gx_hash11(seed + 163.0f + fi * 6.13f);
            const float h2 = gx_hash11(seed + 199.0f + fi * 10.47f);
            const float h3 = gx_hash11(seed + 241.0f + fi * 13.81f);
            const float cycle = gx_fract(age * (2.55f + 0.95f * h1) + fi / static_cast<float>(SPARK_COUNT));
            if (cycle > headExtent + 0.10f || cycle < tailCutoff) continue;

            const float zDist = cycle * range * 1.10f;
            const float coneW = (0.14f + zDist * std::tan(halfAngleRad)) * 0.95f;
            const float latX  = (h2 * 2.0f - 1.0f) * coneW + std::sin(cycle * 12.0f + fi) * 0.22f;
            const float latY  = (h3 * 2.0f - 1.0f) * maxHalfHeight * (0.30f + 0.80f * cycle) + cycle * 0.45f;
            const glm::vec3 sPos = origin + forward * zDist + right * latX + up * latY;
            const float sFade = gx_smoothstep(0.0f, 0.08f, cycle) * (1.0f - gx_smoothstep(0.55f, 1.0f, cycle)) * overallAlpha;
            if (sFade <= 0.02f) continue;

            renderer.submit(
                m_fireFlashMesh,
                m_whiteMaterial,
                makeRotatedBillboardMatrix(sPos, camRight, camUp, camForward, 0.18f + 0.18f * (1.0f - cycle), h1 * GX_TAU + age * 9.0f),
                glm::vec4(1.0f, 0.86f - 0.32f * cycle, 0.30f, 0.96f * sFade),
                KIND_FIRE_FLASH
            );
        }

        // ---------------------------------------------------------------------
        // 6. Pequenas llamas residuales en el suelo dentro de la zona afectada
        // ---------------------------------------------------------------------
        constexpr int GROUND_FLAMES = 8;
        for (int i = 0; i < GROUND_FLAMES; ++i) {
            const float fi = static_cast<float>(i);
            const float h1 = gx_hash11(seed + 421.0f + fi * 5.77f);
            const float h2 = gx_hash11(seed + 467.0f + fi * 9.31f);
            const float zNorm = 0.22f + 0.72f * h1;
            if (zNorm > headExtent) continue;
            const float zDist = zNorm * range;
            const float coneW = zDist * std::tan(halfAngleRad) * 0.78f;
            const float latX  = (h2 * 2.0f - 1.0f) * coneW;
            const glm::vec3 gfPos(origin.x + forward.x * zDist + right.x * latX, 0.32f, origin.z + forward.z * zDist + right.z * latX);
            const float flicker = 0.80f + 0.20f * std::sin(age * 18.0f + fi * 2.3f);
            const float gfAlpha = gx_smoothstep(0.08f, 0.24f, age) * (1.0f - gx_smoothstep(duration - 0.18f, duration, age));
            if (gfAlpha <= 0.02f) continue;

            renderer.submit(
                m_fireFlameMesh,
                m_whiteMaterial,
                makeRotatedBillboardMatrix(gfPos, camRight, camUp, camForward, (0.65f + 0.45f * h2) * flicker, h1 * 0.4f),
                glm::vec4(1.0f, 0.58f + 0.25f * h2, 0.14f, 0.78f * gfAlpha),
                KIND_FIRE_FLAME
            );
        }

        // ---------------------------------------------------------------------
        // 7. 14 Volutas de humo oscuro ascendente en el extremo del cono (smoke_lobes)
        // ---------------------------------------------------------------------
        constexpr int SMOKE_COUNT = 14;
        for (int i = 0; i < SMOKE_COUNT; ++i) {
            const float fi = static_cast<float>(i);
            const float h1 = gx_hash11(seed + 283.0f + fi * 7.29f);
            const float h2 = gx_hash11(seed + 317.0f + fi * 12.11f);
            const float cycle = gx_fract(age * (1.25f + 0.50f * h1) + fi / static_cast<float>(SMOKE_COUNT));
            const float zNorm = 0.48f + cycle * 0.65f;
            if (zNorm > headExtent + 0.18f) continue;

            const float zDist = zNorm * range;
            const float coneW = zDist * std::tan(halfAngleRad) * 1.02f;
            const float latX  = (h2 * 2.0f - 1.0f) * coneW;
            const float latY  = 0.28f + cycle * (maxHalfHeight * 1.45f);
            const glm::vec3 smPos = origin + forward * zDist + right * latX + up * latY;
            const float smAlpha = gx_smoothstep(0.0f, 0.20f, cycle) * (1.0f - gx_smoothstep(0.55f, 1.0f, cycle)) * (0.50f + 0.50f * overallAlpha);
            if (smAlpha <= 0.015f) continue;

            renderer.submit(
                m_fireSmokeMesh,
                m_whiteMaterial,
                makeRotatedBillboardMatrix(smPos, camRight, camUp, camForward, 1.15f + cycle * 1.75f, h1 * GX_TAU + age * 1.3f),
                glm::vec4(0.24f - 0.07f * cycle, 0.19f - 0.05f * cycle, 0.20f, 0.44f * smAlpha),
                KIND_FIRE_SMOKE
            );
        }

        // ---------------------------------------------------------------------
        // 8. 3 Luces dinamicas calidas potentes a lo largo de la llamarada
        // ---------------------------------------------------------------------
        const float lightPulse = 0.88f + 0.12f * std::sin(age * 20.0f + seed);
        renderer.submitLight({
            origin + forward * (range * 0.18f),
            range * 1.6f,
            glm::vec3(1.0f, 0.76f, 0.28f),
            3.6f * lightPulse * activeEmit
        });
        renderer.submitLight({
            origin + forward * (range * 0.55f),
            range * 1.8f,
            glm::vec3(1.0f, 0.52f, 0.14f),
            3.4f * lightPulse * overallAlpha
        });
        renderer.submitLight({
            origin + forward * (range * 0.92f),
            range * 1.6f,
            glm::vec3(1.0f, 0.36f, 0.08f),
            2.6f * lightPulse * overallAlpha
        });
    }
}

void IceLanceVFX::submitArcaneNova(
    Renderer& renderer,
    const std::vector<std::vector<Entidad>>& combatFrames,
    int currentFrame,
    const glm::vec3& camPos,
    const glm::vec3& camRight,
    const glm::vec3& camUp,
    const glm::vec3& camForward,
    double timeSeconds) const
{
    if (m_fireOrbMesh == INVALID_MESH || m_fireDecalMesh == INVALID_MESH ||
        m_fireFlashMesh == INVALID_MESH || m_arcaneTorusMesh == INVALID_MESH)
        return;

    for (const Entidad& e : combatFrames[currentFrame]) {
        if (!e.isArcaneNova)
            continue;

        const float age = static_cast<float>(e.animationAge >= 0.0 ? e.animationAge : timeSeconds);
        const float duration = static_cast<float>(e.zoneDuration > 0.25 ? e.zoneDuration : 1.65);
        const float progress = gx_clamp(age / duration, 0.0f, 1.0f);
        if (progress >= 1.0f)
            continue;

        // Radio dinamico leido de la hitbox esferica real (db/spells.json -> Entidad::zoneRadius)
        const float radius = (e.zoneRadius > 0.1f)
            ? e.zoneRadius
            : ((e.transform.scale.x > 0.1f) ? e.transform.scale.x : 5.0f);
        const float seed = static_cast<float>((e.poolIndex >= 0 ? e.poolIndex * 53 : 29) % 997)
            + gx_hash11(e.transform.pos.x * 11.3f + e.transform.pos.z * 17.9f) * 37.0f;

        const glm::vec3 groundCenter(e.transform.pos.x, 0.035f, e.transform.pos.z);
        const glm::vec3 burstCenter(e.transform.pos.x, (std::max)(e.transform.pos.y, 0.95f), e.transform.pos.z);

        // Tiempos de las 5 fases sincronizadas con la duracion real de la zona:
        // 1) Carga/circulo rapido (0..chargeEnd) -> 2) Liberacion y domos 3D -> 3) Ondas -> 4) Particulas -> 5) Disipacion
        const float chargeEnd = (std::min)(0.16f, duration * 0.12f);
        const float burstAge  = age - chargeEnd;

        // ---------------------------------------------------------------------
        // 1. Circulo magico procedural con anillos contrarrotantes, hexagrama y runas
        //    Orientado siempre sobre el terreno (XZ), ajustado al radio logico real
        // ---------------------------------------------------------------------
        {
            const float circleGrow = 1.0f - std::pow(1.0f - gx_smoothstep(0.0f, chargeEnd * 1.15f, age), 3.0f);
            const float circleFade = (1.0f - gx_smoothstep(0.68f, 1.0f, progress));
            const float circlePulse = (burstAge < 0.0f)
                ? gx_smoothstep(0.0f, chargeEnd, age)
                : (1.0f - gx_smoothstep(0.0f, 0.35f, burstAge)) * 1.25f + 0.25f * (0.5f + 0.5f * std::sin(age * 9.0f));
            const float circleDiameter = radius * 2.04f * (0.35f + 0.65f * circleGrow);

            glm::mat4 circleMat = glm::translate(glm::mat4(1.0f), groundCenter);
            circleMat = glm::scale(circleMat, glm::vec3(circleDiameter));
            renderer.submit(
                m_fireDecalMesh,
                m_whiteMaterial,
                circleMat,
                glm::vec4(age, circlePulse, gx_fract(seed * 0.17f), 0.94f * circleFade),
                KIND_ARCANE_CIRCLE, false
            );
        }

        // ---------------------------------------------------------------------
        // 2. Fase de acumulacion rapida (convergencia de energia hacia el nucleo)
        // ---------------------------------------------------------------------
        if (age < chargeEnd + 0.08f) {
            const float cU = gx_clamp(age / (std::max)(chargeEnd, 0.02f), 0.0f, 1.0f);
            const float cAlpha = gx_smoothstep(0.0f, 0.25f, cU) * (1.0f - gx_smoothstep(chargeEnd, chargeEnd + 0.08f, age));
            if (cAlpha > 0.01f) {
                // Nucleo violeta-blanco acumulando energia
                glm::mat4 coreMat = glm::translate(glm::mat4(1.0f), burstCenter);
                coreMat = glm::scale(coreMat, glm::vec3((0.35f + 0.95f * cU)));
                renderer.submit(
                    m_fireOrbMesh,
                    m_whiteMaterial,
                    coreMat,
                    glm::vec4(age, 0.0f, 0.0f, 0.90f * cAlpha),
                    KIND_ARCANE_DOME, false
                );

                // 16 motas espirales convergiendo hacia el centro
                constexpr int CONVERGE_COUNT = 16;
                for (int i = 0; i < CONVERGE_COUNT; ++i) {
                    const float fi = static_cast<float>(i);
                    const float h1 = gx_hash11(seed + fi * 3.17f);
                    const float h2 = gx_hash11(seed + fi * 7.41f);
                    const float ang = (fi / static_cast<float>(CONVERGE_COUNT)) * GX_TAU + cU * 4.2f + h1 * 1.4f;
                    const float dist = radius * (0.78f - 0.72f * cU) * (0.65f + 0.35f * h2);
                    const float yOff = (h2 - 0.35f) * 1.6f * (1.0f - cU);
                    const glm::vec3 mPos = burstCenter + glm::vec3(std::cos(ang) * dist, yOff, std::sin(ang) * dist);
                    renderer.submit(
                        m_fireFlashMesh,
                        m_whiteMaterial,
                        makeRotatedBillboardMatrix(mPos, camRight, camUp, camForward, 0.42f + 0.30f * cU, ang),
                        glm::vec4(0.82f, 0.52f, 1.00f, 0.92f * cAlpha),
                        KIND_ARCANE_GLOW
                    );
                }
            }
        }

        // ---------------------------------------------------------------------
        // 3. Liberacion principal: Destello estelar + 3 domos/esferas 3D concentricas
        // ---------------------------------------------------------------------
        if (burstAge >= 0.0f) {
            const float burstDur = (std::max)(duration - chargeEnd, 0.45f);
            const float bProg = gx_clamp(burstAge / burstDur, 0.0f, 1.0f);

            // 3.1 Destello estelar blanco-violeta (adaptado de Flash en magic_arcane_burst.tscn)
            const float flashLife = 0.42f;
            if (burstAge < flashLife) {
                const float fU = burstAge / flashLife;
                const float fCurve = (fU < 0.25f)
                    ? glm::mix(0.45f, 1.0f, fU / 0.25f)
                    : glm::mix(1.0f, 0.65f, (fU - 0.25f) / 0.75f);
                const float fAlpha = (1.0f - gx_smoothstep(0.28f, 1.0f, fU));
                renderer.submit(
                    m_fireFlashMesh,
                    m_whiteMaterial,
                    makeRotatedBillboardMatrix(burstCenter, camRight, camUp, camForward, radius * 1.45f * fCurve, seed + burstAge * 1.8f),
                    glm::vec4(0.88f, 0.66f, 1.00f, 0.98f * fAlpha),
                    KIND_ARCANE_GLOW
                );
            }

            // 3.2 Tres capas 3D concentricas de energia arcana llenando el volumen real de la hitbox
            const float domeLife = (std::min)(burstDur * 0.78f, 1.05f);
            if (burstAge < domeLife) {
                const float dU = burstAge / domeLife;
                const float easeOut = 1.0f - std::pow(1.0f - gx_clamp(dU * 1.45f, 0.0f, 1.0f), 3.0f);
                const float dFade = 1.0f - gx_smoothstep(0.32f, 1.0f, dU);

                // Capa 1: Nucleo interno blanco-lavanda muy luminoso
                if (dU < 0.68f) {
                    const float innerFade = 1.0f - gx_smoothstep(0.18f, 0.68f, dU);
                    const float rIn = radius * (0.14f + 0.46f * easeOut);
                    glm::mat4 mIn = glm::translate(glm::mat4(1.0f), burstCenter);
                    mIn = glm::rotate(mIn, burstAge * 3.8f + seed, glm::vec3(0.2f, 1.0f, 0.1f));
                    mIn = glm::scale(mIn, glm::vec3(rIn, rIn * 0.85f, rIn));
                    renderer.submit(
                        m_fireOrbMesh,
                        m_whiteMaterial,
                        mIn,
                        glm::vec4(age, 0.0f, dU * 0.85f, 0.90f * innerFade),
                        KIND_ARCANE_DOME, false
                    );
                }

                // Capa 2: Esfera principal violeta-magenta expansiva
                {
                    const float rMid = radius * (0.18f + 0.74f * easeOut);
                    glm::mat4 mMid = glm::translate(glm::mat4(1.0f), burstCenter);
                    mMid = glm::rotate(mMid, -burstAge * 2.4f + seed * 1.7f, glm::vec3(0.0f, 1.0f, 0.25f));
                    mMid = glm::scale(mMid, glm::vec3(rMid, rMid * 0.82f, rMid));
                    renderer.submit(
                        m_fireOrbMesh,
                        m_whiteMaterial,
                        mMid,
                        glm::vec4(age, 0.5f, dU, 0.84f * dFade),
                        KIND_ARCANE_DOME, false
                    );
                }

                // Capa 3: Envoltura exterior azul electrico-violeta cubriendo todo el radio de dano
                {
                    const float rOut = radius * (0.22f + 0.80f * std::pow(dU, 0.52f));
                    glm::mat4 mOut = glm::translate(glm::mat4(1.0f), burstCenter);
                    mOut = glm::rotate(mOut, burstAge * 1.9f + seed * 2.3f, glm::vec3(0.15f, 1.0f, -0.2f));
                    mOut = glm::scale(mOut, glm::vec3(rOut, rOut * 0.76f, rOut));
                    renderer.submit(
                        m_fireOrbMesh,
                        m_whiteMaterial,
                        mOut,
                        glm::vec4(age, 1.0f, dU, 0.68f * dFade),
                        KIND_ARCANE_DOME, false
                    );
                }
            }

            // -----------------------------------------------------------------
            // 4. Ondas expansivas: 2 anillos en el suelo + 2 ondas toroidales 3D
            // -----------------------------------------------------------------
            // 4.1 Onda horizontal principal sobre el terreno (GroundRing de magic_arcane_burst.tscn)
            const float gRing1Life = 0.85f;
            if (burstAge < gRing1Life) {
                const float w1 = burstAge / gRing1Life;
                const float exp1 = 0.14f + 0.94f * std::pow(w1, 0.55f);
                const float fade1 = (1.0f - gx_smoothstep(0.45f, 1.0f, w1));
                glm::mat4 rm1 = glm::translate(glm::mat4(1.0f), groundCenter + glm::vec3(0.0f, 0.025f, 0.0f));
                rm1 = glm::rotate(rm1, burstAge * 1.2f + seed, glm::vec3(0.0f, 1.0f, 0.0f));
                rm1 = glm::scale(rm1, glm::vec3(radius * 2.15f * exp1));
                renderer.submit(
                    m_fireDecalMesh,
                    m_whiteMaterial,
                    rm1,
                    glm::vec4(w1, gx_fract(seed * 0.31f), 0.0f, 0.94f * fade1),
                    KIND_ARCANE_RING, false
                );
            }

            // 4.2 Segunda onda horizontal escalonada en azul electrico
            if (burstAge >= 0.11f && burstAge < 1.08f) {
                const float w2 = (burstAge - 0.11f) / 0.97f;
                const float exp2 = 0.12f + 1.04f * std::pow(w2, 0.62f);
                const float fade2 = (1.0f - gx_smoothstep(0.40f, 1.0f, w2));
                glm::mat4 rm2 = glm::translate(glm::mat4(1.0f), groundCenter + glm::vec3(0.0f, 0.055f, 0.0f));
                rm2 = glm::rotate(rm2, -burstAge * 1.5f + seed, glm::vec3(0.0f, 1.0f, 0.0f));
                rm2 = glm::scale(rm2, glm::vec3(radius * 2.25f * exp2));
                renderer.submit(
                    m_fireDecalMesh,
                    m_whiteMaterial,
                    rm2,
                    glm::vec4(w2, gx_fract(seed * 0.73f), 1.0f, 0.78f * fade2),
                    KIND_ARCANE_RING, false
                );
            }

            // 4.3 Ondas energeticas tridimensionales (toros 3D visibles desde cualquier angulo de camara)
            const float torusLife = 0.82f;
            if (burstAge < torusLife) {
                const float tU = burstAge / torusLife;
                const float tRad = radius * (0.16f + 0.88f * std::pow(tU, 0.56f));
                const float tThick = (1.15f - 0.55f * tU);
                const float tFade = 1.0f - gx_smoothstep(0.35f, 1.0f, tU);

                // Toro horizontal 3D a altura media
                glm::mat4 tm1 = glm::translate(glm::mat4(1.0f), burstCenter);
                tm1 = glm::rotate(tm1, burstAge * 2.6f + seed, glm::vec3(0.0f, 1.0f, 0.0f));
                tm1 = glm::scale(tm1, glm::vec3(tRad, tRad * 0.55f * tThick, tRad));
                renderer.submit(
                    m_arcaneTorusMesh,
                    m_whiteMaterial,
                    tm1,
                    glm::vec4(age, 0.5f, tU, 0.90f * tFade),
                    KIND_ARCANE_DOME, false
                );

                // Segundo toro 3D inclinado (equivalente 3D real al UprightRing de magic_arcane_burst.tscn)
                glm::mat4 tm2 = glm::translate(glm::mat4(1.0f), burstCenter + glm::vec3(0.0f, 0.15f, 0.0f));
                tm2 = glm::rotate(tm2, 0.55f, glm::vec3(std::cos(seed), 0.0f, std::sin(seed)));
                tm2 = glm::rotate(tm2, -burstAge * 3.1f, glm::vec3(0.0f, 1.0f, 0.0f));
                tm2 = glm::scale(tm2, glm::vec3(tRad * 0.88f, tRad * 0.48f * tThick, tRad * 0.88f));
                renderer.submit(
                    m_arcaneTorusMesh,
                    m_whiteMaterial,
                    tm2,
                    glm::vec4(age, 1.0f, tU, 0.78f * tFade),
                    KIND_ARCANE_DOME, false
                );
            }

            // -----------------------------------------------------------------
            // 5. Arcos y corrientes de energia alrededor de la explosion
            // -----------------------------------------------------------------
            if (burstAge < 0.72f) {
                const float arcFade = 1.0f - gx_smoothstep(0.25f, 0.72f, burstAge);
                const float arcSpread = radius * (0.28f + 0.66f * std::pow(burstAge / 0.72f, 0.55f));
                constexpr int ARC_COUNT = 8;
                for (int i = 0; i < ARC_COUNT; ++i) {
                    const float fi = static_cast<float>(i);
                    const float h1 = gx_hash11(seed + fi * 4.31f + std::floor(burstAge * 14.0f) * 0.37f);
                    const float h2 = gx_hash11(seed + fi * 9.17f);
                    const float a1 = (fi / static_cast<float>(ARC_COUNT)) * GX_TAU + burstAge * 1.4f;
                    const float a2 = a1 + 0.65f + 0.55f * h1;
                    const glm::vec3 pA = burstCenter + glm::vec3(std::cos(a1) * arcSpread, (h2 - 0.35f) * 1.6f, std::sin(a1) * arcSpread);
                    const glm::vec3 pB = burstCenter + glm::vec3(std::cos(a2) * arcSpread, (0.5f - h1) * 1.8f, std::sin(a2) * arcSpread);
                    const glm::vec3 seg = pB - pA;
                    const float segLen = glm::length(seg);
                    if (segLen < 0.08f) continue;
                    renderer.submit(
                        m_fireFlashMesh,
                        m_whiteMaterial,
                        makeAlignedBillboardMatrix((pA + pB) * 0.5f, seg / segLen, camPos, camRight, 0.38f + 0.16f * h1, segLen * 1.12f),
                        glm::vec4(seed + fi * 13.7f + std::floor(burstAge * 18.0f), 0.30f, 0.55f, 0.88f * arcFade),
                        KIND_LIGHTNING_BOLT
                    );
                }
            }

            // -----------------------------------------------------------------
            // 6. Particulas magicas: trazos radiales, cristales 3D y orbes estelares
            // -----------------------------------------------------------------
            // 6.1 16 trazos energeticos expulsados radialmente
            if (burstAge < 0.85f) {
                const float stU = burstAge / 0.85f;
                const float stFade = 1.0f - gx_smoothstep(0.32f, 1.0f, stU);
                constexpr int STREAK_COUNT = 16;
                for (int i = 0; i < STREAK_COUNT; ++i) {
                    const float fi = static_cast<float>(i);
                    const float h1 = gx_hash11(seed + 101.0f + fi * 5.23f);
                    const float h2 = gx_hash11(seed + 137.0f + fi * 8.71f);
                    const float az = (fi / static_cast<float>(STREAK_COUNT)) * GX_TAU + h1 * 0.45f;
                    const float el = (h2 - 0.20f) * 0.95f;
                    const glm::vec3 dir = glm::normalize(glm::vec3(std::cos(az) * std::cos(el), std::sin(el), std::sin(az) * std::cos(el)));
                    const float dist = radius * (0.20f + 0.95f * std::pow(stU, 0.60f)) * (0.70f + 0.35f * h1);
                    const glm::vec3 sPos = burstCenter + dir * dist;
                    if (sPos.y < 0.10f) continue;
                    const glm::vec3 col = (i % 3 == 0)
                        ? glm::vec3(0.42f, 0.72f, 1.00f)
                        : glm::vec3(0.86f, 0.48f, 1.00f);
                    renderer.submit(
                        m_fireFlashMesh,
                        m_whiteMaterial,
                        makeAlignedBillboardMatrix(sPos, dir, camPos, camRight, 0.24f + 0.14f * h2, (0.95f + 0.75f * h1) * (1.0f - 0.35f * stU)),
                        glm::vec4(col, 0.92f * stFade),
                        KIND_ARCANE_GLOW
                    );
                }
            }

            // 6.2 14 cristales magicos 3D luminosos expulsados radialmente
            if (m_shardWedgeMesh != INVALID_MESH && burstAge < 1.25f) {
                const float crU = burstAge / 1.25f;
                const float crFade = 1.0f - gx_smoothstep(0.45f, 1.0f, crU);
                constexpr int CRYSTAL_COUNT = 14;
                for (int i = 0; i < CRYSTAL_COUNT; ++i) {
                    const float fi = static_cast<float>(i);
                    const float h1 = gx_hash11(seed + 211.0f + fi * 6.13f);
                    const float h2 = gx_hash11(seed + 257.0f + fi * 11.37f);
                    const float az = (fi / static_cast<float>(CRYSTAL_COUNT)) * GX_TAU + h1 * 0.50f;
                    const float el = 0.10f + h2 * 0.85f;
                    const glm::vec3 dir = glm::normalize(glm::vec3(std::cos(az) * std::cos(el), std::sin(el), std::sin(az) * std::cos(el)));
                    const float dist = radius * (0.18f + 0.88f * (1.0f - std::exp(-burstAge * (2.2f + h1 * 1.4f))));
                    const glm::vec3 cPos = burstCenter + dir * dist + glm::vec3(0.0f, burstAge * 0.45f, 0.0f);
                    const float cScale = (0.28f + 0.22f * h2) * (1.0f - 0.45f * crU);

                    glm::mat4 cMat = glm::translate(glm::mat4(1.0f), cPos);
                    cMat = glm::rotate(cMat, burstAge * (3.5f + 2.5f * h1) + az, glm::vec3(0.3f, 1.0f, 0.4f));
                    cMat = glm::scale(cMat, glm::vec3(cScale * 0.65f, cScale * 1.65f, cScale * 0.65f));
                    renderer.submit(
                        m_shardWedgeMesh,
                        m_whiteMaterial,
                        cMat,
                        glm::vec4(age, (i % 2 == 0) ? 0.5f : 1.0f, crU * 0.65f, 0.92f * crFade),
                        KIND_ARCANE_DOME, false
                    );
                }
            }

            // 6.3 24 orbes estelares y chispas magicas (adaptado de Orbs en magic_arcane_burst.tscn)
            if (burstAge < burstDur) {
                constexpr int ORB_COUNT = 24;
                for (int i = 0; i < ORB_COUNT; ++i) {
                    const float fi = static_cast<float>(i);
                    const float h1 = gx_hash11(seed + 307.0f + fi * 4.87f);
                    const float h2 = gx_hash11(seed + 353.0f + fi * 9.29f);
                    const float h3 = gx_hash11(seed + 401.0f + fi * 13.11f);
                    const float oLife = (std::min)(burstDur, 1.35f) * (0.72f + 0.28f * h1);
                    if (burstAge > oLife) continue;
                    const float oU = burstAge / oLife;
                    const float oFade = 1.0f - gx_smoothstep(0.38f, 1.0f, oU);
                    const float az = h1 * GX_TAU;
                    const float el = (h2 - 0.25f) * 1.35f;
                    const glm::vec3 dir = glm::normalize(glm::vec3(std::cos(az) * std::cos(el), std::sin(el), std::sin(az) * std::cos(el)));
                    // Velocidad amortiguada + ligera flotacion ascendente (gravity = (0, 0.4, 0))
                    const float spd = (2.4f + 4.4f * h3) * (radius / 5.0f);
                    const float damp = 1.8f + 1.4f * h2;
                    const float dist = spd * (1.0f - std::exp(-damp * burstAge)) / damp;
                    glm::vec3 oPos = burstCenter + dir * dist;
                    oPos.y += 0.35f * burstAge * burstAge + 0.45f * burstAge;
                    if (oPos.y < 0.12f) oPos.y = 0.12f;

                    const float oSize = (0.34f + 0.36f * h3) * (0.75f + 0.45f * (1.0f - oU));
                    const glm::vec3 oCol = (i % 3 == 0)
                        ? glm::vec3(0.45f, 0.78f, 1.00f)
                        : ((i % 3 == 1) ? glm::vec3(0.84f, 0.56f, 1.00f) : glm::vec3(1.00f, 0.75f, 0.98f));
                    renderer.submit(
                        m_fireFlashMesh,
                        m_whiteMaterial,
                        makeRotatedBillboardMatrix(oPos, camRight, camUp, camForward, oSize, az + burstAge * 2.5f),
                        glm::vec4(oCol, 0.94f * oFade),
                        KIND_ARCANE_GLOW
                    );
                }
            }

            // 6.4 12 motas ascendentes residuales elevandose desde el circulo arcano durante la disipacion
            {
                constexpr int RISE_COUNT = 12;
                const float riseEnv = gx_smoothstep(0.10f, 0.35f, bProg) * (1.0f - gx_smoothstep(0.75f, 1.0f, progress));
                if (riseEnv > 0.02f) {
                    for (int i = 0; i < RISE_COUNT; ++i) {
                        const float fi = static_cast<float>(i);
                        const float h1 = gx_hash11(seed + 467.0f + fi * 5.71f);
                        const float h2 = gx_hash11(seed + 509.0f + fi * 10.13f);
                        const float ang = h1 * GX_TAU + age * 0.65f;
                        const float dist = radius * (0.20f + 0.74f * std::sqrt(h2));
                        const float yRise = 0.15f + burstAge * (1.15f + 0.95f * h1);
                        const glm::vec3 rPos = groundCenter + glm::vec3(std::cos(ang) * dist, yRise, std::sin(ang) * dist);
                        renderer.submit(
                            m_fireFlashMesh,
                            m_whiteMaterial,
                            makeRotatedBillboardMatrix(rPos, camRight, camUp, camForward, 0.26f + 0.20f * h2, ang),
                            glm::vec4(0.76f, 0.48f, 1.00f, 0.85f * riseEnv),
                            KIND_ARCANE_GLOW
                        );
                    }
                }
            }
        }

        // ---------------------------------------------------------------------
        // 7. Iluminacion puntual violeta intensa con destello inicial y decaimiento suave
        //    (OmniLight3D en magic_arcane_burst.tscn: Color(0.65, 0.4, 1.0), range ~9)
        // ---------------------------------------------------------------------
        const float lightIntensity = (burstAge < 0.0f)
            ? (2.2f * gx_smoothstep(0.0f, chargeEnd, age))
            : (6.2f * std::exp(-burstAge * 2.8f) + 1.4f * (1.0f - progress));
        renderer.submitLight({
            burstCenter + glm::vec3(0.0f, 0.35f, 0.0f),
            radius * 2.5f,
            glm::vec3(0.68f, 0.38f, 1.00f),
            lightIntensity
        });
    }
}

void IceLanceVFX::submitFrostNova(
    Renderer& renderer,
    const std::vector<std::vector<Entidad>>& combatFrames,
    int currentFrame,
    const glm::vec3& camPos,
    const glm::vec3& camRight,
    const glm::vec3& camUp,
    const glm::vec3& camForward,
    double timeSeconds) const
{
    if (m_frostQuadMesh == INVALID_MESH || m_crownSpikeMesh == INVALID_MESH ||
        m_shardWedgeMesh == INVALID_MESH || m_mistQuadMesh == INVALID_MESH ||
        m_sparkleQuadMesh == INVALID_MESH || m_fireOrbMesh == INVALID_MESH ||
        m_fireDecalMesh == INVALID_MESH || m_arcaneTorusMesh == INVALID_MESH ||
        m_fireFlashMesh == INVALID_MESH)
        return;
    (void)camPos;

    for (const Entidad& e : combatFrames[currentFrame]) {
        if (!e.isFrostNova)
            continue;

        const float age = static_cast<float>(e.animationAge >= 0.0 ? e.animationAge : timeSeconds);
        const float duration = static_cast<float>(e.zoneDuration > 0.30 ? e.zoneDuration : 2.10);
        const float progress = gx_clamp(age / duration, 0.0f, 1.0f);
        if (progress >= 1.0f)
            continue;

        // Radio dinamico leido de la hitbox esferica real (db/spells.json -> Entidad::zoneRadius)
        const float radius = (e.zoneRadius > 0.1f)
            ? e.zoneRadius
            : ((e.transform.scale.x > 0.1f) ? e.transform.scale.x : 6.0f);
        const float seed = static_cast<float>((e.poolIndex >= 0 ? e.poolIndex * 61 : 43) % 997)
            + gx_hash11(e.transform.pos.x * 13.1f + e.transform.pos.z * 19.7f) * 31.0f;

        const glm::vec3 groundCenter(e.transform.pos.x, 0.03f, e.transform.pos.z);
        const glm::vec3 burstCenter(e.transform.pos.x, (std::max)(e.transform.pos.y, 0.85f), e.transform.pos.z);

        // ---------------------------------------------------------------------
        // 1. FASE DE INICIO: Destello frio central + nucleo blanco-azulado
        // ---------------------------------------------------------------------
        if (age < 0.42f) {
            const float fU = age / 0.42f;
            const float fCurve = (fU < 0.25f)
                ? glm::mix(0.35f, 1.0f, fU / 0.25f)
                : glm::mix(1.0f, 0.55f, (fU - 0.25f) / 0.75f);
            const float fAlpha = 1.0f - gx_smoothstep(0.22f, 1.0f, fU);
            renderer.submit(
                m_fireFlashMesh,
                m_whiteMaterial,
                makeRotatedBillboardMatrix(burstCenter, camRight, camUp, camForward, radius * 1.15f * fCurve, seed + age * 2.0f),
                glm::vec4(0.68f, 0.94f, 1.00f, 0.95f * fAlpha),
                KIND_ARCANE_GLOW
            );
        }

        // Nucleo cristalino blanco-azulado + cupula 3D de hielo expansiva (KIND_FROST_NOVA_RING modo 1)
        const float domeLife = (std::min)(duration * 0.55f, 1.05f);
        if (age < domeLife) {
            const float dU = age / domeLife;
            const float easeOut = 1.0f - std::pow(1.0f - gx_clamp(dU * 1.35f, 0.0f, 1.0f), 3.0f);
            const float dFade = 1.0f - gx_smoothstep(0.30f, 1.0f, dU);
            const float domeR = radius * (0.14f + 0.82f * easeOut);

            glm::mat4 domeMat = glm::translate(glm::mat4(1.0f), groundCenter + glm::vec3(0.0f, domeR * 0.28f, 0.0f));
            domeMat = glm::rotate(domeMat, age * 1.6f + seed, glm::vec3(0.0f, 1.0f, 0.0f));
            domeMat = glm::scale(domeMat, glm::vec3(domeR, domeR * 0.65f, domeR));
            renderer.submit(
                m_fireOrbMesh,
                m_whiteMaterial,
                domeMat,
                glm::vec4(dU, gx_fract(seed * 0.19f), 1.0f, 0.76f * dFade),
                KIND_FROST_NOVA_RING, false
            );
        }

        // ---------------------------------------------------------------------
        // 2. FASE PRINCIPAL: Onda nova de escarcha en suelo (Emberflux nova.gdshader)
        //    + parche de escarcha persistente + toro 3D helado expansivo
        // ---------------------------------------------------------------------
        const float waveLife = (std::min)(duration * 0.68f, 1.35f);
        if (age < waveLife) {
            const float wU = age / waveLife;
            const float wFade = gx_smoothstep(0.0f, 0.05f, wU) * (1.0f - gx_smoothstep(0.50f, 1.0f, wU));
            glm::mat4 novaMat = glm::translate(glm::mat4(1.0f), groundCenter + glm::vec3(0.0f, 0.025f, 0.0f));
            novaMat = glm::rotate(novaMat, age * 0.45f + seed, glm::vec3(0.0f, 1.0f, 0.0f));
            novaMat = glm::scale(novaMat, glm::vec3(radius * 2.08f));
            renderer.submit(
                m_fireDecalMesh,
                m_whiteMaterial,
                novaMat,
                glm::vec4(wU, gx_fract(seed * 0.37f), 0.0f, 0.96f * wFade),
                KIND_FROST_NOVA_RING, false
            );

            // Anillo toroidal 3D de hielo expandiendose a ras de suelo con volumen real
            const float tR = radius * (0.14f + 0.88f * (1.0f - std::pow(1.0f - gx_clamp(wU * 1.3f, 0.0f, 1.0f), 3.0f)));
            const float tFade = 1.0f - gx_smoothstep(0.35f, 1.0f, wU);
            glm::mat4 torMat = glm::translate(glm::mat4(1.0f), groundCenter + glm::vec3(0.0f, 0.32f, 0.0f));
            torMat = glm::rotate(torMat, -age * 1.8f + seed, glm::vec3(0.0f, 1.0f, 0.0f));
            torMat = glm::scale(torMat, glm::vec3(tR, tR * 0.42f * (1.1f - 0.5f * wU), tR));
            renderer.submit(
                m_arcaneTorusMesh,
                m_whiteMaterial,
                torMat,
                glm::vec4(wU, gx_fract(seed * 0.53f), 1.0f, 0.86f * tFade),
                KIND_FROST_NOVA_RING, false
            );
        }

        // Parche de escarcha persistente en el suelo que se expande y luego se disipa suavemente
        {
            const float fill = gx_clamp(age / 0.45f, 0.0f, 1.0f);
            const float frostFade = 1.0f - gx_smoothstep(0.62f, 1.0f, progress);
            if (fill > 0.01f && frostFade > 0.01f) {
                const float patchRad = radius * 0.96f * std::sqrt(fill);
                glm::mat4 frostMat = glm::translate(glm::mat4(1.0f), groundCenter);
                frostMat = glm::scale(frostMat, glm::vec3(patchRad));
                renderer.submit(
                    m_frostQuadMesh,
                    m_whiteMaterial,
                    frostMat,
                    glm::vec4(fill, gx_fract(seed * 0.23f), 1.0f, 0.88f * frostFade),
                    KIND_FROST_PATCH, false
                );
            }
        }

        // ---------------------------------------------------------------------
        // 3. Doble corona radial de picos de hielo 3D (m_crownSpikeMesh, KIND_ICE_CRYSTAL)
        //    Brotan progresivamente al paso de la onda expansiva y se retraen al final
        // ---------------------------------------------------------------------
        for (int ringIdx = 0; ringIdx < 2; ++ringIdx) {
            const int spikeCount = (ringIdx == 0) ? 14 : 18;
            const float baseRingDist = radius * ((ringIdx == 0) ? 0.38f : 0.76f);
            const float baseSpikeDelay = (ringIdx == 0) ? 0.04f : 0.18f;
            const float baseSpikeHeight = (ringIdx == 0) ? 1.55f : 1.15f;

            for (int i = 0; i < spikeCount; ++i) {
                const float fi = static_cast<float>(i);
                const float h1 = gx_hash11(seed + ringIdx * 100.0f + fi * 2.13f);
                const float h2 = gx_hash11(seed + ringIdx * 100.0f + fi * 5.71f);
                const float h3 = gx_hash11(seed + ringIdx * 100.0f + fi * 9.37f);

                const float spikeAge = age - (baseSpikeDelay + h1 * 0.12f);
                if (spikeAge <= 0.0f) continue;

                const float rise = gx_overshoot(gx_clamp(spikeAge / 0.18f, 0.0f, 1.0f), 0.55f);
                const float leave = gx_smoothstep(0.60f, 0.96f, progress);
                const float shrink = 1.0f - leave;
                if (rise < 0.02f || shrink <= 0.02f) continue;

                const float ang = (fi / static_cast<float>(spikeCount)) * GX_TAU + ringIdx * 0.25f + (h2 - 0.5f) * 0.28f;
                const float rDist = baseRingDist * (0.82f + 0.30f * h2);
                const glm::vec3 outDir(std::cos(ang), 0.0f, std::sin(ang));
                const glm::vec3 spikePos = groundCenter + outDir * rDist;

                // Inclinados radialmente hacia fuera para transmitir expansion explosiva
                const glm::vec3 spikeUp = glm::normalize(glm::vec3(0.0f, 1.35f, 0.0f) + outDir * (0.85f + 0.45f * h3));
                const glm::mat3 spBasis = gx_basis_from_normal(spikeUp);

                const float hh = baseSpikeHeight * (0.72f + 0.58f * h3) * rise * shrink;
                const float rr = baseSpikeHeight * 0.24f * (0.75f + 0.45f * h1) * rise * shrink;

                glm::mat4 spMat(1.0f);
                spMat[0] = glm::vec4(spBasis[0] * rr, 0.0f);
                spMat[1] = glm::vec4(spBasis[1] * hh, 0.0f);
                spMat[2] = glm::vec4(spBasis[2] * rr, 0.0f);
                spMat[3] = glm::vec4(spikePos, 1.0f);
                renderer.submit(
                    m_crownSpikeMesh,
                    m_whiteMaterial,
                    spMat,
                    glm::vec4(0.84f, h1, 1.0f, 1.0f - leave * 0.85f),
                    KIND_ICE_CRYSTAL
                );
            }
        }

        // ---------------------------------------------------------------------
        // 4. 24 Shards / fragmentos de hielo 3D expulsados radialmente con gravedad y rebote
        // ---------------------------------------------------------------------
        if (age < 1.55f) {
            constexpr int SHARD_COUNT = 24;
            constexpr float GRAV = 11.5f;
            for (int i = 0; i < SHARD_COUNT; ++i) {
                const float fi = static_cast<float>(i);
                const float h1 = gx_hash11(seed + 211.0f + fi * 3.47f);
                const float h2 = gx_hash11(seed + 263.0f + fi * 7.19f);
                const float h3 = gx_hash11(seed + 317.0f + fi * 11.53f);

                const float sLife = 0.85f + 0.65f * h1;
                if (age > sLife) continue;
                const float sU = age / sLife;
                const float sFade = 1.0f - gx_smoothstep(0.55f, 1.0f, sU);

                const float az = (fi / static_cast<float>(SHARD_COUNT)) * GX_TAU + (h2 - 0.5f) * 0.40f;
                const float vHoriz = (3.4f + 5.2f * h2) * (radius / 6.0f);
                const float vVert0 = 3.2f + 4.8f * h3;
                const float tBounce = (2.0f * vVert0) / GRAV;
                float py = 0.25f;
                if (age <= tBounce) {
                    py = 0.25f + vVert0 * age - 0.5f * GRAV * age * age;
                } else {
                    const float t2 = age - tBounce;
                    const float vVert1 = vVert0 * 0.35f;
                    py = 0.12f + (std::max)(0.0f, vVert1 * t2 - 0.5f * GRAV * t2 * t2);
                }
                const float px = groundCenter.x + std::cos(az) * vHoriz * age;
                const float pz = groundCenter.z + std::sin(az) * vHoriz * age;
                const float sc = (0.18f + 0.18f * h3) * sFade;

                glm::mat4 shMat = glm::translate(glm::mat4(1.0f), glm::vec3(px, (std::max)(py, 0.08f), pz));
                shMat = glm::rotate(shMat, age * (6.0f + 5.0f * h1) + az, glm::vec3(0.4f, 1.0f, 0.3f));
                shMat = glm::scale(shMat, glm::vec3(sc * 0.65f, sc * 1.55f, sc * 0.65f));
                renderer.submit(
                    m_shardWedgeMesh,
                    m_whiteMaterial,
                    shMat,
                    glm::vec4(0.88f, h2, 1.0f, sFade),
                    KIND_ICE_CRYSTAL
                );
            }
        }

        // ---------------------------------------------------------------------
        // 5. Niebla / bruma fria (18 billboards) y motas heladas (26 sparkles)
        // ---------------------------------------------------------------------
        {
            constexpr int MIST_COUNT = 18;
            for (int i = 0; i < MIST_COUNT; ++i) {
                const float fi = static_cast<float>(i);
                const float h1 = gx_hash11(seed + 409.0f + fi * 4.17f);
                const float h2 = gx_hash11(seed + 457.0f + fi * 8.63f);
                const float mLife = duration * (0.72f + 0.28f * h1);
                if (age > mLife) continue;
                const float mU = age / mLife;
                const float mFade = gx_smoothstep(0.0f, 0.16f, mU) * (1.0f - gx_smoothstep(0.45f, 1.0f, mU));
                const float ang = (fi / static_cast<float>(MIST_COUNT)) * GX_TAU + h2 * 0.55f;
                const float dist = radius * (0.15f + 0.85f * std::pow(mU, 0.55f)) * (0.72f + 0.35f * h1);
                const float yPos = 0.35f + mU * (1.35f + 0.95f * h2);
                const glm::vec3 mPos = groundCenter + glm::vec3(std::cos(ang) * dist, yPos, std::sin(ang) * dist);
                const float mSize = (1.15f + 1.45f * mU) * (0.78f + 0.45f * h2);
                renderer.submit(
                    m_mistQuadMesh,
                    m_whiteMaterial,
                    makeRotatedBillboardMatrix(mPos, camRight, camUp, camForward, mSize, ang + age * 0.7f),
                    glm::vec4(0.80f, h1, 1.0f, 0.52f * mFade),
                    KIND_COLD_MIST
                );
            }

            constexpr int SPARK_COUNT = 26;
            for (int i = 0; i < SPARK_COUNT; ++i) {
                const float fi = static_cast<float>(i);
                const float h1 = gx_hash11(seed + 521.0f + fi * 5.29f);
                const float h2 = gx_hash11(seed + 577.0f + fi * 9.83f);
                const float h3 = gx_hash11(seed + 613.0f + fi * 13.41f);
                const float spLife = duration * (0.65f + 0.35f * h1);
                if (age > spLife) continue;
                const float spU = age / spLife;
                const float twinkle = 0.55f + 0.45f * std::sin(age * 11.0f + fi * 2.3f);
                const float spFade = gx_smoothstep(0.0f, 0.12f, spU) * (1.0f - gx_smoothstep(0.55f, 1.0f, spU)) * twinkle;
                const float ang = h1 * GX_TAU + age * 0.35f;
                const float dist = radius * (0.12f + 0.88f * std::pow(spU, 0.50f)) * (0.55f + 0.50f * h2);
                const float yPos = 0.25f + h3 * 1.45f + spU * 1.25f;
                const glm::vec3 spPos = groundCenter + glm::vec3(std::cos(ang) * dist, yPos, std::sin(ang) * dist);
                const float spSize = (0.24f + 0.26f * h3) * (1.0f - 0.35f * spU);
                renderer.submit(
                    m_sparkleQuadMesh,
                    m_whiteMaterial,
                    makeRotatedBillboardMatrix(spPos, camRight, camUp, camForward, spSize, ang),
                    glm::vec4(0.88f, 0.97f, 1.00f, 0.92f * spFade),
                    KIND_SPARKLE
                );
            }
        }

        // ---------------------------------------------------------------------
        // 6. Luz puntual fria suave con pico inicial y decaimiento progresivo
        // ---------------------------------------------------------------------
        const float lightIntensity = 5.4f * std::exp(-age * 2.4f) + 1.2f * (1.0f - progress);
        renderer.submitLight({
            burstCenter + glm::vec3(0.0f, 0.35f, 0.0f),
            radius * 2.4f,
            glm::vec3(0.45f, 0.86f, 1.00f),
            lightIntensity
        });
    }
}

void IceLanceVFX::submitArcaneRayCastAndFlight(
    Renderer& renderer,
    const std::vector<std::vector<Entidad>>& combatFrames,
    int currentFrame,
    const glm::vec3& camPos,
    const glm::vec3& camRight,
    const glm::vec3& camUp,
    const glm::vec3& camForward,
    double timeSeconds) const
{
    if (m_arcaneBoltCoreMesh == INVALID_MESH || m_arcaneHelixMesh == INVALID_MESH ||
        m_fireFlashMesh == INVALID_MESH || m_fireDecalMesh == INVALID_MESH)
        return;

    constexpr int TRAIL_TICKS = 28;
    const int minFrame = (std::max)(0, currentFrame - TRAIL_TICKS);

    for (const Entidad& e : combatFrames[currentFrame]) {
        if (!e.isArcaneRay)
            continue;

        const float age = static_cast<float>(e.animationAge >= 0.0 ? e.animationAge : timeSeconds);
        const float seed = static_cast<float>((e.poolIndex >= 0 ? e.poolIndex * 67 : 31) % 997);

        // Reconstruir trayectoria historica real del proyectil (soporta gravedad, curvas y rebotes)
        std::vector<glm::vec3> history;
        history.reserve(TRAIL_TICKS + 1);
        glm::vec3 launchPos = e.transform.pos;
        int firstSeenFrame = currentFrame;
        for (int f = currentFrame; f >= minFrame; --f) {
            bool found = false;
            for (const Entidad& he : combatFrames[f]) {
                if (he.isArcaneRay && he.poolIndex == e.poolIndex) {
                    history.push_back(he.transform.pos);
                    launchPos = he.transform.pos;
                    firstSeenFrame = f;
                    found = true;
                    break;
                }
            }
            if (!found && f < currentFrame) break;
        }
        // Direccion real de desplazamiento
        glm::vec3 fwd(0.0f, 0.0f, 1.0f);
        if (history.size() >= 2) {
            const glm::vec3 d = history[0] - history[1];
            if (glm::length(d) > 0.0005f) fwd = glm::normalize(d);
        } else {
            const float yaw = e.transform.rot.y;
            fwd = glm::normalize(glm::vec3(std::sin(yaw), 0.0f, std::cos(yaw)));
        }

        // Base ortonormal orientada en la direccion del movimiento (+Z = fwd)
        const glm::vec3 upHint = (std::abs(fwd.y) > 0.92f) ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
        const glm::vec3 rightAxis = glm::normalize(glm::cross(upHint, fwd));
        const glm::vec3 upAxis    = glm::normalize(glm::cross(fwd, rightAxis));
        glm::mat4 orientMat(1.0f);
        orientMat[0] = glm::vec4(rightAxis, 0.0f);
        orientMat[1] = glm::vec4(upAxis, 0.0f);
        orientMat[2] = glm::vec4(fwd, 0.0f);
        orientMat[3] = glm::vec4(e.transform.pos, 1.0f);

        // Escala adaptada al collider del proyectil
        const float grow = gx_overshoot(gx_clamp(age / 0.08f, 0.0f, 1.0f), 0.35f);
        const float baseScale = (std::max)(0.85f, e.transform.scale.x * 1.95f) * grow;
        const float pulse = 0.5f + 0.5f * std::sin(age * 24.0f + seed);

        // ---------------------------------------------------------------------
        // 1. Efecto breve de lanzamiento en el origen (castAge < 0.35 s)
        // ---------------------------------------------------------------------
        if (age < 0.35f && firstSeenFrame >= minFrame) {
            const float cU = age / 0.35f;
            const float cFade = 1.0f - gx_smoothstep(0.18f, 1.0f, cU);
            // Destello violeta en el origen
            renderer.submit(
                m_fireFlashMesh,
                m_whiteMaterial,
                makeRotatedBillboardMatrix(launchPos, camRight, camUp, camForward, 1.55f * (0.45f + 0.75f * cU), seed + age * 4.0f),
                glm::vec4(0.84f, 0.50f, 1.00f, 0.95f * cFade),
                KIND_ARCANE_GLOW
            );
            // Pequeno circulo magico perpendicular a la direccion de disparo
            glm::mat4 castRingMat(1.0f);
            castRingMat[0] = glm::vec4(rightAxis * (1.35f * (0.35f + 0.75f * cU)), 0.0f);
            castRingMat[1] = glm::vec4(fwd * (1.35f * (0.35f + 0.75f * cU)), 0.0f);
            castRingMat[2] = glm::vec4(upAxis * (1.35f * (0.35f + 0.75f * cU)), 0.0f);
            castRingMat[3] = glm::vec4(launchPos + fwd * 0.08f, 1.0f);
            renderer.submit(
                m_fireDecalMesh,
                m_whiteMaterial,
                castRingMat,
                glm::vec4(age * 1.8f, 1.0f - cU, gx_fract(seed * 0.19f), 0.92f * cFade),
                KIND_ARCANE_CIRCLE, false
            );
            // 10 particulas convergiendo rapidamente hacia el origen
            if (age < 0.22f) {
                const float cvU = age / 0.22f;
                constexpr int CONV = 10;
                for (int i = 0; i < CONV; ++i) {
                    const float fi = static_cast<float>(i);
                    const float a = (fi / static_cast<float>(CONV)) * GX_TAU + cvU * 5.0f + seed;
                    const float r = 0.95f * (1.0f - cvU);
                    const glm::vec3 p = launchPos + (rightAxis * std::cos(a) + upAxis * std::sin(a)) * r;
                    renderer.submit(
                        m_fireFlashMesh,
                        m_whiteMaterial,
                        makeRotatedBillboardMatrix(p, camRight, camUp, camForward, 0.24f * (1.0f - 0.5f * cvU), a),
                        glm::vec4(0.55f, 0.78f, 1.00f, 0.90f * (1.0f - cvU)),
                        KIND_ARCANE_GLOW
                    );
                }
            }
        }

        // ---------------------------------------------------------------------
        // 2. Nucleo 3D alargado de energia arcana + destello frontal
        // ---------------------------------------------------------------------
        {
            glm::mat4 coreMat = glm::rotate(orientMat, age * 6.5f + seed, glm::vec3(0.0f, 0.0f, 1.0f));
            coreMat = glm::scale(coreMat, glm::vec3(baseScale * 0.95f, baseScale * 0.95f, baseScale * 1.25f));
            renderer.submit(
                m_arcaneBoltCoreMesh,
                m_whiteMaterial,
                coreMat,
                glm::vec4(age, pulse, gx_fract(seed * 0.17f), 0.96f),
                KIND_ARCANE_RAY_CORE, false
            );

            // Halo estelar incandescente en la cabeza del proyectil
            renderer.submit(
                m_fireFlashMesh,
                m_whiteMaterial,
                makeRotatedBillboardMatrix(e.transform.pos + fwd * (0.28f * baseScale), camRight, camUp, camForward, 1.18f * baseScale * (0.90f + 0.18f * pulse), age * 5.0f + seed),
                glm::vec4(0.86f, 0.55f, 1.00f, 0.88f),
                KIND_ARCANE_GLOW
            );
        }

        // ---------------------------------------------------------------------
        // 3. 4 Capas exteriores de bandas helicoidales 3D contrarrotantes
        //    (2 horarias + 2 antihorarias a distintas velocidades, radios y colores)
        // ---------------------------------------------------------------------
        struct HelixSpec { float speed; float phase; float radScale; float lenScale; float colorMode; float alpha; };
        const HelixSpec helices[4] = {
            { +12.0f, 0.0f,          0.95f, 1.15f, 0.15f, 0.94f }, // interior magenta
            { +12.0f, GX_PI,         0.95f, 1.15f, 0.85f, 0.88f }, // interior violeta opuesta
            {  -8.5f, GX_PI * 0.5f,  1.28f, 1.32f, 0.50f, 0.86f }, // exterior azul electrico antihoraria
            {  -8.5f, GX_PI * 1.5f,  1.28f, 1.32f, 0.15f, 0.82f }  // exterior magenta antihoraria
        };
        for (int h = 0; h < 4; ++h) {
            const HelixSpec& hs = helices[h];
            glm::mat4 hMat = glm::rotate(orientMat, age * hs.speed + hs.phase + seed * 0.3f, glm::vec3(0.0f, 0.0f, 1.0f));
            hMat = glm::scale(hMat, glm::vec3(baseScale * hs.radScale, baseScale * hs.radScale, baseScale * hs.lenScale));
            renderer.submit(
                m_arcaneHelixMesh,
                m_whiteMaterial,
                hMat,
                glm::vec4(age, hs.colorMode, gx_fract(seed * 0.13f + h * 0.27f), hs.alpha),
                KIND_ARCANE_RAY_HELIX, false
            );
        }

        // 3 pequenos arcos de energia magenta-violeta chisporroteando alrededor del nucleo
        for (int a = 0; a < 3; ++a) {
            const float fa = static_cast<float>(a);
            const float stepT = std::floor(age * 20.0f);
            const float h1 = gx_hash11(seed + fa * 7.13f + stepT * 0.37f);
            const float h2 = gx_hash11(seed + fa * 11.41f + stepT * 0.61f);
            const float ang1 = h1 * GX_TAU;
            const float ang2 = ang1 + 1.4f + h2 * 1.2f;
            const float rr = 0.42f * baseScale;
            const glm::vec3 pA = e.transform.pos + fwd * (0.35f * baseScale) + (rightAxis * std::cos(ang1) + upAxis * std::sin(ang1)) * rr;
            const glm::vec3 pB = e.transform.pos - fwd * (0.65f * baseScale) + (rightAxis * std::cos(ang2) + upAxis * std::sin(ang2)) * (rr * 1.2f);
            const glm::vec3 seg = pB - pA;
            const float len = glm::length(seg);
            if (len < 0.05f) continue;
            renderer.submit(
                m_fireFlashMesh,
                m_whiteMaterial,
                makeAlignedBillboardMatrix((pA + pB) * 0.5f, seg / len, camPos, camRight, 0.22f * baseScale, len * 1.15f),
                glm::vec4(seed + fa * 19.0f + stepT, 0.32f, 0.45f, 0.82f),
                KIND_LIGHTNING_BOLT
            );
        }

        // ---------------------------------------------------------------------
        // 4. Estela larga siguiendo la trayectoria historica real + espirales + motas
        // ---------------------------------------------------------------------
        const int histCount = static_cast<int>(history.size());
        for (int i = 1; i < histCount; ++i) {
            const float u = static_cast<float>(i) / static_cast<float>((std::max)(histCount - 1, 1)); // 0 = cabeza, 1 = cola
            const glm::vec3 p0 = history[i - 1];
            const glm::vec3 p1 = history[i];
            const glm::vec3 seg = p0 - p1;
            const float segLen = glm::length(seg);
            if (segLen < 0.002f) continue;
            const glm::vec3 segDir = seg / segLen;

            // Cinta central brillante que se afina progresivamente hacia la cola (glyphlux_bolt.gdshader)
            const float width = (0.48f * baseScale) * std::pow(1.0f - u, 1.15f) * (0.88f + 0.12f * std::sin(u * 22.0f - age * 26.0f));
            const float alpha = (1.0f - gx_smoothstep(0.10f, 1.0f, u)) * 0.86f;
            const glm::vec3 trailCol = glm::mix(glm::vec3(0.95f, 0.78f, 1.00f), glm::vec3(0.48f, 0.16f, 0.95f), u);
            renderer.submit(
                m_fireFlashMesh,
                m_whiteMaterial,
                makeAlignedBillboardMatrix((p0 + p1) * 0.5f, segDir, camPos, camRight, width, segLen * 1.55f),
                glm::vec4(trailCol, alpha),
                KIND_ARCANE_GLOW
            );

            // Trazos espirales y particulas magicas desprendiendose cada 2 muestras
            if (i % 2 == 0) {
                const float h1 = gx_hash11(seed + static_cast<float>(currentFrame - i) * 3.17f);
                const float h2 = gx_hash11(seed + static_cast<float>(currentFrame - i) * 7.91f);
                const glm::vec3 sUp = (std::abs(segDir.y) > 0.92f) ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
                const glm::vec3 sRight = glm::normalize(glm::cross(sUp, segDir));
                const glm::vec3 sOrtho = glm::normalize(glm::cross(segDir, sRight));

                // Pequena espiral orbitando la estela
                const float spAng = u * 14.0f - age * 12.0f + seed;
                const float spRad = (0.18f + 0.36f * u) * baseScale;
                const glm::vec3 spPos = p1 + (sRight * std::cos(spAng) + sOrtho * std::sin(spAng)) * spRad;
                const glm::vec3 spCol = (i % 4 == 0) ? glm::vec3(0.32f, 0.68f, 1.00f) : glm::vec3(0.86f, 0.42f, 1.00f);
                renderer.submit(
                    m_fireFlashMesh,
                    m_whiteMaterial,
                    makeRotatedBillboardMatrix(spPos, camRight, camUp, camForward, (0.28f + 0.16f * h1) * (1.0f - 0.55f * u) * baseScale, spAng),
                    glm::vec4(spCol, (1.0f - u) * 0.84f),
                    KIND_ARCANE_GLOW
                );

                // Fragmento / chispa desprendida con deriva radial
                const float driftAng = h1 * GX_TAU;
                const float driftR = (0.15f + u * (0.55f + 0.45f * h2)) * baseScale;
                const glm::vec3 mPos = p1 + (sRight * std::cos(driftAng) + sOrtho * std::sin(driftAng)) * driftR + glm::vec3(0.0f, u * 0.35f, 0.0f);
                renderer.submit(
                    m_fireFlashMesh,
                    m_whiteMaterial,
                    makeRotatedBillboardMatrix(mPos, camRight, camUp, camForward, (0.18f + 0.16f * h2) * (1.0f - u * 0.6f), driftAng),
                    glm::vec4(0.92f, 0.70f, 1.00f, (1.0f - u) * 0.80f),
                    KIND_ARCANE_GLOW
                );
            }
        }

        // ---------------------------------------------------------------------
        // 5. Luz puntual violeta acompanando al proyectil
        // ---------------------------------------------------------------------
        renderer.submitLight({
            e.transform.pos,
            6.5f,
            glm::vec3(0.62f, 0.28f, 1.00f),
            2.4f * (0.88f + 0.12f * pulse)
        });
    }
}

void IceLanceVFX::submitArcaneRayImpact(
    Renderer& renderer,
    const ImpactVFX& impact,
    float age,
    bool isBounceOnly,
    const glm::vec3& camPos,
    const glm::vec3& camRight,
    const glm::vec3& camUp,
    const glm::vec3& camForward) const
{
    if (m_fireOrbMesh == INVALID_MESH || m_fireDecalMesh == INVALID_MESH ||
        m_fireFlashMesh == INVALID_MESH || m_arcaneTorusMesh == INVALID_MESH)
        return;

    const float duration = isBounceOnly ? 0.40f : ((impact.duration > 0.2f) ? impact.duration : 1.40f);
    const float progress = gx_clamp(age / duration, 0.0f, 1.0f);
    if (progress >= 1.0f) return;

    const glm::vec3 normal = (glm::length(impact.normal) > 0.001f)
        ? glm::normalize(impact.normal)
        : glm::vec3(0.0f, 1.0f, 0.0f);
    const float scaleMult = isBounceOnly ? 0.48f : 1.0f;
    const float alphaMult = isBounceOnly ? 0.72f : 1.0f;
    const float seed = static_cast<float>((impact.startTick * 71) % 997)
        + gx_hash11(impact.position.x * 13.3f + impact.position.z * 21.7f) * 43.0f;
    const glm::vec3 center = impact.position + normal * (0.18f * scaleMult);

    // 1. Destello inicial blanco-violeta (0..0.18 s)
    if (age < 0.18f) {
        const float fU = age / 0.18f;
        const float fFade = (1.0f - fU) * (1.0f - fU);
        renderer.submit(
            m_fireFlashMesh,
            m_whiteMaterial,
            makeRotatedBillboardMatrix(center, camRight, camUp, camForward, (2.2f + fU * 2.4f) * scaleMult, seed + age * 6.0f),
            glm::vec4(0.95f, 0.80f, 1.00f, 0.98f * fFade * alphaMult),
            KIND_ARCANE_GLOW
        );
    }

    // 2. Nucleo 3D compacto de energia arcana expansiva (mas contenido que arcane_nova)
    if (age < 0.58f) {
        const float eU = age / 0.58f;
        const float easeOut = 1.0f - std::pow(1.0f - eU, 3.0f);
        const float eFade = 1.0f - gx_smoothstep(0.28f, 1.0f, eU);
        const float r = (0.30f + 1.38f * easeOut) * scaleMult;
        glm::mat4 orbMat = glm::translate(glm::mat4(1.0f), center);
        orbMat = glm::rotate(orbMat, age * 4.5f + seed, glm::vec3(0.2f, 1.0f, 0.3f));
        orbMat = glm::scale(orbMat, glm::vec3(r));
        renderer.submit(
            m_fireOrbMesh,
            m_whiteMaterial,
            orbMat,
            glm::vec4(age, 0.5f, eU, 0.88f * eFade * alphaMult),
            KIND_ARCANE_DOME, false
        );
    }

    // 3. Onda expansiva 3D toroidal en el punto de impacto + doble anillo en el suelo (sin planos flotantes)
    if (age < 0.55f) {
        const float tU = age / 0.55f;
        const float easeOut = 1.0f - std::pow(1.0f - tU, 3.0f);
        const float tFade = 1.0f - gx_smoothstep(0.25f, 1.0f, tU);
        const float tR = (0.28f + 1.75f * easeOut) * scaleMult;
        glm::mat4 torMat = glm::translate(glm::mat4(1.0f), center);
        torMat = glm::rotate(torMat, 0.45f, glm::vec3(std::cos(seed), 0.0f, std::sin(seed)));
        torMat = glm::rotate(torMat, age * 5.0f, glm::vec3(0.0f, 1.0f, 0.0f));
        torMat = glm::scale(torMat, glm::vec3(tR, tR * 0.45f * (1.1f - 0.5f * tU), tR));
        renderer.submit(
            m_arcaneTorusMesh,
            m_whiteMaterial,
            torMat,
            glm::vec4(age, 1.0f, tU, 0.85f * tFade * alphaMult),
            KIND_ARCANE_DOME, false
        );
    }

    glm::vec3 decalBasePos(0.0f);
    glm::mat3 decalBasis(1.0f);
    glm::vec3 decalNormal(0.0f, 1.0f, 0.0f);
    const bool hasGroundDecal = resolveImpactDecalSurface(impact.position, normal, 0.0f, decalBasePos, decalBasis, decalNormal);

    if (hasGroundDecal) {
        // Anillo principal + eco retardado (tecnica sg_ring de glyphlux_bolt.gdshader)
        if (age < 0.55f) {
            const float w1 = age / 0.55f;
            const float r1 = (0.55f + 3.25f * (1.0f - std::pow(1.0f - w1, 3.0f))) * scaleMult;
            const float f1 = 1.0f - gx_smoothstep(0.32f, 1.0f, w1);
            renderer.submit(
                m_fireDecalMesh,
                m_whiteMaterial,
                makeAxisAlignedMatrix(decalBasePos + decalNormal * 0.045f, decalNormal, r1),
                glm::vec4(w1, gx_fract(seed * 0.31f), 0.0f, 0.92f * f1 * alphaMult),
                KIND_ARCANE_RING, false
            );
        }
        if (!isBounceOnly && age > 0.09f && age < 0.68f) {
            const float w2 = (age - 0.09f) / 0.59f;
            const float r2 = (0.45f + 2.65f * (1.0f - std::pow(1.0f - w2, 3.0f))) * scaleMult;
            const float f2 = 1.0f - gx_smoothstep(0.28f, 1.0f, w2);
            renderer.submit(
                m_fireDecalMesh,
                m_whiteMaterial,
                makeAxisAlignedMatrix(decalBasePos + decalNormal * 0.065f, decalNormal, r2),
                glm::vec4(w2, gx_fract(seed * 0.67f), 1.0f, 0.72f * f2 * alphaMult),
                KIND_ARCANE_RING, false
            );
        }
        // Sello runico temporal compacto en el suelo (solo en impacto definitivo)
        if (!isBounceOnly && age < 1.25f) {
            const float ruU = age / 1.25f;
            const float ruGrow = 1.0f - std::pow(1.0f - gx_smoothstep(0.0f, 0.14f, ruU), 3.0f);
            const float ruFade = 1.0f - gx_smoothstep(0.48f, 1.0f, ruU);
            renderer.submit(
                m_fireDecalMesh,
                m_whiteMaterial,
                makeAxisAlignedMatrix(decalBasePos + decalNormal * 0.025f, decalNormal, 2.55f * (0.45f + 0.55f * ruGrow)),
                glm::vec4(age * 1.4f, 1.0f - ruU, gx_fract(seed * 0.23f), 0.84f * ruFade),
                KIND_ARCANE_CIRCLE, false
            );
        }
    }

    // 4. Pequenos arcos magicos chisporroteando alrededor del impacto
    if (!isBounceOnly && age < 0.48f) {
        const float aFade = 1.0f - gx_smoothstep(0.18f, 0.48f, age);
        const float stepT = std::floor(age * 18.0f);
        constexpr int ARC_COUNT = 5;
        for (int i = 0; i < ARC_COUNT; ++i) {
            const float fi = static_cast<float>(i);
            const float h1 = gx_hash11(seed + fi * 4.71f + stepT * 0.43f);
            const float h2 = gx_hash11(seed + fi * 9.13f);
            const float ang = (fi / static_cast<float>(ARC_COUNT)) * GX_TAU + h1 * 0.8f;
            const glm::vec3 dir = glm::normalize(glm::vec3(std::cos(ang), (h2 - 0.2f) * 1.1f, std::sin(ang)));
            const glm::vec3 pA = center + dir * (0.25f + age * 0.8f);
            const glm::vec3 pB = center + dir * (1.15f + age * 1.9f);
            const glm::vec3 seg = pB - pA;
            const float len = glm::length(seg);
            if (len < 0.05f) continue;
            renderer.submit(
                m_fireFlashMesh,
                m_whiteMaterial,
                makeAlignedBillboardMatrix((pA + pB) * 0.5f, seg / len, camPos, camRight, 0.24f, len * 1.15f),
                glm::vec4(seed + fi * 13.0f + stepT, 0.34f, 0.50f, 0.88f * aFade),
                KIND_LIGHTNING_BOLT
            );
        }
    }

    // 5. Fragmentos radiales de energia + cristales 3D + particulas residuales
    const int streakCount = isBounceOnly ? 6 : 10;
    if (age < 0.62f) {
        const float sU = age / 0.62f;
        const float sFade = 1.0f - gx_smoothstep(0.25f, 1.0f, sU);
        for (int i = 0; i < streakCount; ++i) {
            const float fi = static_cast<float>(i);
            const float h1 = gx_hash11(seed + 101.0f + fi * 5.31f);
            const float h2 = gx_hash11(seed + 151.0f + fi * 9.47f);
            const glm::vec3 dir = sampleDirectionInCone(i, normal, 150.0f, seed + 23.0f);
            const float dist = (0.22f + (1.85f + 1.25f * h1) * std::pow(sU, 0.58f)) * scaleMult;
            const glm::vec3 p = center + dir * dist;
            const glm::vec3 col = (i % 3 == 0) ? glm::vec3(0.38f, 0.72f, 1.00f) : glm::vec3(0.88f, 0.48f, 1.00f);
            renderer.submit(
                m_fireFlashMesh,
                m_whiteMaterial,
                makeAlignedBillboardMatrix(p, dir, camPos, camRight, (0.16f + 0.10f * h2) * scaleMult, (0.62f + 0.45f * h1) * (1.0f - 0.35f * sU) * scaleMult),
                glm::vec4(col, 0.92f * sFade * alphaMult),
                KIND_ARCANE_GLOW
            );
        }
    }

    if (!isBounceOnly && m_shardWedgeMesh != INVALID_MESH && age < 0.95f) {
        const float cU = age / 0.95f;
        const float cFade = 1.0f - gx_smoothstep(0.45f, 1.0f, cU);
        constexpr int CRYS = 8;
        for (int i = 0; i < CRYS; ++i) {
            const float fi = static_cast<float>(i);
            const float h1 = gx_hash11(seed + 211.0f + fi * 6.17f);
            const float h2 = gx_hash11(seed + 263.0f + fi * 10.73f);
            const glm::vec3 dir = sampleDirectionInCone(i, normal, 145.0f, seed + 59.0f);
            const float dist = (0.18f + (1.65f + 1.10f * h1) * (1.0f - std::exp(-age * 3.2f)));
            glm::vec3 cPos = center + dir * dist + glm::vec3(0.0f, age * 0.35f, 0.0f);
            const float sc = (0.18f + 0.14f * h2) * cFade;
            glm::mat4 cMat = glm::translate(glm::mat4(1.0f), cPos);
            cMat = glm::rotate(cMat, age * (5.5f + 4.0f * h1) + fi, glm::vec3(0.4f, 1.0f, 0.3f));
            cMat = glm::scale(cMat, glm::vec3(sc * 0.65f, sc * 1.55f, sc * 0.65f));
            renderer.submit(
                m_shardWedgeMesh,
                m_whiteMaterial,
                cMat,
                glm::vec4(age, (i % 2 == 0) ? 0.5f : 1.0f, cU * 0.6f, 0.90f * cFade),
                KIND_ARCANE_DOME, false
            );
        }
    }

    // Particulas residuales flotando suavemente hacia arriba
    const int moteCount = isBounceOnly ? 5 : 14;
    for (int i = 0; i < moteCount; ++i) {
        const float fi = static_cast<float>(i);
        const float h1 = gx_hash11(seed + 311.0f + fi * 4.37f);
        const float h2 = gx_hash11(seed + 359.0f + fi * 8.91f);
        const float mLife = duration * (0.68f + 0.32f * h1);
        if (age > mLife) continue;
        const float mU = age / mLife;
        const float mFade = (1.0f - gx_smoothstep(0.35f, 1.0f, mU)) * alphaMult;
        const glm::vec3 dir = sampleDirectionInCone(i, normal, 165.0f, seed + 97.0f);
        const float dist = (0.20f + (1.55f + 1.25f * h2) * (1.0f - std::exp(-age * 2.6f))) * scaleMult;
        glm::vec3 mPos = center + dir * dist;
        mPos.y += age * (0.55f + 0.55f * h1);
        if (mPos.y < 0.08f) mPos.y = 0.08f;
        const glm::vec3 col = (i % 3 == 0) ? glm::vec3(0.42f, 0.76f, 1.00f) : glm::vec3(0.86f, 0.54f, 1.00f);
        renderer.submit(
            m_fireFlashMesh,
            m_whiteMaterial,
            makeRotatedBillboardMatrix(mPos, camRight, camUp, camForward, (0.22f + 0.18f * h2) * (1.0f - 0.45f * mU) * scaleMult, fi + age * 3.0f),
            glm::vec4(col, 0.90f * mFade),
            KIND_ARCANE_GLOW
        );
    }

    // 6. Luz puntual violeta intensa de corta duracion
    const float lightI = (isBounceOnly ? 2.6f : 5.2f) * std::exp(-age * 4.8f);
    if (lightI > 0.05f) {
        renderer.submitLight({
            center,
            isBounceOnly ? 5.5f : 9.0f,
            glm::vec3(0.68f, 0.34f, 1.00f),
            lightI
        });
    }
}

