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