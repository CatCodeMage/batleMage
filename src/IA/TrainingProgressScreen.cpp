#include "TrainingProgressScreen.h"
#include "UserInterface.h"
#include "IA/TrainingLog.h"
#include <imgui.h>
#include <string>
#include <vector>
#include "IA/SelfPlayTraining.h"
#include <algorithm>

namespace
{
    // El entrenamiento escribe una linea cada 25 actualizaciones (decenas de segundos): releer mas a menudo no aporta
    constexpr double SECONDS_BETWEEN_LOG_READS = 2.0;

    // La fuente por defecto de ImGui (13 px) no se lee de lejos; 1.93 escala la fuente sin que se vea borrosa
    constexpr float PROGRESS_FONT_SIZE = 50.0f;
    const ImVec2 PROGRESS_WINDOW_SIZE(900.0f, 320.0f);

    void beginProgressWindow(const char* title)
    {
        const ImGuiViewport* viewport = ImGui::GetMainViewport();

        ImGui::PushFont(nullptr, PROGRESS_FONT_SIZE);

        ImGui::SetNextWindowPos(viewport->WorkPos);
        ImGui::SetNextWindowSize(viewport->WorkSize);
        ImGui::SetNextWindowViewport(viewport->ID);

        const ImGuiWindowFlags flags =
            ImGuiWindowFlags_NoDocking |
            ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoCollapse |
            ImGuiWindowFlags_NoSavedSettings;

        ImGui::Begin(title, nullptr, flags);
    }

    void endProgressWindow()
    {
        ImGui::End();
        ImGui::PopFont();
    }

    // El texto dentro de la barra se lee mal: la barra ocupa lo que queda y la cuenta va a su derecha
    void drawProgressBarWithCount(float fractionDone, const std::string& countText)
    {
        const float countWidth = ImGui::CalcTextSize(countText.c_str()).x + ImGui::GetStyle().ItemSpacing.x;
        ImGui::ProgressBar(fractionDone, ImVec2(-countWidth, 0.0f), "");
        ImGui::SameLine();
        ImGui::Text("%s", countText.c_str());
    }

    // Misma regla que trainBySelfPlay: desde la evaluacion que llega al 90 %, entrena contra la reserva
    bool hasUnlockedSelfPlay(const std::vector<TrainingLogRow>& rows)
    {
        return std::ranges::any_of(rows, [](const TrainingLogRow& row)
            { return row.winsVsStateMachine >= WIN_RATE_TO_UNLOCK_SELF_PLAY; });
    }

    void drawCurrentRivals(bool isSelfPlayUnlocked)
    {
        if (isSelfPlayUnlocked)
            ImGui::Text("Entrenando contra: ella misma 50 %%, copias viejas 30 %%, maquina de estados 20 %%");
        else
            ImGui::Text("Entrenando contra: la maquina de estados (hasta ganarle el 90 %%)");
    }

    void drawWinsAndDraws(const char* rivalName, float winFraction, float drawFraction)
    {
        ImGui::Text("%s: gana %.0f %%, empata %.0f %%", rivalName, 100.0f * winFraction, 100.0f * drawFraction);
    }

    void drawTrainingSection(const std::vector<TrainingLogRow>& rows)
    {
        ImGui::SeparatorText("Entreno");
        drawCurrentRivals(hasUnlockedSelfPlay(rows));
        ImGui::Text("Recompensa media en el entreno: %.2f", rows.back().trainingReward);
    }

    void drawValidationSection(const TrainingLogRow& lastRow)
    {
        ImGui::SeparatorText("Validacion");
        drawWinsAndDraws("Contra la maquina de estados", lastRow.winsVsStateMachine, lastRow.drawsVsStateMachine);
        if (lastRow.winsVsOldCopy)
            drawWinsAndDraws("Contra una copia vieja suya", *lastRow.winsVsOldCopy, *lastRow.drawsVsOldCopy);
        ImGui::Text("Entropia (lo que aun explora): %.2f", lastRow.entropy);
    }

    void drawStopButton(std::atomic<bool>& stopRequested, const char* stoppingText)
    {
        if (stopRequested)
            ImGui::Text("%s", stoppingText);
        else if (ImGui::Button("Parar"))
            stopRequested = true;
    }

    void drawProgressPanel(const std::vector<TrainingLogRow>& rows, int totalUpdates, std::atomic<bool>& stopRequested)
    {
        const int updatesDone = rows.empty() ? 0 : rows.back().update;
        const float fractionDone = static_cast<float>(updatesDone) / static_cast<float>(totalUpdates);
        const std::string progressText = std::to_string(updatesDone) + " / " + std::to_string(totalUpdates) + " actualizaciones";

        beginProgressWindow("Entrenamiento");
        drawProgressBarWithCount(fractionDone, progressText);
        if (rows.empty())
            ImGui::Text("Esperando la primera evaluacion (cada 25 actualizaciones)...");
        else {
            drawTrainingSection(rows);
            drawValidationSection(rows.back());
        }
        drawStopButton(stopRequested, "Parando: acaba la actualizacion en curso y guarda la red...");
        endProgressWindow();
    }

    void drawWandEvolutionPanel(const std::string& playerName, int generationsDone, int totalGenerations,
        std::atomic<bool>& stopRequested)
    {
        const float fractionDone = static_cast<float>(generationsDone) / static_cast<float>(totalGenerations);
        const std::string progressText = std::to_string(generationsDone) + " / " + std::to_string(totalGenerations) + " generaciones";

        beginProgressWindow("Generar varitas con IA");
        ImGui::Text("Mago: %s", playerName.c_str());
        drawProgressBarWithCount(fractionDone, progressText);
        drawStopButton(stopRequested, "Parando: acaba la generacion en curso y se queda con las 4 mejores varitas...");
        endProgressWindow();
    }

    // Dibuja con drawPanel hasta que el otro hilo acaba o se cierra la ventana (y entonces pide parar)
    template <typename DrawPanel>
    void runProgressScreen(GLFWwindow* window, std::atomic<bool>& stopRequested, const std::atomic<bool>& isWorkFinished,
        DrawPanel drawPanel)
    {
        UserInterface progressInterface;   // propia: la app normal crea la suya despues
        progressInterface.init(window);
        while (!isWorkFinished && !glfwWindowShouldClose(window))
        {
            glfwPollEvents();
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            progressInterface.beginFrame(true);
            drawPanel();
            progressInterface.endFrame();
            glfwSwapBuffers(window);
        }

        if (glfwWindowShouldClose(window))
            stopRequested = true;   // cerrar la ventana tambien para el trabajo: si no, el hilo seguiria solo
        progressInterface.destroy();
    }
}

void showTrainingProgress(GLFWwindow* window, const std::filesystem::path& trainingLogFile, int totalUpdates,
    std::atomic<bool>& stopRequested, const std::atomic<bool>& isTrainingFinished)
{
    std::vector<TrainingLogRow> rows;
    double lastReadSeconds = -SECONDS_BETWEEN_LOG_READS;   // asi lee ya en el primer frame
    runProgressScreen(window, stopRequested, isTrainingFinished, [&]()
        {
            const bool isTimeToReadLog = glfwGetTime() - lastReadSeconds >= SECONDS_BETWEEN_LOG_READS;
            if (isTimeToReadLog)
            {
                rows = readTrainingLog(trainingLogFile);
                lastReadSeconds = glfwGetTime();
            }
            drawProgressPanel(rows, totalUpdates, stopRequested);
        });
}

void showWandEvolutionProgress(GLFWwindow* window, const std::string& playerName, int totalGenerations,
    const std::atomic<int>& generationsDone, std::atomic<bool>& stopRequested, const std::atomic<bool>& isEvolutionFinished)
{
    runProgressScreen(window, stopRequested, isEvolutionFinished, [&]()
        {
            drawWandEvolutionPanel(playerName, generationsDone, totalGenerations, stopRequested);
        });
}