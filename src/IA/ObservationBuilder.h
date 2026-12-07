#pragma once
#include <cstddef>
#include <vector>

class CombatSimulation;

// Orden y tamaño de las entradas de la red (plan 4.4). Si cambia, los pesos guardados dejan de valer
// Aparte de que para una red hay que definir las entradas exactas
namespace ObservationLayout
{
    constexpr int OWN_SIZE = 10;   // velocidad (2), vida, mana, enfriamiento, varita activa (4), puede disparar
    constexpr int RIVAL_SIZE = 9;    // posicion (2), distancia, velocidad (2), vida, mana, me mira, linea de vision
    constexpr int SPELL_COUNT = 8;    // los mas cercanos
    constexpr int VALUES_PER_SPELL = 7;    // posicion (2), velocidad (2), es del rival, daño, existe
    constexpr int RAY_COUNT = 16;
    constexpr int ENVIRONMENT_SIZE = RAY_COUNT + 3;   // rayos, distancia al borde, direccion al centro (2)
    constexpr int TIME_SIZE = 1;
    constexpr int SIZE = OWN_SIZE + RIVAL_SIZE + SPELL_COUNT * VALUES_PER_SPELL + ENVIRONMENT_SIZE + TIME_SIZE;
    static_assert(SIZE == 95, "el plan 4.4 acuerda 95 entradas");
}

// Lo que ve un mago: numeros en [-1, 1], en sus propios ejes (delante = hacia donde mira).
// No guarda nada entre llamadas, asi que varios hilos pueden usarla a la vez
std::vector<float> buildObservation(const CombatSimulation& simulation, size_t playerIndex);