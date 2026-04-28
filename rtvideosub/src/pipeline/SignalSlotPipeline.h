#pragma once

#include "ISubtitlePipeline.h"
#include "audio/WasapiLoopbackSource.h"
#include "audio/Resampler.h"
#include "asr/SherpaOnnxStreamingAsr.h"
#include "translate/ITranslateEngine.h"
#include <QThread>
#include <QTimer>
#include <thread>
#include <queue>
#include <mutex>
#include <condition_variable>
#include <vector>

namespace rtvs::pipeline {

// 实现 ISubtitlePipeline 的 Qt 线程编排类
class SignalSlotPipeline : public ISubtitlePipeline, public ISubtitleSink {
    Q_OBJECT
public:
    SignalSlotPipeline();
    ~SignalSlotPipeline() override;

    bool initialize(const PipelineConfig& config) override;
    bool start() override;
    void stop() override;
    void setSubtitleSink(ISubtitleSink* sink) override;

    PipelineState state() const override;
    std::string lastError() const override;
    const PipelineConfig& config() const override;

    void updateSubtitle(const SubtitleEvent& event) override;

private slots:
    void onAudioData(const float* samples, std::size_t frames);
    void onAsrResult(const rtvs::asr::AsrResult& result);
    void onTranslationReady(const std::string& translated);
    void onUiUpdate();

private:
    bool initializeAsr();
    bool initializeTranslator();
    void startCapture();
    void stopCapture();
    void processAudio();
    void joinTranslationThreads();
    void setState(PipelineState state);
    void setLastError(const std::string& error);
    void publishSubtitle(const SubtitleEvent& event);

    PipelineConfig m_config;
    PipelineState  m_state = PipelineState::Stopped;
    mutable std::string m_lastError;

    QThread* m_workerThread = nullptr;
    QTimer*  m_uiTimer = nullptr;

    std::unique_ptr<audio::WasapiLoopbackSource> m_audioSource;
    std::unique_ptr<asr::SherpaOnnxStreamingAsr> m_asrEngine;
    std::unique_ptr<translate::ITranslateEngine> m_translator;
    std::mutex m_translateCallMutex;

    std::atomic<bool> m_running{false};
    std::atomic<bool> m_asrStarted{false};
    std::atomic<double> m_currentTime{0.0};

    std::unique_ptr<audio::MonoResampler16k> m_resampler;
    std::vector<float> m_vadBuffer;
    static constexpr std::size_t kVadBufferSize = 16000;

    ISubtitleSink* m_subtitleSink = nullptr;

    struct TranslationState {
        bool hasPending = false;
        std::string pendingOriginal;
        std::string pendingTranslation;
    };
    TranslationState m_transState;
    mutable std::mutex m_transMutex;

    struct AudioFrame {
        std::vector<float> samples;
        double timestamp;
    };
    std::queue<AudioFrame> m_audioQueue;
    std::mutex m_audioMutex;
    std::condition_variable m_audioCv;
    std::thread m_audioThread;
    std::atomic<bool> m_audioThreadRunning{false};

    std::vector<std::thread> m_translationThreads;
    std::mutex m_translationThreadsMutex;
};

} // namespace rtvs::pipeline
