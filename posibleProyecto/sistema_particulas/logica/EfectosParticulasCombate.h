#pragma once

#include "../../GeneradorIds.h"
#include "../../efectosHechizo.h"
#include "../../skeleton_animation/DeathDissolve.h"
#include "../../skeleton_animation/WandCastPose.h"
#include "GestorParticulasLogica.h"

#include <glm/vec3.hpp>

#include <array>
#include <cstddef>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace bm::particles {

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

struct PisadasAnimadas {
    struct Apoyo {
        double segundos;
        glm::vec3 posicionLocal;
    };
    double duracion;
    std::array<Apoyo, 2> apoyos;

    static std::optional<PisadasAnimadas> leer(std::shared_ptr<const anim::ImportedModel> modelo,
                                              std::string_view clip);
};

// Recibe datos de solo lectura durante el tick. Los nombres se prestan durante la llamada.
class EfectosParticulasCombate {
public:
    explicit EfectosParticulasCombate(GestorParticulasLogica& gestor) : gestor_(gestor) {}

    void alDispararVarita(EntityId lanzador, std::string_view nombre, ElementType elemento);
    // Un disparo pendiente puede esperar a que hit deje paso a cast.
    void actualizarLanzamiento(EntityId lanzador, std::size_t frameIndex,
                               const std::optional<anim::WandTipPose>& punta, bool castOcultoPorHit = false);
    bool tieneLanzamiento(EntityId lanzador) const;
    void registrarDescargas();

    void alLanzarHechizo(const DatosHechizoParticulas& hechizo);
    void actualizarHechizo(const DatosHechizoParticulas& hechizo);
    void alFinalizarHechizo(const DatosHechizoParticulas& hechizo, MotivoFinHechizo motivo);
    void alImpactarPersonaje(const DatosImpactoParticulas& impacto);
    void alImpactarAsset(const DatosImpactoParticulas& impacto, std::string_view tipoAsset);
    void alImpactarSuelo(const DatosImpactoParticulas& impacto);
    void alRebotarHechizo(const DatosImpactoParticulas& impacto);

    void alRecibirDanio(const DatosVidaParticulas& cambio, RitmoDanio ritmo,
                       const glm::vec3& frente = glm::vec3(0.0f, 0.0f, 1.0f));
    void registrarDanio(std::size_t frameIndex);
    void alMorirPersonaje(const DatosVidaParticulas& cambio);
    bool tieneDesintegracion(EntityId personaje) const { return muertes_.contains(personaje); }
    void actualizarDesintegracionPersonaje(EntityId personaje, std::span<const anim::DeathAshPoint> puntos, bool final);
    void alCurarPersonaje(const DatosVidaParticulas& cambio);
    void registrarCuraciones(std::size_t frameIndex);
    void actualizarPisadas(const PisadasAnimadas& pisadas, double anterior, double actual,
                           const glm::mat4& modelo, const glm::vec3& desplazamiento, float suelo);

    void alActivarEscudo(const DatosEscudoParticulas& escudo);
    void actualizarEscudo(const DatosEscudoParticulas& escudo);
    void alRecibirImpactoEscudo(const DatosEscudoParticulas& escudo, const DatosImpactoParticulas& impacto);
    void alDesactivarEscudo(const DatosEscudoParticulas& escudo);

    void alCrearZonaHechizo(const EfectoZona& zona, std::string_view nombre);
    void actualizarZonaHechizo(const EfectoZona& zona, std::string_view nombre);
    void alDanarPersonajeDesdeZona(const EfectoZona& zona, std::string_view nombre, const DatosVidaParticulas& cambio);
    void alTerminarZonaHechizo(const EfectoZona& zona, std::string_view nombre);

    void actualizarEfectosPersistentes(std::size_t frameIndex);

private:
    struct FocoSuelo {
        glm::vec3 posicion;
        glm::vec3 direccion;
        int espera;
        int pulsos;
        int intervalo;
        int fase;
        bool rebote;
        bool encendido = false;
    };
    void efectoContactoSuelo(const DatosImpactoParticulas& impacto, bool rebote);
    void crearEfectoPersistenteSuelo(const DatosImpactoParticulas& impacto, bool rebote);
    struct ContactoDanio {
        glm::vec3 posicion;
        glm::vec3 normal;
    };
    struct DanioPendiente {
        DatosVidaParticulas cambio;
        RitmoDanio ritmo;
        glm::vec3 frente;
        std::optional<ContactoDanio> contacto;
    };
    struct LanzamientoVarita {
        presets::WandPalette paleta;
        bool pendiente = true;
        bool descargaEspecifica = false;
        std::size_t inicio = 0;
        EmitterId nucleo = 0;
        EmitterId estela = 0;
    };
    void detenerLanzamiento(const LanzamientoVarita& lanzamiento);

    enum class Fase { Lanzamiento, Vuelo, ImpactoPersonaje, ImpactoAsset, ImpactoSuelo, Rebote, Fin };
    struct Evento {
        Fase fase;
        const DatosHechizoParticulas& hechizo;
        const DatosImpactoParticulas* impacto = nullptr;
        std::optional<MotivoFinHechizo> motivo = std::nullopt;
        std::string_view tipoAsset{};
    };

    void efectoHechizo(const Evento& evento);
    struct DescargaBolaDeFuego {
        EntityId lanzador;
        glm::vec3 origen;
        glm::vec3 direccion;
    };
    void lanzamientoBolaDeFuego(const DescargaBolaDeFuego& descarga, bool destello);
    void impactoBolaDeFuego(const DatosImpactoParticulas& impacto);
    struct EstelaBolaDeFuego {
        EmitterId brasas = 0;
        EmitterId chispas = 0;
        float fase = 0.0f;
    };
    void iniciarEstelaBolaDeFuego(const DatosHechizoParticulas& hechizo);
    void actualizarEstelaBolaDeFuego(const DatosHechizoParticulas& hechizo);
    void detenerEstelaBolaDeFuego(EntityId instancia);
    void efectoFuego(const Evento& evento);
    void efectoHielo(const Evento& evento);
    void efectoElectrico(const Evento& evento);
    void efectoTierra(const Evento& evento);
    void efectoViento(const Evento& evento);
    void efectoAgua(const Evento& evento);
    void efectoFisico(const Evento& evento);
    void efectoArcano(const Evento& evento);
    void efectoVeneno(const Evento& evento);

    GestorParticulasLogica& gestor_;
    std::vector<FocoSuelo> focosSuelo_;
    std::vector<DanioPendiente> daniosPendientes_;
    std::vector<DatosVidaParticulas> curacionesPendientes_;
    std::unordered_map<EntityId, std::size_t> ultimaReaccion_;
    std::unordered_map<EntityId, std::size_t> muertes_;
    std::unordered_map<EntityId, LanzamientoVarita> lanzamientos_;
    std::vector<DescargaBolaDeFuego> descargasPendientes_;
    std::unordered_map<EntityId, EstelaBolaDeFuego> estelasBolaDeFuego_;
};

}
