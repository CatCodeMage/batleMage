#pragma once

#include <string>
#include <unordered_map>
#include <array>
#include <memory>
#include <glm/glm.hpp>
#include "miniaudio.h"

enum class AudioBus {
    Master,
    Music,
    SFX
};

class AudioManager {
public:
    AudioManager() = default;
    ~AudioManager();

    AudioManager(const AudioManager&) = delete;
    AudioManager& operator=(const AudioManager&) = delete;

    bool Init();
    void Shutdown();
    bool LoadConfig(const std::string& jsonPath);

    // Actualizar posición y orientación de la cámara (llamar en cada frame)
    void SetListenerTransform(const glm::vec3& position, const glm::vec3& forward, const glm::vec3& up = glm::vec3(0.0f, 1.0f, 0.0f));

    // Reproducción 2D (sin atenuación por distancia)
    bool PlayMusic(const std::string& id);
    void PlaySFX(const std::string& id);

    // Reproducción 3D (con atenuación y paneo según distancia a la cámara)
    void PlaySFX3D(const std::string& id, const glm::vec3& position, float minDistance = 1.0f, float maxDistance = 50.0f, float rolloff = 1.0f);

    void StopMusic();
    void PauseMusic(bool pause);
    void PauseSFX(bool pause);
    void SetVolume(AudioBus bus, float volume);
    float GetVolume(AudioBus bus) const;

private:
    struct MusicAsset {
        std::string path;
        bool loop = true;
        float volume = 1.0f;
    };

    struct SfxAsset {
        std::string path;
        float volume = 1.0f;
        bool isPreloaded = false;
        std::unique_ptr<ma_sound> prototype;
    };

    void ClearRegistries();

    // Helper interno para obtener un slot libre del pool
    ma_sound* AcquireVoiceSlot(SfxAsset& asset);

    ma_engine m_engine{};
    ma_sound_group m_musicGroup{};
    ma_sound_group m_sfxGroup{};

    ma_sound m_currentMusic{};
    bool m_hasMusicLoaded = false;
    bool m_isInitialized = false;

    std::unordered_map<std::string, MusicAsset> m_musicRegistry;
    std::unordered_map<std::string, SfxAsset> m_sfxRegistry;

    static constexpr size_t MAX_SFX_VOICES = 32;
    std::array<ma_sound, MAX_SFX_VOICES> m_sfxVoices{};
    std::array<bool, MAX_SFX_VOICES> m_sfxVoiceInUse{};
    size_t m_nextVoiceIndex = 0;
};