#include "pipeline/ISubtitlePipeline.h"
#include "pipeline/SignalSlotPipeline.h"

#include "audio/Resampler.h"
#include "audio/WasapiLoopbackSource.h"
#include "asr/SherpaOnnxStreamingAsr.h"
#include "translate/ITranslateEngine.h"
#include "translate/CTranslate2NllbTranslator.h"
#include "translate/CloudTranslator.h"

#include <QTimer>
#include <QDateTime>
#include <QMetaObject>
#include <QtGlobal>
#include <queue>
#include <mutex>
#include <condition_variable>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>

namespace rtvs::pipeline {

namespace {

std::filesystem::path runtimeRootPath() {
    const QString configuredRuntimeDir = qEnvironmentVariable("RTVIDEOSUB_RUNTIME_DIR");
    if (!configuredRuntimeDir.isEmpty()) {
        return std::filesystem::path(configuredRuntimeDir.toStdString());
    }
    return std::filesystem::current_path() / "var";
}

std::filesystem::path runtimeLogPath() {
    auto dir = runtimeRootPath() / "logs";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return dir / "debug_crash_log.txt";
}

} // namespace

static void log_debug(const std::string& msg) {
    std::ofstream ofs(runtimeLogPath(), std::ios::app);
    if (ofs) {
        ofs << "[DEBUG] " << msg << std::endl;
    }
}

SignalSlotPipeline::SignalSlotPipeline()

    : m_state(PipelineState::Stopped)
    , m_audioSource(nullptr)
    , m_asrEngine(nullptr)
    , m_translator(nullptr)
    , m_subtitleSink(nullptr)
{
}

SignalSlotPipeline::~SignalSlotPipeline() {
    stop();
    delete m_uiTimer;
}

bool SignalSlotPipeline::initialize(const PipelineConfig& cfg) {
    log_debug("Entering initialize()");
    qRegisterMetaType<asr::AsrResult>("asr::AsrResult");
    qRegisterMetaType<PipelineState>("rtvs::pipeline::PipelineState");
    std::lock_guard<std::mutex> lk(m_audioMutex);

    if (m_state == PipelineState::Running) {
        log_debug("Initialize failed: Pipeline is already running");
        setLastError("管线正在运行，无法初始化");
        return false;
    }

    log_debug("Cleaning up previous resources...");
    if (m_uiTimer) {
        log_debug("Stopping UI timer...");
        m_uiTimer->stop();
        delete m_uiTimer;
        m_uiTimer = nullptr;
    }

    m_config = cfg;
    setState(PipelineState::Initializing);

    log_debug("Creating UI timer...");
    m_uiTimer = new QTimer(this);
    const int updateRate = std::max(1, m_config.uiUpdateRateHz);
    m_uiTimer->setInterval(1000 / updateRate);

    log_debug("Connecting timer...");
    connect(m_uiTimer, &QTimer::timeout, this, &SignalSlotPipeline::onUiUpdate);

    log_debug("Calling initializeAsr()...");
    if (!initializeAsr()) {
        log_debug("initializeAsr() failed");
        setLastError("ASR 初始化失败：" + (m_asrEngine ? m_asrEngine->lastError() : "引擎未创建"));
        setState(PipelineState::Error);
        return false;
    }

    if (m_config.enableTranslation && m_config.translateModelDir.empty()) {
        log_debug("Translation enabled but model dir empty, disabling translation");
        m_config.enableTranslation = false;
        setLastError("启用翻译但模型目录/API Key 为空，已自动禁用翻译");
    }

    if (m_config.enableTranslation) {
        log_debug("Calling initializeTranslator()...");
        if (!initializeTranslator()) {
            log_debug("initializeTranslator() failed");
            setLastError("翻译引擎初始化失败：" + (m_translator ? m_translator->lastError() : "引擎未创建"));
            setState(PipelineState::Error);
            return false;
        }
    } else {
        log_debug("Translation is disabled, skipping initialization");
    }

    log_debug("initialize() completed successfully");
    setState(PipelineState::Stopped);
    return true;
}

bool SignalSlotPipeline::initializeAsr() {
    log_debug("Entering initializeAsr()");
    asr::SherpaOnnxStreamingConfig asrCfg;
    asrCfg.encoder = m_config.asrModelDir + "/encoder-epoch-99-avg-1.onnx";
    asrCfg.decoder = m_config.asrModelDir + "/decoder-epoch-99-avg-1.onnx";
    asrCfg.joiner = m_config.asrModelDir + "/joiner-epoch-99-avg-1.onnx";
    asrCfg.tokens = m_config.asrModelDir + "/tokens.txt";
    asrCfg.provider = m_config.asrProvider;
    asrCfg.numThreads = m_config.asrNumThreads;
    asrCfg.modelType = "zipformer";

    log_debug("Creating SherpaOnnxStreamingAsr instance...");
    m_asrEngine = std::make_unique<asr::SherpaOnnxStreamingAsr>(asrCfg);

    log_debug("Calling m_asrEngine->start()...");
    if (!m_asrEngine->start([this](const asr::AsrResult& result) {
        if (!m_running) {
            return;
        }
        log_debug("ASR Callback Fired! Text: " + result.text + (result.isFinal ? " (Final)" : " (Partial)"));
        QMetaObject::invokeMethod(this, [this, result]() {
            this->onAsrResult(result);
        }, Qt::QueuedConnection);
    })) {
        log_debug("m_asrEngine->start() failed");
        setLastError(m_asrEngine->lastError());
        return false;
    }

    log_debug("initializeAsr() completed successfully");
    m_asrStarted = true;
    return true;
}

bool SignalSlotPipeline::initializeTranslator() {
    log_debug("Entering initializeTranslator()");
    translate::TranslateDirection dir = (m_config.translateDirection == "zh")
        ? translate::TranslateDirection::ZhToEn
        : translate::TranslateDirection::EnToZh;

    if (m_config.translateEngineType == "cloud") {
        log_debug("Initializing CloudTranslator...");
        m_translator = std::make_unique<translate::CloudTranslator>();
    } else {
        log_debug("Initializing CTranslate2NllbTranslator...");
        m_translator = std::make_unique<translate::CTranslate2NllbTranslator>();
    }

    log_debug("Calling m_translator->init()...");
    if (!m_translator->init(m_config.translateModelDir, dir)) {
        log_debug("m_translator->init() failed");
        return false;
    }

    log_debug("initializeTranslator() completed successfully");
    return true;
}

bool SignalSlotPipeline::start() {
    log_debug("Entering start()");
    if (m_state != PipelineState::Stopped) {
        log_debug("start() failed: Pipeline state is not Stopped");
        setLastError("管线未处于停止状态");
        return false;
    }
    if (!m_uiTimer || !m_asrEngine) {
        setLastError("管线尚未初始化");
        return false;
    }

    log_debug("Calling startCapture()...");
    startCapture();
    if (m_state == PipelineState::Error) {
        return false;
    }

    log_debug("Starting UI timer...");
    m_uiTimer->start(); // 启动 UI 更新定时器
    m_running = true;
    setState(PipelineState::Running);
    m_currentTime = 0.0;

    log_debug("Starting audio processing thread...");
    m_audioThreadRunning = true;
    m_audioThread = std::thread(&SignalSlotPipeline::processAudio, this);

    log_debug("start() completed successfully");
    return true;
}

void SignalSlotPipeline::stop() {
    if (m_state == PipelineState::Stopped) {
        return;
    }

    m_running = false;
    m_audioThreadRunning = false;
    m_audioCv.notify_all();
    if (m_audioThread.joinable()) {
        m_audioThread.join();
    }

    if (m_asrEngine) {
        m_asrEngine->finish();
        m_asrEngine->stop();
        m_asrEngine.reset();
    }

    joinTranslationThreads();

    m_resampler.reset();
    stopCapture();

    if (m_uiTimer) {
        m_uiTimer->stop();
        delete m_uiTimer;
        m_uiTimer = nullptr;
    }

    {
        std::lock_guard<std::mutex> lk(m_audioMutex);
        std::queue<AudioFrame> empty;
        std::swap(m_audioQueue, empty);
    }

    setState(PipelineState::Stopped);
}

void SignalSlotPipeline::startCapture() {
    log_debug("Entering startCapture()");
    m_audioSource = std::make_unique<audio::WasapiLoopbackSource>();

    if (!m_audioSource->initialize()) {
        log_debug("ERROR: WasapiLoopbackSource initialize failed");
        setLastError("音频采集初始化失败");
        setState(PipelineState::Error);
        return;
    }

    auto format = m_audioSource->nativeFormat();
    if (format.sampleRate <= 0 || format.channels <= 0) {
        log_debug("ERROR: Invalid audio format received from source: Rate=" + std::to_string(format.sampleRate) + ", Ch=" + std::to_string(format.channels));
        setLastError("音频采集启动失败：无法获取有效的设备格式");
        setState(PipelineState::Error);
        return;
    }

    auto callback = [this](const float* samples, std::size_t frames, int channels) {
        double now = QDateTime::currentSecsSinceEpoch();
        log_debug("Audio Callback: received " + std::to_string(frames) + " frames, ch: " + std::to_string(channels));

        {
            std::lock_guard<std::mutex> lk(m_audioMutex);
            m_audioQueue.push({std::vector<float>(samples, samples + frames * channels), now});
            m_audioCv.notify_one();
        }
    };

    log_debug("Calling m_audioSource->start()...");
    if (!m_audioSource->start(callback)) {
        log_debug("m_audioSource->start() failed");
        setLastError("音频采集启动失败：" + m_audioSource->lastError());
        setState(PipelineState::Error);
        return;
    }
    log_debug("startCapture() completed successfully");
}

void SignalSlotPipeline::stopCapture() {
    if (m_audioSource) {
        m_audioSource->stop();
        m_audioSource.reset();
    }
}

void SignalSlotPipeline::setSubtitleSink(ISubtitleSink* sink) {
    m_subtitleSink = sink;
}

PipelineState SignalSlotPipeline::state() const {
    return m_state;
}

std::string SignalSlotPipeline::lastError() const {
    return m_lastError;
}

const PipelineConfig& SignalSlotPipeline::config() const {
    return m_config;
}

void SignalSlotPipeline::onAudioData(const float* samples, std::size_t frames) {
    Q_UNUSED(samples);
    Q_UNUSED(frames);
}

void SignalSlotPipeline::onAsrResult(const asr::AsrResult& result) {
    log_debug("onAsrResult triggered. Text: " + result.text + (result.isFinal ? " (Final)" : " (Partial)"));
    if (!m_running) {
        return;
    }
    if (!m_subtitleSink || result.text.empty()) {
        return;
    }

    if (!result.isFinal) {
        {
            std::lock_guard<std::mutex> lk(m_transMutex);
            m_transState.pendingOriginal = result.text;
            m_transState.pendingTranslation.clear();
            m_transState.hasPending = true;
        }
        onUiUpdate();
        return;
    }

    if (!m_config.enableTranslation || !m_translator) {
        publishSubtitle({result.text, "", true, m_currentTime.load()});
        return;
    }

    {
        std::lock_guard<std::mutex> lk(m_transMutex);
        m_transState.pendingOriginal = result.text;
        m_transState.pendingTranslation.clear();
        m_transState.hasPending = true;
    }
    onUiUpdate();

    std::string originalText = result.text;
    {
        std::lock_guard<std::mutex> lk(m_translationThreadsMutex);
        m_translationThreads.emplace_back([this, originalText]() {
            std::string translated;
            {
                std::lock_guard<std::mutex> lk(m_translateCallMutex);
                translated = m_translator ? m_translator->translate(originalText) : std::string();
            }
            {
                std::lock_guard<std::mutex> lk(m_transMutex);
                if (m_transState.pendingOriginal != originalText) {
                    return;
                }
                m_transState.pendingTranslation = translated;
                m_transState.hasPending = true;
            }
            QMetaObject::invokeMethod(this, "onUiUpdate", Qt::QueuedConnection);
        });
    }
}

void SignalSlotPipeline::onTranslationReady(const std::string& translated) {
    Q_UNUSED(translated);
    onUiUpdate();
}

void SignalSlotPipeline::onUiUpdate() {
    log_debug("onUiUpdate triggered");
    SubtitleEvent event;
    bool hasEvent = false;
    {
        std::lock_guard<std::mutex> lk(m_transMutex);
        if (m_transState.hasPending && !m_transState.pendingOriginal.empty()) {
            event = {
                m_transState.pendingOriginal,
                m_transState.pendingTranslation,
                !m_transState.pendingTranslation.empty(),
                m_currentTime.load()
            };
            hasEvent = true;
        }
    }

    if (hasEvent && m_subtitleSink) {
        publishSubtitle(event);
    }

    double current = m_currentTime.load();
    const int updateRate = std::max(1, m_config.uiUpdateRateHz);
    m_currentTime.store(current + 1.0 / updateRate);
}

void SignalSlotPipeline::processAudio() {
    log_debug("Audio thread started");
    int frameCount = 0;
    while (m_audioThreadRunning) {
        AudioFrame frame;

        {
            std::unique_lock<std::mutex> lk(m_audioMutex);
            m_audioCv.wait(lk, [this] { return !m_audioQueue.empty() || !m_audioThreadRunning; });
            if (!m_audioThreadRunning) break;
            frame = std::move(m_audioQueue.front());
            m_audioQueue.pop();
        }

        frameCount++;
        if (!m_resampler) {
            if (m_audioSource) {
                auto fmt = m_audioSource->nativeFormat();
                if (fmt.sampleRate > 0) {
                    m_resampler = std::make_unique<audio::MonoResampler16k>(fmt.sampleRate, fmt.channels);
                    log_debug("Lazy init resampler: " + std::to_string(fmt.sampleRate) + "Hz, " + std::to_string(fmt.channels) + "ch");
                } else {
                    log_debug("ERROR: Invalid sample rate for lazy init");
                    continue;
                }
            } else {
                log_debug("ERROR: m_audioSource is null for lazy init");
                continue;
            }
        }

        std::vector<float> resampled;
        std::size_t n = m_resampler->process(frame.samples.data(), frame.samples.size() / m_resampler->sourceChannels(), &resampled, nullptr);

        if (n > 0) {
            // 计算 RMS 以确认是否有声音
            double sumSq = 0;
            for (auto s : resampled) sumSq += s * s;
            double rms = std::sqrt(sumSq / n);

            if (frameCount % 100 == 0) {
                log_debug("Processing frame " + std::to_string(frameCount) + ". RMS: " + std::to_string(rms));
            }

            if (!m_asrEngine) {
                log_debug("ERROR: m_asrEngine is null!");
            } else {
                m_asrEngine->feed(resampled.data(), n);
            }
        } else {
            if (frameCount % 100 == 0) {
                log_debug("Resampler produced 0 samples for frame " + std::to_string(frameCount));
            }
        }
    }
    log_debug("Audio thread exiting");
}

void SignalSlotPipeline::updateSubtitle(const SubtitleEvent& event) {
    publishSubtitle(event);
}

void SignalSlotPipeline::joinTranslationThreads() {
    std::vector<std::thread> threads;
    {
        std::lock_guard<std::mutex> lk(m_translationThreadsMutex);
        threads.swap(m_translationThreads);
    }
    for (auto& thread : threads) {
        if (thread.joinable()) {
            thread.join();
        }
    }
}

void SignalSlotPipeline::setState(PipelineState state) {
    if (m_state == state) {
        return;
    }
    m_state = state;
    emit stateChanged(state);
}

void SignalSlotPipeline::setLastError(const std::string& error) {
    m_lastError = error;
    if (!error.empty()) {
        emit errorOccurred(QString::fromStdString(error));
    }
}

void SignalSlotPipeline::publishSubtitle(const SubtitleEvent& event) {
    if (m_subtitleSink) {
        m_subtitleSink->updateSubtitle(event);
    }
    emit subtitleReady(
        QString::fromUtf8(event.original.c_str()),
        QString::fromUtf8(event.translated.c_str()),
        event.isFinal);
}

} // namespace rtvs::pipeline
