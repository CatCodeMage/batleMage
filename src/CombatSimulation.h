#pragma once
#include <filesystem>
#include <memory>
#include <optional>
#include <vector>
#include "personaje.h"
#include "controladorMaquinaEstados.h"
#include "hechizosGestor.h"
#include <string>
#include "CombatManager.h"
#include "Collision.h"
#include "jsonManager.h"   // readSpells
#include <cmath>
#include "Paths.h"
#include "varita.h"
#include "sistema_particulas/logica/GestorParticulasLogica.h"
#include "sistema_particulas/logica/EfectosParticulasCombate.h"
#include "sistema_particulas/logica/EfectosParticulasAmbiente.h"
#include <unordered_map>

class TacticController; 
class PolicyWeights;

// Quien maneja a un mago, segun su "controller" en combat_X.json (4.8)
enum class ControllerType
{
    StateMachine,         // "fsm"
    TrainedPolicy,        // "rl": una red ya entrenada, la de su policyFile
    NewlyTrainedPolicy    // "train": la red que se acaba de entrenar en la app antes de este combate
};

struct ControllerChoice
{
    ControllerType type = ControllerType::StateMachine;
    std::filesystem::path policyFile;   // solo con TrainedPolicy
};

// Combate sin graficos: los personajes con su IA y los hechizos en vuelo.
// No toca OpenGL, para poder ejecutarse sin ventana.
class CombatSimulation {
public:
    explicit CombatSimulation(bool demostracionAmbiente = false);
    bm::particles::EfectosParticulasAmbiente* ambiente() {
        return m_ambiente ? &*m_ambiente : nullptr;
    }
    // Replay: graba cada frame para verlo despues. Fast: solo juega, para entrenar la IA
    enum class RecordingMode { Replay, Fast };
    void setup(const std::filesystem::path& combatConfigFile, RecordingMode recordingMode = RecordingMode::Replay);
    void printState() const;
    void step();
    int  getTick() const { return m_tick; }

    // Paso fijo: el mismo combate da siempre el mismo resultado, vaya rapido o lento el ordenador
    static constexpr int   TICKS_PER_SECOND = 60;
    static constexpr float SECONDS_PER_TICK = 1.0f / TICKS_PER_SECOND;
    static constexpr int   MAX_COMBAT_SECONDS = 300;

    bool isFinished() const;

    // 300 s en la app; al entrenar, combates mas cortos (60 s en el 4.6)
    void setTimeLimitSeconds(int seconds) { m_maxTicks = seconds * TICKS_PER_SECOND; }

    // Para entrenar: el mago deja la maquina de estados y ejecuta la tactica que se le mande. Despues de setup
    TacticController& useTacticController(size_t playerIndex);

    // El mago juega con la red entrenada (4.5, 4.8). Despues de setup
    void usePolicyController(size_t playerIndex, std::shared_ptr<const PolicyWeights> policy, int ticksPerDecision);

    // 4.9: la evolucion prueba otras cartas en la primera varita de un mago. Antes de setup
    void overrideWandCards(size_t playerIndex, std::vector<std::string> cardNames);

    int  getWinnerId() const;
    void printResult() const;

    void writeReplay(const std::filesystem::path& replayFile) const;
    void recordEnding();

    // Lecturas para la IA por refuerzo (buildObservation)
    const Personaje& getPlayer(size_t playerIndex) const { return *m_players[playerIndex]; }
    glm::vec3 getPlayerVelocity(size_t playerIndex) const { return m_playerVelocities[playerIndex]; }
    const HechizosGestor& getSpells() const { return m_spells; }
    const std::vector<CylinderCollider>& getObstacles() const { return m_obstacles; }
    float getArenaRadius() const { return m_arenaRadius; }
    float getRemainingTimeFraction() const;   // 1 al empezar, 0 al agotarse el tiempo

    size_t opponentIndexOf(size_t playerIndex) const;
    bool hasLineOfSight(const glm::vec3& from, const glm::vec3& to) const;

    int getHitsLandedBy(int casterId) const;   // hechizos de ese mago que han dado a un rival
    
    // Al acabar de entrenar en la app: la red que usan los magos "train". Antes de setup
    void useNewlyTrainedPolicy(const std::filesystem::path& policyFile);

    // Al acabar de generar varitas en la app: las cartas de cada varita de ese mago ("aiWands": true).
    // Antes de setup
    void useEvolvedWands(const std::string& playerName, std::vector<std::vector<std::string>> wandsCards);
private:
    void recordFrame(bool ending = false);
    void recordDeathAsh(std::size_t frameIndex);
    void loadPlayerVisuals();
    void setupAmbientParticles(const nlohmann::json& config);
    void connectParticleEffects();
    std::string describeWinner() const;
    void createPlayers(const nlohmann::json& config, const std::filesystem::path& combatConfigFile);
    void connectOpponents();
    void applyControllerChoices();
    std::vector<std::string> cardNamesForWand(size_t playerIndex, bool isFirstWand, std::vector<std::string> cardsInFile,
        int wandCapacity, const std::string& whereInFile) const;
    std::vector<int> readCardIds(const std::vector<std::string>& cardNames, const std::string& whereInFile) const;

    void printSpellsInFlight() const;

    void applySpellHits();

    bool tryBlockWithEnemyFireWall(Hechizo& spell);
    bool tryReflectWithEnemyShield(Hechizo& spell);
    void applyZoneDamage();
    void applyCasterEffects();
    void recordZoneEntities(nlohmann::json& frame) const;
    bool isTouchingZone(const EfectoZona& zone, const Personaje& player);
    void damageFromZone(const EfectoZona& zone, size_t playerIndex);
    bool tryHitAnyPlayer(Hechizo& spell);
    void notificarProyectil(EventoProyectil evento, const Hechizo& hechizo, const ContactoProyectil* contacto);
    void notificarZona(EventoZona evento, const EfectoZona& zona);
    void notificarVida(const Personaje& personaje, float vidaAnterior, EntityId fuente, RitmoDanio ritmo);
    bool tryHitAnyObstacle(Hechizo& spell);
    void hitSurface(Hechizo& spell, const CollisionInfo& surfaceHit);
    bool tryhitSurface(const std::unique_ptr<Hechizo>& spell);

    void recordImpactVFX(const std::string& type, const glm::vec3& position, const glm::vec3& normal, float duration = 1.9f);
    size_t countAlivePlayers() const;

    void countDownHitEffects();

    const char* replayEntityOfPlayer(size_t playerIndex) const;

    void readMapLimits(const std::filesystem::path& mapFile);
    void loadObstacles(const std::filesystem::path& mapFile, const std::filesystem::path& assetsFile);
    void keepPlayersInsideArena();
    void keepPlayersApart();
    void keepPlayersOutOfObstacles();

    void replaceController(size_t playerIndex, std::unique_ptr<ControladorPersonaje> controller);

    float m_arenaRadius = 0.0f;   // de db/map.json: los magos no pueden salir de este circulo
    std::vector<CylinderCollider> m_obstacles;

    // unique_ptr: la IA guarda un puntero a su rival y el personaje uno a su IA,
    // asi que sus direcciones no pueden cambiar cuando el vector crece
    std::vector<std::unique_ptr<Personaje>> m_players;
    std::vector<ControllerChoice> m_controllerChoices;   // uno por mago, en el orden de m_players
    std::unordered_map<size_t, std::vector<std::string>> m_wandCardOverrides;   // jugador -> cartas de su primera varita (4.9)
    std::vector<std::unique_ptr<ControladorPersonaje>> m_controllers;
    int m_maxTicks = MAX_COMBAT_SECONDS * TICKS_PER_SECOND;

    std::vector<int> m_hitFrames;
    struct PlayerReplayState {
        std::string model;
        glm::vec3 position{0.0f};
        ReplayAnimationState animation;
        std::optional<bm::anim::WandCastPose> wand;
        std::optional<bm::anim::DeathAshPose> death;
        std::optional<bm::particles::PisadasAnimadas> pisadas;
        glm::vec3 scale{1.0f};
    };
    std::vector<PlayerReplayState> m_playerReplayStates;
    GeneradorIds   m_ids;      // dueño de los ids; DEBE ir antes que m_spells
    HechizosGestor m_spells;

    CombatManager m_combat;

    // Gestion de colisiones geometricas
    CollisionManager m_collisionManager;

    int m_tick = 0;
    RecordingMode m_recordingMode = RecordingMode::Replay;
    bool isRecordingReplay() const { return m_recordingMode == RecordingMode::Replay; }

    nlohmann::json m_replayFrames = nlohmann::json::array();   // un frame por tick, en el formato de generateCombat
    nlohmann::json m_replayImpacts = nlohmann::json::array();
    bm::particles::GestorParticulasLogica m_particulas;
    bm::particles::EfectosParticulasCombate m_efectosParticulas{m_particulas};
    std::optional<bm::particles::EfectosParticulasAmbiente> m_ambiente;
    std::vector<bm::particles::ParticleFrame> m_particleFrames;

    std::vector<glm::vec3> playerPositions() const;
    void updatePlayerVelocities(const std::vector<glm::vec3>& positionsBeforeMoving);
    std::vector<glm::vec3> m_playerVelocities;   // lo que se movio cada mago en el ultimo tick, por segundo

    std::unordered_map<int, int> m_hitsLandedByCaster;   // id del lanzador -> impactos

    // sin valor: no se ha entrenado nada en esta ejecucion
    std::optional<std::filesystem::path> m_newlyTrainedPolicyFile;  
    // player_1 -> cartas de cada varita
    std::unordered_map<std::string, std::vector<std::vector<std::string>>> m_evolvedWandCardsByPlayer;   
    std::filesystem::path policyFileFor(const ControllerChoice& choice) const;
}; 