#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace rtvs::audio {

// 把任意采样率 / 任意通道数的交错 float32 PCM，转换为 16 kHz mono。
// 算法：通道平均 → 线性插值到 16 kHz。轻量、连续调用时跨 buffer 边界无咔嗒声。
//
// 使用方式：
//     MonoResampler16k rs(48000, 2);
//     rs.process(pcm, nframes, &outFloat, &outInt16);
//
// 线程模型：单个实例非线程安全；采集线程里独占使用即可。
class MonoResampler16k {
public:
    static constexpr int kTargetRate = 16000;

    MonoResampler16k(int srcRate, int srcChannels);

    // 返回本次产出的 16k mono 样本数（同时写入 outFloat 与 outInt16）。
    // outFloat / outInt16 可任选其一传 nullptr。
    std::size_t process(const float *interleaved, std::size_t srcFrames,
                        std::vector<float>   *outFloat,
                        std::vector<int16_t> *outInt16);

    int sourceRate()     const { return m_srcRate; }
    int sourceChannels() const { return m_srcChannels; }

private:
    int    m_srcRate;
    int    m_srcChannels;
    double m_ratio;         // src / dst
    double m_srcPos = 0.0;  // 下一个要采样的源位置（以源帧为单位）
    float  m_lastMono = 0.0f; // 上一块的尾帧，用于跨 buffer 插值
    bool   m_hasLast  = false;
};

} // namespace rtvs::audio
