#pragma once
// Solo se compila en Entrenamiento|x64: usa LibTorch
#include <filesystem>
#include <functional>
#include <memory>
#include <random>
#include "Environment.h"
#include "PolicyWeights.h"
#include "TorchPolicy.h"

struct TrainerSettings
{
    int    episodesPerBatch = 64;
    float  discount = 0.99f;          // gamma: cuanto valen las recompensas futuras
    float  entropyWeight = 0.01f;     // evita que se quede con una sola accion demasiado pronto
    double learningRate = 3e-4;
    double weightDecay = 1e-4;
    double maxGradientNorm = 0.5;     // recorte: un lote raro no puede dar un salto enorme
    int    threadCount = 0;           // 0: todos los que de OpenMP; 1 para comparar (5.4b)
};

// REINFORCE con linea base: juega un lote con PolicyWeights (lo mismo que vera la app),
// actualiza TorchPolicy una vez y exporta los pesos para el lote siguiente
class PolicyTrainer
{
public:
    using EnvironmentFactory = std::function<std::unique_ptr<Environment>()>;

    PolicyTrainer(EnvironmentFactory createEnvironment, const std::vector<int>& hiddenSizes,
        const TrainerSettings& settings, const std::filesystem::path& weightsFile);

    // Devuelve la recompensa media por episodio del lote jugado
    float trainOneBatch(std::mt19937& random);

    // La red con la que se juega el lote siguiente: la reserva la usa como "red actual" (4.7)
    std::shared_ptr<const PolicyWeights> getPlayingPolicy() const { return m_playingPolicy; }
private:
    struct EnvironmentShape
    {
        int observationSize = 0;
        std::vector<int> actionCountPerHead;
    };

    // Lo que se guarda de cada decision del lote
    struct Experience
    {
        std::vector<float> observations;                    // todas seguidas: decisiones x observationSize
        std::vector<std::vector<int64_t>> actionsPerHead;   // [cabeza][decision]
        std::vector<float> returns;                         // retorno descontado de cada decision
        std::vector<float> episodeReturns;                  // suma de recompensas de cada episodio, para la consola
    };

    static EnvironmentShape describeEnvironment(const EnvironmentFactory& createEnvironment);
    Experience playBatch(unsigned batchSeed) const;
    Experience playEpisode(unsigned episodeSeed) const;
    static void appendEpisode(Experience& batch, const Experience& episode);
    int threadCount() const;
    void updatePolicy(const Experience& experience);
    void exportPlayingPolicy();

    // El orden importa: m_policy se construye con m_shape, y m_optimizer con los parametros de m_policy
    EnvironmentFactory m_createEnvironment;
    TrainerSettings m_settings;
    EnvironmentShape m_shape;
    TorchPolicy m_policy;
    torch::optim::AdamW m_optimizer;
    std::filesystem::path m_weightsFile;
    std::shared_ptr<const PolicyWeights> m_playingPolicy;
};