
#include "jsonManager.h"
#include "CombatSimulation.h"
#include "sistema_particulas/logica/ParticleJson.h"

#include <cmath>
#include <unordered_set>

using json = nlohmann::json;

const std::string SPELLS_PATH = "../db/spells.json";
const std::string SPELLS_ZONE_PATH = "../db/spells_zone.json";   // hechizos con zona (de momento aparte)
const std::string PLAYERS_PATH = "../db/players.json";
const std::string ENTITIES_PATH = "../db/entities.json";
const std::string CARDS_PATH = "../db/cards.json";


json ReplayAnimationState::record(int id, const char* entity, const char* nextAction,
	std::size_t frame, bool restart) {
	if (action != nextAction || restart) {
		action = nextAction;
		startFrame = frame;
	}
	return {
		{ "id", id },
		{ "entity", entity },
		{ "animation", action },
		{ "animationStartFrame", startFrame }
	};
}

ElementType parseElement(std::string element) {
    if (element == "fire")      return ElementType::Fire;
    if (element == "ice")       return ElementType::ICE;
    if (element == "lightning") return ElementType::Lightning;
    if (element == "wind")      return ElementType::Wind;
    if (element == "water")     return ElementType::Water;
    if (element == "physical")  return ElementType::Physical;
    if (element == "earth")     return ElementType::Earth;
    if (element == "arcane")    return ElementType::Arcane;
    if (element == "poison")    return ElementType::Poison;
    return ElementType::Physical;
}

// "line" (y el "cone" antiguo) -> proyectil
static CastType parseCastType(const std::string& s) {
    if (s == "area") return CastType::AreaOfEffect;
    if (s == "self") return CastType::Self;
    return CastType::Projectile;
}

// "zone": { "shape": "sphere"|"cone"|"box"|"tornado", medidas…, "scale_start"?, "duration"?, "tick_interval"?, "move_speed"?, "reflects"? }
static DatosZona parseZona(const json& z, const std::string& nombreHechizo) {
    DatosZona d;
    const std::string shape = z.value("shape", std::string("sphere"));
    if (shape == "sphere") {
        d.forma = Esfera{ z.at("radius").get<float>() };
    } else if (shape == "cone") {
        d.forma = Cono{ z.at("range").get<float>(), z.value("angle", 60.0f), z.value("height", 100.0f) };
    } else if (shape == "box") {
        const auto s = z.at("size").get<std::vector<float>>();   // [ancho, alto, largo]
        d.forma = Caja{ s.at(0), s.at(1), s.at(2) };
    } else if (shape == "tornado") {
        d.forma = Tornado{ z.at("radius_top").get<float>(), z.value("height", 4.0f) };
    } else {
        std::cerr << "[spells] " << nombreHechizo << ": forma de zona desconocida \"" << shape << "\"\n";
        return d;   // sin zona
    }
    d.escalaInicial = z.value("scale_start", 1.0f);
    d.duracion      = z.value("duration", 0.0f);
    d.intervaloDano = z.value("tick_interval", 0.0f);
    d.velocidadAvance = z.value("move_speed", 0.0f);
    d.reflejaProyectiles = z.value("reflects", false);
    return d;
}

// Lee un archivo de hechizos. 'id' continúa entre archivos para que no se repitan.
static void leerArchivoHechizos(const std::string& ruta, HechizosGestor& spellManager, int& id, bool obligatorio) {
    constexpr float DEFAULT_SPELL_COST = 10.0f;

    // La IA calcula el alcance como velocidad x tiempo de vida.
    constexpr float SPELL_LIFETIME_SECONDS = 3.0f;

    std::ifstream spells(ruta);
    if (!spells.is_open()) {
        if (obligatorio) std::cout << "No file found: " << ruta << std::endl;
        return;
    }

    json j;
    spells >> j;

    for (auto& [name, spell] : j.items()) {
        if (spellManager.idPorNombre(name) >= 0) {
            std::cerr << "[" << ruta << "] hechizo repetido \"" << name << "\", se ignora\n";
            continue;
        }

        ElementType elem = parseElement(spell["element"]);

        glm::vec3 scaleVec(
            spell["scale"][0].get<float>(),
            spell["scale"][1].get<float>(),
            spell["scale"][2].get<float>()
        );

        // Tipo de movimiento. Si no se especifica: parabolico si gravityMultiplier > 0, si no lineal.
        const float gravityMultiplier = spell.value<float>("gravityMultiplier", 0.0f);
        MovementPattern pattern = (gravityMultiplier > 0.0f)
            ? MovementPattern::Parabolic
            : MovementPattern::Linear;
        if (spell.contains("movement_pattern")) {
            const std::string movementName = spell.value("movement_pattern", std::string("linear"));
            if (movementName == "parabolic")   pattern = MovementPattern::Parabolic;
            else if (movementName == "linear") pattern = MovementPattern::Linear;
        }

        // Cómo se entrega ("line" / "area" / "self") y qué zona deja (opcional)
        CastType castType = parseCastType(spell.value("cast_type", std::string("line")));
        const DatosZona zona = spell.contains("zone") ? parseZona(spell["zone"], name) : DatosZona{};

        // Compatibilidad con spells.json: "area" sin "zone" sigue siendo proyectil, como hasta ahora
        if (castType == CastType::AreaOfEffect && !zona.tieneZona()) castType = CastType::Projectile;

        spellManager.registrarHechizo(
            id,
            name,
            elem,
            spell.value<float>("cost", DEFAULT_SPELL_COST),
            spell["damage"].get<float>(),
            spell["cooldown"].get<float>(),
            spell["speed"].get<float>(),
            spell["radious"].get<float>(),
            scaleVec,
            SPELL_LIFETIME_SECONDS,
            pattern,
            castType,
            zona,
            gravityMultiplier
        );

        id++;
    }
}

void readSpells(HechizosGestor& spellManager) {
    int id = 0;
    leerArchivoHechizos(SPELLS_PATH, spellManager, id, true);
    leerArchivoHechizos(SPELLS_ZONE_PATH, spellManager, id, false);   // opcional: si no existe, no pasa nada
}

static uint32_t parseEtiqueta(const std::string& tag) {
	if (tag == "bounce") return ETQ_REBOTE;
	if (tag == "homing") return ETQ_HOMING;   // reservada: aún no hace nada
	if(tag == "zigzag") return ETQ_ZIGZAG;
	std::cerr << "[cartas.json] etiqueta desconocida: " << tag << "\n";
	return ETQ_NINGUNA;
}

void readCards(HechizosGestor& spellManager)
{
	std::ifstream file(CARDS_PATH);
	if (!file.is_open()) {
		std::cerr << "[cartas.json] no encontrado: no se cargan cartas\n";
		return;
	}
	try {
		json j;
		file >> j;
		for (auto& [name, card] : j.items()) {
			const int id = card.at("id").get<int>();
			const std::string type = card.at("type").get<std::string>();
			const float mana = card.value("mana", 0.0f);
			const float castDelay = card.value("cast_delay", 0.0f);
			
			if (type == "modifier") {
				const json mods = card.value("mods", json::object());
				ModificadoresDisparo m;
				m.danoExtra = mods.value("damage_extra", 0.0f);
				m.multVelocidad = mods.value("speed_mult", 1.0f);
				m.lifetimeExtra = mods.value("lifetime_extra", 0.0f);
				m.dispersionExtra = mods.value("spread_extra", 0.0f);
				m.gravedadExtra = mods.value("gravity_extra", 0.0f);
				m.homingGiro = mods.value("homing_turn", 0.0f);
				m.homingRetardo = mods.value("homing_delay", 0.0f);
				m.homingCono = mods.value("homing_cone", 0.0f);
				m.rebotes = mods.value("bounces", 0);
				for (const std::string& tag : mods.value("tags", std::vector<std::string>{}))
					m.etiquetas |= parseEtiqueta(tag);
				if (m.rebotes > 0) m.etiquetas |= ETQ_REBOTE;   // "bounces" ya implica rebote
				if (m.homingGiro > 0.0f) m.etiquetas |= ETQ_HOMING;   // "homing_turn" ya implica homing
				spellManager.registrarModificador(id, name, mana, castDelay, m);
				
			}
			else if (type == "multicast") {
				spellManager.registrarMulticast(id, name, mana, castDelay, card.at("draws").get<int>());
			}
			else if (type == "reset") {
				spellManager.registrarReinicio(id, name, mana, castDelay);
			}
			else {
				std::cerr << "[cartas.json] tipo desconocido en " << name << ": " << type << "\n";
				
			}
			
		}
		
	}
	catch (const std::exception& e) {
		std::cerr << "[cartas.json] " << e.what() << "\n";
	}
}

std::vector<std::string> getPlayers() {
    try {
        std::vector<std::string> playerOptions;

        std::ifstream players(PLAYERS_PATH);

        if (!players.is_open())
        {
            return {};
        }

        json j;
        players >> j;

        for (auto& [key, value] : j.items()) {
            playerOptions.push_back(key);
        }

        return playerOptions;
    }
    catch (const std::exception& e) {
        std::cout << e.what() << std::endl;

        return {};
    }
}

static glm::vec3 replayVector(const json& values) {
	return { values.at(0).get<float>(), values.at(1).get<float>(), values.at(2).get<float>() };
}

static ModelId entityModel(const json& catalog, const std::string& key, const ModelLibrary& models) {
	const json& definition = catalog.at(key);

	if (definition.contains("asset")) {
		const auto& asset = definition.at("asset").get_ref<const std::string&>();
		if (!models.has(asset))
			throw std::runtime_error("asset desconocido: '" + asset + "'");
		return models.find(asset);
	}

	if (!models.has(key))
		throw std::runtime_error("modelo no registrado en ModelLibrary: '" + key + "'");
	return models.find(key);
}

static std::string resolveSfxId(const std::string& spellName) 
{
	static const std::unordered_map<std::string, std::string> kMap = {
		{ "fire_ball",          "fire_spell" },
		{ "ice_lance",          "ice_spell" },
		{ "earth_spike",        "earth_spell" },
		{ "lightning_bolt",     "lightning_bolt" },
		{ "water_jet",          "water_spell" },
		{ "wind_blade",         "wind_spell" },
		{ "dagger_barrage",     "dagger_throw" },
		{ "arcane_ray",         "arcane_ray" },
		{ "meteor",             "meteor" },
		{ "bomb",               "bomb_throw" },
		{ "zona_bomb",          "bomb_explosion" },
		{ "poison_bomb",        "poison_bomb" },
		{ "ice_shard",          "ice_shard" },
		{ "chain_lightning",    "chain_lightning" },
		{ "poison_cloud",       "poison_cloud" },
		{ "flame_wall",         "flame_wall" },
		{ "zona_fire_wall",     "fire_wall" },
		{ "zona_frost_nova",    "frost_nova" },
		{ "zona_thunder_storm", "thunder_storm" },
		{ "zona_arcane_nova",   "arcane_nova" },
		{ "zona_dragon_breath", "dragon_breath" },
		{ "water_beam",         "water_beam" },
		{ "zona_water_beam",    "water_beam" },
		{ "zona_tornado",       "tornado" },
		{ "arcane_shield",      "arcane_shield" },
		{ "healing",            "healing" },
		{ "self_heal",          "self_heal" }
	};
	auto it = kMap.find(spellName);
	return (it != kMap.end()) ? it->second : "";
}
// Los hechizos con efecto propio los dibuja IceLanceVFX; drawObjects deja de pintar su modelo simple
static void markSpellEffect(Entidad& entity, const std::string& spellName) {
	entity.isIceLance = spellName == "ice_lance";
	entity.isFireBall = spellName == "fire_ball";
	entity.isLightningBolt = spellName == "lightning_bolt";
	entity.isEarthSpike = spellName == "earth_spike";
	entity.isWindBlade = spellName == "wind_blade";
	entity.isWaterBolt = spellName == "water_jet";
	entity.isDaggerBarrage = spellName == "dagger_barrage";
	entity.isBomb = spellName == "bomb";
	entity.isFireWall = spellName == "zona_fire_wall";
	entity.isTornado = spellName == "zona_tornado";
	entity.isMeteor = spellName == "meteor";
	entity.isThunderStorm = (spellName == "zona_thunder_storm" || spellName == "thunder_storm");
	entity.isDragonBreath = (spellName == "zona_dragon_breath" || spellName == "dragon_breath");
	entity.isArcaneNova = (spellName == "zona_arcane_nova" || spellName == "arcane_nova");
	entity.isFrostNova = (spellName == "zona_frost_nova" || spellName == "frost_nova");
	entity.isArcaneRay = spellName == "arcane_ray";
	entity.sfxId = resolveSfxId(spellName);
}

FramesData generateCombat(const ModelLibrary& modelLib, const std::filesystem::path& replayFile) {
	std::ifstream replayStream(replayFile);
	if (!replayStream) throw std::runtime_error("no se puede abrir " + replayFile.string());
	return generateCombat(modelLib, replayFile, json::parse(replayStream));
}

FramesData generateCombat(const ModelLibrary& modelLib, const std::filesystem::path& replayFile, const json& replay) {
	std::ifstream entitiesStream(ENTITIES_PATH);
	if (!entitiesStream) throw std::runtime_error("no se puede abrir " + ENTITIES_PATH);

	const json catalog = json::parse(entitiesStream);

	// Leer dimensiones reales de la hitbox conica de dragon_breath desde spells_zone.json (fuente de verdad)
	float dragonConeRange = 5.0f;
	float dragonConeAngle = 45.0f;
	float dragonConeHeight = 2.0f;
	{
		std::ifstream zoneStream(SPELLS_ZONE_PATH);
		if (zoneStream) {
			const json zoneJson = json::parse(zoneStream);
			if (zoneJson.contains("dragon_breath") && zoneJson["dragon_breath"].contains("zone")) {
				const auto& dz = zoneJson["dragon_breath"]["zone"];
				dragonConeRange  = dz.value("range",  dragonConeRange);
				dragonConeAngle  = dz.value("angle",  dragonConeAngle);
				dragonConeHeight = dz.value("height", dragonConeHeight);
			}
		}
	}
	// Leer radios reales de las hitboxes esfericas de arcane_nova y frost_nova desde spells.json (fuente de verdad)
	float arcaneNovaRadius = 5.0f;
	float frostNovaRadius = 6.0f;
	{
		std::ifstream spellsStream(SPELLS_PATH);
		if (spellsStream) {
			const json spellsJson = json::parse(spellsStream);
			if (spellsJson.contains("arcane_nova")) {
				const auto& an = spellsJson["arcane_nova"];
				if (an.contains("zone") && an["zone"].contains("radius")) {
					arcaneNovaRadius = an["zone"].value("radius", arcaneNovaRadius);
				} else if (an.contains("radious")) {
					arcaneNovaRadius = an.value("radious", arcaneNovaRadius);
				}
			}
			if (spellsJson.contains("frost_nova")) {
				const auto& fn = spellsJson["frost_nova"];
				if (fn.contains("zone") && fn["zone"].contains("radius")) {
					frostNovaRadius = fn["zone"].value("radius", frostNovaRadius);
				} else if (fn.contains("radious")) {
					frostNovaRadius = fn.value("radious", frostNovaRadius);
				}
			}
		}
	}
	const auto& frames = replay.at("frames");
	FramesData result;
	result.ticksPerSecond = replay.value("metadata", json::object())
		.value("ticksPerSecond", CombatSimulation::TICKS_PER_SECOND);
	if (!frames.is_array() || frames.empty() || result.ticksPerSecond <= 0)
		throw std::runtime_error("replay sin frames o con frecuencia invalida: " + replayFile.string());

	const auto particleStyles = replay.find("particleStyles");
	const auto particleFrames = replay.find("particleFrames");
	if ((particleStyles == replay.end()) != (particleFrames == replay.end()))
		throw std::runtime_error("El replay debe incluir particleStyles y particleFrames juntos: " + replayFile.string());
	if (particleStyles != replay.end()) {
		result.particleStyles = bm::particles::particleJson::leerEstilos(*particleStyles);
		result.particleFrames = bm::particles::particleJson::leerFrames(*particleFrames, result.particleStyles, frames.size());
	}

	result.combat.reserve(frames.size());
	std::unordered_map<EntityId, size_t> firstFrameOfSpell;
	std::unordered_map<EntityId, size_t> lastFrameOfSpell;
	struct TrackedMovingZone {
		EntityId id = INVALID_ENTITY;
		glm::vec2 xz = glm::vec2(0.0f);
		bool matched = false;
	};
	struct TrackedStaticZone {
		EntityId id = INVALID_ENTITY;
		std::string name;
		int qx = 0;
		int qz = 0;
		bool matched = false;
	};
	std::vector<TrackedMovingZone> prevTornados;
	std::vector<TrackedStaticZone> prevStaticZones;
	EntityId nextSyntheticTornadoId = 2000000;
	EntityId nextSyntheticStaticId = 3000000;
	for (const auto& frame : frames) {
		const size_t frameIndex = result.combat.size();
		std::vector<Entidad> entities;
		entities.reserve(frame.size());
		std::unordered_set<EntityId> entityIds;
		for (auto& pt : prevTornados) pt.matched = false;
		for (auto& ps : prevStaticZones) ps.matched = false;
		std::vector<TrackedMovingZone> currTornados;
		std::vector<TrackedStaticZone> currStaticZones;
		for (const auto& record : frame) {
			Entidad entity;
			entity.transform.pos = replayVector(record.at(0));
			entity.transform.rot = replayVector(record.at(1));
			const json* definition = nullptr;

			// El cuarto elemento puede contener solo el ID de un hechizo.
			const json* extra = (record.size() > 3 && record[3].is_object()) ? &record[3] : nullptr;
			if (extra) {
				entity.id = extra->value("id", INVALID_ENTITY);
				if (entity.id < INVALID_ENTITY ||
					(entity.id != INVALID_ENTITY && !entityIds.insert(entity.id).second)) {
					throw std::runtime_error("id de entidad invalido o repetido en un frame del replay");
				}
			}

			if (extra && extra->contains("animation")) {
				const auto& character = *extra;
				entity.characterId = entity.id;
				entity.animation = character.at("animation").get<std::string>();
				entity.animationStartFrame = character.at("animationStartFrame").get<int>();
				if (entity.characterId == INVALID_ENTITY ||
					entity.animationStartFrame < 0 || size_t(entity.animationStartFrame) > result.combat.size()) {
					throw std::runtime_error("id o inicio de animacion invalido en el replay");
				}

				const auto& entityKey = character.at("entity").get_ref<const std::string&>();
				const auto& key = catalog.contains(entityKey) ? entityKey : record.at(2).get_ref<const std::string&>();
				const std::string model = character.value("model", "");
				const ModelId baseModel = modelLib.has(model) && modelLib.get(modelLib.find(model)).skinned
					? modelLib.find(model) : entityModel(catalog, key, modelLib);
				if (modelLib.get(baseModel).skinned) {
					entity.model = baseModel;
					definition = &catalog.at(key);
				}
			}
			if (!definition) {
				const std::string fallbackKey = record.at(2).get_ref<const std::string&>();
				entity.model = entityModel(catalog, fallbackKey, modelLib);
				definition = &catalog.at(fallbackKey);
			}
			entity.transform.scale = replayVector(definition->at("scale"));
			const std::string& recordName = record.at(2).get_ref<const std::string&>();
			const bool isSpellWithId = extra && !extra->contains("animation") && entity.id != INVALID_ENTITY;
			const bool isZoneVfx = (recordName.rfind("zona_", 0) == 0) ||
    								recordName == "water_beam" || recordName == "arcane_shield" ||
    								recordName == "healing" || recordName == "self_heal";
			if (isSpellWithId || isZoneVfx) {
				markSpellEffect(entity, recordName);
				if (entity.isDragonBreath) {
					entity.coneRange    = dragonConeRange;
					entity.coneAngleDeg = dragonConeAngle;
					entity.coneHeight   = dragonConeHeight;
				}
				if (entity.isArcaneNova) {
					entity.zoneRadius = arcaneNovaRadius;
				}
				if (entity.isFrostNova) {
					entity.zoneRadius = frostNovaRadius;
				}
				EntityId trackId = entity.id;
				if (trackId == INVALID_ENTITY) {
					if (entity.isTornado) {
						// Seguimiento determinista por proximidad XZ para tornados en movimiento sin id explicito
						const glm::vec2 curXZ(entity.transform.pos.x, entity.transform.pos.z);
						float bestDist2 = 0.65f * 0.65f;
						int bestIdx = -1;
						for (size_t i = 0; i < prevTornados.size(); ++i) {
							if (prevTornados[i].matched) continue;
							const glm::vec2 diff = curXZ - prevTornados[i].xz;
							const float d2 = glm::dot(diff, diff);
							if (d2 <= bestDist2) {
								bestDist2 = d2;
								bestIdx = static_cast<int>(i);
							}
						}
						if (bestIdx >= 0) {
							prevTornados[bestIdx].matched = true;
							trackId = prevTornados[bestIdx].id;
						} else {
							trackId = nextSyntheticTornadoId++;
						}
						currTornados.push_back({ trackId, curXZ, false });
					} else {
						// Seguimiento determinista por (nombre, posicion cuantizada) con continuidad de frames:
						// evita colisiones entre hechizos distintos o lanzamientos repetidos en la misma posicion
						const int qx = static_cast<int>(std::round(entity.transform.pos.x * 10.0f));
						const int qz = static_cast<int>(std::round(entity.transform.pos.z * 10.0f));
						int matchIdx = -1;
						for (size_t i = 0; i < prevStaticZones.size(); ++i) {
							if (prevStaticZones[i].matched) continue;
							if (prevStaticZones[i].qx == qx && prevStaticZones[i].qz == qz && prevStaticZones[i].name == recordName) {
								matchIdx = static_cast<int>(i);
								break;
							}
						}
						if (matchIdx >= 0) {
							prevStaticZones[matchIdx].matched = true;
							trackId = prevStaticZones[matchIdx].id;
						} else {
							trackId = nextSyntheticStaticId++;
						}
						currStaticZones.push_back({ trackId, recordName, qx, qz, false });
					}
				}
				const size_t firstFrame = firstFrameOfSpell.try_emplace(trackId, frameIndex).first->second;
				lastFrameOfSpell[trackId] = frameIndex;
				entity.animationAge = double(frameIndex - firstFrame) / result.ticksPerSecond;
				entity.poolIndex = static_cast<int>(trackId);
			}
			entities.push_back(std::move(entity));
		}
		prevTornados = std::move(currTornados);
		prevStaticZones = std::move(currStaticZones);
		result.combat.push_back(std::move(entities));
	}

	// Asignar duracion real observada en el replay a las zonas VFX (adapta fases a modificadores de duracion)
	for (auto& frameEntities : result.combat) {
		for (auto& entity : frameEntities) {
			if ((entity.isTornado || entity.isFireWall || entity.isThunderStorm || entity.isDragonBreath || entity.isArcaneNova || entity.isFrostNova) && entity.poolIndex >= 0) {
				const EntityId tid = static_cast<EntityId>(entity.poolIndex);
				auto itFirst = firstFrameOfSpell.find(tid);
				auto itLast = lastFrameOfSpell.find(tid);
				if (itFirst != firstFrameOfSpell.end() && itLast != lastFrameOfSpell.end()) {
					entity.zoneDuration = double(itLast->second - itFirst->second + 1) / result.ticksPerSecond;
				}
			}
		}
	}

	if (replay.contains("impacts") && replay["impacts"].is_array()) {
		for (const auto& item : replay["impacts"]) {
			ImpactVFX vfx;
			vfx.type = item.value("type", std::string());
			if (item.contains("position")) vfx.position = replayVector(item.at("position"));
			if (item.contains("normal")) {
				vfx.normal = replayVector(item.at("normal"));
				if (glm::length(vfx.normal) > 0.0001f)
					vfx.normal = glm::normalize(vfx.normal);
				else
					vfx.normal = glm::vec3(0.0f, 1.0f, 0.0f);
			}
			vfx.startTick = item.value("startTick", 0);
			vfx.duration = item.value("duration", 1.9f);
			result.impacts.push_back(std::move(vfx));
		}
	}

	return result;
}
