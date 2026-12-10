#include "lanzadorHechizos.h"
#include "hechizosGestor.h"   // aquí sí hace falta: usamos getCarta y spawnDisparo

EstadoDisparo LanzadorHechizos::leerCartas(const std::vector<int>& ranuras, int& indice,
    float manaDisponible) const {
    return leerCartas(m_gestor, ranuras, indice, manaDisponible);
}

// Lectura de izquierda a derecha. Reglas:
// - Cada carta paga su maná; si no hay maná para la siguiente, se deja de leer y sale lo que haya.
// - deck_reset (CartaReinicio) salta al inicio de ESTE disparo y se relee todo (pagándolo otra vez);
//   la segunda vez que se llega a ese reinicio, se lo salta. Los multicast releídos vuelven a sumar robos.
EstadoDisparo LanzadorHechizos::leerCartas(const HechizosGestor& gestor, const std::vector<int>& ranuras,
    int& indice, float manaDisponible) {
    EstadoDisparo estado;
    LectorCartas lector;
    const int total = static_cast<int>(ranuras.size());
    const int inicioDisparo = indice;   // a donde salta el reinicio
    uint64_t reiniciosUsados = 0;       // un bit por ranura: cada reinicio salta una sola vez

    while (lector.robosPendientes > 0 && indice < total) {
        const int ranura = indice;
        const int idCarta = ranuras[indice++];
        if (idCarta < 0) continue;                                       // ranura vacía (-1)

        const Carta* carta = gestor.getCarta(idCarta);
        if (!carta) continue;                                            // id desconocido

        // Reinicio ya usado en este disparo: se lo salta sin cobrarlo
        const uint64_t bit = (ranura < 64) ? (1ull << ranura) : 0;
        if (carta->tipo() == TipoCarta::Reinicio && (bit == 0 || (reiniciosUsados & bit))) continue;

        // Sin maná para la siguiente carta: deja de leer y sale lo que haya
        if (estado.mana + carta->getMana() > manaDisponible) break;

        estado.mana += carta->getMana();
        estado.castDelay += carta->getCastDelay();
        estado.recarga += carta->getRecarga();
        carta->aplicar(estado, lector);                                  // cada carta hace lo suyo

        if (lector.saltarAlInicio) {                                     // lo ha pedido un reinicio (jump)
            lector.saltarAlInicio = false;
            reiniciosUsados |= bit;
            indice = inicioDisparo;
        }
    }
    return estado;
}

ResultadoDisparo LanzadorHechizos::disparar(const std::vector<int>& ranuras, int indiceInicial,
    float manaDisponible, const glm::vec3& origen,
    const glm::vec3& direccion, int idLanzador) {
    int indice = indiceInicial;
    const EstadoDisparo estado = leerCartas(ranuras, indice, manaDisponible);

    ResultadoDisparo r;
    if (estado.numProyectiles > 0) {
        r.proyectilesLanzados = m_gestor.spawnDisparo(estado, origen, direccion, idLanzador);
    }
    r.disparado = r.proyectilesLanzados > 0;
    r.manaGastado = estado.mana;      // como en Noita: se gasta aunque no salga nada
    r.castDelay = estado.castDelay;
    r.recarga = estado.recarga;
    r.hayQueRecargar = indice >= static_cast<int>(ranuras.size());
    r.nuevoIndice = r.hayQueRecargar ? 0 : indice;
    return r;
}