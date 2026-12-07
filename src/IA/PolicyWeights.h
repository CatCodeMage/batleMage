#pragma once
#include <filesystem>
#include <vector>
#include <random>

// Una capa densa leida de models/*.bin: salida = pesos * entrada + bias
struct DenseLayer
{
    int inputSize = 0;
    int outputSize = 0;
    std::vector<float> weights;   // [outputSize x inputSize] por filas, como los guarda LibTorch
    std::vector<float> bias;      // [outputSize]

    std::vector<float> apply(const std::vector<float>& input) const;
};

// La red entrenada calculada sin LibTorch, para la app y para los rivales del pasado al entrenar.
class PolicyWeights
{
public:
    explicit PolicyWeights(const std::filesystem::path& weightsFile);

    int inputSize() const { return m_inputSize; }
    int headCount() const { return static_cast<int>(m_heads.size()); }

    // Probabilidades de cada cabeza para una observacion. No guarda nada entre llamadas,
    // asi que varios hilos pueden usar la misma red a la vez
    std::vector<std::vector<float>> computeProbabilities(const std::vector<float>& observation) const;

private:
    int m_inputSize = 0;
    std::vector<DenseLayer> m_hiddenLayers;
    std::vector<DenseLayer> m_heads;
};

// Elige un indice al azar con esas probabilidades: 
// al entrenar, asi explora en vez de repetir siempre la mejor
int sampleIndex(const std::vector<float>& probabilities, std::mt19937& random);