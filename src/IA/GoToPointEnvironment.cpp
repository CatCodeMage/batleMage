#include "GoToPointEnvironment.h"
#include <glm/gtc/constants.hpp>
#include <cmath>

namespace
{
    // 0 = quieto; 1-8 = las ocho direcciones cada 45 grados, empezando por +x
    glm::vec2 moveDirection(int move)
    {
        if (move == 0)
            return glm::vec2(0.0f);
        const float angle = (move - 1) * glm::quarter_pi<float>();
        return glm::vec2(std::cos(angle), std::sin(angle));
    }
}

std::vector<float> GoToPointEnvironment::reset(std::mt19937& random)
{
    std::uniform_real_distribution<float> coordinate(-AREA_HALF_SIZE, AREA_HALF_SIZE);
    m_position = { coordinate(random), coordinate(random) };
    m_target   = { coordinate(random), coordinate(random) };
    m_stepsTaken = 0;
    return observe();
}

StepResult GoToPointEnvironment::step(const std::vector<int>& actionPerHead)
{
    m_position += STEP_LENGTH * moveDirection(actionPerHead[0]);
    ++m_stepsTaken;

    StepResult result;
    result.observation = observe();
    result.reward = -distanceToTarget() / AREA_HALF_SIZE;   // dividida para que sea de orden 1, como las entradas
    result.isFinished = hasArrived() || m_stepsTaken >= MAX_STEPS;
    return result;
}

float GoToPointEnvironment::distanceToTarget() const
{
    return glm::length(m_target - m_position);
}

// Hacia donde esta el objetivo, escalado al area: la red ve numeros de orden 1
std::vector<float> GoToPointEnvironment::observe() const
{
    const glm::vec2 towardTarget = (m_target - m_position) / AREA_HALF_SIZE;
    return { towardTarget.x, towardTarget.y };
}