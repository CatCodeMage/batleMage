#include "ParticleEffect.h"

#include <glm/common.hpp>

namespace bm::particles::presets {

ParticleStyleCatalog makeCatalog() {
    return {
        {Fire, {
            .material = "fire", .blend = ParticleBlend::Additive,
            .particlesPerSecond = 75.0f, .minLifeTicks = 18, .maxLifeTicks = 42,
            .minSpeed = 0.7f, .maxSpeed = 2.2f, .coneAngleRadians = 0.42f,
            .acceleration = {0.0f, 0.65f, 0.0f}, .startSize = 0.22f, .endSize = 0.48f,
            .startColor = {1.0f, 0.72f, 0.24f, 0.85f}, .endColor = {0.95f, 0.16f, 0.035f, 0.0f}
        }},
        {Smoke, {
            .material = "smoke", .particlesPerSecond = 23.5f,
            .minLifeTicks = 65, .maxLifeTicks = 105,
            .minSpeed = 0.25f, .maxSpeed = 0.65f, .coneAngleRadians = 0.5f,
            .acceleration = {0.12f, 0.25f, 0.0f}, .startSize = 0.28f, .endSize = 1.35f,
            .startColor = {0.42f, 0.42f, 0.42f, 0.65f}, .endColor = {0.63f, 0.63f, 0.63f, 0.0f}
        }},
        {MagicTrail, {
            .material = "magic_trail", .blend = ParticleBlend::Additive,
            .particlesPerSecond = 145.0f, .minLifeTicks = 18, .maxLifeTicks = 41,
            .minSpeed = 0.15f, .maxSpeed = 0.75f, .coneAngleRadians = 0.7f,
            .acceleration = {0.0f, 0.2f, 0.0f}, .startSize = 0.26f, .endSize = 0.055f,
            .startColor = {0.4f, 0.8f, 1.0f, 0.9f}, .endColor = {0.5f, 0.22f, 1.0f, 0.0f}
        }},
        {Explosion, {
            .material = "spark", .blend = ParticleBlend::Additive, .emission = ParticleEmission::Radial,
            .minLifeTicks = 22, .maxLifeTicks = 58, .minSpeed = 1.5f, .maxSpeed = 5.5f,
            .acceleration = {0.0f, -4.5f, 0.0f}, .startSize = 0.24f, .endSize = 0.05f,
            .startColor = {1.0f, 0.92f, 0.48f, 1.0f}, .endColor = {1.0f, 0.25f, 0.05f, 0.0f}
        }},
        {FireBallReleaseFlash, {
            .material = std::string(FireBallReleaseMaterials[0]),
            .minLifeTicks = 6, .maxLifeTicks = 6, .startSize = 1.72f, .endSize = 2.23f,
            .startColor = {1.0f, 1.0f, 1.0f, 1.0f}, .endColor = {1.0f, 0.54f, 0.20f, 0.0f}
        }},
        {FireBallReleaseCore, {
            .material = std::string(FireBallReleaseMaterials[1]), .blend = ParticleBlend::Additive,
            .minLifeTicks = 7, .maxLifeTicks = 11, .minSpeed = 1.6f, .maxSpeed = 3.8f,
            .coneAngleRadians = 0.5f, .startSize = 0.64f, .endSize = 0.23f,
            .startColor = {1.0f, 0.68f, 0.24f, 0.40f}, .endColor = {1.0f, 0.15f, 0.02f, 0.0f}
        }},
        {FireBallReleaseJet, {
            .material = std::string(FireBallReleaseMaterials[1]),
            .minLifeTicks = 9, .maxLifeTicks = 16, .minSpeed = 7.5f, .maxSpeed = 13.5f,
            .coneAngleRadians = 0.26f, .acceleration = {0.0f, 2.0f, 0.0f},
            .startSize = 0.54f, .endSize = 0.91f,
            .startColor = {1.0f, 0.54f, 0.12f, 0.46f}, .endColor = {0.92f, 0.15f, 0.015f, 0.0f}
        }},
        {FireBallReleaseSparks, {
            .material = std::string(FireBallReleaseMaterials[2]), .blend = ParticleBlend::Additive,
            .minLifeTicks = 13, .maxLifeTicks = 24, .minSpeed = 5.5f, .maxSpeed = 12.0f,
            .coneAngleRadians = 0.88f, .acceleration = {0.0f, -5.0f, 0.0f},
            .startSize = 0.31f, .endSize = 0.09f,
            .startColor = {1.0f, 0.9f, 0.46f, 0.78f}, .endColor = {1.0f, 0.24f, 0.025f, 0.0f}
        }},
        {FireBallReleaseEmbers, {
            .material = std::string(FireBallReleaseMaterials[2]),
            .emission = ParticleEmission::Radial,
            .minLifeTicks = 18, .maxLifeTicks = 32, .minSpeed = 0.75f, .maxSpeed = 2.9f,
            .acceleration = {0.0f, 1.8f, 0.0f}, .startSize = 0.16f, .endSize = 0.07f,
            .startColor = {1.0f, 0.50f, 0.12f, 0.62f}, .endColor = {0.85f, 0.10f, 0.02f, 0.0f}
        }},
        {FireBallTrailCinders, {
            .material = std::string(FireBallTrailMaterials[0]),
            .particlesPerSecond = 34.0f, .minLifeTicks = 25, .maxLifeTicks = 43,
            .minSpeed = 1.45f, .maxSpeed = 3.1f, .coneAngleRadians = 0.57f,
            .acceleration = {0.0f, -1.7f, 0.0f}, .startSize = 0.205f, .endSize = 0.06f,
            .startColor = {1.0f, 0.86f, 0.66f, 0.85f}, .endColor = {0.64f, 0.32f, 0.17f, 0.0f}
        }},
        {FireBallTrailSparks, {
            .material = std::string(FireBallTrailMaterials[1]), .blend = ParticleBlend::Additive,
            .particlesPerSecond = 72.0f, .minLifeTicks = 10, .maxLifeTicks = 18,
            .minSpeed = 4.5f, .maxSpeed = 8.0f, .coneAngleRadians = 0.44f,
            .acceleration = {0.0f, 2.6f, 0.0f}, .startSize = 0.42f, .endSize = 0.10f,
            .startColor = {1.0f, 0.91f, 0.68f, 0.96f}, .endColor = {1.0f, 0.37f, 0.11f, 0.0f}
        }}
    };
}

ParticleStyleCatalog makeCombatCatalog() {
    auto catalog = makeCatalog();
    catalog.emplace(DamageVitalShards, ParticleStyle{
        .material = std::string(DamageMaterials[0]), .minLifeTicks = 10, .maxLifeTicks = 19,
        .minSpeed = 1.05f, .maxSpeed = 2.45f, .coneAngleRadians = 0.89f,
        .acceleration = {0.0f, -1.65f, 0.0f}, .startSize = 0.162f, .endSize = 0.032f,
        .startColor = {1.0f, 0.53f, 0.83f, 0.94f}, .endColor = {0.65f, 0.15f, 0.68f, 0.0f}
    });
    catalog.emplace(DamageMagicWisps, ParticleStyle{
        .material = std::string(DamageMaterials[1]), .blend = ParticleBlend::Additive,
        .minLifeTicks = 18, .maxLifeTicks = 28, .minSpeed = 0.48f, .maxSpeed = 1.32f,
        .coneAngleRadians = 0.81f, .acceleration = {0.18f, 0.91f, 0.0f},
        .startSize = 0.32f, .endSize = 0.115f,
        .startColor = {0.91f, 0.38f, 1.0f, 0.47f}, .endColor = {0.54f, 0.15f, 0.91f, 0.0f}
    });
    catalog.emplace(DeathAshChar, ParticleStyle{
        .material = std::string(DeathAshMaterials[0]), .minLifeTicks = 22, .maxLifeTicks = 43,
        .minSpeed = 0.26f, .maxSpeed = 1.15f, .coneAngleRadians = 0.67f,
        .acceleration = {0.50f, -1.30f, 0.24f}, .startSize = 0.105f, .endSize = 0.021f,
        .startColor = {0.094f, 0.083f, 0.091f, 0.91f}, .endColor = {0.23f, 0.21f, 0.23f, 0.0f}
    });
    catalog.emplace(DeathAshFlake, ParticleStyle{
        .material = std::string(DeathAshMaterials[1]), .minLifeTicks = 31, .maxLifeTicks = 59,
        .minSpeed = 0.36f, .maxSpeed = 1.08f, .coneAngleRadians = 0.79f,
        .acceleration = {0.49f, -0.15f, 0.23f}, .startSize = 0.085f, .endSize = 0.018f,
        .startColor = {0.45f, 0.40f, 0.43f, 0.78f}, .endColor = {0.25f, 0.22f, 0.25f, 0.0f}
    });
    catalog.emplace(DeathAshDust, ParticleStyle{
        .material = std::string(DeathAshMaterials[2]), .minLifeTicks = 38, .maxLifeTicks = 65,
        .minSpeed = 0.20f, .maxSpeed = 0.71f, .coneAngleRadians = 0.81f,
        .acceleration = {0.42f, 0.11f, 0.18f}, .startSize = 0.33f, .endSize = 0.15f,
        .startColor = {0.21f, 0.19f, 0.22f, 0.39f}, .endColor = {0.33f, 0.31f, 0.34f, 0.0f}
    });
    struct Palette {
        WandPalette id;
        glm::vec3 accent;
        glm::vec3 shadow;
    };
    constexpr Palette palettes[] = {
        {WandPalette::Fire,      {1.00f, 0.43f, 0.09f}, {0.64f, 0.16f, 0.035f}},
        {WandPalette::Ice,       {0.34f, 0.82f, 1.00f}, {0.10f, 0.39f, 0.67f}},
        {WandPalette::Lightning, {0.75f, 0.54f, 1.00f}, {0.34f, 0.19f, 0.70f}},
        {WandPalette::Earth,     {1.00f, 0.70f, 0.30f}, {0.47f, 0.28f, 0.10f}},
        {WandPalette::Wind,      {0.53f, 1.00f, 0.87f}, {0.19f, 0.49f, 0.42f}},
        {WandPalette::Water,     {0.10f, 0.64f, 1.00f}, {0.06f, 0.27f, 0.71f}},
        {WandPalette::Physical,  {0.90f, 0.83f, 0.68f}, {0.42f, 0.34f, 0.25f}},
        {WandPalette::Arcane,    {0.95f, 0.35f, 1.00f}, {0.50f, 0.13f, 0.68f}},
        {WandPalette::Poison,    {0.62f, 1.00f, 0.23f}, {0.26f, 0.45f, 0.08f}},
        {WandPalette::Healing,   {0.95f, 1.00f, 0.46f}, {0.39f, 0.53f, 0.18f}},
    };
    for (const auto& [palette, accent, shadow] : palettes) {
        const auto hot = glm::mix(accent, glm::vec3(1.0f), 0.74f);
        const float strength = palette == WandPalette::Physical ? 0.64f : 1.0f;
        catalog.emplace(wandStyle(palette, WandLayer::Core), ParticleStyle{
            .material = std::string(WandMaterials[0]), .blend = ParticleBlend::Additive,
            .particlesPerSecond = 120, .minLifeTicks = 3, .maxLifeTicks = 5,
            .minSpeed = 0.04f, .maxSpeed = 0.12f, .coneAngleRadians = 0.32f,
            .startSize = 0.37f * strength, .endSize = 0.09f,
            .startColor = {hot, 0.90f}, .endColor = {accent, 0.0f}
        });
        catalog.emplace(wandStyle(palette, WandLayer::Trail), ParticleStyle{
            .material = std::string(WandMaterials[0]), .particlesPerSecond = 180,
            .minLifeTicks = 11, .maxLifeTicks = 18, .minSpeed = 0.08f, .maxSpeed = 0.36f,
            .coneAngleRadians = 0.65f, .acceleration = {0.0f, 0.7f, 0.0f},
            .startSize = 0.36f * strength, .endSize = 0.14f,
            .startColor = {glm::mix(accent, shadow, 0.18f), 0.48f}, .endColor = {shadow, 0.0f}
        });
        catalog.emplace(wandStyle(palette, WandLayer::Flare), ParticleStyle{
            .material = std::string(WandMaterials[1]), .blend = ParticleBlend::Additive,
            .minLifeTicks = 8, .maxLifeTicks = 8,
            .startSize = 1.38f * strength, .endSize = 0.62f * strength,
            .startColor = {hot, 1.0f}, .endColor = {accent, 0.0f}
        });
        catalog.emplace(wandStyle(palette, WandLayer::Sparks), ParticleStyle{
            .material = std::string(WandMaterials[2]), .blend = ParticleBlend::Additive,
            .minLifeTicks = 12, .maxLifeTicks = 25, .minSpeed = 1.3f, .maxSpeed = 3.6f,
            .coneAngleRadians = 0.52f, .acceleration = {0.0f, -2.0f, 0.0f},
            .startSize = 0.29f * strength, .endSize = 0.075f,
            .startColor = {accent, 0.9f}, .endColor = {shadow, 0.0f}
        });
    }
    return catalog;
}

}
