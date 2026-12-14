#include "Paths.h"

static inline const std::filesystem::path DATA_ROOT = "..";

std::filesystem::path dataPath(const std::string& relative) {
    return DATA_ROOT / relative;
}

std::string audioAssetPath(const std::string& relative) {
    // Los paquetes locales y la web comparten las rutas del catalogo de audio.
    const auto webAsset = dataPath("web/" + relative);
    if (!std::filesystem::exists(relative) && std::filesystem::is_regular_file(webAsset))
        return webAsset.string();
    return relative;
}