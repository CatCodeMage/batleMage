#include "EfectosParticulasCombate.h"

#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>

namespace bm::particles {
namespace {

using presets::WandLayer;
using presets::WandPalette;
using presets::wandStyle;

glm::vec3 rumboSuelo(const DatosImpactoParticulas& impacto, int indice) {
    constexpr float AnguloAureo = 2.39996323f;
    const glm::vec3 tangente = glm::normalize(glm::cross(glm::vec3(1, 0, 0), impacto.normal));
    const glm::vec3 lateral = glm::cross(impacto.normal, tangente);
    const float fase = 0.41f * static_cast<float>(impacto.hechizo.instancia % 15);
    const float angulo = fase + static_cast<float>(indice) * AnguloAureo;
    return std::cos(angulo) * tangente + std::sin(angulo) * lateral;
}

WandPalette paletaDe(std::string_view nombre, ElementType elemento) {
    if (nombre == "earth_spike") return WandPalette::Earth;
    if (nombre.starts_with("arcane_")) return WandPalette::Arcane;
    if (nombre.starts_with("poison_")) return WandPalette::Poison;
    if (nombre == "healing" || nombre == "self_heal") return WandPalette::Healing;
    if (nombre == "tornado") return WandPalette::Wind;
    switch (elemento) {
    case ElementType::Fire:      return WandPalette::Fire;
    case ElementType::ICE:       return WandPalette::Ice;
    case ElementType::Lightning: return WandPalette::Lightning;
    case ElementType::Wind:      return WandPalette::Wind;
    case ElementType::Water:     return WandPalette::Water;
    case ElementType::Physical:  return WandPalette::Physical;
    }
    return WandPalette::Arcane;
}

}

std::optional<PisadasAnimadas> PisadasAnimadas::leer(std::shared_ptr<const anim::ImportedModel> modelo,
                                                    std::string_view nombre) {
    if (nombre != "walk_v6") return std::nullopt;
    const auto fuente = std::ranges::find(modelo->clips, nombre, &anim::ImportedClip::name);
    if (fuente == modelo->clips.end()) return std::nullopt;
    const anim::AnimationClip clip(modelo, fuente - modelo->clips.begin());
    const double duracion = clip.durationSeconds();
    if (duracion <= 0.0) return std::nullopt;

    struct Perfil {
        std::array<std::string_view, 2> huesos;
        std::array<double, 2> fases;
    };
    // Inicio de apoyo medido en las plantas de los pies de cada variante de walk_v6.
    constexpr Perfil perfiles[] = {
        {{"bip L Toe0_026", "bip R Toe0_029"}, {0.16, 0.66}},
        {{"toes_01.r", "toes_01.l"}, {0.15, 0.65}},
        {{"toes.l", "toes.r"}, {0.16, 0.66}},
        {{"J_Bip_L_ToeBase", "J_Bip_R_ToeBase"}, {0.16, 0.66}},
        {{"CC_Base_L_ToeBase_08", "CC_Base_R_ToeBase_024"}, {0.075, 0.575}},
        {{"DEF-toe.L", "DEF-toe.R"}, {0.15, 0.65}},
    };
    for (const auto& perfil : perfiles) {
        const auto primero = std::ranges::find(modelo->nodes, perfil.huesos[0], &anim::ImportedNode::name);
        const auto segundo = std::ranges::find(modelo->nodes, perfil.huesos[1], &anim::ImportedNode::name);
        if (primero == modelo->nodes.end() || segundo == modelo->nodes.end()) continue;

        PisadasAnimadas resultado{duracion, {}};
        const std::array nodos{primero, segundo};
        for (std::size_t pie = 0; pie < nodos.size(); ++pie) {
            const double segundos = duracion * perfil.fases[pie];
            glm::mat4 pose(1.0f);
            for (auto i = static_cast<std::int32_t>(nodos[pie] - modelo->nodes.begin()); i >= 0;
                 i = modelo->nodes[i].parentIndex) {
                pose = clip.sampleLocal(i, segundos, false) * pose;
            }
            resultado.apoyos[pie] = {segundos, glm::vec3(pose[3])};
        }
        return resultado;
    }
    return std::nullopt;
}

void EfectosParticulasCombate::actualizarPisadas(const PisadasAnimadas& pisadas, double anterior, double actual,
    const glm::mat4& modelo, const glm::vec3& desplazamiento, float suelo) {
    const glm::vec3 avance(desplazamiento.x, 0.0f, desplazamiento.z);
    constexpr float UmbralPorTick = 0.005f;
    if (anterior >= actual || std::abs(desplazamiento.y) > UmbralPorTick ||
        glm::dot(avance, avance) < UmbralPorTick * UmbralPorTick) return;

    const glm::vec3 atras = -glm::normalize(avance);
    for (const auto& apoyo : pisadas.apoyos) {
        // Tiempo sin envolver: el cambio de ciclo tampoco repite un apoyo.
        if (std::floor((anterior - apoyo.segundos) / pisadas.duracion) >=
            std::floor((actual - apoyo.segundos) / pisadas.duracion)) continue;
        auto origen = glm::vec3(modelo * glm::vec4(apoyo.posicionLocal, 1.0f));
        origen.y = suelo + 0.065f;
        gestor_.generarPisada(presets::FootstepDust, origen, 3, atras + glm::vec3(0, 0.21f, 0));
    }
}

void EfectosParticulasCombate::detenerLanzamiento(const LanzamientoVarita& lanzamiento) {
    gestor_.detenerEmisor(lanzamiento.nucleo);
    gestor_.detenerEmisor(lanzamiento.estela);
}

void EfectosParticulasCombate::alDispararVarita(EntityId lanzador, std::string_view nombre, ElementType elemento) {
    if (lanzador <= INVALID_ENTITY) return;
    const auto anterior = lanzamientos_.find(lanzador);
    if (anterior != lanzamientos_.end()) detenerLanzamiento(anterior->second);
    lanzamientos_.insert_or_assign(lanzador, LanzamientoVarita{paletaDe(nombre, elemento)});
}

void EfectosParticulasCombate::actualizarLanzamiento(EntityId lanzador, std::size_t frameIndex,
    const std::optional<anim::WandTipPose>& punta, bool castOcultoPorHit) {
    const auto it = lanzamientos_.find(lanzador);
    for (auto& descarga : descargasPendientes_) {
        if (descarga.lanzador != lanzador) continue;
        if (punta) descarga.origen = punta->position;
        if (it != lanzamientos_.end()) it->second.descargaEspecifica = true;
    }

    if (it == lanzamientos_.end()) return;
    auto& lanzamiento = it->second;
    if (!punta) {
        if (lanzamiento.pendiente && castOcultoPorHit) return;
        detenerLanzamiento(lanzamiento);
        lanzamientos_.erase(it);
        return;
    }

    const auto& [posicion, direccion] = *punta;
    const auto paleta = lanzamiento.paleta;
    const VinculoEmisor vinculo{TipoVinculo::Personaje, lanzador};
    // El motor dispara al comienzo de cast. El barrido visible sucede despues del destello.
    constexpr std::size_t InicioEstela = 3;
    constexpr std::size_t FinNucleo = 13;
    if (lanzamiento.pendiente) {
        lanzamiento.pendiente = false;
        lanzamiento.inicio = frameIndex;
        lanzamiento.nucleo = gestor_.crearEmisor(wandStyle(paleta, WandLayer::Core), posicion, direccion, vinculo);
        if (!lanzamiento.descargaEspecifica) {
            gestor_.generarExplosion(wandStyle(paleta, WandLayer::Flare), posicion, 1, direccion);
            gestor_.generarExplosion(wandStyle(paleta, WandLayer::Sparks), posicion,
                paleta == WandPalette::Physical ? 8 : 15, direccion);
        }
    }

    const std::size_t edad = frameIndex - lanzamiento.inicio;
    if (edad < FinNucleo) {
        gestor_.actualizarPosicion(lanzamiento.nucleo, posicion, direccion);
    } else if (lanzamiento.nucleo != 0) {
        gestor_.detenerEmisor(lanzamiento.nucleo);
        lanzamiento.nucleo = 0;
    }

    if (edad == InicioEstela)
        lanzamiento.estela = gestor_.crearEmisor(wandStyle(paleta, WandLayer::Trail), posicion, direccion, vinculo);
    else if (lanzamiento.estela != 0)
        gestor_.actualizarPosicion(lanzamiento.estela, posicion, direccion);
}

bool EfectosParticulasCombate::tieneLanzamiento(EntityId lanzador) const {
    return lanzamientos_.contains(lanzador) ||
        std::ranges::any_of(descargasPendientes_, [lanzador](const auto& descarga) {
            return descarga.lanzador == lanzador;
        });
}

void EfectosParticulasCombate::registrarDescargas() {
    for (auto it = descargasPendientes_.begin(); it != descargasPendientes_.end(); ++it) {
        const bool primerProyectil = it->lanzador <= INVALID_ENTITY ||
            std::none_of(descargasPendientes_.begin(), it, [&](const auto& anterior) {
                return anterior.lanzador == it->lanzador;
            });
        lanzamientoBolaDeFuego(*it, primerProyectil);
    }
    descargasPendientes_.clear();
}

void EfectosParticulasCombate::alLanzarHechizo(const DatosHechizoParticulas& hechizo) {
    efectoHechizo({Fase::Lanzamiento, hechizo});
}

void EfectosParticulasCombate::actualizarHechizo(const DatosHechizoParticulas& hechizo) {
    if (hechizo.nombre == "fire_ball") actualizarEstelaBolaDeFuego(hechizo);
    efectoHechizo({Fase::Vuelo, hechizo});
}

void EfectosParticulasCombate::alFinalizarHechizo(const DatosHechizoParticulas& hechizo, MotivoFinHechizo motivo) {
    if (hechizo.nombre == "fire_ball") detenerEstelaBolaDeFuego(hechizo.instancia);
    efectoHechizo({Fase::Fin, hechizo, nullptr, motivo});
}

void EfectosParticulasCombate::alImpactarPersonaje(const DatosImpactoParticulas& impacto) {
    // El observador de vida ya confirmo el dano. El impacto solo aporta coordenadas.
    const auto danio = std::ranges::find_if(daniosPendientes_, [&](const auto& pendiente) {
        return pendiente.cambio.personaje == impacto.objetivo && pendiente.ritmo == RitmoDanio::Directo &&
            pendiente.cambio.fuente > INVALID_ENTITY && pendiente.cambio.fuente == impacto.hechizo.instancia;
    });
    if (danio != daniosPendientes_.end())
        danio->contacto = ContactoDanio{impacto.posicion, impacto.normal};
    efectoHechizo({Fase::ImpactoPersonaje, impacto.hechizo, &impacto});
}

void EfectosParticulasCombate::alImpactarAsset(const DatosImpactoParticulas& impacto, std::string_view tipoAsset) {
    efectoHechizo({Fase::ImpactoAsset, impacto.hechizo, &impacto, std::nullopt, tipoAsset});
}

void EfectosParticulasCombate::alImpactarSuelo(const DatosImpactoParticulas& impacto) {
    efectoContactoSuelo(impacto, false);
    efectoHechizo({Fase::ImpactoSuelo, impacto.hechizo, &impacto});
}

void EfectosParticulasCombate::alRebotarHechizo(const DatosImpactoParticulas& impacto) {
    efectoContactoSuelo(impacto, true);
    efectoHechizo({Fase::Rebote, impacto.hechizo, &impacto});
}

void EfectosParticulasCombate::efectoHechizo(const Evento& evento) {
    const auto nombre = evento.hechizo.nombre;
    if (nombre == "fire_ball" && evento.fase == Fase::Lanzamiento) {
        const auto& hechizo = evento.hechizo;
        iniciarEstelaBolaDeFuego(hechizo);
        // Guardamos el origen del proyectil hasta conocer la pose visible de este mismo tick.
        descargasPendientes_.push_back({hechizo.lanzador, hechizo.posicion, hechizo.direccion});
        return;
    }
    if (nombre == "fire_ball" && evento.fase == Fase::ImpactoPersonaje) {
        impactoBolaDeFuego(*evento.impacto);
        return;
    }

    // El catalogo de combate no distingue tierra, arcano ni veneno como elementos.
    if (nombre == "earth_spike") return efectoTierra(evento);
    if (nombre == "arcane_ray" || nombre == "arcane_nova") return efectoArcano(evento);
    if (nombre == "poison_cloud" || nombre == "poison_bomb") return efectoVeneno(evento);

    switch (evento.hechizo.elemento) {
    case ElementType::Fire:      return efectoFuego(evento);
    case ElementType::ICE:       return efectoHielo(evento);
    case ElementType::Lightning: return efectoElectrico(evento);
    case ElementType::Wind:      return efectoViento(evento);
    case ElementType::Water:     return efectoAgua(evento);
    case ElementType::Physical:  return efectoFisico(evento);
    }
}

void EfectosParticulasCombate::lanzamientoBolaDeFuego(const DescargaBolaDeFuego& descarga, bool destello) {
    using namespace presets;
    const auto& origen = descarga.origen;
    const auto& eje = descarga.direccion;

    // El destello es de la varita. Cada proyectil conserva su chorro y sus chispas.
    if (destello) gestor_.generarExplosion(FireBallReleaseFlash, origen, 1, eje);
    gestor_.generarExplosion(FireBallReleaseCore, origen, 5, eje);
    gestor_.generarExplosion(FireBallReleaseJet, origen, 12, eje);
    gestor_.generarExplosion(FireBallReleaseSparks, origen, 16, eje);
    gestor_.generarExplosion(FireBallReleaseEmbers, origen, 9, eje);
}

void EfectosParticulasCombate::iniciarEstelaBolaDeFuego(const DatosHechizoParticulas& hechizo) {
    if (hechizo.instancia <= INVALID_ENTITY) return;
    const auto [it, nueva] = estelasBolaDeFuego_.try_emplace(hechizo.instancia);
    if (!nueva) return;

    auto& estela = it->second;
    constexpr float AnguloAureo = 2.39996323f;
    estela.fase = std::fmod(static_cast<float>(hechizo.instancia) * AnguloAureo, glm::two_pi<float>());
    const VinculoEmisor vinculo{TipoVinculo::Hechizo, hechizo.instancia};
    try {
        estela.brasas = gestor_.crearEmisor(presets::FireBallTrailCinders, hechizo.posicion, -hechizo.direccion, vinculo);
        estela.chispas = gestor_.crearEmisor(presets::FireBallTrailSparks, hechizo.posicion, -hechizo.direccion, vinculo);
    } catch (...) {
        detenerEstelaBolaDeFuego(hechizo.instancia);
        throw;
    }
}

void EfectosParticulasCombate::actualizarEstelaBolaDeFuego(const DatosHechizoParticulas& hechizo) {
    const auto it = estelasBolaDeFuego_.find(hechizo.instancia);
    if (it == estelasBolaDeFuego_.end()) return;

    const auto atras = hechizo.direccion == glm::vec3(0.0f) ? glm::vec3(0, 0, -1) : -hechizo.direccion;
    const auto referencia = std::abs(atras.y) < 0.98f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    const auto lateral = glm::normalize(glm::cross(referencia, atras));
    const auto vertical = glm::cross(atras, lateral);
    auto& estela = it->second;
    // Los dos puntos de emision barren lados opuestos del borde trasero del halo.
    // El replay interpola cada punto entre ticks. Las particulas desprendidas siguen en el mundo.
    const auto borde = std::cos(estela.fase) * lateral + std::sin(estela.fase) * vertical;
    gestor_.actualizarPosicion(estela.brasas, hechizo.posicion + 0.55f * atras + 0.48f * borde,
        atras + 1.55f * borde);
    gestor_.actualizarPosicion(estela.chispas, hechizo.posicion + 0.38f * atras - 0.36f * borde,
        atras - 0.92f * borde);
    estela.fase = std::fmod(estela.fase + 0.34f + 0.07f * std::sin(3.0f * estela.fase), glm::two_pi<float>());
}

void EfectosParticulasCombate::detenerEstelaBolaDeFuego(EntityId instancia) {
    const auto it = estelasBolaDeFuego_.find(instancia);
    if (it == estelasBolaDeFuego_.end()) return;
    gestor_.detenerEmisor(it->second.brasas);
    gestor_.detenerEmisor(it->second.chispas);
    estelasBolaDeFuego_.erase(it);
}

// Cada familia recibe la fase y la identidad del hechizo para poder definir efectos distintos.
// TODO: Definir las particulas de cada familia y fase.
void EfectosParticulasCombate::efectoFuego(const Evento&) {}
void EfectosParticulasCombate::efectoHielo(const Evento&) {}
void EfectosParticulasCombate::efectoElectrico(const Evento&) {}
void EfectosParticulasCombate::efectoTierra(const Evento&) {}
void EfectosParticulasCombate::efectoViento(const Evento&) {}
void EfectosParticulasCombate::efectoAgua(const Evento&) {}
void EfectosParticulasCombate::efectoFisico(const Evento&) {}
void EfectosParticulasCombate::efectoArcano(const Evento&) {}
void EfectosParticulasCombate::efectoVeneno(const Evento&) {}

// TODO: Definir el impacto de fire_ball contra un personaje.
void EfectosParticulasCombate::impactoBolaDeFuego(const DatosImpactoParticulas&) {}

void EfectosParticulasCombate::alRecibirDanio(const DatosVidaParticulas& cambio, RitmoDanio ritmo,
                                             const glm::vec3& frente) {
    if (cambio.personaje <= INVALID_ENTITY || !(cambio.cantidad > 0.0f)) return;
    const auto anterior = std::ranges::find_if(daniosPendientes_, [&](const auto& pendiente) {
        return pendiente.cambio.personaje == cambio.personaje;
    });
    const DanioPendiente pendiente{cambio, ritmo, frente, std::nullopt};
    if (anterior == daniosPendientes_.end()) {
        daniosPendientes_.push_back(pendiente);
    } else if ((ritmo == RitmoDanio::Directo && anterior->ritmo == RitmoDanio::Periodico) ||
               (ritmo == anterior->ritmo && cambio.cantidad > anterior->cambio.cantidad)) {
        // En el mismo fotograma prevalece el impacto directo mas fuerte de cada mago.
        *anterior = pendiente;
    }
}

void EfectosParticulasCombate::registrarDanio(std::size_t frameIndex) {
    constexpr std::size_t IntervaloPeriodico = 24; // 0,4 s a 60 ticks/s.
    constexpr glm::vec3 Arriba(0.0f, 1.0f, 0.0f);
    for (const auto& [cambio, ritmo, frente, contacto] : daniosPendientes_) {
        const glm::vec3 hombro = glm::cross(Arriba, frente);
        if (ritmo == RitmoDanio::Periodico) {
            const auto anterior = ultimaReaccion_.find(cambio.personaje);
            if (anterior != ultimaReaccion_.end() && frameIndex - anterior->second < IntervaloPeriodico)
                continue;
            // Una mota cerca de cada hombro para que alguna se lea desde ambos lados del mago.
            const glm::vec3 punto = cambio.posicion + 1.42f * Arriba + 0.22f * frente;
            for (float lado : {-1.0f, 1.0f}) {
                gestor_.generarReaccion(presets::DamageMagicWisps, punto + (lado * 0.36f) * hombro,
                                        1, Arriba + (lado * 0.56f) * hombro);
            }
            ultimaReaccion_.insert_or_assign(cambio.personaje, frameIndex);
            continue;
        }

        float altura = 1.24f;
        float fase = 0.12f * static_cast<float>(frameIndex % 7);
        if (contacto) {
            const float lateral = glm::dot(contacto->normal, hombro);
            const float frontal = glm::dot(contacto->normal, frente);
            if (lateral * lateral + frontal * frontal > 1e-6f) fase += std::atan2(lateral, frontal);
            altura = std::clamp(contacto->posicion.y - cambio.posicion.y, 1.14f, 1.36f);
        }

        // El contorno eliptico aproxima el torso. El angulo aureo reparte incluso las primeras lascas.
        const glm::vec3 torso = cambio.posicion + altura * Arriba;
        const auto bordeTorso = [&](float angulo) {
            return (0.46f * std::sin(angulo)) * hombro + (0.35f * std::cos(angulo)) * frente;
        };
        constexpr float AnguloAureo = 2.39996323f;
        const auto lascas = 8u + static_cast<std::uint32_t>(std::min(cambio.cantidad, 24.0f) / 6.0f);
        for (std::uint32_t i = 0; i < lascas; ++i) {
            const float paso = static_cast<float>(i);
            const float desnivel = 0.23f * std::sin(1.71f * paso + fase);
            const glm::vec3 borde = bordeTorso(fase + paso * AnguloAureo);
            const float distancia = 0.92f + 0.13f * std::cos(2.17f * paso + fase);
            gestor_.generarReaccion(presets::DamageVitalShards, torso + distancia * borde + desnivel * Arriba,
                                    1, 2.6f * borde + (0.20f + 2.2f * desnivel) * Arriba);
        }
        for (int i = 0; i < 4; ++i) {
            const glm::vec3 borde = bordeTorso(fase + 0.62f + static_cast<float>(i) * glm::half_pi<float>());
            gestor_.generarReaccion(presets::DamageMagicWisps, torso + borde + 0.19f * Arriba,
                                    1, 1.45f * borde + Arriba);
        }
        ultimaReaccion_.insert_or_assign(cambio.personaje, frameIndex);
    }
    daniosPendientes_.clear();
}
void EfectosParticulasCombate::alMorirPersonaje(const DatosVidaParticulas& cambio) {
    if (cambio.personaje > INVALID_ENTITY) muertes_.try_emplace(cambio.personaje, 0);
}

void EfectosParticulasCombate::actualizarDesintegracionPersonaje(EntityId personaje,
    std::span<const anim::DeathAshPoint> puntos, bool final) {
    const auto muerte = muertes_.find(personaje);
    if (muerte == muertes_.end()) return;

    for (const auto& punto : puntos) {
        const auto i = muerte->second++;
        const glm::vec3 up(0.0f, 1.0f, 0.0f);
        // Las lascas salen hacia fuera. El polvo y las motas ligeras suben con la corriente.
        if (i % 3 == 0) {
            gestor_.generarExplosion(presets::DeathAshChar, punto.position, 1, punto.normal + 0.45f * up);
        } else {
            gestor_.generarExplosion(presets::DeathAshFlake, punto.position, 1, 0.45f * punto.normal + up);
        }
        if (i % 7 == 0)
            gestor_.generarExplosion(presets::DeathAshDust, punto.position, 1, 0.32f * punto.normal + up);
    }
    if (final) muertes_.erase(muerte);
}
void EfectosParticulasCombate::alCurarPersonaje(const DatosVidaParticulas& cambio) {
    if (cambio.personaje <= INVALID_ENTITY || !(cambio.cantidad > 0.0f)) return;
    const auto anterior = std::ranges::find(curacionesPendientes_, cambio.personaje, &DatosVidaParticulas::personaje);
    if (anterior == curacionesPendientes_.end()) {
        curacionesPendientes_.push_back(cambio);
    } else {
        // Un multicast suma la recuperación real sin apilar varias auras en un tick.
        anterior->cantidad += cambio.cantidad;
        anterior->posicion = cambio.posicion;
    }
}

void EfectosParticulasCombate::registrarCuraciones(std::size_t frameIndex) {
    constexpr glm::vec3 Arriba(0.0f, 1.0f, 0.0f);
    constexpr float AnguloAureo = 2.39996323f;
    for (const auto& cura : curacionesPendientes_) {
        const float fase = 0.38f * static_cast<float>((frameIndex + cura.personaje) % 16);
        const auto cruces = 7u + static_cast<unsigned>(std::min(cura.cantidad, 24.0f) / 8.0f);
        for (unsigned i = 0; i < cruces; ++i) {
            const float angulo = fase + static_cast<float>(i) * AnguloAureo;
            const glm::vec3 afuera(std::cos(angulo), 0.0f, std::sin(angulo));
            const float radio = 0.57f + 0.11f * static_cast<float>(i % 3);
            const float altura = 0.94f + 0.28f * static_cast<float>((3 * i) % 5);
            gestor_.generarReaccion(presets::HealingCross, cura.posicion + radio * afuera + altura * Arriba,
                                    1, Arriba + 0.68f * afuera);
        }
        // Las bandas translúcidas rodean el torso a distintas alturas y se abren al disiparse.
        for (int i = 0; i < 4; ++i) {
            const float angulo = fase + static_cast<float>(i) * glm::half_pi<float>();
            const glm::vec3 afuera(std::cos(angulo), 0.0f, std::sin(angulo));
            const float altura = 0.84f + 0.25f * static_cast<float>(i);
            gestor_.generarReaccion(presets::HealingAura, cura.posicion + 0.43f * afuera + altura * Arriba,
                                    1, Arriba + 0.30f * afuera);
        }
    }
    curacionesPendientes_.clear();
}

// TODO: Definir el ciclo visual de los escudos cuando exista la mecanica.
void EfectosParticulasCombate::alActivarEscudo(const DatosEscudoParticulas&) {}
void EfectosParticulasCombate::actualizarEscudo(const DatosEscudoParticulas&) {}
void EfectosParticulasCombate::alRecibirImpactoEscudo(const DatosEscudoParticulas&, const DatosImpactoParticulas&) {}
void EfectosParticulasCombate::alDesactivarEscudo(const DatosEscudoParticulas&) {}

// TODO: Definir el ciclo visual de cada zona usando su ID, nombre y geometria.
void EfectosParticulasCombate::alCrearZonaHechizo(const EfectoZona&, std::string_view) {}
void EfectosParticulasCombate::actualizarZonaHechizo(const EfectoZona&, std::string_view) {}
void EfectosParticulasCombate::alDanarPersonajeDesdeZona(const EfectoZona&, std::string_view, const DatosVidaParticulas&) {}
void EfectosParticulasCombate::alTerminarZonaHechizo(const EfectoZona&, std::string_view) {}

void EfectosParticulasCombate::efectoContactoSuelo(const DatosImpactoParticulas& impacto, bool rebote) {
    const auto& normal = impacto.normal;
    const auto lateral = impacto.direccionEntrante - glm::dot(impacto.direccionEntrante, normal) * normal;
    const auto base = impacto.posicion + 0.11f * normal;
    for (int i = 0; i < (rebote ? 3 : 6); ++i) {
        const auto rumbo = rumboSuelo(impacto, i);
        const float distancia = i == 0 ? 0.04f : 0.14f + 0.09f * static_cast<float>((3 * i) % 4);
        const auto origen = base + distancia * rumbo;
        if (!rebote && i % 3 == 2) {
            gestor_.generarEfectoSuelo(presets::GroundImpactLift, origen + 0.12f * normal,
                                     1, rumbo + 0.40f * normal + 0.20f * lateral);
        } else {
            const auto estilo = rebote ? presets::GroundReboundDust : presets::GroundImpactDust;
            gestor_.generarEfectoSuelo(estilo, origen, 1, rumbo + 0.06f * normal + 0.30f * lateral);
        }
        gestor_.generarEfectoSuelo(presets::GroundImpactGrit, origen, rebote ? 1 : 2, rumbo + 0.39f * normal);
    }

    // El lector asigna Fire por defecto a elementos que aún no tienen enum propio.
    const auto nombre = impacto.hechizo.nombre;
    if (impacto.hechizo.elemento == ElementType::Fire && nombre != "earth_spike" &&
        !nombre.starts_with("arcane_") && !nombre.starts_with("poison_")) {
        crearEfectoPersistenteSuelo(impacto, rebote);
    }
}

void EfectosParticulasCombate::crearEfectoPersistenteSuelo(const DatosImpactoParticulas& impacto, bool rebote) {
    const auto& normal = impacto.normal;
    const bool meteor = impacto.hechizo.nombre == "meteor";
    const float escala = meteor ? 3.0f : 1.0f;
    for (int i = 0; i < (rebote ? 1 : 4); ++i) {
        const auto rumbo = rumboSuelo(impacto, i + 2);
        const int fase = static_cast<int>((impacto.hechizo.instancia + 3 * i) % 7);
        const bool exteriorMeteor = meteor && i >= 2;
        const float radio = escala * (0.65f + 0.32f * static_cast<float>((3 * i) % 4) + 0.018f * fase)
            + (exteriorMeteor ? 1.45f : 0.0f);
        const auto posicion = impacto.posicion + radio * rumbo + 0.15f * normal;
        // Las ondas de meteor duran 1,35 s. Los focos exteriores quedan tras las rocas y el humo.
        const int inicio = meteor ? (exteriorMeteor ? 155 : 80) : 26;
        focosSuelo_.push_back({posicion, normal + 0.35f * rumbo,
                               rebote ? 13 : inicio + 6 * i + fase,
                               rebote ? 2 : 5 + i % 3, 7 + fase % 4, fase, rebote});
    }
}

void EfectosParticulasCombate::actualizarEfectosPersistentes(std::size_t) {
    for (auto& foco : focosSuelo_) {
        if (foco.espera > 0) {
            --foco.espera;
            continue;
        }
        using namespace presets;
        const glm::vec3 arriba(0, 1, 0);
        const auto lado = glm::cross(arriba, foco.direccion);
        const int variacion = (foco.fase + foco.pulsos) % 4;
        const auto lengua = foco.posicion + (0.18f * (variacion - 1.5f)) * lado;
        if (!foco.encendido || (!foco.rebote && foco.pulsos > 2 && variacion == 1))
            gestor_.generarEfectoSuelo(GroundCombustionBase, foco.posicion - 0.075f * arriba, 1, arriba);
        foco.encendido = true;
        gestor_.generarEfectoSuelo(foco.rebote || foco.pulsos <= 2 || variacion == 0 ? GroundFlameWisp : GroundResidualFlame,
                                  lengua, 1, foco.direccion);
        if (!foco.rebote && foco.pulsos > 3 && variacion == 3)
            gestor_.generarEfectoSuelo(GroundFlameWisp, foco.posicion - 0.20f * lado, 1, arriba - lado);
        if (variacion == 2 || foco.pulsos == 1)
            gestor_.generarEfectoSuelo(GroundResidualEmber, lengua + 0.05f * arriba, 1, foco.direccion);
        --foco.pulsos;
        foco.espera = foco.intervalo + variacion - 1;
    }
    std::erase_if(focosSuelo_, [](const auto& foco) { return foco.pulsos == 0; });
}

}
