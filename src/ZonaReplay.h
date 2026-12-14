#pragma once
// Como se dibuja una zona en el replay. Lo comparten PruebaHechizos y CombatSimulation.
// Visual PROVISIONAL: el replay no guarda escala, asi que el tamano va en el nombre de la entidad:
// esferas por tramos (crecen "a saltos"); cajas y conos con una entidad por hechizo.
#include <cmath>
#include <string>
#include <utility>
#include <glm/glm.hpp>
#include "efectosHechizo.h"
#include "hechizosGestor.h"

struct ZonaReplay {
    glm::vec3 posicion{ 0.0f };
    float giroX = 0.0f;   // solo el tornado: el cono se pone vertical
    std::string nombre;   // entidad de entities.json
};

inline std::string nombreEsferaPorTramo(float radio) {
    // Tramos disponibles en entities.json: se usa el mas cercano
    static const std::pair<float, const char*> tramos[] = {
        {0.25f, "zona_esfera_025"}, {0.5f, "zona_esfera_05"}, {1.0f, "zona_esfera_1"}, {1.5f, "zona_esfera_15"},
        {2.0f, "zona_esfera_2"}, {2.5f, "zona_esfera_25"}, {3.0f, "zona_esfera_3"}, {4.0f, "zona_esfera_4"},
        {5.0f, "zona_esfera_5"}, {6.0f, "zona_esfera_6"}, {7.0f, "zona_esfera_7"} };
    const auto* masCercano = &tramos[0];
    for (const auto& tramo : tramos)
        if (std::abs(tramo.first - radio) < std::abs(masCercano->first - radio)) masCercano = &tramo;
    return masCercano->second;
}

inline ZonaReplay entidadDeZona(const EfectoZona& zona, const HechizosGestor& gestor) {
    const std::string& nombreHechizo = gestor.getCatalogoHechizos().at(zona.carga.idHechizo).definition.name;
    ZonaReplay entidad{ zona.posicion, 0.0f, "zona_" + nombreHechizo };
    // Tornado: rock_cone tiene la punta en +Z; girado 90 grados en X queda vertical con la punta abajo.
    // El modelo esta centrado: se sube media altura para que la punta quede en zona.posicion
    if (const Tornado* tornado = std::get_if<Tornado>(&zona.datos.forma)) {
        constexpr float NOVENTA_GRADOS = 1.5707963f;
        entidad.posicion.y += tornado->altura * 0.5f;
        entidad.giroX = NOVENTA_GRADOS;
        return entidad;
    }
    if (const Esfera* esfera = std::get_if<Esfera>(&zona.datos.forma)) {
        const bool tieneModeloPropio = nombreHechizo == "thunder_storm" || nombreHechizo == "arcane_nova" || nombreHechizo == "frost_nova";
        if (!tieneModeloPropio) entidad.nombre = nombreEsferaPorTramo(esfera->radio * zona.escalaActual());
        return entidad;
    }
    // Cajas y conos empiezan en zona.posicion y el modelo esta centrado: se desplaza medio largo hacia delante
    float largo = 0.0f;
    if (const Caja* caja = std::get_if<Caja>(&zona.datos.forma)) largo = caja->largo * zona.escalaActual();
    if (const Cono* cono = std::get_if<Cono>(&zona.datos.forma)) largo = cono->alcance * zona.escalaActual();
    glm::vec3 delante(zona.direccion.x, 0.0f, zona.direccion.z);
    if (glm::length(delante) > 0.0001f) delante = glm::normalize(delante);
    entidad.posicion += delante * (largo * 0.5f);
    return entidad;
}
