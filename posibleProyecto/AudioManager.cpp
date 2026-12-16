#define MINIAUDIO_IMPLEMENTATION
#include "AudioManager.hpp"
#include "Paths.h"
#include "nlohmann/json.hpp"

#include <fstream>
#include <iostream>

using json = nlohmann::json;

AudioManager::~AudioManager() {
    Shutdown();
}

bool AudioManager::Init() {
    if (m_isInitialized) return true;

    if (ma_engine_init(nullptr, &m_engine) != MA_SUCCESS) {
        std::cerr << "[Audio] Error al inicializar ma_engine.\n";
        return false;
    }

    if (ma_sound_group_init(&m_engine, 0, nullptr, &m_musicGroup) != MA_SUCCESS ||
        ma_sound_group_init(&m_engine, 0, nullptr, &m_sfxGroup) != MA_SUCCESS) {
        std::cerr << "[Audio] Error al inicializar los grupos de mezcla.\n";
        ma_engine_uninit(&m_engine);
        return false;
    }

    m_isInitialized = true;
    return true;
}

void AudioManager::Shutdown() {
    if (!m_isInitialized) return;

    if (m_hasMusicLoaded) {
        ma_sound_uninit(&m_currentMusic);
        m_hasMusicLoaded = false;
    }

    ClearRegistries();
    ma_sound_group_uninit(&m_sfxGroup);
    ma_sound_group_uninit(&m_musicGroup);
    ma_engine_uninit(&m_engine);

    m_isInitialized = false;
}

void AudioManager::ClearRegistries() {
    for (size_t i = 0; i < MAX_SFX_VOICES; ++i) {
        if (m_sfxVoiceInUse[i]) {
            ma_sound_uninit(&m_sfxVoices[i]);
            m_sfxVoiceInUse[i] = false;
        }
    }

    for (auto& [id, asset] : m_sfxRegistry) {
        if (asset.isPreloaded && asset.prototype) {
            ma_sound_uninit(asset.prototype.get());
        }
    }

    m_sfxRegistry.clear();
    m_musicRegistry.clear();
}

bool AudioManager::LoadConfig(const std::string& jsonPath) {
    if (!m_isInitialized) return false;

    std::ifstream file(jsonPath);
    if (!file.is_open()) {
        std::cerr << "[Audio] No se pudo abrir: " << jsonPath << "\n";
        return false;
    }

    json config;
    try {
        file >> config;
    } catch (const json::parse_error& e) {
        std::cerr << "[Audio] Error de sintaxis JSON: " << e.what() << "\n";
        return false;
    }

    ClearRegistries();

    // 1. Configurar volúmenes de buses
    if (config.contains("buses")) {
        const auto& buses = config["buses"];
        auto applyBus = [&](const std::string& key, AudioBus bus) {
            if (buses.contains(key)) {
                float vol = buses[key].value("volume", 1.0f);
                bool muted = buses[key].value("muted", false);
                SetVolume(bus, muted ? 0.0f : vol);
            }
        };
        applyBus("master", AudioBus::Master);
        applyBus("music",  AudioBus::Music);
        applyBus("sfx",    AudioBus::SFX);
    }

    // 2. Registrar música y precargar SFX
    if (config.contains("assets")) {
        const auto& assets = config["assets"];

        if (assets.contains("music") && assets["music"].is_array()) {
            for (const auto& item : assets["music"]) {
                std::string id = item.value("id", "");
                std::string path = item.value("path", "");
                if (id.empty() || path.empty()) continue;

                m_musicRegistry[id] = MusicAsset{
                    audioAssetPath(path),
                    item.value("loop", true),
                    item.value("volume", 1.0f)
                };
            }
        }

        if (assets.contains("sfx") && assets["sfx"].is_array()) {
            for (const auto& item : assets["sfx"]) {
                std::string id = item.value("id", "");
                std::string path = item.value("path", "");
                if (id.empty() || path.empty()) continue;

                SfxAsset sfx;
                sfx.path = audioAssetPath(path);
                sfx.volume = item.value("volume", 1.0f);

                if (item.value("preload", false)) {
                    sfx.prototype = std::make_unique<ma_sound>();
                    ma_result res = ma_sound_init_from_file(
                        &m_engine,
                        sfx.path.c_str(),
                        MA_SOUND_FLAG_DECODE,
                        &m_sfxGroup,
                        nullptr,
                        sfx.prototype.get()
                    );

                    if (res == MA_SUCCESS) {
                        ma_sound_set_volume(sfx.prototype.get(), sfx.volume);
                        sfx.isPreloaded = true;
                    } else {
                        sfx.prototype.reset();
                        std::cerr << "[Audio] No se pudo precargar SFX: " << id << "\n";
                    }
                }

                m_sfxRegistry[id] = std::move(sfx);
            }
        }
    }

    return true;
}

bool AudioManager::PlayMusic(const std::string& id) {
    if (!m_isInitialized) return false;

    auto it = m_musicRegistry.find(id);
    if (it == m_musicRegistry.end()) {
        std::cerr << "[Audio] ID de música no encontrado: " << id << "\n";
        return false;
    }

    if (m_hasMusicLoaded) {
        ma_sound_stop(&m_currentMusic);
        ma_sound_uninit(&m_currentMusic);
        m_hasMusicLoaded = false;
    }

    const auto& asset = it->second;
    ma_uint32 flags = MA_SOUND_FLAG_STREAM | MA_SOUND_FLAG_ASYNC;

    if (ma_sound_init_from_file(&m_engine, asset.path.c_str(), flags, &m_musicGroup, nullptr, &m_currentMusic) != MA_SUCCESS) {
        return false;
    }
    ma_sound_set_spatialization_enabled(&m_currentMusic, MA_FALSE);
    ma_sound_set_looping(&m_currentMusic, asset.loop ? MA_TRUE : MA_FALSE);
    ma_sound_set_volume(&m_currentMusic, asset.volume);
    ma_sound_start(&m_currentMusic);
    m_hasMusicLoaded = true;
    return true;
}

//Reproducción 2D (desactiva espacialización para que no baje el volumen al mover la cámara)
void AudioManager::PlaySFX(const std::string& id) {
    if (!m_isInitialized) return;

    auto it = m_sfxRegistry.find(id);
    if (it == m_sfxRegistry.end()) return;

    auto& asset = it->second;
    if (!asset.isPreloaded || !asset.prototype) {
        ma_engine_play_sound(&m_engine, asset.path.c_str(), &m_sfxGroup);
        return;
    }

    if (ma_sound* voice = AcquireVoiceSlot(asset)) {
        ma_sound_set_spatialization_enabled(voice, MA_FALSE); // Audio 2D puro
        ma_sound_start(voice);
    }
}
// Reproducción 3D posicional
void AudioManager::PlaySFX3D(const std::string& id, const glm::vec3& position, float minDistance, float maxDistance, float rolloff) {
    if (!m_isInitialized) return;

    auto it = m_sfxRegistry.find(id);
    if (it == m_sfxRegistry.end() || !it->second.isPreloaded || !it->second.prototype) return;

    if (ma_sound* voice = AcquireVoiceSlot(it->second)) {
        ma_sound_set_spatialization_enabled(voice, MA_TRUE);
        ma_sound_set_position(voice, position.x, position.y, position.z);
        
        // Modelo de atenuación (linear: llega a volumen 0 exacto en maxDistance; inverse: caída realista)
        ma_sound_set_attenuation_model(voice, ma_attenuation_model_linear);
        ma_sound_set_min_distance(voice, minDistance);
        ma_sound_set_max_distance(voice, maxDistance);
        ma_sound_set_rolloff(voice, rolloff);

        ma_sound_start(voice);
    }
}

void AudioManager::StopMusic() {
    if (!m_isInitialized || !m_hasMusicLoaded) return;
    ma_sound_stop(&m_currentMusic);
    ma_sound_seek_to_pcm_frame(&m_currentMusic, 0);
}

void AudioManager::PauseMusic(bool pause) {
    if (!m_isInitialized || !m_hasMusicLoaded) return;
    if (pause) ma_sound_stop(&m_currentMusic);
    else       ma_sound_start(&m_currentMusic);
}

void AudioManager::PauseSFX(bool pause) {
    if (!m_isInitialized) return;
    if (pause) ma_sound_group_stop(&m_sfxGroup);
    else       ma_sound_group_start(&m_sfxGroup);
}

void AudioManager::SetVolume(AudioBus bus, float volume) {
    if (!m_isInitialized) return;
    if (volume < 0.0f) volume = 0.0f;

    switch (bus) {
        case AudioBus::Master: ma_engine_set_volume(&m_engine, volume); break;
        case AudioBus::Music:  ma_sound_group_set_volume(&m_musicGroup, volume); break;
        case AudioBus::SFX:    ma_sound_group_set_volume(&m_sfxGroup, volume); break;
    }
}

float AudioManager::GetVolume(AudioBus bus) const {
    if (!m_isInitialized) return 0.0f;
    switch (bus) {
        case AudioBus::Master: return ma_engine_get_volume(const_cast<ma_engine*>(&m_engine));
        case AudioBus::Music:  return ma_sound_group_get_volume(&m_musicGroup);
        case AudioBus::SFX:    return ma_sound_group_get_volume(&m_sfxGroup);
        default:               return 0.0f;
    }
}

// 1. Actualizar la cámara (Listener 0)
void AudioManager::SetListenerTransform(const glm::vec3& position, const glm::vec3& forward, const glm::vec3& up) {
    if (!m_isInitialized) return;
    ma_engine_listener_set_position(&m_engine, 0, position.x, position.y, position.z);
    ma_engine_listener_set_direction(&m_engine, 0, forward.x, forward.y, forward.z);
    ma_engine_listener_set_world_up(&m_engine, 0, up.x, up.y, up.z);
}

// 2. Helper para clonar el sonido en el pool
ma_sound* AudioManager::AcquireVoiceSlot(SfxAsset& asset) {
    size_t slot = m_nextVoiceIndex;
    m_nextVoiceIndex = (m_nextVoiceIndex + 1) % MAX_SFX_VOICES;

    if (m_sfxVoiceInUse[slot]) {
        ma_sound_stop(&m_sfxVoices[slot]);
        ma_sound_uninit(&m_sfxVoices[slot]);
        m_sfxVoiceInUse[slot] = false;
    }

    if (ma_sound_init_copy(&m_engine, asset.prototype.get(), 0, &m_sfxGroup, &m_sfxVoices[slot]) == MA_SUCCESS) {
        m_sfxVoiceInUse[slot] = true;
        return &m_sfxVoices[slot];
    }
    return nullptr;
}