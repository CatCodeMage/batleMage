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
    efectoHechizo({Fase::ImpactoSuelo, impacto.hechizo, &impacto});
}

void EfectosParticulasCombate::alRebotarHechizo(const DatosImpactoParticulas& impacto) {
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
void EfectosParticulasCombate::alCurarPersonaje(const DatosVidaParticulas&) {}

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

// TODO: Definir humo y otros residuos con un ciclo de vida independiente del proyectil.
void EfectosParticulasCombate::crearEfectoPersistenteSuelo(const DatosImpactoParticulas&) {}
void EfectosParticulasCombate::actualizarEfectosPersistentes(std::size_t) {}

}
