#include "../EfectosParticulasCombate.h"
#include "../GestorParticulasLogica.h"
#include "CombatManager.h"
#include "hechizosGestor.h"
#include "personaje.h"

#include <iostream>
#include <stdexcept>
#include <vector>

namespace {

void comprobar(bool ok, const char* mensaje) {
    if (!ok) throw std::runtime_error(mensaje);
}

void probarProyectiles() {
    struct Muestra { EventoProyectil evento; EntityId id; };
    GeneradorIds ids;
    HechizosGestor gestor(2, ids);
    gestor.registrarHechizo(0, "fire_ball", ElementType::Fire, 1, 10, 0, 4, .5f, glm::vec3(1), .5f,
        MovementPattern::Parabolic, CastType::Projectile, {}, .5f);
    std::vector<Muestra> eventos;
    const glm::vec3 suelo(0, 1, 0), punto(2, 0, 0);
    gestor.setObservadorProyectiles([&](EventoProyectil evento, const Hechizo& hechizo, const ContactoProyectil* contacto) {
        comprobar(hechizo.getIdEntidad() > 0 && hechizo.getId() == 0 && hechizo.getLanzador() == 25,
            "La notificacion conserva tipo, lanzador e ID antes del reset");
        if (contacto) {
            comprobar(contacto->posicion == punto && contacto->normal == suelo && contacto->direccionEntrante.y < 0,
                "Punto, normal y direccion de entrada");
        }
        if (evento == EventoProyectil::Rebote) comprobar(hechizo.getDirection().y > 0, "Direccion tras el rebote");
        eventos.push_back({evento, hechizo.getIdEntidad()});
    });

    EstadoDisparo disparo;
    disparo.mods.etiquetas = ETQ_REBOTE;
    disparo.mods.rebotes = 1;
    disparo.mods.danoExtra = 7;
    disparo.anadirProyectil(0);
    disparo.anadirProyectil(0);
    disparo.anadirProyectil(0);
    const glm::vec3 origen(0, 1, 0), direccion(1, -1, 0);
    comprobar(gestor.spawnDisparo(disparo, origen, direccion, 25) == 2 && eventos.size() == 2 &&
        eventos[0].evento == EventoProyectil::Lanzamiento && eventos[1].evento == EventoProyectil::Lanzamiento &&
        eventos[0].id != eventos[1].id, "Un evento por proyectil real, incluso con pool lleno");
    auto* primero = gestor.getActiveHechizos().front().get();
    const EntityId original = primero->getIdEntidad();
    comprobar(primero->getDamage() == 17, "Modificador de dano");
    gestor.update(.1f);
    comprobar(primero->getPosition().x > origen.x && primero->getIdEntidad() == original &&
        primero->getDirection().y < 0, "Vuelo con ID estable");
    gestor.procesarChoqueSuperficie(primero, suelo, .2f, punto);
    comprobar(primero->IsActive() && eventos.size() == 3 && eventos.back().evento == EventoProyectil::Rebote,
        "El rebote no finaliza el proyectil");
    gestor.procesarChoqueSuperficie(primero, suelo, 0, punto);
    comprobar(eventos.size() == 3, "Contacto al alejarse no genera un evento");

    gestor.destroySpell(primero);
    gestor.destroySpell(primero);
    comprobar(eventos.size() == 4 && eventos.back().evento == EventoProyectil::Destruccion &&
        eventos.back().id == original && primero->getIdEntidad() == INVALID_ENTITY, "Destruccion unica antes del reset");
    comprobar(gestor.spawnSpell(0, origen, direccion, 25) && primero->getIdEntidad() != original, "Reutilizacion del slot");
    const EntityId siguiente = primero->getIdEntidad();
    gestor.procesarChoqueSuperficie(primero, suelo, .2f, punto);
    comprobar(eventos.size() == 6 && eventos[4].evento == EventoProyectil::Lanzamiento &&
        eventos.back().evento == EventoProyectil::ImpactoSuperficie && eventos.back().id == siguiente &&
        !primero->IsActive(), "Lanzamiento y finalizacion en el mismo tick");
    gestor.update(.5f);
    comprobar(eventos.size() == 7 && eventos.back().evento == EventoProyectil::Expiracion, "Expiracion");
    gestor.spawnSpell(0, origen, direccion, 25);
    gestor.emptySpells();
    gestor.emptySpells();
    comprobar(eventos.size() == 9 && eventos.back().evento == EventoProyectil::FinCombate, "Limpieza al terminar");
}

void probarZonas() {
    struct Muestra { EventoZona evento; ZonaId id; glm::vec3 posicion; };
    GeneradorIds ids;
    HechizosGestor gestor(2, ids);
    gestor.registrarHechizo(0, "zona", ElementType::Water, 1, 10, 0, 0, .5f, glm::vec3(1), 1,
        MovementPattern::Static, CastType::AreaOfEffect, DatosZona{.forma = Esfera{2}, .duracion = .1f, .velocidadAvance = 2});
    gestor.registrarHechizo(1, "bomba", ElementType::Fire, 1, 10, 0, 1, .5f, glm::vec3(1), 1,
        MovementPattern::Linear, CastType::Projectile, DatosZona{.forma = Esfera{1}, .duracion = 1});
    gestor.registrarHechizo(2, "healing", ElementType::Water, 1, -25, 0, 0, .5f, glm::vec3(1), 1,
        MovementPattern::Static, CastType::Self);
    std::vector<Muestra> eventos;
    gestor.setObservadorZonas([&](EventoZona evento, const EfectoZona& zona) {
        comprobar(zona.id > 0 && zona.idLanzador == 8 && zona.datos.tieneZona(), "Datos de zona");
        eventos.push_back({evento, zona.id, zona.posicion});
    });
    const glm::vec3 origen(0), direccion(1, 0, 0);
    gestor.spawnSpell(0, origen, direccion, 8);
    gestor.spawnSpell(0, origen, direccion, 8);
    comprobar(eventos.size() == 2 && eventos[0].evento == EventoZona::Creacion &&
        eventos[1].evento == EventoZona::Creacion && eventos[0].id != eventos[1].id &&
        ids.estado() == 1, "IDs de zona independientes");
    gestor.update(.25f);
    comprobar(eventos.size() == 4 && eventos[2].evento == EventoZona::Actualizacion &&
        eventos[2].id == eventos[0].id && eventos[2].posicion.x == .5f, "Avance con identidad estable");
    gestor.update(.1f);
    comprobar(eventos.size() == 6 && eventos[4].evento == EventoZona::Fin && eventos[5].evento == EventoZona::Fin,
        "Fin de zonas al retirarlas");
    gestor.spawnSpell(1, origen, direccion, 8);
    gestor.destroySpell(gestor.getActiveHechizos().front().get());
    comprobar(eventos.size() == 7 && eventos.back().evento == EventoZona::Creacion &&
        eventos.back().id > eventos[1].id, "Zona creada al terminar un proyectil");
    gestor.emptySpells();
    comprobar(eventos.size() == 8 && eventos.back().evento == EventoZona::Fin, "Cierre de zonas restantes");
    gestor.spawnSpell(2, origen, direccion, 8);
    comprobar(eventos.size() == 8 && gestor.getEfectosSobreLanzador().size() == 1 &&
        gestor.getEfectosSobreLanzador().front().carga.dano == -25, "Self conserva su entrega pendiente");
}

void probarVida() {
    struct Muestra { float anterior; float actual; EntityId fuente; RitmoDanio ritmo; };
    Personaje mago(1, glm::vec3(0), 1.0f, nullptr);
    CombatManager combate;
    std::vector<Muestra> eventos;
    mago.setObservadorVida([&](const Personaje& personaje, float vidaAnterior, EntityId fuente, RitmoDanio ritmo) {
        eventos.push_back({vidaAnterior, personaje.getVida(), fuente, ritmo});
    });
    const CylinderCollider magoCollider{glm::vec3(0), 1, 1};
    const SphereCollider cerca{glm::vec3(0), .5f}, lejos{glm::vec3(10, 0, 0), .5f};
    SpellDefinitionComponent golpe{0, "fire_ball", ElementType::Fire, CastType::Projectile,
        MovementPattern::Linear, 0, 24, 0};
    comprobar(!combate.procesarImpacto(lejos, magoCollider, golpe, mago, 17) && eventos.empty(), "Colision rechazada");
    comprobar(combate.procesarImpacto(cerca, magoCollider, golpe, mago, 17) && eventos.size() == 1 &&
        eventos.back().actual == 76 && eventos.back().fuente == 17 &&
        eventos.back().ritmo == RitmoDanio::Directo, "Dano confirmado sin duplicarlo");
    mago.aplicarEfecto(EffectType::Burn, 5, 1);
    mago.update(.2f);
    comprobar(eventos.size() == 2 && eventos.back().actual == 75 &&
        eventos.back().fuente == INVALID_ENTITY && eventos.back().ritmo == RitmoDanio::Periodico,
        "Dano periodico sin proyectil");
    golpe.damage = -50;
    combate.procesarImpacto(cerca, magoCollider, golpe, mago, 18);
    mago.aumentarVida(20);
    comprobar(eventos.size() == 3 && eventos.back().anterior == 75 && eventos.back().actual == 100 &&
        eventos.back().fuente == 18, "Curacion efectiva y tope de vida");
    mago.recibirDano(200, 19);
    mago.recibirDano(10);
    mago.update(.2f);
    comprobar(eventos.size() == 4 && eventos.back().anterior == 100 && eventos.back().actual == 0 &&
        eventos.back().fuente == 19 && mago.yaTieneEstado(EstadoPersonaje::MUERTO), "Muerte unica tras overkill");
}

void probarEventosSinEfectoPropio() {
    using namespace bm::particles;
    GestorParticulasLogica gestor;
    EfectosParticulasCombate efectos(gestor);
    const glm::vec3 posicion(0);
    const DatosHechizoParticulas hechizo{0, "fire_ball", ElementType::Fire, 4, 1, posicion, glm::vec3(1, 0, 0)};
    const DatosImpactoParticulas impacto{hechizo, posicion, glm::vec3(0, 1, 0), hechizo.direccion, 2};
    const DatosVidaParticulas vida{2, 4, posicion, 10, 0};
    efectos.actualizarHechizo(hechizo);
    efectos.alImpactarPersonaje(impacto);
    efectos.alImpactarSuelo(impacto);
    efectos.alRebotarHechizo(impacto);
    efectos.alFinalizarHechizo(hechizo, MotivoFinHechizo::Superficie);
    auto nube = hechizo;
    nube.nombre = "poison_cloud";
    efectos.alLanzarHechizo(nube);
    efectos.alCurarPersonaje(vida);
    efectos.actualizarEfectosPersistentes(0);
    efectos.registrarDescargas();
    const auto frame = gestor.registrarFrame(0);
    comprobar(frame.emitters.empty() && frame.bursts.empty(), "Contacto sin dano, curacion y efectos pendientes no emiten");
}

void probarDescargaBolaDeFuego() {
    using namespace bm::particles;
    GestorParticulasLogica gestor;
    EfectosParticulasCombate efectos(gestor);
    const glm::vec3 origen(2, 1, 0), punta(1, 2, 0), eje(1, 0, 0);
    const DatosHechizoParticulas disparo{0, "fire_ball", ElementType::Fire, INVALID_ENTITY, 1, origen, eje};
    const DatosHechizoParticulas contrario{0, "fire_ball", ElementType::Fire, INVALID_ENTITY, 2, -origen, -eje};

    comprobar(gestor.registrarFrame(0).bursts.empty(), "El efecto no se anticipa al lanzamiento");
    efectos.alLanzarHechizo(disparo);
    efectos.alLanzarHechizo(contrario);
    comprobar(efectos.tieneLanzamiento(1) && efectos.tieneLanzamiento(2), "Se solicita la pose de ambos lanzadores");
    efectos.actualizarLanzamiento(1, 1, bm::anim::WandTipPose{punta, {0, 1, 0}});
    efectos.registrarDescargas();
    const auto frame = gestor.registrarFrame(1);
    comprobar(frame.bursts.size() == 10 && frame.emitters.empty(), "Cinco bursts por proyectil en el mismo tick");
    for (std::size_t i = 0; i < 5; ++i) {
        const auto& primero = frame.bursts[i];
        const auto& segundo = frame.bursts[i + 5];
        comprobar(primero.styleId == presets::FireBallReleaseFlash + i && primero.styleId == segundo.styleId,
            "Cada capa tiene un ID estable");
        comprobar(primero.position == punta && primero.direction == eje &&
            segundo.position == -origen && segundo.direction == -eje, "Punta o nacimiento, con el eje real de cada disparo");
    }

    efectos.actualizarHechizo(disparo);
    efectos.registrarDescargas();
    comprobar(!efectos.tieneLanzamiento(1) && gestor.registrarFrame(2).bursts.empty(), "El vuelo no vuelve a emitir");
}

}

int main() {
    try {
        probarProyectiles();
        probarZonas();
        probarVida();
        probarEventosSinEfectoPropio();
        probarDescargaBolaDeFuego();
        std::cout << "Combat event tests passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
