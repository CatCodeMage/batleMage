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
#include <chrono>
#include <cmath>
#include <random>
#include "IA/PolicyWeights.h"
#include "IA/ObservationBuilder.h"
#include "IA/TacticController.h"
#include "IA/PolicyController.h"

#ifdef BATTLEMAGE_TRAINING
#include "IA/SelfPlayTraining.h"
#include "IA/PolicyEvaluator.h"
#include "IA/TrainingEnvironment.h"
#include "IA/GoToPointEnvironment.h"
#include "IA/TorchPolicy.h"  // solo en Entrenamiento|x64: LibTorch no tiene version Debug para Windows
#include "IA/PolicyTrainer.h"
#include <omp.h>
#include "IA/WandEvolution.h"
#endif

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

int createSimulation() {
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
        buclePrincipaLTiempoReal(window, sysInfo);
    } catch (const std::exception& ex) {
        std::cerr << "[Battle Mage] " << ex.what() << '\n';
        glfwTerminate();
        return -1;
    }

    glfwTerminate();

    return 0;
}

// Simula el combate entero sin graficos y lo deja grabado para que los graficos lo reproduzcan
template <typename Simulation>
void simulateCombatToReplay() {
    Simulation simulation;
    simulation.setup(dataPath("db/combat_1.json"));
    while (!simulation.isFinished()) {
        simulation.step();
    }
    simulation.printResult();
    simulation.recordEnding();
    simulation.writeReplay(dataPath("db/combate_generado.json"));
}


// true = PruebaHechizos (varitas con cartas, sin IA) | false = combate normal (CombatSimulation)
// OJO: dejar en false antes de hacer commit, o a todo el equipo le arrancará la prueba
constexpr bool USAR_PRUEBA_HECHIZOS = false;

int main(int argc, char* argv[])
{
    std::srand(static_cast<unsigned>(std::time(nullptr)));   // cada ejecucion, un combate distinto
    //sendForm();   // cuando se active: antes de simular, porque es el formulario el que escribe combat.json

#ifdef BATTLEMAGE_TRAINING 
    
    {   // TEMPORAL 4.9e: evolucion de varitas y replay con la campeona
        const TrainingSettings environmentSettings = readTrainingSettings(dataPath("db/rl_environment.json"));
        const auto policy = std::make_shared<const PolicyWeights>(dataPath("models/battle_mage_rl.bin"));
        const WandCardCatalog catalog = readWandCardCatalog(dataPath("db/spells.json"), dataPath("db/cards.json"));

        WandEvolutionSettings evolutionSettings;
        evolutionSettings.generations = 15;   // unos 12 min: para ver la carrera de armamentos, no para acabarla
        evolutionSettings.outputFolder = dataPath("models/wand_evolution_hall_of_fame");
        const WandGenome champion = evolveWands(policy, environmentSettings, catalog, evolutionSettings);
        std::cout << "[4.9e] campeona: " << describeCards(champion.cards) << '\n';

        // Replay: la red con la campeona (fuego) contra la misma red con la varita original (hielo)
        constexpr size_t CHAMPION_PLAYER_INDEX = 0;
        CombatSimulation simulation;
        simulation.overrideWandCards(CHAMPION_PLAYER_INDEX, champion.cards);
        simulation.setup(dataPath(environmentSettings.combatFile));   // modo Replay: graba cada frame para la ventana
        simulation.usePolicyController(CHAMPION_PLAYER_INDEX, policy, environmentSettings.ticksPerDecision());
        simulation.usePolicyController(simulation.opponentIndexOf(CHAMPION_PLAYER_INDEX), policy,
            environmentSettings.ticksPerDecision());
        while (!simulation.isFinished())
            simulation.step();
        simulation.printResult();
        simulation.recordEnding();
        simulation.writeReplay(dataPath("db/combate_generado.json"));
    }

    return createSimulation();
#endif

    try
    {
        
        if (USAR_PRUEBA_HECHIZOS || (argc > 1 && std::string_view(argv[1]) == "--prueba-hechizos"))
            simulateCombatToReplay<PruebaHechizos>();
        else
            simulateCombatToReplay<CombatSimulation>();
    }
    catch (const std::exception& error)   // si no, un error en combat_X.json cierra el programa sin decir por que
    {
        std::cerr << "[Battle Mage] " << error.what() << '\n';
        return -1;
    }

    return createSimulation();
}
