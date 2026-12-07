#pragma once
#include <deque>
#include <memory>
#include <random>
#include "PolicyWeights.h"

// Con que frecuencia sale cada rival en el autoentrenamiento (4.7). Lo que falta hasta 1 es la maquina de estados
struct RivalMix
{
    float currentPolicy = 0.5f;   // la red que se esta entrenando: aprende contra su propio nivel
    float pastCopy = 0.3f;        // una copia vieja al azar: que no olvide como ganar a versiones anteriores
};

// chooseRival se llama desde varios hilos a la vez (5.4), por eso solo lee.
// setCurrentPolicy y addCopy se llaman entre lotes, en el hilo principal
class RivalPool
{
public:
    RivalPool(const RivalMix& mix, size_t maxCopies);

    void setCurrentPolicy(std::shared_ptr<const PolicyWeights> currentPolicy);
    void addCopy(std::shared_ptr<const PolicyWeights> copy);   // con maxCopies llenas, se olvida la mas vieja

    // nullptr: la maquina de estados de combat_1.json
    std::shared_ptr<const PolicyWeights> chooseRival(std::mt19937& random) const;

    size_t getCopyCount() const { return m_copies.size(); }
private:
    RivalMix m_mix;
    size_t m_maxCopies;
    std::shared_ptr<const PolicyWeights> m_currentPolicy;
    std::deque<std::shared_ptr<const PolicyWeights>> m_copies;
};