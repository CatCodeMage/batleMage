#include "PolicyController.h"
#include "ObservationBuilder.h"
#include <cstdlib>
#include <stdexcept>
#include <string>

PolicyController::PolicyController(const CombatSimulation& simulation, size_t playerIndex,
    std::shared_ptr<const PolicyWeights> policy, int ticksPerDecision)
    : TacticController(simulation, playerIndex),
    m_policy(std::move(policy)),
    m_ticksPerDecision(ticksPerDecision),
    m_random(static_cast<unsigned>(std::rand()))   // como el resto del azar del combate (plan, 5.1)
{
    const bool fitsObservation = m_policy->inputSize() == ObservationLayout::SIZE;
    const bool hasOneHead = m_policy->headCount() == 1;
    if (!fitsObservation || !hasOneHead)
        throw std::runtime_error("PolicyController: la red tiene " + std::to_string(m_policy->inputSize()) + " entradas y "
            + std::to_string(m_policy->headCount()) + " cabezas; la etapa 1 necesita "
            + std::to_string(ObservationLayout::SIZE) + " entradas y 1 cabeza");
}

void PolicyController::actualizar(Personaje& player, float deltaTime)
{
    if (m_ticksUntilNextDecision <= 0)
    {
        setTactic(chooseTactic());
        m_ticksUntilNextDecision = m_ticksPerDecision;
    }
    --m_ticksUntilNextDecision;
    TacticController::actualizar(player, deltaTime);
}

// Se sortea con las probabilidades de la red, como al entrenar: quedarse siempre con la mas probable puede entrar en bucle
Tactic PolicyController::chooseTactic()
{
    const std::vector<std::vector<float>> probabilitiesPerHead =
        m_policy->computeProbabilities(buildObservation(m_simulation, m_playerIndex));
    const std::vector<float>& tacticProbabilities = probabilitiesPerHead.front();
    if (static_cast<int>(tacticProbabilities.size()) != TACTIC_COUNT)
        throw std::runtime_error("PolicyController: la cabeza de la red tiene " + std::to_string(tacticProbabilities.size())
            + " salidas y hay " + std::to_string(TACTIC_COUNT) + " tacticas");
    return static_cast<Tactic>(sampleIndex(tacticProbabilities, m_random));
}