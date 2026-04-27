#pragma once

#include <cstdint>
#include <cstdio>
#include <string>

namespace rtvs::audio {

// 最小化 WAV 写入器：固定 16kHz / mono / PCM16。
// 打开 → append → close；close 时回填 RIFF/data size。
class WavWriter {
public:
    WavWriter() = default;
    ~WavWriter();

    WavWriter(const WavWriter &)            = delete;
    WavWriter &operator=(const WavWriter &) = delete;

    bool open(const std::string &path, int sampleRate = 16000, int channels = 1);
    bool append(const int16_t *samples, std::size_t count);
    bool close();

    std::uint64_t samplesWritten() const { return m_samplesWritten; }
    std::string   lastError()      const { return m_lastError; }

private:
    std::FILE    *m_fp             = nullptr;
    int           m_sampleRate     = 16000;
    int           m_channels       = 1;
    std::uint64_t m_samplesWritten = 0;  // 帧数
    std::string   m_lastError;
};

} // namespace rtvs::audio
