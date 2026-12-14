#include "PruebaHechizos.h"
#include "lanzadorHechizos.h"
#include "Paths.h"
#include "ZonaReplay.h"   // entidadDeZona: como se dibuja cada zona         // dataPath
#include <algorithm>
#include <cmath>

using json = nlohmann::json;

// =====================================================================
// CONFIGURACIÓN DE LA PRUEBA (cámbiala a tu gusto)
// =====================================================================
constexpr float DURACION_PRUEBA_S = 62.0f;   // segundos simulados
constexpr bool  MAGOS_INMORTALES = true;    // los golpes se ven y se cuentan, pero no matan
constexpr float ALTURA_SUELO = 0.0f;    // map.json: el suelo está en y = 0
constexpr float DESPLAZAMIENTO_Z_MAGOS = 15.0f;  // lejos de la roca central (0, 0, 0); entre las columnas (+-10, 10) y la roca norte (0, 18)
constexpr float DISTANCIA_MAGOS = 10.0f;   // los hechizos alcanzan 12-30 (velocidad x 3 s): en combat.json están a ~56
constexpr float AMPLITUD_BLANCO = 4.0f;    // escenario 4: cuánto se aparta el mago azul a cada lado
constexpr float PERIODO_BLANCO_S = 4.0f;   // escenario 4: segundos en ir y volver

// Ids de las cartas de prueba (no chocan con los de spells.json, 0..15)
constexpr int CARTA_MAS_DANO = 100;
constexpr int CARTA_REBOTE = 101;
constexpr int CARTA_ICE_LANCE_PARABOLICA = 102;
constexpr int CARTA_DOBLE = 200;
constexpr int CARTA_TRIPLE = 201;

// Igual que CombatSimulation, para que el replay sea compatible
constexpr size_t      POOL_HECHIZOS = 256;
constexpr float       SPELL_HIT_RADIUS = 0.5f;
constexpr int         HIT_EFFECT_FRAMES = static_cast<int>(PruebaHechizos::TICKS_PER_SECOND * 0.3f);
constexpr int         CAST_EFFECT_FRAMES = static_cast<int>(PruebaHechizos::TICKS_PER_SECOND * 0.3f);
constexpr const char* REPLAY_HIT_ENTITY = "hit";
constexpr const char* REPLAY_PLAYER_ENTITIES[] = { "player_red", "player_blue" };
constexpr const char* REPLAY_DEAD_ENTITIES[] = { "dead_red",   "dead_blue" };

// =====================================================================
// Ayudas
// =====================================================================
static bool isAlive(const Personaje& p) { return p.getVida() > 0.0f; }

static CylinderCollider colliderOf(const Personaje& p) {
    return { p.getPosicion(), p.getRadio(), p.getRadio() };
}

static float yawOf(const glm::vec3& dir) { return std::atan2(dir.x, dir.z); }

static float pitchOf(const glm::vec3& dir) {
    const float horiz = std::sqrt(dir.x * dir.x + dir.z * dir.z);
    if (horiz < 0.0001f && std::abs(dir.y) < 0.0001f) return 0.0f;
    return std::atan2(-dir.y, horiz);
}

// [[x, y, z], [giroX, giroY, giroZ], "entidad"]
static json replayEntity(const glm::vec3& pos, float yaw, const char* entityName, float giroX = 0.0f) {
    return json::array({ json::array({ pos.x, pos.y, pos.z }),
                         json::array({ giroX, yaw, 0.0f }),
                         entityName });
}

// Embudo con la punta en z.posicion. Se mide en la parte más alta del mago que queda dentro
// del embudo (ahí es más ancho): radio = radioArriba * h / altura
static bool tocaTornado(const EfectoZona& z, const Tornado& t, const Personaje& mago) {
    const glm::vec3 p = mago.getPosicion();
    const float abajo  = p.y - mago.getRadio() - z.posicion.y;   // pies del mago respecto a la punta
    const float arriba = p.y + mago.getRadio() - z.posicion.y;   // cabeza (colliderOf: media altura = radio)
    if (arriba < 0.0f || abajo > t.altura) return false;
    const float h = std::min(arriba, t.altura);
    const float radio = t.radioArriba * z.escalaActual() * h / t.altura;
    return glm::length(glm::vec2(p.x - z.posicion.x, p.z - z.posicion.z)) <= radio + mago.getRadio();
}

static json replaySpellEntity(const glm::vec3& pos, float pitch, float yaw, const char* entityName) {
    return json::array({ json::array({ pos.x, pos.y, pos.z }),
                         json::array({ pitch, yaw, 0.0f }),
                         entityName });
}

PruebaHechizos::PruebaHechizos() : m_spells(POOL_HECHIZOS, m_ids) {}

int PruebaHechizos::idPorNombre(const std::string& nombre) const {
    // Busca en todas las cartas: hechizos (spells.json) y modificadores/multicast (cards.json)
    const int id = m_spells.idPorNombre(nombre);
    if (id < 0) std::cerr << "[PRUEBA] carta no encontrada en spells.json ni cards.json: " << nombre << "\n";
    return id;
}

// =====================================================================
// Preparación
// =====================================================================
void PruebaHechizos::setup(const std::filesystem::path& combatConfigFile) {
    readSpells(m_spells);
    readCards(m_spells);    // modificadores y multicast desde db/cards.json
    crearMagos(combatConfigFile);
    m_duracionS = DURACION_PRUEBA_S;
    crearVaritas();

    m_hitFrames.assign(m_players.size(), 0);
    m_animations.resize(m_players.size());
    m_impactosRecibidos.assign(m_players.size(), 0);
    m_danoRecibido.assign(m_players.size(), 0.0f);
    recordFrame();
    std::cout << "[PRUEBA] combate de prueba de hechizos: " << m_duracionS << " s, magos "
        << (MAGOS_INMORTALES ? "inmortales" : "mortales") << "\n";
}

// Mismos tipos de mago y altura que el combate normal (combat.json + players.json), pero sin IA
void PruebaHechizos::crearMagos(const std::filesystem::path& combatConfigFile) {
    std::ifstream in(combatConfigFile);
    if (!in) throw std::runtime_error("no se puede abrir " + combatConfigFile.string());
    const json config = json::parse(in);

    for (const json& player : config.at("players")) {
        // Mismo tipo y altura que combat.json, pero cerca uno del otro (en el eje X) para que los hechizos lleguen
        const float altura = player.at("position").at(1).get<float>();
        const float x = (m_players.empty() ? -0.5f : 0.5f) * DISTANCIA_MAGOS;
        m_players.push_back(std::make_unique<Personaje>(m_ids.nuevo(), glm::vec3(x, altura, DESPLAZAMIENTO_Z_MAGOS), 1.0f, &m_spells));
        const std::string tipo = player.value("type", "sphere");
        if (!m_players.back()->cargarDesdeJson(dataPath("db/players.json").string(), tipo))
            throw std::runtime_error("tipo de mago desconocido \"" + tipo + "\"");
    }
    if (m_players.size() != 2)
        throw std::runtime_error("la prueba espera 2 magos y hay " + std::to_string(m_players.size()));

    // Que se miren el uno al otro (para el replay)
    for (size_t i = 0; i < 2; ++i) {
        glm::vec3 d = m_players[1 - i]->getPosicion() - m_players[i]->getPosicion();
        d.y = 0.0f;
        if (glm::length(d) > 0.0001f) d = glm::normalize(d);
        m_players[i]->setDireccion(d);
        m_players[i]->setRotacion(glm::vec3(0.0f, yawOf(d), 0.0f));
    }
}

// =====================================================================
// ESCENARIOS: aquí se decide qué lleva la varita de cada mago
// =====================================================================
void PruebaHechizos::crearVaritas() {
    m_varitas.assign(m_players.size(), VaritaPrueba{});
    const int triple = idPorNombre("triple_spell");

    // 1 = prueba de zonas (tornados, alientos, chorros, muros de fuego, bombas)
    // 2 = showcase de los 16 hechizos con VFX (el mago azul se queda quieto)
    // 3 = modificadores de gravedad: cada hechizo normal y luego con heavy / levitate
    // 4 = homing: disparos apuntando hacia arriba que se curvan hacia el mago azul
    // 5 = reinicio de baraja: mismo disparo sin y con deck_reset (más velocidad / más proyectiles)
    // 6 = escaparate para capturas: el escudo solo, cada proyectil sin escudo y contra el escudo (rebota)
    //     y cada hechizo de area; cada uno con el tiempo que necesita
    // 7 = TODOS los hechizos del catalogo (spells.json + spells_zone.json), uno cada 3 s
    // 8 = muro de fuego: todos sus casos por separado (para grabarlo)
    constexpr int ESCENARIO_PRUEBA = 8;

    if (ESCENARIO_PRUEBA == 1) {
        // Mago 1 (rojo): multicast x3 de zonas directas -> deben abrirse en abanico (-25º, 0º, +25º)
        //   3 tornados -> 3 alientos de dragón (cono) -> 3 chorros de agua (caja)
        VaritaPrueba& v1 = m_varitas[0];
        const int tornado = idPorNombre("tornado");
        const int aliento = idPorNombre("dragon_breath");
        const int chorro  = idPorNombre("water_beam");
        v1.ranuras = { triple, tornado, tornado, tornado,
                       triple, aliento, aliento, aliento,
                       triple, chorro,  chorro,  chorro };
        v1.castDelay = 3.0f;          // tiempo para ver cada zona sin que se amontonen
        v1.recarga = 3.0f;
        v1.inclinacionY = 0.0f;       // solo zonas directas: disparo plano

        // Mago 2 (azul): 3 muros de fuego (caja, deben formar abanico) -> 3 bombas (esfera, abanico de 8º)
        VaritaPrueba& v2 = m_varitas[1];
        const int muro  = idPorNombre("fire_wall");
        const int bomba = idPorNombre("bomb");
        v2.ranuras = { triple, muro,  muro,  muro,
                       triple, bomba, bomba, bomba };
        v2.castDelay = 3.5f;          // algo distinto del rojo para que no lancen siempre a la vez
        v2.recarga = 3.5f;
        v2.inclinacionY = 0.15f;      // la bomba de veneno cae cerca del rival
    } else if (ESCENARIO_PRUEBA == 3) {
        const int fireBall      = idPorNombre("fire_ball");
        const int lightningBolt = idPorNombre("lightning_bolt");
        const int earthSpike    = idPorNombre("earth_spike");
        const int heavy         = idPorNombre("heavy");      // gravity_extra +1.0
        const int levitate      = idPorNombre("levitate");   // gravity_extra -0.5

        // Mago 1 (rojo): cada hechizo normal y justo después modificado, para comparar trayectorias.
        // Los modificadores no gastan robo: {heavy, fireBall} es UN solo disparo.
        VaritaPrueba& v1 = m_varitas[0];
        v1.ranuras = {
            fireBall,                   // referencia: cae muy poco (0.15)
            heavy,    fireBall,         // cae antes (1.15)
            levitate, fireBall,         // sube poco a poco (-0.35)
            lightningBolt,              // referencia: recto (lineal)
            heavy,    lightningBolt,    // ahora hace parábola (lineal -> parabólico)
            earthSpike,                 // referencia: cae mucho (1.25)
            levitate, earthSpike        // cae menos (0.75)
        };
        v1.castDelay = 2.5f;
        v1.recarga = 2.5f;

        // Mago 2 (azul): quieto como blanco
        m_varitas[1].ranuras.clear();
    } else if (ESCENARIO_PRUEBA == 4) {
        const int fireBall = idPorNombre("fire_ball");
        const int iceLance = idPorNombre("ice_lance");
        const int homing   = idPorNombre("homing");

        // Mago 1 (rojo): apunta hacia arriba a propósito; con homing los proyectiles se curvan hacia el azul
        VaritaPrueba& v1 = m_varitas[0];
        v1.ranuras = {
            fireBall,                                       // referencia: se va hacia arriba
            homing, fireBall,                               // se curva hacia el mago azul
            triple, homing, iceLance, iceLance, iceLance    // abanico de 3 que converge en el azul
        };
        v1.castDelay = 2.5f;
        v1.recarga = 2.5f;
        v1.inclinacionY = 0.5f;

        // Mago 2 (azul): se mueve de lado a lado para que se note el homing
        m_varitas[1].ranuras.clear();
        m_moverBlanco = true;
        m_posicionInicialBlanco = m_players[1]->getPosicion();
    } else if (ESCENARIO_PRUEBA == 5) {
        const int fireBall = idPorNombre("fire_ball");
        const int iceLance = idPorNombre("ice_lance");
        const int speedUp  = idPorNombre("speed_up");
        const int doble    = idPorNombre("double_spell");
        const int reinicio = idPorNombre("deck_reset");

        // Mago 1 (rojo): cada disparo, primero sin reinicio y luego con reinicio
        VaritaPrueba& v1 = m_varitas[0];
        v1.ranuras = {
            speedUp, fireBall,                              // referencia: velocidad x1.5
            speedUp, reinicio, fireBall,                    // speed_up se lee 2 veces: x2.25, va claramente más rápida
            doble, iceLance, iceLance,                      // referencia: 2 lanzas
            doble, reinicio, iceLance, iceLance, iceLance   // double se lee 2 veces: 3 robos -> 3 lanzas
        };
        v1.castDelay = 2.5f;
        v1.recarga = 2.5f;

        // Mago 2 (azul): quieto como blanco
        m_varitas[1].ranuras.clear();
    } else if (ESCENARIO_PRUEBA == 6) {
        // Escaparate con guion (segundos exactos):
        //   1. el escudo del azul solo
        //   2. cada proyectil 2 veces: sin escudo (golpea al azul) y contra el escudo (rebota hacia el rojo)
        //   3. cada hechizo de area una vez (las zonas no se reflejan)
        // Sale todo el catalogo en orden de id; los hechizos sobre uno mismo (healing, self_heal) no se ven y no salen
        const auto& catalogo = m_spells.getCatalogoHechizos();
        const int escudo = idPorNombre("arcane_shield");
        const float duracionEscudo = catalogo.at(escudo).zona.duracion;
        std::vector<int> todos;
        for (const auto& [id, plantilla] : catalogo) todos.push_back(id);
        std::sort(todos.begin(), todos.end());

        VaritaPrueba& rojo = m_varitas[0];
        VaritaPrueba& azul = m_varitas[1];
        rojo.ranuras.clear();
        azul.ranuras.clear();
        rojo.inclinacionY = 0.08f;
        auto lanzar = [](VaritaPrueba& v, int id, float segundo) { v.ranuras.push_back(id); v.guion.push_back(segundo); };

        float t = 0.5f;
        lanzar(azul, escudo, t);                                     // 1. el escudo solo
        t += duracionEscudo + 1.5f;

        constexpr float TURNO_PROYECTIL_S = 4.5f;                    // los proyectiles viven 3 s como mucho
        for (int id : todos) {                                       // 2. proyectiles: sin y con escudo
            const hechizosTemplate& h = catalogo.at(id);
            if (h.definition.casteo == CastType::AreaOfEffect || h.definition.casteo == CastType::Self) continue;
            const float turno = TURNO_PROYECTIL_S + h.zona.duracion;   // bomb, meteor...: lo que dura su explosion
            lanzar(rojo, id, t);
            lanzar(azul, escudo, t + turno - 0.5f);                  // el escudo, medio segundo antes del 2o
            lanzar(rojo, id, t + turno);
            t += 2.0f * turno;
        }
        for (int id : todos) {                                       // 3. hechizos de area
            const hechizosTemplate& h = catalogo.at(id);
            if (h.definition.casteo != CastType::AreaOfEffect || id == escudo) continue;
            lanzar(rojo, id, t);
            t += 3.0f + h.zona.duracion;
        }
        m_duracionS = std::max(m_duracionS, t);
    } else if (ESCENARIO_PRUEBA == 8) {
        // Muro de fuego, un caso detras de otro (cada uno dura lo que el muro + 1,5 s):
        //   A. el muro solo
        //   B. los proyectiles enemigos se destruyen al tocarlo (recto, parabolico, rapido, multiple)
        //   C. los proyectiles propios lo atraviesan (el muro es del rojo)
        //   D. las zonas no se bloquean: un tornado lo cruza
        //   E. cuando el muro se acaba, los proyectiles vuelven a pasar
        const int muro = idPorNombre("fire_wall");
        const int iceLance = idPorNombre("ice_lance");
        const float duracionMuro = m_spells.getCatalogoHechizos().at(muro).zona.duracion;
        VaritaPrueba& rojo = m_varitas[0];
        VaritaPrueba& azul = m_varitas[1];
        rojo.ranuras.clear();
        azul.ranuras.clear();
        rojo.inclinacionY = 0.08f;
        auto lanzar = [](VaritaPrueba& v, int id, float segundo) { v.ranuras.push_back(id); v.guion.push_back(segundo); };
        auto caso = [](char letra, float segundo, const char* texto) {
            std::cout << "[ESCENARIO 8] " << letra << ") " << segundo << " s: " << texto << "\n";
        };

        float t = 0.5f;
        caso('A', t, "muro de fuego solo");
        lanzar(azul, muro, t);
        t += duracionMuro + 1.5f;

        caso('B', t, "el muro del azul destruye los proyectiles del rojo");
        lanzar(azul, muro, t);
        const char* contraElMuro[] = { "ice_lance", "fire_ball", "lightning_bolt", "dagger_barrage" };
        float disparo = t + 0.5f;
        for (const char* nombre : contraElMuro) {
            lanzar(rojo, idPorNombre(nombre), disparo);
            disparo += 1.0f;
        }
        t += duracionMuro + 1.5f;

        caso('C', t, "el muro es del rojo: sus propios proyectiles lo atraviesan y golpean al azul");
        lanzar(rojo, muro, t);
        lanzar(rojo, iceLance, t + 0.5f);
        lanzar(rojo, idPorNombre("lightning_bolt"), t + 1.5f);
        t += duracionMuro + 1.5f;

        caso('D', t, "las zonas no se bloquean: el tornado del rojo cruza el muro del azul");
        lanzar(azul, muro, t);
        lanzar(rojo, idPorNombre("tornado"), t + 0.5f);
        t += duracionMuro + 1.5f;

        caso('E', t, "con muro se destruye; cuando el muro se acaba, el mismo hechizo llega al azul");
        lanzar(azul, muro, t);
        lanzar(rojo, iceLance, t + 0.5f);
        lanzar(rojo, iceLance, t + duracionMuro + 0.5f);
        t += duracionMuro + 3.5f;

        m_duracionS = t;   // acaba con el ultimo caso, para no grabar tiempo muerto
    } else if (ESCENARIO_PRUEBA == 7) {
        // Mago 1 (rojo): todos los hechizos del catalogo en orden de id (el de los JSON), uno cada 3 s.
        // Se lee del catalogo: un hechizo nuevo en los JSON aparece aqui sin tocar nada
        std::vector<int> todos;
        for (const auto& [id, plantilla] : m_spells.getCatalogoHechizos()) todos.push_back(id);
        std::sort(todos.begin(), todos.end());
        VaritaPrueba& v1 = m_varitas[0];
        v1.ranuras = todos;
        v1.castDelay = 3.0f;
        v1.recarga = 3.0f;
        v1.inclinacionY = 0.08f;

        // Mago 2 (azul): quieto como blanco
        m_varitas[1].ranuras.clear();

        // Que de tiempo a verlos todos (+5 s para que acabe el ultimo)
        m_duracionS = std::max(m_duracionS, static_cast<float>(todos.size()) * 3.0f + 5.0f);
    } else {
        const int iceLance = idPorNombre("ice_lance");
        const int fireBall = idPorNombre("fire_ball");
        const int lightningBolt = idPorNombre("lightning_bolt");
        const int earthSpike = idPorNombre("earth_spike");
        const int windBlade = idPorNombre("wind_blade");
        const int waterJet = idPorNombre("water_jet");
        const int daggerBarrage = idPorNombre("dagger_barrage");
        const int bomb = idPorNombre("bomb");
        const int muro = idPorNombre("fire_wall");
        const int tornado = idPorNombre("tornado");
        const int meteor = idPorNombre("meteor");
        const int thunderStorm = idPorNombre("thunder_storm");
        const int dragonBreath = idPorNombre("dragon_breath");
        const int arcaneNova = idPorNombre("arcane_nova");
        const int frostNova = idPorNombre("frost_nova");
        const int arcaneRay = idPorNombre("arcane_ray");

        // Mago 1 (rojo, izquierda): showcase determinista de los 16 hechizos con VFX cada 2.5 s
        VaritaPrueba& v1 = m_varitas[0];
        v1.ranuras = {
            fireBall,
            iceLance,
            lightningBolt,
            earthSpike,
            windBlade,
            waterJet,
            daggerBarrage,
            bomb,
            muro,
            tornado,
            meteor,
            thunderStorm,
            dragonBreath,
            arcaneNova,
            frostNova,
            arcaneRay
        };
        v1.castDelay = 2.5f;
        v1.recarga = 2.5f;
        v1.inclinacionY = 0.08f;

        // Mago 2 (azul, derecha): quieto como blanco para apreciar claramente cada hechizo
        VaritaPrueba& v2 = m_varitas[1];
        v2.ranuras.clear();
    }
}

// =====================================================================
// Bucle
// =====================================================================
void PruebaHechizos::step() {
    moverBlanco();
    // Homing: posiciones de los magos vivos antes de disparar
    m_spells.limpiarObjetivos();
    for (const auto& p : m_players) {
        if (isAlive(*p)) m_spells.setPosicionObjetivo(p->getId(), p->getPosicion());
    }
    dispararVaritas();
    m_spells.update(SECONDS_PER_TICK);
    aplicarSuelo();
    aplicarImpactos();
    informarZonas();
    ++m_tick;
    recordFrame();
    countDownEffects();
}

// Escenario 4: el mago azul va y viene en el eje Z (perpendicular a la línea entre magos)
void PruebaHechizos::moverBlanco() {
    if (!m_moverBlanco || !isAlive(*m_players[1])) return;
    constexpr float DOS_PI = 6.2831853f;
    const float t = static_cast<float>(m_tick) * SECONDS_PER_TICK;
    glm::vec3 pos = m_posicionInicialBlanco;
    pos.z += AMPLITUD_BLANCO * std::sin(DOS_PI * t / PERIODO_BLANCO_S);
    m_players[1]->setPosicion(pos);
}

bool PruebaHechizos::isFinished() const {
    const bool tiempoAgotado = m_tick >= static_cast<int>(m_duracionS * TICKS_PER_SECOND);
    return tiempoAgotado || (!MAGOS_INMORTALES && countAlive() <= 1);
}

// Hace de varita: usa LanzadorHechizos igual que lo hará Varita::intentarDisparar
void PruebaHechizos::dispararVaritas() {
    LanzadorHechizos lanzador(m_spells);

    for (size_t i = 0; i < m_players.size(); ++i) {
        Personaje& mago = *m_players[i];
        VaritaPrueba& v = m_varitas[i];

        v.mana = std::min(v.manaMax, v.mana + v.regenMana * SECONDS_PER_TICK);
        if (!v.guion.empty()) {
            const float ahora = static_cast<float>(m_tick) / TICKS_PER_SECOND;
            if (v.siguienteGuion >= v.guion.size() || ahora < v.guion[v.siguienteGuion]) continue;
            ++v.siguienteGuion;
        } else if (v.espera > 0.0f) { v.espera -= SECONDS_PER_TICK; continue; }
        if (!isAlive(mago)) continue;

        glm::vec3 haciaRival = m_players[1 - i]->getPosicion() - mago.getPosicion();
        haciaRival.y = 0.0f;
        if (glm::length(haciaRival) < 0.0001f) continue;
        haciaRival = glm::normalize(haciaRival);

        const glm::vec3 direccion = glm::normalize(glm::vec3(haciaRival.x, v.inclinacionY, haciaRival.z));
        const glm::vec3 origen = mago.getPosicion() + haciaRival * (mago.getRadio() + SPELL_HIT_RADIUS + 0.5f);

        if (v.ranuras.empty()) continue;
        const int idxAntes = v.indice;
        const ResultadoDisparo r = lanzador.disparar(v.ranuras, v.indice, v.mana, origen, direccion, mago.getId());

        v.mana -= r.manaGastado;
        v.indice = r.nuevoIndice;
        v.espera = std::max(0.0f, v.castDelay + r.castDelay);
        if (r.hayQueRecargar) v.espera = std::max(v.espera, v.recarga + r.recarga);

        if (r.disparado) {
            v.castFrames = CAST_EFFECT_FRAMES;
            ++m_disparos;
            m_proyectiles += r.proyectilesLanzados;
            if (idxAntes >= 0 && idxAntes < static_cast<int>(v.ranuras.size())) {
                const auto it = m_spells.getCatalogoHechizos().find(v.ranuras[idxAntes]);
                if (it != m_spells.getCatalogoHechizos().end()) {
                    std::cout << "[SHOWCASE] " << it->second.definition.name << "\n";
                }
            }
            std::cout << "[PRUEBA] t=" << static_cast<float>(m_tick) / TICKS_PER_SECOND << "s jugador "
                << mago.getId() << ": " << r.proyectilesLanzados << " proyectiles, mana " << v.mana
                << (r.hayQueRecargar ? " (recarga)" : "") << "\n";
        }
    }
}

// Suelo plano: avisa a HechizosGestor como lo hará el sistema de colisiones
void PruebaHechizos::aplicarSuelo() {
    for (const std::unique_ptr<Hechizo>& spell : m_spells.getActiveHechizos()) {
        if (!spell->IsActive()) continue;
        const SphereCollider esfera{ spell->getPosition(), SPELL_HIT_RADIUS };
        const CollisionInfo contacto = m_colisiones.getGroundCollisionInfo(esfera, ALTURA_SUELO);
        if (contacto.collision) {
            const bool wasApproaching = glm::dot(spell->getVelocityVector(), contacto.normal) < 0.0f;
            const glm::vec3 hitPos = spell->getPosition() + contacto.normal * (contacto.penetration - SPELL_HIT_RADIUS);
            const std::string spellName = spell->getName();

            m_spells.procesarChoqueSuperficie(spell.get(), contacto.normal, contacto.penetration);

            const float fullDuration = CombatManager::duracionImpactoVFX(spellName);
            if (fullDuration > 0.0f) {
                if (!spell->IsActive()) {
                    recordImpactVFX(spellName, hitPos, contacto.normal, fullDuration);
                } else if (wasApproaching) {
                    recordImpactVFX(spellName + "_bounce", hitPos, contacto.normal, 0.40f);
                }
            }
        }
    }
}

void PruebaHechizos::recordImpactVFX(
    const std::string& type,
    const glm::vec3& position,
    const glm::vec3& normal,
    float duration)
{
    json item = {
        { "type", type },
        { "position", json::array({ position.x, position.y, position.z }) },
        { "normal", json::array({ normal.x, normal.y, normal.z }) },
        { "startTick", m_tick },
        { "duration", duration }
    };
    m_replayImpacts.push_back(std::move(item));
}

// Golpes a magos y bloqueo contra muros de fuego enemigos. Usa el daño del propio hechizo (getDefinition), así se ven los modificadores
void PruebaHechizos::aplicarImpactos() {
    for (const std::unique_ptr<Hechizo>& spell : m_spells.getActiveHechizos()) {
        if (!spell->IsActive()) continue;
        const SphereCollider esfera{ spell->getPosition(), SPELL_HIT_RADIUS };

        // Escudo enemigo: el proyectil rebota y pasa a ser del dueno del escudo (igual que en CombatSimulation)
        int duenoEscudo = -1;
        const CollisionInfo shieldHit = m_combat.detectarReflejoEscudoEnemigo(esfera, spell->getLanzador(), m_spells, duenoEscudo);
        if (shieldHit.collision) {
            m_spells.procesarReflejo(spell.get(), shieldHit.normal, shieldHit.penetration, duenoEscudo);
            std::cout << "[PRUEBA] escudo del jugador " << duenoEscudo << " refleja " << spell->getName() << "\n";
        }

        const CollisionInfo wallHit = m_combat.detectarBloqueoMuroEnemigo(
            esfera,
            spell->getLanzador(),
            m_spells);
        if (wallHit.collision) {
            const std::string spellName = spell->getName();
            const float fullDuration = CombatManager::duracionImpactoVFX(spellName);
            if (fullDuration > 0.0f) {
                const glm::vec3 hitPos = spell->getPosition() + wallHit.normal * (wallHit.penetration - SPELL_HIT_RADIUS);
                recordImpactVFX(spellName, hitPos, wallHit.normal, fullDuration);
            }
            std::cout << "[PRUEBA] muro de fuego destruye proyectil enemigo " << spellName << "\n";
            m_spells.destroySpell(spell.get());
            continue;
        }

        for (size_t i = 0; i < m_players.size(); ++i) {
            Personaje& mago = *m_players[i];
            if (!isAlive(mago)) continue;
            if (mago.getId() == spell->getLanzador()) continue;   // sin fuego amigo en la prueba
            if (!m_colisiones.checkCollision(esfera, colliderOf(mago))) continue;

            const float dano = spell->getDamage();
            ++m_impactosRecibidos[i];
            m_danoRecibido[i] += dano;
            m_hitFrames[i] = HIT_EFFECT_FRAMES;
            std::cout << "[PRUEBA] jugador " << mago.getId() << " recibe " << spell->getName()
                << " (dano " << dano << ")\n";

            if (!MAGOS_INMORTALES)
                m_combat.procesarImpacto(esfera, colliderOf(mago), spell->getDefinition(), mago);

            const float fullDuration = CombatManager::duracionImpactoVFX(spell->getName());
            if (fullDuration > 0.0f) {
                const glm::vec3 delta = spell->getPosition() - mago.getPosicion();
                const glm::vec3 horiz(delta.x, 0.0f, delta.z);
                const glm::vec3 dir = spell->getDirection();
                const glm::vec3 hitNormal = glm::length(horiz) > 0.0001f
                    ? glm::normalize(horiz)
                    : (glm::length(dir) > 0.0001f ? -dir : glm::vec3(0.0f, 1.0f, 0.0f));
                const glm::vec3 hitPos = mago.getPosicion() + glm::vec3(0.0f, delta.y, 0.0f) + hitNormal * mago.getRadio();
                recordImpactVFX(spell->getName(), hitPos, hitNormal, fullDuration);
            }

            m_spells.destroySpell(spell.get());
            break;
        }
    }
}

// SOLO INFORMATIVO (la aplicación real es de Alex): avisa la 1ª vez que una esfera toca a un mago
// y vacía los efectos sobre el lanzador para que la lista no crezca.
void PruebaHechizos::informarZonas() {
    const auto& catalogo = m_spells.getCatalogoHechizos();
    for (EfectoZona& z : m_spells.getEfectosZona()) {
        const Esfera* e = std::get_if<Esfera>(&z.datos.forma);
        const Tornado* tor = std::get_if<Tornado>(&z.datos.forma);
        if (!e && !tor) continue;   // cajas y conos: aún sin aviso
        for (const auto& mago : m_players) {
            const int id = mago->getId();
            if (id == z.idLanzador || z.haGolpeado(id)) continue;
            const bool toca = e ? m_colisiones.checkCollision(SphereCollider{ z.posicion, e->radio * z.escalaActual() },
                                                              colliderOf(*mago))
                                : tocaTornado(z, *tor, *mago);
            if (toca) {
                z.marcarGolpeado(id);
                std::cout << "[PRUEBA] zona de " << catalogo.at(z.carga.idHechizo).definition.name
                          << " toca al jugador " << id << " (dano " << z.carga.dano << ", sin aplicar)\n";
            }
        }
    }
    for (const EfectoSobreLanzador& e : m_spells.getEfectosSobreLanzador()) {
        std::cout << "[PRUEBA] jugador " << e.idLanzador << " se lanza "
                  << catalogo.at(e.carga.idHechizo).definition.name << " (sin aplicar)\n";
    }
    m_spells.limpiarEfectosSobreLanzador();
}

void PruebaHechizos::countDownEffects() {
    for (int& f : m_hitFrames) if (f > 0) --f;
    for (auto& varita : m_varitas) if (varita.castFrames > 0) --varita.castFrames;
}

size_t PruebaHechizos::countAlive() const {
    size_t n = 0;
    for (const auto& p : m_players) n += isAlive(*p) ? 1 : 0;
    return n;
}

// =====================================================================
// Replay (mismo formato que CombatSimulation)
// =====================================================================
const char* PruebaHechizos::replayEntityOfPlayer(size_t i) const {
    if (!isAlive(*m_players[i])) return REPLAY_DEAD_ENTITIES[i];
    if (m_hitFrames[i] > 0)      return REPLAY_HIT_ENTITY;
    return REPLAY_PLAYER_ENTITIES[i];
}

void PruebaHechizos::recordFrame() {
    json frame = json::array();
    for (size_t i = 0; i < m_players.size(); ++i) {
        const Personaje& p = *m_players[i];
        const char* action = "idle";
        bool restart = false;
        if (!isAlive(p)) {
            action = "death";
        } else if (m_hitFrames[i] > 0) {
            action = "hit";
            restart = m_hitFrames[i] == HIT_EFFECT_FRAMES;
        } else if (m_varitas[i].castFrames > 0) {
            action = "cast";
            restart = m_varitas[i].castFrames == CAST_EFFECT_FRAMES;
        } else if (m_moverBlanco && i == 1) {
            action = "move";   // como CombatSimulation: animación de moverse mientras va de lado a lado
        }

        frame.push_back(replayEntity(p.getPosicion(), p.getRotacion().y, "players"));
    }
    for (const std::unique_ptr<Hechizo>& spell : m_spells.getActiveHechizos()) {
        if (!spell->IsActive()) continue;
        const glm::vec3 dir = spell->getDirection();
        json sample = replaySpellEntity(spell->getPosition(), pitchOf(dir), yawOf(dir), spell->getName().c_str());
        sample.push_back(json{ { "id", spell->getIdEntidad() } });
        frame.push_back(std::move(sample));
    }
    for (const EfectoZona& z : m_spells.getEfectosZona()) {
        // El meteorito ya dibuja su propia explosion y crater en IceLanceVFX::submitMeteorImpact;
        // omitimos el placeholder generico zona_esfera_5 sin alterar la zona logica de colision/dano.
        if (m_spells.getCatalogoHechizos().at(z.carga.idHechizo).definition.name == "meteor") continue;
        const ZonaReplay zona = entidadDeZona(z, m_spells);
        // Con giro en X el yaw va a 0 (el cono es simétrico) para no depender del orden de giros
        frame.push_back(replayEntity(zona.posicion, zona.giroX != 0.0f ? 0.0f : yawOf(z.direccion), zona.nombre.c_str(), zona.giroX));
    }
    m_replayFrames.push_back(std::move(frame));
}

void PruebaHechizos::recordEnding() {
    m_spells.emptySpells();
    for (auto& varita : m_varitas) varita.castFrames = 0;
    const int ticks = 2 * TICKS_PER_SECOND;
    for (int t = 0; t < ticks; ++t) { countDownEffects(); recordFrame(); }
}

std::string PruebaHechizos::describeWinner() const {
    if (MAGOS_INMORTALES || countAlive() != 1) return "none";
    for (const auto& p : m_players) if (isAlive(*p)) return "player_" + std::to_string(p->getId());
    return "none";
}

void PruebaHechizos::printResult() const {
    std::cout << "[PRUEBA] fin a los " << static_cast<float>(m_tick) / TICKS_PER_SECOND << " s: "
        << m_disparos << " disparos, " << m_proyectiles << " proyectiles\n";
    for (size_t i = 0; i < m_players.size(); ++i)
        std::cout << "         jugador " << m_players[i]->getId() << ": " << m_impactosRecibidos[i]
        << " impactos recibidos, " << m_danoRecibido[i] << " de dano\n";
}

void PruebaHechizos::writeReplay(const std::filesystem::path& replayFile) const {
    const json replay = {
        { "metadata", {
            { "version", REPLAY_FORMAT_VERSION },
            { "iterations", m_replayFrames.size() },
            { "winner", describeWinner() },
            { "ticksPerSecond", TICKS_PER_SECOND },
            { "rotationOrder", "XYZ" },
            { "rotationUnit", "radians" } } },
        { "frames", m_replayFrames },
        { "impacts", m_replayImpacts } };

    std::ofstream out(replayFile);
    if (!out) throw std::runtime_error("no se puede escribir " + replayFile.string());
    out << replay.dump();
    std::cout << "[PRUEBA] replay escrito en " << replayFile.string() << ": " << m_replayFrames.size() << " frames\n";
}
