#include "../EfectosParticulasCombate.h"
#include "../ParticleJson.h"
#include "../../ParticlePlayback.h"
#include "../../ParticleSystem.h"
#include "hechizosGestor.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {

using namespace bm::particles;
using namespace presets;
constexpr int TicksPerSecond = 60;
constexpr float Step = 1.0f / TicksPerSecond;

void comprobar(bool ok, const char* mensaje) {
    if (!ok) throw std::runtime_error(mensaje);
}

DatosHechizoParticulas datos(const Hechizo& hechizo) {
    return {hechizo.getId(), hechizo.getName(), hechizo.getElement(), hechizo.getIdEntidad(),
        hechizo.getLanzador(), hechizo.getPosition(), hechizo.getDirection()};
}

bool esEstela(ParticleStyleId estilo) {
    return estilo == FireBallTrailCinders || estilo == FireBallTrailSparks;
}

struct PruebaVuelo {
    explicit PruebaVuelo(std::size_t capacidad) : hechizos(capacidad, ids) {
        hechizos.registrarHechizo(0, "fire_ball", ElementType::Fire, 0, 0, 0, 8, .5f,
            glm::vec3(1), 2, MovementPattern::Parabolic, CastType::Projectile, {}, .15f);
        hechizos.registrarHechizo(1, "ice_lance", ElementType::ICE, 0, 0, 0, 12, .5f,
            glm::vec3(1), 2, MovementPattern::Linear, CastType::Projectile);
        hechizos.setObservadorProyectiles([this](EventoProyectil evento, const Hechizo& hechizo,
                                               const ContactoProyectil* contacto) {
            const auto informacion = datos(hechizo);
            switch (evento) {
            case EventoProyectil::Lanzamiento: efectos.alLanzarHechizo(informacion); break;
            case EventoProyectil::Rebote:
                efectos.alRebotarHechizo({informacion, contacto->posicion, contacto->normal, contacto->direccionEntrante});
                break;
            case EventoProyectil::Expiracion: efectos.alFinalizarHechizo(informacion, MotivoFinHechizo::Expiracion); break;
            case EventoProyectil::Destruccion: efectos.alFinalizarHechizo(informacion, MotivoFinHechizo::Destruccion); break;
            case EventoProyectil::ImpactoSuperficie:
                efectos.alImpactarSuelo({informacion, contacto->posicion, contacto->normal, contacto->direccionEntrante});
                efectos.alFinalizarHechizo(informacion, MotivoFinHechizo::Superficie);
                break;
            case EventoProyectil::FinCombate: efectos.alFinalizarHechizo(informacion, MotivoFinHechizo::FinCombate); break;
            }
        });
    }

    ParticleFrame registrar() {
        for (const auto& hechizo : hechizos.getActiveHechizos()) {
            if (hechizo->IsActive()) efectos.actualizarHechizo(datos(*hechizo));
        }
        efectos.registrarDescargas();
        return gestor.registrarFrame(tick++);
    }

    GeneradorIds ids;
    HechizosGestor hechizos;
    GestorParticulasLogica gestor{makeCombatCatalog()};
    EfectosParticulasCombate efectos{gestor};
    std::size_t tick = 0;
};

void probarCicloDeVuelo() {
    PruebaVuelo prueba(3);
    auto& hechizos = prueba.hechizos;
    EstadoDisparo doble;
    doble.mods.etiquetas = ETQ_REBOTE;
    doble.mods.rebotes = 1;
    doble.anadirProyectil(0);
    doble.anadirProyectil(0);
    const glm::vec3 origen(0, 1, 0), direccion(1, -1, 0), suelo(0, 1, 0);
    comprobar(hechizos.spawnDisparo(doble, origen, direccion, 100) == 2, "Multicast crea dos proyectiles");
    hechizos.spawnSpell(1, origen, direccion, 101);

    const auto& primero = *hechizos.getActiveHechizos().front();
    const auto idOriginal = primero.getIdEntidad();
    prueba.efectos.alLanzarHechizo(datos(primero));
    const auto salida = prueba.registrar();
    comprobar(salida.emitters.size() == 4, "Cada bola tiene dos emisores y un evento repetido no los duplica");
    for (const auto& emisor : salida.emitters) {
        const auto vinculo = prueba.gestor.vinculoDe(emisor.emitterId);
        comprobar(esEstela(emisor.styleId) && vinculo && vinculo->tipo == TipoVinculo::Hechizo &&
            vinculo->propietario >= idOriginal && vinculo->propietario <= idOriginal + 1 &&
            emisor.startTick == 0, "Emisor vinculado a la instancia de fire_ball desde su lanzamiento");
    }

    hechizos.update(.2f);
    const auto bajada = prueba.registrar();
    auto* slot = hechizos.getActiveHechizos().front().get();
    hechizos.procesarChoqueSuperficie(slot, suelo, .2f);
    const auto rebote = prueba.registrar();
    comprobar(slot->getDirection().y > 0 && rebote.emitters.size() == 4, "El rebote mantiene la estela");
    for (std::size_t i = 0; i < 2; ++i) {
        const auto& emisor = rebote.emitters[i];
        comprobar(emisor.emitterId == salida.emitters[i].emitterId && emisor.seed == salida.emitters[i].seed &&
            emisor.startTick == salida.emitters[i].startTick && emisor.position != bajada.emitters[i].position &&
            glm::dot(emisor.position - slot->getPosition(), slot->getDirection()) < 0 &&
            glm::dot(emisor.direction, slot->getDirection()) < 0,
            "El emisor conserva identidad y sigue la tangente reflejada desde atras");
    }

    prueba.efectos.alImpactarPersonaje({datos(*slot), slot->getPosition(), suelo, slot->getDirection(), 101});
    hechizos.destroySpell(slot);
    const auto destruccion = prueba.registrar();
    comprobar(destruccion.emitters.size() == 2 &&
        destruccion.emitters.front().emitterId == salida.emitters[2].emitterId &&
        !prueba.gestor.vinculoDe(salida.emitters.front().emitterId), "El impacto retira solo su estela");

    hechizos.spawnSpell(0, origen, direccion, 100);
    const auto reutilizado = prueba.registrar();
    comprobar(slot->IsActive() && slot->getIdEntidad() != idOriginal && reutilizado.emitters.size() == 4 &&
        reutilizado.emitters.back().emitterId > salida.emitters.back().emitterId,
        "Reutilizar el slot crea una identidad de proyectil y emisores nuevos");
    hechizos.procesarChoqueSuperficie(slot, suelo, .2f);
    comprobar(prueba.registrar().emitters.size() == 2, "El choque con el suelo detiene la emision");
    hechizos.update(2.0f);
    comprobar(prueba.registrar().emitters.empty(), "La expiracion detiene la emision");
    hechizos.spawnSpell(0, origen, direccion, 100);
    hechizos.emptySpells();
    comprobar(prueba.registrar().emitters.empty(), "Fin de combate elimina incluso un lanzamiento del mismo tick");
}

void probarReplayDeEstela() {
    PruebaVuelo prueba(8);
    std::vector<ParticleFrame> frames;
    EstadoDisparo multicast;
    for (int i = 0; i < 4; ++i) multicast.anadirProyectil(0);
    comprobar(prueba.hechizos.spawnDisparo(multicast, {-4, 2, 0}, {1, .2f, 0}, 100) == 4 &&
        prueba.hechizos.spawnDisparo(multicast, {4, 2, 1}, {-1, .2f, 0}, 101) == 4,
        "Dos lanzadores simultaneos con multicast");
    for (int tick = 0; tick < 100; ++tick) {
        if (tick == 48) prueba.hechizos.emptySpells();
        prueba.hechizos.update(Step);
        frames.push_back(prueba.registrar());
    }
    comprobar(frames.front().emitters.size() == 16 && frames[48].emitters.empty(), "Inicio y fin en el tick grabado");

    const auto estilos = particleJson::leerEstilos(particleJson::escribirEstilos(prueba.gestor.estilos()));
    ParticleSystem sistema;
    sistema.setStyles(estilos);
    ParticlePlayback replay(sistema);
    replay.setFrames(particleJson::leerFrames(particleJson::escribirFrames(frames), estilos, frames.size()), TicksPerSecond);
    std::size_t maximo = 0;
    for (int tick = 0; tick <= 47; ++tick) {
        replay.seek(tick);
        const auto vivas = std::ranges::count_if(sistema.particles(), [](const auto& p) { return esEstela(p.styleId); });
        maximo = (std::max)(maximo, static_cast<std::size_t>(vivas));
    }
    comprobar(maximo > 150 && maximo < 8 * 50, "Ocho bolas mantienen un presupuesto acotado");
    const std::vector<Particle> referencia(sistema.particles().begin(), sistema.particles().end());
    const auto comparar = [&](int tick) {
        replay.seek(tick);
        comprobar(std::ranges::equal(referencia, sistema.particles(), [](const Particle& a, const Particle& b) {
            return a.position == b.position && a.velocity == b.velocity && a.color == b.color && a.size == b.size &&
                a.rotation == b.rotation && a.ageTicks == b.ageTicks && a.lifeTicks == b.lifeTicks && a.styleId == b.styleId;
        }), "El mismo tick reproduce exactamente las mismas particulas y en el mismo orden");
    };
    comparar(47);
    replay.seek(48);
    comprobar(std::ranges::any_of(sistema.particles(), [](const auto& p) { return esEstela(p.styleId); }) &&
        std::ranges::none_of(sistema.particles(), [](const auto& p) { return esEstela(p.styleId) && p.ageTicks == 0; }),
        "Al terminar quedan particulas en el mundo y no hay nacimientos");
    replay.seek(99);
    comprobar(sistema.particles().empty(), "Todos los residuos se extinguen");
    comparar(47);
    replay.seek(12);
    comparar(47);
    replay.setFrames({{}}, TicksPerSecond);
    replay.seek(0);
    comprobar(sistema.particles().empty(), "Al cambiar de replay se limpia la estela anterior");
    std::cout << "Peak live trail particles (8 fireballs): " << maximo << '\n';
}

}

int main() {
    try {
        probarCicloDeVuelo();
        probarReplayDeEstela();
        std::cout << "Fireball trail tests passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
