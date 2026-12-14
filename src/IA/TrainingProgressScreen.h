#pragma once
#include "global.h"
#include <atomic>
#include <filesystem>
#include <string>

// Pantallas que se ensenan mientras trabaja otro hilo. Solo comparten con el los atomic.
// Vuelven cuando el trabajo acaba o se cierra la ventana (y entonces piden parar)
void showTrainingProgress(GLFWwindow* window, const std::filesystem::path& trainingLogFile, int totalUpdates,
    std::atomic<bool>& stopRequested, const std::atomic<bool>& isTrainingFinished);

void showWandEvolutionProgress(GLFWwindow* window, const std::string& playerName, int totalGenerations,
    const std::atomic<int>& generationsDone, std::atomic<bool>& stopRequested, const std::atomic<bool>& isEvolutionFinished);