#pragma once
#include "global.h"

struct SfxEvent {
	std::string id;
	glm::vec3 position;
	double timeSeconds;
};

struct MusicEvent {
	std::string id;
	double startTime;
	double duration;
	bool loop = true;
};

struct Listener {
	glm::vec3 position{0.0f};
	glm::vec3 forward{ 0.0f, 0.0f, -1.0f };
	glm::vec3 up{ 0.0f, 1.0f, 0.0f };
};

struct MusicAsset { 
	std::string path;
	float volume = 1.0f;
};

struct SfxAsset {
	std::string path;
	float volume = 1.0f;
};

class AudioMixer
{
public:
	static constexpr int SAMPLE_RATE = 48000;
	static constexpr int CHANNELS = 2;

	using listenerAtTime = std::function<Listener(double)>;
	bool loadConfig(const std::string& jsonPath);
	void addMusic(const MusicEvent& e);
	void addSfx(const SfxEvent& e);
	void setListenerFunction(listenerAtTime fn);
	void clear();

	std::vector<int16_t> render(double totalDurationSeconds);

private:
	std::unordered_map<std::string, MusicAsset> m_musicRegistry;
	std::unordered_map<std::string, SfxAsset> m_sfxRegistry;
	std::unordered_map<std::string, std::vector<float>> m_decodeCache;

	float m_masterVolume = 1.0f;
	float m_musicVolume = 1.0f;
	float m_sfxVolume = 1.0f;

	std::vector<MusicEvent> m_musicEvents;
	std::vector<SfxEvent> m_sfxEvents;
	listenerAtTime m_listenerFn;

	const std::vector<float>* decode(const std::string& path);
};