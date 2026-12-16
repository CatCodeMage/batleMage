#include "TrainingLog.h"
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace
{
    // Columnas en el orden de writeLogHeader (src/IA/SelfPlayTraining.cpp)
    enum TrainingLogColumn
    {
        UPDATE, TRAINING_REWARD, WINS_VS_STATE_MACHINE, DRAWS_VS_STATE_MACHINE,
        WINS_VS_OLD_COPY, DRAWS_VS_OLD_COPY, SECONDS_VS_OLD_COPY, ENTROPY, COLUMN_COUNT
    };

    // "25,-0.46,0.16,0,,,,2.03" da 8 campos: los vacios cuentan
    std::vector<std::string> splitKeepingEmptyFields(const std::string& line, char separator)
    {
        std::vector<std::string> fields;
        std::stringstream lineStream(line);
        std::string field;
        while (std::getline(lineStream, field, separator))
            fields.push_back(field);
        return fields;
    }

    TrainingLogRow parseRow(const std::vector<std::string>& fields)
    {
        TrainingLogRow row;
        row.update = std::stoi(fields[UPDATE]);
        row.trainingReward = std::stof(fields[TRAINING_REWARD]);
        row.winsVsStateMachine = std::stof(fields[WINS_VS_STATE_MACHINE]);
        row.drawsVsStateMachine = std::stof(fields[DRAWS_VS_STATE_MACHINE]);
        const bool hasOldCopyResult = !fields[WINS_VS_OLD_COPY].empty();
        if (hasOldCopyResult)
        {
            row.winsVsOldCopy = std::stof(fields[WINS_VS_OLD_COPY]);
            row.drawsVsOldCopy = std::stof(fields[DRAWS_VS_OLD_COPY]);
        }
        row.entropy = std::stof(fields[ENTROPY]);
        return row;
    }
}

std::vector<TrainingLogRow> readTrainingLog(const std::filesystem::path& logFile)
{
    std::vector<TrainingLogRow> rows;
    std::ifstream file(logFile);
    if (!file) return rows;

    std::string line;
    std::getline(file, line);   // la cabecera
    int lineNumber = 1;
    while (std::getline(file, line))
    {
        ++lineNumber;
        const std::vector<std::string> fields = splitKeepingEmptyFields(line, ',');
        const bool isCompleteLine = fields.size() == COLUMN_COUNT;
        if (!isCompleteLine) continue;   // el entrenamiento puede estar escribiendo la ultima ahora mismo
        try
        {
            rows.push_back(parseRow(fields));
        }
        catch (const std::exception&)   // stof/stoi solo dicen "invalid argument", sin decir donde
        {
            throw std::runtime_error(logFile.string() + ":" + std::to_string(lineNumber) + ": linea no valida: " + line);
        }
    }
    return rows;
}