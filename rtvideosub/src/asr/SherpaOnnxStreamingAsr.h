#pragma once

#include "IAsrEngine.h"

#include <memory>
#include <mutex>
#include <string>

namespace sherpa_onnx {
class OnlineRecognizer;
class OnlineStream;
} // namespace sherpa_onnx

namespace rtvs::asr {

struct SherpaOnnxStreamingConfig {
    // 必填：模型文件路径（ONNX）。推荐 zipformer bilingual zh-en 模型：
    //   encoder-epoch-99-avg-1.onnx
    //   decoder-epoch-99-avg-1.onnx
    //   joiner-epoch-99-avg-1.onnx
    //   tokens.txt
    std::string encoder;
    std::string decoder;
    std::string joiner;
    std::string tokens;

    // 模型类型："zipformer"（默认）/ "zipformer2" / "conformer" / "lstm"
    std::string modelType = "zipformer";

    // 推理后端："cpu" / "cuda" / "coreml" / "directml"
    // MSVC + 预编译 ORT 1.24.4 默认仅含 CPU/CoreML/DirectML；GPU 后续阶段接入。
    std::string provider = "cpu";

    int numThreads    = 2;
    int warmupRuns    = 0;         // > 0 会先做若干次空跑优化 ORT session
    bool debug        = false;

    // endpoint 阈值（单位：秒），触发 IsEndpoint → isFinal = true
    float rule1MinTrailingSilence = 2.4f;   // "通用"：句末停顿
    float rule2MinTrailingSilence = 1.2f;   // "遇到非静音"：说完了
    float rule3MinUtteranceLength = 20.0f;  // "必须至少说一次"：防止卡死
};

// 基于 sherpa-onnx 流式 OnlineRecognizer 的实现。
// 线程安全要求：外部最多单线程 feed；回调可能在 feed() 线程内回调。
class SherpaOnnxStreamingAsr : public IAsrEngine {
public:
    explicit SherpaOnnxStreamingAsr(SherpaOnnxStreamingConfig config);
    ~SherpaOnnxStreamingAsr() override;

    SherpaOnnxStreamingAsr(const SherpaOnnxStreamingAsr &)            = delete;
    SherpaOnnxStreamingAsr &operator=(const SherpaOnnxStreamingAsr &) = delete;

    bool start(AsrResultCallback cb) override;
    void feed(const float *samples16k, std::size_t frames) override;
    void finish() override;
    void stop() override;

    std::string lastError() const override { return m_lastError; }

private:
    SherpaOnnxStreamingConfig m_config;
    std::unique_ptr<sherpa_onnx::OnlineRecognizer> m_recognizer;
    std::unique_ptr<sherpa_onnx::OnlineStream>     m_stream;
    AsrResultCallback                              m_callback;
    std::string                                    m_lastText;     // 上一次 partial，避免重复回调
    std::string                                    m_lastError;
    std::mutex                                     m_mu;
};

} // namespace rtvs::asr
