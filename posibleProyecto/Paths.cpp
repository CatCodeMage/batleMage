#include "Paths.h"

#include <cstdlib>
#include <fstream>
#include <memory>

static inline const std::filesystem::path DATA_ROOT = "..";

std::filesystem::path dataPath(const std::string& relative) {
    return DATA_ROOT / relative;
}

namespace {
    const std::string DEFAULT_MAP = "db/map.json";

    std::filesystem::path mapFromEnvironmentVariable() {
        char* value = nullptr;
        if (_dupenv_s(&value, nullptr, "BATTLEMAGE_MAP") != 0) return {};
        const std::unique_ptr<char, decltype(&std::free)> configuredMap(value, std::free);
        return configuredMap && *configuredMap ? dataPath(configuredMap.get()) : std::filesystem::path{};
    }

    // La web escribe la ruta vista desde posibleProyecto/ ("../db/map_nature.json"), la misma base que dataPath.
    // Si falta o no existe (combates viejos, rutas rotas como "./bd/map.json"), se usa la arena.
    // El JSON roto no lanza aqui: ya lo dira la simulacion al leer el mismo fichero.
    std::filesystem::path mapChosenInCombatFile() {
        std::ifstream combatFile(dataPath("db/combat_1.json"));
        if (!combatFile) return {};
        const auto combat = nlohmann::json::parse(combatFile, nullptr, false);
        if (combat.is_discarded() || !combat.contains("map") || !combat["map"].is_string()) return {};
        const std::filesystem::path chosenMap = combat["map"].get<std::string>();
        return std::filesystem::is_regular_file(chosenMap) ? chosenMap : std::filesystem::path{};
    }
}

// Orden: BATTLEMAGE_MAP (para pruebas), el mapa elegido en la web y, si no hay, la arena original
std::filesystem::path mapDataPath() {
    if (const auto fromEnvironment = mapFromEnvironmentVariable(); !fromEnvironment.empty()) return fromEnvironment;
    if (const auto fromCombat = mapChosenInCombatFile(); !fromCombat.empty()) return fromCombat;
    return dataPath(DEFAULT_MAP);
}

std::string audioAssetPath(const std::string& relative) {
    // Los paquetes locales y la web comparten las rutas del catalogo de audio.
    const auto webAsset = dataPath("web/" + relative);
    if (!std::filesystem::exists(relative) && std::filesystem::is_regular_file(webAsset))
        return webAsset.string();
    return relative;
}
