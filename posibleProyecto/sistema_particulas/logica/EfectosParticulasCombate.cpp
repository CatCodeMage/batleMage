#include "EfectosParticulasCombate.h"
#include "GestorParticulasLogica.h"

namespace bm::particles {

void EfectosParticulasCombate::alLanzarHechizo(const DatosHechizoParticulas& hechizo) {
    efectoHechizo({Fase::Lanzamiento, hechizo});
}

void EfectosParticulasCombate::actualizarHechizo(const DatosHechizoParticulas& hechizo) {
    // Los futuros emisores de vuelo se vincularan a hechizo.instancia.
    efectoHechizo({Fase::Vuelo, hechizo});
}

void EfectosParticulasCombate::alFinalizarHechizo(const DatosHechizoParticulas& hechizo, MotivoFinHechizo motivo) {
    // Aqui se podran detener todos los emisores vinculados a la instancia.
    efectoHechizo({Fase::Fin, hechizo, nullptr, motivo});
}

void EfectosParticulasCombate::alImpactarPersonaje(const DatosImpactoParticulas& impacto) {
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

// TODO: Definir los efectos propios del personaje.
void EfectosParticulasCombate::alRecibirDanio(const DatosVidaParticulas&) {}
void EfectosParticulasCombate::alMorirPersonaje(const DatosVidaParticulas&) {}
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
