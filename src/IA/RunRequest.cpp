#include "RunRequest.h"
#include "Paths.h"
#include <cctype>
#include <fstream>
#include <stdexcept>
#include <nlohmann/json.hpp>

namespace
{
    using json = nlohmann::json;

    constexpr const char* DEFAULT_ENVIRONMENT_FILE = "db/rl_environment.json";   // el del modelo bueno
    constexpr int UPDATES_PER_EVALUATION = 25;    // SelfPlaySettings::evaluateEvery: la barra avanza a saltos de 25
    constexpr const char* ONE_VS_ONE = "1v1";     // el entorno de entrenamiento solo sabe de dos magos
    constexpr size_t MAX_HIDDEN_LAYERS = 3;
    constexpr int MIN_NEURONS_PER_LAYER = 32;
    constexpr int MAX_NEURONS_PER_LAYER = 256;
    constexpr const char* TRAINED_HERE_CONTROLLER = "train";
    constexpr const char* STATE_MACHINE_CONTROLLER = "fsm";
    constexpr const char* DEFAULT_WAND_POLICY_FILE = "models/battle_mage_rl.bin";   // para los magos "fsm"
    constexpr const char* DEFAULT_WANDS_OUTPUT_NAME = "web_wands";

    bool isTrainedHere(const json& player)
    {
        return player.value("controller", std::string()) == TRAINED_HERE_CONTROLLER;
    }

    bool anyMageIsTrainedHere(const json& combat)
    {
        const json players = combat.value("players", json::object());
        for (const auto& namedPlayer : players.items())
            if (isTrainedHere(namedPlayer.value())) return true;
        return false;
    }

    // Los rangos son los del documento de la web ("Que tiene que guardar la web en los JSON")
    template <typename Number>
    Number readNumberInRange(const json& block, const char* field, Number defaultValue,
        Number minimum, Number maximum, const std::string& whereInFile)
    {
        if (!block.contains(field)) return defaultValue;
        const std::string whereField = whereInFile + "." + field;
        if (!block.at(field).is_number())
            throw std::runtime_error(whereField + ": tiene que ser un numero, no " + block.at(field).dump());
        const Number value = block.at(field).get<Number>();
        const bool isInRange = value >= minimum && value <= maximum;
        if (!isInRange)
            throw std::runtime_error(whereField + " = " + std::to_string(value)
                + ": tiene que estar entre " + std::to_string(minimum) + " y " + std::to_string(maximum));
        return value;
    }

    bool isValidFolderName(const std::string& name)
    {
        if (name.empty()) return false;
        for (const char character : name)
        {
            const bool isAllowed = std::isalnum(static_cast<unsigned char>(character)) || character == '_';
            if (!isAllowed) return false;
        }
        return true;
    }

    std::vector<int> readHiddenLayers(const json& training, const std::vector<int>& defaultLayers, const std::string& whereInFile)
    {
        if (!training.contains("hiddenLayers")) return defaultLayers;
        const std::string whereLayers = whereInFile + ".hiddenLayers";
        const std::vector<int> layers = training.at("hiddenLayers").get<std::vector<int>>();
        if (layers.empty() || layers.size() > MAX_HIDDEN_LAYERS)
            throw std::runtime_error(whereLayers + ": tiene que tener de 1 a " + std::to_string(MAX_HIDDEN_LAYERS)
                + " capas y tiene " + std::to_string(layers.size()));
        for (const int neurons : layers)
            if (neurons < MIN_NEURONS_PER_LAYER || neurons > MAX_NEURONS_PER_LAYER)
                throw std::runtime_error(whereLayers + ": cada capa tiene que tener de " + std::to_string(MIN_NEURONS_PER_LAYER)
                    + " a " + std::to_string(MAX_NEURONS_PER_LAYER) + " neuronas, no " + std::to_string(neurons));
        return layers;
    }

    RewardWeights readRewards(const json& training, const RewardWeights& defaults, const std::string& whereInFile)
    {
        if (!training.contains("rewards")) return defaults;
        const json& rewards = training.at("rewards");
        const std::string whereRewards = whereInFile + ".rewards";
        RewardWeights weights;
        weights.damageDealt = readNumberInRange(rewards, "damageDealt", defaults.damageDealt, 0.0f, 5.0f, whereRewards);
        weights.damageReceived = readNumberInRange(rewards, "damageReceived", defaults.damageReceived, 0.0f, 5.0f, whereRewards);
        weights.win = readNumberInRange(rewards, "win", defaults.win, 0.0f, 5.0f, whereRewards);
        weights.loss = readNumberInRange(rewards, "loss", defaults.loss, 0.0f, 5.0f, whereRewards);
        weights.timePenaltyPerSecond = readNumberInRange(rewards, "timePenaltyPerSecond", defaults.timePenaltyPerSecond, 0.0f, 0.01f, whereRewards);
        return weights;
    }

    TrainingRequest readTrainingRequest(const json& training, const std::string& combatFile, const std::string& whereInFile)
    {
        TrainingRequest request;
        request.environment = readTrainingSettings(dataPath(DEFAULT_ENVIRONMENT_FILE));
        request.environment.combatFile = combatFile;   // se entrena en el combate que ha montado el usuario

        request.outputName = training.value("outputName", request.outputName);
        if (!isValidFolderName(request.outputName))
            throw std::runtime_error(whereInFile + ".outputName = \"" + request.outputName + "\": solo letras, numeros y _");

        request.updates = readNumberInRange(training, "updates", request.updates, UPDATES_PER_EVALUATION, 5000, whereInFile);
        if (request.updates % UPDATES_PER_EVALUATION != 0)
            throw std::runtime_error(whereInFile + ".updates = " + std::to_string(request.updates)
                + ": tiene que ser multiplo de " + std::to_string(UPDATES_PER_EVALUATION));
        request.episodesPerBatch = readNumberInRange(training, "episodesPerBatch", request.episodesPerBatch, 16, 256, whereInFile);
        request.learningRate = readNumberInRange(training, "learningRate", request.learningRate, 1e-5, 1e-3, whereInFile);
        request.entropyWeight = readNumberInRange(training, "entropyWeight", request.entropyWeight, 0.0f, 0.1f, whereInFile);
        request.discount = readNumberInRange(training, "discount", request.discount, 0.9f, 0.999f, whereInFile);
        request.hiddenLayers = readHiddenLayers(training, request.hiddenLayers, whereInFile);
        request.seed = training.value("seed", request.seed);

        TrainingSettings& environment = request.environment;
        environment.episodeSeconds = readNumberInRange(training, "episodeSeconds", environment.episodeSeconds, 60, 600, whereInFile);
        environment.decisionIntervalSeconds = readNumberInRange(training, "decisionIntervalSeconds",
            environment.decisionIntervalSeconds, 0.1f, 1.0f, whereInFile);
        environment.rewards = readRewards(training, environment.rewards, whereInFile);
        return request;
    }

    // La red con la que se prueban las varitas: la recien entrenada si es "train", la del bloque si es "fsm", la suya si es "rl"
    std::string policyFileToTestWands(const json& player, const std::string& stateMachinePolicyFile,
        const TrainingRequest& training, const std::string& wherePlayer)
    {
        if (isTrainedHere(player))
            return "models/" + training.outputName + "/current.bin";
        const std::string controllerName = player.value("controller", std::string(STATE_MACHINE_CONTROLLER));
        if (controllerName == STATE_MACHINE_CONTROLLER)
            return stateMachinePolicyFile;
        if (!player.contains("policyFile"))
            throw std::runtime_error(wherePlayer + ": con \"controller\": \"rl\" hace falta \"policyFile\"");
        return player.at("policyFile").get<std::string>();
    }

    // Los campos del bloque, iguales para todos los magos con aiWands
    WandEvolutionRequest readSharedWandEvolutionSettings(const json& wandEvolution, const std::string& whereInFile)
    {
        WandEvolutionRequest settings;
        settings.generations = readNumberInRange(wandEvolution, "generations", settings.generations, 1, 50, whereInFile);
        settings.populationSize = readNumberInRange(wandEvolution, "populationSize", settings.populationSize, 8, 64, whereInFile);
        settings.episodesPerWand = readNumberInRange(wandEvolution, "episodesPerWand", settings.episodesPerWand, 16, 256, whereInFile);
        settings.seed = wandEvolution.value("seed", settings.seed);
        settings.environment = readTrainingSettings(dataPath(DEFAULT_ENVIRONMENT_FILE));
        return settings;
    }

    std::vector<WandEvolutionRequest> readWandEvolutionRequests(const json& combat, const TrainingRequest& training,
        const std::string& whereInFile)
    {
        const json wandEvolution = combat.value("wandEvolution", json::object());
        const std::string whereBlock = whereInFile + "wandEvolution";
        const std::string outputName = wandEvolution.value("outputName", std::string(DEFAULT_WANDS_OUTPUT_NAME));
        if (!isValidFolderName(outputName))
            throw std::runtime_error(whereBlock + ".outputName = \"" + outputName + "\": solo letras, numeros y _");
        const std::string stateMachinePolicyFile = wandEvolution.value("policyFile", std::string(DEFAULT_WAND_POLICY_FILE));
        const WandEvolutionRequest sharedSettings = readSharedWandEvolutionSettings(wandEvolution, whereBlock);

        std::vector<WandEvolutionRequest> requests;
        const json players = combat.value("players", json::object());
        for (const auto& namedPlayer : players.items())
        {
            const json& player = namedPlayer.value();
            if (!player.value("aiWands", false)) continue;

            WandEvolutionRequest request = sharedSettings;
            request.playerName = namedPlayer.key();
            request.usesNewlyTrainedPolicy = isTrainedHere(player);
            request.policyFile = policyFileToTestWands(player, stateMachinePolicyFile, training, whereInFile + request.playerName);
            request.outputFolder = "models/" + outputName + "/" + request.playerName;
            if (isTrainedHere(player))   // la red nueva decide al ritmo con el que se entreno
                request.environment.decisionIntervalSeconds = training.environment.decisionIntervalSeconds;
            requests.push_back(request);
        }
        return requests;
    }
}

RunRequest readRunRequest(const std::string& combatFile)
{
    const std::filesystem::path combatPath = dataPath(combatFile);
    std::ifstream file(combatPath);
    if (!file) throw std::runtime_error("no se puede abrir " + combatPath.string());
    const json combat = json::parse(file);
    const std::string whereInFile = combatPath.string() + ": ";

    RunRequest request;
    request.hasTrainingMage = anyMageIsTrainedHere(combat);
    if (request.hasTrainingMage)
        request.training = readTrainingRequest(combat.value("training", json::object()), combatFile, whereInFile + "training");
    request.wandEvolutions = readWandEvolutionRequests(combat, request.training, whereInFile);
    if (!request.hasWorkBeforeCombat()) return request;

    const json metadata = combat.value("metadata", json::object());
    const std::string combatType = metadata.value("combatType", std::string());
    if (combatType != ONE_VS_ONE)
        throw std::runtime_error(whereInFile + "entrenar (\"train\") o generar varitas (\"aiWands\") solo funciona con combatType \"1v1\", no \""
            + combatType + "\"");
    return request;
}