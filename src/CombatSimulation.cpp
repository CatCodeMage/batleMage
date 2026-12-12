#include "CombatSimulation.h"
#include "Transform.h"
#include "sistema_particulas/logica/ConfiguracionAmbiente.h"
#include "sistema_particulas/logica/ParticleJson.h"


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


static CylinderCollider colliderOf(
    const Personaje& player)
{
    return {
        player.getPosicion(),
        player.getRadio(),
        player.getRadio()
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


void CombatSimulation::setup(
    const std::filesystem::path& combatConfigFile)
{
    std::ifstream in(combatConfigFile);
    if (!in) throw std::runtime_error("no se puede abrir " + combatConfigFile.string());
    const auto config = json::parse(in);
    if (!m_ambiente) {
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

    // antes que la IA:
    // connectOpponents le pasa el catalogo
    readSpells(m_spells);
    readCards(m_spells);    
    createPlayers(config, combatConfigFile);
    connectOpponents();
    m_hitFrames.assign(m_players.size(), 0);
    loadPlayerVisuals();
    recordFrame();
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


void CombatSimulation::step()
{
    // Homing: el gestor necesita saber dónde están los magos vivos antes de que disparen
    m_spells.limpiarObjetivos();
    for (const std::unique_ptr<Personaje>& player : m_players) {
        if (player->getVida() > 0.0f) m_spells.setPosicionObjetivo(player->getId(), player->getPosicion());
    }

    for ( const std::unique_ptr<Personaje>& player : m_players) {
        // la IA decide y mueve al jugador
        player->update(SECONDS_PER_TICK);
    }

    // mueve los hechizos en vuelo
    m_spells.update(SECONDS_PER_TICK);

    applySpellHits();

    ++m_tick;

    recordFrame();

    countDownHitEffects();
}

std::vector<Varita> CombatSimulation::createWands() {
    std::vector<Varita> aiWands;
    int numWands = 1 + rand() % 4;

    const auto& catalog = m_spells.getCatalogoHechizos();
    if (catalog.empty()) {
        return aiWands;
    }
    for (int i = 0; i < numWands; i++)
    {
        int capacity = 4 + rand() % 7;
        float totalMana = 0.0f;
        float totalCastDelay = 0.20f;
        float totalRecharge = 0.80f;
        float totalDispersion = 2.0f;
        std::vector<int> ranuras;

        for (int j = 0; j < capacity; j++)
        {
            int spellId = rand() % catalog.size();
            ranuras.push_back(spellId);

            const auto& def = catalog.at(spellId).definition;
            totalMana += def.cost;
        }

        Varita v("Varita " + std::to_string(i + 1), totalCastDelay, totalRecharge, totalMana, 15.0f, capacity, totalDispersion);

        v.setRanuras(ranuras);
        aiWands.push_back(v);
    }

    return aiWands;

}

void CombatSimulation::createPlayers(const json& config, const std::filesystem::path& combatConfigFile) {
    std::unordered_map<std::string, int> nameToId;
    for (const auto& [id, t] : m_spells.getCatalogoHechizos()) {
        nameToId[t.definition.name] = t.definition.id;
    }

    for (const json& player : config.at("players"))   // player_1, player_2 (nlohmann los ordena)
    {
        m_playerReplayStates.emplace_back();
        std::vector<Varita> playerWands;
        if (player.at("aiWands")) {
            playerWands = createWands(); // Generara varetes de forma random, caldria modificar-ho en un futur
        }
        else {
            //esperar a que player estigui completa
            for (const auto& wand : player.at("wands"))
            {
                Varita v(wand.value("nombre", "Varita"),
                    wand.value("castDelay", 0.2f),
                    wand.value("rechargeTime", 0.8f),
                    wand.value("manaMax", 100.0f),
                    wand.value("recargaMana", 15.0f),
                    wand.value("capacidad", 4),
                    wand.value("dispersion", 2.0f));

                std::vector<int> ranuras;
                for (const auto& cardName : wand.at("ranuras"))
                {
                    const std::string name = cardName.get<std::string>();
                    const int cardId = m_spells.idPorNombre(name);   // hechizos (spells.json) y modificadores (cards.json)
                    if (cardId < 0)
                        throw std::runtime_error(combatConfigFile.string() + ": carta desconocida \"" + name +
                            "\" en la varita \"" + wand.value("nombre", "Varita") + "\"");
                    ranuras.push_back(cardId);
                }

                v.setRanuras(ranuras);  
                playerWands.push_back(v);
            }
        }
        //m_players.back()->setGestorHechizos(&m_spells);   // el personaje crea sus propios hechizos al lanzar
        m_players.push_back(std::make_unique<Personaje>(m_ids.nuevo(), readPosition(player), 1.0f, &m_spells, playerWands));
        // TODO: Afegir més obj, de moment no es toca
        const std::string playerType = player.value("type", "sphere");
        const auto model = player.find("model");
        const std::string playerModel = model != player.end() && model->is_string()
            ? model->get<std::string>() : playerType;
        if (!m_players.back()->cargarDesdeJson(dataPath("db/players.json").string(), playerType))
            throw std::runtime_error(combatConfigFile.string() + ": tipo de mago desconocido \"" + playerType + "\"");
        m_players.back()->setObservadorVida([this](const Personaje& personaje, float vidaAnterior, EntityId fuente, RitmoDanio ritmo) {
            notificarVida(personaje, vidaAnterior, fuente, ritmo);
        });

        m_players.back()->setModel(playerModel);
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
void CombatSimulation::connectOpponents()
{
    for (
        size_t playerIndex = 0;
        playerIndex < m_players.size();
        ++playerIndex)
    {
        Personaje* opponent =
            m_players[
                opponentIndexOf(
                    playerIndex
                )
            ].get();

        m_controllers.push_back(
            std::make_unique<
            ControladorMaquinaEstados
            >(opponent)
        );

        m_players[playerIndex]->
            setControlador(
                m_controllers.back().get()
            );

        // sin catalogo la IA no tiene que lanzar
        // y solo huye
        m_controllers.back()->
            cargarCatalogoDesdeGestor(
                m_spells
            );
    }
}


size_t CombatSimulation::opponentIndexOf(
    size_t playerIndex) const
{
    return (
        playerIndex + 1
        ) % m_players.size();
}


void CombatSimulation::applySpellHits()
{
    for (
        const std::unique_ptr<Hechizo>& spell :
        m_spells.getActiveHechizos())
    {
        if (!spell->IsActive())
        {
            continue;
        }

        const SphereCollider spellCollider{
            spell->getPosition(),
            SPELL_HIT_RADIUS
        };

        // Comprobar primero si un muro de fuego enemigo bloquea y destruye el proyectil
        const CollisionInfo wallHit = m_combat.detectarBloqueoMuroEnemigo(
            spellCollider,
            spell->getLanzador(),
            m_spells);
        if (wallHit.collision)
        {
            const std::string spellName = spell->getName();
            const float fullDuration = CombatManager::duracionImpactoVFX(spellName);
            if (fullDuration > 0.0f)
            {
                const glm::vec3 hitPos = spell->getPosition() + wallHit.normal * (wallHit.penetration - SPELL_HIT_RADIUS);
                recordImpactVFX(spellName, hitPos, wallHit.normal, fullDuration);
            }
            m_spells.destroySpell(spell.get());
            continue;
        }

        // Comprobar impacto contra personajes
        if (tryHitAnyPlayer(*spell))
        {
            continue;
        }

        const CollisionInfo info =
            m_collisionManager.getGroundCollisionInfo(spellCollider, GROUND_HEIGHT);
        if (info.collision)
        {
            const bool wasApproaching = glm::dot(spell->getVelocityVector(), info.normal) < 0.0f;
            const glm::vec3 hitPos = spell->getPosition() + info.normal * (info.penetration - SPELL_HIT_RADIUS);
            const std::string spellName = spell->getName();

            m_spells.procesarChoqueSuperficie(spell.get(), info.normal, info.penetration, hitPos);

            const float fullDuration = CombatManager::duracionImpactoVFX(spellName);
            if (fullDuration > 0.0f)
            {
                if (!spell->IsActive())
                {
                    recordImpactVFX(spellName, hitPos, info.normal, fullDuration);
                }
                else if (wasApproaching)
                {
                    recordImpactVFX(spellName + "_bounce", hitPos, info.normal, 0.40f);
                }
            }
        }
        if (spell->IsActive()) m_efectosParticulas.actualizarHechizo(datosParticulas(*spell));
    }
}


void CombatSimulation::recordImpactVFX(
    const std::string& type,
    const glm::vec3& position,
    const glm::vec3& normal,
    float duration)
{
    m_replayImpacts.push_back({
        { "type", type },
        { "position", json::array({ position.x, position.y, position.z }) },
        { "normal", json::array({ normal.x, normal.y, normal.z }) },
        { "startTick", m_tick },
        { "duration", duration }
    });
}


// Un hechizo golpea como mucho a un mago y desaparece
bool CombatSimulation::tryHitAnyPlayer(
    Hechizo& spell)
{
    const SphereCollider spellCollider{
        spell.getPosition(),
        SPELL_HIT_RADIUS
    };

    const SpellDefinitionComponent& definition = spell.getDefinition();

    for (
        size_t playerIndex = 0;
        playerIndex < m_players.size();
        ++playerIndex)
    {
        Personaje& player =
            *m_players[playerIndex];

        if (!isAlive(player) || player.getId() == spell.getLanzador())
        {
            continue;
        }

        if (
            m_combat.procesarImpacto(
                spellCollider,
                colliderOf(player),
                definition,
                player,
                spell.getIdEntidad()))
        {
            // el golpeado se dibuja un momento
            // con el modelo "hit"
            m_hitFrames[playerIndex] =
                HIT_EFFECT_FRAMES;

            const auto datos = datosParticulas(spell);
            const glm::vec3 delta = datos.posicion - player.getPosicion();
            const glm::vec3 horiz(delta.x, 0.0f, delta.z);
            const glm::vec3 dir = datos.direccion;
            const glm::vec3 hitNormal = glm::length(horiz) > 0.0001f
                ? glm::normalize(horiz)
                : (glm::length(dir) > 0.0001f ? -dir : glm::vec3(0.0f, 1.0f, 0.0f));
            const glm::vec3 hitPos = player.getPosicion() + glm::vec3(0.0f, delta.y, 0.0f) + hitNormal * player.getRadio();
            m_efectosParticulas.alImpactarPersonaje({datos, hitPos, hitNormal, dir, player.getId()});

            const float fullDuration = CombatManager::duracionImpactoVFX(spell.getName());
            if (fullDuration > 0.0f) {
                recordImpactVFX(spell.getName(), hitPos, hitNormal, fullDuration);
            }

            m_spells.destroySpell(
                &spell
            );

            return true;
        }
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

    const bool outOfTime =
        m_tick >=
        MAX_COMBAT_SECONDS *
        TICKS_PER_SECOND;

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

        // Se conserva la entidad visual antigua para los personajes OBJ.
        const float yaw = player.getRotacion().y;
        json entry = replayEntity(position, yaw, replayEntityOfPlayer(playerIndex));
        auto animation = state.animation.record(player.getId(), REPLAY_PLAYER_ENTITIES[playerIndex],
            action, frameIndex, m_hitFrames[playerIndex] == HIT_EFFECT_FRAMES);
        if (!state.model.empty()) animation["model"] = state.model;
        entry.push_back(std::move(animation));
        frame.push_back(std::move(entry));
        if (!ending && state.pisadas && state.animation.action == "move") {
            const auto elapsed = frameIndex - state.animation.startFrame;
            const Transform model{position, {0.0f, yaw, 0.0f}, state.scale};
            m_efectosParticulas.actualizarPisadas(*state.pisadas, (double(elapsed) - 1.0) / TICKS_PER_SECOND,
                double(elapsed) / TICKS_PER_SECOND, model.toMatrix(), displacement, GROUND_HEIGHT);
        }

        if (m_efectosParticulas.tieneLanzamiento(player.getId())) {
            std::optional<bm::anim::WandTipPose> punta;
            if (state.wand && state.animation.action == "cast") {
                const double seconds = double(frameIndex - state.animation.startFrame) / TICKS_PER_SECOND;
                if (seconds < state.wand->durationSeconds()) {
                    // Misma transformacion y reloj que usa el replay para dibujar la malla.
                    const Transform model{position, {0.0f, yaw, 0.0f}, state.scale};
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
        const Transform model{state.position, {0.0f, player.getRotacion().y, 0.0f}, state.scale};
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
            << describeAIState(
                m_controllers[playerIndex]->
                getEstadoIA()
            )
            << "\n";
    }

    printSpellsInFlight();
}
