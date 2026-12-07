#pragma once
#include "global.h"
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

class Mp4Exporter {
public:
	Mp4Exporter();
	~Mp4Exporter();

	bool init(const std::wstring& path, int width, int height, int fps,
		int audioSampleRate = 48000, int audioChannels = 2);
	bool writeFrame(const std::vector<uint8_t>& rgbaPixels);
	bool writeAudio(const int16_t* samples, size_t frameCount);
	void endExporter();

private:
    ComPtr<IMFSinkWriter> m_writer;
    DWORD m_streamIndex = 0;
    DWORD m_audioStreamIndex = 0;

    int m_width = 0;
    int m_height = 0;
    int m_fps = 0;
    int m_audioSampleRate = 48000;
    int m_audioChannels = 2;

    bool m_initialized = false;

    int64_t m_videoFrameCount = 0;
    int64_t m_audioSamplesWritten = 0;

    std::vector<uint8_t> m_flippedBuffer;
    std::vector<uint8_t> m_nv12Buffer;
};