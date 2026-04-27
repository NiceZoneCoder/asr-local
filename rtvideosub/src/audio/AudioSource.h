#pragma once

#include <cstddef>
#include <functional>
#include <string>

namespace rtvs::audio {

struct AudioFormat {
    int sampleRate    = 0;   // Hz
    int channels      = 0;
    int bitsPerSample = 0;   // 底层位深（采集后统一转 float32 交给回调）
};

// 交错的 float32 PCM，归一化到 [-1, 1]。
// frames = 单通道帧数；samples 长度 = frames * channels。
// 回调在采集线程里执行，实现必须快速、非阻塞。
using PcmCallback = std::function<void(const float *samples, std::size_t frames, int channels)>;

class AudioSource {
public:
    virtual ~AudioSource() = default;

    virtual bool start(PcmCallback cb)   = 0;
    virtual void stop()                  = 0;
    virtual AudioFormat nativeFormat()   const = 0;
    virtual std::string lastError()      const = 0;
};

} // namespace rtvs::audio
