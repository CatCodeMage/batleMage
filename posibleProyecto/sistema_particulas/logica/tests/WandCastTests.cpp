#include "../EfectosParticulasCombate.h"
#include "../ParticleJson.h"
#include "../../ParticlePlayback.h"
#include "../../ParticleSystem.h"
#include "Paths.h"
#include "Transform.h"
#include "hechizosGestor.h"
#include "skeleton_animation/Animator.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {

using namespace bm::particles;
using namespace bm::particles::presets;
using namespace bm::anim;

void check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}

void checkPose(const char* path, double duration) {
    auto model = std::make_shared<const ImportedModel>(AssimpModelLoader::load(dataPath(path)));
    const auto wand = WandCastPose::find(model, "cast_spell");
    check(wand.has_value() && std::abs(wand->durationSeconds() - duration) < .001, "Clip and wand mesh");
    const auto mesh = std::ranges::find_if(model->meshes, [&](const ImportedMesh& part) {
        return model->nodes.at(part.attachedNode).name == "Varita_1";
    });
    const auto clip = std::ranges::find(model->clips, "cast_spell", &ImportedClip::name);
    Animator animator(std::make_shared<Skeleton>(model));
    animator.play(std::make_shared<AnimationClip>(model, clip - model->clips.begin()), false);

    // Medidas independientes de los vertices POSITION del GLB, en el espacio de la malla.
    const glm::vec4 tip(.000030026f, -.000978265f, -.650030851f, 1.0f);
    const glm::vec4 grip(.000022740f, .009932299f, .000364273f, 1.0f);
    const auto meshIndex = static_cast<std::size_t>(mesh - model->meshes.begin());
    for (const float yaw : {0.0f, 1.57f, -2.40f}) {
        const auto modelMatrix = Transform{{4, 1, -3}, {0, yaw, 0}, {1.1f, 1.2f, .9f}}.toMatrix();
        glm::vec3 previous = wand->sample(0, modelMatrix).position;
        float distance = 0;
        for (int tick = 0; tick <= 100; ++tick) {
            double seconds = tick / 60.0;
            animator.setTime(seconds);
            const auto renderMatrix = modelMatrix * animator.meshTransform(meshIndex);
            const auto pose = wand->sample(seconds, modelMatrix);
            const glm::vec3 expected = glm::vec3(renderMatrix * tip);
            check(glm::length(pose.position - expected) < .002f, "Wand tip matches rendered mesh");
            check(glm::dot(pose.direction, glm::normalize(glm::vec3(renderMatrix * (tip - grip)))) > .9999f,
                "Wand direction matches rendered mesh");
            if (tick <= 17) distance += glm::length(pose.position - previous);
            previous = pose.position;
        }
        check(distance > .5f, "The visible first 18 ticks move the wand");
    }
}

void checkSkinnedWands() {
    struct Reference {
        const char* model;
        int variant;
        const char* bone;
        glm::vec4 tip;
        glm::vec4 grip;
    };
    // Centros de los extremos del GLB medidos en coordenadas POSITION mediante
    // el eje principal de sus vertices. La referencia usa las matrices de render.
    const Reference references[] = {
        {"maga_kaykit", 1, "hand.r",
            {-1.17669934f, 0.857270982f, -0.181639307f, 1.0f}, {-0.570717592f, 0.733744239f, 0.0193492054f, 1.0f}},
        {"maga_kaykit", 2, "hand.r",
            {-1.17964754f, 0.859303167f, -0.181830977f, 1.0f}, {-0.582755001f, 0.697903785f, 0.0269572087f, 1.0f}},
        {"maga_kaykit", 3, "hand.r",
            {-1.17728348f, 0.85773695f, -0.180957505f, 1.0f}, {-0.569186865f, 0.729098592f, 0.0126096516f, 1.0f}},
        {"maga_kaykit", 4, "hand.r",
            {-1.10885392f, 0.86383392f, -0.152286901f, 1.0f}, {-0.508364913f, 0.71010287f, 0.0356506202f, 1.0f}},
        {"scarlet_mage", 1, "J_Bip_R_Hand",
            {-1.175242f, 1.49122087f, -0.200198956f, 1.0f}, {-0.573934938f, 1.34666465f, 0.000797068516f, 1.0f}},
        {"scarlet_mage", 2, "J_Bip_R_Hand",
            {-1.17811835f, 1.49334763f, -0.200397777f, 1.0f}, {-0.587187826f, 1.31125046f, 0.00838253154f, 1.0f}},
        {"scarlet_mage", 3, "J_Bip_R_Hand",
            {-1.17580625f, 1.49172329f, -0.199515848f, 1.0f}, {-0.57257225f, 1.34195002f, -0.00593406631f, 1.0f}},
        {"scarlet_mage", 4, "J_Bip_R_Hand",
            {-1.10571747f, 1.50055988f, -0.164590026f, 1.0f}, {-0.510956748f, 1.32597217f, 0.02330858f, 1.0f}},
        {"trump", 1, "DEF-hand.R",
            {-1.10006089f, 0.810829049f, -0.119768578f, 1.0f}, {-0.539555873f, 1.07857391f, 0.0726186466f, 1.0f}},
        {"trump", 2, "DEF-hand.R",
            {-1.10359949f, 0.810723911f, -0.120088358f, 1.0f}, {-0.527492042f, 1.0428346f, 0.0803418697f, 1.0f}},
        {"trump", 3, "DEF-hand.R",
            {-1.10080153f, 0.810879709f, -0.119110613f, 1.0f}, {-0.535589127f, 1.07562474f, 0.0659367873f, 1.0f}},
        {"trump", 4, "DEF-hand.R",
            {-1.11512855f, 0.832212677f, -0.108409229f, 1.0f}, {-0.540880442f, 1.0726377f, 0.0704236721f, 1.0f}},
    };
    for (const auto& reference : references) {
        const std::string variant = std::to_string(reference.variant);
        const auto path = dataPath(std::string("posibleProyecto/assets/") + reference.model +
            "_varita" + variant + ".glb");
        auto model = std::make_shared<const ImportedModel>(AssimpModelLoader::load(path));
        const auto wand = WandCastPose::find(model, "cast_spell");
        check(wand.has_value() && wand->durationSeconds() > 0, "Skinned wand and cast clip");
        const auto mesh = std::ranges::find_if(model->meshes, [&](const ImportedMesh& part) {
            return model->nodes.at(part.attachedNode).name == "Varita_" + variant;
        });
        check(mesh != model->meshes.end() && mesh->bones.size() == 1, "Wand mesh has one bone");
        check(model->nodes.at(mesh->bones.front().nodeIndex).name == reference.bone, "Wand follows the right hand");
        const auto clip = std::ranges::find(model->clips, "cast_spell", &ImportedClip::name);
        const auto meshIndex = static_cast<std::size_t>(mesh - model->meshes.begin());
        Animator animator(std::make_shared<Skeleton>(model));
        animator.play(std::make_shared<AnimationClip>(model, clip - model->clips.begin()), false);
        float maxError = 0.0f;
        float minAlignment = 1.0f;
        for (const float yaw : {0.0f, 1.57f, -2.40f}) {
            const auto world = Transform{{4, 1, -3}, {0, yaw, 0}, {1.1f, 1.2f, .9f}}.toMatrix();
            for (int tick = 0; tick <= std::ceil(60.0 * wand->durationSeconds()); ++tick) {
                const double seconds = tick / 60.0;
                animator.setTime(seconds);
                const auto rendered = world * animator.meshTransform(meshIndex) * animator.boneMatrices(meshIndex)[0];
                const auto pose = wand->sample(seconds, world);
                const float error = glm::length(pose.position - glm::vec3(rendered * reference.tip));
                const float alignment = glm::dot(pose.direction,
                    glm::normalize(glm::vec3(rendered * (reference.tip - reference.grip))));
                check(std::isfinite(error) && std::isfinite(alignment), "Skinned wand pose must be finite");
                maxError = (std::max)(maxError, error);
                minAlignment = (std::min)(minAlignment, alignment);
            }
        }
        const float maxDegrees = glm::degrees(std::acos(std::clamp(minAlignment, -1.0f, 1.0f)));
        std::cout << reference.model << ' ' << variant << " max error " << maxError << ", "
                  << maxDegrees << " degrees\n";
        check(maxError < .002f, "Skinned wand tip matches rendered geometry");
        check(maxDegrees < 2.0f, "Skinned wand direction matches rendered geometry");
    }
}

void checkShotEvents() {
    GeneradorIds ids;
    HechizosGestor manager(2, ids);
    manager.registrarHechizo(0, "fire_ball", ElementType::Fire, 1, 10, 0, 4, .5f, glm::vec3(1), 1);
    manager.registrarHechizo(1, "ice_lance", ElementType::ICE, 1, 10, 0, 4, .5f, glm::vec3(1), 1);
    manager.registrarHechizo(2, "healing", ElementType::Water, 1, -10, 0, 0, .5f, glm::vec3(1), 1,
        MovementPattern::Static, CastType::Self);
    manager.registrarHechizo(3, "frost_nova", ElementType::ICE, 1, 10, 0, 0, .5f, glm::vec3(1), 1,
        MovementPattern::Static, CastType::AreaOfEffect, DatosZona{.forma = Esfera{2}, .duracion = 1});
    std::vector<std::pair<EntityId, int>> cast;
    manager.setObservadorDisparos([&](EntityId caster, const SpellDefinitionComponent& spell) {
        cast.emplace_back(caster, spell.id);
    });
    EstadoDisparo batch;
    batch.anadirProyectil(0);
    batch.anadirProyectil(1);
    const glm::vec3 origin(0), direction(0, 0, 1);
    check(manager.spawnDisparo(batch, origin, direction, 7) == 2 && cast.size() == 1 &&
        cast.front() == std::pair{7, 0}, "Multicast releases once with the first card");
    check(!manager.spawnSpell(0, origin, direction, 7) && cast.size() == 1, "Full pool cannot release a flash");
    check(manager.spawnSpell(2, origin, direction, 9) && manager.spawnSpell(3, origin, direction, 7) &&
        cast.size() == 3 && cast[1] == std::pair{9, 2} && cast[2] == std::pair{7, 3}, "Self and area releases");
}

void checkPlayback() {
    GestorParticulasLogica manager(makeCombatCatalog());
    EfectosParticulasCombate effects(manager);
    effects.alDispararVarita(1, "fire_ball", ElementType::Fire);
    effects.alDispararVarita(2, "ice_lance", ElementType::ICE);
    std::vector<ParticleFrame> frames;
    for (int tick = 0; tick < 60; ++tick) {
        if (tick == 6) effects.alDispararVarita(1, "arcane_ray", ElementType::Fire);
        const glm::vec3 position(tick * .1f, 2, 0);
        effects.actualizarLanzamiento(1, tick, tick < 23
            ? std::optional(WandTipPose{position, {1, 0, 0}}) : std::nullopt);
        effects.actualizarLanzamiento(2, tick, tick < 8
            ? std::optional(WandTipPose{-position, {-1, 0, 0}}) : std::nullopt);
        frames.push_back(manager.registrarFrame(tick));
    }
    check(frames[0].bursts.size() == 4 && frames[0].emitters.size() == 2, "Simultaneous casts");
    check(frames[3].emitters.size() == 4 && frames[3].bursts.empty(), "Trails join without another release");
    check(frames[6].bursts.size() == 2 && frames[6].bursts[0].styleId == wandStyle(WandPalette::Arcane, WandLayer::Flare)
        && frames[0].emitters[0].emitterId != frames[6].emitters.back().emitterId, "Consecutive shots replace emitters");
    check(frames[8].emitters.size() == 1 && !effects.tieneLanzamiento(1) && !effects.tieneLanzamiento(2) &&
        frames[23].emitters.empty() && frames[23].bursts.empty(), "Interrupted and completed casts clean up");

    const auto catalog = particleJson::escribirEstilos(manager.estilos());
    auto restoredStyles = particleJson::leerEstilos(catalog);
    const auto sequence = particleJson::escribirFrames(frames);
    auto restoredFrames = particleJson::leerFrames(sequence, restoredStyles, frames.size());
    check(particleJson::escribirEstilos(restoredStyles) == catalog &&
        particleJson::escribirFrames(restoredFrames) == sequence, "Wand data round-trips through JSON");

    ParticleSystem particles;
    ParticlePlayback replay(particles);
    particles.setStyles(std::move(restoredStyles));
    replay.setFrames(std::move(restoredFrames), 60);
    replay.seek(0);
    const auto flare = std::ranges::find(particles.particles(), wandStyle(WandPalette::Fire, WandLayer::Flare), &Particle::styleId);
    check(flare != particles.particles().end(), "Release is born on first tick");
    const auto flarePosition = flare->position;
    replay.seek(5);
    check(std::ranges::find(particles.particles(), wandStyle(WandPalette::Fire, WandLayer::Flare), &Particle::styleId)
        ->position == flarePosition, "Spawned particles remain in world space");
    std::vector<Particle> expected(particles.particles().begin(), particles.particles().end());
    replay.seek(5);
    check(particles.particles().front().ageTicks == expected.front().ageTicks, "Paused tick is stable");
    replay.seek(59);
    check(particles.particles().empty(), "Residual particles fade completely");
    replay.seek(5);
    check(std::ranges::equal(particles.particles(), expected, [](const auto& a, const auto& b) {
        return a.position == b.position && a.velocity == b.velocity && a.color == b.color
            && a.size == b.size && a.ageTicks == b.ageTicks && a.lifeTicks == b.lifeTicks
            && a.rotation == b.rotation && a.styleId == b.styleId;
    }), "Deterministic rewind and random properties");
}

void checkFireBallRelease() {
    GestorParticulasLogica manager(makeCombatCatalog());
    EfectosParticulasCombate effects(manager);
    const glm::vec3 origin(0, 0, 0), direction(0, 0, 1), tip(1, 2, 3);
    effects.alLanzarHechizo({0, "fire_ball", ElementType::Fire, 4, 1, origin, direction});
    effects.alLanzarHechizo({0, "fire_ball", ElementType::Fire, 5, 1, origin, direction});
    effects.alDispararVarita(1, "fire_ball", ElementType::Fire);
    effects.actualizarLanzamiento(1, 0, WandTipPose{tip, direction});
    effects.registrarDescargas();
    const auto frame = manager.registrarFrame(0);
    check(std::ranges::count(frame.emitters, wandStyle(WandPalette::Fire, WandLayer::Core),
            &ParticleEmitterState::styleId) == 1 && frame.bursts.size() == 9 &&
        std::ranges::count(frame.bursts, FireBallReleaseFlash, &ParticleBurst::styleId) == 1 &&
        std::ranges::all_of(frame.bursts, [&](const auto& burst) { return burst.position == tip; }),
        "Two fireballs share one flash, on the tip, with their individual jets");
    effects.alLanzarHechizo({0, "fire_ball", ElementType::Fire, 6, 1, origin, direction});
    effects.alDispararVarita(1, "fire_ball", ElementType::Fire);
    effects.actualizarLanzamiento(1, 1, std::nullopt);
    effects.registrarDescargas();
    const auto interrupted = manager.registrarFrame(1);
    check(interrupted.bursts.size() == 5 &&
        std::ranges::all_of(interrupted.bursts, [&](const auto& burst) {
            return burst.position == origin && burst.direction == direction;
        }) &&
        std::ranges::none_of(interrupted.emitters, [](const auto& emitter) {
            return emitter.styleId == wandStyle(WandPalette::Fire, WandLayer::Core);
        }), "A real projectile releases from its spawn if the cast pose is unavailable");

    effects.alLanzarHechizo({0, "fire_ball", ElementType::Fire, 7, 1, origin, direction});
    effects.alDispararVarita(1, "fire_ball", ElementType::Fire);
    effects.actualizarLanzamiento(1, 2, std::nullopt, true);
    effects.registrarDescargas();
    const auto hiddenCast = manager.registrarFrame(2);
    check(hiddenCast.bursts.size() == 5 && hiddenCast.bursts.front().position == origin &&
        effects.tieneLanzamiento(1), "Hit hides the pose without delaying the real release or losing the pending wand");

    effects.actualizarLanzamiento(1, 3, WandTipPose{tip, direction});
    effects.registrarDescargas();
    const auto visibleCast = manager.registrarFrame(3);
    const auto core = std::ranges::find(visibleCast.emitters, wandStyle(WandPalette::Fire, WandLayer::Core),
        &ParticleEmitterState::styleId);
    check(core != visibleCast.emitters.end() && core->position == tip && core->startTick == 3 &&
        visibleCast.bursts.empty(), "The first visible cast pose starts the wand without replaying either flash");
    effects.actualizarLanzamiento(1, 4, std::nullopt, true);
    const auto interruptedAgain = manager.registrarFrame(4);
    check(!effects.tieneLanzamiento(1) && std::ranges::none_of(interruptedAgain.emitters, [](const auto& emitter) {
        return emitter.styleId == wandStyle(WandPalette::Fire, WandLayer::Core);
    }), "An active wand is removed when its cast is interrupted");
}

}

int main() {
    try {
        checkPose("posibleProyecto/assets/mago_fuego_varita1.glb", 5.0 / 3.0);
        checkPose("posibleProyecto/assets/maga_hielo_varita1.glb", 4.0 / 3.0);
        checkSkinnedWands();
        checkShotEvents();
        checkPlayback();
        checkFireBallRelease();
        std::cout << "Wand cast tests passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
