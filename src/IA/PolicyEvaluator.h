#pragma once
// Solo se compila en Entrenamiento|x64: usa OpenMP, como PolicyTrainer
#include "PolicyWeights.h"
#include "RivalPool.h"
#include "TrainingEnvironment.h"

// Lo que sale de jugar sin aprender (4.7c). Las fracciones van de 0 a 1
struct EvaluationResult
{
    int episodes = 0;
    float winFraction = 0.0f;
    float lossFraction = 0.0f;
    float drawFraction = 0.0f;
    float meanReward = 0.0f;
    float meanSeconds = 0.0f;
    float meanEntropy = 0.0f;   // de la cabeza de tacticas en cada decision: a 0, la red ya no duda nunca
    float meanLifeLostByLearner = 0.0f;   // fraccion de su vida maxima, al acabar el combate
    float meanLifeLostByRival = 0.0f;
};

// wandCardsCycle vacio: todos llevan la varita del JSON. Si no, se reparte por turnos: el combate i usa
// wandCardsCycle[i % tamano] (4.9f: una varita contra varias rivales con los mismos combates)
EvaluationResult evaluatePolicy(const PolicyWeights& policy, const TrainingSettings& settings,
    const RivalPool* rivals, int episodes, unsigned seed, const std::vector<WandCardOverrides>& wandCardsCycle = {});