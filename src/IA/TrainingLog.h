#pragma once
#include <filesystem>
#include <optional>
#include <vector>

// Una linea de training_log.csv: lo que escribe trainBySelfPlay cada evaluateEvery actualizaciones
struct TrainingLogRow
{
    int update = 0;
    float trainingReward = 0.0f;
    float winsVsStateMachine = 0.0f;
    float drawsVsStateMachine = 0.0f;
    std::optional<float> winsVsOldCopy;   // vacio hasta que hay una copia vieja contra la que medir
    float entropy = 0.0f;
    std::optional<float> drawsVsOldCopy;   // vacio a la vez que winsVsOldCopy
};

// Sin fichero devuelve una lista vacia: el panel puede abrirse antes de que el entrenamiento escriba nada
std::vector<TrainingLogRow> readTrainingLog(const std::filesystem::path& logFile);