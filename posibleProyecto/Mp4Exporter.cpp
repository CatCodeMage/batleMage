#include "Mp4Exporter.h"

#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mfreadwrite.lib")
#pragma comment(lib, "mfuuid.lib")

namespace {
    constexpr LONGLONG TICKS_PER_SECOND = 10'000'000LL;

    void convertRgbaToNv12(const uint8_t* rgba, uint8_t* nv12,
        int width, int height) {
        const int ySize = width * height;
        uint8_t* yPlane = nv12;
        uint8_t* uvPlane = nv12 + ySize;

        for (int row = 0; row < height; ++row) {
            const uint8_t* srcRow = rgba + size_t(row) * width * 4;
            uint8_t* yRow = yPlane + size_t(row) * width;
            for (int col = 0; col < width; ++col) {
                const int r = srcRow[col * 4 + 0];
                const int g = srcRow[col * 4 + 1];
                const int b = srcRow[col * 4 + 2];
                yRow[col] = uint8_t(((66 * r + 129 * g + 25 * b + 128) >> 8) + 16);
            }
        }

        for (int row = 0; row < height; row += 2) {
            for (int col = 0; col < width; col += 2) {
                int sumR = 0, sumG = 0, sumB = 0;
                for (int dy = 0; dy < 2; ++dy) {
                    for (int dx = 0; dx < 2; ++dx) {
                        const uint8_t* p = rgba
                            + size_t(row + dy) * width * 4
                            + size_t(col + dx) * 4;
                        sumR += p[0]; sumG += p[1]; sumB += p[2];
                    }
                }
                const int r = sumR / 4;
                const int g = sumG / 4;
                const int b = sumB / 4;
                const int u = ((-38 * r - 74 * g + 112 * b + 128) >> 8) + 128;
                const int v = ((112 * r - 94 * g - 18 * b + 128) >> 8) + 128;

                const int uvOffset = (row / 2) * width + (col / 2) * 2;
                uvPlane[uvOffset + 0] = uint8_t(u < 0 ? 0 : (u > 255 ? 255 : u));
                uvPlane[uvOffset + 1] = uint8_t(v < 0 ? 0 : (v > 255 ? 255 : v));
            }
        }
    }
}

Mp4Exporter::Mp4Exporter() = default;

Mp4Exporter::~Mp4Exporter() {
    if (m_initialized) {
        endExporter();
    }
}

bool Mp4Exporter::init(const std::wstring& path, int width, int height, int fps,
    int audioSampleRate, int audioChannels) {
    m_width = width;
    m_height = height;
    m_fps = fps;
    m_audioSampleRate = audioSampleRate;
    m_audioChannels = audioChannels;
    m_flippedBuffer.resize(size_t(width) * size_t(height) * 4);
    m_nv12Buffer.resize(size_t(width) * size_t(height) * 3 / 2);

    HRESULT hr = MFStartup(MF_VERSION);
    if (FAILED(hr)) {
        return false;
    }

    hr = MFCreateSinkWriterFromURL(path.c_str(), nullptr, nullptr, &m_writer);
    if (FAILED(hr)) {
        return false;
    }

    ComPtr<IMFMediaType> outVideo;
    HRESULT hrOutVideo = MFCreateMediaType(&outVideo);
    if (FAILED(hrOutVideo)) {
        return false;
    }

    outVideo->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    outVideo->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264);
    outVideo->SetUINT32(MF_MT_AVG_BITRATE, 8'000'000);
    outVideo->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    MFSetAttributeSize(outVideo.Get(), MF_MT_FRAME_SIZE, width, height);
    MFSetAttributeRatio(outVideo.Get(), MF_MT_FRAME_RATE, fps, 1);
    MFSetAttributeRatio(outVideo.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1);

    hr = m_writer->AddStream(outVideo.Get(), &m_streamIndex);
    if (FAILED(hr)) {
        return false;
    }

    ComPtr<IMFMediaType> outAudio;
    HRESULT hrOutAudio = MFCreateMediaType(&outAudio);
    if (FAILED(hrOutAudio)) {
        return false;
    }

    outAudio->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    outAudio->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_AAC);
    outAudio->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, audioChannels);
    outAudio->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, audioSampleRate);
    outAudio->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
    outAudio->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 24'000);
    outAudio->SetUINT32(MF_MT_AAC_PAYLOAD_TYPE, 0);
    outAudio->SetUINT32(MF_MT_AAC_AUDIO_PROFILE_LEVEL_INDICATION, 0x29);

    hr = m_writer->AddStream(outAudio.Get(), &m_audioStreamIndex);
    if (FAILED(hr)) {
        return false;
    }

    ComPtr<IMFMediaType> inAudio;
    HRESULT hrInAudio = MFCreateMediaType(&inAudio);
    if (FAILED(hrInAudio)) {
        return false;
    }

    inAudio->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    inAudio->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
    inAudio->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, audioChannels);
    inAudio->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, audioSampleRate);
    inAudio->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
    inAudio->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, audioChannels * 2);
    inAudio->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, audioSampleRate * audioChannels * 2);

    hr = m_writer->SetInputMediaType(m_audioStreamIndex, inAudio.Get(), nullptr);
    if (FAILED(hr)) {
        return false;
    }

    ComPtr<IMFMediaType> inVideo;
    HRESULT hrInVideo = MFCreateMediaType(&inVideo);
    if (FAILED(hrInVideo)) {
        return false;
    }

    inVideo->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    inVideo->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_NV12);
    inVideo->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    inVideo->SetUINT32(MF_MT_DEFAULT_STRIDE, UINT32(width));
    MFSetAttributeSize(inVideo.Get(), MF_MT_FRAME_SIZE, width, height);
    MFSetAttributeRatio(inVideo.Get(), MF_MT_FRAME_RATE, fps, 1);
    MFSetAttributeRatio(inVideo.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1);

    hr = m_writer->SetInputMediaType(m_streamIndex, inVideo.Get(), nullptr);
    if (FAILED(hr)) {
        return false;
    }

    hr = m_writer->BeginWriting();
    if (FAILED(hr)) {
        return false;
    }

    m_videoFrameCount = 0;
    m_audioSamplesWritten = 0;
    m_initialized = true;

    return true;
}

bool Mp4Exporter::writeFrame(const std::vector<uint8_t>& rgbaPixels) {
    if (!m_initialized) return false;

    const size_t expectedSize = size_t(m_width) * size_t(m_height) * 4;
    if (rgbaPixels.size() < expectedSize) return false;

    const int rowSize = m_width * 4;
    for (int y = 0; y < m_height; ++y) {
        const uint8_t* srcRow = rgbaPixels.data() + size_t(m_height - 1 - y) * rowSize;
        uint8_t* dstRow = m_flippedBuffer.data() + size_t(y) * rowSize;
        memcpy(dstRow, srcRow, rowSize);
    }

    convertRgbaToNv12(m_flippedBuffer.data(), m_nv12Buffer.data(), m_width, m_height);

    const DWORD bufferSize = DWORD(m_nv12Buffer.size());
    ComPtr<IMFMediaBuffer> buffer;
    if (FAILED(MFCreateMemoryBuffer(bufferSize, &buffer))) return false;

    BYTE* pData = nullptr;
    if (FAILED(buffer->Lock(&pData, nullptr, nullptr))) return false;
    memcpy(pData, m_nv12Buffer.data(), bufferSize);
    buffer->Unlock();
    buffer->SetCurrentLength(bufferSize);

    ComPtr<IMFSample> sample;
    if (FAILED(MFCreateSample(&sample))) return false;
    sample->AddBuffer(buffer.Get());
    sample->SetSampleTime(m_videoFrameCount * TICKS_PER_SECOND / m_fps);
    sample->SetSampleDuration(TICKS_PER_SECOND / m_fps);

    const HRESULT hr = m_writer->WriteSample(m_streamIndex, sample.Get());
    if (SUCCEEDED(hr)) ++m_videoFrameCount;
    return SUCCEEDED(hr);
}

bool Mp4Exporter::writeAudio(const int16_t* samples, size_t frameCount) {
    if (!m_initialized) return false;
    if (frameCount == 0) return true;

    const DWORD byteSize = DWORD(frameCount * size_t(m_audioChannels) * sizeof(int16_t));

    ComPtr<IMFMediaBuffer> buffer;
    if (FAILED(MFCreateMemoryBuffer(byteSize, &buffer))) return false;

    BYTE* pData = nullptr;
    if (FAILED(buffer->Lock(&pData, nullptr, nullptr))) return false;
    memcpy(pData, samples, byteSize);
    buffer->Unlock();
    buffer->SetCurrentLength(byteSize);

    ComPtr<IMFSample> sample;
    if (FAILED(MFCreateSample(&sample))) return false;
    sample->AddBuffer(buffer.Get());

    const LONGLONG start = m_audioSamplesWritten * TICKS_PER_SECOND / m_audioSampleRate;
    const LONGLONG end = (m_audioSamplesWritten + int64_t(frameCount))
        * TICKS_PER_SECOND / m_audioSampleRate;
    sample->SetSampleTime(start);
    sample->SetSampleDuration(end - start);

    const HRESULT hr = m_writer->WriteSample(m_audioStreamIndex, sample.Get());
    if (SUCCEEDED(hr)) m_audioSamplesWritten += int64_t(frameCount);
    return SUCCEEDED(hr);
}

void Mp4Exporter::endExporter() {
    if (!m_initialized) return;

    m_writer->Finalize();
    m_writer.Reset();
    MFShutdown();
    m_initialized = false;
}