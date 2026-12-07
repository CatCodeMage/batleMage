#pragma once
#include <memory>
#include <random>
#include "TacticController.h"
#include "PolicyWeights.h"

// El ControladorRL del plan: cada pocos ticks la red elige una tactica y TacticController la ejecuta
class PolicyController : public TacticController
{
public:
    PolicyController(const CombatSimulation& simulation, size_t playerIndex,
        std::shared_ptr<const PolicyWeights> policy, int ticksPerDecision);

    void actualizar(Personaje& player, float deltaTime) override;

private:
    Tactic chooseTactic();

    std::shared_ptr<const PolicyWeights> m_policy;   // compartida: la leen los dos magos y, en el 5.4, todos los hilos
    int m_ticksPerDecision;
    int m_ticksUntilNextDecision = 0;                // 0: decide en el primer tick
    std::mt19937 m_random;
};