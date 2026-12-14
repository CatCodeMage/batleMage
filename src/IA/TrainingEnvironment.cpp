#include "TrainingEnvironment.h"
#include "ObservationBuilder.h"
#include "TacticController.h"
#include "Paths.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <nlohmann/json.hpp>

TrainingSettings readTrainingSettings(const std::filesystem::path& settingsFile)
{
    std::ifstream in(settingsFile);
    if (!in)
        throw std::runtime_error("no se puede abrir " + settingsFile.string());

    try
    {
        const nlohmann::json config = nlohmann::json::parse(in);
        const nlohmann::json& rewards = config.at("rewards");

        TrainingSettings settings;
        settings.combatFile = config.at("combatFile").get<std::string>();
        settings.episodeSeconds = config.at("episodeSeconds").get<int>();
        settings.decisionIntervalSeconds = config.at("decisionIntervalSeconds").get<float>();
        settings.rewards.damageDealt = rewards.at("damageDealt").get<float>();
        settings.rewards.damageReceived = rewards.at("damageReceived").get<float>();
        settings.rewards.win = rewards.at("win").get<float>();
        settings.rewards.loss = rewards.at("loss").get<float>();
        settings.rewards.timePenaltyPerSecond = rewards.at("timePenaltyPerSecond").get<float>();
        return settings;
    }
    catch (const nlohmann::json::exception& error)
    {
        throw std::runtime_error(settingsFile.string() + ": " + error.what());   // si no, no se sabe que fichero falla
    }
}

namespace
{
    constexpr const char* POLICY_INFO_FILE = "policy_info.json";
}

void writePolicyInfo(const std::filesystem::path& policyFolder, const TrainingSettings& settings)
{
    const std::filesystem::path infoFile = policyFolder / POLICY_INFO_FILE;
    std::ofstream out(infoFile);
    if (!out)
        throw std::runtime_error("no se puede escribir " + infoFile.string());
    out << nlohmann::json{ { "decisionIntervalSeconds", settings.decisionIntervalSeconds } }.dump(2) << '\n';
}

int ticksPerDecisionOf(const std::filesystem::path& policyFile)
{
    const std::filesystem::path infoFile = policyFile.parent_path() / POLICY_INFO_FILE;
    std::ifstream in(infoFile);
    if (!in)
        throw std::runtime_error("no se puede abrir " + infoFile.string()
            + ": cada red lleva al lado el policy_info.json que escribe trainBySelfPlay");

    TrainingSettings settings;
    try
    {
        settings.decisionIntervalSeconds = nlohmann::json::parse(in).at("decisionIntervalSeconds").get<float>();
    }
    catch (const nlohmann::json::exception& error)
    {
        throw std::runtime_error(infoFile.string() + ": " + error.what());   // si no, no se sabe que fichero falla
    }
    return settings.ticksPerDecision();
}

TrainingEnvironment::TrainingEnvironment(const TrainingSettings& settings, const RivalPool* rivalPool,
    WandCardOverrides wandCards)
    : m_settings(settings),
    m_ticksPerDecision(settings.ticksPerDecision()),
    m_rivalPool(rivalPool),
    m_wandCards(std::move(wandCards))
{
}

int TrainingEnvironment::observationSize() const
{
    return ObservationLayout::SIZE;
}

std::vector<int> TrainingEnvironment::actionCountPerHead() const
{
    return { TACTIC_COUNT };
}

// Antes de setup, que es cuando se crean las varitas
void TrainingEnvironment::applyWandCardOverrides()
{
    // 1 contra 1. rivalIndex() aun no sirve: opponentIndexOf divide por el numero de magos, que antes de setup es 0
    const size_t rivalSide = m_learnerIndex == 0 ? 1 : 0;
    if (!m_wandCards.learnerCards.empty())
        m_simulation->overrideWandCards(m_learnerIndex, m_wandCards.learnerCards);
    if (!m_wandCards.rivalCards.empty())
        m_simulation->overrideWandCards(rivalSide, m_wandCards.rivalCards);
}

// random solo elige el lado: las varitas y la maquina de estados siguen con std::rand (plan, 5.1)
std::vector<float> TrainingEnvironment::reset(std::mt19937& random)
{
    // Lado al azar: combat_1 esta desequilibrado y, desde un solo lado, solo aprenderia ese combate.
    // Va antes de setup porque la varita evolucionada se pone en el lado del aprendiz. setup no usa
    // este generador, asi que la secuencia del mt19937 (lado y despues rival) es la misma de antes
    m_learnerIndex = std::uniform_int_distribution<size_t>(0, 1)(random);

    m_simulation = std::make_unique<CombatSimulation>();
    applyWandCardOverrides();
    m_simulation->setup(dataPath(m_settings.combatFile), CombatSimulation::RecordingMode::Fast);
    m_simulation->setTimeLimitSeconds(m_settings.episodeSeconds);
    m_tactics = &m_simulation->useTacticController(m_learnerIndex);
    // Despues del lado y con el mismo generador: el rival tambien depende solo de la semilla del episodio (5.2)
    const std::shared_ptr<const PolicyWeights> rivalPolicy = m_rivalPool ? m_rivalPool->chooseRival(random) : nullptr;
    if (rivalPolicy)
        m_simulation->usePolicyController(rivalIndex(), rivalPolicy, m_ticksPerDecision);

    return buildObservation(*m_simulation, m_learnerIndex);
}

int TrainingSettings::ticksPerDecision() const
{
    return std::max(1, static_cast<int>(std::lround(decisionIntervalSeconds * CombatSimulation::TICKS_PER_SECOND)));
}

StepResult TrainingEnvironment::step(const std::vector<int>& actionPerHead)
{
    m_tactics->setTactic(static_cast<Tactic>(actionPerHead.at(0)));
    const Lives livesBefore = currentLives();

    int ticksPlayed = 0;
    while (ticksPlayed < m_ticksPerDecision && !m_simulation->isFinished())
    {
        m_simulation->step();
        ++ticksPlayed;
    }

    StepResult result;
    result.isFinished = m_simulation->isFinished();
    result.reward = rewardSince(livesBefore, ticksPlayed) + (result.isFinished ? endOfEpisodeReward() : 0.0f);
    result.observation = buildObservation(*m_simulation, m_learnerIndex);
    return result;
}

size_t TrainingEnvironment::rivalIndex() const
{
    return m_simulation->opponentIndexOf(m_learnerIndex);
}

TrainingEnvironment::Lives TrainingEnvironment::currentLives() const
{
    return { m_simulation->getPlayer(m_learnerIndex).getVida(), m_simulation->getPlayer(rivalIndex()).getVida() };
}

// El dano cuenta como fraccion de la vida maxima de quien lo recibe: vale lo mismo con magos de mas o menos vida
float TrainingEnvironment::rewardSince(const Lives& before, int ticksPlayed) const
{
    const Lives now = currentLives();
    const RewardWeights& weights = m_settings.rewards;
    const float damageDealt = (before.rival - now.rival) / m_simulation->getPlayer(rivalIndex()).getVidaMax();
    const float damageReceived = (before.learner - now.learner) / m_simulation->getPlayer(m_learnerIndex).getVidaMax();
    const float secondsPlayed = ticksPlayed * CombatSimulation::SECONDS_PER_TICK;
    return weights.damageDealt * damageDealt - weights.damageReceived * damageReceived - weights.timePenaltyPerSecond * secondsPlayed;
}

float TrainingEnvironment::endOfEpisodeReward() const
{
    const int winnerId = m_simulation->getWinnerId();   // 0: sin ganador (tiempo agotado o los dos muertos)
    if (winnerId == m_simulation->getPlayer(m_learnerIndex).getId())
        return m_settings.rewards.win;
    if (winnerId == m_simulation->getPlayer(rivalIndex()).getId())
        return -m_settings.rewards.loss;
    return 0.0f;
}