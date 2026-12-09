#include "../EfectosParticulasCombate.h"
#include "../ParticleJson.h"
#include "../../ParticlePlayback.h"
#include "../../ParticleSystem.h"
#include "Paths.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {

using namespace bm::anim;
using namespace bm::particles;

void check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}

void checkProgress() {
    for (double duration : {1.5, 1.875}) {
        float previous = 0.0f;
        check(deathDissolveProgress(-1.0 / 60, duration) == 0.0f &&
            deathDissolveProgress(0.0, duration) < .1f, "Keeps the silhouette at the start");
        for (int i = 0; i <= 120; ++i) {
            const float p = deathDissolveProgress(i / 60.0, duration);
            check(p >= previous && p <= 1.0f, "Monotonic ash mask");
            previous = p;
        }
        check(deathDissolveProgress(duration, duration) == 1.0f, "Completes exactly at the end of the clip");
        check(deathDissolveProgress(.5, duration) < .4f, "Preserves the first part of the fall");
    }
}

void checkSurface(const std::string& file, double duration) {
    const auto model = std::make_shared<const ImportedModel>(AssimpModelLoader::load(
        dataPath("posibleProyecto/assets/" + file + ".glb")));
    auto a = DeathAshPose::find(model, "death_dissolve");
    auto b = DeathAshPose::find(model, "death_dissolve");
    check(a && b && std::abs(a->durationSeconds() - duration) < .001, "Clip duration from GLB");
    const glm::mat4 yaw = glm::rotate(glm::mat4(1), glm::radians(150.0f), glm::vec3(0, 1, 0));
    const glm::mat4 world = glm::translate(glm::mat4(1), glm::vec3(5, 2, -3)) * yaw;
    std::size_t count = 0;
    glm::vec3 lo(1000), hi(-1000);
    for (int tick = 0; tick <= 120; ++tick) {
        const auto local = a->detach(tick / 60.0, glm::mat4(1));
        const auto rotated = b->detach(tick / 60.0, world);
        check(local.size() == rotated.size(), "Same surface mask after rotation and translation");
        for (std::size_t i = 0; i < local.size(); ++i) {
            const auto& from = local[i];
            const glm::vec3 expected = glm::vec3(world * glm::vec4(from.position, 1.0f));
            check(glm::length(rotated[i].position - expected) < .001f, "The ash follows the posed surface in world coordinates");
            lo = glm::min(lo, from.position);
            hi = glm::max(hi, from.position);
            check(std::abs(glm::length(from.normal) - 1.0f) < .001f, "Surface direction is finite and normalized");
        }
        count += local.size();
        if (tick == 0) check(!local.empty() && local.size() <= 10, "Sparse emission on the death tick");
        if (tick >= duration * 60 + 1) check(local.empty(), "No further samples after the end");
    }
    check(count >= 380 && count <= 420 && hi.y - lo.y > .90f && hi.z - lo.z > .80f,
        "Ash comes from multiple surfaces through the fall");
}

void checkEventsAndReplay() {
    GestorParticulasLogica manager(presets::makeCombatCatalog());
    EfectosParticulasCombate effects(manager);
    const DatosVidaParticulas left{1, 2, {0, 0, 0}, 25, 0};
    const DatosVidaParticulas right{2, 1, {8, 0, 0}, 25, 0};
    const DeathAshPoint pointA{{0, 1, 0}, {0, 1, 0}};
    const DeathAshPoint pointB{{8, 1, 0}, {0, 0, 1}};
    std::vector<ParticleFrame> frames;
    effects.actualizarDesintegracionPersonaje(1, std::span(&pointA, 1), false);
    frames.push_back(manager.registrarFrame(0));
    check(frames[0].bursts.empty(), "Living character cannot emit ash");
    effects.alMorirPersonaje(left);
    effects.actualizarDesintegracionPersonaje(1, std::span(&pointA, 1), false);
    frames.push_back(manager.registrarFrame(1));
    effects.alMorirPersonaje(left);
    effects.alMorirPersonaje(right);
    effects.actualizarDesintegracionPersonaje(1, std::span(&pointA, 1), true);
    effects.actualizarDesintegracionPersonaje(2, std::span(&pointB, 1), false);
    frames.push_back(manager.registrarFrame(2));
    check(frames[1].bursts.size() == 2 && frames[2].bursts.size() == 3 &&
        frames[2].bursts.front().styleId == presets::DeathAshFlake &&
        frames[2].bursts.back().position == pointB.position, "Duplicate death preserves the independent progress");
    check(!effects.tieneDesintegracion(1) && effects.tieneDesintegracion(2), "Finishing one death keeps the other");
    effects.actualizarDesintegracionPersonaje(2, {}, true);
    for (std::size_t i = 3; i < 80; ++i) {
        frames.push_back(manager.registrarFrame(i));
        check(frames.back().emitters.empty() && frames.back().bursts.empty(), "No orphaned emitters");
    }

    auto styles = particleJson::leerEstilos(particleJson::escribirEstilos(manager.estilos()));
    frames = particleJson::leerFrames(particleJson::escribirFrames(frames), styles, frames.size());
    ParticleSystem particles;
    particles.setStyles(std::move(styles));
    ParticlePlayback replay(particles);
    replay.setFrames(std::move(frames), 60);
    replay.seek(20);
    check(!particles.particles().empty(), "Residual ash survives the body");
    const std::vector<Particle> expected(particles.particles().begin(), particles.particles().end());
    replay.seek(79);
    check(particles.particles().empty(), "Ash dissipates completely");
    replay.seek(20);
    check(std::ranges::equal(particles.particles(), expected, [](const auto& a, const auto& b) {
        return a.position == b.position && a.size == b.size && a.color == b.color && a.ageTicks == b.ageTicks;
    }), "Deterministic rewind and replay");
}

}

int main() {
    try {
        checkProgress();
        checkSurface("mago_fuego_varita1", 1.875);
        checkSurface("maga_hielo_varita1", 1.5);
        checkEventsAndReplay();
        std::cout << "Death ash tests passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
