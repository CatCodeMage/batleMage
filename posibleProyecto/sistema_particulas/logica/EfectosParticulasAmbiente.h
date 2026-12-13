#pragma once

#include "GestorParticulasLogica.h"

#include <glm/vec2.hpp>

#include <deque>
#include <map>

namespace bm::particles {

// Las alturas se miden desde centro.y. El viento define el rumbo en XZ.
struct ZonaAmbiente {
    glm::vec3 centro{};
    glm::vec2 semiextensiones{1.0f};
    glm::vec2 alturas{0.25f, 2.0f};
    glm::vec2 viento{1.0f, 0.0f};
};

enum class ColorLuciernagas { Dorado, Verde };

class EfectosParticulasAmbiente {
    // Margen para 28 nacimientos/s durante la ventana conservadora de 340 ticks.
    static constexpr std::size_t MaxParticulasPolen = 160;
    static constexpr std::size_t MaxParticulasOtros = 120;

public:
    using ZonaId = std::uint32_t;
    static constexpr std::size_t MaxZonas = 24;
    static constexpr std::size_t MaxParticulas = MaxParticulasPolen + MaxParticulasOtros;
    static constexpr float RadioMinimoLuciernagas = 0.65f;
    static constexpr int TicksPorSegundo = 60;
    static constexpr float TasaPolenPredeterminada = 7.0f;

    explicit EfectosParticulasAmbiente(GestorParticulasLogica& gestor) : gestor_(gestor) {}
    ZonaId crearPolen(const ZonaAmbiente& zona, float intensidad = 1.0f, float tasa = TasaPolenPredeterminada);
    ZonaId crearHojas(const ZonaAmbiente& zona, float intensidad = 1.0f);
    ZonaId crearGrupoLuciernagas(glm::vec3 centro, float radio, float intensidad = 1.0f,
                                ColorLuciernagas color = ColorLuciernagas::Dorado,
                                glm::vec2 alturas = {0.25f, 1.25f});

    // Las alturas son la base y el techo de la capa. Cambiar intensidad tarda hasta 2 s.
    void activarNieblaAmbiental(const ZonaAmbiente& zona, float intensidad);
    void configurarIntensidadNiebla(float intensidad);
    std::optional<AmbientMistState> niebla() const;
    bool configurarIntensidad(ZonaId id, float intensidad);
    bool detener(ZonaId id);
    void actualizar(std::size_t tick); // Una llamada por fotograma, antes de registrarFrame.

private:
    struct Zona {
        ZonaAmbiente espacio;
        ParticleStyleId estilo;
        float tasa;
        float intensidad;
        double credito = 0.0;
        std::uint64_t semilla;
    };

    ZonaId crear(const ZonaAmbiente& espacio, ParticleStyleId estilo, float tasa, float intensidad);
    void emitir(Zona& zona);

    GestorParticulasLogica& gestor_;
    std::map<ZonaId, Zona> zonas_;
    std::deque<std::size_t> nacimientosPolen_;
    std::deque<std::size_t> nacimientosOtros_;
    std::optional<AmbientMistState> niebla_;
    float intensidadNieblaObjetivo_ = 0.0f;
    ZonaId siguienteId_ = 1;
};

struct OpcionesDemostracionAmbiente {
    bool polen = true;
    bool hojas = true;
    bool grupoDorado = true;
    bool grupoVerde = true;
    float niebla = 0.38f;
};

// Coordenadas provisionales. El componente reutilizable no conoce el mapa.
void configurarDemostracionAmbiente(EfectosParticulasAmbiente& ambiente,
                                    const OpcionesDemostracionAmbiente& opciones);

}
