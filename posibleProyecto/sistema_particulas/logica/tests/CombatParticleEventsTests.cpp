#include "../EfectosParticulasCombate.h"
#include "../GestorParticulasLogica.h"
#include "../ParticleJson.h"
#include "../../ParticlePlayback.h"
#include "../../ParticleSystem.h"
#include "CombatManager.h"
#include "Paths.h"
#include "skeleton_animation/AssimpModelLoader.h"
#include "hechizosGestor.h"
#include "personaje.h"

#include <algorithm>
#include <cmath>
#include <fstream>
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
    efectos.actualizarHechizo(hechizo);
    efectos.alImpactarPersonaje(impacto);
    efectos.alFinalizarHechizo(hechizo, MotivoFinHechizo::Superficie);
    auto nube = hechizo;
    nube.nombre = "poison_cloud";
    efectos.alLanzarHechizo(nube);
    efectos.actualizarEfectosPersistentes(0);
    efectos.registrarDescargas();
    const auto frame = gestor.registrarFrame(0);
    comprobar(frame.emitters.empty() && frame.bursts.empty(), "Contacto sin dano y efectos pendientes no emiten");
}

void probarImpactosSuelo() {
    using namespace bm::particles;
    using namespace bm::particles::presets;
    GestorParticulasLogica gestor(makeCombatCatalog());
    EfectosParticulasCombate efectos(gestor);
    const glm::vec3 normal(0, 1, 0), entrada(0.7f, -0.5f, 0);
    const glm::vec3 tierra(-4, 0, 0), fuego(4, 0, 0), rebote(0, 0, 4), meteor(30, 0, 0);
    const auto contacto = [&](std::string_view nombre, EntityId id, glm::vec3 posicion) {
        return DatosImpactoParticulas{{0, nombre, ElementType::Fire, id, 1, posicion, entrada}, posicion, normal, entrada};
    };
    efectos.alImpactarSuelo(contacto("earth_spike", 4, tierra)); // El parser lo marca Fire por defecto.
    efectos.alImpactarSuelo(contacto("fire_ball", 5, fuego));
    efectos.alRebotarHechizo(contacto("fire_ball", 6, rebote));
    efectos.alRebotarHechizo(contacto("poison_cloud", 7, {-4, 0, 4}));
    efectos.alImpactarSuelo(contacto("meteor", 8, meteor));
    efectos.alImpactarPersonaje(contacto("fire_ball", 9, {50, 0, 0}));
    std::vector<ParticleFrame> frames;
    int pulsosFuego = 0, pulsosRebote = 0, primerPulsoMeteor = -1, ultimoPulsoMeteor = -1;
    std::vector<glm::vec3> focos;
    for (int tick = 0; tick < 275; ++tick) {
        efectos.actualizarEfectosPersistentes(tick);
        frames.push_back(gestor.registrarFrame(tick));
        comprobar(frames.back().emitters.empty(), "El suelo usa pulsos finitos sin emisores huerfanos");
        for (const auto& burst : frames.back().bursts) {
            comprobar(burst.position.y > 0.0f && burst.position.y < 0.28f, "Las emisiones nacen al ras del suelo");
            comprobar(burst.position.x < 40.0f, "El impacto exclusivo contra personaje no levanta polvo");
            if (burst.styleId != GroundCombustionBase && burst.styleId != GroundResidualFlame &&
                burst.styleId != GroundFlameWisp && burst.styleId != GroundResidualEmber) continue;
            comprobar(tick > 0 && tick < 250 && burst.position.x >= -1.4f, "Fuego breve y solo en impactos igneos");
            if (burst.position.x > 20.0f) {
                if (primerPulsoMeteor < 0) primerPulsoMeteor = tick;
                ultimoPulsoMeteor = tick;
            } else if (burst.position.x > 2.0f) {
                if (burst.styleId == GroundCombustionBase &&
                    std::ranges::find(focos, burst.position) == focos.end()) focos.push_back(burst.position);
                if (burst.styleId == GroundResidualFlame || burst.styleId == GroundFlameWisp) ++pulsosFuego;
            } else if (burst.styleId == GroundFlameWisp) {
                ++pulsosRebote;
            }
        }
    }
    comprobar(std::ranges::count(frames.front().bursts, GroundImpactDust, &ParticleBurst::styleId) == 12 &&
        std::ranges::count(frames.front().bursts, GroundReboundDust, &ParticleBurst::styleId) == 6 &&
        std::ranges::count(frames.front().bursts, GroundImpactLift, &ParticleBurst::styleId) == 6 &&
        std::ranges::count(frames.front().bursts, GroundImpactGrit, &ParticleBurst::styleId) == 24 &&
        focos.size() == 4 && pulsosFuego > pulsosRebote && pulsosRebote > 0 &&
        primerPulsoMeteor >= 80 && primerPulsoMeteor < 100 && ultimoPulsoMeteor > 180 &&
        frames.back().bursts.empty(),
        "Impactos fuertes repartidos, rebote breve y extincion");

    auto estilos = particleJson::leerEstilos(particleJson::escribirEstilos(gestor.estilos()));
    comprobar(!estilos.at(GroundResidualFlame).randomRotation && !estilos.at(GroundImpactDust).randomRotation &&
        estilos.at(GroundResidualFlame).textureFrames == 12 && estilos.at(GroundImpactDust).textureFrames == 8 &&
        estilos.at(FireBallTrailCinders).randomRotation && estilos.at(FireBallTrailCinders).textureFrames == 1,
        "La orientacion del polvo y de la llama se conserva; los estilos anteriores retienen el valor por defecto");
    ParticleSystem sistema;
    sistema.setStyles(std::move(estilos));
    ParticlePlayback replay(sistema);
    const auto datos = particleJson::escribirFrames(frames);
    replay.setFrames(particleJson::leerFrames(datos, sistema.styles(), frames.size()), 60);
    replay.seek(56);
    const auto llama = std::ranges::find(sistema.particles(), GroundResidualFlame, &Particle::styleId);
    comprobar(llama != sistema.particles().end() && llama->rotation == 0, "Las lenguas quedan verticales");
    const auto posicion = llama->position;
    replay.seek(274);
    comprobar(sistema.particles().empty(), "El fuego se apaga completamente");
    replay.seek(56);
    const auto reconstruida = std::ranges::find(sistema.particles(), GroundResidualFlame, &Particle::styleId);
    comprobar(reconstruida != sistema.particles().end() && reconstruida->position == posicion,
        "El retroceso reconstruye el suelo de forma determinista");
}

void probarModelosDePisadas() {
    using namespace bm;
    struct Marcha {
        const char* modelo;
        int ticks;
        int primerApoyo;
    };
    constexpr Marcha marchas[] = {
        {"demonio", 80, 6}, {"elaina", 0, 0}, {"kaykit", 100, 16},
        {"maga_arcano", 80, 12}, {"maga_fuego", 80, 12}, {"maga_hielo", 80, 12},
        {"maga_tierra", 80, 12}, {"maga_veneno", 80, 12},
        {"mago_arcano", 100, 16}, {"mago_fuego", 100, 16}, {"mago_hielo", 100, 16},
        {"mago_tierra", 100, 16}, {"mago_veneno", 100, 16},
        {"scarlet_mage", 100, 16}, {"trump", 80, 12},
    };
    std::ifstream manifest(dataPath("db/assets.json"));
    const auto assets = nlohmann::json::parse(manifest);
    for (const auto& marcha : marchas) {
        const auto& asset = assets.at(marcha.modelo);
        const auto path = dataPath(asset.at("path").get<std::string>());
        const auto model = std::make_shared<const anim::ImportedModel>(anim::AssimpModelLoader::load(path));
        const auto steps = particles::PisadasAnimadas::leer(model, asset.at("animations").at("move").get<std::string>());
        const auto failed = [&](const char* reason) {
            throw std::runtime_error(std::string(marcha.modelo) + ": " + reason);
        };
        if (marcha.ticks == 0) {
            if (steps) failed("Un clip sin ciclo de marcha no genera apoyos");
            continue;
        }
        if (!steps || std::abs(steps->duracion * 60 - marcha.ticks) > 0.01)
            failed("Duracion del ciclo de marcha inesperada");
        const auto& [first, second] = steps->apoyos;
        if (std::abs(first.segundos * 60 - marcha.primerApoyo) > 0.01 ||
            std::abs(second.segundos * 60 - marcha.primerApoyo - marcha.ticks / 2) > 0.01 ||
            !(first.posicionLocal.x * second.posicionLocal.x < 0))
            failed("Los dos apoyos deben alternar entre pies en los instantes medidos");
    }
}

void probarPisadas() {
    using namespace bm::particles;
    GestorParticulasLogica gestor(presets::makeCombatCatalog());
    EfectosParticulasCombate efectos(gestor);
    const PisadasAnimadas pisadas{2.0, {{{0.25, {-0.20f, 0.1f, 0.08f}},
                                      {1.25, {0.20f, 0.1f, 0.08f}}}}};
    std::vector<ParticleFrame> frames;
    const auto registrar = [&] { frames.push_back(gestor.registrarFrame(frames.size())); };
    const glm::mat4 modelo(1.0f);
    for (const glm::vec3 movimiento : {glm::vec3(0, 0, 1), glm::vec3(0, 0, -1), glm::vec3(-1, 0, 0),
                                     glm::vec3(1, 0, 0), glm::vec3(1, 0, 1)}) {
        efectos.actualizarPisadas(pisadas, 0.20, 0.25, modelo, movimiento, 0.0f);
        registrar();
        const auto& bursts = frames.back().bursts;
        comprobar(bursts.size() == 1 && bursts[0].styleId == presets::FootstepDust &&
                  glm::dot(bursts[0].direction, movimiento) < 0 && bursts[0].position.x < 0 &&
                  bursts[0].position.y == 0.065f, "El primer apoyo mira al movimiento real");
    }

    efectos.actualizarPisadas(pisadas, 0.20, 0.25, modelo, {}, 0.0f);
    efectos.actualizarPisadas(pisadas, 0.20, 0.25, modelo, {0, 1, 0}, 0.0f);
    efectos.actualizarPisadas(pisadas, 0.25, 0.26, modelo, {1, 0, 0}, 0.0f);
    efectos.actualizarPisadas(pisadas, 1.99, 2.01, modelo, {1, 0, 0}, 0.0f);
    efectos.actualizarPisadas(pisadas, -0.02, 0.0, modelo, {1, 0, 0}, 0.0f);
    registrar();
    comprobar(frames.back().bursts.empty(), "Sin avance, al reiniciar move y entre apoyos no hay polvo");

    glm::mat4 segundo(1.0f);
    segundo[0].x = -2.0f;
    segundo[3].x = 5.0f;
    efectos.actualizarPisadas(pisadas, 1.24, 1.25, modelo, {-1, 0, 0}, 0.0f);
    efectos.actualizarPisadas(pisadas, 2.24, 2.25, segundo, {1, 0, 0}, 0.0f);
    gestor.generarEfectoSuelo(presets::GroundImpactDust, {}, 1, {1, 0, 0});
    registrar();
    const auto& pasos = frames.back().bursts;
    comprobar(pasos.size() == 3 && pasos[0].position.x > 0 && pasos[0].direction.x > 0 &&
              pasos[1].position.x > 5 && pasos[1].direction.x < 0 && pasos[0].eventId != pasos[1].eventId &&
              pasos[2].eventId == (BurstId{1} << 49) && frames.back().emitters.empty(),
              "Dos personajes independientes, alternancia, escala y semillas separadas");

    ParticleSystem sistema;
    sistema.setStyles(gestor.estilos());
    ParticlePlayback replay(sistema);
    replay.setFrames(particleJson::leerFrames(particleJson::escribirFrames(frames),
                     sistema.styles(), frames.size()), 60);
    replay.seek(6);
    const auto antes = sistema.particles().front();
    replay.seek(1);
    replay.seek(6);
    comprobar(antes.position == sistema.particles().front().position &&
              antes.velocity == sistema.particles().front().velocity, "Pisadas reproducibles al retroceder");
}

void probarCuracion() {
    using namespace bm::particles;
    using namespace bm::particles::presets;
    GestorParticulasLogica gestor(makeCombatCatalog());
    EfectosParticulasCombate efectos(gestor);
    const glm::vec3 posicion(0, 1, 0);
    Personaje mago(1, posicion, 1.0f, nullptr);
    Personaje maga(2, posicion + glm::vec3(4, 0, 0), 1.0f, nullptr);
    for (auto* personaje : {&mago, &maga}) {
        personaje->setObservadorVida([&](const Personaje& p, float anterior, EntityId fuente, RitmoDanio) {
            if (p.getVida() > anterior)
                efectos.alCurarPersonaje({p.getId(), fuente, p.getPosicion(), p.getVida() - anterior, p.getVida()});
        });
    }
    std::vector<ParticleFrame> frames;
    const auto registrar = [&] {
        efectos.registrarCuraciones(frames.size());
        frames.push_back(gestor.registrarFrame(frames.size()));
    };
    mago.aumentarVida(20);
    efectos.alCurarPersonaje({1, 0, posicion, 0, 100});
    registrar();
    comprobar(frames[0].bursts.empty(), "Sin recuperacion efectiva no hay particulas");

    mago.recibirDano(24);
    mago.aumentarVida(8);
    mago.aumentarVida(8);
    maga.recibirDano(4);
    maga.aumentarVida(45);
    registrar();
    const auto& bursts = frames[1].bursts;
    comprobar(mago.getVida() == 92 && maga.getVida() == 100 && frames[1].emitters.empty() &&
        std::ranges::count(bursts, HealingCross, &ParticleBurst::styleId) == 16 &&
        std::ranges::count(bursts, HealingAura, &ParticleBurst::styleId) == 8,
        "Dos receptores, una aura por personaje y cantidad segun la curacion efectiva");
    const auto primera = bursts.begin();
    for (auto i = primera; i != primera + 9; ++i) {
        comprobar(i->count == 1 && i->position != posicion &&
            std::none_of(primera, i, [&](const auto& anterior) { return anterior.position == i->position; }),
            "Las cruces nacen en puntos separados alrededor del torso");
    }
    registrar();
    comprobar(frames[2].bursts.empty(), "La curacion solo se registra en su tick");
    while (frames.size() < 65) registrar();

    auto estilos = particleJson::leerEstilos(particleJson::escribirEstilos(gestor.estilos()));
    const auto datos = particleJson::escribirFrames(frames);
    auto reconstruidos = particleJson::leerFrames(datos, estilos, frames.size());
    comprobar(particleJson::escribirFrames(reconstruidos) == datos, "La curacion conserva sus datos en JSON");
    ParticleSystem sistema;
    sistema.setStyles(std::move(estilos));
    ParticlePlayback replay(sistema);
    replay.setFrames(std::move(reconstruidos), 60);
    replay.seek(1);
    const auto cruz = sistema.particles().front();
    comprobar(cruz.styleId == HealingCross && cruz.velocity.y > 0, "La cruz nace con impulso ascendente");
    replay.seek(21);
    comprobar(sistema.particles().front().velocity.y < cruz.velocity.y, "La gravedad frena la subida");
    const auto pose = sistema.particles().front();
    replay.seek(21);
    comprobar(sistema.particles().front().ageTicks == pose.ageTicks, "Pausa de la curacion");
    replay.seek(31);
    comprobar(sistema.particles().front().velocity.y < 0, "La cruz termina con descenso suave");
    replay.seek(64);
    comprobar(sistema.particles().empty(), "La curacion se disipa");
    replay.seek(21);
    comprobar(sistema.particles().front().position == pose.position && sistema.particles().front().velocity == pose.velocity,
        "Retroceso determinista de la curacion");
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
        probarImpactosSuelo();
        probarModelosDePisadas();
        probarPisadas();
        probarCuracion();
        probarDescargaBolaDeFuego();
        std::cout << "Combat event tests passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
