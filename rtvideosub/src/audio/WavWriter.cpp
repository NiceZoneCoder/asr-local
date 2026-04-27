#include "WavWriter.h"

#include <cstring>

namespace rtvs::audio {

namespace {

struct WavHeader {
    // RIFF
    char     riff[4]      = {'R','I','F','F'};
    uint32_t riffSize     = 0;           // 36 + dataSize（close 回填）
    char     wave[4]      = {'W','A','V','E'};
    // fmt
    char     fmt[4]       = {'f','m','t',' '};
    uint32_t fmtSize      = 16;
    uint16_t audioFormat  = 1;           // PCM
    uint16_t numChannels  = 1;
    uint32_t sampleRate   = 16000;
    uint32_t byteRate     = 0;           // sampleRate * blockAlign
    uint16_t blockAlign   = 0;           // channels * 2
    uint16_t bitsPerSample = 16;
    // data
    char     data[4]      = {'d','a','t','a'};
    uint32_t dataSize     = 0;           // close 回填
};
static_assert(sizeof(WavHeader) == 44, "WAV header must be 44 bytes");

} // namespace

WavWriter::~WavWriter() {
    close();
}

bool WavWriter::open(const std::string &path, int sampleRate, int channels) {
    close();
    m_sampleRate     = sampleRate;
    m_channels       = channels;
    m_samplesWritten = 0;
    m_lastError.clear();

    m_fp = std::fopen(path.c_str(), "wb");
    if (!m_fp) {
        m_lastError = "无法创建文件: " + path;
        return false;
    }

    WavHeader h;
    h.numChannels = static_cast<uint16_t>(channels);
    h.sampleRate  = static_cast<uint32_t>(sampleRate);
    h.blockAlign  = static_cast<uint16_t>(channels * 2);
    h.byteRate    = static_cast<uint32_t>(sampleRate * channels * 2);

    if (std::fwrite(&h, sizeof(h), 1, m_fp) != 1) {
        m_lastError = "写 WAV 头失败";
        std::fclose(m_fp);
        m_fp = nullptr;
        return false;
    }
    return true;
}

bool WavWriter::append(const int16_t *samples, std::size_t count) {
    if (!m_fp || !samples || count == 0) return true;
    const std::size_t written = std::fwrite(samples, sizeof(int16_t), count, m_fp);
    if (written != count) {
        m_lastError = "WAV append 写入不完整";
        return false;
    }
    m_samplesWritten += count / static_cast<std::uint64_t>(m_channels);
    return true;
}

bool WavWriter::close() {
    if (!m_fp) return true;

    const uint32_t dataSize = static_cast<uint32_t>(
        m_samplesWritten * m_channels * sizeof(int16_t));
    const uint32_t riffSize = 36 + dataSize;

    // 回填 RIFF size（offset 4）和 data size（offset 40）
    std::fflush(m_fp);
    std::fseek(m_fp, 4,  SEEK_SET); std::fwrite(&riffSize, sizeof(riffSize), 1, m_fp);
    std::fseek(m_fp, 40, SEEK_SET); std::fwrite(&dataSize, sizeof(dataSize), 1, m_fp);

    const int rc = std::fclose(m_fp);
    m_fp = nullptr;
    if (rc != 0) {
        m_lastError = "fclose 失败";
        return false;
    }
    return true;
}

} // namespace rtvs::audio
