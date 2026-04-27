// rtvs_asr_demo — M2 探针
// 用法：rtvs_asr_demo <模型目录> [seconds=30]
//   模型目录下须有：encoder*.onnx decoder*.onnx joiner*.onnx tokens.txt
//   （推荐：sherpa-onnx-streaming-zipformer-bilingual-zh-en-*）
//
// 管线：WasapiLoopbackSource → MonoResampler16k → SherpaOnnxStreamingAsr
// 输出：partial 与 FINAL 结果实时打到 stderr。

#include "asr/SherpaOnnxStreamingAsr.h"
#include "audio/Resampler.h"
#include "audio/WasapiLoopbackSource.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

static std::string findFirst(const fs::path &dir, const std::string &prefix,
                             const std::string &ext) {
    if (!fs::exists(dir) || !fs::is_directory(dir)) return {};
    for (auto &entry : fs::directory_iterator(dir)) {
        if (!entry.is_regular_file()) continue;
        const auto name = entry.path().filename().string();
        if (name.rfind(prefix, 0) == 0 &&
            name.size() >= ext.size() &&
            name.compare(name.size() - ext.size(), ext.size(), ext) == 0) {
            return entry.path().string();
        }
    }
    return {};
}

int main(int argc, char *argv[]) {
    if (argc < 2) {
        std::fprintf(stderr, "Usage: %s <model_dir> [seconds=30]\n", argv[0]);
        std::fprintf(stderr, "  需要 model_dir 下有：encoder*.onnx / decoder*.onnx / joiner*.onnx / tokens.txt\n");
        return 2;
    }

    const fs::path modelDir = argv[1];
    const int seconds = (argc >= 3) ? std::atoi(argv[2]) : 30;
    if (seconds <= 0) {
        std::fprintf(stderr, "seconds 必须 > 0\n");
        return 2;
    }

    rtvs::asr::SherpaOnnxStreamingConfig cfg;
    cfg.encoder = findFirst(modelDir, "encoder", ".onnx");
    cfg.decoder = findFirst(modelDir, "decoder", ".onnx");
    cfg.joiner  = findFirst(modelDir, "joiner",  ".onnx");
    cfg.tokens  = (modelDir / "tokens.txt").string();
    if (!fs::exists(cfg.tokens)) cfg.tokens.clear();

    if (cfg.encoder.empty() || cfg.decoder.empty() || cfg.joiner.empty() || cfg.tokens.empty()) {
        std::fprintf(stderr, "模型文件缺失，请检查 %s\n", modelDir.string().c_str());
        std::fprintf(stderr, "  encoder=%s\n  decoder=%s\n  joiner=%s\n  tokens=%s\n",
                     cfg.encoder.c_str(), cfg.decoder.c_str(), cfg.joiner.c_str(), cfg.tokens.c_str());
        return 3;
    }
    std::fprintf(stderr, "[info] 使用模型：%s\n", modelDir.string().c_str());
    cfg.provider    = "cpu";
    cfg.numThreads  = 2;
    cfg.modelType   = "zipformer";

    auto asr = std::make_unique<rtvs::asr::SherpaOnnxStreamingAsr>(cfg);

    std::mutex printMu;
    auto cb = [&](const rtvs::asr::AsrResult &r) {
        std::lock_guard<std::mutex> lk(printMu);
        std::fprintf(stderr, "[%s] %s\n", r.isFinal ? "FINAL" : "partial", r.text.c_str());
        std::fflush(stderr);
    };

    if (!asr->start(cb)) {
        std::fprintf(stderr, "ASR start 失败: %s\n", asr->lastError().c_str());
        return 4;
    }
    std::fprintf(stderr, "[info] ASR 初始化完成\n");

    rtvs::audio::WasapiLoopbackSource src;
    std::unique_ptr<rtvs::audio::MonoResampler16k> resampler;
    std::atomic<uint64_t> totalFrames16k{0};

    auto audioCb = [&](const float *samples, std::size_t frames, int channels) {
        if (!resampler) {
            const auto fmt = src.nativeFormat();
            resampler = std::make_unique<rtvs::audio::MonoResampler16k>(fmt.sampleRate, channels);
            std::fprintf(stderr, "[info] 音频原生: %d Hz / %d ch → 16 kHz mono\n",
                         fmt.sampleRate, channels);
        }
        std::vector<float> out;
        out.reserve(frames);
        resampler->process(samples, frames, &out, nullptr);
        if (!out.empty()) {
            totalFrames16k.fetch_add(out.size());
            asr->feed(out.data(), out.size());
        }
    };

    if (!src.start(audioCb)) {
        std::fprintf(stderr, "WASAPI start 失败: %s\n", src.lastError().c_str());
        asr->stop();
        return 5;
    }
    std::fprintf(stderr, "[info] 开始录制 %d 秒，播放任意音频以测试识别...\n", seconds);

    const auto t0 = std::chrono::steady_clock::now();
    std::this_thread::sleep_for(std::chrono::seconds(seconds));
    const auto t1 = std::chrono::steady_clock::now();

    src.stop();
    asr->finish();
    asr->stop();

    const double elapsed = std::chrono::duration<double>(t1 - t0).count();
    const uint64_t framesOut = totalFrames16k.load();
    std::fprintf(stderr, "[ok] 共采集 %.2f 秒 16 kHz PCM，实际耗时 %.2fs\n",
                 static_cast<double>(framesOut) / 16000.0, elapsed);
    return 0;
}
