// rtvs_probe — M1 探针工具
// 用法：rtvs_probe <out.wav> [seconds=5]
// 功能：用 WASAPI Loopback 抓取系统输出，重采样到 16kHz mono PCM16，写入 WAV。

#include "audio/Resampler.h"
#include "audio/WasapiLoopbackSource.h"
#include "audio/WavWriter.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

int main(int argc, char *argv[]) {
    if (argc < 2) {
        std::fprintf(stderr, "Usage: %s <out.wav> [seconds=5]\n", argv[0]);
        return 2;
    }
    const std::string outPath = argv[1];
    const int seconds = (argc >= 3) ? std::atoi(argv[2]) : 5;
    if (seconds <= 0) {
        std::fprintf(stderr, "seconds 必须 > 0\n");
        return 2;
    }

    using namespace rtvs::audio;

    WasapiLoopbackSource src;

    // 先 probe 一次原生格式：我们需要知道 src rate/channels 才能构造 resampler
    // 做法：short start + immediate stop 不太好；改为 lazy：第一次回调时构造。
    std::unique_ptr<MonoResampler16k> resampler;
    WavWriter                         wav;
    if (!wav.open(outPath, MonoResampler16k::kTargetRate, 1)) {
        std::fprintf(stderr, "WAV open 失败: %s\n", wav.lastError().c_str());
        return 3;
    }

    std::mutex             wavMutex;
    std::atomic<uint64_t>  srcFramesIn{0};
    std::atomic<uint64_t>  outFramesOut{0};

    auto cb = [&](const float *samples, std::size_t frames, int channels) {
        if (!resampler) {
            const auto fmt = src.nativeFormat();
            resampler = std::make_unique<MonoResampler16k>(fmt.sampleRate, channels);
            std::fprintf(stderr,
                "[info] 采集原生格式: %d Hz, %d ch, %d bit → 目标 16 kHz mono PCM16\n",
                fmt.sampleRate, channels, fmt.bitsPerSample);
        }
        std::vector<int16_t> out16;
        out16.reserve(frames);
        const std::size_t outN = resampler->process(samples, frames, nullptr, &out16);

        srcFramesIn.fetch_add(frames);
        outFramesOut.fetch_add(outN);

        std::lock_guard<std::mutex> lk(wavMutex);
        wav.append(out16.data(), out16.size());
    };

    if (!src.start(cb)) {
        std::fprintf(stderr, "WASAPI start 失败: %s\n", src.lastError().c_str());
        wav.close();
        return 4;
    }

    std::fprintf(stderr, "[info] 录制 %d 秒，播放任意音频测试环回...\n", seconds);

    const auto t0 = std::chrono::steady_clock::now();
    std::this_thread::sleep_for(std::chrono::seconds(seconds));
    const auto t1 = std::chrono::steady_clock::now();

    src.stop();

    // 等待最后一波 callback 排空（保守 100ms）
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    {
        std::lock_guard<std::mutex> lk(wavMutex);
        if (!wav.close()) {
            std::fprintf(stderr, "WAV close 失败: %s\n", wav.lastError().c_str());
            return 5;
        }
    }

    const double elapsed = std::chrono::duration<double>(t1 - t0).count();
    const uint64_t srcN  = srcFramesIn.load();
    const uint64_t outN  = outFramesOut.load();
    const auto fmt       = src.nativeFormat();

    std::fprintf(stderr,
        "[ok] 完成。原生帧=%llu (%.2f 秒) 输出帧=%llu (%.2f 秒 @ 16k) 实际耗时=%.2fs\n",
        static_cast<unsigned long long>(srcN),
        fmt.sampleRate > 0 ? static_cast<double>(srcN) / fmt.sampleRate : 0.0,
        static_cast<unsigned long long>(outN),
        static_cast<double>(outN) / MonoResampler16k::kTargetRate,
        elapsed);
    std::fprintf(stderr, "[ok] 已写入: %s\n", outPath.c_str());
    return 0;
}
