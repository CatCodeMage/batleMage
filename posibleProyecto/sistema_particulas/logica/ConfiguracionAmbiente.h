#pragma once

#include "EfectosParticulasAmbiente.h"

#include <nlohmann/json.hpp>

#include <optional>
#include <vector>

namespace bm::particles {

class ConfiguracionAmbiente {
public:
    static ConfiguracionAmbiente leer(const nlohmann::json& combate, const nlohmann::json& mapa);
    bool activa() const;
    void aplicar(EfectosParticulasAmbiente& ambiente) const;

private:
    struct Zona {
        ZonaAmbiente espacio;
        float intensidad;
        float tasaPolen = EfectosParticulasAmbiente::TasaPolenPredeterminada;
    };
    struct Grupo {
        glm::vec3 posicion;
        float radio;
        float intensidad;
        ColorLuciernagas color;
        glm::vec2 alturas;
    };

    std::vector<Grupo> luciernagas_;
    std::vector<Zona> polen_;
    std::vector<Zona> hojas_;
    std::optional<Zona> niebla_;
};

}
