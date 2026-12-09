#include "../EfectosParticulasCombate.h"
#include "../ParticleJson.h"
#include "../../ParticlePlayback.h"
#include "../../ParticleSystem.h"
#include "CombatManager.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <span>
#include <stdexcept>
#include <vector>

namespace {

using namespace bm::particles;
using namespace bm::particles::presets;

void check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}

void observe(Personaje& player, EfectosParticulasCombate& effects) {
    player.setObservadorVida([&effects](const Personaje& p, float before, EntityId source, RitmoDanio rhythm) {
        if (p.getVida() < before)
            effects.alRecibirDanio({p.getId(), source, p.getPosicion(), before - p.getVida(), p.getVida()}, rhythm);
    });
}

void checkImpact() {
    GestorParticulasLogica manager(makeCombatCatalog());
    EfectosParticulasCombate effects(manager);
    const glm::vec3 origin(4, 1, 0), up(0, 1, 0);
    Personaje player(1, origin, 1.0f, nullptr);
    Personaje other(2, -origin, 1.0f, nullptr);
    observe(player, effects);
    observe(other, effects);
    CombatManager combat;
    const CylinderCollider cylinder{origin, 1, 1};
    const SphereCollider near{origin + glm::vec3(.8f, 0, 0), .5f}, far{origin + glm::vec3(3, 0, 0), .5f};
    SpellDefinitionComponent spell{0, "test_spell", ElementType::Water, CastType::Projectile,
        MovementPattern::Linear, 0, 0, 0};
    const auto contact = [&](EntityId source, glm::vec3 normal) {
        effects.alImpactarPersonaje({{0, spell.name, spell.element, source, 2, near.center, -normal},
            origin + normal, normal, -normal, 1});
    };

    check(!combat.procesarImpacto(far, cylinder, spell, player, 20), "Miss");
    check(combat.procesarImpacto(near, cylinder, spell, player, 20), "Zero-damage collision");
    contact(20, up);
    effects.registrarDanio(0);
    check(manager.registrarFrame(0).bursts.empty(), "Contact alone creates no reaction");

    spell.damage = 10.0f;
    combat.procesarImpacto(near, cylinder, spell, player, 20);
    contact(20, {1, 0, 0});
    spell.damage = 16.0f;
    combat.procesarImpacto(near, cylinder, spell, player, 21);
    contact(21, {-1, 0, 0});
    other.recibirDano(10);
    effects.registrarDanio(1);
    const auto frame = manager.registrarFrame(1);
    check(player.getVida() == 74 && other.getVida() == 90 && frame.bursts.size() == 27,
        "One complete reaction per target in a frame");
    check(frame.bursts.front().styleId == DamageVitalShards && frame.bursts.front().position.x < origin.x &&
        frame.bursts.front().position.y > origin.y && frame.bursts.front().direction.x < 0,
        "Strongest real impact determines the first visible side");

    const auto bursts = std::span(frame.bursts);
    const auto checkPattern = [&](std::span<const ParticleBurst> reaction, std::size_t shardCount, glm::vec3 root) {
        const auto shards = reaction.first(shardCount);
        const auto wisps = reaction.subspan(shardCount);
        std::vector<glm::vec3> origins;
        for (const auto& burst : reaction) {
            check(burst.count == 1 && std::ranges::find(origins, burst.position) == origins.end(),
                "Each particle has a separate birth position");
            check(glm::length(glm::vec2(burst.position.x - root.x, burst.position.z - root.z)) < 0.6f,
                "Births stay near the upper body of the target");
            origins.push_back(burst.position);
        }
        check(std::ranges::all_of(shards, [](const auto& b) { return b.styleId == DamageVitalShards; }) &&
            wisps.size() == 4 && std::ranges::all_of(wisps, [](const auto& b) { return b.styleId == DamageMagicWisps; }),
            "Both layers retain the original particle budget");
        const auto height = std::ranges::minmax_element(shards, {}, [](const auto& b) { return b.position.y; });
        check(height.max->position.y - height.min->position.y > 0.3f, "Shards span several heights");
    };
    checkPattern(bursts.first(14), 10, origin);
    checkPattern(bursts.subspan(14), 9, -origin);

    ParticleSystem particles;
    particles.setStyles(manager.estilos());
    ParticlePlayback replay(particles);
    replay.setFrames({{}, frame}, 60);
    replay.seek(1);
    const auto shards = particles.particles().first(10);
    for (const glm::vec3 axis : {glm::vec3(1, 0, 0), glm::vec3(-1, 0, 0),
                                glm::vec3(0, 0, 1), glm::vec3(0, 0, -1)}) {
        check(std::ranges::any_of(shards, [&](const auto& p) { return glm::dot(p.velocity, axis) > 0.4f; }),
            "Actual shard motion fans out on both horizontal axes");
    }

    player.recibirDano(-12, 23);
    effects.registrarDanio(2);
    check(player.getVida() == 86 && manager.registrarFrame(2).bursts.empty(), "Healing creates no reaction");
    player.recibirDano(86, 24);
    player.recibirDano(1, 24);
    effects.registrarDanio(3);
    check(player.getVida() == 0 && manager.registrarFrame(3).bursts.size() == 16,
        "Single reaction for the effective lethal blow");
}

void checkPeriodicAndReplay() {
    GestorParticulasLogica manager(makeCombatCatalog());
    EfectosParticulasCombate effects(manager);
    Personaje a(1, glm::vec3(0), 1.0f, nullptr);
    Personaje b(2, glm::vec3(3, 0, 0), 1.0f, nullptr);
    observe(a, effects);
    observe(b, effects);
    a.aplicarEfecto(EffectType::Burn, 6, 2);
    b.aplicarEfecto(EffectType::Burn, 6, 2);
    std::vector<ParticleFrame> frames;
    for (int tick = 0; tick < 120; ++tick) {
        if (tick < 60) a.update(1.0f / 60.0f);
        if (tick >= 8 && tick < 68) b.update(1.0f / 60.0f);
        if (tick == 6) a.recibirDano(4);
        effects.registrarDanio(tick);
        frames.push_back(manager.registrarFrame(tick));
    }
    check(std::abs(a.getVida() - 90) < .001f && std::abs(b.getVida() - 94) < .001f,
        "Rate limit leaves the periodic damage untouched");
    for (int tick = 0; tick < static_cast<int>(frames.size()); ++tick) {
        const auto& frame = frames[tick];
        check(frame.emitters.empty(), "No permanent aura");
        if (tick == 6) {
            check(frame.bursts.size() == 12 && frame.bursts[0].styleId == DamageVitalShards,
                "Direct damage remains visible inside the periodic window");
        } else if (tick == 0 || tick == 8 || tick == 30 || tick == 32 || tick == 54 || tick == 56) {
            check(frame.bursts.size() == 2 && frame.bursts[0].styleId == DamageMagicWisps &&
                frame.bursts[1].styleId == DamageMagicWisps && frame.bursts[0].count == 1 &&
                frame.bursts[1].count == 1 && frame.bursts[0].position != frame.bursts[1].position,
                "Independent subtle pulses at the fixed interval");
        } else {
            check(frame.bursts.empty(), "No repeated bursts between pulses");
        }
    }

    const auto json = particleJson::escribirFrames(frames);
    auto styles = particleJson::leerEstilos(particleJson::escribirEstilos(manager.estilos()));
    frames = particleJson::leerFrames(json, styles, frames.size());
    check(particleJson::escribirFrames(frames) == json, "Replay serialization preserves the independent event IDs");
    ParticleSystem particles;
    particles.setStyles(std::move(styles));
    ParticlePlayback replay(particles);
    replay.setFrames(std::move(frames), 60);
    replay.seek(11);
    check(!particles.particles().empty(), "Reaction visible after the hit");
    const std::vector<Particle> expected(particles.particles().begin(), particles.particles().end());
    const auto same = [&]() {
        return std::ranges::equal(particles.particles(), expected, [](const auto& a, const auto& b) {
            return a.position == b.position && a.velocity == b.velocity && a.color == b.color &&
                a.size == b.size && a.ageTicks == b.ageTicks && a.rotation == b.rotation;
        });
    };
    replay.seek(11);
    check(same(), "Pause");
    replay.seek(119);
    check(particles.particles().empty(), "Residual wisps expired");
    replay.seek(11);
    check(same(), "Deterministic rewind");
}

void checkIndependentSeeds() {
    GestorParticulasLogica manager(makeCombatCatalog()), reference(makeCombatCatalog());
    EfectosParticulasCombate effects(manager);
    effects.alRecibirDanio({1, 0, glm::vec3(0), 15, 85}, RitmoDanio::Directo);
    effects.registrarDanio(0);
    for (auto* set : {&manager, &reference}) {
        set->crearEmisor(FireBallTrailCinders, glm::vec3(0));
        set->generarExplosion(DeathAshChar, glm::vec3(1), 2);
    }
    auto withDamage = manager.registrarFrame(0);
    std::erase_if(withDamage.bursts, [](const auto& burst) {
        return burst.styleId == DamageVitalShards || burst.styleId == DamageMagicWisps;
    });
    check(particleJson::escribirFrames({withDamage}) == particleJson::escribirFrames({reference.registrarFrame(0)}),
        "Existing emitter and event IDs and random seeds are unchanged");
}

}

int main() {
    try {
        checkImpact();
        checkPeriodicAndReplay();
        checkIndependentSeeds();
        std::cout << "Damage VFX tests passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
