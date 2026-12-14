#include "AudioMixer.h"
#include "Paths.h"
#include "miniaudio.h"
#include "nlohmann/json.hpp"
#include <fstream>
#include <iostream>
#include <cmath>
#include <algorithm>

using json = nlohmann::json;

namespace {
	void mixInto(std::vector<float>& dst, const std::vector<float>& src, size_t dstStartFrame, float gainL, float gainR,
		bool loop, size_t maxDstFrames) {
		const size_t srcFrames = src.size() / AudioMixer::CHANNELS;

		if (srcFrames != 0)
		{
			size_t dstFrame = dstStartFrame;
			size_t srcFrame = 0;

			while (dstFrame < maxDstFrames) {
				if (srcFrame >= srcFrames) {
					if (!loop) {
						break;
					}

					srcFrame = 0;
				}

				dst[dstFrame * AudioMixer::CHANNELS + 0] += src[srcFrame * AudioMixer::CHANNELS + 0] * gainL;
				dst[dstFrame * AudioMixer::CHANNELS + 1] += src[srcFrame * AudioMixer::CHANNELS + 1] * gainR;

				++dstFrame; ++srcFrame;
			}
		}
	}
}

bool AudioMixer::loadConfig(const std::string& jsonPath) {
    std::ifstream f(jsonPath);
    if (!f) {
        return false;
    }
    
    json cfg;
    
    f >> cfg;

    if (cfg.contains("buses")) {
        const auto& b = cfg["buses"];
        if (b.contains("master")) {
            m_masterVolume = b["master"].value("volume", 1.0f);
        }
        if (b.contains("music"))  {
            m_musicVolume = b["music"].value("volume", 1.0f);
        }
        if (b.contains("sfx")) {
            m_sfxVolume = b["sfx"].value("volume", 1.0f);
        }
    }
    if (cfg.contains("assets")) {
        const auto& a = cfg["assets"];
        if (a.contains("music") && a["music"].is_array()) {
            for (const auto& it : a["music"]) {
                const std::string id = it.value("id", "");
                if (id.empty()) continue;
                m_musicRegistry[id] = { audioAssetPath(it.value("path", "")), it.value("volume", 1.0f) };
            }
        }
        if (a.contains("sfx") && a["sfx"].is_array()) {
            for (const auto& it : a["sfx"]) {
                const std::string id = it.value("id", "");
                if (id.empty()) continue;
                m_sfxRegistry[id] = { audioAssetPath(it.value("path", "")), it.value("volume", 1.0f) };
            }
        }
    }
    return true;
}

const std::vector<float>* AudioMixer::decode(const std::string& path) {
    auto it = m_decodeCache.find(path);
    if (it != m_decodeCache.end()) {
        return &it->second;
    }

    ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, CHANNELS, SAMPLE_RATE);
    ma_decoder dec;

    if (ma_decoder_init_file(path.c_str(), &cfg, &dec) != MA_SUCCESS) {
        std::cerr << "[AudioMixer] No se pudo decodificar " << path << "\n";
        return nullptr;
    }

    ma_uint64 totalFrames = 0;
    ma_decoder_get_length_in_pcm_frames(&dec, &totalFrames);
    std::vector<float> buf(totalFrames * CHANNELS);
    ma_uint64 read = 0;
    ma_decoder_read_pcm_frames(&dec, buf.data(), totalFrames, &read);
    buf.resize(read * CHANNELS);
    ma_decoder_uninit(&dec);

    auto [inserted, _] = m_decodeCache.emplace(path, std::move(buf));
    return &inserted->second;
}

void AudioMixer::addMusic(const MusicEvent& e) { m_musicEvents.push_back(e); }
void AudioMixer::addSfx(const SfxEvent& e) { m_sfxEvents.push_back(e); }
void AudioMixer::clear() { m_musicEvents.clear(); m_sfxEvents.clear(); m_decodeCache.clear(); }

std::vector<int16_t> AudioMixer::render(double totalDurationSeconds) {
    const size_t totalFrames = size_t(std::ceil(totalDurationSeconds * SAMPLE_RATE));
    std::vector<float> mix(totalFrames * CHANNELS, 0.0f);

    for (const auto& m : m_musicEvents) {
        auto r = m_musicRegistry.find(m.id);
        if (r == m_musicRegistry.end()) continue;
        const auto* pcm = decode(r->second.path);
        if (!pcm) continue;
        const float g = m_masterVolume * m_musicVolume * r->second.volume;
        mixInto(mix, *pcm, size_t(m.startTime * SAMPLE_RATE), g, g, m.loop, totalFrames);
    }

    constexpr float MIN_D = 1.0f, MAX_D = 50.0f;
    for (const auto& s : m_sfxEvents) {
        auto r = m_sfxRegistry.find(s.id);
        if (r == m_sfxRegistry.end()) continue;
        const auto* pcm = decode(r->second.path);
        if (!pcm) continue;

        float gainL = 1.0f, gainR = 1.0f;
        if (m_listenerFn) {
            const Listener L = m_listenerFn(s.timeSeconds);
            const glm::vec3 toSrc = s.position - L.position;
            const float dist = glm::length(toSrc);

            const float att = dist <= MIN_D ? 1.0f : dist >= MAX_D ? 0.0f : 1.0f - (dist - MIN_D) / (MAX_D - MIN_D);

            const glm::vec3 dir = dist > 1e-5f ? toSrc / dist : L.forward;
            const glm::vec3 right = glm::normalize(glm::cross(L.forward, L.up));
            const float pan = glm::clamp(glm::dot(dir, right), -1.0f, 1.0f);

            gainL = att * std::sqrt(0.5f * (1.0f - pan));
            gainR = att * std::sqrt(0.5f * (1.0f + pan));
        }
        const float base = m_masterVolume * m_sfxVolume * r->second.volume;
        mixInto(mix, *pcm, size_t(s.timeSeconds * SAMPLE_RATE),
            gainL * base, gainR * base, false, totalFrames);
    }

    std::vector<int16_t> pcm(mix.size());
    for (size_t i = 0; i < mix.size(); ++i) {
        const float v = std::clamp(mix[i], -1.0f, 1.0f);
        pcm[i] = int16_t(std::lround(v * 32767.0f));
    }
    return pcm;
}

void AudioMixer::setListenerFunction(listenerAtTime fn) {
    m_listenerFn = std::move(fn);
}