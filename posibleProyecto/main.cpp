#include "global.h"
#include "shaders.h"
#include "systemInfo.h"
#include "camera.h"
#include "MeshLibrary.h"
#include "Input.h"
#include "Renderer.h"
#include "Transform.h"
#include "Entidad.h"
#include "drawObjects.h"
#include "Paths.h"
#include "ShadowSystem.h"
#include "AssetLoadData.h"
#include "MapData.h"
#include "jsonManager.h"
#include "simulationData.h"
#include "CombatSimulation.h"
#include "PruebaHechizos.h"
#include <algorithm>
#include <string_view>
#include <cstdlib>
#include <ctime>
#include "IA/TrainingProgressScreen.h"
#include <atomic>


#ifdef BATTLEMAGE_TRAINING
#include "IA/SelfPlayTraining.h"
#include "IA/PolicyEvaluator.h"
#include "IA/TrainingEnvironment.h"
#include "IA/GoToPointEnvironment.h"
#include "IA/TorchPolicy.h"  // solo en Entrenamiento|x64: LibTorch no tiene version Debug para Windows
#include "IA/PolicyTrainer.h"
#include <omp.h>
#include "IA/WandEvolution.h"
#include <omp.h>
#include <thread>
#include <exception>
#endif

#include "IA/TrainingLog.h"
#include "IA/RunRequest.h"
#include <tinyfiledialogs.h>

int trainModelShowingProgress(GLFWwindow* window, const TrainingRequest& request);

void prepareAndRecordCombat(GLFWwindow* window, const RunRequest& request);

// el que escribe la web: que hacer y con que magos
constexpr const char* COMBAT_FILE = "db/run_request_test.json";            
// donde se graba el combate para que los graficos lo reproduzcan
constexpr const char* REPLAY_FILE = "db/combate_generado.json";    

// Simula el combate entero sin graficos y lo deja grabado para que los graficos lo reproduzcan
template <typename Simulation>
void recordCombat(Simulation& simulation) {
    simulation.setup(dataPath(COMBAT_FILE));
    while (!simulation.isFinished()) {
        simulation.step();
    }
    simulation.printResult();
    simulation.recordEnding();
    simulation.writeReplay(dataPath(REPLAY_FILE));
}

// Sin consola (configuracion Final), un error solo se ve en una ventana.
// tinyfd_messageBox no acepta comillas: las quita antes de ensenarlo
void reportError(const std::string& message)
{
    std::cerr << "[Battle Mage] " << message << '\n';
    std::string messageWithoutQuotes = message;
    std::erase_if(messageWithoutQuotes, [](char character) { return character == '"' || character == '\'' || character == '`'; });
    tinyfd_messageBox("Battle Mage", messageWithoutQuotes.c_str(), "ok", "error", 1);
}

template <typename Simulation>
void simulateCombatToReplay() {
    Simulation simulation;
    recordCombat(simulation);
}

// Antes de abrir la ventana: si hay trabajo previo y esta configuracion no puede, avisa en vez de ensenar el combate viejo
void checkWorkBeforeCombatIsAvailable([[maybe_unused]] const RunRequest& request)
{
#ifndef BATTLEMAGE_TRAINING
    if (request.hasWorkBeforeCombat())
        throw std::runtime_error(std::string(COMBAT_FILE) + ": entrenar (\"controller\": \"train\") o generar varitas "
            "(\"aiWands\": true) necesita LibTorch: solo funciona en la configuracion Entrenamiento");
#endif
}

int shouldContinue(GLFWwindow* window) {
    return glfwWindowShouldClose(window) == 0;
}

void updateFrame(GLFWwindow* window) {
    glfwSwapBuffers(window);
    glfwPollEvents();
} 

constexpr float MAX_SECONDS_PER_SCREEN_FRAME = 0.25f;

void buclePrincipaLTiempoReal(GLFWwindow* window, SystemInfo& sysInfo) {
    simulationData simData;
    simData.init(window);

    // Parte temporar, cuando leamos el JSON de luces deberia hacerse en el init de simData

    const float secondsPerCombatFrame = 1.0f / simData.framesInfo.ticksPerSecond;
    float unplayedSeconds = 0.0f;   // tiempo real que aun no se ha convertido en frames del combate
    bool combatEnded = false;

    while (shouldContinue(window)) {

        if (!simData.framesInfo.isPaused)
            unplayedSeconds += (std::min)(sysInfo.getDeltaTime(), MAX_SECONDS_PER_SCREEN_FRAME);

        while (unplayedSeconds >= secondsPerCombatFrame) {
            simData.framesInfo.frame++;
            unplayedSeconds -= secondsPerCombatFrame;
        }
        if (simData.framesInfo.frame >= simData.framesInfo.combat.size()) {
            simData.framesInfo.frame = 0;
            combatEnded = true;
        }

        simData.procesMainBodyLoopRealTime(window, sysInfo);
    }
}

int guranteWindowCreated(GLFWwindow* window) {
    if (!window) {
        std::cerr << "No se pudo crear la ventana\n";
        glfwTerminate();
        return -1;
    }

    glfwMakeContextCurrent(window);

    glfwSwapInterval(1);   // una imagen por refresco del monitor: no satura la GPU y la grabacion no pierde imagenes

    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK) {
        std::cerr << "No se pudo inicializar GLEW\n";
        return -1;
    }

    std::cout << "OpenGL: " << glGetString(GL_VERSION) << "\n";
    return 0;
}

GLFWwindow* createWindow() {
    GLFWwindow* window = nullptr;

    if (!glfwInit()) {
        std::cerr << "No se pudo inicializar GLFW\n";
    }
    else {
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
        glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

        GLFWmonitor* monitor = glfwGetPrimaryMonitor();
        const GLFWvidmode* mode = glfwGetVideoMode(monitor);

        glfwWindowHint(GLFW_RED_BITS, mode->redBits);
        glfwWindowHint(GLFW_GREEN_BITS, mode->greenBits);
        glfwWindowHint(GLFW_BLUE_BITS, mode->blueBits);
        glfwWindowHint(GLFW_REFRESH_RATE, mode->refreshRate);
        // ventana normal con su X ocupando la pantalla; sin pantalla completa exclusiva, la grabacion no tiene pantallazos negros
        glfwWindowHint(GLFW_MAXIMIZED, GLFW_TRUE);
        window = glfwCreateWindow(mode->width, mode->height, "Battle Mage", nullptr, nullptr);
        if (window != nullptr) glfwSetWindowPos(window, 0, 0);
    }

    return window;
}

int createSimulation(const RunRequest& request) {
    GLFWwindow* window = createWindow();

    SystemInfo sysInfo; // Se tiene que hacer despues de createWindow, respetar orden

    if (window == nullptr)
        return -1;

    sysInfo.getCurrentState(window);

    if (guranteWindowCreated(window) != 0) {
        glfwTerminate();
        return -1;
    }

    glViewport(0, 0, sysInfo.getWidht(), sysInfo.getHeight());

    try {
#ifdef BATTLEMAGE_TRAINING
        if (request.hasWorkBeforeCombat())
            prepareAndRecordCombat(window, request);
#endif
        buclePrincipaLTiempoReal(window, sysInfo);
    }
    catch (const std::exception& ex) {
        reportError(ex.what());
        glfwTerminate();
        return -1;
    }

    glfwTerminate();

    return 0;
}

#ifdef BATTLEMAGE_TRAINING
// Si OpenMP coge todos los threads, la ventana deja de responder mientras entrena.
// Se llama desde el hilo de entrenamiento: vale para el lote y para las evaluaciones, que usan omp_get_max_threads()
void leaveOneCoreForTheWindow()
{
    const int trainingThreads = (std::max)(1, omp_get_num_procs() - 1);
    omp_set_num_threads(trainingThreads);
}

// Entrena en un hilo aparte mientras la ventana ensena el progreso. Devuelve las actualizaciones hechas
int trainModelShowingProgress(GLFWwindow* window, const TrainingRequest& request)
{
    const SelfPlaySettings settings = selfPlaySettingsFor(request);
    const std::filesystem::path logFile = settings.outputFolder / "training_log.csv";
    std::filesystem::remove(logFile);   // si no, la barra arranca con el log de un entrenamiento anterior

    std::atomic<bool> stopRequested = false;
    std::atomic<bool> isTrainingFinished = false;
    int updatesDone = 0;
    std::exception_ptr trainingError;   // una excepcion que sale de un hilo cierra el programa: se guarda y se relanza aqui

    std::thread trainingThread([&]()
        {
            try
            {
                leaveOneCoreForTheWindow();
                updatesDone = trainBySelfPlay(settings, request.environment, stopRequested);
            }
            catch (...)
            {
                trainingError = std::current_exception();
            }
            isTrainingFinished = true;
        });

    showTrainingProgress(window, logFile, request.updates, stopRequested, isTrainingFinished);
    trainingThread.join();
    if (trainingError)
        std::rethrow_exception(trainingError);
    return updatesDone;
}

// Los magos "train" juegan con la red que queda en current.bin
std::filesystem::path trainModel(GLFWwindow* window, const TrainingRequest& request)
{
    const int updatesDone = trainModelShowingProgress(window, request);
    std::cout << "[Entrenamiento] " << updatesDone << " de " << request.updates << " actualizaciones\n";
    return selfPlaySettingsFor(request).outputFolder / "current.bin";
}

// La evolucion va en un hilo aparte mientras la ventana ensena el progreso. 
// Devuelve las cartas de cada varita, de mejor a peor
std::vector<std::vector<std::string>> evolveWandsShowingProgress(GLFWwindow* window, const WandEvolutionRequest& request)
{
    std::cout << "[Varitas IA] " << request.playerName << ": " << request.generations
        << " generaciones, varitas probadas con " << request.policyFile << '\n';
    const WandCardCatalog catalog = readWandCardCatalog(dataPath("db/spells.json"), dataPath("db/cards.json"));
    WandEvolutionSettings settings;
    settings.generations = request.generations;
    settings.populationSize = request.populationSize;
    settings.episodesPerWand = request.episodesPerWand;
    settings.seed = request.seed;
    settings.outputFolder = dataPath(request.outputFolder);
    const auto policy = std::make_shared<const PolicyWeights>(dataPath(request.policyFile));

    WandEvolutionProgress progress;
    std::vector<WandGenome> bestGenomes;
    std::exception_ptr evolutionError;   // una excepcion que sale de un hilo cierra el programa: se guarda y se relanza aqui
    std::thread evolutionThread([&]()
        {
            try
            {
                leaveOneCoreForTheWindow();
                bestGenomes = evolveWands(policy, request.environment, catalog, settings, progress);
            }
            catch (...)
            {
                evolutionError = std::current_exception();
            }
            progress.isFinished = true;
        });

    showWandEvolutionProgress(window, request.playerName, request.generations,
        progress.generationsDone, progress.stopRequested, progress.isFinished);
    evolutionThread.join();
    if (evolutionError)
        std::rethrow_exception(evolutionError);

    std::vector<std::vector<std::string>> wandsCards;
    for (const WandGenome& genome : bestGenomes)
        wandsCards.push_back(genome.cards);
    return wandsCards;
}

// En orden, solo lo que haga falta: entrenar, generar varitas y grabar el combate que se ve al acabar
void prepareAndRecordCombat(GLFWwindow* window, const RunRequest& request)
{
    CombatSimulation simulation;
    if (request.hasTrainingMage)
        simulation.useNewlyTrainedPolicy(trainModel(window, request.training));
    for (const WandEvolutionRequest& evolution : request.wandEvolutions)
        simulation.useEvolvedWands(evolution.playerName, evolveWandsShowingProgress(window, evolution));
    recordCombat(simulation);
}
#endif

// true = PruebaHechizos (varitas con cartas, sin IA) | false = combate normal (CombatSimulation)
// OJO: dejar en false antes de hacer commit, o a todo el equipo le arrancará la prueba
constexpr bool USAR_PRUEBA_HECHIZOS = false;

int main(int argc, char* argv[])
{
    std::srand(static_cast<unsigned>(std::time(nullptr)));   // cada ejecucion, un combate distinto
    //sendForm();   // cuando se active: antes de simular, porque es el formulario el que escribe combat.json

    RunRequest request;
    try
    {
        request = readRunRequest(COMBAT_FILE);
        std::cout << "[Battle Mage] " << (request.hasTrainingMage ? "hay que entrenar un modelo nuevo" : "sin entrenamiento")
            << ", magos con varitas generadas por IA: " << request.wandEvolutions.size() << '\n';
        checkWorkBeforeCombatIsAvailable(request);
        // Entrenar y generar varitas necesitan la ventana para ensenar el progreso: ese combate se graba en createSimulation
        if (!request.hasWorkBeforeCombat())
        {
            if (USAR_PRUEBA_HECHIZOS || (argc > 1 && std::string_view(argv[1]) == "--prueba-hechizos"))
                simulateCombatToReplay<PruebaHechizos>();
            else
                simulateCombatToReplay<CombatSimulation>();
        }
    }
    catch (const std::exception& error)   // si no, un error en combat_X.json cierra el programa sin decir por que
    {
        reportError(error.what());
        return -1;
    }

    return createSimulation(request);
}