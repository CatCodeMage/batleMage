#include "hechizosGestor.h"
#include <algorithm>

// NUEVO: gira una dirección en el plano XZ (misma fórmula que Varita::aplicarDispersion, sin azar)
static glm::vec3 rotarEnXZ(const glm::vec3& d, float grados) {
    const float a = grados * 3.14159265f / 180.0f;
    const float c = std::cos(a);
    const float s = std::sin(a);
    return glm::vec3(d.x * c - d.z * s, d.y, d.x * s + d.z * c);
}

HechizosGestor::HechizosGestor(size_t poolSize, GeneradorIds& ids) : m_ids(ids) {
    // Pre-allocamos los hechizos inactivos para optimizar rendimiento
    spellPool.reserve(poolSize);   // NUEVO
    libres.reserve(poolSize);      // NUEVO
    efectosZona.reserve(poolSize);
    efectosSobreLanzador.reserve(8);
    for (size_t i = 0; i < poolSize; ++i) {
        // Creamos una instancia vacía o con valores por defecto
        auto spell = std::make_unique<Hechizo>(0, "", ElementType::Physical, 0.f, 0.f, 0.f, 0.f, 0.f);
        spell->setActive(false);
        spell->setIndicePool(static_cast<int>(i));   // NUEVO
        spellPool.push_back(std::move(spell));
    }
    // NUEVO: al revés para que el primero en salir sea el índice 0
    for (int i = static_cast<int>(poolSize) - 1; i >= 0; --i) {
        libres.push_back(i);
    }
}

// NUEVO
Hechizo* HechizosGestor::sacarDelPool() {
    if (libres.empty()) return nullptr;
    const int indice = libres.back();
    libres.pop_back();
    return spellPool[indice].get();
}

// NUEVO
void HechizosGestor::devolverAlPool(Hechizo* spell, EventoProyectil evento, const ContactoProyectil* contacto) {
    if (observarProyectil) observarProyectil(evento, *spell, contacto);
    spell->reset();                              // isActive = false
    libres.push_back(spell->getIndicePool());
}

bool HechizosGestor::perteneceAlPool(const Hechizo* spell) const {
    if (!spell) return false;
    const auto indice = static_cast<size_t>(spell->getIndicePool());
    return indice < spellPool.size() && spellPool[indice].get() == spell;
}

void HechizosGestor::registrarHechizo(
    int id, const std::string& name, ElementType element,
    float cost, float damage, float cooldown,
    float speed, float radius, glm::vec3 scale,
    float maxLifeTime, MovementPattern pattern, CastType castType, const DatosZona& zona, float gravityMultiplier)
{
    SpellDefinitionComponent def = {
        id, name, element,
        castType,
        pattern,
        cost, damage, cooldown, gravityMultiplier
    };

    hechizhosCatalog[id] = { def, speed, radius, scale, maxLifeTime, zona };

    // Cada proyectil del catalogo tambien es una carta para la varita.
    cartas[id] = std::make_unique<CartaProyectil>(id, name, cost, 0.0f);
}

// NUEVO
void HechizosGestor::registrarModificador(int id, const std::string& nombre, float mana, float castDelay,
    const ModificadoresDisparo& mods) {
    if (cartas.count(id)) {
        std::cerr << "[HechizosManager] Aviso: id de carta repetido " << id << ", se sobrescribe.\n";
    }
    cartas[id] = std::make_unique<CartaModificador>(id, nombre, mana, castDelay, mods);
}

// NUEVO
void HechizosGestor::registrarMulticast(int id, const std::string& nombre, float mana, float castDelay, int robos) {
    if (cartas.count(id)) {
        std::cerr << "[HechizosManager] Aviso: id de carta repetido " << id << ", se sobrescribe.\n";
    }
    cartas[id] = std::make_unique<CartaMulticast>(id, nombre, mana, castDelay, robos);
}

// NUEVO
void HechizosGestor::registrarReinicio(int id, const std::string& nombre, float mana, float castDelay) {
    if (cartas.count(id)) {
        std::cerr << "[HechizosManager] Aviso: id de carta repetido " << id << ", se sobrescribe.\n";
    }
    cartas[id] = std::make_unique<CartaReinicio>(id, nombre, mana, castDelay);
}

// NUEVO
const Carta* HechizosGestor::getCarta(int id) const {
    auto it = cartas.find(id);
    return (it == cartas.end()) ? nullptr : it->second.get();
}

// CAMBIO: ahora devuelve bool y usa spawnDisparo por dentro
bool HechizosGestor::spawnSpell(int spellId, const glm::vec3& initialPosition, const glm::vec3& direction,
    int idLanzador) {
    // Compatibilidad: un disparo de 1 proyectil sin modificadores
    EstadoDisparo disparo;
    disparo.anadirProyectil(spellId);
    return spawnDisparo(disparo, initialPosition, direction, idLanzador) > 0;
}

// NUEVO
int HechizosGestor::spawnDisparo(const EstadoDisparo& disparo, const glm::vec3& origen,
    const glm::vec3& direccion, int idLanzador) {
    constexpr float SEPARACION_GRADOS = 8.0f;   // abanico del multicast
    constexpr float SEPARACION_ZONAS_GRADOS = 25.0f;   // las zonas son anchas: más separación
    constexpr float SEPARACION_ZONAS_METROS = 2.0f;    // desplazamiento lateral entre zonas
    constexpr float DURACION_MINIMA = 0.1f;            // lifetime_extra negativo nunca deja menos de esto
    const ModificadoresDisparo& m = disparo.mods;
    const int n = disparo.numProyectiles;
    const float separacion = SEPARACION_GRADOS + m.dispersionExtra;
    int lanzados = 0;
    const SpellDefinitionComponent* primeraCarta = nullptr;
    // Homing: se fija el objetivo al lanzar (el mago más alineado con la dirección del disparo)
    const int idObjetivo = (m.etiquetas & ETQ_HOMING) ? elegirObjetivo(origen, direccion, idLanzador) : -1;

    for (int i = 0; i < n; ++i) {
        auto it = hechizhosCatalog.find(disparo.proyectiles[i]);
        if (it == hechizhosCatalog.end()) {
            std::cerr << "[HechizosManager] Error: El hechizo con ID " << disparo.proyectiles[i]
                << " no está registrado en el catálogo.\n";
            continue;
        }
        const hechizosTemplate& t = it->second;
        const CargaEfecto carga{ t.definition.id, t.definition.damage + m.danoExtra, t.definition.element };

        // Abanico centrado: 3 hechizos -> -x, 0, +x (un hechizo suelto sale recto)
        const float posAbanico = static_cast<float>(i) - (n - 1) * 0.5f;

        // Sobre uno mismo (curación…): sin proyectil, combate lo aplica al lanzador
        if (t.definition.casteo == CastType::Self) {
            efectosSobreLanzador.push_back({ carga, idLanzador });
            if (!primeraCarta) primeraCarta = &t.definition;
            ++lanzados;
            continue;
        }
        // Zona directa (nova, aliento, chorro, muro…): sin proyectil, sale de la varita hacia donde apunta
        if (t.definition.casteo == CastType::AreaOfEffect) {
            if (t.zona.tieneZona()) {
                DatosZona datos = t.zona;
                datos.velocidadAvance *= m.multVelocidad;   // speed_up también acelera las zonas que avanzan
                // La duración extra solo afecta a zonas que duran (las instantáneas, duracion = 0, siguen igual)
                if (datos.duracion > 0.0f) {
                    datos.duracion = std::max(DURACION_MINIMA, datos.duracion + m.lifetimeExtra);
                }
                const float anguloZona = posAbanico * (SEPARACION_ZONAS_GRADOS + m.dispersionExtra);
                // Lateral = perpendicular a la dirección en el suelo (derecha si posAbanico > 0)
                glm::vec3 lateral(-direccion.z, 0.0f, direccion.x);
                if (glm::length(lateral) > 0.0001f) lateral = glm::normalize(lateral);
                glm::vec3 origenZona = origen + lateral * (posAbanico * SEPARACION_ZONAS_METROS);
                if (t.definition.name == "thunder_storm" || t.definition.name == "arcane_nova" || t.definition.name == "frost_nova") {
                    // La tormenta electrica, la explosion arcana y la nova de hielo se generan sobre la posicion objetivo delante del lanzador
                    glm::vec3 dirHoriz(direccion.x, 0.0f, direccion.z);
                    if (glm::length(dirHoriz) > 0.0001f) dirHoriz = glm::normalize(dirHoriz);
                    else dirHoriz = glm::vec3(1.0f, 0.0f, 0.0f);
                    const float targetDist = (t.definition.name == "thunder_storm") ? 8.0f : 9.0f;
                    origenZona = glm::vec3(origenZona.x + dirHoriz.x * targetDist, 0.0f, origenZona.z + dirHoriz.z * targetDist);
                }
                crearZona(datos, origenZona, rotarEnXZ(direccion, anguloZona), carga, idLanzador);
                if (!primeraCarta) primeraCarta = &t.definition;
            }
            ++lanzados;
            continue;
        }

        Hechizo* spell = sacarDelPool();
        if (!spell) {
            std::cerr << "[HechizosManager] Advertencia: No hay hechizos disponibles en el pool (Pool exhausto).\n";
            break;
        }

        // Aplicamos la "hoja de ajustes": (base + extra) * mult
        SpellDefinitionComponent def = t.definition;
        def.damage += m.danoExtra;
        def.gravityMultiplier += m.gravedadExtra;
        // Un hechizo lineal nunca aplica gravedad: si el modificador se la da, pasa a parabólico
        if (def.gravityMultiplier != 0.0f && def.formaMovimiento == MovementPattern::Linear) {
            def.formaMovimiento = MovementPattern::Parabolic;
        }
        spell->setDefinition(def);
        spell->setSpeed(t.speed * m.multVelocidad);
        spell->setRadius(t.radius);
        spell->setScale(t.scale);                               // antes no se copiaba la escala
        spell->setMaxLifeTime(std::max(DURACION_MINIMA, t.defaultLifeTime + m.lifetimeExtra));
        spell->setLanzador(idLanzador);
        spell->setIdEntidad(m_ids.nuevo());
        uint32_t etiquetasFinales = m.etiquetas;
        if (t.definition.formaMovimiento == MovementPattern::Parabolic) {
            etiquetasFinales &= ~ETQ_ZIGZAG;
        }
        spell->setComportamientos(etiquetasFinales, m.rebotes);
        spell->setHoming(idObjetivo, m.homingGiro, m.homingRetardo, m.homingCono);

        // Abanico centrado: 3 proyectiles -> -8º, 0º, +8º
        const float angulo = posAbanico * separacion;
        const glm::vec3 dirDisparo = rotarEnXZ(direccion, angulo);
        if (t.definition.name == "meteor") {
            // Meteorito: fija la posicion objetivo al lanzar (esquivable) y cae inclinado desde el cielo
            glm::vec3 dirHoriz(dirDisparo.x, 0.0f, dirDisparo.z);
            if (glm::length(dirHoriz) > 0.0001f) dirHoriz = glm::normalize(dirHoriz);
            else dirHoriz = glm::vec3(1.0f, 0.0f, 0.0f);
            constexpr float METEOR_TARGET_DIST = 9.0f;
            constexpr float METEOR_SKY_HEIGHT  = 14.5f;
            constexpr float METEOR_SKY_BACK    = 4.4f;
            const glm::vec3 targetPos(origen.x + dirHoriz.x * METEOR_TARGET_DIST, 0.0f, origen.z + dirHoriz.z * METEOR_TARGET_DIST);
            const glm::vec3 skyPos = targetPos - dirHoriz * METEOR_SKY_BACK + glm::vec3(0.0f, METEOR_SKY_HEIGHT, 0.0f);
            const glm::vec3 fallDir = glm::normalize(targetPos - skyPos);
            spell->cast(skyPos, fallDir);
        } else {
            spell->cast(origen, dirDisparo);      // isActive = true
        }
        if (observarProyectil) observarProyectil(EventoProyectil::Lanzamiento, *spell, nullptr);
        if (!primeraCarta) primeraCarta = &t.definition;
        ++lanzados;
    }
    if (observarDisparo && primeraCarta) observarDisparo(idLanzador, *primeraCarta);
    return lanzados;
}

// CAMBIO: devuelve al pool los que se desactivan en este tick
void HechizosGestor::update(float deltaTime) {
    envejecerZonas(deltaTime);   // antes de crear las de este tick
    for (auto& spell : spellPool) {
        if (!spell->IsActive()) continue;
        // Homing: darle la posición actual de su objetivo (si ya no está registrado, deja de perseguir)
        if (spell->getEtiquetas() & ETQ_HOMING) {
            if (const ObjetivoHoming* o = buscarObjetivo(spell->getIdObjetivo())) spell->setPuntoObjetivo(o->posicion);
            else spell->perderPuntoObjetivo();
        }
        spell->update(deltaTime); // Mueve el hechizo y gestiona su propio tiempo de vida
        // Si se ha desactivado este tick (expiró), deja su zona (si tiene) y vuelve a la pool
        if (!spell->IsActive()) {
            crearZonaAlTerminar(spell.get(), spell->getPosition());
            devolverAlPool(spell.get(), EventoProyectil::Expiracion);
        }
    }
}

// CAMBIO: solo si está activo (evita meter el mismo índice dos veces en la lista libre)
void HechizosGestor::destroySpell(Hechizo* spell) {
    if (perteneceAlPool(spell) && spell->IsActive()) {
        crearZonaAlTerminar(spell, spell->getPosition());   // ha golpeado a un mago
        devolverAlPool(spell, EventoProyectil::Destruccion);
    }
}

// NUEVO: entrada para colisiones (choque con el mundo)
void HechizosGestor::procesarChoqueSuperficie(Hechizo* spell, const glm::vec3& normal, float penetracion,
    std::optional<glm::vec3> puntoImpacto) {
    if (!perteneceAlPool(spell) || !spell->IsActive()) return;
    const ContactoProyectil contacto{
        puntoImpacto ? *puntoImpacto : spell->getPosition() + normal * (penetracion - spell->getRadius()),
        normal, spell->getDirection()
    };
    const int rebotesAntes = spell->getRebotesRestantes();
    spell->alChocarSuperficie(normal, penetracion);
    // Si el hechizo ha decidido desaparecer, deja su zona a ras de la superficie y vuelve al pool
    if (!spell->IsActive()) {
        crearZonaAlTerminar(spell, spell->getPosition() + normal * penetracion);
        devolverAlPool(spell, EventoProyectil::ImpactoSuperficie, &contacto);
    } else if (observarProyectil && spell->getRebotesRestantes() < rebotesAntes) {
        observarProyectil(EventoProyectil::Rebote, *spell, &contacto);
    }
}

void HechizosGestor::procesarReflejo(Hechizo* spell, const glm::vec3& normal, float penetracion, int idDuenoEscudo) {
    if (!perteneceAlPool(spell) || !spell->IsActive()) return;
    spell->reflejar(normal, penetracion, idDuenoEscudo);
}

int HechizosGestor::idPorNombre(const std::string& nombre) const
{
    for (const auto& [id, carta] : cartas) {
        if (carta->getNombre() == nombre) return id;
    }
    return -1;
}

// CAMBIO: antes hacía clear() y el pool quedaba inservible; ahora desactiva todos
void HechizosGestor::emptySpells() {
    for (auto& spell : spellPool) {
        if (spell->IsActive()) devolverAlPool(spell.get(), EventoProyectil::FinCombate);
    }
    if (observarZona) {
        for (const auto& zona : efectosZona) observarZona(EventoZona::Fin, zona);
    }
    efectosZona.clear();
    efectosSobreLanzador.clear();
}

void HechizosGestor::crearZona(const DatosZona& datos, const glm::vec3& posicion, const glm::vec3& direccion,
    const CargaEfecto& carga, int idLanzador) {
    EfectoZona z;
    z.datos = datos;
    z.posicion = posicion;
    z.direccion = direccion;
    // Las zonas que avanzan lo hacen en horizontal, a la altura desde la que se lanzaron
    if (datos.velocidadAvance > 0.0f) {
        const glm::vec3 plana(direccion.x, 0.0f, direccion.z);
        if (glm::length(plana) > 0.0001f) z.direccion = glm::normalize(plana);
    }
    z.carga = carga;
    z.idLanzador = idLanzador;
    z.id = siguienteZona++;
    efectosZona.push_back(std::move(z));
    if (observarZona) observarZona(EventoZona::Creacion, efectosZona.back());
}

// Único sitio de "qué pasa cuando un proyectil termina". Aquí irán otras reacciones
// futuras (soltar más hechizos…) sin que colisiones se entere.
void HechizosGestor::crearZonaAlTerminar(const Hechizo* spell, const glm::vec3& posicion) {
    auto it = hechizhosCatalog.find(spell->getId());
    if (it == hechizhosCatalog.end() || !it->second.zona.tieneZona()) return;
    const SpellDefinitionComponent& def = spell->getDefinition();   // daño ya con modificadores
    crearZona(it->second.zona, posicion, spell->getDirection(),
              { def.id, def.damage, def.element }, spell->getLanzador());
}

void HechizosGestor::envejecerZonas(float deltaTime) {
    efectosZona.erase(std::remove_if(efectosZona.begin(), efectosZona.end(),
        [this](const EfectoZona& z) {
            if (!z.terminado()) return false;
            if (observarZona) observarZona(EventoZona::Fin, z);
            return true;
        }), efectosZona.end());
    for (EfectoZona& z : efectosZona) {
        z.tiempo += deltaTime;
        z.posicion += z.direccion * (z.datos.velocidadAvance * deltaTime);   // 0 = quieta
        if (observarZona) observarZona(EventoZona::Actualizacion, z);
    }
}

const std::unordered_map<int, hechizosTemplate>& HechizosGestor::getCatalogoHechizos() const {
    return hechizhosCatalog;
}

const std::vector<std::unique_ptr<Hechizo>>& HechizosGestor::getActiveHechizos() const {
    return spellPool;
}

// Homing: alta o actualización de un posible objetivo
void HechizosGestor::setPosicionObjetivo(int id, const glm::vec3& posicion) {
    for (int i = 0; i < numObjetivos; ++i) {
        if (objetivos[i].id == id) { objetivos[i].posicion = posicion; return; }
    }
    if (numObjetivos < MAX_OBJETIVOS) objetivos[numObjetivos++] = { id, posicion };
}

const HechizosGestor::ObjetivoHoming* HechizosGestor::buscarObjetivo(int id) const {
    if (id < 0) return nullptr;
    for (int i = 0; i < numObjetivos; ++i) {
        if (objetivos[i].id == id) return &objetivos[i];
    }
    return nullptr;
}

// El objetivo más alineado con la dirección del disparo (nunca el propio lanzador). -1 si no hay.
int HechizosGestor::elegirObjetivo(const glm::vec3& origen, const glm::vec3& direccion, int idLanzador) const {
    int mejor = -1;
    float mejorAlineacion = -2.0f;
    for (int i = 0; i < numObjetivos; ++i) {
        if (objetivos[i].id == idLanzador) continue;
        const glm::vec3 hacia = objetivos[i].posicion - origen;
        const float distancia = glm::length(hacia);
        if (distancia < 0.0001f) continue;
        const float alineacion = glm::dot(direccion, hacia / distancia);   // más alto = más delante
        if (alineacion > mejorAlineacion) { mejorAlineacion = alineacion; mejor = objetivos[i].id; }
    }
    return mejor;
}