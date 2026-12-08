#include "PolicyEvaluator.h"
#include "ParallelEpisodes.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>
#include <omp.h>

namespace
{
    enum class CombatResult { Win, Loss, Draw };

    struct EpisodeOutcome
    {
        CombatResult result = CombatResult::Draw;
        float reward = 0.0f;
        float seconds = 0.0f;
        double entropySum = 0.0;   // double: se suman miles de decisiones
        int decisions = 0;
        float lifeLostByLearner = 0.0f;
        float lifeLostByRival = 0.0f;
    };

    float entropyOf(const std::vector<float>& probabilities)
    {
        float entropy = 0.0f;
        for (float probability : probabilities)
            if (probability > 0.0f)
                entropy -= probability * std::log(probability);
        return entropy;
    }

    CombatResult resultForLearner(const TrainingEnvironment& environment)
    {
        const CombatSimulation& simulation = environment.getSimulation();
        const size_t learnerIndex = environment.getLearnerIndex();
        const int winnerId = simulation.getWinnerId();
        if (winnerId == simulation.getPlayer(learnerIndex).getId())
            return CombatResult::Win;
        if (winnerId == simulation.getPlayer(simulation.opponentIndexOf(learnerIndex)).getId())
            return CombatResult::Loss;
        return CombatResult::Draw;   // 0: tiempo agotado o los dos muertos
    }

    float lifeLostFraction(const Personaje& player)
    {
        return 1.0f - player.getVida() / player.getVidaMax();
    }

    EpisodeOutcome playEvaluationEpisode(const PolicyWeights& policy, const TrainingSettings& settings,
        const RivalPool* rivals, unsigned episodeSeed, const WandCardOverrides& wandCards)
    {
        std::srand(episodeSeed);   // como PolicyTrainer::playEpisode: la maquina de estados y las varitas usan std::rand
        std::mt19937 random(episodeSeed);
        TrainingEnvironment environment(settings, rivals, wandCards);

        EpisodeOutcome outcome;
        std::vector<float> observation = environment.reset(random);
        bool isFinished = false;
        while (!isFinished)
        {
            const std::vector<float> tacticProbabilities = policy.computeProbabilities(observation).front();
            outcome.entropySum += entropyOf(tacticProbabilities);
            ++outcome.decisions;

            const StepResult step = environment.step({ sampleIndex(tacticProbabilities, random) });
            outcome.reward += step.reward;
            observation = step.observation;
            isFinished = step.isFinished;
        }
        outcome.result = resultForLearner(environment);
        outcome.seconds = environment.getSimulation().getTick() * CombatSimulation::SECONDS_PER_TICK;
        const CombatSimulation& simulation = environment.getSimulation();
        const size_t learnerIndex = environment.getLearnerIndex();
        outcome.lifeLostByLearner = lifeLostFraction(simulation.getPlayer(learnerIndex));
        outcome.lifeLostByRival = lifeLostFraction(simulation.getPlayer(simulation.opponentIndexOf(learnerIndex)));
        return outcome;
    }

    // En orden de episodio, para que la suma salga igual con cualquier numero de hilos
    EvaluationResult summarize(const std::vector<EpisodeOutcome>& outcomes)
    {
        EvaluationResult summary;
        summary.episodes = static_cast<int>(outcomes.size());
        double entropySum = 0.0;
        long long decisions = 0;
        for (const EpisodeOutcome& outcome : outcomes)
        {
            summary.winFraction += outcome.result == CombatResult::Win ? 1.0f : 0.0f;
            summary.lossFraction += outcome.result == CombatResult::Loss ? 1.0f : 0.0f;
            summary.drawFraction += outcome.result == CombatResult::Draw ? 1.0f : 0.0f;
            summary.meanReward += outcome.reward;
            summary.meanSeconds += outcome.seconds;
            summary.meanLifeLostByLearner += outcome.lifeLostByLearner;
            summary.meanLifeLostByRival += outcome.lifeLostByRival;

            entropySum += outcome.entropySum;
            decisions += outcome.decisions;
        }
        const float episodeCount = static_cast<float>(std::max(1, summary.episodes));
        summary.winFraction /= episodeCount;
        summary.lossFraction /= episodeCount;
        summary.drawFraction /= episodeCount;
        summary.meanReward /= episodeCount;
        summary.meanSeconds /= episodeCount;
        summary.meanEntropy = decisions > 0 ? static_cast<float>(entropySum / decisions) : 0.0f;
        summary.meanLifeLostByLearner /= episodeCount;
        summary.meanLifeLostByRival /= episodeCount;
        return summary;
    }
}

EvaluationResult evaluatePolicy(const PolicyWeights& policy, const TrainingSettings& settings,
    const RivalPool* rivals, int episodes, unsigned seed, const std::vector<WandCardOverrides>& wandCardsCycle)
{
    const WandCardOverrides wandsFromJson;
    const auto wandCardsFor = [&](int episode) -> const WandCardOverrides&
        {
            return wandCardsCycle.empty() ? wandsFromJson : wandCardsCycle[static_cast<size_t>(episode) % wandCardsCycle.size()];
        };

    std::vector<EpisodeOutcome> outcomes(episodes);
    forEachEpisodeInParallel(episodes, omp_get_max_threads(), [&](int episode)
        {
            outcomes[episode] = playEvaluationEpisode(policy, settings, rivals,
                seed + static_cast<unsigned>(episode), wandCardsFor(episode));
        });
    return summarize(outcomes);
}