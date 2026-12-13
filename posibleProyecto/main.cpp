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

int shouldContinue(GLFWwindow* window) {
    return glfwWindowShouldClose(window) == 0;
}

void updateFrame(GLFWwindow* window) {
    glfwSwapBuffers(window);
    glfwPollEvents();
} 

// Comprueba las teclas que controlan las sombras, es un ejemplo, lo dejamos por si en algun momento lo 
// usamos de base
/*
void updateShadowInput(GLFWwindow* window, ShadowSystem& shadows, std::vector<SceneLight>& luces) {
    static bool f5PreviouslyPressed = false;
    static bool f6PreviouslyPressed = false;
    static bool f7PreviouslyPressed = false;

    bool f5Pressed = glfwGetKey(window, GLFW_KEY_F5) == GLFW_PRESS;
    bool f6Pressed = glfwGetKey(window, GLFW_KEY_F6) == GLFW_PRESS;
    bool f7Pressed = glfwGetKey(window, GLFW_KEY_F7) == GLFW_PRESS;

    if (f5Pressed && !f5PreviouslyPressed)
        shadows.setEnabled(!shadows.isEnabled());

    if (f6Pressed && !f6PreviouslyPressed && luces.size() > 0)
        luces[0].castsShadow = !luces[0].castsShadow;

    if (f7Pressed && !f7PreviouslyPressed && luces.size() > 1)
        luces[1].castsShadow = !luces[1].castsShadow;

    f5PreviouslyPressed = f5Pressed;
    f6PreviouslyPressed = f6Pressed;
    f7PreviouslyPressed = f7Pressed;
}*/
 
constexpr float MAX_SECONDS_PER_SCREEN_FRAME = 0.25f;

void buclePrincipaLTiempoReal(GLFWwindow* window, SystemInfo& sysInfo, const std::filesystem::path& replay) {
    simulationData simData;
    simData.init(window, replay);

    std::unordered_set<int> sonidosDisparados;
    AudioManager audio;
    if (audio.Init())
    {
        audio.LoadConfig(dataPath("db/audio_config.json").string());
        audio.PlayMusic("main_theme");
    }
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
            sonidosDisparados.clear();
        }
        const auto& entidadesFrame = simData.framesInfo.combat[simData.framesInfo.frame];
        for (const auto& e : entidadesFrame) {
            if (sonidosDisparados.count(e.id)) continue;
            const char* sfxId = nullptr;
            if (e.isFireBall)           sfxId = "fire_spell";
            else if (e.isIceLance)      sfxId = "ice_spell";
            else if (e.isEarthSpike)    sfxId = "earth_spell";
            else if (e.isLightningBolt) sfxId = "lightning_bolt";
            else if (e.isWaterBolt)     sfxId = "water_spell";
            else if (e.isWindBlade)     sfxId = "wind_spell";
            else if (e.isDaggerBarrage) sfxId = "dagger_throw";
            if (sfxId != nullptr) {
                audio.PlaySFX3D(sfxId, e.transform.pos);
                sonidosDisparados.insert(e.id);
            }
        }
        simData.procesMainBodyLoopRealTime(window, sysInfo);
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

int createSimulation(const std::filesystem::path& replay = dataPath("db/combate_generado.json")) {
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
        buclePrincipaLTiempoReal(window, sysInfo, replay);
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
void simulateCombatToReplay(Simulation& simulation, const std::filesystem::path& replay) {
    simulation.setup(dataPath("db/combat_1.json"));
    while (!simulation.isFinished()) {
        simulation.step();
    }
    simulation.printResult();
    simulation.recordEnding();
    simulation.writeReplay(replay);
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
    simulateCombatToReplay(simulation, replay);
    return soloReplay ? 0 : createSimulation(replay);
}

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
    const auto replay = dataPath("db/combate_generado.json");
    if (USAR_PRUEBA_HECHIZOS || (argc > 1 && std::string_view(argv[1]) == "--prueba-hechizos")) {
        g_pruebaHechizosMode = true;
        PruebaHechizos simulation;
        simulateCombatToReplay(simulation, replay);
    } else {
        g_pruebaHechizosMode = false;
        CombatSimulation simulation;
        simulateCombatToReplay(simulation, replay);
    }
    return createSimulation(replay);
}
