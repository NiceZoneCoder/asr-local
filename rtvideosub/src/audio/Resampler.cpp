#include "Resampler.h"

#include <algorithm>
#include <cmath>

namespace rtvs::audio {

MonoResampler16k::MonoResampler16k(int srcRate, int srcChannels)
    : m_srcRate(srcRate),
      m_srcChannels(srcChannels),
      m_ratio(static_cast<double>(srcRate) / static_cast<double>(kTargetRate)) {}

std::size_t MonoResampler16k::process(const float *interleaved, std::size_t srcFrames,
                                      std::vector<float>   *outFloat,
                                      std::vector<int16_t> *outInt16) {
    if (!interleaved || srcFrames == 0 || m_srcChannels <= 0) return 0;

    // 估算最大输出帧数，提前扩容
    const std::size_t estOut = static_cast<std::size_t>(
        std::ceil(static_cast<double>(srcFrames) / m_ratio)) + 2;
    if (outFloat) outFloat->reserve(outFloat->size() + estOut);
    if (outInt16) outInt16->reserve(outInt16->size() + estOut);

    const int ch = m_srcChannels;

    auto sampleMono = [&](std::size_t frameIdx) -> float {
        // 通道平均到 mono
        const float *p = interleaved + frameIdx * ch;
        float sum = 0.0f;
        for (int c = 0; c < ch; ++c) sum += p[c];
        return sum / static_cast<float>(ch);
    };

    std::size_t produced = 0;

    // m_srcPos 是"下一个要产出的点"对应的源位置；负值代表在上一块尾部与本块开头之间插值
    while (true) {
        const double pos = m_srcPos;
        if (pos >= static_cast<double>(srcFrames)) break;

        float y;
        if (pos < 0.0 && m_hasLast) {
            // 在上一块尾帧 (视为位置 -1) 与本块第 0 帧之间插值
            const float s0 = m_lastMono;
            const float s1 = sampleMono(0);
            const double frac = pos + 1.0;   // pos ∈ [-1, 0)
            y = static_cast<float>(s0 * (1.0 - frac) + s1 * frac);
        } else {
            const std::size_t i0 = static_cast<std::size_t>(pos);
            const double frac    = pos - static_cast<double>(i0);
            const float  s0      = sampleMono(i0);
            const float  s1      = (i0 + 1 < srcFrames) ? sampleMono(i0 + 1) : s0;
            y = static_cast<float>(s0 * (1.0 - frac) + s1 * frac);
        }

        if (outFloat) outFloat->push_back(y);
        if (outInt16) {
            float clipped = std::clamp(y, -1.0f, 1.0f);
            outInt16->push_back(static_cast<int16_t>(std::lround(clipped * 32767.0f)));
        }

        ++produced;
        m_srcPos += m_ratio;
    }

    // 记录本块最后一帧的 mono 值，供下一次调用时跨边界插值
    if (srcFrames > 0) {
        m_lastMono = sampleMono(srcFrames - 1);
        m_hasLast  = true;
    }

    // 把 m_srcPos 减回到相对"下一块开头"的位置；next.start 视为 0，
    // 因此 next 的起始位置 = 当前 m_srcPos - srcFrames。若它在 [-1, 0) 区间，
    // 下一块一开头会使用 m_lastMono 做跨边界插值。
    m_srcPos -= static_cast<double>(srcFrames);

    return produced;
}

} // namespace rtvs::audio
