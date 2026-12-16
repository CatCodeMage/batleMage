#include "CombatSimulation.h"
#include "Transform.h"
#include "ZonaReplay.h"
#include "sistema_particulas/logica/ConfiguracionAmbiente.h"
#include "sistema_particulas/logica/ParticleJson.h"
#include <algorithm>
#include <unordered_map>
#include "IA/PolicyController.h"
#include "IA/TacticController.h"
#include "IA/TrainingEnvironment.h"   // readTrainingSettings: el ritmo de decision de la red
#include <optional>

static json readJsonFile(const std::filesystem::path& file);
static CylinderCollider obstacleCylinder(const json& entity, const json& collider);

// Nombres de db/entities.json: generateCombat los usa para saber que modelo dibujar
constexpr const char* REPLAY_HIT_ENTITY = "hit";

// constantes para contar los frames en que esta en estado "hit"
constexpr float HIT_EFFECT_SECONDS = 0.3f;
constexpr int HIT_EFFECT_FRAMES =
static_cast<int>(
    CombatSimulation::TICKS_PER_SECOND *
    HIT_EFFECT_SECONDS
    );

using json = nlohmann::json;

constexpr size_t SPELL_POOL_SIZE = 64;   // hechizos en vuelo a la vez, como maximo
constexpr size_t PLAYERS_IN_1V1 = 2;

// Todos los hechizos se dibujan con la misma esfera de radio 1 a escala 0,5
// (entities.json, "spell").
// Chocan con ese radio, no con el "radious" de spells.json (hasta 7),
// para que el golpe se vea donde ocurre
constexpr float SPELL_HIT_RADIUS = 0.5f;
constexpr float GROUND_HEIGHT = 0.0f;

constexpr const char* REPLAY_PLAYER_ENTITIES[] = {
    "player_red",
    "player_blue"
};

constexpr const char* REPLAY_DEAD_ENTITIES[] = {
    "dead_red",
    "dead_blue"
};


CombatSimulation::CombatSimulation(bool demostracionAmbiente) : m_spells(SPELL_POOL_SIZE, m_ids),
    m_particulas(demostracionAmbiente ? bm::particles::presets::makeAmbientCombatCatalog() :
                                        bm::particles::ParticleStyleCatalog{}) {
    if (demostracionAmbiente) m_ambiente.emplace(m_particulas);
}

// Las particulas solo se ven en el replay: en modo rapido (entrenar) no se conectan
void CombatSimulation::connectParticleEffects() {
    m_spells.setObservadorProyectiles([this](EventoProyectil evento, const Hechizo& hechizo, const ContactoProyectil* contacto) {
        notificarProyectil(evento, hechizo, contacto);
    });
    m_spells.setObservadorZonas([this](EventoZona evento, const EfectoZona& zona) {
        notificarZona(evento, zona);
    });
    m_spells.setObservadorDisparos([this](EntityId lanzador, const SpellDefinitionComponent& hechizo) {
        m_efectosParticulas.alDispararVarita(lanzador, hechizo.name, hechizo.element);
    });
}

static bm::particles::DatosHechizoParticulas datosParticulas(const Hechizo& hechizo) {
    return {hechizo.getId(), hechizo.getName(), hechizo.getElement(), hechizo.getIdEntidad(),
        hechizo.getLanzador(), hechizo.getPosition(), hechizo.getDirection()};
}

void CombatSimulation::notificarProyectil(EventoProyectil evento, const Hechizo& hechizo, const ContactoProyectil* contacto) {
    using bm::particles::MotivoFinHechizo;
    const auto datos = datosParticulas(hechizo);
    switch (evento) {
    case EventoProyectil::Lanzamiento:
        m_efectosParticulas.alLanzarHechizo(datos);
        break;
    case EventoProyectil::Expiracion:
        m_efectosParticulas.alFinalizarHechizo(datos, MotivoFinHechizo::Expiracion);
        break;
    case EventoProyectil::Destruccion:
        m_efectosParticulas.alFinalizarHechizo(datos, MotivoFinHechizo::Destruccion);
        break;
    case EventoProyectil::ImpactoSuperficie:
        m_efectosParticulas.alImpactarSuelo({datos, contacto->posicion, contacto->normal, contacto->direccionEntrante});
        m_efectosParticulas.alFinalizarHechizo(datos, MotivoFinHechizo::Superficie);
        break;
    case EventoProyectil::Rebote:
        m_efectosParticulas.alRebotarHechizo({datos, contacto->posicion, contacto->normal, contacto->direccionEntrante});
        break;
    case EventoProyectil::FinCombate:
        m_efectosParticulas.alFinalizarHechizo(datos, MotivoFinHechizo::FinCombate);
        break;
    }
}

void CombatSimulation::notificarZona(EventoZona evento, const EfectoZona& zona) {
    const auto& nombre = m_spells.getCatalogoHechizos().at(zona.carga.idHechizo).definition.name;
    switch (evento) {
    case EventoZona::Creacion:       m_efectosParticulas.alCrearZonaHechizo(zona, nombre); break;
    case EventoZona::Actualizacion:  m_efectosParticulas.actualizarZonaHechizo(zona, nombre); break;
    case EventoZona::Fin:            m_efectosParticulas.alTerminarZonaHechizo(zona, nombre); break;
    }
}

void CombatSimulation::notificarVida(const Personaje& personaje, float vidaAnterior, EntityId fuente, RitmoDanio ritmo) {
    const float vidaRestante = personaje.getVida();
    const bm::particles::DatosVidaParticulas cambio{
        personaje.getId(), fuente, personaje.getPosicion(), std::abs(vidaRestante - vidaAnterior), vidaRestante
    };
    if (vidaRestante < vidaAnterior) {
        const float yaw = personaje.getRotacion().y;
        m_efectosParticulas.alRecibirDanio(cambio, ritmo, {std::sin(yaw), 0.0f, std::cos(yaw)});
        if (vidaAnterior > 0.0f && vidaRestante <= 0.0f) m_efectosParticulas.alMorirPersonaje(cambio);
    } else if (vidaRestante > vidaAnterior) {
        m_efectosParticulas.alCurarPersonaje(cambio);
    }
}

static bool isAlive(const Personaje& player) {
    return player.getVida() > 0.0f;
}

const char* CombatSimulation::replayEntityOfPlayer(
    size_t playerIndex) const
{
    if (!isAlive(*m_players[playerIndex]))
        return REPLAY_DEAD_ENTITIES[playerIndex];

    if (m_hitFrames[playerIndex] > 0)
        return REPLAY_HIT_ENTITY;

    return REPLAY_PLAYER_ENTITIES[playerIndex];
}

// Cuerpo del mago para los impactos, medido en los .glb de los magos (1,51 de alto,
// 0,48 de fondo).  
constexpr float MAGE_BODY_RADIUS = 0.5f;
constexpr float MAGE_BODY_HEIGHT = 1.5f;

// El replay dibuja al mago con los pies en el suelo, sea cual sea la "y" de su posicion
static glm::vec3 feetPositionOf(const glm::vec3& position) {
    return glm::vec3(position.x, GROUND_HEIGHT, position.z);
}

// Cilindro de pie sobre el suelo: los magos todavia no vuelan,
// asi que va del suelo a la cabeza sea cual sea la "y" de su posicion
static CylinderCollider colliderOf( const Personaje& player)
{
    const glm::vec3 position = player.getPosicion();
    const float halfHeight = MAGE_BODY_HEIGHT * 0.5f;
    return {
        glm::vec3(position.x, GROUND_HEIGHT + halfHeight, position.z),
        MAGE_BODY_RADIUS,
        halfHeight
    };
}

static Vector3 readPosition(
    const json& player)
{
    const json& position =
        player.at("position");

    return Vector3(
        position.at(0).get<float>(),
        position.at(1).get<float>(),
        position.at(2).get<float>()
    );
}

// La IA guarda en la rotacion el vector hacia donde mira, no angulos.
// El replay quiere el giro en Y en radianes, con 0 mirando a +Z
static float yawOf(
    const Vector3& facingDirection)
{
    return std::atan2(
        facingDirection.x,
        facingDirection.z
    );
}

static float pitchOf(
    const Vector3& direction)
{
    const float horiz = std::sqrt(direction.x * direction.x + direction.z * direction.z);
    if (horiz < 0.0001f && std::abs(direction.y) < 0.0001f)
        return 0.0f;
    return std::atan2(-direction.y, horiz);
}


// [[x, y, z], [giroX, giroY, giroZ], "entidad"]
static json replayEntity(
    const Vector3& position,
    float yaw,
    const char* entityName)
{
    return json::array({
        json::array({
            position.x,
            position.y,
            position.z
        }),

        json::array({
            0.0f,
            yaw,
            0.0f
        }),

        entityName
        });
}

static json replaySpellEntity(
    const Vector3& position,
    float pitch,
    float yaw,
    const char* entityName)
{
    return json::array({
        json::array({
            position.x,
            position.y,
            position.z
        }),

        json::array({
            pitch,
            yaw,
            0.0f
        }),

        entityName
        });
}

void CombatSimulation::readMapLimits(const std::filesystem::path& mapFile) {
    const json mapConfig = readJsonFile(mapFile);

    // Radio
    if (!mapConfig.contains("arenaRadius"))
        throw std::runtime_error(mapFile.string() + ": falta \"arenaRadius\" (radio del circulo de combate)");
    m_arenaRadius = mapConfig.at("arenaRadius").get<float>();
}

void CombatSimulation::loadObstacles(const std::filesystem::path& mapFile, const std::filesystem::path& assetsFile)
{
    const json mapConfig = readJsonFile(mapFile);
    const json assets = readJsonFile(assetsFile);

    for (const auto& [entityName, entity] : mapConfig.at("entities").items())
    {
        const std::string assetName = entity.at("asset").get<std::string>();
        if (!assets.contains(assetName))
            throw std::runtime_error(mapFile.string() + ": la entidad \"" + entityName + "\" usa el asset \""
                + assetName + "\", que no esta en " + assetsFile.string());

        const json& asset = assets.at(assetName);
        const bool blocksMovement = asset.contains("collider");   // verificar si tienen colision o no
        if (blocksMovement) {
            m_obstacles.push_back(obstacleCylinder(entity, asset.at("collider")));
        }
    }
}

// Particulas del ambiente (niebla, polen, hojas) segun el combate y el mapa
void CombatSimulation::setupAmbientParticles(const json& config)
{
    if (m_ambiente) return;   // la demostracion del ambiente (--prueba-ambiente) ya lo ha creado en el constructor
    const auto ruta = mapDataPath();
    std::ifstream mapa(ruta);
    if (!mapa) throw std::runtime_error("no se puede abrir " + ruta.string());
    const auto ambiente = bm::particles::ConfiguracionAmbiente::leer(config, json::parse(mapa));
    m_particulas = bm::particles::GestorParticulasLogica(ambiente.activa()
        ? bm::particles::presets::makeAmbientCombatCatalog() : bm::particles::presets::makeCombatCatalog());
    if (ambiente.activa()) {
        ambiente.aplicar(m_ambiente.emplace(m_particulas));
    }
}

void CombatSimulation::setup(const std::filesystem::path& combatConfigFile, RecordingMode recordingMode)
{
    m_recordingMode = recordingMode;
    const json config = readJsonFile(combatConfigFile);
    if (isRecordingReplay()) {
        setupAmbientParticles(config);
        connectParticleEffects();
    }

    // antes que la IA:
    // connectOpponents le pasa el catalogo
    readSpells(m_spells);
    readCards(m_spells);
    const auto mapFile = mapDataPath();
    readMapLimits(mapFile);
    loadObstacles(mapFile, dataPath("db/assets.json"));
    createPlayers(config, combatConfigFile);
    connectOpponents();
    applyControllerChoices();
    m_hitFrames.assign(m_players.size(), 0);
    m_playerReplayStates.resize(m_players.size());
    m_playerVelocities.assign(m_players.size(), glm::vec3(0.0f));
    if (isRecordingReplay())
    {
        loadPlayerVisuals();   // carga los .glb con Assimp: al entrenar, miles de combates no los necesitan
        recordFrame();
    }
}

void CombatSimulation::loadPlayerVisuals() {
    std::ifstream entitiesFile(dataPath("db/entities.json"));
    std::ifstream assetsFile(dataPath("db/assets.json"));
    const auto entities = json::parse(entitiesFile);
    const auto assets = json::parse(assetsFile);
    for (size_t i = 0; i < m_playerReplayStates.size(); ++i) {
        auto& state = m_playerReplayStates[i];
        state.model = m_players[i]->getModel();
        const auto& entity = entities.at(REPLAY_PLAYER_ENTITIES[i]);
        auto selected = assets.find(state.model);
        if (selected == assets.end() || selected->value("type", "") != "skinned" ||
            !std::filesystem::exists(dataPath(selected->at("path").get<std::string>()))) {
            state.model.clear();
            selected = assets.find(entity.at("asset").get<std::string>());
        }
        const auto& asset = selected == assets.end() ? assets.at(entity.at("asset").get<std::string>()) : *selected;
        if (asset.value("type", "") != "skinned") continue;
        const auto file = dataPath(asset.at("path").get<std::string>());
        // El simulador tambien se puede ejecutar sin el paquete de modelos.
        if (!std::filesystem::exists(file)) continue;
        const auto model = std::make_shared<const bm::anim::ImportedModel>(bm::anim::AssimpModelLoader::load(file));
        const auto aliases = asset.value("animations", json::object());
        state.wand = bm::anim::WandCastPose::find(model, aliases.value("cast", "cast"));
        state.death = bm::anim::DeathAshPose::find(model, aliases.value("death", "death"));
        state.pisadas = bm::particles::PisadasAnimadas::leer(model, aliases.value("move", "move"));
        const auto& scale = entity.at("scale");
        state.scale = {scale.at(0).get<float>(), scale.at(1).get<float>(), scale.at(2).get<float>()};
    }
}

void CombatSimulation::recordEnding()
{
    constexpr float ENDING_SECONDS = 4.0f;

    const int endingTicks =
        static_cast<int>(
            ENDING_SECONDS *
            TICKS_PER_SECOND
            );

    // Para que no se vean una vez haya muerto un personaje
    m_spells.emptySpells();

    for (
        int endingTick = 0;
        endingTick < endingTicks;
        ++endingTick)
    {
        countDownHitEffects();
        recordFrame(true);
    }
}

// Los hechizos salen a ~2 m de quien los lanza (radio + radio del hechizo + castMargin, personaje.cpp).
// Mas cerca, el rival queda detras del punto de salida y no le da: la IA aprendio a pegarse para sobrevivir
constexpr float MIN_DISTANCE_BETWEEN_PLAYERS = 6.0f;

// Si dos magos vivos estan mas cerca que eso, cada uno retrocede la mitad de lo que sobra
void CombatSimulation::keepPlayersApart() {
    for (size_t first = 0; first < m_players.size(); ++first) {
        for (size_t second = first + 1; second < m_players.size(); ++second) {
            Personaje& playerA = *m_players[first];
            Personaje& playerB = *m_players[second];
            const bool areBothAlive = playerA.getVida() > 0.0f && playerB.getVida() > 0.0f;
            if (!areBothAlive) continue;

            const glm::vec3 offset = playerB.getPosicion() - playerA.getPosicion();
            glm::vec2 groundOffset(offset.x, offset.z);   // la altura no cuenta, como en keepPlayersInsideArena
            const float distance = glm::length(groundOffset);
            if (distance >= MIN_DISTANCE_BETWEEN_PLAYERS) continue;

            const bool areOnSameSpot = distance < 0.0001f;
            const glm::vec2 awayFromA = areOnSameSpot ? glm::vec2(1.0f, 0.0f) : groundOffset / distance;
            const float halfOverlap = (MIN_DISTANCE_BETWEEN_PLAYERS - distance) * 0.5f;
            const glm::vec3 push(awayFromA.x * halfOverlap, 0.0f, awayFromA.y * halfOverlap);
            playerA.setPosicion(playerA.getPosicion() - push);
            playerB.setPosicion(playerB.getPosicion() + push);
        }
    }
}

// Si un mago sale del circulo de combate, vuelve al borde en la misma direccion.
// El centro de la arena es el origen y la altura no cuenta, ya que de momento no pueden volar.
void CombatSimulation::keepPlayersInsideArena() {
    for (const std::unique_ptr<Personaje>& player : m_players) {
        const glm::vec3 position = player->getPosicion();
        const glm::vec2 offsetFromCenter(position.x, position.z);
        const float distanceFromCenter = glm::length(offsetFromCenter);
        const float maxDistanceFromCenter = m_arenaRadius - player->getRadio();   // el cuerpo entero dentro

        const bool isOutsideArena = distanceFromCenter > maxDistanceFromCenter;

        if (isOutsideArena) {
            const glm::vec2 pointOnEdge = offsetFromCenter / distanceFromCenter * maxDistanceFromCenter;
            player->setPosicion(glm::vec3(pointOnEdge.x, position.y, pointOnEdge.y));
        }
    }
}

// Si la IA mete a un mago en una columna o un arbol, sale por el lado mas cercano
void CombatSimulation::keepPlayersOutOfObstacles() {
    for (const std::unique_ptr<Personaje>& player : m_players) {
        for (const CylinderCollider& obstacle : m_obstacles) {
            const CollisionInfo info = m_collisionManager.getCollisionInfo(obstacle, colliderOf(*player));
            if (info.collision) {
                player->setPosicion(player->getPosicion() + info.normal * info.penetration);
            }
        }
    }
}

// Ningun obstaculo corta el segmento entre los dos puntos
bool CombatSimulation::hasLineOfSight(const glm::vec3& from, const glm::vec3& to) const
{
    for (const CylinderCollider& obstacle : m_obstacles)
    {
        if (m_collisionManager.segmentHitsCylinder(from, to, obstacle)) return false;
    }
    return true;
}

static json readJsonFile(const std::filesystem::path& file)
{
    std::ifstream in(file);
    if (!in) throw std::runtime_error("no se puede abrir " + file.string());
    return json::parse(in);
}

// Los modelos estan apoyados en y = 0 y su "collider" esta medido a escala 1 (db/assets.json):
// se escala con la entidad y se sube media altura para que el cilindro empiece en el suelo.
// Si la escala en x y en z es distinta se toma la mayor, para que no quede ningun trozo fuera.
static CylinderCollider obstacleCylinder(const json& entity, const json& collider)
{
    const json& scale = entity.at("scale");
    const json& position = entity.at("position");
    const float horizontalScale = std::max(scale.at(0).get<float>(), scale.at(2).get<float>());
    const float height = collider.at("height").get<float>() * scale.at(1).get<float>();
    const glm::vec3 base(position.at(0).get<float>(), position.at(1).get<float>(), position.at(2).get<float>());
    return {
        base + glm::vec3(0.0f, height * 0.5f, 0.0f),
        collider.at("radius").get<float>() * horizontalScale,
        height * 0.5f
    };
}

std::vector<glm::vec3> CombatSimulation::playerPositions() const
{
    std::vector<glm::vec3> positions;
    for (const std::unique_ptr<Personaje>& player : m_players)
        positions.push_back(player->getPosicion());
    return positions;
}

// Con los empujones de obstaculos y borde incluidos: es lo que el mago se ha movido de verdad
void CombatSimulation::updatePlayerVelocities(const std::vector<glm::vec3>& positionsBeforeMoving)
{
    for (size_t playerIndex = 0; playerIndex < m_players.size(); ++playerIndex)
        m_playerVelocities[playerIndex] = (m_players[playerIndex]->getPosicion() - positionsBeforeMoving[playerIndex]) / SECONDS_PER_TICK;
}

float CombatSimulation::getRemainingTimeFraction() const
{
    return std::max(0.0f, 1.0f - static_cast<float>(m_tick) / m_maxTicks);
}

void CombatSimulation::step()
{
    // Homing: el gestor necesita saber dónde están los magos vivos antes de que disparen
    m_spells.limpiarObjetivos();
    for (const std::unique_ptr<Personaje>& player : m_players) {
        if (player->getVida() > 0.0f) m_spells.setPosicionObjetivo(player->getId(), player->getPosicion());
    }

    const std::vector<glm::vec3> positionsBeforeMoving = playerPositions();
    for (const std::unique_ptr<Personaje>& player : m_players)
    {
        // la IA decide y mueve al jugador
        player->update(SECONDS_PER_TICK);
    }

    keepPlayersApart();            // antes que obstaculos y arena: esos limites mandan si chocan
    keepPlayersOutOfObstacles();
    keepPlayersInsideArena();
    updatePlayerVelocities(positionsBeforeMoving);

    // mueve los hechizos en vuelo
    m_spells.update(SECONDS_PER_TICK);

    applySpellHits();
    applyZoneDamage();
    applyCasterEffects();

    ++m_tick;

    if (isRecordingReplay()) recordFrame();

    countDownHitEffects();
}

constexpr const char* STATE_MACHINE_CONTROLLER = "fsm";
constexpr const char* TRAINED_POLICY_CONTROLLER = "rl";
constexpr const char* TRAINED_HERE_CONTROLLER = "train";

// "controller" es opcional: sin el juega la maquina de estados, y el combat.json que escribe el formulario sigue valiendo
static ControllerChoice readControllerChoice(const json& player, const std::string& playerName,
    const std::filesystem::path& combatConfigFile)
{
    const std::string controllerName = player.value("controller", std::string(STATE_MACHINE_CONTROLLER));
    if (controllerName == STATE_MACHINE_CONTROLLER)
        return {};
    if (controllerName == TRAINED_HERE_CONTROLLER)
        return { ControllerType::NewlyTrainedPolicy,{} };

    const std::string whereInFile = combatConfigFile.string() + ", " + playerName;
    if (controllerName != TRAINED_POLICY_CONTROLLER)
        throw std::runtime_error(whereInFile + ": \"controller\" vale \"" + controllerName
            + "\"; se esperaba \"fsm\", \"rl\" o \"train\"");
    if (!player.contains("policyFile"))
        throw std::runtime_error(whereInFile + ": con \"controller\": \"rl\" hace falta \"policyFile\"");

    const std::filesystem::path policyFile = dataPath(player.at("policyFile").get<std::string>());
    if (!std::filesystem::exists(policyFile))
        throw std::runtime_error(whereInFile + ": \"policyFile\" " + policyFile.string() + " no existe");

    return { ControllerType::TrainedPolicy, policyFile };
}

// Cartas de la evolucion; cuerpo (mana, recargas, dispersion) de la primera varita del mago en el JSON, o el de por defecto
static Varita evolvedWand(const json& player, size_t wandIndex, const std::vector<int>& cardIds)
{
    const json wands = player.value("wands", json::array());
    const json firstWand = wands.empty() ? json::object() : wands[0];
    const int capacity = (std::max)(firstWand.value("capacidad", 4), static_cast<int>(cardIds.size()));
    Varita wand("Varita IA " + std::to_string(wandIndex + 1),
        firstWand.value("castDelay", 0.2f),
        firstWand.value("rechargeTime", 0.8f),
        firstWand.value("manaMax", 100.0f),
        firstWand.value("recargaMana", 15.0f),
        capacity,
        firstWand.value("dispersion", 2.0f));
    wand.setRanuras(cardIds);
    return wand;
}

void CombatSimulation::createPlayers(const json& config, const std::filesystem::path& combatConfigFile) {
    for (const auto& namedPlayer : config.at("players").items())   // player_1, player_2 (nlohmann los ordena)
    {
        const std::string& playerName = namedPlayer.key();
        const json& player = namedPlayer.value();
        const size_t playerIndex = m_players.size();   // el indice que tendra este mago en m_players
        std::vector<Varita> playerWands;
        const auto evolvedWands = m_evolvedWandCardsByPlayer.find(playerName);
        if (evolvedWands != m_evolvedWandCardsByPlayer.end()) {
            const std::string whereInFile = combatConfigFile.string() + ", " + playerName + ", varitas generadas por IA";
            const std::vector<std::vector<std::string>>& wandsCards = evolvedWands->second;
            for (size_t wandIndex = 0; wandIndex < wandsCards.size(); ++wandIndex)
                playerWands.push_back(evolvedWand(player, wandIndex, readCardIds(wandsCards[wandIndex], whereInFile)));
        }
        else {   // sin varitas evolucionadas (tambien al entrenar con aiWands): las del JSON
            const json& wands = player.at("wands");
            for (size_t wandIndex = 0; wandIndex < wands.size(); ++wandIndex)
            {
                const json& wand = wands[wandIndex];
                const int wandCapacity = wand.value("capacidad", 4);
                Varita v(wand.value("nombre", "Varita"),
                    wand.value("castDelay", 0.2f),
                    wand.value("rechargeTime", 0.8f),
                    wand.value("manaMax", 100.0f),
                    wand.value("recargaMana", 15.0f),
                    wandCapacity,
                    wand.value("dispersion", 2.0f));

                const std::string whereInFile = combatConfigFile.string() + ", " + playerName +
                    ", varita \"" + wand.value("nombre", "Varita") + "\"";
                const bool isFirstWand = wandIndex == 0;
                const std::vector<std::string> cardNames = cardNamesForWand(playerIndex, isFirstWand,
                    wand.at("ranuras").get<std::vector<std::string>>(), wandCapacity, whereInFile);
                v.setRanuras(readCardIds(cardNames, whereInFile));
                playerWands.push_back(v);
            }
        }
        m_players.push_back(std::make_unique<Personaje>(m_ids.nuevo(), readPosition(player), 1.0f, &m_spells, playerWands));
        const std::string playerType = player.value("type", "sphere");
        const auto model = player.find("model");
        const std::string playerModel = model != player.end() && model->is_string()
            ? model->get<std::string>() : playerType;
        if (!m_players.back()->cargarDesdeJson(dataPath("db/players.json").string(), playerType))
            throw std::runtime_error(combatConfigFile.string() + ": tipo de mago desconocido \"" + playerType + "\"");
        m_players.back()->setModel(playerModel);

        if (isRecordingReplay()) {   // en modo rapido, ni particulas ni mensajes en consola
            m_players.back()->setObservadorVida([this](const Personaje& personaje, float vidaAnterior, EntityId fuente, RitmoDanio ritmo) {
                notificarVida(personaje, vidaAnterior, fuente, ritmo);
            });
        }
        m_players.back()->setMostrarMensajes(isRecordingReplay());
        m_controllerChoices.push_back(isRecordingReplay()
            ? readControllerChoice(player, playerName, combatConfigFile)
            : ControllerChoice{});
    }

    if (m_players.size() != PLAYERS_IN_1V1)
    {
        throw std::runtime_error(
            combatConfigFile.string() +
            ": se esperaban 2 jugadores y hay " +
            std::to_string(
                m_players.size()
            )
        );
    }
}


// 1v1: la IA de cada jugador persigue al otro
// 1v1: la IA de cada jugador persigue al otro
void CombatSimulation::connectOpponents()
{
    for (size_t playerIndex = 0; playerIndex < m_players.size(); ++playerIndex)
    {
        Personaje* opponent = m_players[opponentIndexOf(playerIndex)].get();
        auto stateMachine = std::make_unique<ControladorMaquinaEstados>(opponent);
        stateMachine->cargarCatalogoDesdeGestor(m_spells);   // sin catalogo la IA no lanza y solo huye
        m_players[playerIndex]->setControlador(stateMachine.get());
        m_controllers.push_back(std::move(stateMachine));
    }
}

TacticController& CombatSimulation::useTacticController(size_t playerIndex)
{
    auto tacticController = std::make_unique<TacticController>(*this, playerIndex);
    TacticController& controller = *tacticController;
    replaceController(playerIndex, std::move(tacticController));
    return controller;
}

void CombatSimulation::usePolicyController(size_t playerIndex, std::shared_ptr<const PolicyWeights> policy, int ticksPerDecision)
{
    replaceController(playerIndex, std::make_unique<PolicyController>(*this, playerIndex, std::move(policy), ticksPerDecision));
}

// Despues de connectOpponents: los magos "rl" y "train" cambian la maquina de estados por una red
void CombatSimulation::applyControllerChoices()
{
    for (size_t playerIndex = 0; playerIndex < m_players.size(); ++playerIndex)
    {
        const ControllerChoice& choice = m_controllerChoices[playerIndex];
        if (choice.type == ControllerType::StateMachine) continue;

        const std::filesystem::path policyFile = policyFileFor(choice);
        const int ticksPerDecision = ticksPerDecisionOf(policyFile);   // al ritmo con el que se entreno esa red
        usePolicyController(playerIndex, std::make_shared<const PolicyWeights>(policyFile), ticksPerDecision);
        if (isRecordingReplay())
            std::cout << "[IA] jugador " << m_players[playerIndex]->getId() << ": red " << policyFile.string()
            << ", decide cada " << ticksPerDecision << " ticks\n";
    }
}

std::filesystem::path CombatSimulation::policyFileFor(const ControllerChoice& choice) const
{
    if (choice.type == ControllerType::TrainedPolicy)
        return choice.policyFile;
    if (!m_newlyTrainedPolicyFile)
        throw std::runtime_error("un mago con \"controller\": \"train\" juega sin haber entrenado antes un modelo");
    return *m_newlyTrainedPolicyFile;
}

void CombatSimulation::replaceController(size_t playerIndex, std::unique_ptr<ControladorPersonaje> controller)
{
    m_players[playerIndex]->setControlador(controller.get());
    m_controllers[playerIndex] = std::move(controller);   // aqui se borra el controlador de antes
}

size_t CombatSimulation::opponentIndexOf(
    size_t playerIndex) const
{
    return (
        playerIndex + 1
        ) % m_players.size();
}

// Hacia donde mira la explosion al dar a un mago: desde su eje hacia el hechizo.
// Si el hechizo le da justo en el eje, se usa la direccion contraria a su vuelo
constexpr float MIN_DIRECTION_LENGTH = 0.0001f;   // por debajo, un vector no se puede normalizar
constexpr float BOUNCE_ANIMATION_SECONDS = 0.40f;

static glm::vec3 impactNormalOnPlayer(const Hechizo& spell, const Personaje& player)
{
    const glm::vec3 offset = spell.getPosition() - player.getPosicion();
    const glm::vec3 horizontalOffset(offset.x, 0.0f, offset.z);
    if (glm::length(horizontalOffset) > MIN_DIRECTION_LENGTH) return glm::normalize(horizontalOffset);

    const glm::vec3 flightDirection = spell.getDirection();
    if (glm::length(flightDirection) > MIN_DIRECTION_LENGTH) return -flightDirection;
    return glm::vec3(0.0f, 1.0f, 0.0f);
}

bool CombatSimulation::tryhitSurface(const std::unique_ptr<Hechizo>& spell) {
    const SphereCollider spellCollider{ spell->getPosition(), SPELL_HIT_RADIUS };
    const CollisionInfo groundHit = m_collisionManager.getGroundCollisionInfo(spellCollider, GROUND_HEIGHT);
    
    bool hit = groundHit.collision;

    if (hit)
        hitSurface(*spell, groundHit);
    
    return hit;
}

// Un hechizo choca como mucho con una cosa por tick: el primer choque corta la busqueda
void CombatSimulation::applySpellHits()
{
    for (const std::unique_ptr<Hechizo>& spell : m_spells.getActiveHechizos())
    {
        if (!spell->IsActive()) continue;
        tryReflectWithEnemyShield(*spell);   // si rebota sigue volando, ya como proyectil del dueno del escudo
        if (tryBlockWithEnemyFireWall(*spell)) continue;

        const bool hitPlayerOrObstacle = tryHitAnyPlayer(*spell) || tryHitAnyObstacle(*spell);
        if (!hitPlayerOrObstacle) tryhitSurface(spell);

        const bool keepsFlying = spell->IsActive();   // sigue en vuelo, o ha rebotado
        if (keepsFlying && isRecordingReplay()) m_efectosParticulas.actualizarHechizo(datosParticulas(*spell));
    }
}

// Un muro de fuego enemigo para el proyectil y lo destruye
// Un escudo enemigo (zona con "reflects") hace rebotar el proyectil, que pasa a ser del dueno del escudo
// y por tanto puede danar a quien lo lanzo
bool CombatSimulation::tryReflectWithEnemyShield(Hechizo& spell)
{
    const SphereCollider spellCollider{ spell.getPosition(), SPELL_HIT_RADIUS };
    int shieldOwner = -1;
    const CollisionInfo shieldHit = m_combat.detectarReflejoEscudoEnemigo(spellCollider, spell.getLanzador(), m_spells, shieldOwner);
    if (!shieldHit.collision) return false;

    m_spells.procesarReflejo(&spell, shieldHit.normal, shieldHit.penetration, shieldOwner);
    if (isRecordingReplay())
        std::cout << "[Escudo] " << spell.getName() << " rebota en el escudo del jugador " << shieldOwner << '\n';
    return true;
}

bool CombatSimulation::tryBlockWithEnemyFireWall(Hechizo& spell)
{
    const SphereCollider spellCollider{ spell.getPosition(), SPELL_HIT_RADIUS };
    const CollisionInfo wallHit = m_combat.detectarBloqueoMuroEnemigo(spellCollider, spell.getLanzador(), m_spells);
    if (!wallHit.collision) return false;

    const std::string spellName = spell.getName();
    const glm::vec3 hitPos = spell.getPosition() + wallHit.normal * (wallHit.penetration - SPELL_HIT_RADIUS);
    recordImpactVFX(spellName, hitPos, wallHit.normal, CombatManager::duracionImpactoVFX(spellName));
    m_spells.destroySpell(&spell);
    return true;
}

// Embudo: a una altura h sobre la punta, su radio es radioArriba * h / altura.
// La punta va en el suelo, igual que el cuerpo de colliderOf: el tornado nace a la "y" del mago (1 en el JSON),
// y medido desde ahi el embudo apenas mide 0,25 a la altura de la cabeza y no tocaria a nadie.
// Se mide en la parte mas alta del mago que queda dentro, que es donde el embudo es mas ancho
static bool isInsideTornado(const EfectoZona& zone, const Tornado& tornado, const CylinderCollider& body)
{
    const float tipHeight = GROUND_HEIGHT;
    const float feetAboveTip = body.center.y - body.halfHeight - tipHeight;
    const float headAboveTip = body.center.y + body.halfHeight - tipHeight;
    const bool overlapsVertically = headAboveTip >= 0.0f && feetAboveTip <= tornado.altura;
    if (!overlapsVertically) return false;

    const float highestPointInside = std::min(headAboveTip, tornado.altura);
    const float funnelRadius = tornado.radioArriba * zone.escalaActual() * highestPointInside / tornado.altura;
    const float horizontalDistance = glm::length(glm::vec2(body.center.x - zone.posicion.x, body.center.z - zone.posicion.z));
    return horizontalDistance <= funnelRadius + body.radius;
}

// La caja crece de ancho y de largo como en CombatManager::detectarBloqueoMuroEnemigo
bool CombatSimulation::isTouchingZone(const EfectoZona& zone, const Personaje& player)
{
    const CylinderCollider body = colliderOf(player);
    const float scale = zone.escalaActual();
    if (const Esfera* sphere = std::get_if<Esfera>(&zone.datos.forma))
        return m_collisionManager.checkCollision(SphereCollider{ zone.posicion, sphere->radio * scale }, body);
    if (const Caja* box = std::get_if<Caja>(&zone.datos.forma))
        return m_collisionManager.checkCollision(
            BoxZoneCollider{ zone.posicion, zone.direccion, box->ancho * scale, box->alto, box->largo * scale }, body);
    if (const Cono* cone = std::get_if<Cono>(&zone.datos.forma))
        return m_collisionManager.checkCollision(
            ConeCollider{ zone.posicion, zone.direccion, cone->alcance * scale, cone->angulo, cone->altura }, body);
    if (const Tornado* tornado = std::get_if<Tornado>(&zone.datos.forma))
        return isInsideTornado(zone, *tornado, body);
    return false;
}

// Con las reglas de dano de CombatManager (crearDamage: el fisico pega un 25 % mas).
// Solo el golpe unico enseña el modelo "hit": en una zona periodica el mago parpadearia sin parar
void CombatSimulation::damageFromZone(const EfectoZona& zone, size_t playerIndex)
{
    Personaje& player = *m_players[playerIndex];
    SpellDefinitionComponent definition = m_spells.getCatalogoHechizos().at(zone.carga.idHechizo).definition;
    definition.damage = zone.carga.dano;   // ya con los modificadores de la varita
    const Damage zoneDamage = m_combat.crearDamage(definition);
    const float damage = zoneDamage.getAmount();
    const bool hitsPeriodically = zone.datos.intervaloDano > 0.0f;
    m_combat.aplicarDamage(zoneDamage, player, INVALID_ENTITY, hitsPeriodically ? RitmoDanio::Periodico : RitmoDanio::Directo);
    if (!hitsPeriodically) m_hitFrames[playerIndex] = HIT_EFFECT_FRAMES;
    ++m_hitsLandedByCaster[zone.idLanzador];
    if (isRecordingReplay())
        std::cout << "[Zona] " << definition.name << " dana al jugador " << player.getId() << ": " << damage << '\n';
}

// Las zonas activas danan a los rivales que tocan: una vez a cada mago,
// o a todos los que esten dentro cada intervaloDano segundos
void CombatSimulation::applyZoneDamage()
{
    for (EfectoZona& zone : m_spells.getEfectosZona())
    {
        const bool hurts = zone.carga.dano > 0.0f;   // arcane_shield no hace dano: solo refleja
        if (!hurts) continue;
        const bool hitsPeriodically = zone.datos.intervaloDano > 0.0f;
        const bool isTimeToHit = !hitsPeriodically || zone.tiempo >= zone.proximoGolpe;
        if (!isTimeToHit) continue;

        for (size_t playerIndex = 0; playerIndex < m_players.size(); ++playerIndex)
        {
            const Personaje& player = *m_players[playerIndex];
            const bool isTarget = isAlive(player) && player.getId() != zone.idLanzador;
            if (!isTarget) continue;
            if (!hitsPeriodically && zone.haGolpeado(player.getId())) continue;
            if (!isTouchingZone(zone, player)) continue;

            damageFromZone(zone, playerIndex);
            if (!hitsPeriodically) zone.marcarGolpeado(player.getId());
        }
        if (hitsPeriodically) zone.proximoGolpe += zone.datos.intervaloDano;
    }
}

// Hechizos que el mago se lanza a si mismo (healing, self_heal): dano negativo = cura.
// Se vacian cada tick para que una cura no se aplique dos veces
void CombatSimulation::applyCasterEffects()
{
    for (const EfectoSobreLanzador& effect : m_spells.getEfectosSobreLanzador())
    {
        const bool heals = effect.carga.dano < 0.0f;
        if (!heals) continue;
        for (const std::unique_ptr<Personaje>& player : m_players)
        {
            if (player->getId() != effect.idLanzador) continue;
            const float healing = -effect.carga.dano;
            player->aumentarVida(healing);
            if (isRecordingReplay())
                std::cout << "[Cura] jugador " << player->getId() << " se cura " << healing
                << ", vida " << player->getVida() << '\n';
        }
    }
    m_spells.limpiarEfectosSobreLanzador();
}

// Las zonas se dibujan con los modelos provisionales de PruebaHechizos (ZonaReplay.h).
// El meteorito ya dibuja su explosion en IceLanceVFX, y el tornado va con la punta
// en el suelo, igual que su dano (isInsideTornado)
void CombatSimulation::recordZoneEntities(json& frame) const
{
    for (const EfectoZona& zone : m_spells.getEfectosZona())
    {
        const std::string& spellName = m_spells.getCatalogoHechizos().at(zone.carga.idHechizo).definition.name;
        if (spellName == "meteor") continue;
        EfectoZona drawnZone = zone;
        if (std::holds_alternative<Tornado>(zone.datos.forma)) drawnZone.posicion.y = GROUND_HEIGHT;
        const ZonaReplay entity = entidadDeZona(drawnZone, m_spells);
        const float yaw = entity.giroX != 0.0f ? 0.0f : yawOf(zone.direccion);   // con giro en X el cono es simetrico
        frame.push_back(replaySpellEntity(entity.posicion, entity.giroX, yaw, entity.nombre.c_str()));
    }
}

// pushOutOfCircle da penetration = radio del obstaculo + SPELL_HIT_RADIUS - distancia al eje,
// asi que, si pasa de SPELL_HIT_RADIUS, el centro del hechizo esta dentro del obstaculo
static bool isSpellCenterInsideObstacle(const CollisionInfo& obstacleHit)
{
    return obstacleHit.penetration > SPELL_HIT_RADIUS;
}

// Normal horizontal contraria al vuelo: asi alChocarSuperficie lo ve acercarse y no lo ignora.
// Sin velocidad horizontal, se queda la normal que habia
static glm::vec3 normalAgainstFlight(const Hechizo& spell, const glm::vec3& currentNormal)
{
    const glm::vec3 velocity = spell.getVelocityVector();
    const glm::vec3 horizontalVelocity(velocity.x, 0.0f, velocity.z);
    if (glm::length(horizontalVelocity) <= MIN_DIRECTION_LENGTH) return currentNormal;
    return -glm::normalize(horizontalVelocity);
}

// Un hechizo choca como mucho con un obstaculo por tick
bool CombatSimulation::tryHitAnyObstacle(Hechizo& spell)
{
    const SphereCollider spellCollider{ spell.getPosition(), SPELL_HIT_RADIUS };
    for (const CylinderCollider& obstacle : m_obstacles)
    {
        CollisionInfo obstacleHit = m_collisionManager.getCollisionInfo(obstacle, spellCollider);
        if (!obstacleHit.collision) continue;

        // Nace dentro cuando el mago esta pegado al obstaculo. Si su centro ya ha pasado el eje,
        // la normal apunta hacia donde vuela y alChocarSuperficie lo dejaria salir por el otro lado
        if (isSpellCenterInsideObstacle(obstacleHit))
            obstacleHit.normal = normalAgainstFlight(spell, obstacleHit.normal);

        hitSurface(spell, obstacleHit);
        return true;
    }
    return false;
}

// Suelo u obstaculo: el hechizo explota, o rebota si lleva rebote, y se apunta su animacion
void CombatSimulation::hitSurface(Hechizo& spell, const CollisionInfo& surfaceHit)
{
    const bool wasApproaching = glm::dot(spell.getVelocityVector(), surfaceHit.normal) < 0.0f;
    const glm::vec3 hitPos = spell.getPosition() + surfaceHit.normal * (surfaceHit.penetration - SPELL_HIT_RADIUS);
    const std::string spellName = spell.getName();   // copia: tras el choque el hechizo puede volver a la pool

    m_spells.procesarChoqueSuperficie(&spell, surfaceHit.normal, surfaceHit.penetration, hitPos);

    // Solo una animacion de rebote por rebote: rodando por el suelo tocaria en cada tick
    const bool wasDestroyed = !spell.IsActive();
    if (wasDestroyed)
    {
        recordImpactVFX(spellName, hitPos, surfaceHit.normal, CombatManager::duracionImpactoVFX(spellName));
    }
    else if (wasApproaching)
    {
        recordImpactVFX(spellName + "_bounce", hitPos, surfaceHit.normal, BOUNCE_ANIMATION_SECONDS);
    }
}

void CombatSimulation::recordImpactVFX(
    const std::string& type,
    const glm::vec3& position,
    const glm::vec3& normal,
    float duration)
{
    if (!isRecordingReplay()) return;   // las explosiones solo sirven para el replay
    const bool hasImpactAnimation = duration > 0.0f;   // duracionImpactoVFX da 0 a los hechizos sin explosion propia
    if (!hasImpactAnimation) return;
    m_replayImpacts.push_back({
        { "type", type },
        { "position", json::array({ position.x, position.y, position.z }) },
        { "normal", json::array({ normal.x, normal.y, normal.z }) },
        { "startTick", m_tick },
        { "duration", duration }
    });
}

int CombatSimulation::getHitsLandedBy(int casterId) const
{
    const auto found = m_hitsLandedByCaster.find(casterId);
    return found == m_hitsLandedByCaster.end() ? 0 : found->second;
}

// Los magos "train" juegan con la red recien entrenada; el ritmo sale de su policy_info.json
void CombatSimulation::useNewlyTrainedPolicy(const std::filesystem::path& policyFile)
{
    m_newlyTrainedPolicyFile = policyFile;
}

void CombatSimulation::useEvolvedWands(const std::string& playerName, std::vector<std::vector<std::string>> wandsCards)
{
    m_evolvedWandCardsByPlayer[playerName] = std::move(wandsCards);
}

// Un hechizo golpea como mucho a un mago y desaparece
bool CombatSimulation::tryHitAnyPlayer(Hechizo& spell)
{
    const SphereCollider spellCollider{ spell.getPosition(), SPELL_HIT_RADIUS };
    const SpellDefinitionComponent& definition = spell.getDefinition();

    for (size_t playerIndex = 0; playerIndex < m_players.size(); ++playerIndex)
    {
        Personaje& player = *m_players[playerIndex];
        const bool canBeHit = isAlive(player) && player.getId() != spell.getLanzador();
        if (!canBeHit) continue;
        if (!m_combat.procesarImpacto(spellCollider, colliderOf(player), definition, player, spell.getIdEntidad())) continue;

        m_hitFrames[playerIndex] = HIT_EFFECT_FRAMES;   // el golpeado se dibuja un momento con el modelo "hit"
        ++m_hitsLandedByCaster[spell.getLanzador()];

        const glm::vec3 hitNormal = impactNormalOnPlayer(spell, player);
        const glm::vec3 hitHeight(0.0f, spell.getPosition().y - player.getPosicion().y, 0.0f);
        const glm::vec3 hitPos = player.getPosicion() + hitHeight + hitNormal * MAGE_BODY_RADIUS;
        if (isRecordingReplay())
            m_efectosParticulas.alImpactarPersonaje({ datosParticulas(spell), hitPos, hitNormal, spell.getDirection(), player.getId() });
        recordImpactVFX(spell.getName(), hitPos, hitNormal, CombatManager::duracionImpactoVFX(spell.getName()));

        m_spells.destroySpell(&spell);
        return true;
    }
    return false;
}

size_t CombatSimulation::countAlivePlayers() const
{
    size_t alivePlayers = 0;

    for (
        const std::unique_ptr<Personaje>& player :
        m_players)
    {
        alivePlayers +=
            (size_t)isAlive(*player);
    }

    return alivePlayers;
}

bool CombatSimulation::isFinished() const
{
    const bool atMostOneStanding =
        countAlivePlayers() <= 1;

    const bool outOfTime = m_tick >= m_maxTicks;

    return
        atMostOneStanding ||
        outOfTime;
}

int CombatSimulation::getWinnerId() const
{
    if (countAlivePlayers() != 1)
    {
        return 0;
    }

    for (
        const std::unique_ptr<Personaje>& player :
        m_players)
    {
        if (isAlive(*player))
        {
            return player->getId();
        }
    }

    return 0;
}

void CombatSimulation::printResult() const
{
    std::cout
        << "[SIM] fin en el tick "
        << m_tick
        << " ("
        << (float)m_tick /
        TICKS_PER_SECOND
        << " s): ";

    const int winnerId =
        getWinnerId();

    if (winnerId == 0)
    {
        std::cout
            << "sin ganador\n";
    }
    else
    {
        std::cout
            << "gana el jugador "
            << winnerId
            << "\n";
    }
}

void CombatSimulation::recordFrame(bool ending) {
    json frame = json::array();
    const size_t frameIndex = m_replayFrames.size();

    for (size_t playerIndex = 0; playerIndex < m_players.size(); ++playerIndex) {
        const Personaje& player = *m_players[playerIndex];
        auto& state = m_playerReplayStates[playerIndex];
        const glm::vec3 position = player.getPosicion();
        const char* action = "idle";
        if (!isAlive(player)) action = "death";
        else if (m_hitFrames[playerIndex] > 0) action = "hit";
        else if (!ending && player.yaTieneEstado(EstadoPersonaje::CASTEANDO) &&
                 !player.yaTieneEstado(EstadoPersonaje::CONGELADO)) action = "cast";
        else if (frameIndex > 0 && position != state.position) action = "move";

        const glm::vec3 displacement = position - state.position;
        state.position = position;

        // El modelo se dibuja con los pies en el suelo; las particulas usan la misma transformacion
        const glm::vec3 drawnPosition = feetPositionOf(position);
        const float yaw = player.getRotacion().y;
        const Transform model{ drawnPosition, {0.0f, yaw, 0.0f}, state.scale };
        json entry = replayEntity(drawnPosition, yaw, replayEntityOfPlayer(playerIndex));
        auto animation = state.animation.record(player.getId(), REPLAY_PLAYER_ENTITIES[playerIndex],
            action, frameIndex, m_hitFrames[playerIndex] == HIT_EFFECT_FRAMES);
        if (!state.model.empty()) animation["model"] = state.model;
        entry.push_back(std::move(animation));
        frame.push_back(std::move(entry));
        if (!ending && state.pisadas && state.animation.action == "move") {
            const auto elapsed = frameIndex - state.animation.startFrame;
            m_efectosParticulas.actualizarPisadas(*state.pisadas, (double(elapsed) - 1.0) / TICKS_PER_SECOND,
                double(elapsed) / TICKS_PER_SECOND, model.toMatrix(), displacement, GROUND_HEIGHT);
        }

        if (m_efectosParticulas.tieneLanzamiento(player.getId())) {
            std::optional<bm::anim::WandTipPose> punta;
            if (state.wand && state.animation.action == "cast") {
                const double seconds = double(frameIndex - state.animation.startFrame) / TICKS_PER_SECOND;
                if (seconds < state.wand->durationSeconds()) {
                    // Misma transformacion y reloj que usa el replay para dibujar la malla.
                    punta = state.wand->sample(seconds, model.toMatrix());
                }
            }
            const bool castOcultoPorHit = state.wand && !ending && state.animation.action == "hit" &&
                player.yaTieneEstado(EstadoPersonaje::CASTEANDO) && !player.yaTieneEstado(EstadoPersonaje::CONGELADO);
            m_efectosParticulas.actualizarLanzamiento(player.getId(), frameIndex, punta, castOcultoPorHit);
        }
    }

    for (const std::unique_ptr<Hechizo>& spell : m_spells.getActiveHechizos()) {
        if (!spell->IsActive()) continue;
        json entry = replayEntity(spell->getPosition(), yawOf(spell->getDirection()), spell->getName().c_str());
        entry.push_back(json{ { "id", spell->getIdEntidad() } });
        frame.push_back(std::move(entry));
    }
    recordZoneEntities(frame);

    // El indice del replay tambien avanza durante recordEnding(), aunque m_tick no cambie.
    m_efectosParticulas.registrarDescargas();
    m_efectosParticulas.actualizarEfectosPersistentes(frameIndex);
    recordDeathAsh(frameIndex);
    m_efectosParticulas.registrarDanio(frameIndex);
    m_efectosParticulas.registrarCuraciones(frameIndex);
    if (m_ambiente) m_ambiente->actualizar(frameIndex);
    m_particleFrames.emplace_back();
    try {
        m_replayFrames.push_back(std::move(frame));
        m_particleFrames.back() = m_particulas.registrarFrame(frameIndex);
        if (m_ambiente) m_particleFrames.back().mist = m_ambiente->niebla();
    } catch (...) {
        if (m_replayFrames.size() > frameIndex) m_replayFrames.erase(frameIndex);
        m_particleFrames.pop_back();
        throw;
    }
}


void CombatSimulation::recordDeathAsh(std::size_t frameIndex) {
    for (std::size_t i = 0; i < m_players.size(); ++i) {
        const auto& player = *m_players[i];
        const auto id = player.getId();
        if (!m_efectosParticulas.tieneDesintegracion(id)) continue;
        auto& state = m_playerReplayStates[i];
        if (!state.death || state.animation.action != "death") {
            m_efectosParticulas.actualizarDesintegracionPersonaje(id, {}, true);
            continue;
        }

        const double seconds = double(frameIndex - state.animation.startFrame) / TICKS_PER_SECOND;
        const Transform model{feetPositionOf(state.position), {0.0f, player.getRotacion().y, 0.0f}, state.scale};
        const auto detached = state.death->detach(seconds, model.toMatrix());
        const bool finished = seconds >= state.death->durationSeconds();
        m_efectosParticulas.actualizarDesintegracionPersonaje(id, detached, finished);
        if (finished) state.death.reset();
    }
}

void CombatSimulation::countDownHitEffects()
{
    for (
        int& framesLeft :
        m_hitFrames)
    {
        if (framesLeft > 0)
        {
            --framesLeft;
        }
    }
}

// Como las claves de combat.json:
// "player_1", "player_2";
// "none" si no gana nadie
std::string CombatSimulation::describeWinner() const
{
    const int winnerId =
        getWinnerId();

    return winnerId == 0
        ? "none"
        : "player_" +
        std::to_string(
            winnerId
        );
}

void CombatSimulation::writeReplay(
    const std::filesystem::path& replayFile) const
{
    const json replay = {
        { "metadata",{
            { "version", REPLAY_FORMAT_VERSION },
            { "iterations", m_replayFrames.size() },
            { "winner", describeWinner() },
            { "ticksPerSecond", TICKS_PER_SECOND },
            { "rotationOrder", "XYZ" },
            { "rotationUnit", "radians" } } },
        { "frames", m_replayFrames },
        { "particleStyles", bm::particles::particleJson::escribirEstilos(m_particulas.estilos()) },
        { "particleFrames", bm::particles::particleJson::escribirFrames(m_particleFrames) }, { "impacts", m_replayImpacts } };

    std::ofstream out(
        replayFile
    );

    if (!out)
    {
        throw std::runtime_error(
            "no se puede escribir " +
            replayFile.string()
        );
    }

    // sin sangrado:
    // con cientos de frames, sangrado
    // ocuparia varias veces mas
    out << replay.dump();

    std::cout
        << "[SIM] replay escrito en "
        << replayFile.string()
        << ": "
        << m_replayFrames.size()
        << " frames\n";
}

static const char* describeAIState(
    EstadoIA state)
{
    switch (state)
    {
    case EstadoIA::ESPERANDO:
        return "esperando";

    case EstadoIA::PERSIGUIENDO:
        return "persiguiendo";

    case EstadoIA::ATACANDO:
        return "atacando";

    case EstadoIA::HUYENDO:
        return "huyendo";
    }

    return "desconocido";
}

// La maquina de estados dice en que estado esta; el controlador de tacticas no tiene estados
static const char* describeController(const ControladorPersonaje& controller)
{
    const auto* stateMachine = dynamic_cast<const ControladorMaquinaEstados*>(&controller);
    return stateMachine != nullptr ? describeAIState(stateMachine->getEstadoIA()) : "tacticas";
}
// getActiveHechizos devuelve toda la pool,
// tambien los inactivos:
// hay que filtrar
void CombatSimulation::printSpellsInFlight() const
{
    for (
        const std::unique_ptr<Hechizo>& spell :
        m_spells.getActiveHechizos())
    {
        if (!spell->IsActive())
        {
            continue;
        }

        const glm::vec3 position =
            spell->getPosition();

        std::cout
            << "      "
            << spell->getName()
            << " en ("
            << position.x
            << ", "
            << position.y
            << ", "
            << position.z
            << ")\n";
    }
}

void CombatSimulation::printState() const
{
    std::cout
        << "[SIM] tick "
        << m_tick
        << " ("
        << (float)m_tick /
        TICKS_PER_SECOND
        << " s)\n";

    for (
        size_t playerIndex = 0;
        playerIndex < m_players.size();
        ++playerIndex)
    {
        const Personaje& player =
            *m_players[playerIndex];

        const Vector3 position =
            player.getPosicion();

        std::cout
            << "      jugador "
            << player.getId()
            << " en ("
            << position.x
            << ", "
            << position.y
            << ", "
            << position.z
            << ")"
            << " vida "
            << player.getVida()
            << " mana "
            << player.getMana()
            << " IA "
            << describeController(*m_controllers[playerIndex])
            << "\n";
    }

    printSpellsInFlight();
}

void CombatSimulation::overrideWandCards(size_t playerIndex, std::vector<std::string> cardNames)
{
    m_wandCardOverrides[playerIndex] = std::move(cardNames);
}

// Solo cambia la primera varita: el genoma es la lista de cartas, y el cuerpo de la varita sigue siendo el del JSON
std::vector<std::string> CombatSimulation::cardNamesForWand(size_t playerIndex, bool isFirstWand,
    std::vector<std::string> cardsInFile, int wandCapacity, const std::string& whereInFile) const
{
    const auto foundOverride = m_wandCardOverrides.find(playerIndex);
    const bool hasEvolvedCards = isFirstWand && foundOverride != m_wandCardOverrides.end();
    if (!hasEvolvedCards)
        return cardsInFile;

    const std::vector<std::string>& evolvedCards = foundOverride->second;
    if (static_cast<int>(evolvedCards.size()) > wandCapacity)
        throw std::runtime_error(whereInFile + ": la varita evolucionada tiene " + std::to_string(evolvedCards.size()) +
            " cartas y la capacidad es " + std::to_string(wandCapacity));
    return evolvedCards;
}

std::vector<int> CombatSimulation::readCardIds(const std::vector<std::string>& cardNames, const std::string& whereInFile) const
{
    std::vector<int> cardIds;
    for (const std::string& cardName : cardNames)
    {
        const int cardId = m_spells.idPorNombre(cardName);   // hechizos (spells.json) y modificadores (cards.json)
        if (cardId < 0)
            throw std::runtime_error(whereInFile + ": carta desconocida \"" + cardName + "\"");
        cardIds.push_back(cardId);
    }
    return cardIds;
}
