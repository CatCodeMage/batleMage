#include "RivalPool.h"

RivalPool::RivalPool(const RivalMix& mix, size_t maxCopies)
    : m_mix(mix), m_maxCopies(maxCopies)
{
}

void RivalPool::setCurrentPolicy(std::shared_ptr<const PolicyWeights> currentPolicy)
{
    m_currentPolicy = std::move(currentPolicy);
}

void RivalPool::addCopy(std::shared_ptr<const PolicyWeights> copy)
{
    m_copies.push_back(std::move(copy));
    if (m_copies.size() > m_maxCopies)
        m_copies.pop_front();
}

// Mientras no hay copias (las primeras 50 actualizaciones), su parte se la lleva la red actual
std::shared_ptr<const PolicyWeights> RivalPool::chooseRival(std::mt19937& random) const
{
    const float draw = std::uniform_real_distribution<float>(0.0f, 1.0f)(random);
    const bool isStateMachine = draw >= m_mix.currentPolicy + m_mix.pastCopy;
    if (isStateMachine)
        return nullptr;

    const bool isCurrentPolicy = draw < m_mix.currentPolicy || m_copies.empty();
    if (isCurrentPolicy)
        return m_currentPolicy;

    const size_t copyIndex = std::uniform_int_distribution<size_t>(0, m_copies.size() - 1)(random);
    return m_copies[copyIndex];
}