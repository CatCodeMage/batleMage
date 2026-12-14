#include "ConfiguracionAmbiente.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace bm::particles {
namespace {

using json = nlohmann::json;

void avisar(const std::string& campo, const char* mensaje) {
    std::cerr << "[Ambiente] " << campo << ": " << mensaje << '\n';
}

bool interruptor(const json& objeto, const char* campo) {
    const auto valor = objeto.find(campo);
    if (valor == objeto.end()) return false;
    if (valor->is_boolean()) return valor->get<bool>();
    avisar(std::string("environment.") + campo, "se esperaba un booleano; desactivado");
    return false;
}

float porcentajeNiebla(const json& preferencias) {
    const auto valor = preferencias.find("fog");
    if (valor == preferencias.end()) return 0.0f;
    if (!valor->is_number() || !std::isfinite(valor->get<double>())) {
        avisar("environment.fog", "se esperaba un numero finito; desactivado");
        return 0.0f;
    }
    const double porcentaje = valor->get<double>();
    if (porcentaje < 0 || porcentaje > 100)
        avisar("environment.fog", "porcentaje ajustado al rango 0-100");
    return static_cast<float>(std::clamp(porcentaje, 0.0, 100.0) / 100.0);
}

float numero(const json& valor) {
    if (valor.is_number()) {
        const double n = valor.get<double>();
        if (std::abs(n) <= (std::numeric_limits<float>::max)()) return static_cast<float>(n);
    }
    throw std::invalid_argument("se esperaba un numero finito representable");
}

template<glm::length_t N>
glm::vec<N, float> vector(const json& valor) {
    if (!valor.is_array() || valor.size() != N)
        throw std::invalid_argument("numero de componentes incorrecto");
    glm::vec<N, float> resultado;
    for (glm::length_t i = 0; i < N; ++i) resultado[i] = numero(valor[i]);
    return resultado;
}

glm::vec2 alturas(const json& valor) {
    const auto intervalo = vector<2>(valor);
    if (intervalo.x < 0 || intervalo.y < intervalo.x)
        throw std::invalid_argument("alturas negativas o desordenadas");
    return intervalo;
}

float intensidadLocal(const json& entrada) {
    const auto valor = entrada.find("intensity");
    if (valor == entrada.end()) return 1.0f;
    const float intensidad = numero(*valor);
    if (intensidad < 0 || intensidad > 1)
        throw std::invalid_argument("intensity fuera del rango 0-1");
    return intensidad;
}

void comprobarLimites(const ZonaAmbiente& zona) {
    const auto centro = zona.centro;
    if (!std::isfinite(std::abs(centro.x) + zona.semiextensiones.x) ||
        !std::isfinite(std::abs(centro.z) + zona.semiextensiones.y) ||
        !std::isfinite(centro.y + zona.alturas.y))
        throw std::invalid_argument("coordenadas fuera de rango");
}

ZonaAmbiente leerZona(const json& entrada) {
    ZonaAmbiente zona;
    zona.centro = vector<3>(entrada.at("center"));
    zona.semiextensiones = vector<2>(entrada.at("halfExtents"));
    zona.alturas = alturas(entrada.at("heights"));
    if (entrada.contains("wind")) zona.viento = vector<2>(entrada.at("wind"));
    if (zona.semiextensiones.x <= 0 || zona.semiextensiones.y <= 0)
        throw std::invalid_argument("halfExtents debe ser positivo");
    comprobarLimites(zona);
    return zona;
}

template<class Leer>
void leerEntrada(const std::string& nombre, Leer leer) {
    try {
        leer();
    } catch (const json::exception& error) {
        avisar(nombre, error.what());
    } catch (const std::invalid_argument& error) {
        avisar(nombre, error.what());
    }
}

}

ConfiguracionAmbiente ConfiguracionAmbiente::leer(const json& combate, const json& mapa) {
    ConfiguracionAmbiente resultado;
    const json vacio = json::object();
    const auto preferencias = combate.find("environment");
    if (preferencias != combate.end() && !preferencias->is_object())
        avisar("environment", "se esperaba un objeto; se usan los valores predeterminados");
    const auto& opciones = preferencias != combate.end() && preferencias->is_object() ? *preferencias : vacio;
    const bool polen = interruptor(opciones, "pollen");
    const bool hojas = interruptor(opciones, "leaves");
    const float niebla = porcentajeNiebla(opciones);

    std::size_t activas = 0;
    const auto reservarZona = [&](float intensidad, const std::string& nombre) {
        if (intensidad == 0) return false;
        if (activas == EfectosParticulasAmbiente::MaxZonas) {
            avisar(nombre, "limite de zonas ambientales alcanzado; omitida");
            return false;
        }
        ++activas;
        return true;
    };

    // Los grupos conservan precedencia y orden por nombre al cambiar las opciones web.
    if (const auto grupos = mapa.find("ambientEmitters"); grupos != mapa.end()) {
        if (!grupos->is_object()) avisar("ambientEmitters", "se esperaba un objeto");
        else for (const auto& [id, entrada] : grupos->items()) {
            const auto nombre = "ambientEmitters." + id;
            leerEntrada(nombre, [&] {
                if (entrada.at("type") != "firefly_group")
                    throw std::invalid_argument("tipo de emisor desconocido");
                const auto posicion = vector<3>(entrada.at("position"));
                const float radio = numero(entrada.at("radius"));
                if (radio < EfectosParticulasAmbiente::RadioMinimoLuciernagas)
                    throw std::invalid_argument("radio de luciernagas inferior al minimo");
                const float intensidad = intensidadLocal(entrada);
                const auto intervalo = entrada.contains("heights") ? alturas(entrada.at("heights")) : glm::vec2(0.25f, 1.25f);
                const auto color = entrada.value("color", std::string("gold"));
                if (color != "gold" && color != "green")
                    throw std::invalid_argument("color desconocido; usa gold o green");
                comprobarLimites({posicion, glm::vec2(radio), intervalo});
                if (reservarZona(intensidad, nombre))
                    resultado.luciernagas_.push_back({posicion, radio, intensidad,
                        color == "gold" ? ColorLuciernagas::Dorado : ColorLuciernagas::Verde, intervalo});
            });
        }
    }

    const auto zonas = mapa.find("ambientZones");
    if (zonas == mapa.end()) return resultado;
    if (!zonas->is_object()) {
        avisar("ambientZones", "se esperaba un objeto");
        return resultado;
    }

    const auto leerZonas = [&](const char* familia, std::vector<Zona>& destino, bool esPolen) {
        const auto lista = zonas->find(familia);
        if (lista == zonas->end()) return;
        const auto prefijo = std::string("ambientZones.") + familia;
        if (!lista->is_array()) {
            avisar(prefijo, "se esperaba una lista");
            return;
        }
        for (std::size_t i = 0; i < lista->size(); ++i) {
            const auto nombre = prefijo + "[" + std::to_string(i) + "]";
            leerEntrada(nombre, [&] {
                const auto& entrada = (*lista)[i];
                Zona zona{leerZona(entrada), intensidadLocal(entrada)};
                if (esPolen && entrada.contains("particlesPerSecond")) {
                    zona.tasaPolen = numero(entrada.at("particlesPerSecond"));
                    if (zona.tasaPolen < 0 || zona.tasaPolen > EfectosParticulasAmbiente::TicksPorSegundo)
                        throw std::invalid_argument("particlesPerSecond fuera del rango 0-60");
                    if (zona.tasaPolen == 0) return;
                }
                if (reservarZona(zona.intensidad, nombre)) destino.push_back(zona);
            });
        }
    };
    if (polen) leerZonas("pollen", resultado.polen_, true);
    if (hojas) leerZonas("leaves", resultado.hojas_, false);
    if (const auto volumen = zonas->find("fog"); niebla > 0 && volumen != zonas->end()) {
        leerEntrada("ambientZones.fog", [&] {
            const auto zona = leerZona(*volumen);
            // Comprobar el volumen ya trasladado, con la precision usada en el replay.
            if (zona.centro.x - zona.semiextensiones.x >= zona.centro.x + zona.semiextensiones.x ||
                zona.centro.z - zona.semiextensiones.y >= zona.centro.z + zona.semiextensiones.y ||
                zona.centro.y + zona.alturas.x >= zona.centro.y + zona.alturas.y)
                throw std::invalid_argument("la niebla requiere un volumen positivo");
            resultado.niebla_ = Zona{zona, niebla};
        });
    }
    return resultado;
}

bool ConfiguracionAmbiente::activa() const {
    return !luciernagas_.empty() || !polen_.empty() || !hojas_.empty() || niebla_.has_value();
}

void ConfiguracionAmbiente::aplicar(EfectosParticulasAmbiente& ambiente) const {
    for (const auto& grupo : luciernagas_)
        ambiente.crearGrupoLuciernagas(grupo.posicion, grupo.radio, grupo.intensidad, grupo.color, grupo.alturas);
    for (const auto& zona : polen_) ambiente.crearPolen(zona.espacio, zona.intensidad, zona.tasaPolen);
    for (const auto& zona : hojas_) ambiente.crearHojas(zona.espacio, zona.intensidad);
    if (niebla_) ambiente.activarNieblaAmbiental(niebla_->espacio, niebla_->intensidad);
}

}
