#include "SelfPlayTraining.h"
#include "PolicyEvaluator.h"
#include "PolicyTrainer.h"
#include "RivalPool.h"
#include "TrainingEnvironment.h"
#include <format>
#include <fstream>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include "Paths.h"
#include "IA/SelfPlayTraining.h"
#include <algorithm>

namespace
{
    // La misma en todas las evaluaciones, para que una medicion se pueda comparar con la anterior
    constexpr unsigned EVALUATION_SEED = 1000003;

    using PolicyPointer = std::shared_ptr<const PolicyWeights>;

    // En disco se quedan todas: para ver un replay contra una version vieja o usarla en el juego (4.8)
    void saveSnapshotFile(const std::filesystem::path& currentWeights, const std::filesystem::path& outputFolder, int update)
    {
        const std::filesystem::path snapshotFile = outputFolder / std::format("snapshot_{:04}.bin", update);
        std::filesystem::copy_file(currentWeights, snapshotFile, std::filesystem::copy_options::overwrite_existing);
    }

    // La copia mas reciente con al menos referenceAge actualizaciones; nula mientras no haya ninguna
    PolicyPointer oldCopyFor(int update, const std::vector<PolicyPointer>& snapshots, const SelfPlaySettings& settings)
    {
        const int newestAllowedUpdate = update - settings.referenceAge;
        if (newestAllowedUpdate < settings.snapshotEvery)
            return nullptr;
        const int snapshotsTakenByThen = newestAllowedUpdate / settings.snapshotEvery;
        return snapshots[snapshotsTakenByThen - 1];   // la copia k se guardo en la actualizacion k * snapshotEvery
    }

    EvaluationResult evaluateAgainstCopy(const PolicyWeights& policy, const TrainingSettings& environmentSettings,
        const PolicyPointer& copy, int episodes)
    {
        RivalPool onlyThisCopy(RivalMix{ 1.0f, 0.0f }, 0);
        onlyThisCopy.setCurrentPolicy(copy);
        return evaluatePolicy(policy, environmentSettings, &onlyThisCopy, episodes, EVALUATION_SEED);
    }

    void writeLogHeader(std::ofstream& log)
    {
        log << "update,trainingReward,winsVsStateMachine,drawsVsStateMachine,winsVsOldCopy,drawsVsOldCopy,secondsVsOldCopy,entropy\n";
    }

    void writeLogLine(std::ofstream& log, int update, float trainingReward,
        const EvaluationResult& vsStateMachine, const std::optional<EvaluationResult>& vsOldCopy)
    {
        log << update << ',' << trainingReward << ',' << vsStateMachine.winFraction << ',' << vsStateMachine.drawFraction << ',';
        if (vsOldCopy)
            log << vsOldCopy->winFraction << ',' << vsOldCopy->drawFraction << ',' << vsOldCopy->meanSeconds;
        else
            log << ",,";   // las primeras 250 actualizaciones todavia no hay copia vieja
        log << ',' << vsStateMachine.meanEntropy << '\n';
        log.flush();   // asi se puede abrir mientras entrena
    }

    void printProgress(int update, float trainingReward,
        const EvaluationResult& vsStateMachine, const std::optional<EvaluationResult>& vsOldCopy)
    {
        std::cout << "[4.7d] " << update << ": recompensa " << trainingReward
            << " | maquina de estados: gana " << 100.0f * vsStateMachine.winFraction
            << " %, empata " << 100.0f * vsStateMachine.drawFraction << " %";
        if (vsOldCopy)
            std::cout << " | copia vieja: gana " << 100.0f * vsOldCopy->winFraction
            << " %, empata " << 100.0f * vsOldCopy->drawFraction << " %";
        std::cout << " | entropia " << vsStateMachine.meanEntropy << '\n';
    }
}

SelfPlaySettings selfPlaySettingsFor(const TrainingRequest& request)
{
    SelfPlaySettings settings;
    settings.updates = request.updates;
    settings.seed = request.seed;
    settings.hiddenLayers = request.hiddenLayers;
    settings.trainer.episodesPerBatch = request.episodesPerBatch;
    settings.trainer.learningRate = request.learningRate;
    settings.trainer.entropyWeight = request.entropyWeight;
    settings.trainer.discount = request.discount;
    settings.outputFolder = dataPath("models/" + request.outputName);
    return settings;
}

int trainBySelfPlay(const SelfPlaySettings& settings,
    const TrainingSettings& environmentSettings,
    const std::atomic<bool>& stopRequested)
{
    std::filesystem::create_directories(settings.outputFolder);
    writePolicyInfo(settings.outputFolder, environmentSettings);

    const std::filesystem::path currentWeights =
        settings.outputFolder / "current.bin";

    const std::filesystem::path logFile =
        settings.outputFolder / "training_log.csv";

    // Fase 1: superar el 90% contra la maquina de estados.
    // Fase 2: entrenar contra la reserva de rivales.
    bool hasUnlockedSelfPlay = false;

    RivalPool rivals(RivalMix{}, settings.maxCopies);

    auto createEnvironment = [&]()
        {
            const RivalPool* activeRivals =
                hasUnlockedSelfPlay ? &rivals : nullptr;

            return std::make_unique<TrainingEnvironment>(
                environmentSettings, activeRivals);
        };

    PolicyTrainer trainer(
        createEnvironment,
        settings.hiddenLayers,
        settings.trainer,
        currentWeights);

    rivals.setCurrentPolicy(trainer.getPlayingPolicy());

    std::ofstream log(logFile);

    if (!log)
        throw std::runtime_error(
            "no se puede escribir " + logFile.string());

    writeLogHeader(log);

    std::vector<PolicyPointer> snapshots;
    std::mt19937 random(settings.seed);

    float rewardSinceLastEvaluation = 0.0f;
    int updatesDone = 0;

    std::cout << "[IA] Fase 1: entrenamiento exclusivo "
        << "contra la maquina de estados.\n";

    for (int update = 1; update <= settings.updates; ++update)
    {
        if (stopRequested)
            break;

        // Entrenamiento con los rivales de la fase actual.
        rewardSinceLastEvaluation += trainer.trainOneBatch(random);

        rivals.setCurrentPolicy(trainer.getPlayingPolicy());

        // Guardamos copias durante ambas fases.
        if (update % settings.snapshotEvery == 0)
        {
            saveSnapshotFile(
                currentWeights, settings.outputFolder, update);

            snapshots.push_back(trainer.getPlayingPolicy());
            rivals.addCopy(snapshots.back());
        }

        // La evaluacion se mantiene igual en ambas fases.
        if (update % settings.evaluateEvery == 0)
        {
            const PolicyWeights& policy =
                *trainer.getPlayingPolicy();

            const float trainingReward =
                rewardSinceLastEvaluation / settings.evaluateEvery;

            // Evaluar siempre contra la maquina de estados.
            const EvaluationResult vsStateMachine =
                evaluatePolicy(
                    policy,
                    environmentSettings,
                    nullptr,
                    settings.evaluationEpisodes,
                    EVALUATION_SEED);

            // Evaluar contra una copia anterior cuando exista.
            std::optional<EvaluationResult> vsOldCopy;

            if (const PolicyPointer oldCopy =
                oldCopyFor(update, snapshots, settings))
            {
                vsOldCopy = evaluateAgainstCopy(
                    policy,
                    environmentSettings,
                    oldCopy,
                    settings.evaluationEpisodes);
            }

            writeLogLine(
                log, update, trainingReward,
                vsStateMachine, vsOldCopy);

            printProgress(
                update, trainingReward,
                vsStateMachine, vsOldCopy);

            // Desbloquear el autoentrenamiento una sola vez.
            if (!hasUnlockedSelfPlay &&
                vsStateMachine.winFraction >= WIN_RATE_TO_UNLOCK_SELF_PLAY)
            {
                hasUnlockedSelfPlay = true;

                std::cout << "[IA] Fase 2 desbloqueada en la "
                    << "actualizacion " << update
                    << " con un "
                    << vsStateMachine.winFraction * 100.0f
                    << "% de victorias.\n";
            }

            rewardSinceLastEvaluation = 0.0f;
        }

        updatesDone = update;
    }

    return updatesDone;
}