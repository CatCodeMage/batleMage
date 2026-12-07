#pragma once
#include <random>
#include <vector>

struct StepResult
{
    std::vector<float> observation;   // la que se ve despues de actuar
    float reward = 0.0f;
    bool isFinished = false;
};

// Lo que el entrenador necesita de un entorno: el de juguete (4.3) y el del combate (4.4)
class Environment
{
public:
    virtual ~Environment() = default;

    virtual int observationSize() const = 0;
    virtual std::vector<int> actionCountPerHead() const = 0;   // un tamaño por cabeza de la red
    virtual std::vector<float> reset(std::mt19937& random) = 0;
    virtual StepResult step(const std::vector<int>& actionPerHead) = 0;
};