#pragma once
// Solo se compila en Entrenamiento|x64: usa PolicyTrainer (LibTorch) y OpenMP
#include <filesystem>
#include <vector>
#include "PolicyTrainer.h"
#include <atomic>
#include "RunRequest.h"

// Ganar este porcentaje a la maquina de estados desbloquea la fase 2 (contra la reserva de rivales)
constexpr float WIN_RATE_TO_UNLOCK_SELF_PLAY = 0.90f;

struct SelfPlaySettings
{
    int updates = 1000;
    int snapshotEvery = 50;          // cada cuantas actualizaciones se guarda una copia para la reserva
    int evaluateEvery = 25;
    int evaluationEpisodes = 200;    // contra cada rival: la maquina de estados y la copia vieja
    int referenceAge = 200;          // la copia vieja tiene al menos esta antiguedad (criterio del 4.7: ganarle > 55 %)
    size_t maxCopies = 20;
    unsigned seed = 21;
    std::vector<int> hiddenLayers = { 128, 128 };   // como db/rl_network.json
    TrainerSettings trainer;                         // discount, entropia, tasa de aprendizaje...
    std::filesystem::path outputFolder;              // current.bin, snapshot_XXXX.bin y training_log.csv
};

// 4.7d: entrena contra la reserva de rivales y evalua cada evaluateEvery actualizaciones
void trainBySelfPlay(const SelfPlaySettings& settings, const std::filesystem::path& environmentFile);

// El bloque "training" de la web pasado a los ajustes del entrenamiento; la salida va a models/<outputName>/
SelfPlaySettings selfPlaySettingsFor(const TrainingRequest& request);

// 4.7d: entrena contra la reserva de rivales y evalua cada evaluateEvery actualizaciones.
// Si stopRequested pasa a true, para antes de la siguiente actualizacion: current.bin ya tiene los pesos de la ultima.
// Devuelve cuantas actualizaciones ha hecho
int trainBySelfPlay(const SelfPlaySettings& settings, const TrainingSettings& environmentSettings,
    const std::atomic<bool>& stopRequested);