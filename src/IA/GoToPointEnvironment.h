#pragma once
#include <glm/glm.hpp>
#include "Environment.h"

// Entorno de juguete del 4.3: un punto en 2D tiene que llegar a un objetivo.
// Recompensa = -distancia en cada paso, asi que cuanto antes llegue, mejor.
class GoToPointEnvironment : public Environment
{
public:
    static constexpr float AREA_HALF_SIZE   = 10.0f;   // salida y objetivo dentro de [-10, 10] x [-10, 10]
    static constexpr float STEP_LENGTH      = 0.5f;
    static constexpr float ARRIVAL_DISTANCE = 0.5f;
    static constexpr int   MAX_STEPS        = 80;      // la diagonal (28,3) se recorre en 57 pasos
    static constexpr int   MOVE_COUNT       = 9;       // quieto y las 8 direcciones

    int observationSize() const override { return 2; }
    std::vector<int> actionCountPerHead() const override { return { MOVE_COUNT }; }
    std::vector<float> reset(std::mt19937& random) override;
    StepResult step(const std::vector<int>& actionPerHead) override;

    float distanceToTarget() const;
    bool hasArrived() const { return distanceToTarget() < ARRIVAL_DISTANCE; }

private:
    std::vector<float> observe() const;

    glm::vec2 m_position{ 0.0f };
    glm::vec2 m_target{ 0.0f };
    int m_stepsTaken = 0;
};