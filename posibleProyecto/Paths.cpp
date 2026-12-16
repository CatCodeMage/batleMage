#include "Paths.h"

#include <cstdlib>
#include <memory>

static inline const std::filesystem::path DATA_ROOT = "..";

std::filesystem::path dataPath(const std::string& relative) {
    return DATA_ROOT / relative;
}

std::filesystem::path mapDataPath() {
    char* value = nullptr;
    if (_dupenv_s(&value, nullptr, "BATTLEMAGE_MAP") != 0)
        return dataPath("db/map.json");
    const std::unique_ptr<char, decltype(&std::free)> configuredMap(value, std::free);
    return dataPath(configuredMap && *configuredMap.get() ? configuredMap.get() : "db/map.json");
}

std::string audioAssetPath(const std::string& relative) {
    // Los paquetes locales y la web comparten las rutas del catalogo de audio.
    const auto webAsset = dataPath("web/" + relative);
    if (!std::filesystem::exists(relative) && std::filesystem::is_regular_file(webAsset))
        return webAsset.string();
    return relative;
}
