#include "../GestorParticulasLogica.h"
#include "../EfectosParticulasAmbiente.h"
#include "../ConfiguracionAmbiente.h"
#include "../ParticleJson.h"
#include "../../ParticlePlayback.h"
#include "../../ParticleSystem.h"

#include <algorithm>
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

using namespace bm::particles;
using nlohmann::json;

namespace {

void comprobar(bool correcto, const char* mensaje) {
    if (!correcto) throw std::runtime_error(mensaje);
}

template <typename Funcion>
void debeRechazar(Funcion ejecutar) {
    try {
        ejecutar();
    } catch (const std::invalid_argument&) {
        return;
    }
    throw std::runtime_error("Se acepto un dato invalido");
}

void probarEmisores() {
    GestorParticulasLogica gestor;
    comprobar(gestor.registrarFrame(0).emitters.empty(), "Frame inicial vacio");
    const glm::vec3 posicion(1.0f, 2.0f, 3.0f), direccion(0.0f, 1.0f, 0.0f);
    const auto fijo = gestor.crearEmisor(presets::Fire, posicion);
    const auto estela = gestor.crearEmisor(presets::MagicTrail, posicion, direccion,
        VinculoEmisor{TipoVinculo::Hechizo, 25});
    const auto humo = gestor.crearEmisor(presets::Fire, posicion, direccion,
        VinculoEmisor{TipoVinculo::Hechizo, 25});
    const auto aura = gestor.crearEmisor(presets::Smoke, posicion, direccion,
        VinculoEmisor{TipoVinculo::Personaje, 1});
    const auto cristal = gestor.crearEmisor(presets::Fire, posicion, direccion,
        VinculoEmisor{TipoVinculo::Asset, 4});

    comprobar(fijo > 0 && fijo < estela && estela < humo && humo < aura && aura < cristal, "IDs unicos");
    comprobar(!gestor.vinculoDe(fijo) && gestor.vinculoDe(humo)->propietario == 25, "Emisor fijo y multiples emisores por propietario");
    comprobar(gestor.vinculoDe(estela)->tipo == TipoVinculo::Hechizo &&
        gestor.vinculoDe(aura)->tipo == TipoVinculo::Personaje && gestor.vinculoDe(cristal)->tipo == TipoVinculo::Asset,
        "Tipos de vinculo");

    debeRechazar([&] { gestor.registrarFrame(0); });
    debeRechazar([&] { gestor.registrarFrame(2); });
    const auto primero = gestor.registrarFrame(1);
    comprobar(primero.emitters.size() == 5 && primero.emitters[0].emitterId == fijo &&
        primero.emitters[1].emitterId == estela && primero.emitters[4].emitterId == cristal, "Orden estable");
    const auto& original = primero.emitters[1];
    comprobar(original.startTick == 1 && original.position == posicion && original.direction == direccion, "Nacimiento");

    const glm::vec3 siguiente(4.0f, 5.0f, 6.0f), otraDireccion(1.0f, 0.0f, 0.0f);
    comprobar(gestor.actualizarPosicion(estela, siguiente, otraDireccion), "Actualizar posicion y direccion");
    const auto segundo = gestor.registrarFrame(2);
    const auto& actualizado = segundo.emitters[1];
    comprobar(actualizado.position == siguiente && actualizado.direction == otraDireccion, "Transformacion mundial");
    comprobar(actualizado.emitterId == original.emitterId && actualizado.styleId == original.styleId &&
        actualizado.seed == original.seed && actualizado.startTick == original.startTick, "Identidad estable");

    comprobar(gestor.detenerEmisor(estela) && !gestor.detenerEmisor(estela) &&
        !gestor.actualizarPosicion(estela, posicion, direccion) && !gestor.vinculoDe(estela), "Detener un emisor");
    const auto reemplazo = gestor.crearEmisor(presets::MagicTrail, siguiente);
    const auto tercero = gestor.registrarFrame(3);
    comprobar(tercero.emitters.size() == 5 && tercero.emitters[1].emitterId == humo &&
        tercero.emitters.back().emitterId == reemplazo && reemplazo > cristal &&
        tercero.emitters.back().startTick == 3, "El cese no afecta a otros emisores ni recicla IDs");

    gestor.generarExplosion(presets::Explosion, posicion, 8);
    gestor.reset();
    const auto reinicio = gestor.registrarFrame(0);
    comprobar(reinicio.emitters.empty() && reinicio.bursts.empty(), "Reset de emisores y bursts pendientes");
    comprobar(gestor.crearEmisor(presets::Fire, posicion) == fijo &&
        gestor.registrarFrame(1).emitters.front().seed == primero.emitters.front().seed, "Reset determinista");
}

void probarBursts() {
    const auto grabar = [] {
        GestorParticulasLogica gestor;
        const auto id = gestor.generarExplosion(presets::Explosion, glm::vec3(0.0f), 8);
        const auto siguiente = gestor.generarExplosion(presets::Explosion, glm::vec3(1.0f), 12, glm::vec3(0, 1, 0));
        debeRechazar([&] { gestor.registrarFrame(1); });
        const auto primero = gestor.registrarFrame(0);
        const auto segundo = gestor.registrarFrame(1);
        comprobar(primero.bursts.size() == 2 && primero.bursts[0].eventId == id &&
            primero.bursts[1].eventId == siguiente && siguiente > id &&
            primero.bursts[1].count == 12 && primero.bursts[1].direction == glm::vec3(0, 1, 0),
            "Bursts distintos en el mismo tick y en orden de creacion");
        comprobar(primero.bursts[0].seed != primero.bursts[1].seed &&
            segundo.bursts.empty() && segundo.emitters.empty(), "Bursts de un solo fotograma");
        return particleJson::escribirFrames({primero, segundo});
    };
    comprobar(grabar() == grabar(), "Los bursts y las semillas son reproducibles");
}

void probarJsonYReproduccion() {
    auto estilos = presets::makeCatalog();
    estilos.at(presets::Fire).particlesPerSecond = 60.0f;
    GestorParticulasLogica gestor(estilos);
    const auto emisor = gestor.crearEmisor(presets::Fire, glm::vec3(0.0f));
    gestor.generarExplosion(presets::Explosion, glm::vec3(2.0f), 3);
    std::vector<ParticleFrame> frames{gestor.registrarFrame(0)};
    gestor.actualizarPosicion(emisor, glm::vec3(3, 0, 0), glm::vec3(1, 0, 0));
    frames.push_back(gestor.registrarFrame(1));
    gestor.detenerEmisor(emisor);
    frames.push_back(gestor.registrarFrame(2));

    const json catalogo = particleJson::escribirEstilos(gestor.estilos());
    const json secuencia = particleJson::escribirFrames(frames);
    auto recuperados = particleJson::leerEstilos(json::parse(catalogo.dump()));
    auto framesRecuperados = particleJson::leerFrames(json::parse(secuencia.dump()), recuperados, 3);
    comprobar(catalogo[0].size() == 16 && particleJson::escribirEstilos(recuperados) == catalogo, "Los 16 campos del estilo");
    comprobar(secuencia[0]["emitters"][0].size() == 6 && secuencia[0]["bursts"][0].size() == 6 &&
        particleJson::escribirFrames(framesRecuperados) == secuencia, "Campos de emisores, bursts y frames");
    comprobar(recuperados.at(presets::Fire).particlesPerSecond == 60.0f &&
        recuperados.at(presets::Explosion).emission == ParticleEmission::Radial &&
        framesRecuperados[1].emitters.front().position == glm::vec3(3, 0, 0), "Valores del replay recuperado");

    ParticleSystem sistema;
    ParticlePlayback reproduccion(sistema);
    sistema.setStyles(std::move(recuperados));
    reproduccion.setFrames(std::move(framesRecuperados), 60);
    reproduccion.seek(0);
    comprobar(sistema.particles().size() == 4, "Burst y emisor llegan a ParticleSystem");
    reproduccion.seek(2);
    comprobar(sistema.particles().size() == 5, "El emisor parado deja sus particulas vivas");
    const auto posicion = sistema.particles().back().position;
    reproduccion.seek(0);
    reproduccion.seek(2);
    comprobar(sistema.particles().size() == 5 && sistema.particles().back().position == posicion, "Retroceso determinista");
}

void probarValidacion() {
    GestorParticulasLogica gestor;
    const glm::vec3 origen(0.0f);
    gestor.crearEmisor(presets::Fire, origen);
    gestor.generarExplosion(presets::Explosion, origen, 10);
    const auto primero = gestor.registrarFrame(0);
    const auto segundo = gestor.registrarFrame(1);
    const auto estilos = presets::makeCatalog();
    const json catalogo = particleJson::escribirEstilos(estilos);
    const json frames = particleJson::escribirFrames({primero, segundo, {}, segundo});

    debeRechazar([&] { gestor.crearEmisor(987, origen); });
    debeRechazar([&] { gestor.generarExplosion(presets::Explosion, origen, 0); });
    debeRechazar([&] { gestor.crearEmisor(presets::Fire, origen, origen, VinculoEmisor{TipoVinculo::Asset, 0}); });
    debeRechazar([&] { gestor.crearEmisor(presets::Fire, glm::vec3((std::numeric_limits<float>::infinity)())); });
    debeRechazar([&] { particleJson::leerFrames(frames, estilos, 5); });
    debeRechazar([&] { particleJson::leerFrames(frames, estilos, 4); }); // Reutiliza el emisor tras un hueco.

    const auto rechazarEstilo = [&](auto editar) {
        auto invalido = catalogo;
        editar(invalido);
        debeRechazar([&] { particleJson::leerEstilos(invalido); });
    };
    rechazarEstilo([](json& valor) { valor.push_back(valor[0]); });
    rechazarEstilo([](json& valor) { valor[0]["minLifeTicks"] = 0; });
    rechazarEstilo([](json& valor) { valor[0]["blend"] = "otro"; });
    rechazarEstilo([](json& valor) { valor[0]["startColor"][3] = 2.0; });
    rechazarEstilo([](json& valor) { valor[0]["styleId"] = std::uint64_t{1} << 32; });

    const auto rechazarFrame = [&](auto editar) {
        auto invalido = particleJson::escribirFrames({primero, segundo});
        editar(invalido);
        debeRechazar([&] { particleJson::leerFrames(invalido, estilos, 2); });
    };
    rechazarFrame([](json& valor) { valor[0]["emitters"][0]["position"] = {1, 2}; });
    rechazarFrame([](json& valor) { valor[0]["emitters"][0]["direction"][0] = 1e50; });
    rechazarFrame([](json& valor) { valor[0]["emitters"][0]["emitterId"] = -1; });
    rechazarFrame([](json& valor) { valor[0]["emitters"][0]["startTick"] = 1; });
    rechazarFrame([](json& valor) { valor[1]["emitters"][0]["seed"] = 0; });
    rechazarFrame([](json& valor) { valor[0]["emitters"].push_back(valor[0]["emitters"][0]); });
    rechazarFrame([](json& valor) { valor[1]["bursts"] = valor[0]["bursts"]; });
    rechazarFrame([](json& valor) { valor[0]["bursts"][0]["count"] = 3.5; });
    rechazarFrame([](json& valor) { valor[0]["bursts"][0]["styleId"] = 987; });

    auto grande = particleJson::escribirFrames({primero});
    const auto maxId = (std::numeric_limits<std::uint64_t>::max)();
    grande[0]["emitters"][0]["emitterId"] = maxId;
    grande[0]["bursts"][0]["seed"] = maxId;
    const auto recuperado = particleJson::leerFrames(json::parse(grande.dump()), estilos, 1);
    comprobar(recuperado[0].emitters[0].emitterId == maxId &&
        recuperado[0].bursts[0].seed == maxId, "Se conservan los 64 bits de los IDs y semillas");
}

void probarAmbiente() {
    using namespace presets;
    const auto generar = [] {
        GestorParticulasLogica gestor(makeAmbientCombatCatalog());
        EfectosParticulasAmbiente ambiente(gestor);
        const auto polen = ambiente.crearPolen({{0, 0, 0}, {8, 4}, {1, 2}, {0, 1}});
        const auto hojas = ambiente.crearHojas({{0, 0, 0}, {2, 1}, {2, 2.4f}, {1, 0}});
        const auto dorado = ambiente.crearGrupoLuciernagas({-6, 0, 0}, 2.5f);
        const auto verde = ambiente.crearGrupoLuciernagas({6, 0, 0}, 2.0f, 1.0f, ColorLuciernagas::Verde);
        ambiente.activarNieblaAmbiental({{0, 0, 0}, {12, 8}, {0.08f, 0.13f}}, 0.20f);
        std::vector<ParticleFrame> frames;
        int hojasDespues = 0, verdeDespues = 0, doradoAntes = 0, polenAntes = 0;
        EfectosParticulasAmbiente::ZonaId hojasReactivadas = 0;
        for (std::size_t tick = 0; tick < 1560; ++tick) {
            if (tick == 300) {
                comprobar(ambiente.configurarIntensidad(polen, 0) && ambiente.detener(dorado),
                          "El polen y un grupo se pueden apagar");
                ambiente.configurarIntensidadNiebla(0.85f);
            }
            if (tick == 600) {
                comprobar(ambiente.detener(hojas), "Las hojas se pueden detener");
                ambiente.configurarIntensidadNiebla(0.0f);
            }
            if (tick == 900) {
                comprobar(ambiente.configurarIntensidad(polen, 1.0f), "El polen se puede reactivar");
                hojasReactivadas = ambiente.crearHojas({{0, 0, 0}, {2, 1}, {2, 2.4f}, {1, 0}});
            }
            if (tick == 1200) {
                ambiente.detener(polen);
                ambiente.detener(hojasReactivadas);
                ambiente.detener(verde);
            }
            ambiente.actualizar(tick);
            frames.push_back(gestor.registrarFrame(tick));
            frames.back().mist = ambiente.niebla();
            const auto& frame = frames.back();
            comprobar(frame.emitters.empty(), "El ambiente usa nacimientos discretos");
            for (const auto& evento : frame.bursts) {
                switch (evento.styleId) {
                case AmbientPollen:
                    polenAntes += tick < 300;
                    comprobar((tick < 300 || tick >= 900) && evento.position.y >= 1 &&
                              evento.position.y <= 2 && std::abs(evento.position.x) <= 8 && evento.direction.z > 0,
                              "Polen distribuido dentro del volumen con su viento");
                    break;
                case AmbientLeaf:
                    comprobar((tick < 600 || tick >= 900) && evento.position.y >= 2 &&
                              evento.direction.y < 0 && evento.direction.x > 0, "Hojas acotadas con viento y caida");
                    hojasDespues += tick >= 900;
                    break;
                case AmbientFirefly:
                    ++doradoAntes;
                    comprobar(tick < 300 && evento.position.x < -4, "Grupo dorado localizado y apagado");
                    break;
                case AmbientMagicMote:
                    comprobar(evento.position.x > 4, "Grupo verde localizado e independiente");
                    verdeDespues += tick >= 300;
                    break;
                case AmbientMist:
                    throw std::runtime_error("La niebla volumetrica no necesita particulas");
                }
            }
        }
        comprobar(frames[299].mist->intensity == 0.20f && frames[520].mist->intensity == 0.85f &&
                  frames[600].mist->intensity > 0.8f && !frames[720].mist,
                  "La niebla sube y baja de forma gradual");
        comprobar(verdeDespues > 0 && doradoAntes > 0 && polenAntes > 0 && hojasDespues > 0,
                  "Los grupos se regulan independientemente");
        return particleJson::escribirFrames(frames);
    };

    const auto datos = generar();
    comprobar(datos == generar(), "El replay ambiental es determinista");
    const auto estilos = particleJson::leerEstilos(particleJson::escribirEstilos(makeAmbientCombatCatalog()));
    comprobar(estilos.at(AmbientLeaf).sway > 0 && estilos.at(Fire).sway == 0, "JSON compatible con estilos anteriores");
    ParticleSystem sistema;
    sistema.setStyles(estilos);
    ParticlePlayback replay(sistema);
    replay.setFrames(particleJson::leerFrames(datos, estilos, datos.size()), 60);
    replay.seek(520);
    comprobar(!sistema.particles().empty(), "El ambiente se reproduce");
    comprobar(replay.mist() && replay.mist()->intensity == 0.85f, "El replay recupera volumen e intensidad");
    const auto antes = sistema.particles().front();
    replay.seek(1559);
    comprobar(sistema.particles().empty() && !replay.mist(), "Los efectos apagados se disipan");
    replay.seek(520);
    comprobar(sistema.particles().front().position == antes.position, "El ambiente se reconstruye al retroceder");
    comprobar(replay.mist() && replay.mist()->intensity == 0.85f, "Retroceso determinista de la niebla");
    auto invalido = datos;
    invalido[520]["mist"]["intensity"] = 1.5;
    debeRechazar([&] { particleJson::leerFrames(invalido, estilos, invalido.size()); });

    GestorParticulasLogica saturado(estilos);
    EfectosParticulasAmbiente ambiente(saturado);
    for (int i = 0; i < 20; ++i) ambiente.crearPolen({{float(i), 0, 0}}, 1, 28);
    ambiente.crearHojas({});
    ambiente.crearGrupoLuciernagas({}, 2);
    GestorParticulasLogica referencia(estilos);
    EfectosParticulasAmbiente sinPolen(referencia);
    sinPolen.crearHojas({});
    sinPolen.crearGrupoLuciernagas({}, 2);
    std::vector<ParticleFrame> prolongado;
    for (std::size_t i = 0; i < 18000; ++i) {
        ambiente.actualizar(i);
        sinPolen.actualizar(i);
        prolongado.push_back(saturado.registrarFrame(i));
        const auto frameReferencia = referencia.registrarFrame(i);
        for (const auto estilo : {AmbientLeaf, AmbientFirefly}) {
            const auto cuenta = [estilo](const auto& frame) {
                return std::ranges::count_if(frame.bursts, [estilo](const auto& evento) { return evento.styleId == estilo; });
            };
            comprobar(cuenta(prolongado.back()) == cuenta(frameReferencia), "La saturacion de polen respeta hojas y luciernagas");
        }
    }
    replay.setFrames(std::move(prolongado), 60);
    for (int i = 0; i < 18000; ++i) {
        replay.seek(i);
        comprobar(sistema.particles().size() <= EfectosParticulasAmbiente::MaxParticulas, "Presupuesto acotado");
    }

    ParticleSystem limitado(2);
    limitado.setStyles(estilos);
    ParticlePlayback escaso(limitado);
    escaso.setFrames({{{}, {{1, AmbientPollen, {}, {}, 2, 7}}},
                      {{}, {{2, AmbientLeaf, {}, {}, 1, 2}, {3, Explosion, {}, {}, 2, 5}}}}, 60);
    escaso.seek(1);
    comprobar(limitado.particles().size() == 2 && limitado.particles()[0].styleId == Explosion &&
              limitado.particles()[1].styleId == Explosion, "El ambiente cede capacidad al combate");
}

void probarConfiguracionAmbiente() {
    using namespace presets;
    const auto zona = json::parse(R"({"center":[3,1,7],"halfExtents":[2,4],"heights":[0.5,2]})");
    const auto grupo = json::parse(R"({"type":"firefly_group","position":[12,0,-6],"radius":1.5})");
    const json mapa{
        {"ambientZones", {{"pollen", json::array({zona})}, {"leaves", json::array({zona})}, {"fog", zona}}},
        {"ambientEmitters", {{"oro", grupo}, {"verde", {{"type","firefly_group"},
            {"position", {-9,0,8}}, {"radius", 2}, {"color","green"}}}}}
    };
    const auto registrar = [](const json& ambienteCombate, const json& mapa) {
        GestorParticulasLogica gestor(makeAmbientCombatCatalog());
        EfectosParticulasAmbiente ambiente(gestor);
        const auto config = ConfiguracionAmbiente::leer({{"environment", ambienteCombate}}, mapa);
        config.aplicar(ambiente);
        std::vector<ParticleFrame> frames;
        for (std::size_t tick = 0; tick < 240; ++tick) {
            ambiente.actualizar(tick);
            auto frame = gestor.registrarFrame(tick);
            frame.mist = ambiente.niebla();
            frames.push_back(std::move(frame));
        }
        return frames;
    };
    const auto contiene = [](const auto& frames, ParticleStyleId estilo) {
        for (const auto& frame : frames)
            for (const auto& burst : frame.bursts)
                if (burst.styleId == estilo) return true;
        return false;
    };
    comprobar(!ConfiguracionAmbiente::leer(json::object(), json::object()).activa(), "Mapa antiguo sin ambiente");
    comprobar(ConfiguracionAmbiente::leer(json::object(), mapa).activa(), "Grupos sin environment");
    const auto contarPolen = [](const auto& frames) {
        int total = 0;
        for (const auto& frame : frames)
            for (const auto& burst : frame.bursts)
                if (burst.styleId == AmbientPollen) ++total;
        return total;
    };
    auto mapaAmpliado = mapa;
    auto& polenAmpliado = mapaAmpliado["ambientZones"]["pollen"][0];
    polenAmpliado["particlesPerSecond"] = 28;
    polenAmpliado["intensity"] = 0.5;
    comprobar(contarPolen(registrar({{"pollen", true}}, mapa)) == 28 &&
        contarPolen(registrar({{"pollen", true}}, mapaAmpliado)) == 56,
        "Se conserva la tasa predeterminada y la tasa del mapa se multiplica por la intensidad");
    for (const auto& tasa : {json(-1), json(0), json(61), json("28")}) {
        polenAmpliado["particlesPerSecond"] = tasa;
        const auto frames = registrar({{"pollen", true}}, mapaAmpliado);
        comprobar(!contiene(frames, AmbientPollen) && contiene(frames, AmbientFirefly),
            "Tasa de polen nula o invalida no afecta a los grupos");
    }
    const auto grupos = registrar(json::object(), mapa);
    comprobar(contiene(grupos, AmbientFirefly) && contiene(grupos, AmbientMagicMote) &&
        !contiene(grupos, AmbientPollen) && !contiene(grupos, AmbientLeaf) && !grupos.back().mist,
        "Los grupos funcionan con los controles apagados");
    for (const auto& frame : grupos)
        for (const auto& burst : frame.bursts) {
            const auto centro = burst.styleId == AmbientFirefly ? glm::vec2(12, -6) : glm::vec2(-9, 8);
            const auto delta = glm::vec2(burst.position.x, burst.position.z) - centro;
            comprobar(delta.x * delta.x + delta.y * delta.y <= 4 && burst.position.y >= .25f &&
                burst.position.y <= 1.25f, "Nacimientos dentro del grupo configurado");
        }

    for (const int porcentaje : {0, 25, 50, 75, 100}) {
        const auto frames = registrar({{"fog", porcentaje}}, mapa);
        for (std::size_t i = 0; i < frames.size(); ++i)
            comprobar(particleJson::escribirFrames({frames[i]})[0]["bursts"] ==
                particleJson::escribirFrames({grupos[i]})[0]["bursts"], "Niebla independiente de otros nacimientos");
        if (porcentaje == 0) comprobar(!frames.back().mist, "Niebla cero sin estado");
        else comprobar(frames.front().mist->intensity < frames.back().mist->intensity &&
            frames.back().mist->intensity == porcentaje / 100.0f &&
            frames.back().mist->min == glm::vec3(1,1.5f,3) &&
            frames.back().mist->max == glm::vec3(5,3,11), "Rampa y limites de niebla desde JSON");
    }

    auto defectuoso = mapa;
    defectuoso["ambientZones"]["pollen"].insert(defectuoso["ambientZones"]["pollen"].begin(), json{{"center", {0, 1}}});
    defectuoso["ambientZones"]["pollen"].push_back({{"center",{3,1,7}},{"halfExtents",{2,4}},
        {"heights",{1,2}},{"intensity",2}});
    defectuoso["ambientEmitters"]["color_invalido"] = grupo;
    defectuoso["ambientEmitters"]["color_invalido"]["color"] = "blue";
    defectuoso["ambientEmitters"]["radio_invalido"] = grupo;
    defectuoso["ambientEmitters"]["radio_invalido"]["radius"] = .1;
    const auto polen = registrar({{"pollen", true},{"leaves", "true"},{"fog", -3}}, defectuoso);
    comprobar(contiene(polen, AmbientPollen) && !contiene(polen, AmbientLeaf) && !polen.back().mist,
        "Una zona invalida no invalida a las demas y los booleanos son estrictos");
    const auto hojas = registrar({{"leaves", true},{"fog", 200}}, mapa);
    comprobar(!contiene(hojas, AmbientPollen) && contiene(hojas, AmbientLeaf) && hojas.back().mist->intensity == 1,
        "Hojas independientes y porcentaje acotado");
    comprobar(!registrar({{"fog", "50"}}, mapa).back().mist &&
        !registrar({{"fog", (std::numeric_limits<double>::infinity)()}}, mapa).back().mist &&
        !contiene(registrar("true", mapa), AmbientLeaf), "Preferencias invalidas seguras");
    comprobar(!registrar({{"pollen", true},{"leaves", true},{"fog", 50}}, json::object()).back().mist,
        "Mapa antiguo sin volumen inventado");

    json lleno;
    for (std::size_t i = 0; i < EfectosParticulasAmbiente::MaxZonas + 2; ++i)
        lleno["ambientEmitters"][std::to_string(i + 100)] = grupo;
    const auto saturado = registrar(json::object(), lleno);
    for (const auto& frame : saturado) {
        if (frame.bursts.empty()) continue;
        comprobar(frame.bursts.size() == EfectosParticulasAmbiente::MaxZonas, "Limite por zonas activas");
        return;
    }
    throw std::runtime_error("No se registraron los grupos del caso saturado");
}

}

int main() {
    try {
        probarEmisores();
        probarBursts();
        probarJsonYReproduccion();
        probarValidacion();
        probarAmbiente();
        probarConfiguracionAmbiente();
        std::cout << "6 suites de logica, JSON y reproduccion de particulas superadas\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
