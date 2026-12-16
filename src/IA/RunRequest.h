#pragma once
#include <string>
#include <vector>
#include "TrainingEnvironment.h"   // TrainingSettings: duracion de los combates, decisiones y recompensas

// El bloque "training" de la web, sin nada de LibTorch: en Entrenamiento|x64 se pasa a SelfPlaySettings
struct TrainingRequest
{
    std::string outputName = "web_training";   // carpeta models/outputName/
    int updates = 1000;
    int episodesPerBatch = 64;
    double learningRate = 3e-4;
    float entropyWeight = 0.01f;
    float discount = 0.999f;                    // el del modelo bueno (selfplay_tactics_300s_g999)
    std::vector<int> hiddenLayers = { 128, 128 };
    unsigned seed = 21;
    TrainingSettings environment;               // parte de db/rl_environment.json; combatFile = el propio combate
};

// Un mago con "aiWands": true: el bloque "wandEvolution" de la web y la red con la que se prueban sus varitas
struct WandEvolutionRequest
{
    std::string playerName;      // player_1, player_2
    std::string policyFile;      // relativa, como policyFile en combat_X.json
    std::string outputFolder;    // models/outputName/playerName: una evolucion por mago
    int generations = 15;
    int populationSize = 24;
    int episodesPerWand = 96;
    unsigned seed = 9;
    TrainingSettings environment;   // db/rl_environment.json: las varitas se prueban en combat_training.json (4.9)
    bool usesNewlyTrainedPolicy = false;
};

// Lo que la app tiene que hacer antes de ensenar el combate, segun lo que lleva cada mago
struct RunRequest
{
    bool hasTrainingMage = false;                     // algun mago con "controller": "train"
    TrainingRequest training;                         // solo cuenta si hasTrainingMage
    std::vector<WandEvolutionRequest> wandEvolutions; // una por mago con "aiWands": true

    bool hasWorkBeforeCombat() const { return hasTrainingMage || !wandEvolutions.empty(); }
};

// combatFile relativo, como TrainingSettings::combatFile (por ejemplo "db/combat_1.json").
// Lo que falte toma el valor por defecto; lo que este fuera de rango da un error con el campo y el fichero.
// metadata.mode ya no se lee: un JSON viejo que lo tenga sigue cargando
RunRequest readRunRequest(const std::string& combatFile);