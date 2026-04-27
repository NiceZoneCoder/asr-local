#include "SherpaOnnxStreamingAsr.h"

#include "sherpa-onnx/csrc/online-recognizer.h"
#include "sherpa-onnx/csrc/online-stream.h"

#include <cstdio>

namespace rtvs::asr {

namespace {
constexpr int kTargetRate = 16000;
}

SherpaOnnxStreamingAsr::SherpaOnnxStreamingAsr(SherpaOnnxStreamingConfig config)
    : m_config(std::move(config)) {}

SherpaOnnxStreamingAsr::~SherpaOnnxStreamingAsr() {
    stop();
}

bool SherpaOnnxStreamingAsr::start(AsrResultCallback cb) {
    std::lock_guard<std::mutex> lk(m_mu);
    if (m_recognizer) return true;
    m_callback = std::move(cb);
    m_lastText.clear();
    m_lastError.clear();

    if (m_config.encoder.empty() || m_config.decoder.empty() ||
        m_config.joiner.empty()  || m_config.tokens.empty()) {
        m_lastError = "模型文件路径未配置 (encoder/decoder/joiner/tokens)";
        return false;
    }

    sherpa_onnx::OnlineRecognizerConfig cfg;

    cfg.feat_config.sampling_rate        = kTargetRate;
    cfg.feat_config.feature_dim          = 80;

    cfg.model_config.transducer.encoder  = m_config.encoder;
    cfg.model_config.transducer.decoder  = m_config.decoder;
    cfg.model_config.transducer.joiner   = m_config.joiner;
    cfg.model_config.tokens              = m_config.tokens;
    cfg.model_config.model_type          = m_config.modelType;
    cfg.model_config.num_threads         = m_config.numThreads;
    cfg.model_config.warm_up             = m_config.warmupRuns;
    cfg.model_config.debug               = m_config.debug;
    cfg.model_config.provider_config.provider = m_config.provider;

    cfg.endpoint_config.rule1.min_trailing_silence = m_config.rule1MinTrailingSilence;
    cfg.endpoint_config.rule2.min_trailing_silence = m_config.rule2MinTrailingSilence;
    cfg.endpoint_config.rule3.min_utterance_length = m_config.rule3MinUtteranceLength;

    cfg.enable_endpoint = true;

    try {
        m_recognizer = std::make_unique<sherpa_onnx::OnlineRecognizer>(cfg);
    } catch (const std::exception &e) {
        m_lastError = std::string("OnlineRecognizer 初始化异常: ") + e.what();
        return false;
    } catch (...) {
        m_lastError = "OnlineRecognizer 初始化未知异常";
        return false;
    }

    m_stream = m_recognizer->CreateStream();
    if (!m_stream) {
        m_lastError = "CreateStream 返回空";
        m_recognizer.reset();
        return false;
    }
    return true;
}

void SherpaOnnxStreamingAsr::feed(const float *samples16k, std::size_t frames) {
    if (!samples16k || frames == 0) return;

    std::lock_guard<std::mutex> lk(m_mu);
    if (!m_recognizer || !m_stream) return;

    m_stream->AcceptWaveform(kTargetRate, samples16k, static_cast<int32_t>(frames));

    while (m_recognizer->IsReady(m_stream.get())) {
        m_recognizer->DecodeStream(m_stream.get());
    }

    if (!m_callback) return;

    const auto result = m_recognizer->GetResult(m_stream.get());
    const bool isEndpoint = m_recognizer->IsEndpoint(m_stream.get());

    if (isEndpoint) {
        // 把当前累积作为 final 结果吐出，然后 reset 开始下一段
        if (!result.text.empty() || !m_lastText.empty()) {
            AsrResult r{result.text, /*isFinal=*/true, 0.0};
            m_callback(r);
        }
        m_recognizer->Reset(m_stream.get());
        m_lastText.clear();
    } else {
        // partial：有变化才吐
        if (!result.text.empty() && result.text != m_lastText) {
            m_lastText = result.text;
            AsrResult r{result.text, /*isFinal=*/false, 0.0};
            m_callback(r);
        }
    }
}

void SherpaOnnxStreamingAsr::finish() {
    std::lock_guard<std::mutex> lk(m_mu);
    if (!m_recognizer || !m_stream) return;

    m_stream->InputFinished();
    while (m_recognizer->IsReady(m_stream.get())) {
        m_recognizer->DecodeStream(m_stream.get());
    }
    if (m_callback) {
        const auto result = m_recognizer->GetResult(m_stream.get());
        if (!result.text.empty() && result.text != m_lastText) {
            AsrResult r{result.text, /*isFinal=*/true, 0.0};
            m_callback(r);
        }
    }
}

void SherpaOnnxStreamingAsr::stop() {
    std::lock_guard<std::mutex> lk(m_mu);
    m_stream.reset();
    m_recognizer.reset();
    m_callback = nullptr;
    m_lastText.clear();
}

} // namespace rtvs::asr
