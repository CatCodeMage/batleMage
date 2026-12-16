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
#include <charconv>
#include <cmath>
#include <stdexcept>
#include <string_view>
#include "AudioManager.hpp"
#include <unordered_set>
#include <cstdlib>
#include <ctime>
#include "IA/TrainingProgressScreen.h"
#include <atomic>
#include <exception>
#include <optional>
#include <thread>
#include "UserInterface.h"
#include <imgui.h>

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

// En portatiles con dos graficas, el driver lee estos simbolos del exe y elige la dedicada en vez de la integrada
extern "C" {
    __declspec(dllexport) unsigned long NvOptimusEnablement = 1;              // NVIDIA (vuestro caso)
    __declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;       // AMD dedicada, por si otro PC la tiene
}

int trainModelShowingProgress(GLFWwindow* window, const TrainingRequest& request);

void prepareAndRecordCombat(GLFWwindow* window, RunRequest request);

template <typename Simulation> void recordCombatKeepingWindowAlive(GLFWwindow* window, Simulation& simulation);

void recordPlainCombat(GLFWwindow* window);

// el que escribe la web: que hacer y con que magos
constexpr const char* COMBAT_FILE = "db/combat_1.json";
// Cambiar el numero da otro combate con la misma configuracion
constexpr unsigned COMBAT_SEED = 42;
// donde se graba el combate para que los graficos lo reproduzcan
constexpr const char* REPLAY_FILE = "db/combate_generado.json";    

// Simula el combate entero sin graficos y lo deja grabado para que los graficos lo reproduzcan
template <typename Simulation>
void recordCombat(Simulation& simulation, const std::filesystem::path& replayFile = dataPath(REPLAY_FILE)) {
    simulation.setup(dataPath(COMBAT_FILE));
    while (!simulation.isFinished()) {
        simulation.step();
    }
    simulation.printResult();
    simulation.recordEnding();
    simulation.writeReplay(replayFile);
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
void simulateCombatToReplay(GLFWwindow* window) {
    Simulation simulation;
    recordCombatKeepingWindowAlive(window, simulation);
}

// Combate sin entrenar ni generar varitas: el modo prueba de hechizos usa otra simulacion
void recordPlainCombat(GLFWwindow* window) {
    if (g_pruebaHechizosMode)
        simulateCombatToReplay<PruebaHechizos>(window);
    else
        simulateCombatToReplay<CombatSimulation>(window);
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

// Sin esto la ventana se queda en blanco mientras se simula y parece colgada
void drawRecordingCombatMessage() {
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::Begin("Cargando", nullptr,
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove);
    constexpr float LOADING_TEXT_SIZE = 200.0f;
    ImGui::PushFont(nullptr, LOADING_TEXT_SIZE);   // nullptr = la fuente actual, solo cambia el tamano
    ImGui::Text("Simulando el combate...");
    ImGui::PopFont();
    ImGui::End();
}

// La simulacion no toca OpenGL (el entrenamiento ya la corre en hilos), asi que va aparte
// y la ventana sigue atendiendo a Windows: si no, sale "No responde"
template <typename Simulation>
void recordCombatKeepingWindowAlive(GLFWwindow* window, Simulation& simulation)
{
    std::atomic<bool> isRecordingFinished = false;
    std::exception_ptr recordingError;   // una excepcion que sale de un hilo cierra el programa
    std::thread recordingThread([&]()
        {
            try
            {
                std::srand(COMBAT_SEED);   // en MSVC rand() guarda su estado por hilo
                recordCombat(simulation);
            }
            catch (...)
            {
                recordingError = std::current_exception();
            }
            isRecordingFinished = true;
        });

    UserInterface loadingInterface;   // propia, como la del entrenamiento: la app normal crea la suya despues
    loadingInterface.init(window);
    while (!isRecordingFinished)   // aunque se cierre la ventana: el hilo no se puede abandonar sin join
    {
        glfwPollEvents();
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        loadingInterface.beginFrame(true);
        drawRecordingCombatMessage();
        loadingInterface.endFrame();
        glfwSwapBuffers(window);
    }
    loadingInterface.destroy();

    recordingThread.join();
    if (recordingError)
        std::rethrow_exception(recordingError);
}

constexpr float MAX_SECONDS_PER_SCREEN_FRAME = 0.25f;

void buclePrincipaLTiempoReal(GLFWwindow* window, SystemInfo& sysInfo, const std::filesystem::path& replay) {
    simulationData simData;
    simData.init(window, replay);

    std::unordered_set<uint32_t> healingStyleIds;
    for (const auto& [styleId, style] : simData.framesInfo.particleStyles) {
        if (style.material == "healing_cross" || style.material == "healing_aura") {
            healingStyleIds.insert(styleId);
        }
    }
    std::unordered_set<int> sonidosDisparados;
    std::unordered_set<size_t> impactosDisparados;
    std::unordered_map<std::string, double> ultimoTiempoSfx;
    AudioManager audio;
    if (audio.Init())
    {
        audio.LoadConfig(dataPath("db/audio_config.json").string());
        audio.PlayMusic(simData.musicTrack);
    }
    // Parte temporar, cuando leamos el JSON de luces deberia hacerse en el init de simData

    const float secondsPerCombatFrame = 1.0f / simData.framesInfo.ticksPerSecond;
    float unplayedSeconds = 0.0f;   // tiempo real que aun no se ha convertido en frames del combate
    bool combatEnded = false;
    bool wasPaused = simData.framesInfo.isPaused;
    int prevFrame = 0;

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
            sonidosDisparados.clear();
            impactosDisparados.clear();
            ultimoTiempoSfx.clear();
        }
        if (simData.framesInfo.frame < prevFrame) {
            sonidosDisparados.clear();
            impactosDisparados.clear();
            ultimoTiempoSfx.clear();
        }
        prevFrame = simData.framesInfo.frame;

        const double tiempoActual = simData.framesInfo.frame * secondsPerCombatFrame;
        constexpr double MIN_INTERVALO_SFX = 0.6;

        const auto& entidadesFrame = simData.framesInfo.combat[simData.framesInfo.frame];
        for (const auto& e : entidadesFrame) {
            const int audioEntityId = (e.id != INVALID_ENTITY) ? e.id : e.poolIndex;
            if (e.sfxId.empty() || sonidosDisparados.count(audioEntityId)) continue;

            auto it = ultimoTiempoSfx.find(e.sfxId);
            if (it != ultimoTiempoSfx.end() && (tiempoActual - it->second) < MIN_INTERVALO_SFX) {
                sonidosDisparados.insert(audioEntityId);
                continue;
            }

            audio.PlaySFX3D(e.sfxId, e.transform.pos);
            sonidosDisparados.insert(audioEntityId);
            ultimoTiempoSfx[e.sfxId] = tiempoActual;
        }
        const auto& impactos = simData.framesInfo.impacts;
        for (size_t i = 0; i < impactos.size(); ++i) {
            if (impactosDisparados.count(i)) continue;
            const auto& imp = impactos[i];
            if (imp.startTick <= simData.framesInfo.frame &&
                (imp.type == "bomb")) {
                audio.PlaySFX3D("bomb_explosion", imp.position);
                impactosDisparados.insert(i);
            }
        }
        const size_t frameIdx = static_cast<size_t>(simData.framesInfo.frame);
        if (!healingStyleIds.empty() && frameIdx < simData.framesInfo.particleFrames.size()) {
            for (const auto& burst : simData.framesInfo.particleFrames[frameIdx].bursts) {
                if (!healingStyleIds.count(burst.styleId)) continue;

                auto it = ultimoTiempoSfx.find("healing");
                if (it == ultimoTiempoSfx.end() || (tiempoActual - it->second) >= MIN_INTERVALO_SFX) {
                    audio.PlaySFX3D("healing", burst.position);
                    ultimoTiempoSfx["healing"] = tiempoActual;
                }
                break;
            }
        }
        simData.procesMainBodyLoopRealTime(window, sysInfo);
        if (simData.framesInfo.isPaused != wasPaused) {
            audio.PauseMusic(simData.framesInfo.isPaused);
            audio.PauseSFX(simData.framesInfo.isPaused);
            wasPaused = simData.framesInfo.isPaused;
        }
        const CameraPose camPose = simData.viewCamera.getPose();
        audio.SetListenerTransform(
            camPose.position,
            frontFromYawPitch(camPose.yaw, camPose.pitch)
        );
    }
    audio.Shutdown();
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
        glfwWindowHint(GLFW_DECORATED, GLFW_TRUE);
        glfwWindowHint(GLFW_RESIZABLE, GLFW_TRUE);
        glfwWindowHint(GLFW_MAXIMIZED, GLFW_TRUE);

        window = glfwCreateWindow(1280, 720, "Battle Mage", nullptr, nullptr);
    }

    return window;
}



// TEMPORAL (L1): se borra cuando el cargador este comprobado
void testObjLoader() {
    const std::vector<std::string> testFiles = {
        "posibleProyecto/assets/test/cubo_quads_vt_vn.obj",
        "posibleProyecto/assets/test/cubo_quads_v_vn.obj",
        "posibleProyecto/assets/test/cubo_quads_sin_vn.obj",
        "posibleProyecto/assets/test/arbol_2_materiales.obj",
        "posibleProyecto/assets/test/malo_dos_vertices.obj",
        "posibleProyecto/assets/test/malo_indice_negativo.obj",
        "posibleProyecto/assets/test/malo_fuera_de_rango.obj",
        "posibleProyecto/assets/test/dos_objetos.obj",
        "posibleProyecto/assets/test/cubo_textura.obj"
    };

    for (const std::string& testFile : testFiles) {
        try {
            const std::vector<ObjPiece> pieces = loadObj(dataPath(testFile));
            std::cout << "[TEST] " << testFile << ": " << pieces.size() << " piezas\n";
            for (const ObjPiece& piece : pieces) {
                const glm::vec4& color = piece.material.color;
                std::cout << "    shape '" << piece.shapeName << "', material '" << piece.material.name
                    << "' color " << color.r << " " << color.g << " " << color.b
                    << " textura '" << piece.material.albedoTexture.string() << "': "
                    << piece.verts.size() / FLOATS_PER_VERTEX << " vertices / " << piece.idx.size() << " indices\n";
            }
        }
        catch (const std::exception& ex) {
            std::cout << "[TEST] ERROR " << ex.what() << "\n";
        }
    }
}

// Entrenar y generar varitas solo existen con LibTorch; si no hay nada de eso, se graba el combate tal cual
void recordRequestedCombat(GLFWwindow* window, const RunRequest& request) {
#ifdef BATTLEMAGE_TRAINING
    if (request.hasWorkBeforeCombat()) {
        prepareAndRecordCombat(window, request);
        return;
    }
#endif
    recordPlainCombat(window);
}

// Sin combate que grabar, la repeticion ya esta hecha (la prueba de ambiente la graba antes)
int createSimulation(const std::filesystem::path& replay, const std::optional<RunRequest>& combatToRecord = std::nullopt) {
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
        if (combatToRecord)
            recordRequestedCombat(window, *combatToRecord);
        buclePrincipaLTiempoReal(window, sysInfo, replay);
    }
    catch (const std::exception& ex) {
        reportError(ex.what());
        glfwTerminate();
        return -1;
    }

    glfwTerminate();

    return 0;
}

static int pruebaAmbiente(int argc, char* argv[]) {
    bm::particles::OpcionesDemostracionAmbiente opciones;
    const auto replay = std::filesystem::temp_directory_path() / "battlemage-ambiente-prueba.json";
    bool soloReplay = false;
    for (int i = 2; i < argc; ++i) {
        std::string_view opcion(argv[i]);
        if (opcion == "--sin-polen") opciones.polen = false;
        else if (opcion == "--sin-hojas") opciones.hojas = false;
        else if (opcion == "--sin-grupo-dorado") opciones.grupoDorado = false;
        else if (opcion == "--sin-grupo-verde") opciones.grupoVerde = false;
        else if (opcion == "--solo-replay") soloReplay = true;
        else if (opcion.starts_with("--niebla=")) {
            opcion.remove_prefix(std::string_view("--niebla=").size());
            const auto fin = opcion.data() + opcion.size();
            const auto [pos, error] = std::from_chars(opcion.data(), fin, opciones.niebla);
            if (error != std::errc{} || pos != fin || !std::isfinite(opciones.niebla) ||
                opciones.niebla < 0 || opciones.niebla > 1) {
                throw std::invalid_argument("Usa --niebla con un valor entre 0 y 1");
            }
        } else {
            throw std::invalid_argument("Opcion ambiental desconocida: " + std::string(opcion));
        }
    }
    CombatSimulation simulation(true);
    bm::particles::configurarDemostracionAmbiente(*simulation.ambiente(), opciones);
    recordCombat(simulation, replay);
    return soloReplay ? 0 : createSimulation(replay);
}
#ifdef BATTLEMAGE_TRAINING
// Si OpenMP coge todos los threads, la ventana deja de responder mientras entrena.
// Se llama desde el hilo de entrenamiento: vale para el lote y para las evaluaciones, que usan omp_get_max_threads()
void leaveOneCoreForTheWindow()
{
    const int trainingThreads = (std::max)(1, omp_get_num_procs() - 1);
    omp_set_num_threads(trainingThreads);
}

std::string createUniqueTrainingFolder(const std::string& baseName)
{
    const std::filesystem::path modelsFolder = dataPath("models");
    std::filesystem::create_directories(modelsFolder);

    std::string folderName = baseName;
    int suffix = 1;

    while (!std::filesystem::create_directory(modelsFolder / folderName))
    {
        folderName = baseName + "_" + std::to_string(suffix);
        ++suffix;
    }

    return folderName;
}

// Entrena en un hilo aparte mientras la ventana ensena el progreso. Devuelve las actualizaciones hechas
int trainModelShowingProgress(GLFWwindow* window, const TrainingRequest& request)
{
    const SelfPlaySettings settings = selfPlaySettingsFor(request);

    const std::filesystem::path logFile =
        settings.outputFolder / "training_log.csv";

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
    const WandCardCatalog catalog = readWandCardCatalog(
        { dataPath("db/spells.json"), dataPath("db/spells_zone.json") }, dataPath("db/cards.json"));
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
void prepareAndRecordCombat(GLFWwindow* window, RunRequest request)
{
    CombatSimulation simulation;

    if (request.hasTrainingMage)
    {
        request.training.outputName =
            createUniqueTrainingFolder(request.training.outputName);

        simulation.useNewlyTrainedPolicy(
            trainModel(window, request.training));
    }

    for (WandEvolutionRequest& evolution : request.wandEvolutions)
    {
        if (evolution.usesNewlyTrainedPolicy)
        {
            evolution.policyFile =
                "models/" + request.training.outputName + "/current.bin";
        }

        simulation.useEvolvedWands(
            evolution.playerName,
            evolveWandsShowingProgress(window, evolution));
    }

    recordCombatKeepingWindowAlive(window, simulation);
}
#endif

// true = PruebaHechizos (varitas con cartas, sin IA) | false = combate normal (CombatSimulation)
// OJO: dejar en false antes de hacer commit, o a todo el equipo le arrancará la prueba
constexpr bool USAR_PRUEBA_HECHIZOS = false;

int main(int argc, char* argv[])
{
    if (argc > 1 && std::string_view(argv[1]) == "--prueba-ambiente") {
        try {
            return pruebaAmbiente(argc, argv);
        } catch (const std::exception& ex) {
            std::cerr << "[Ambiente] " << ex.what() << '\n';
            return -1;
        }
    }
    g_pruebaHechizosMode = USAR_PRUEBA_HECHIZOS || (argc > 1 && std::string_view(argv[1]) == "--prueba-hechizos");

    std::srand(COMBAT_SEED);

    RunRequest request;
    try
    {
        request = readRunRequest(COMBAT_FILE);
        std::cout << "[Battle Mage] " << (request.hasTrainingMage ? "hay que entrenar un modelo nuevo" : "sin entrenamiento")
            << ", magos con varitas generadas por IA: " << request.wandEvolutions.size() << '\n';
        checkWorkBeforeCombatIsAvailable(request);
        // Todos los combates se graban en createSimulation, con la ventana ya abierta para que no parezca colgado
    }
    catch (const std::exception& error)   // si no, un error en combat_X.json cierra el programa sin decir por que
    {
        reportError(error.what());
        return -1;
    }

    return createSimulation(dataPath(REPLAY_FILE), request);
}
