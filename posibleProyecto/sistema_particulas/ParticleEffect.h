#pragma once

#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>

namespace bm::particles {

using ParticleStyleId = std::uint32_t;

enum class ParticleBlend { Alpha, Additive };
enum class ParticleEmission { Directional, Radial };

struct ParticleStyle {
    std::string material;
    ParticleBlend blend = ParticleBlend::Alpha;
    ParticleEmission emission = ParticleEmission::Directional;
    float particlesPerSecond = 0.0f;
    int minLifeTicks = 1;
    int maxLifeTicks = 1;
    float minSpeed = 0.0f;
    float maxSpeed = 0.0f;
    glm::vec3 direction{0.0f, 1.0f, 0.0f};
    float coneAngleRadians = 0.0f; // Semiangulo de apertura.
    glm::vec3 acceleration{0.0f};
    float startSize = 1.0f;
    float endSize = 1.0f;
    glm::vec4 startColor{1.0f};
    glm::vec4 endColor{1.0f, 1.0f, 1.0f, 0.0f};
};

// La clave del catalogo identifica el estilo en el replay.
using ParticleStyleCatalog = std::unordered_map<ParticleStyleId, ParticleStyle>;

namespace presets {
inline constexpr ParticleStyleId Fire = 1;
inline constexpr ParticleStyleId Smoke = 2;
inline constexpr ParticleStyleId MagicTrail = 3;
inline constexpr ParticleStyleId Explosion = 4;
inline constexpr ParticleStyleId FireBallReleaseFlash = 5;
inline constexpr ParticleStyleId FireBallReleaseCore = 6;
inline constexpr ParticleStyleId FireBallReleaseJet = 7;
inline constexpr ParticleStyleId FireBallReleaseSparks = 8;
inline constexpr ParticleStyleId FireBallReleaseEmbers = 9;
inline constexpr ParticleStyleId FireBallTrailCinders = 10;
inline constexpr ParticleStyleId FireBallTrailSparks = 11;
inline constexpr ParticleStyleId DeathAshChar = 140;
inline constexpr ParticleStyleId DeathAshFlake = 141;
inline constexpr ParticleStyleId DeathAshDust = 142;
inline constexpr ParticleStyleId DamageVitalShards = 143;
inline constexpr ParticleStyleId DamageMagicWisps = 144;
inline constexpr std::array<std::string_view, 2> DamageMaterials{
    "damage_vital_shard", "damage_magic_wisp"
};
inline constexpr std::array<std::string_view, 3> DeathAshMaterials{
    "death_ash_char", "death_ash_flake", "death_ash_dust"
};
inline constexpr std::array<std::string_view, 3> FireBallReleaseMaterials{
    "fire_release_flash", "fire_release_flame", "fire_release_spark"
};
inline constexpr std::array<std::string_view, 2> FireBallTrailMaterials{
    "fire_trail_cinder", "fire_trail_spark"
};

ParticleStyleCatalog makeCatalog();

// Cada paleta reserva cuatro IDs consecutivos en el replay.
enum class WandPalette : ParticleStyleId {
    Fire = 100, Ice = 104, Lightning = 108, Earth = 112, Wind = 116,
    Water = 120, Physical = 124, Arcane = 128, Poison = 132, Healing = 136
};
enum class WandLayer : ParticleStyleId { Core, Trail, Flare, Sparks };
constexpr ParticleStyleId wandStyle(WandPalette palette, WandLayer layer) {
    return static_cast<ParticleStyleId>(palette) + static_cast<ParticleStyleId>(layer);
}
inline constexpr std::array<std::string_view, 3> WandMaterials{
    "wand_glow", "wand_flare", "wand_spark"
};
ParticleStyleCatalog makeCombatCatalog();
}

}
