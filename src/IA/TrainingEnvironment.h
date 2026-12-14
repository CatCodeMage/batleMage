#pragma once
#include <memory>
#include <string>
#include <filesystem>
#include "Environment.h"
#include "CombatSimulation.h"
#include "TacticController.h"
#include "RivalPool.h"
#include <vector>

struct RewardWeights
{
    float damageDealt = 1.0f;
    float damageReceived = 1.0f;
    float win = 1.0f;
    float loss = 1.0f;
    float timePenaltyPerSecond = 0.005f;
};

// Lo que se lee de db/rl_environment.json
struct TrainingSettings
{
    std::string combatFile;   // relativo, para dataPath
    int episodeSeconds = 60;
    float decisionIntervalSeconds = 0.25f;
    RewardWeights rewards;

    int ticksPerDecision() const;
};

TrainingSettings readTrainingSettings(const std::filesystem::path& settingsFile);

// El ritmo con el que se entreno una red viaja con ella: policy_info.json en la misma carpeta que su .bin
void writePolicyInfo(const std::filesystem::path& policyFolder, const TrainingSettings& settings);

// Cada cuantos ticks decide la red de policyFile, segun el policy_info.json de su carpeta
int ticksPerDecisionOf(const std::filesystem::path& policyFile);

// Cartas de la primera varita de cada lado (4.9). Vacias: la varita del JSON
struct WandCardOverrides
{
    std::vector<std::string> learnerCards;
    std::vector<std::string> rivalCards;
};

// Entorno del 4.4: un combate contra la maquina de estados, o contra una red si se le da una (4.7).
// Etapa 1: una cabeza con las 8 tacticas
class TrainingEnvironment : public Environment
{
public:
    // learnerWandCards vacio: el aprendiz lleva la varita del JSON; si no, esas cartas en su primera varita (4.9)
    // rivalPool nulo: el rival es la maquina de estados de combat_1.json. wandCards vacio: las varitas del JSON
    explicit TrainingEnvironment(const TrainingSettings& settings, const RivalPool* rivalPool = nullptr,
        WandCardOverrides wandCards = {});

    int observationSize() const override;
    std::vector<int> actionCountPerHead() const override;
    std::vector<float> reset(std::mt19937& random) override;
    StepResult step(const std::vector<int>& actionPerHead) override;

    // Para las estadisticas (4.4b-3) y los registros del entrenamiento
    const CombatSimulation& getSimulation() const { return *m_simulation; }
    size_t getLearnerIndex() const { return m_learnerIndex; }

    const TacticController& getTacticController() const { return *m_tactics; }
private:
    struct Lives { float learner; float rival; };

    size_t rivalIndex() const;
    Lives currentLives() const;
    float rewardSince(const Lives& before, int ticksPlayed) const;
    float endOfEpisodeReward() const;

    void applyWandCardOverrides();

    TrainingSettings m_settings;
    int m_ticksPerDecision;
    const RivalPool* m_rivalPool;   
    WandCardOverrides m_wandCards;

    std::unique_ptr<CombatSimulation> m_simulation;   // nueva en cada reset; TacticController guarda una referencia a ella
    TacticController* m_tactics = nullptr;            // es de m_simulation
    size_t m_learnerIndex = 0;
};