#include "EfectosParticulasAmbiente.h"

#include "ValidacionParticulas.h"

#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/vector_relational.hpp>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace bm::particles {
namespace {

constexpr float AlturaMinimaHojas = 1.95f; // Recorrido vertical maximo del estilo en 255 ticks.

float intensidadValida(float intensidad) {
    if (!std::isfinite(intensidad)) throw std::invalid_argument("Intensidad ambiental no finita");
    return std::clamp(intensidad, 0.0f, 1.0f);
}

void validarZona(const ZonaAmbiente& zona) {
    if (!detalle::esFinito(zona.centro) || !detalle::esFinito(glm::vec3(zona.semiextensiones, 0)) ||
        !detalle::esFinito(glm::vec3(zona.alturas, 0)) || !detalle::esFinito(glm::vec3(zona.viento, 0)) ||
        zona.semiextensiones.x < 0 || zona.semiextensiones.y < 0 ||
        zona.alturas.x < 0 || zona.alturas.y < zona.alturas.x)
        throw std::invalid_argument("Volumen ambiental invalido");
}

// Secuencia local por zona. Quitar un grupo no cambia las posiciones de los restantes.
float unidad(std::uint64_t& semilla) {
    auto valor = (semilla += 0x9e3779b97f4a7c15ULL);
    valor = (valor ^ (valor >> 30)) * 0xbf58476d1ce4e5b9ULL;
    valor = (valor ^ (valor >> 27)) * 0x94d049bb133111ebULL;
    return static_cast<float>((valor ^ (valor >> 31)) >> 40) / 16777216.0f;
}

}

EfectosParticulasAmbiente::ZonaId EfectosParticulasAmbiente::crear(
    const ZonaAmbiente& espacio, ParticleStyleId estilo, float tasa, float intensidad) {
    validarZona(espacio);
    if (zonas_.size() >= MaxZonas) throw std::length_error("Demasiadas zonas ambientales");
    const ZonaId id = siguienteId_++;
    zonas_.emplace(id, Zona{espacio, estilo, tasa, intensidadValida(intensidad), 0.0, id});
    return id;
}

EfectosParticulasAmbiente::ZonaId EfectosParticulasAmbiente::crearPolen(
    const ZonaAmbiente& zona, float intensidad, float tasa) {
    if (!std::isfinite(tasa) || tasa < 0 || tasa > TicksPorSegundo)
        throw std::invalid_argument("Tasa de polen fuera del rango 0-60");
    return crear(zona, presets::AmbientPollen, tasa, intensidad);
}

EfectosParticulasAmbiente::ZonaId EfectosParticulasAmbiente::crearHojas(const ZonaAmbiente& zona, float intensidad) {
    auto elevada = zona;
    validarZona(elevada);
    elevada.alturas.x = (std::max)(elevada.alturas.x, AlturaMinimaHojas);
    elevada.alturas.y = (std::max)(elevada.alturas.y, elevada.alturas.x);
    return crear(elevada, presets::AmbientLeaf, 1.35f, intensidad);
}

EfectosParticulasAmbiente::ZonaId EfectosParticulasAmbiente::crearGrupoLuciernagas(
    glm::vec3 centro, float radio, float intensidad, ColorLuciernagas color, glm::vec2 alturas) {
    if (!std::isfinite(radio) || radio < RadioMinimoLuciernagas) throw std::invalid_argument("Radio de luciernagas insuficiente");
    // Reservar el recorrido del estilo dentro del radio pedido.
    return crear({centro, glm::vec2(radio - RadioMinimoLuciernagas), alturas, {}},
        color == ColorLuciernagas::Dorado ? presets::AmbientFirefly : presets::AmbientMagicMote, 2.1f, intensidad);
}

void EfectosParticulasAmbiente::activarNieblaAmbiental(const ZonaAmbiente& zona, float intensidad) {
    validarZona(zona);
    const glm::vec3 min = zona.centro + glm::vec3(-zona.semiextensiones.x, zona.alturas.x, -zona.semiextensiones.y);
    const glm::vec3 max = zona.centro + glm::vec3(zona.semiextensiones.x, zona.alturas.y, zona.semiextensiones.y);
    if (!detalle::esFinito(min) || !detalle::esFinito(max) || !glm::all(glm::greaterThan(max, min)))
        throw std::invalid_argument("La capa de niebla debe tener un volumen positivo");
    intensidadNieblaObjetivo_ = intensidadValida(intensidad);
    niebla_ = AmbientMistState{min, max, 0.36f * glm::vec3(zona.viento.x, 0, zona.viento.y),
                               niebla_ ? niebla_->intensity : 0.0f};
}

void EfectosParticulasAmbiente::configurarIntensidadNiebla(float intensidad) {
    intensidadNieblaObjetivo_ = intensidadValida(intensidad);
}

std::optional<AmbientMistState> EfectosParticulasAmbiente::niebla() const {
    return niebla_ && niebla_->intensity > 0.0f ? niebla_ : std::nullopt;
}

bool EfectosParticulasAmbiente::configurarIntensidad(ZonaId id, float intensidad) {
    const auto zona = zonas_.find(id);
    if (zona == zonas_.end()) return false;
    zona->second.intensidad = intensidadValida(intensidad);
    if (zona->second.intensidad == 0.0f) zona->second.credito = 0.0;
    return true;
}

bool EfectosParticulasAmbiente::detener(ZonaId id) {
    return zonas_.erase(id) != 0;
}

void EfectosParticulasAmbiente::actualizar(std::size_t tick) {
    if (niebla_) {
        constexpr float Paso = 1.0f / (2 * TicksPorSegundo);
        const float delta = intensidadNieblaObjetivo_ - niebla_->intensity;
        if (std::abs(delta) <= Paso + 0.000001f) niebla_->intensity = intensidadNieblaObjetivo_;
        else niebla_->intensity += std::copysign(Paso, delta);
    }
    // La caducidad conservadora del estilo mas longevo acota memoria y nacimientos,
    // incluso al apagar y recrear zonas repetidamente.
    for (auto* nacimientos : {&nacimientosPolen_, &nacimientosOtros_}) {
        while (!nacimientos->empty() && tick - nacimientos->front() >= presets::AmbientMaxLifeTicks)
            nacimientos->pop_front();
    }
    for (auto& [id, zona] : zonas_) {
        zona.credito += double(zona.tasa) * zona.intensidad / TicksPorSegundo;
        if (zona.credito < 1.0) continue;
        zona.credito -= 1.0;
        const bool polen = zona.estilo == presets::AmbientPollen;
        auto& nacimientos = polen ? nacimientosPolen_ : nacimientosOtros_;
        if (nacimientos.size() == (polen ? MaxParticulasPolen : MaxParticulasOtros)) continue;
        emitir(zona);
        nacimientos.push_back(tick);
    }
}

void EfectosParticulasAmbiente::emitir(Zona& zona) {
    const auto& espacio = zona.espacio;
    auto& semilla = zona.semilla;
    const bool luciernaga = zona.estilo == presets::AmbientFirefly || zona.estilo == presets::AmbientMagicMote;
    const float u = unidad(semilla);
    const float v = unidad(semilla);
    glm::vec2 punto(2.0f * u - 1.0f, 2.0f * v - 1.0f);
    if (luciernaga) {
        const float angulo = glm::two_pi<float>() * u;
        punto = std::sqrt(v) * glm::vec2(std::cos(angulo), std::sin(angulo));
    }
    punto *= espacio.semiextensiones;
    const float altura = glm::mix(espacio.alturas.x, espacio.alturas.y, unidad(semilla));
    auto viento = espacio.viento;
    const float escala = (std::max)(std::abs(viento.x), std::abs(viento.y));
    if (escala > 0) viento = glm::normalize(viento / escala);
    else if (zona.estilo == presets::AmbientLeaf) viento = {1, 0};
    if (luciernaga) {
        const float angulo = glm::two_pi<float>() * unidad(semilla);
        viento = {std::cos(angulo), std::sin(angulo)};
    }
    const float caida = zona.estilo == presets::AmbientLeaf ? -0.48f : 0.0f;
    gestor_.generarAmbiente(zona.estilo, espacio.centro + glm::vec3(punto.x, altura, punto.y),
                            glm::vec3(viento.x, caida, viento.y));
}

void configurarDemostracionAmbiente(EfectosParticulasAmbiente& ambiente,
                                    const OpcionesDemostracionAmbiente& opciones) {
    if (opciones.polen)
        ambiente.crearPolen({{0, 0, 0}, {18, 12}, {0.65f, 3.4f}, {1, 0.3f}}, 0.86f);
    if (opciones.hojas) {
        ambiente.crearHojas({{-11, 0, 4}, {5, 5}, {2.1f, 3.4f}, {1, -0.35f}}, 0.82f);
        ambiente.crearHojas({{10, 0, -4}, {5, 4}, {2.25f, 3.5f}, {1, -0.35f}}, 0.70f);
    }
    if (opciones.grupoDorado)
        ambiente.crearGrupoLuciernagas({-5, 0, 3}, 2.4f, 0.86f);
    if (opciones.grupoVerde)
        ambiente.crearGrupoLuciernagas({6, 0, -3}, 2.15f, 0.76f, ColorLuciernagas::Verde);
    ambiente.activarNieblaAmbiental({{0, 0, 0}, {29, 22}, {0.0f, 1.6f}, {1, 0.2f}}, opciones.niebla);
}

}
