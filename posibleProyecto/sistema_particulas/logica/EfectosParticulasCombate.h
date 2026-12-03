#pragma once

#include "../../GeneradorIds.h"
#include "../../efectosHechizo.h"

#include <glm/vec3.hpp>

#include <cstddef>
#include <optional>
#include <string_view>

namespace bm::particles {

class GestorParticulasLogica;

struct DatosHechizoParticulas {
    int tipo;
    std::string_view nombre;
    ElementType elemento;
    EntityId instancia;
    EntityId lanzador;
    glm::vec3 posicion;
    glm::vec3 direccion;
};

struct DatosImpactoParticulas {
    DatosHechizoParticulas hechizo;
    glm::vec3 posicion;
    glm::vec3 normal;
    glm::vec3 direccionEntrante;
    EntityId objetivo = INVALID_ENTITY;
};

struct DatosVidaParticulas {
    EntityId personaje;
    EntityId fuente;
    glm::vec3 posicion;
    float cantidad;
    float vidaRestante;
};

struct DatosEscudoParticulas {
    EntityId escudo;
    EntityId personaje;
    glm::vec3 posicion;
};

enum class MotivoFinHechizo { Expiracion, Destruccion, Superficie, FinCombate };

// Recibe datos de solo lectura durante el tick. Los nombres se prestan durante la llamada.
class EfectosParticulasCombate {
public:
    explicit EfectosParticulasCombate(GestorParticulasLogica& gestor) : gestor_(gestor) {}

    void alLanzarHechizo(const DatosHechizoParticulas& hechizo);
    void actualizarHechizo(const DatosHechizoParticulas& hechizo);
    void alFinalizarHechizo(const DatosHechizoParticulas& hechizo, MotivoFinHechizo motivo);
    void alImpactarPersonaje(const DatosImpactoParticulas& impacto);
    void alImpactarAsset(const DatosImpactoParticulas& impacto, std::string_view tipoAsset);
    void alImpactarSuelo(const DatosImpactoParticulas& impacto);
    void alRebotarHechizo(const DatosImpactoParticulas& impacto);

    void alRecibirDanio(const DatosVidaParticulas& cambio);
    void alMorirPersonaje(const DatosVidaParticulas& cambio);
    void alCurarPersonaje(const DatosVidaParticulas& cambio);

    void alActivarEscudo(const DatosEscudoParticulas& escudo);
    void actualizarEscudo(const DatosEscudoParticulas& escudo);
    void alRecibirImpactoEscudo(const DatosEscudoParticulas& escudo, const DatosImpactoParticulas& impacto);
    void alDesactivarEscudo(const DatosEscudoParticulas& escudo);

    void alCrearZonaHechizo(const EfectoZona& zona, std::string_view nombre);
    void actualizarZonaHechizo(const EfectoZona& zona, std::string_view nombre);
    void alDanarPersonajeDesdeZona(const EfectoZona& zona, std::string_view nombre, const DatosVidaParticulas& cambio);
    void alTerminarZonaHechizo(const EfectoZona& zona, std::string_view nombre);

    void crearEfectoPersistenteSuelo(const DatosImpactoParticulas& impacto);
    void actualizarEfectosPersistentes(std::size_t frameIndex);

private:
    enum class Fase { Lanzamiento, Vuelo, ImpactoPersonaje, ImpactoAsset, ImpactoSuelo, Rebote, Fin };
    struct Evento {
        Fase fase;
        const DatosHechizoParticulas& hechizo;
        const DatosImpactoParticulas* impacto = nullptr;
        std::optional<MotivoFinHechizo> motivo = std::nullopt;
        std::string_view tipoAsset{};
    };

    void efectoHechizo(const Evento& evento);
    void impactoBolaDeFuego(const DatosImpactoParticulas& impacto);
    void efectoFuego(const Evento& evento);
    void efectoHielo(const Evento& evento);
    void efectoElectrico(const Evento& evento);
    void efectoTierra(const Evento& evento);
    void efectoViento(const Evento& evento);
    void efectoAgua(const Evento& evento);
    void efectoFisico(const Evento& evento);
    void efectoArcano(const Evento& evento);
    void efectoVeneno(const Evento& evento);

    [[maybe_unused]] GestorParticulasLogica& gestor_;
};

}
