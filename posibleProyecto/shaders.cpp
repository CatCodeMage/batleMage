#include "shaders.h"
#include "PointShadowMap.h"
#include "Renderer.h"

// Incluye adaptaciones a GLSL 330 core de los shaders procedurales de:
// - GLACILUX Lite — Copyright (c) 2026 gennai (MIT License)
// - Stylized Projectiles VFX (Fire: sp_orb, sp_add, sp_mix, sp_trail_add, sp_decal) — Copyright (c) 2026 REEBOO Labs

const char* vertexSrc = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec2 aUV;
layout (location = 3) in mat4 iModel;     // ocupa las locations 3, 4, 5 y 6
layout (location = 7) in vec4 iColor;
layout (location = 8) in float iKind;
uniform mat4 uViewProj;
uniform vec3 uCamPos;
uniform vec3 uCamRight;
uniform vec3 uCamUp;
out vec3 vWorldPos;
out vec3 vLocalPos;
out vec3 vNormal;
out vec2 vUV;
out vec4 vColor;
flat out float vKind;
void main() {
    vec3 localPos = aPos;
    // Billboarding dinamico por camara en GPU (Opcion A: conserva instancing y calcula cada vista sin duplicar CPU)
    // iModel[0][3] == 0.0 -> geometria 3D / decals en suelo (sin cambios)
    // iModel[0][3] == 1.0 -> billboard libre o rotado en plano de camara (cos*size en [1][3], sin*size en [2][3])
    // iModel[0][3] == 2.0 -> billboard alineado a eje 3D (axis en [1].xyz, length en [1][3], width en [2][3])
    float bbMode = iModel[0][3];
    if (bbMode > 0.5 && bbMode < 1.5) {
        vec3 center = iModel[3].xyz;
        float c = iModel[1][3];
        float s = iModel[2][3];
        float sz = length(vec2(c, s));
        vec3 right = uCamRight * c + uCamUp * s;
        vec3 up    = -uCamRight * s + uCamUp * c;
        vec3 fwd   = normalize(cross(uCamRight, uCamUp));
        vec3 wPos  = center + right * localPos.x + up * localPos.y + fwd * (localPos.z * sz);
        vWorldPos  = wPos;
        vLocalPos  = localPos;
        vNormal    = normalize(right * aNormal.x + up * aNormal.y + fwd * aNormal.z);
        vUV        = aUV;
        vColor     = iColor;
        vKind      = iKind;
        gl_Position = uViewProj * vec4(wPos, 1.0);
        return;
    }
    if (bbMode > 1.5) {
        vec3 center = iModel[3].xyz;
        vec3 axis   = iModel[1].xyz;
        float len   = iModel[1][3];
        float width = iModel[2][3];
        vec3 toCam  = uCamPos - center;
        float dCam  = length(toCam);
        toCam = (dCam > 0.0001) ? (toCam / dCam) : vec3(0.0, 0.0, 1.0);
        vec3 side   = cross(axis, toCam);
        float sLen  = length(side);
        side = (sLen > 0.0001) ? (side / sLen) : uCamRight;
        vec3 fwd    = cross(side, axis);
        vec3 wPos   = center + side * (localPos.x * width) + axis * (localPos.y * len) + fwd * (localPos.z * width);
        vWorldPos   = wPos;
        vLocalPos   = localPos;
        vNormal     = normalize(side * aNormal.x + axis * aNormal.y + fwd * aNormal.z);
        vUV         = aUV;
        vColor      = iColor;
        vKind       = iKind;
        gl_Position = uViewProj * vec4(wPos, 1.0);
        return;
    }
    // Deformacion dinamica de vertices para el tornado (vKind 22 = cuerpo embudo, 23 = bandas helicoidales)
    // Adaptado de whiteT.tres (wobble lateral en S + ondulacion radial ascendente)
    if (iKind > 21.5 && iKind < 23.5) {
        float t = iColor.r;
        float wobbleAmp = iColor.g;
        float h = clamp(localPos.y, 0.0, 1.0);
        float breathMask = smoothstep(0.0, 0.18, h) * smoothstep(1.0, 0.78, h);
        float radialWave = sin(12.0 * h - t * 5.2) * 0.08 * breathMask;
        localPos.xz *= (1.0 + radialWave);
        float swayMask = smoothstep(0.0, 0.32, h);
        localPos.x += sin(4.4 * h - t * 3.8) * wobbleAmp * swayMask;
        localPos.z += cos(3.8 * h - t * 3.3) * wobbleAmp * 0.78 * swayMask;
    }
    // Deformacion dinamica de vertices para el cono de llamas del meteorito (vKind 26 = machConeVert)
    if (iKind > 25.5 && iKind < 26.5) {
        float t = iColor.r;
        float tailMask = smoothstep(0.02, 0.78, aUV.y);
        float flutter = sin(localPos.x * 4.5 + localPos.z * 4.5 - t * 14.0) * 0.14 * tailMask;
        localPos += aNormal * flutter;
        float whip = aUV.y * aUV.y * 0.28;
        localPos.x += sin(aUV.y * 5.5 - t * 14.0) * whip;
        localPos.y += cos(aUV.y * 4.8 - t * 12.5) * whip;
    }
    // Deformacion dinamica de vertices para el aliento de dragon (vKind 31 = cono de fuego, 32 = lenguas 3D)
    if (iKind > 30.5 && iKind < 32.5) {
        float t = iColor.r;
        float distMask = smoothstep(0.03, 0.70, aUV.y);
        float turb = sin(aUV.y * 12.5 - t * 22.0 + aUV.x * 12.56637) * 0.22 * distMask;
        localPos += aNormal * turb;
        localPos.x += sin(aUV.y * 8.2 - t * 18.0) * 0.18 * distMask;
        localPos.y += cos(aUV.y * 7.4 - t * 16.0) * 0.14 * distMask;
    }
    // Deformacion dinamica de vertices para la cupula/esfera arcana 3D (vKind 34 = arcane_nova dome/torus)
    if (iKind > 33.5 && iKind < 34.5) {
        float t = iColor.r;
        float pulse = sin(localPos.x * 5.2 + localPos.y * 6.4 - t * 14.0)
                    * cos(localPos.z * 5.8 - localPos.y * 4.2 + t * 11.0);
        float ripple = sin(length(localPos.xz) * 9.0 - t * 18.0) * 0.045;
        localPos += aNormal * (pulse * 0.075 + ripple);
    }
    // Deformacion dinamica de vertices para el rayo arcano (vKind 38 = nucleo alargado, 39 = bandas helicoidales 3D)
    if (iKind > 37.5 && iKind < 39.5) {
        float t = iColor.r;
        if (iKind < 38.5) {
            float w = sin(localPos.z * 9.5 - t * 22.0 + localPos.x * 5.0) * 0.055;
            localPos += aNormal * w;
        } else {
            float env = smoothstep(0.0, 0.15, aUV.y) * smoothstep(1.0, 0.80, aUV.y);
            float flutter = sin(aUV.y * 14.0 - t * 24.0 + iColor.b * 6.28318) * 0.065 * env;
            localPos += aNormal * flutter;
        }
    }
    vec4 world = iModel * vec4(localPos, 1.0);
    vWorldPos = world.xyz;
    vLocalPos = localPos;
    vNormal = mat3(iModel) * aNormal;
    vUV = aUV;
    vColor = iColor;
    vKind = iKind;
    gl_Position = uViewProj * world;
})";

static const char* fragmentSrc = R"(
in vec3 vWorldPos;
in vec3 vLocalPos;
in vec3 vNormal;
in vec4 vColor;
in vec2 vUV;
flat in float vKind;
uniform sampler2D uAlbedo;
uniform vec4  uAlbedoColor;
uniform vec3  uEmissive;
uniform vec3 uCamPos;
uniform float uRoughness;
uniform float uMetallic;
uniform float uOpacity;
uniform bool uAlphaMask;
uniform int  uNumLights;
uniform vec4 uLights[2 * MAX_LIGHTS];   // [2*i] = pos.xyz + alcance ; [2*i+1] = color.rgb + intensidad

//Uniforms de sombras
uniform int uShadowsEnabled;
uniform int uShadowSlotForLight[MAX_LIGHTS];
uniform float uShadowFarPlanes[MAX_SHADOW_LIGHTS];

out vec4 FragColor;

// --- Ruido procedural GLACILUX (Copyright (c) 2026 gennai, MIT License) ---
float gx_hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.x, p.y, p.x) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

float gx_hash13(vec3 p) {
    vec3 p3 = fract(p * 0.1031);
    p3 += dot(p3, p3.zyx + 31.32);
    return fract((p3.x + p3.y) * p3.z);
}

vec2 gx_hash22(vec2 p) {
    vec3 p3 = fract(vec3(p.x, p.y, p.x) * vec3(0.1031, 0.1030, 0.0973));
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.xx + p3.yz) * p3.zy);
}

float gx_vnoise2(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = gx_hash12(i);
    float b = gx_hash12(i + vec2(1.0, 0.0));
    float c = gx_hash12(i + vec2(0.0, 1.0));
    float d = gx_hash12(i + vec2(1.0, 1.0));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

float gx_fbm2(vec2 p, int octaves) {
    float sum = 0.0;
    float amp = 0.5;
    float norm = 0.0;
    for (int o = 0; o < 5; o++) {
        if (o >= octaves) break;
        sum += gx_vnoise2(p) * amp;
        norm += amp;
        p *= 2.02;
        amp *= 0.5;
    }
    return sum / max(norm, 0.0001);
}

float gx_ridged2(vec2 p, int octaves) {
    float sum = 0.0;
    float amp = 0.5;
    float norm = 0.0;
    for (int o = 0; o < 5; o++) {
        if (o >= octaves) break;
        float n = 1.0 - abs(gx_vnoise2(p) * 2.0 - 1.0);
        sum += n * n * amp;
        norm += amp;
        p *= 2.13;
        amp *= 0.5;
    }
    return sum / max(norm, 0.0001);
}

vec2 gx_voronoi2(vec2 p) {
    vec2 i = floor(p);
    vec2 f = p - i;
    float f1 = 8.0;
    float f2 = 8.0;
    for (int y = -1; y <= 1; y++) {
        for (int x = -1; x <= 1; x++) {
            vec2 g = vec2(float(x), float(y));
            vec2 o = gx_hash22(i + g);
            float d = length(g + o - f);
            if (d < f1) {
                f2 = f1;
                f1 = d;
            } else if (d < f2) {
                f2 = d;
            }
        }
    }
    return vec2(f1, f2 - f1);
}

// Calcular la visibilidad de una luz
float shadowVisibility(int lightIndex, vec3 lightPos, vec3 normal) {
    if (uShadowsEnabled == 0) return 1.0;

    int slot = uShadowSlotForLight[lightIndex];
    if (slot < 0 || slot >= MAX_SHADOW_LIGHTS) return 1.0;

    float farPlane = uShadowFarPlanes[slot];
    if (farPlane <= 0.0) return 1.0;

    vec3 lightToFrag = vWorldPos - lightPos;
    float currentDepth = length(lightToFrag);
    if (currentDepth >= farPlane) return 1.0;

    vec3 directionToLight = -lightToFrag / max(currentDepth, 0.0001);
    float angle = max(dot(normal, directionToLight), 0.0);
    float bias = max(0.01 * (1.0 - angle), 0.005);

    // Compensar la variacion de profundidad dentro de un texel, sobre todo con luces lejanas.
    float texelRadius = 1.414214 * currentDepth / float(SHADOW_MAP_RESOLUTION);
    float slope = sqrt(max(1.0 - angle * angle, 0.0)) / max(angle, 0.15);
    bias += texelRadius * slope;

	float storedDistance = readShadowDepth(slot, lightToFrag) * farPlane;

	if (currentDepth - bias > storedDistance)
		return 0.0;

	return 1.0;
}

const vec3 ICE_BODY  = vec3(0.21, 0.47, 0.76);
const vec3 ICE_FROST = vec3(0.85, 0.94, 1.00);
const vec3 ICE_GLOW  = vec3(0.55, 0.85, 1.00);
const vec3 ICE_MIST  = vec3(0.74, 0.83, 0.92);

// --- Voronoi 2D para grietas volcanicas y crater (adaptado de Meteor Strike, 00GameDevs, MIT) ---
float mt_voronoiEdge(vec2 x) {
    vec2 n = floor(x);
    vec2 f = fract(x);
    float md1 = 8.0;
    float md2 = 8.0;
    for (int j = -1; j <= 1; j++) {
        for (int i = -1; i <= 1; i++) {
            vec2 g = vec2(float(i), float(j));
            vec2 o = gx_hash22(n + g);
            vec2 r = g + o - f;
            float d = dot(r, r);
            if (d < md1) {
                md2 = md1;
                md1 = d;
            } else if (d < md2) {
                md2 = d;
            }
        }
    }
    return sqrt(md2) - sqrt(md1);
}

void main() {
#ifdef ASH_DISSOLVE
    float ashEdge = 0.0;
    if (uDeathDissolve > 0.0) {
        float distanceToEdge = ashDistance();
        if (distanceToEdge <= 0.0) discard;
        ashEdge = 1.0 - smoothstep(0.0, 0.057, distanceToEdge);
    }
#endif
    vec4 texColor = texture(uAlbedo, vUV);
    if (uAlphaMask && texColor.a < 0.5) discard;
    vec3 base;
    if (vKind > 0.5) {
        float c = mod(floor(vWorldPos.x) + floor(vWorldPos.z), 2.0);
        base = vec3(mix(0.25, 0.6, c)) * uAlbedoColor.rgb * vColor.rgb;
     } else {
        base = texColor.rgb * uAlbedoColor.rgb * vColor.rgb;
    }

    // kinds 38..39: rayo arcano (arcane_ray / Glyphlux Lite v1.0.2, gennai, MIT License).
    // 38: nucleo alargado 3D de energia arcana (rampa termica sg_heat de 3 pasos + Fresnel + turbulencia FBM)
    // 39: bandas helicoidales 3D contrarrotantes con filamento brillante, ruptura FBM y desvanecimiento en extremos
    if (vKind > 37.5) {
        if (vColor.a < 0.004) discard;
        // Paleta dark_violet.tres + acento azul electrico
        const vec3 AR_DEEP    = vec3(0.20, 0.04, 0.48);
        const vec3 AR_VIOLET  = vec3(0.62, 0.14, 0.92);
        const vec3 AR_MAGENTA = vec3(0.88, 0.28, 1.00);
        const vec3 AR_BLUE    = vec3(0.24, 0.62, 1.00);
        const vec3 AR_CORE    = vec3(0.98, 0.92, 1.00);
        float t = vColor.r;

        if (vKind < 38.5) {
            // 38: nucleo alargado 3D (vColor.r = age, vColor.g = pulse, vColor.b = seed)
            vec3 nrm = normalize(vNormal);
            vec3 viewDir = normalize(uCamPos - vWorldPos);
            float ndv = clamp(abs(dot(nrm, viewDir)), 0.0, 1.0);
            float fres = pow(1.0 - ndv, 2.0);
            vec2 nuv = vec2(vUV.x * 3.2 + t * 2.4, vUV.y * 4.5 - t * 5.8);
            float n1 = gx_fbm2(nuv + vec2(vColor.b * 7.0, 0.0), 3);
            float n2 = gx_fbm2(nuv * 1.8 - vec2(t * 3.1, -t * 4.2), 2);
            float churn = n1 * 0.65 + n2 * 0.35;
            // Rampa termica de 3 pasos (sg_heat): indigo profundo -> violeta-magenta -> centro blanco incandescente
            float heat = clamp(ndv * 0.85 + churn * 0.45 + vColor.g * 0.18 - fres * 0.25, 0.0, 1.0);
            vec3 c = mix(AR_DEEP, AR_VIOLET * 1.35, smoothstep(0.16, 0.52, heat));
            c = mix(c, AR_CORE * 1.95, smoothstep(0.56, 0.90, heat));
            c += mix(AR_MAGENTA, AR_BLUE, 0.40) * fres * 1.15;
            float alpha = clamp((0.68 + ndv * 0.32 + fres * 0.45) * vColor.a, 0.0, 0.98);
            FragColor = vec4(c, alpha);
            return;
        }

        // 39: banda helicoidal 3D de energia (vColor.r = age, vColor.g = colorMode 0..1, vColor.b = seed)
        float along = clamp(vUV.y, 0.0, 1.0);
        float across = abs(vUV.x * 2.0 - 1.0);
        float endFade = smoothstep(0.0, 0.14, along) * smoothstep(1.0, 0.78, along);
        float flowN = gx_fbm2(vec2(vUV.x * 2.4 + vColor.b * 5.0, along * 5.5 - t * 7.2), 3);
        float thread = 1.0 - smoothstep(0.08, 0.55, across + (flowN - 0.5) * 0.28);
        float glow = exp(-across * 2.6) * (0.55 + 0.65 * flowN);
        float m = (thread * 0.95 + glow * 0.65) * endFade;
        float alpha = clamp(m * vColor.a, 0.0, 0.95);
        if (alpha < 0.004) discard;

        vec3 tint = (vColor.g < 0.35)
            ? AR_MAGENTA
            : ((vColor.g < 0.70) ? AR_BLUE : AR_VIOLET);
        vec3 col = mix(AR_DEEP, tint * 1.35, smoothstep(0.10, 0.55, m));
        col = mix(col, AR_CORE * 1.85, smoothstep(0.55, 0.95, thread * 0.85 + m * 0.25));
        FragColor = vec4(col, alpha);
        return;
    }

    // kind 37: explosion de hielo en area (frost_nova / Emberflux Lite nova.gdshader + frost.tres, Core Systems Asset Factory, MIT).
    // vColor.r = progress (0..1), vColor.g = seed, vColor.b = mode (0 = onda nova plana en suelo que se ahueca; 1 = cupula/toro 3D helado), vColor.a = alpha
    if (vKind > 36.5) {
        if (vColor.a < 0.004) discard;
        // Paleta oficial de Emberflux_Lite/palettes/frost.tres
        const vec3 FN_CORE = vec3(0.95, 1.00, 1.00);
        const vec3 FN_MID  = vec3(0.50, 0.84, 1.00);
        const vec3 FN_EDGE = vec3(0.16, 0.34, 0.86);
        float pr = clamp(vColor.r, 0.0, 1.0);
        float seed = vColor.g;

        if (vColor.b < 0.5) {
            // Modo 0: Onda nova de escarcha en el suelo (adaptacion directa de Emberflux nova.gdshader)
            vec2 p = vUV * 2.0 - 1.0;
            float r = length(p);
            if (r > 1.0) discard;
            float ang = atan(p.y, p.x);

            // Crecimiento rapido (easeOut) y ahuecamiento progresivo desde el centro (nova.gdshader)
            float easeOut = 1.0 - pow(1.0 - clamp(pr * 1.45, 0.0, 1.0), 3.0);
            float R = 0.12 + 0.82 * easeOut;
            float hr = R * (0.18 + 0.76 * pr);
            float hollow = smoothstep(hr - 0.13, hr + 0.09, r);

            // Picos cristalinos hexagonales + ruido polar sin costura en el borde de la onda
            float hexSpikes = pow(0.5 + 0.5 * cos(ang * 6.0 + seed * 6.28318), 3.0) * 0.045;
            float polarN = gx_fbm2(vec2(cos(ang), sin(ang)) * 3.8 + vec2(seed * 13.0, pr * 2.2), 3);
            float rPert = r - hexSpikes - (polarN - 0.5) * 0.07;

            float areaNoise = gx_ridged2(p * 3.4 + vec2(seed * 9.0, -pr * 1.8), 3);
            float fillFalloff = 1.0 - smoothstep(R - 0.14, R + 0.02, rPert);
            float fill = (0.45 + 0.75 * areaNoise) * fillFalloff * mix(1.0, hollow, smoothstep(0.12, 0.48, pr));

            // Anillo cristalino brillante en el frente expansivo
            float rimWidth = 0.075 * (1.0 - 0.35 * pr);
            float rim = exp(-pow((rPert - R) / max(rimWidth, 0.015), 2.0)) * (0.68 + 0.52 * polarN);
            // Estrella de escarcha interior sutil durante el inicio
            float star6 = pow(0.5 + 0.5 * cos(ang * 6.0), 10.0) * (1.0 - smoothstep(0.0, R, r)) * (1.0 - smoothstep(0.20, 0.65, pr)) * 0.55;

            float intensity = (fill * 0.85 + rim * 1.25 + star6) * (1.0 - smoothstep(0.92, 1.0, r));
            float a = clamp(intensity * vColor.a, 0.0, 0.96);
            if (a < 0.004) discard;

            vec3 col = mix(FN_EDGE, FN_MID, smoothstep(0.10, 0.58, intensity));
            col = mix(col, FN_CORE, smoothstep(0.52, 1.15, intensity + rim * 0.45));
            col *= 1.55;
            FragColor = vec4(col, a);
            return;
        }

        // Modo 1: Cupula / toro 3D de hielo expansivo con Fresnel y crestas cristalinas
        vec3 nrm = normalize(vNormal);
        vec3 viewDir = normalize(uCamPos - vWorldPos);
        float ndv = clamp(abs(dot(nrm, viewDir)), 0.0, 1.0);
        float fres = pow(1.0 - ndv, 2.0);
        vec3 lp = normalize(vLocalPos + vec3(0.0001));
        float az = atan(lp.z, lp.x);
        float ridge = gx_ridged2(vec2(az * 2.2 + seed * 5.0, lp.y * 4.5 - pr * 2.5), 3);
        float erosion = smoothstep(pr * 0.75, pr * 0.75 + 0.32, ridge * 0.65 + fres * 0.65 + 0.20);
        float a = clamp((fres * 0.90 + ridge * 0.40 + 0.10) * erosion * vColor.a, 0.0, 0.92);
        if (a < 0.004) discard;

        vec3 col = mix(FN_EDGE, FN_MID, clamp(0.40 + ridge * 0.60, 0.0, 1.0));
        col = mix(col, FN_CORE, clamp(fres * 0.75 + smoothstep(0.62, 0.95, ridge) * 0.55, 0.0, 1.0));
        col *= (1.45 + fres * 0.85);
        FragColor = vec4(col, a);
        return;
    }

    // kinds 33..36: explosion arcana (arcane_nova / Ember VFX 3D Lite — Arcane Burst, Inkharbor Studio).
    // 33: circulo magico procedural sobre el suelo con anillos contrarrotantes, hexagrama y runas luminosas
    // 34: esfera/cupula 3D de energia arcana + toro 3D + cristales con Fresnel, FBM y venas electricas
    // 35: onda expansiva arcana (adaptada de ember_ring.gdshader con ruido circular sin costura y estela)
    // 36: destello estelar, orbes y trazos energeticos (adaptado de ember_glow.gdshader)
    if (vKind > 32.5) {
        if (vColor.a < 0.004) discard;
        // Paleta de Gradient_snm1b (magic_arcane_burst.tscn) + acento azul electrico
        const vec3 ARC_DEEP    = vec3(0.10, 0.02, 0.25);
        const vec3 ARC_VIOLET  = vec3(0.40, 0.10, 0.86);
        const vec3 ARC_MAGENTA = vec3(0.76, 0.28, 1.00);
        const vec3 ARC_BLUE    = vec3(0.24, 0.56, 1.00);
        const vec3 ARC_WHITE   = vec3(0.98, 0.92, 1.00);

        if (vKind < 33.5) {
            // 33: circulo magico procedural en suelo (vColor.r = age, vColor.g = pulse/charge, vColor.b = seed, vColor.a = alpha)
            vec2 p = vUV * 2.0 - 1.0;
            float r = length(p);
            if (r > 1.0) discard;
            float t = vColor.r;
            float pulse = vColor.g;
            float seed = vColor.b;
            float ang = atan(p.y, p.x);

            // Anillos concentricos con ligera distorsion organica
            float wobble = (gx_fbm2(vec2(cos(ang), sin(ang)) * 3.5 + vec2(seed * 9.0, t * 1.4), 2) - 0.5) * 0.018;
            float rw = r + wobble;
            float ringOuter1 = exp(-pow((rw - 0.92) / 0.022, 2.0));
            float ringOuter2 = exp(-pow((rw - 0.82) / 0.014, 2.0));
            float ringMid    = exp(-pow((rw - 0.60) / 0.016, 2.0));
            float ringInner  = exp(-pow((rw - 0.34) / 0.015, 2.0));

            // Banda de 16 runas procedurales girando en sentido horario entre r = 0.62 y r = 0.80
            float angR = ang + t * 0.85 + seed * 6.283185;
            float sectorCount = 16.0;
            float secF = fract(angR / 6.2831853 + 1.0) * sectorCount;
            float secId = floor(secF);
            float uCell = fract(secF) * 2.0 - 1.0;          // -1..1 dentro de la celda angular
            float vCell = (r - 0.71) / 0.085;               // -1..1 dentro de la banda radial
            float inBand = step(abs(vCell), 0.95) * step(abs(uCell), 0.72);
            float hA = gx_hash12(vec2(secId + seed * 31.0, 1.7));
            float hB = gx_hash12(vec2(secId + seed * 31.0, 4.3));
            // Trazos geometricos de glifo: barra vertical, diagonal, arco y travesano segun hash determinista
            float strokeV = exp(-pow((uCell - (hA - 0.5) * 0.35) / 0.14, 2.0));
            float strokeH = exp(-pow((vCell - (hB - 0.5) * 0.55) / 0.16, 2.0)) * step(abs(uCell), 0.52);
            float diagDir = (hA > 0.5) ? 1.0 : -1.0;
            float strokeD = exp(-pow((uCell * 0.85 + vCell * 0.70 * diagDir) / 0.16, 2.0)) * step(0.30, hB);
            float strokeDot = exp(-length(vec2(uCell, vCell - 0.55)) * 6.5) * step(hA, 0.65);
            float runeGlyph = clamp(strokeV * 0.85 + strokeH * 0.80 + strokeD * 0.75 + strokeDot, 0.0, 1.0) * inBand;

            // Hexagrama / estrella arcana de 6 puntas girando en sentido antihorario (r <= 0.60)
            float angH = ang - t * 1.15;
            float star6 = 0.0;
            for (int k = 0; k < 2; ++k) {
                float aTri = angH + float(k) * 1.0471975; // 60 grados entre los dos triangulos
                float sector3 = mod(aTri + 3.14159265, 2.0943951) - 1.0471975;
                float triDist = r * cos(sector3);
                float triEdge = exp(-pow((triDist - 0.295) / 0.015, 2.0)) * step(r, 0.61);
                star6 = max(star6, triEdge);
            }
            // Rayos radiales sutiles desde el nucleo
            float spokes = pow(0.5 + 0.5 * cos(angH * 6.0), 16.0) * smoothstep(0.10, 0.35, r) * (1.0 - smoothstep(0.55, 0.82, r)) * 0.55;

            // Brillo ambiental suave en el disco interior
            float nGlow = gx_fbm2(p * 3.0 + vec2(t * 0.6, -t * 0.5), 2);
            float floorAura = (1.0 - smoothstep(0.0, 0.96, r)) * (0.16 + 0.18 * nGlow) * (0.7 + 0.6 * pulse);

            float lineMask = clamp(ringOuter1 * 1.15 + ringOuter2 * 0.75 + ringMid * 0.90 + ringInner * 0.85 + runeGlyph * 1.20 + star6 * 1.10 + spokes, 0.0, 1.5);
            float energy = clamp(lineMask + floorAura, 0.0, 1.4);
            float edgeFade = 1.0 - smoothstep(0.94, 1.0, r);
            float a = clamp(energy * edgeFade * vColor.a, 0.0, 0.96);
            if (a < 0.004) discard;

            vec3 col = mix(ARC_VIOLET, ARC_MAGENTA, clamp(lineMask * 0.75, 0.0, 1.0));
            col = mix(col, ARC_BLUE, smoothstep(0.55, 0.92, r) * 0.38);
            col = mix(col, ARC_WHITE, smoothstep(0.65, 1.25, lineMask) * (0.65 + 0.35 * pulse));
            col *= (1.35 + 0.85 * pulse);
            FragColor = vec4(col, a);
            return;
        }

        if (vKind < 34.5) {
            // 34: esfera/cupula 3D de energia arcana + toro 3D + cristales
            // vColor.r = age, vColor.g = layerMode (0=nucleo blanco-violeta, 0.5=magenta-violeta, 1.0=azul electrico), vColor.b = progress
            vec3 nrm = normalize(vNormal);
            vec3 viewDir = normalize(uCamPos - vWorldPos);
            float ndv = clamp(abs(dot(nrm, viewDir)), 0.0, 1.0);
            float fres = pow(1.0 - ndv, 2.1);

            float t = vColor.r;
            float mode = vColor.g;
            float prog = clamp(vColor.b, 0.0, 1.0);

            vec3 lp = normalize(vLocalPos + vec3(0.0001));
            float az = atan(lp.z, lp.x);
            vec2 nuv1 = vec2(az * 1.6 + t * 2.2, lp.y * 3.6 - t * 3.4);
            vec2 nuv2 = vec2(az * 2.8 - t * 3.1, lp.y * 5.2 + t * 2.1);
            float f1 = gx_fbm2(nuv1, 3);
            float f2 = gx_fbm2(nuv2 + vec2(3.7, 1.9), 2);
            float veins = smoothstep(0.42, 0.78, f1 * 0.62 + f2 * 0.52);
            float arcCrack = pow(1.0 - abs(f1 - 0.52) * 2.0, 5.0) * 0.85;

            float erosion = smoothstep(prog * 0.72, prog * 0.72 + 0.35, f1 * 0.7 + fres * 0.65 + 0.22);
            float bodyAlpha = clamp((fres * 0.92 + veins * 0.42 + arcCrack * 0.65 + 0.14 * (1.0 - mode)) * erosion * vColor.a, 0.0, 0.95);
            if (bodyAlpha < 0.004) discard;

            vec3 baseTint = (mode < 0.25)
                ? mix(ARC_MAGENTA, ARC_WHITE, 0.55)
                : ((mode < 0.75) ? mix(ARC_VIOLET, ARC_MAGENTA, 0.55) : mix(ARC_VIOLET, ARC_BLUE, 0.72));
            vec3 col = mix(ARC_DEEP, baseTint, clamp(0.45 + veins * 0.55 + fres * 0.45, 0.0, 1.0));
            col = mix(col, ARC_WHITE, clamp(fres * 0.62 + arcCrack * 0.75 + (1.0 - mode) * 0.28, 0.0, 1.0));
            col *= (1.75 + fres * 1.15);
            FragColor = vec4(col, bodyAlpha);
            return;
        }

        if (vKind < 35.5) {
            // 35: onda expansiva arcana (adaptada de ember_ring.gdshader de Inkharbor Studio)
            // vColor.r = life (0..1), vColor.g = seed, vColor.b = mode (0=violeta-magenta, 1=azul electrico)
            vec2 p = vUV * 2.0 - 1.0;
            float r = length(p);
            if (r > 1.0) discard;
            float life = clamp(vColor.r, 0.0, 1.0);
            float seed = vColor.g;
            float ang = atan(p.y, p.x);

            // Ruido circular sin costura en +-PI (tecnica directa de ember_ring.gdshader)
            float br = gx_fbm2(vec2(cos(ang), sin(ang)) * 4.5 + vec2(seed * 19.0, life * 2.4), 3);
            float brMix = mix(1.0, 0.35 + br * 1.15, 0.55);
            float ringRad = 0.80;
            float w = 0.13 * (1.0 - 0.45 * life) * (0.65 + 0.35 * brMix);
            float d = r - ringRad;
            float front = 1.0 - smoothstep(0.0, w * 0.55, d);
            float back  = exp(-max(-d, 0.0) / max(w, 0.005) * 1.55);
            float a = front * back * brMix;
            a *= (1.0 - smoothstep(0.90, 1.0, r));
            float alpha = clamp(a * vColor.a, 0.0, 0.96);
            if (alpha < 0.004) discard;

            float heat = clamp(a * 0.90 + (1.0 - life) * 0.32, 0.0, 1.0);
            vec3 midCol = mix(ARC_MAGENTA, ARC_BLUE, clamp(vColor.b, 0.0, 1.0));
            vec3 col = mix(ARC_VIOLET, midCol, smoothstep(0.15, 0.60, heat));
            col = mix(col, ARC_WHITE, smoothstep(0.58, 0.98, heat));
            col *= 2.35;
            FragColor = vec4(col, alpha);
            return;
        }

        // 36: destello estelar / orbes / trazos energeticos (adaptado de ember_glow.gdshader de Inkharbor Studio)
        // vColor.rgb = tinte arcano, vColor.a = alpha
        vec2 p = vUV * 2.0 - 1.0;
        float r = length(p);
        if (r > 1.0) discard;
        float core = exp(-pow(r / 0.26, 2.0));
        float halo = exp(-r * 2.6) * 0.85;
        float star = (exp(-abs(p.x) * 15.0) * (1.0 - smoothstep(0.0, 1.0, abs(p.y)))
                    + exp(-abs(p.y) * 15.0) * (1.0 - smoothstep(0.0, 1.0, abs(p.x)))) * 0.95;
        float m = (core + halo + star) * (1.0 - smoothstep(0.80, 1.0, r));
        float alpha = clamp(m * vColor.a, 0.0, 0.98);
        if (alpha < 0.004) discard;
        vec3 col = mix(vColor.rgb, ARC_WHITE, clamp(core * 0.65 + star * 0.35, 0.0, 1.0)) * 2.45;
        FragColor = vec4(col, alpha);
        return;
    }

    // kinds 31..32: aliento de dragon (dragon_breath / EmberForge Dragon Breath Cone + Flamethrower, RetroFleshed).
    // 31: cuerpo conico 3D denso de fuego continuo con frente de avance/retroceso y erosion luminosa
    // 32: lenguas de fuego 3D curvas esculpidas (forked_tongues) con scroll UV y borde incandescente
    if (vKind > 30.5) {
        if (vColor.a < 0.004) discard;
        const vec3 DB_CORE   = vec3(1.00, 0.99, 0.91); // #FFFCE8 nucleo blanco-amarillo muy luminoso
        const vec3 DB_YELLOW = vec3(1.00, 0.90, 0.38); // #FFE661
        const vec3 DB_ORANGE = vec3(1.00, 0.48, 0.10); // #FF7A1A
        const vec3 DB_RED    = vec3(0.90, 0.14, 0.02); // #E62405
        float t = vColor.r;

        if (vKind < 31.5) {
            // 31: cono 3D de fuego continuo y denso (vUV.x = angular, vUV.y = avance 0..1 a lo largo del cono)
            // vColor.g = headExtent (0..1 aparicion), vColor.b = tailCutoff (0..1 desaparicion)
            float z = clamp(vUV.y, 0.0, 1.0);
            float headExtent = clamp(vColor.g, 0.0, 1.15);
            float tailCutoff = clamp(vColor.b, 0.0, 1.15);

            vec2 flow = vec2(vUV.x * 3.8 + z * 1.6 - t * 1.15, z * 3.4 - t * 5.6);
            float n1 = gx_fbm2(flow * 1.9, 3);
            float n2 = gx_fbm2(vec2(vUV.x * 7.5 - z * 0.9, z * 5.8 - t * 7.8), 3);
            float tongues = 0.5 + 0.5 * sin(vUV.x * 43.9823 + n1 * 5.2 - t * 7.5);

            // Frente de avance rapido y corte de cola con lenguas irregulares
            float zNoisy = z + (n1 - 0.5) * 0.24;
            float headMask = 1.0 - smoothstep(headExtent - 0.14, headExtent + 0.04, zNoisy);
            float tailMask = smoothstep(tailCutoff - 0.05, tailCutoff + 0.18, zNoisy);
            float endFade  = smoothstep(0.0, 0.04, z) * (1.0 - smoothstep(0.84, 1.0, z));

            // Umbral bajo para volumen denso y contundente a lo largo de todo el cono
            float field = n1 * 0.52 + n2 * 0.30 + tongues * 0.28 + (1.0 - z) * 0.32;
            float erodeThresh = 0.10 + z * 0.18 + tailCutoff * 0.42;
            float d = field - erodeThresh;
            float dissolve = smoothstep(-0.06, 0.12, d);
            if (dissolve * headMask * tailMask < 0.02) discard;

            float erodeRim = smoothstep(-0.06, 0.03, d) * (1.0 - smoothstep(0.03, 0.16, d));
            vec3 nrm = normalize(vNormal);
            float ndv = clamp(abs(dot(nrm, normalize(uCamPos - vWorldPos))), 0.0, 1.0);
            float fres = pow(1.0 - ndv, 1.8);

            float heat = clamp((1.0 - z * 0.65) * 0.78 + field * 0.48 + (1.0 - fres) * 0.22, 0.0, 1.35);
            vec3 col = mix(DB_RED, DB_ORANGE, smoothstep(0.24, 0.56, heat));
            col = mix(col, DB_YELLOW, smoothstep(0.55, 0.84, heat));
            col = mix(col, DB_CORE, smoothstep(0.84, 1.12, heat));
            col += DB_ORANGE * erodeRim * 0.85;

            float alpha = clamp(dissolve * headMask * tailMask * endFade * (0.78 + 0.32 * fres) * vColor.a, 0.0, 0.96);
            if (alpha < 0.01) discard;
            FragColor = vec4(col * 1.35, alpha);
            return;
        }
        // 32: lenguas de fuego 3D esculpidas (forked_tongues)
        float u = vUV.x;
        float v = vUV.y;
        float across = 1.0 - abs(u * 2.0 - 1.0);
        float lifeErode = clamp(vColor.g, 0.0, 1.0);
        float n = gx_fbm2(vec2(u * 2.4 + t * 0.35, v * 3.8 - t * 4.8 + vColor.b * 5.0), 3);
        float d = (across * 0.82 + n * 0.55) - (0.14 + v * 0.22 + lifeErode * 0.48);
        float dissolve = smoothstep(-0.05, 0.12, d);
        float tipFade = smoothstep(0.0, 0.10, v) * (1.0 - smoothstep(0.82, 1.0, v));
        float alpha = clamp(dissolve * tipFade * vColor.a, 0.0, 0.96);
        if (alpha < 0.012) discard;

        float erodeRim = smoothstep(-0.05, 0.03, d) * (1.0 - smoothstep(0.03, 0.15, d));
        float heat = clamp((1.0 - v * 0.65) * 0.80 + across * 0.38 + n * 0.25 - lifeErode * 0.30, 0.0, 1.30);
        vec3 col = mix(DB_RED, DB_ORANGE, smoothstep(0.18, 0.50, heat));
        col = mix(col, DB_YELLOW, smoothstep(0.48, 0.78, heat));
        col = mix(col, DB_CORE, smoothstep(0.78, 1.05, heat));
        col += DB_ORANGE * erodeRim * 0.90;
        FragColor = vec4(col * 1.38, alpha);
        return;
    }

    // kinds 29..30: tormenta electrica (thunder_storm / Vortex Lightning Strike, 00GameDevs, MIT).
    // 29: vortice de nubes de tormenta superior con venas electricas
    // 30: campo electrico en el suelo con anillo de sobrecarga, red Voronoi y onda de choque
    if (vKind > 28.5) {
        if (vColor.a < 0.004) discard;
        const vec3 TH_DARK   = vec3(0.06, 0.11, 0.24);
        const vec3 TH_BLUE   = vec3(0.16, 0.47, 1.00); // #2878ff
        const vec3 TH_CYAN   = vec3(0.45, 0.88, 1.00);
        const vec3 TH_WHITE  = vec3(0.96, 0.99, 1.00);
        float t = vColor.r;
        float strike = clamp(vColor.g, 0.0, 1.5);

        vec2 p = vUV * 2.0 - 1.0;
        float r = length(p);
        if (r > 0.99) discard;
        float ang = atan(p.y, p.x);

        if (vKind < 29.5) {
            // 29: vortice de nubes cargadas en el cielo
            float swirl = ang + r * 4.2 - t * 2.2;
            vec2 suv = vec2(cos(swirl), sin(swirl)) * (r * 2.6) + vec2(t * 0.35, -t * 0.25);
            float cloud = gx_fbm2(suv * 1.8, 3);
            float veins = 1.0 - smoothstep(0.02, 0.14, mt_voronoiEdge(p * 3.8 + vec2(t * 0.6, -t * 0.4)));
            float eyeGlow = exp(-r * r * 5.2) * (0.45 + 0.85 * strike);
            float edgeFade = smoothstep(0.99, 0.32, r);
            float bodyMask = smoothstep(0.24, 0.72, cloud) * edgeFade;

            float elec = clamp(veins * (0.35 + 0.95 * strike) * smoothstep(0.92, 0.15, r) + eyeGlow, 0.0, 1.3);
            float alpha = clamp((bodyMask * 0.78 + elec * 0.62) * vColor.a, 0.0, 0.95);
            if (alpha < 0.01) discard;

            vec3 col = mix(TH_DARK, TH_BLUE * 0.65, smoothstep(0.32, 0.78, cloud));
            col = mix(col, TH_BLUE * 1.10, smoothstep(0.20, 0.55, elec));
            col = mix(col, TH_CYAN * 1.15, smoothstep(0.50, 0.85, elec));
            col = mix(col, TH_WHITE * 1.25, smoothstep(0.82, 1.15, elec));
            FragColor = vec4(col, alpha);
            return;
        }
        // 30: campo electrico en el suelo con anillo perimetral, red electrica y onda expansiva por impacto
        float shockProg = clamp(vColor.b, 0.0, 1.0);
        float n = gx_fbm2(vec2(ang * 3.0 + t * 2.0, r * 5.0 - t * 2.5), 3);
        float jag = (n - 0.5) * 0.07;

        float outerRing = exp(-pow((r + jag) - 0.88, 2.0) / 0.0018);
        float innerRing = exp(-pow((r - jag * 0.7) - 0.56, 2.0) / 0.0014) * 0.75;
        float shockR = mix(0.08, 0.94, shockProg);
        float shockRing = exp(-pow((r + jag) - shockR, 2.0) / 0.0022) * (1.0 - smoothstep(0.55, 1.0, shockProg)) * (0.35 + 0.95 * strike);
        float web = (1.0 - smoothstep(0.015, 0.11, mt_voronoiEdge(p * 4.2 + vec2(floor(t * 14.0) * 0.37, 0.0)))) * smoothstep(0.90, 0.12, r) * (0.35 + 0.80 * strike);
        float centerGlow = exp(-r * r * 6.0) * (0.28 + 0.75 * strike);

        float mask = clamp(outerRing + innerRing + shockRing * 1.25 + web * 0.90 + centerGlow, 0.0, 1.35);
        float alpha = clamp(mask * smoothstep(0.99, 0.88, r) * vColor.a, 0.0, 0.94);
        if (alpha < 0.01) discard;

        vec3 col = mix(TH_BLUE * 0.95, TH_CYAN * 1.12, smoothstep(0.28, 0.72, mask));
        col = mix(col, TH_WHITE * 1.25, smoothstep(0.75, 1.12, mask));
        FragColor = vec4(col, alpha);
        return;
    }

    // kinds 25..28: meteorito (Meteor Strike, 00GameDevs, MIT License).
    // 25: roca volcanica con grietas de lava Voronoi y cel-shading
    // 26: envoltura de fuego / cono Mach 3D y domo de plasma
    // 27: indicador runico circular en el suelo previo al impacto
    // 28: crater volcanico con grietas radiales de lava y disolucion organica
    if (vKind > 24.5) {
        if (vColor.a < 0.004) discard;
        const vec3 MT_CORE   = vec3(1.00, 0.96, 0.77); // #FFF4C4
        const vec3 MT_BRIGHT = vec3(1.00, 0.60, 0.18); // #FF9A2E
        const vec3 MT_MID    = vec3(0.90, 0.23, 0.13); // #E63B22
        const vec3 MT_ROCK   = vec3(0.23, 0.20, 0.23); // #3A323B
        const vec3 MT_INK    = vec3(0.16, 0.07, 0.15); // #281326
        float t = vColor.r;

        if (vKind < 25.5) {
            // 25: roca volcanica con cel-shading 3 pasos + grietas de magma Voronoi
            vec3 N = normalize(vNormal);
            vec3 V = normalize(uCamPos - vWorldPos);
            vec3 L = normalize(vec3(0.48, 0.84, 0.42));
            float ndotl = dot(N, L);
            float celShadow = step(-0.12, ndotl);
            float celLit = step(0.42, ndotl);
            float fresnel = pow(max(1.0 - max(dot(N, V), 0.0), 0.0001), 2.2);

            // Coordenadas esfericas / triplanares para grietas Voronoi sin costuras visibles
            vec2 spUV = vec2(atan(vLocalPos.z, vLocalPos.x) * 1.15, vLocalPos.y * 2.1 + vColor.b * 3.1);
            float vEdge = mt_voronoiEdge(spUV * 2.1);
            float crackGeo = 1.0 - smoothstep(0.03, 0.20, vEdge);
            float nGrain = gx_fbm2(spUV * 3.8 + vec2(t * 0.25, -t * 0.35), 3);
            float pulse = 0.88 + 0.12 * sin(t * 10.0 + vLocalPos.y * 3.2 + vLocalPos.x * 2.4);

            vec3 rockCol = mix(MT_INK * 0.78, MT_ROCK * 0.90, celShadow);
            rockCol = mix(rockCol, MT_ROCK * 1.32 + vec3(0.07, 0.04, 0.05), celLit * (0.78 + step(0.55, nGrain) * 0.16));

            float heatBoost = clamp(vColor.g, 0.0, 1.5);
            float magma = clamp((crackGeo * 1.15 + (nGrain - 0.50) * 0.32) * pulse * (0.35 + 0.85 * heatBoost), 0.0, 1.35);

            vec3 col = rockCol;
            col = mix(col, MT_MID * 0.95, step(0.30, magma));
            col = mix(col, MT_BRIGHT * 1.04, step(0.55, magma));
            col = mix(col, MT_CORE * 1.15, step(0.84, magma));
            // Borde incandescente de entrada atmosferica
            col = mix(col, MT_BRIGHT * 1.05, smoothstep(0.45, 0.85, fresnel) * clamp(heatBoost, 0.0, 1.0) * 0.75);
            col = mix(col, MT_CORE * 1.10, smoothstep(0.74, 0.94, fresnel) * clamp(heatBoost, 0.0, 1.0) * 0.55);
            FragColor = vec4(col, clamp(vColor.a, 0.0, 1.0));
            return;
        }
        if (vKind < 26.5) {
            // 26: envoltura de fuego / cono Mach 3D con recortes cartoon estilo anime
            vec2 flow = vec2(vUV.x * 6.0 + vUV.y * 1.2, vUV.y * 4.2 - t * 10.5);
            float n1 = gx_fbm2(flow, 3);
            float n2 = gx_fbm2(vec2(vUV.x * 11.0, vUV.y * 5.5 - t * 13.5), 3);
            float tongues = 0.5 + 0.5 * sin(vUV.x * 37.6991 + n1 * 5.0);

            float dissolve = clamp(vColor.g, 0.0, 1.0);
            float erode = (1.0 - vUV.y * 1.12) + (n1 - 0.46) * 0.68 + (tongues - 0.5) * 0.32 * smoothstep(0.05, 0.55, vUV.y) - dissolve * 0.95;
            float hole = smoothstep(0.28, 0.72, vUV.y) * smoothstep(0.56, 0.78, n2) * 0.36;
            erode -= hole;
            if (erode < 0.34) discard;

            vec3 N = normalize(vNormal);
            float ndotv = abs(dot(N, normalize(uCamPos - vWorldPos)));
            vec3 col = MT_INK * 0.50;
            col = mix(col, MT_MID * 0.94, step(0.40, erode));
            col = mix(col, MT_BRIGHT * 1.02, step(0.60, erode + ndotv * 0.14));
            float hotCore = smoothstep(0.32, 0.0, vUV.y) * 0.52 + erode * 0.42 + ndotv * 0.16;
            col = mix(col, MT_CORE * 1.12, step(0.90, hotCore));
            // Borde oscuro cartoon en la silueta del recorte
            col = mix(col, MT_INK * 0.45, smoothstep(0.40, 0.34, erode) * 0.80);
            float edgeSoft = smoothstep(0.34, 0.42, erode);
            FragColor = vec4(col, clamp(edgeSoft * vColor.a, 0.0, 0.96));
            return;
        }
        if (vKind < 27.5) {
            // 27: indicador runico circular en el suelo (adaptado de createRuneCircleTexture + runeFrag)
            vec2 p = vUV * 2.0 - 1.0;
            float r = length(p);
            if (r > 0.99) discard;
            float ang = atan(p.y, p.x);
            float prox = clamp(vColor.g, 0.0, 1.0); // 0 -> lejos, 1 -> impacto inminente

            // Anillos concentricos runicos
            float ring1 = exp(-pow(r - 0.90, 2.0) / 0.0007);
            float ring2 = exp(-pow(r - 0.83, 2.0) / 0.0004) * 0.72;
            float ring3 = exp(-pow(r - 0.68, 2.0) / 0.0006) * 0.88;
            float ring4 = exp(-pow(r - 0.36, 2.0) / 0.0005) * 0.80;
            // Marcas radiales (24 divisiones) entre ring2 y ring3
            float ticks = smoothstep(0.82, 0.96, abs(cos((ang + t * 0.8) * 12.0))) *
                          smoothstep(0.69, 0.72, r) * (1.0 - smoothstep(0.80, 0.83, r)) * 0.85;
            // Estrella hexagonal giratoria interior
            float aHex = mod(ang - t * 0.65 + 3.1415926, 1.0471975) - 0.5235987;
            float hexDist = abs(r * cos(aHex) - 0.56);
            float hexLine = exp(-hexDist * hexDist / 0.00045) * step(r, 0.68) * 0.72;
            // Relleno radial suave que pulsa e intensifica al acercarse el meteorito
            float pulse = 0.80 + 0.20 * sin(t * (7.5 + prox * 10.0) - r * 9.0);
            float fillGlow = (1.0 - smoothstep(0.0, 0.94, r)) * (0.16 + 0.24 * prox);
            float sweepRing = exp(-pow(r - fract(t * (0.9 + prox * 0.9)), 2.0) / 0.0028) * (0.35 + 0.45 * prox);

            float pattern = clamp(ring1 + ring2 + ring3 + ring4 + ticks + hexLine + sweepRing, 0.0, 1.25);
            float alpha = clamp((pattern * 0.88 + fillGlow) * pulse * vColor.a * smoothstep(0.99, 0.92, r), 0.0, 0.94);
            if (alpha < 0.01) discard;

            float hot = clamp(pattern * 0.85 + prox * 0.42, 0.0, 1.2);
            vec3 col = mix(MT_MID * 0.92, MT_BRIGHT * 1.04, smoothstep(0.22, 0.68, hot));
            col = mix(col, MT_CORE * 1.15, smoothstep(0.74, 1.08, hot));
            FragColor = vec4(col, alpha);
            return;
        }
        // 28: crater volcanico con grietas radiales de lava y disolucion organica (craterFrag)
        vec2 p = vUV * 2.0 - 1.0;
        float r = length(p);
        if (r > 0.99) discard;
        float ang = atan(p.y, p.x);
        float heat = clamp(vColor.g, 0.0, 1.0);
        float dissolve = clamp(vColor.b, 0.0, 1.0);

        float nLow  = gx_fbm2(vUV * 7.5 + vec2(1.7, 3.1), 3);
        float nHigh = gx_fbm2(vUV * 19.0 - vec2(4.3, 2.2), 2);
        // Grietas radiales quebradas + red Voronoi
        float radialRay = abs(sin(ang * 9.0 + nLow * 3.8)) * abs(sin(ang * 5.0 - nHigh * 2.4));
        float radialCrack = (1.0 - smoothstep(0.01, 0.13, radialRay)) * smoothstep(0.92, 0.10, r);
        float vCracks = (1.0 - smoothstep(0.02, 0.11, mt_voronoiEdge(p * 4.5 + nLow * 0.6))) * smoothstep(0.86, 0.12, r);
        float ringCrack = exp(-pow(r - (0.36 + (nLow - 0.5) * 0.08), 2.0) / 0.0012) * 0.85;
        float crackHeat = clamp(max(max(radialCrack, vCracks * 0.92), ringCrack), 0.0, 1.0);

        // Mancha carbonizada central
        float scorch = smoothstep(0.95, 0.18, r + (nLow - 0.5) * 0.22);
        float baseCov = scorch * 0.82 + crackHeat * 1.15;
        if (baseCov < 0.07) discard;

        // Disolucion organica conducida por ruido (como craterFrag de 00GameDevs)
        float dissolveField = clamp(nLow * 0.45 + nHigh * 0.25 + (1.0 - r) * 0.34 + crackHeat * 0.18, 0.0, 1.0);
        float cutDelta = dissolveField - dissolve * 1.08;
        if (dissolve > 0.001 && cutDelta < 0.0) discard;

        float breathe = 0.86 + 0.14 * sin(t * 5.0 - r * 8.0 + nLow * 4.0);
        float lava = clamp(crackHeat * (0.20 + heat * 1.15) * breathe, 0.0, 1.30);

        vec3 col = mix(MT_ROCK * 0.34, MT_ROCK * 0.72, step(0.48, nLow));
        col = mix(col, MT_MID * 0.92, step(0.22, lava));
        col = mix(col, MT_BRIGHT * 1.02, step(0.48, lava));
        col = mix(col, MT_CORE * 1.12, step(0.82, lava));
        if (dissolve > 0.001) {
            float rimMask = smoothstep(0.07, 0.0, cutDelta);
            col = mix(col, mix(MT_INK * 0.55, MT_BRIGHT * 0.95, heat), rimMask * 0.82);
        }
        float alpha = smoothstep(0.06, 0.24, baseCov) * smoothstep(0.99, 0.84, r) * vColor.a;
        if (alpha < 0.015) discard;
        FragColor = vec4(col, clamp(alpha, 0.0, 0.96));
        return;
    }

    // kinds 22..24: tornado de viento estilizado (adaptado de tornado_vfx / whiteT.tres).
    // 22: cuerpo embudo multicapa con ruido helicoidal estilizado + Fresnel
    // 23: bandas/corrientes helicoidales ascendentes 3D
    // 24: base giratoria de polvo y anillos de viento en el suelo
    if (vKind > 21.5) {
        if (vColor.a < 0.004) discard;
        const vec3 TORNADO_DEEP   = vec3(0.14, 0.28, 0.46);
        const vec3 TORNADO_MID    = vec3(0.38, 0.78, 0.94);
        const vec3 TORNADO_LIGHT  = vec3(0.82, 0.94, 0.99);
        const vec3 TORNADO_WHITE  = vec3(0.97, 0.99, 1.00);
        const vec3 TORNADO_DUST   = vec3(0.76, 0.78, 0.76);
        float t = vColor.r;

        if (vKind < 22.5) {
            // 22: cuerpo principal 3D en capas concentricas (vColor.b: 0=nucleo oscuro, 0.5=cuerpo turquesa, 1=bandas blancas)
            float layer = clamp(vColor.b, 0.0, 1.0);
            float h = clamp(vUV.y, 0.0, 1.0);
            // Coordenadas helicoidales animadas (rotacion angular + ascenso continuo)
            float spinSpeed = 1.15 + layer * 0.65;
            float climbSpeed = 0.85 + layer * 0.45;
            vec2 suv = vec2(vUV.x * 3.0 + h * (2.2 + layer * 1.2) - t * spinSpeed, h * 2.4 - t * climbSpeed);
            float n1 = gx_fbm2(suv * 2.3, 3);
            float n2 = gx_fbm2(suv * 4.5 + vec2(n1 * 0.9, -t * 0.7), 3);
            // Patron de franjas helicoidales estilizadas
            float helixBand = 0.5 + 0.5 * sin((vUV.x * 2.0 + h * (3.5 + layer * 1.5) - t * (1.6 + layer * 0.5)) * 6.283185 + n1 * 3.2);
            float field = mix(n2, helixBand, 0.45 + 0.20 * layer);

            // Umbral estilizado tipo cartoon (como interpolation_mode = 1 en whiteT.tres)
            float thresh = mix(0.28, 0.56, layer);
            float mask = smoothstep(thresh - 0.12, thresh + 0.14, field);

            // Gradiente vertical suave (desvanece extremos inferior y superior)
            float vFade = smoothstep(0.0, 0.14, h) * (1.0 - smoothstep(0.78, 1.0, h));

            // Fresnel para volumen y silueta desde cualquier camara
            vec3 nrm = normalize(vNormal);
            vec3 viewDir = normalize(uCamPos - vWorldPos);
            float ndv = clamp(abs(dot(nrm, viewDir)), 0.0, 1.0);
            float fres = pow(1.0 - ndv, 1.75);

            float alpha = clamp((mask * 0.82 + fres * 0.28 * (1.0 - layer * 0.4)) * vFade * vColor.a, 0.0, 0.94);
            if (alpha < 0.012) discard;

            vec3 baseCol = mix(TORNADO_DEEP, TORNADO_MID, smoothstep(0.0, 0.65, layer));
            baseCol = mix(baseCol, TORNADO_WHITE, smoothstep(0.55, 1.0, layer));
            // Variacion sutil de altura: ligeramente mas gris/polvo en la base, mas luminoso arriba
            baseCol = mix(mix(baseCol, TORNADO_DUST, 0.28), mix(baseCol, TORNADO_LIGHT, 0.25), h);
            vec3 col = mix(baseCol, TORNADO_WHITE, clamp(fres * 0.48 + smoothstep(0.72, 0.96, field) * 0.42, 0.0, 1.0));
            FragColor = vec4(col * 1.08, alpha);
            return;
        }
        if (vKind < 23.5) {
            // 23: corrientes helicoidales 3D independientes (vUV.x = largo 0..1, vUV.y = ancho 0..1)
            float u = vUV.x;
            float v = vUV.y;
            float across = 1.0 - abs(v * 2.0 - 1.0); // 1 en el centro de la banda, 0 en bordes
            float endFade = smoothstep(0.0, 0.18, u) * (1.0 - smoothstep(0.78, 1.0, u));
            float flow = gx_fbm2(vec2(u * 5.5 - t * 2.4, v * 2.5 + vColor.b * 3.7), 3);
            float edge = smoothstep(0.18, 0.58, across + (flow - 0.5) * 0.38);
            float streak = smoothstep(0.28, 0.72, flow);
            float alpha = clamp(edge * (0.45 + 0.55 * streak) * endFade * vColor.a, 0.0, 0.95);
            if (alpha < 0.01) discard;

            vec3 tint = mix(TORNADO_MID, TORNADO_WHITE, clamp(vColor.b, 0.0, 1.0));
            vec3 col = mix(tint, TORNADO_WHITE, smoothstep(0.45, 0.92, across * (0.7 + 0.3 * streak)));
            FragColor = vec4(col * 1.15, alpha);
            return;
        }
        // 24: base giratoria en el suelo (polvo + anillos de viento en coordenadas polares)
        vec2 c = (vUV - 0.5) * 2.0;
        float r = length(c);
        if (r > 1.0) discard;
        float ang = atan(c.y, c.x);
        float spiral = 0.5 + 0.5 * sin(ang * 3.0 + r * 9.5 - t * 6.5);
        float n = gx_fbm2(vec2(ang * 1.2 + r * 3.0 - t * 1.4, r * 3.8 - t * 1.8), 3);
        float ring1 = exp(-pow(r - 0.72, 2.0) / 0.018);
        float ring2 = exp(-pow(r - 0.42, 2.0) / 0.022);
        float dustBody = smoothstep(0.98, 0.20, r) * smoothstep(0.05, 0.25, r) * (0.42 + 0.58 * n);
        float windRings = (ring1 * 0.85 + ring2 * 0.65) * smoothstep(0.22, 0.78, spiral * 0.7 + n * 0.3);
        float alpha = clamp((dustBody * 0.55 + windRings * 0.75) * vColor.a, 0.0, 0.88);
        if (alpha < 0.008) discard;
        vec3 col = mix(TORNADO_DUST, TORNADO_MID, clamp(windRings * 0.75, 0.0, 1.0));
        col = mix(col, TORNADO_WHITE, clamp(windRings * spiral * 0.65, 0.0, 1.0));
        FragColor = vec4(col * 1.05, alpha);
        return;
    }

    // kinds 20..21: muro de fuego (fire_wall / Ember VFX Vol.2 Lite, Inkharbor Studio).
    // 20: cuerpo 3D multicapa de llamas (superficies cruzadas y en profundidad, independiente de la camara)
    // 21: base incandescente en contacto con el suelo
    if (vKind > 19.5) {
        if (vColor.a < 0.004) discard;
        if (vKind < 20.5) {
            // 20: llamas 3D estilizadas. vColor.r = tiempo animado, vColor.g = altura relativa/fase, vColor.b = intensidad, vColor.a = opacidad
            float t = vColor.r * 24.0;
            float h = clamp(vUV.y, 0.0, 1.0);
            float u = vUV.x;
            float seed = vLocalPos.z * 7.13 + vLocalPos.x * 2.71;

            // Varias lenguas de fuego con distintas alturas y anchuras a lo largo del muro (sin repeticion evidente)
            float lang = 0.5 + 0.5 * sin(u * 18.84955 + gx_fbm2(vec2(u * 6.0, t * 0.4 + seed), 2) * 3.2);
            float n1 = gx_fbm2(vec2(u * 9.5 + seed * 0.3, h * 3.2 - t * 1.65), 3);
            float n2 = gx_fbm2(vec2(u * 17.0 - seed * 0.7, h * 5.4 - t * 2.55), 3);
            float sway = (n1 - 0.5) * 0.38 * h;

            // Altura de cada lengua modulada por fase de aparicion/desaparicion (vColor.g)
            float maxH = mix(0.55, 1.0, lang * 0.65 + n1 * 0.35) * clamp(vColor.g, 0.05, 1.0);
            float tip = 1.0 - smoothstep(maxH * 0.48, maxH, h + (n2 - 0.5) * 0.24);
            float baseFade = smoothstep(0.0, 0.14, h);
            float edgeSoft = smoothstep(0.0, 0.07, u) * (1.0 - smoothstep(0.93, 1.0, u));
            float body = clamp(tip * baseFade * edgeSoft * (0.45 + 0.85 * n1 + 0.35 * lang), 0.0, 1.0);
            if (body < 0.015) discard;

            // Rampa termica de fuego estilizado: base blanco-amarillo -> naranja -> puntas rojo oscuro
            float heat = clamp((1.0 - h / max(maxH, 0.1)) * 0.75 + body * 0.45 + (n2 - 0.5) * 0.25, 0.0, 1.0);
            vec3 c = mix(vec3(0.45, 0.03, 0.0), vec3(1.0, 0.32, 0.03), smoothstep(0.0, 0.35, heat));
            c = mix(c, vec3(1.0, 0.72, 0.18), smoothstep(0.32, 0.72, heat));
            c = mix(c, vec3(1.0, 0.96, 0.78), smoothstep(0.80, 1.0, heat));

            float alpha = clamp(body * (0.90 - 0.30 * h) * vColor.a, 0.0, 0.95);
            FragColor = vec4(c * (0.85 + 0.65 * vColor.b), alpha);
            return;
        }
        // 21: base incandescente en contacto con el suelo (bordes irregulares y pulsacion)
        vec2 p = vUV * 2.0 - 1.0;
        float n = gx_fbm2(vec2(vUV.x * 8.0 + vColor.r * 2.0, vUV.y * 3.0 - vColor.r * 3.0), 3);
        float edgeX = 1.0 - smoothstep(0.75, 1.0, abs(p.x) + (n - 0.5) * 0.22);
        float edgeZ = 1.0 - smoothstep(0.45, 1.0, abs(p.y) + (n - 0.5) * 0.30);
        float g = clamp(edgeX * edgeZ * (0.75 + 0.45 * n), 0.0, 1.0);
        if (g < 0.01) discard;
        vec3 baseCol = mix(vec3(1.0, 0.32, 0.04), vec3(1.0, 0.90, 0.55), pow(g, 1.4));
        FragColor = vec4(baseCol * (0.9 + 0.5 * vColor.b), clamp(g * vColor.a, 0.0, 0.92));
        return;
    }

    // kinds 18..19: bomba (bomb / Blastlux Lite, gennai MIT).
    if (vKind > 17.5) {
        if (vColor.a < 0.004) discard;
        if (vKind < 18.5) {
            // 18: onda expansiva (blastlux_ring): anillo fino con transparencia decreciente
            vec2 c = (vUV - 0.5) * 2.0;
            float r = length(c);
            if (r > 1.0) discard;
            float ringPos = clamp(vColor.r, 0.15, 0.95);
            float dist = abs(r - ringPos);
            float band = exp(-(dist * dist) / 0.012);
            float rimNoise = 0.78 + 0.22 * gx_fbm2(vec2(atan(c.y, c.x) * 3.0, r * 6.0), 2);
            vec3 col = mix(vec3(1.0, 0.55, 0.15), vec3(1.0, 0.95, 0.78), band);
            float alpha = band * rimNoise * vColor.a;
            if (alpha < 0.004) discard;
            FragColor = vec4(col, clamp(alpha, 0.0, 0.95));
            return;
        }
        // 19: marca de quemadura (scorch mark) con bordes irregulares
        vec2 c = (vUV - 0.5) * 2.0;
        float r = length(c);
        if (r > 1.0) discard;
        float n = gx_fbm2(vUV * 5.2 + vec2(vColor.g * 11.0, vColor.b * 7.0), 3);
        float edge = 1.0 - smoothstep(0.32, 0.95, r + (n - 0.5) * 0.35);
        float alpha = edge * vColor.a;
        if (alpha < 0.004) discard;
        vec3 scorchCol = mix(vec3(0.05, 0.05, 0.06), vec3(0.16, 0.11, 0.08), n);
        FragColor = vec4(scorchCol, clamp(alpha, 0.0, 0.92));
        return;
    }

    // kinds 15..17: agua (water_jet / Undalux Water Bolt). Procedural, siguiendo el aspecto de
    // undalux_bolt.gdshader y undalux_splash.gdshader de gennai (MIT): agua aireada con burbujas,
    // fresnel rim, glint, gotas y bruma translucida.
    if (vKind > 14.5) {
        if (vColor.a < 0.004) discard;
        const vec3 WATER_BODY = vec3(0.22, 0.52, 0.62);
        const vec3 WATER_FOAM = vec3(0.85, 0.95, 0.97);
        if (vKind < 15.5) {
            vec3 nrm = normalize(vNormal);
            vec3 viewDir = normalize(uCamPos - vWorldPos);
            float ndv = clamp(abs(dot(nrm, viewDir)), 0.0, 1.0);
            float fres = pow(1.0 - ndv, 2.0);
            vec3 lp = normalize(vLocalPos);
            float t = (vWorldPos.x + vWorldPos.z) * 0.35;
            float b1 = gx_fbm2(vec2(atan(lp.z, lp.x) * 1.5 + t, lp.y * 5.0 - t * 1.4), 3);
            float b2 = gx_fbm2(vec2(lp.x * 4.0 - t * 0.8, lp.z * 4.0 + lp.y * 4.0), 2);
            float bubbles = smoothstep(0.48, 0.80, b1 * 0.65 + b2 * 0.45);
            float glint = pow(max(dot(reflect(-viewDir, nrm), normalize(vec3(0.4, 0.8, 0.3))), 0.0), 18.0);
            vec3 col = mix(WATER_BODY * vColor.rgb, WATER_FOAM, clamp(fres * 0.75 + bubbles * 0.55 + glint * 0.85, 0.0, 1.0));
            float alpha = clamp((0.38 + fres * 0.52 + bubbles * 0.30 + glint * 0.25) * vColor.a, 0.0, 0.94);
            FragColor = vec4(col, alpha);
            return;
        }
        if (vKind < 16.5) {
            vec2 c = (vUV - 0.5) * 2.0;
            float r = length(c);
            if (r > 1.0) discard;
            float core = 1.0 - smoothstep(0.15, 0.95, r);
            float rim = smoothstep(0.35, 0.75, r) * (1.0 - smoothstep(0.75, 1.0, r));
            vec3 col = mix(WATER_BODY * vColor.rgb, WATER_FOAM, clamp(core * 0.45 + rim * 0.75, 0.0, 1.0));
            FragColor = vec4(col, clamp((core * 0.85 + rim * 0.35) * vColor.a, 0.0, 0.95));
            return;
        }
        vec2 c = (vUV - 0.5) * 2.0;
        float r = length(c);
        if (r > 1.0) discard;
        float n = gx_fbm2(vUV * 3.5 + vec2(vWorldPos.x * 0.25, -vWorldPos.z * 0.25), 3);
        float mask = (1.0 - smoothstep(0.15, 1.0, r)) * smoothstep(0.25, 0.75, n);
        vec3 col = mix(WATER_BODY, WATER_FOAM, 0.65);
        FragColor = vec4(col, clamp(mask * vColor.a, 0.0, 0.85));
        return;
    }

    // kind == 2: Cristal de hielo / Corona / Shards (glacilux_spike.gdshader & glacilux_shards.gdshader)
    if (vKind > 1.5 && vKind < 2.5) {
        if (vColor.a < 0.004) discard;
        if (vColor.a < 0.98) {
            float d = gx_hash13(floor(vLocalPos * 26.0) + floor(vColor.g * 37.0));
            if (d > vColor.a * 1.3 + 0.04) discard;
        }
        vec3 n = normalize(vNormal);
        vec3 sky    = vec3(0.45, 0.55, 0.75);
        vec3 ground = vec3(0.12, 0.10, 0.08);
        vec3 lit    = mix(ground, sky, n.y * 0.5 + 0.5) * 0.6;
        for (int i = 0; i < uNumLights; ++i) {
            vec4  pr      = uLights[2 * i];
            vec4  ci      = uLights[2 * i + 1];
            vec3  toLight = pr.xyz - vWorldPos;
            float dist    = length(toLight);
            float diff    = max(dot(n, toLight / max(dist, 0.0001)), 0.0);
            float atten   = pow(clamp(1.0 - dist / pr.w, 0.0, 1.0), 2.0);
            lit += ci.rgb * ci.a * diff * atten;
        }
        vec3 viewDir = normalize(uCamPos - vWorldPos);
        float fres = pow(1.0 - clamp(abs(dot(n, viewDir)), 0.0, 1.0), 2.3);
        float v_tip = clamp(vUV.y, 0.0, 1.0);
        float v_crack = clamp(vUV.x, 0.0, 1.0);
        vec2 cr = gx_voronoi2(vLocalPos.xz * 4.2 + vec2(vLocalPos.y * 2.4) + vColor.g * 19.0);
        float crack = (1.0 - smoothstep(0.0, 0.11, cr.y)) * v_crack;
        vec3 bodyTint = mix(ICE_BODY, vColor.rgb, 0.35);
        vec3 baseIce = mix(bodyTint, ICE_FROST, 0.38 + 0.36 * v_tip);
        vec3 albedo = mix(baseIce, ICE_FROST, clamp(fres * 0.65, 0.0, 1.0)) * (1.0 - crack * 0.42);
        float keyShape = 0.68 + 0.42 * clamp(dot(n, normalize(vec3(0.38, 0.84, 0.39))), -1.0, 1.0);
        vec3 halfVec = normalize(viewDir + normalize(vec3(0.35, 0.85, 0.40)));
        float spec = pow(max(dot(n, halfVec), 0.0), 28.0) * (1.0 - crack * 0.5) * 0.55;
        vec3 glow = (ICE_GLOW + uEmissive) * (0.32 + fres * 0.65 + v_tip * 0.38);
        FragColor = vec4(albedo * (lit * 0.65 + keyShape * 0.75) + glow + ICE_FROST * spec, 1.0);
        return;
    }

    // kinds 12..14: viento (wind_blade). Procedural, escrito para BattleMage; la idea visual (esfera de aire con
    // corrientes en espiral, rafaga con anillo y envolvente) sigue "Spell Orbs - wind" de Himmelblau Studios.
    if (vKind > 11.5) {
        if (vColor.a < 0.004) discard;
        const vec3 AIR_DEEP  = vec3(0.60, 0.77, 0.90);
        const vec3 AIR_LIGHT = vec3(0.97, 1.00, 1.00);
        if (vKind < 12.5) {
            // 12: orbe/envolvente de aire. r = -, g = tiempo, b = 0 orbe | 1 solo envolvente, a = opacidad
            vec3 nrm = normalize(vNormal);
            vec3 viewDir = normalize(uCamPos - vWorldPos);
            float ndv = clamp(abs(dot(nrm, viewDir)), 0.0, 1.0);
            float fres = pow(1.0 - ndv, 1.7);
            float tt = vColor.g;
            vec3 lp = normalize(vLocalPos);
            // corrientes que rodean el eje de vuelo (+Y local), retorcidas segun la latitud (sin costura)
            float la = atan(lp.z, lp.x);
            float a1 = la + tt * 1.35 + lp.y * 2.4;
            float a2 = la - tt * 2.05 - lp.y * 3.6;
            float s1 = gx_fbm2(vec2(cos(a1), sin(a1)) * 1.6 + vec2(0.0, lp.y * 9.0), 3);
            float s2 = gx_fbm2(vec2(cos(a2), sin(a2)) * 2.3 + vec2(3.7, lp.y * 15.0 + 1.3), 3);
            float streak = smoothstep(0.44, 0.78, s1 * 0.62 + s2 * 0.5);
            float body = pow(ndv, 2.0) * 0.20;
            float a = mix(fres * 0.80 + streak * 0.55 + body, fres * 0.95 + streak * 0.12, vColor.b);
            vec3 col = mix(AIR_DEEP, AIR_LIGHT, clamp(streak * 0.7 + fres * 0.6, 0.0, 1.0));
            FragColor = vec4(col, clamp(a * vColor.a, 0.0, 0.92));
            return;
        }
        if (vKind < 13.5) {
            // 13: linea curva de viento, a lo largo de UV.y. r = semilla, g = curvatura 0..1, b = brillo, a = opacidad
            float seed = vColor.r;
            float t = vUV.y;
            float across = vUV.x - 0.5;
            float taper = pow(max(sin(3.14159265 * t), 0.0), 0.85);
            float wob = (gx_fbm2(vec2(t * 3.0 + seed * 7.0, seed * 3.1), 2) - 0.5) * 0.18;
            float xc = ((vColor.g - 0.5) * 0.85 + wob) * sin(3.14159265 * t);
            float w = 0.03 + 0.07 * taper;
            float d = abs(across - xc * 0.5);
            float core = 1.0 - smoothstep(w * 0.25, w * 0.85, d);
            float glow = exp(-d / (w * 2.4)) * 0.32;
            float gap = smoothstep(0.22, 0.58, gx_fbm2(vec2(t * 5.0 - seed * 9.0, seed * 4.0), 2) + 0.22);
            float m = (core + glow) * taper * gap;
            float a = clamp(m * vColor.a, 0.0, 1.0);
            if (a < 0.004) discard;
            FragColor = vec4(mix(AIR_DEEP, AIR_LIGHT, clamp(vColor.b * 0.6 + core * 0.4, 0.0, 1.0)), a);
            return;
        }
        // 14: onda de choque / remolino plano sobre la superficie. r = progreso (radio), g = semilla, b = 0 anillo | 1 remolino
        vec2 p = vUV * 2.0 - 1.0;
        float r = length(p);
        if (r >= 1.0) discard;
        float ang = atan(p.y, p.x);
        float seed = vColor.g;
        float n = gx_fbm2(vec2(cos(ang), sin(ang)) * 2.0 + vec2(seed * 7.0, vColor.r * 3.0), 3);
        float m;
        if (vColor.b < 0.5) {
            float rad = clamp(vColor.r, 0.10, 0.95);
            float th = 0.11;
            m = (1.0 - smoothstep(th * 0.3, th, abs(r - rad))) * (0.45 + 0.75 * n)
                + exp(-abs(r - rad) / (th * 1.7)) * 0.20;
        } else {
            float a2 = ang + r * 5.0 - vColor.r * 6.0;
            float arms = pow(0.5 + 0.5 * cos(a2 * 3.0), 3.0);
            m = arms * (1.0 - smoothstep(0.25, 0.95, r)) * smoothstep(0.0, 0.12, r) * (0.45 + 0.7 * n);
        }
        m *= 1.0 - smoothstep(0.90, 1.0, r);
        float a = clamp(m * vColor.a, 0.0, 1.0);
        if (a < 0.004) discard;
        FragColor = vec4(mix(AIR_DEEP, AIR_LIGHT, clamp(m * 0.8, 0.0, 1.0)), a);
        return;
    }

    // kind == 11: REEBOO Lightning Bolt Arc (sp_bolt.gdshader)
    if (vKind > 10.5) {
        if (vColor.a < 0.004) discard;
        float s = vColor.r;
        float jaggedness = vColor.g;
        float branchAmount = vColor.b;
        float y = vUV.y;
        float x = vUV.x - 0.5;

        // sp_arc_path(y, s)
        float off = 0.0;
        float amp = 1.0;
        float freq = 1.2;
        for (int i = 0; i < 5; i++) {
            off += (gx_vnoise2(vec2(y * freq, s * 0.173 + float(i) * 0.31)) - 0.5) * amp;
            freq *= 2.1;
            amp *= 0.55;
        }
        off *= sin(3.14159265 * y) * jaggedness;

        float d = abs(x - off);
        float core = 1.0 - smoothstep(0.025, 0.060, d);
        float glow = exp(-d / 0.095) * 0.55;

        // Rama secundaria (fork)
        float t = clamp((y - 0.25) / 0.40, 0.0, 1.0);
        float sideSign = fract(s * 0.618) > 0.5 ? 1.0 : -1.0;
        float bOff = 0.0;
        float bAmp = 1.0;
        float bFreq = 1.2;
        for (int i = 0; i < 5; i++) {
            bOff += (gx_vnoise2(vec2(y * 1.6 * bFreq, (s + 17.0) * 0.173 + float(i) * 0.31)) - 0.5) * bAmp;
            bFreq *= 2.1;
            bAmp *= 0.55;
        }
        bOff = off + (bOff * sin(3.14159265 * y) * 0.5 + sideSign * 0.2) * t * jaggedness * 1.8;
        float bd = abs(x - bOff);
        float fork = ((1.0 - smoothstep(0.015, 0.036, bd)) + exp(-bd / 0.055) * 0.32)
            * step(0.25, y) * (1.0 - smoothstep(0.50, 0.70, y)) * branchAmount;

        float ends = smoothstep(0.0, 0.05, y) * smoothstep(0.0, 0.05, 1.0 - y);
        float strobe = mix(0.45, 1.0, step(0.30, gx_hash12(vec2(s * 1.91, s * 0.73))));
        float m = (core + glow + fork) * ends * strobe;
        float a = clamp(m * vColor.a, 0.0, 1.0);
        if (a < 0.004) discard;
        vec3 col = mix(vec3(0.45, 0.62, 1.0), vec3(0.95, 0.98, 1.0), clamp(core + fork * 0.5, 0.0, 1.0)) * 3.8;
        FragColor = vec4(col, a);
        return;
    }

    // kind == 10: REEBOO Fire Surface Decals (sp_decal.gdshaderinc: Scorch, Glow Pool, Ring Wave)
    if (vKind > 9.5) {
        if (vColor.a < 0.004) discard;
        vec2 p = vUV * 2.0 - 1.0;
        float r = length(p);
        if (r >= 1.0) discard;
        float seed = vColor.g;
        float n = gx_fbm2(vUV * 2.2 + vec2(seed * 5.1, seed * 2.7), 3);
        float n2 = gx_fbm2(vUV * 4.8 + vec2(seed * 9.3, seed * 4.1), 3);
        float borderFade = 1.0 - smoothstep(0.92, 1.0, r);
        vec3 col;
        float a;
        if (vColor.b < 0.25) {
            // Style 2: Scorch (sp_decal_mix) — marca quemada oscura con centro incandescente inicial
            float edge = r + (n - 0.5) * 0.46 + (n2 - 0.5) * 0.15;
            float m = (1.0 - smoothstep(0.42, 0.82, edge)) * (0.75 + 0.25 * n2);
            float hot = (1.0 - smoothstep(0.0, 0.42, edge)) * vColor.r;
            col = mix(vec3(0.05, 0.035, 0.03), vec3(0.85, 0.22, 0.03), clamp(hot, 0.0, 1.0));
            a = m * borderFade * vColor.a;
        } else if (vColor.b < 0.65) {
            // Style 1: Glow Pool (sp_decal_add) — resplandor calido en el suelo
            float m = pow(clamp(1.0 - r, 0.0, 1.0), 1.6) * (0.7 + 0.3 * n);
            float hot = pow(clamp(1.0 - r * 1.5, 0.0, 1.0), 2.0);
            col = mix(vec3(1.0, 0.30, 0.04), vec3(1.0, 0.72, 0.25), hot) * 2.1;
            a = m * borderFade * vColor.a;
        } else {
            // Style 0: Ring Wave (sp_decal_add / sp_add shape 3) — anillo expansivo de fuego
            float rad = clamp(vColor.r, 0.12, 0.92);
            float th = 0.095 * mix(1.5, 0.55, rad);
            float m = (1.0 - smoothstep(th * 0.3, th, abs(r - rad))) * (0.65 + 0.35 * n);
            m += exp(-abs(r - rad) / max(th * 1.5, 0.01)) * 0.22;
            float hot = 1.0 - smoothstep(0.15, 0.85, rad);
            col = mix(vec3(1.0, 0.40, 0.08), vec3(1.0, 0.86, 0.45), hot) * 2.6;
            a = m * borderFade * vColor.a;
        }
        if (a < 0.004) discard;
        FragColor = vec4(col, clamp(a, 0.0, 1.0));
        return;
    }

    // kind == 9: REEBOO Fire Smoke (sp_mix.gdshader, shape = 4, puff_shading)
    if (vKind > 8.5) {
        if (vColor.a < 0.004) discard;
        vec2 p = vUV * 2.0 - 1.0;
        float r = length(p);
        float seed = fract(vColor.g * 37.3 + vColor.b * 71.7);
        float age = clamp(1.0 - vColor.r * 2.3, 0.0, 1.0);
        float n = gx_fbm2(vUV * 2.8 + vec2(seed * 7.31, seed * 3.17), 3);
        float edge = r + (n - 0.5) * 0.46;
        float m = 1.0 - smoothstep(0.05, 1.0, edge + 0.14);
        float value = m * (0.35 + 0.65 * n);
        float threshold = age * 0.44;
        float cut = smoothstep(threshold, threshold + 0.30, value);
        m = cut * mix(1.0, m, 0.35);
        float a = m * vColor.a;
        if (a < 0.004) discard;
        float up = 0.5 - vUV.y;
        float light = mix(0.65, 1.22, up + 0.5) * (0.85 + 0.30 * n);
        vec3 col = vColor.rgb * mix(1.0, light, 0.58);
        FragColor = vec4(col, clamp(a, 0.0, 1.0));
        return;
    }

    // kind == 8: REEBOO Fire Flash & Embers (sp_add.gdshader, shape = 1 Flare / shape = 2 Streak)
    if (vKind > 7.5) {
        if (vColor.a < 0.004) discard;
        vec2 p = vUV * 2.0 - 1.0;
        float r = length(p);
        float core = exp(-r * r * 8.0);
        float rays = max(
            exp(-abs(p.x) * 22.0) * max(1.0 - abs(p.y), 0.0),
            exp(-abs(p.y) * 22.0) * max(1.0 - abs(p.x), 0.0)
        );
        float m = clamp(core + rays * 0.85, 0.0, 1.0);
        float a = m * vColor.a;
        if (a < 0.004) discard;
        vec3 col = mix(vColor.rgb, vec3(1.0, 0.96, 0.82), core * 0.75) * 2.8;
        FragColor = vec4(col, clamp(a, 0.0, 1.0));
        return;
    }

    // kind == 7: REEBOO Fire Flames & Trail (sp_add.gdshader shape = 4 Puff & sp_trail_add.gdshader)
    if (vKind > 6.5) {
        if (vColor.a < 0.004) discard;
        vec2 p = vUV * 2.0 - 1.0;
        float r = length(p);
        float seed = fract(vColor.g * 29.3 + vColor.b * 61.7);
        float age = clamp(1.0 - vColor.g * 1.05, 0.0, 1.0);
        float n = gx_fbm2(vUV * 3.0 + vec2(seed * 7.31, -age * 2.6 + seed * 3.17), 3);
        float edge = r + (n - 0.5) * 0.45;
        float m = 1.0 - smoothstep(0.15, 1.0, edge + 0.14);
        float value = m * (0.35 + 0.65 * n);
        float threshold = age * 0.58;
        float cut = smoothstep(threshold, threshold + 0.22, value);
        float band = cut * (1.0 - smoothstep(threshold + 0.22, threshold + 0.58, value));
        m = cut * mix(1.0, m, 0.38);
        float a = m * vColor.a;
        if (a < 0.004) discard;
        float hotCenter = 1.0 - smoothstep(0.0, 0.58, r);
        vec3 col = mix(vColor.rgb, vec3(1.0, 0.95, 0.72), hotCenter * 0.55);
        col = mix(col, vec3(0.75, 0.12, 0.01), band * 0.55) * 2.15;
        FragColor = vec4(col, clamp(a, 0.0, 1.0));
        return;
    }

    // kind == 6: REEBOO Fire Projectile Orb Core (sp_orb.gdshader, style = 1 Flame)
    if (vKind > 5.5) {
        if (vColor.a < 0.004) discard;
        vec3 nrm = normalize(vNormal);
        vec3 viewDir = normalize(uCamPos - vWorldPos);
        float ndv = clamp(abs(dot(nrm, viewDir)), 0.0, 1.0);
        float fres = 1.0 - ndv;
        float tScroll = vColor.g;
        vec2 nuv = vUV * vec2(4.0, 2.0);
        float n  = gx_fbm2(nuv + vec2(tScroll * 0.31, -tScroll), 3);
        float n2 = gx_fbm2(nuv * 1.7 + vec2(-tScroll * 0.53, tScroll * 0.4) + vec2(0.5), 3);
        float churn = smoothstep(0.28, 0.78, n * 0.65 + n2 * 0.55);
        float core = pow(ndv, 2.2) * 0.85;
        float m = (fres * 0.85 + churn * 0.95) * (0.55 + 0.85 * n) + core * 0.85;
        float hot = clamp(core * 0.92 + churn * 0.30, 0.0, 1.0);
        vec3 col = mix(vec3(1.0, 0.38, 0.05), vec3(1.0, 0.86, 0.42), hot) * 2.35;
        FragColor = vec4(col, clamp(m * vColor.a, 0.0, 1.0));
        return;
    }

    // kind == 5: Parche de escarcha sobre la superficie (glacilux_ground.gdshader)
    if (vKind > 4.5) {
        if (vColor.a < 0.004 || vColor.r < 0.004) discard;
        vec2 d = (vUV - 0.5) * 2.0;
        float r = length(d);
        float v_rand = vColor.g;
        float ang = atan(d.y, d.x);
        float edge = 0.74 + 0.24 * gx_fbm2(vec2(cos(ang), sin(ang)) * 2.4 + v_rand * 11.0, 3);
        float inside = clamp(r / max(edge, 0.01), 0.0, 2.0);
        vec2 pp = d * 2.2;
        float ridge = gx_ridged2(pp * 2.6 + v_rand * 13.0, 4);
        float blotch = gx_fbm2(pp * 0.95 + v_rand * 7.0, 3);
        float field = ridge * 0.72 + blotch * 0.28;
        float lim = mix(0.16, 0.88, smoothstep(0.22, 1.0, inside));
        float cov = smoothstep(lim - 0.08, lim + 0.11, field);
        float dendrite = smoothstep(0.28, 0.58, ridge);
        float grain = smoothstep(0.82, 0.96, gx_vnoise2(pp * 9.5 + v_rand));
        vec3 blue = clamp(ICE_BODY * 1.7, vec3(0.0), vec3(1.0));
        vec3 col = mix(mix(blue, ICE_FROST, 0.42 + 0.56 * dendrite), ICE_FROST, grain * 0.5);
        float a = cov * (0.28 + 0.62 * dendrite) * vColor.a;
        if (a < 0.004) discard;
        FragColor = vec4(col + ICE_GLOW * 0.16, clamp(a, 0.0, 1.0));
        return;
    }

    // kind == 4: Destellos / Sparkles (glacilux_sparkle.gdshader / glacilux_trail.gdshader part 1)
    if (vKind > 3.5) {
        if (vColor.a < 0.004) discard;
        vec2 d = (vUV - 0.5) * 2.0;
        float r = length(d);
        float core = 1.0 - smoothstep(0.0, 0.55, r);
        float star = max(0.0, 1.0 - abs(d.x) * 7.0) * max(0.0, 1.0 - abs(d.y) * 1.3);
        star += max(0.0, 1.0 - abs(d.y) * 7.0) * max(0.0, 1.0 - abs(d.x) * 1.3);
        float s = clamp(core + star * 0.65, 0.0, 1.0) * vColor.a;
        if (s < 0.004) discard;
        vec3 col = mix(ICE_GLOW, ICE_FROST, 0.58) * 1.35 + uEmissive;
        FragColor = vec4(col, clamp(s, 0.0, 1.0));
        return;
    }

    // kind == 3: Niebla fria / Cold Mist (glacilux_mist.gdshader / glacilux_trail.gdshader part 0)
    if (vKind > 2.5) {
        if (vColor.a < 0.004) discard;
        vec2 d = (vUV - 0.5) * 2.0;
        float seedf = vColor.g * 13.0;
        float ang = seedf * 2.17;
        float cs = cos(ang);
        float sn = sin(ang);
        vec2 dr = vec2(d.x * cs - d.y * sn, d.x * sn + d.y * cs);
        dr.y *= mix(1.0, 1.45, fract(seedf * 0.41));
        float r = length(dr);
        float n = gx_fbm2(vUV * 3.4 + seedf, 3);
        r *= 1.0 + n * 0.5;
        float soft = 1.0 - smoothstep(0.0, 1.0, r);
        soft = pow(clamp(soft, 0.0, 1.0), 1.3);
        float wisp = mix(0.45, 1.05, gx_fbm2(vUV * 6.2 + seedf * 1.7, 3));
        float a = soft * wisp * vColor.a;
        if (a < 0.004) discard;
        vec3 col = mix(ICE_MIST * 0.78, ICE_FROST, smoothstep(0.08, 0.9, soft) * 0.68) + uEmissive * 0.15;
        FragColor = vec4(col, clamp(a, 0.0, 1.0));
        return;
    }

    vec3 n = normalize(vNormal);
    // Luces ambiente
    vec3 sky    = vec3(0.45, 0.55, 0.75); 
    vec3 ground = vec3(0.12, 0.10, 0.08);
    vec3 lit    = mix(ground, sky, n.y * 0.5 + 0.5) * 0.6;

    for (int i = 0; i < uNumLights; ++i) {
        vec4  pr      = uLights[2 * i];
        vec4  ci      = uLights[2 * i + 1];
        vec3  toLight = pr.xyz - vWorldPos;
        float dist    = length(toLight);
        float diff    = max(dot(n, toLight / max(dist, 0.0001)), 0.0);
        float atten   = pow(clamp(1.0 - dist / pr.w, 0.0, 1.0), 2.0);

        float visibility = 1.0;
        if (diff > 0.0 && atten > 0.0)
            visibility = shadowVisibility(i, pr.xyz, n);

        lit += ci.rgb * ci.a * diff * atten * visibility;
    }

    vec3 finalColor = base * lit + uEmissive;
#ifdef ASH_DISSOLVE
    finalColor = mix(finalColor, vec3(0.13, 0.12, 0.135), 0.83 * ashEdge);
#endif
    float finalAlpha = texColor.a * uOpacity * uAlbedoColor.a * vColor.a;

    FragColor = vec4(finalColor, finalAlpha);
})";


const char* depthFragmentSrc = R"GLSL(#version 330 core
in vec3 vWorldPos;
#ifndef ASH_DISSOLVE
in vec2 vUV;
uniform sampler2D uAlbedo;
uniform bool uAlphaMask;
#endif
uniform vec3 uLightPosition;
uniform float uFarPlane;

void main() {
#ifdef ASH_DISSOLVE
    if (uDeathDissolve > 0.0 && ashDistance() <= 0.0) discard;
#else
    if (uAlphaMask && texture(uAlbedo, vUV).a < 0.5) discard;
#endif
    float distanceToLight = length(vWorldPos - uLightPosition);
    gl_FragDepth = clamp(distanceToLight / uFarPlane, 0.0, 1.0);
}
)GLSL";

static GLuint compileShader(GLenum type, const char* src) {
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &src, nullptr);
    glCompileShader(shader);

    GLint ok = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        GLint length = 0;
        glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &length);
        std::string log(length + 1, '\0');
        glGetShaderInfoLog(shader, static_cast<GLsizei>(log.size()), nullptr, log.data());
        glDeleteShader(shader);
        throw std::runtime_error(std::string("Error de shader: ") + log.c_str());
    }
    return shader;
}

GLuint createShaderProgram(const char* vertex, const char* fragment) {
    GLuint vs = compileShader(GL_VERTEX_SHADER, vertex);
    GLuint fs;
    try {
        fs = compileShader(GL_FRAGMENT_SHADER, fragment);
    } catch (...) {
        glDeleteShader(vs);
        throw;
    }

    GLuint program = glCreateProgram();
    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glLinkProgram(program);

    glDetachShader(program, vs);
    glDetachShader(program, fs);
    glDeleteShader(vs);
    glDeleteShader(fs);

    GLint linked = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (linked != GL_TRUE) {
        GLint length = 0;
        glGetProgramiv(program, GL_INFO_LOG_LENGTH, &length);
        std::string log(length + 1, '\0');
        glGetProgramInfoLog(program, static_cast<GLsizei>(log.size()), nullptr, log.data());
        glDeleteProgram(program);
        throw std::runtime_error(std::string("Error enlazando shaders: ") + log.c_str());
    }
    return program;
}

std::string makeLightingFragmentSource(int shadowLimit) {
    std::string source = "#version 330 core\n#define MAX_LIGHTS " + std::to_string(MAX_LIGHTS)
        + "\n#define MAX_SHADOW_LIGHTS " + std::to_string(shadowLimit)
        + "\n#define SHADOW_MAP_RESOLUTION " + std::to_string(PointShadowMap::Resolution)
        + "\nuniform samplerCube uShadowMaps[MAX_SHADOW_LIGHTS];\n";

    // GLSL 330 exige indices constantes para los arrays de samplers.
    source += "float readShadowDepth(int slot, vec3 direction) {\n";
    for (int slot = 0; slot < shadowLimit; ++slot) {
        const std::string index = std::to_string(slot);
        source += "    if (slot == " + index + ") return textureLod(uShadowMaps["
            + index + "], direction, 0.0).r;\n";
    }
    source += "    return 1.0;\n}\n";
    source += fragmentSrc;
    return source;
}

GLuint setShaders(const char* lightingFragment) {
    const GLuint program = createShaderProgram(vertexSrc, lightingFragment);
    glEnable(GL_DEPTH_TEST); // Z-Buffer

    glUseProgram(program);

    return program;
}
