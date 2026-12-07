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

#ifdef BATTLEMAGE_TRAINING
#include "IA/GoToPointEnvironment.h"
#include "IA/TorchPolicy.h"  // solo en Entrenamiento|x64: LibTorch no tiene version Debug para Windows
#include "IA/PolicyTrainer.h"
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
   
    {   // comprobacion temporal del 4.4a-2: hechizos en la observacion
        constexpr size_t PLAYERS_IN_COMBAT = 2;
        constexpr int SPELLS_START = ObservationLayout::OWN_SIZE + ObservationLayout::RIVAL_SIZE;
        constexpr int FROM_RIVAL_OFFSET = 4;
        constexpr int EXISTS_OFFSET = 6;
        CombatSimulation simulation;
        simulation.setup(dataPath("db/combat_1.json"), CombatSimulation::RecordingMode::Fast);

        int observationsBuilt = 0;
        int valuesOutOfRange = 0;   // fuera de [-1, 1] o NaN
        int mostSpellsSeen = 0;
        bool hasPrintedRivalSpell = false;
        while (!simulation.isFinished())
        {
            simulation.step();
            for (size_t playerIndex = 0; playerIndex < PLAYERS_IN_COMBAT; ++playerIndex)
            {
                const std::vector<float> observation = buildObservation(simulation, playerIndex);
                ++observationsBuilt;
                valuesOutOfRange += static_cast<int>(std::count_if(observation.begin(), observation.end(),
                    [](float value) { return std::isnan(value) || value < -1.0f || value > 1.0f; }));

                int spellsSeen = 0;
                for (int slot = 0; slot < ObservationLayout::SPELL_COUNT; ++slot)
                    spellsSeen += observation[SPELLS_START + slot * ObservationLayout::VALUES_PER_SPELL + EXISTS_OFFSET] > 0.5f ? 1 : 0;
                mostSpellsSeen = std::max(mostSpellsSeen, spellsSeen);

                const bool nearestIsFromRival = observation[SPELLS_START + FROM_RIVAL_OFFSET] > 0.5f;
                if (playerIndex == 0 && nearestIsFromRival && !hasPrintedRivalSpell)
                {
                    std::cout << "[4.4a-2] tick " << simulation.getTick() << ", mago 1, hechizo mas cercano:";
                    for (int value = 0; value < ObservationLayout::VALUES_PER_SPELL; ++value)
                        std::cout << " " << observation[SPELLS_START + value];
                    std::cout << "\n";
                    hasPrintedRivalSpell = true;
                }
            }
        }
        std::cout << "[4.4a-2] " << observationsBuilt << " observaciones; fuera de [-1, 1]: " << valuesOutOfRange
            << "; como mucho " << mostSpellsSeen << " hechizos a la vista\n";
    }

    return 0;
#endif

    if (USAR_PRUEBA_HECHIZOS || (argc > 1 && std::string_view(argv[1]) == "--prueba-hechizos"))
        simulateCombatToReplay<PruebaHechizos>();
    else
        simulateCombatToReplay<CombatSimulation>();
    return createSimulation();
}
