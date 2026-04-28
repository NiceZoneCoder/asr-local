#pragma once

#include <string>
#include <memory>
#include <atomic>
#include <QThread>
#include <QObject>
#include <QString>

namespace rtvs::audio {
class AudioSource;
} // namespace rtvs::audio

namespace rtvs::asr {
class IAsrEngine;
} // namespace rtvs::asr

namespace rtvs::translate {
class ITranslateEngine;
} // namespace rtvs::translate

namespace rtvs::pipeline {

// 字幕事件：ASR 识别结果 + 翻译结果
struct SubtitleEvent {
    std::string original;    // 原文（UTF-8）
    std::string translated;  // 译文（UTF-8）
    bool        isFinal;     // true：原文结束，可以稳定输出翻译
    double      timestamp;   // 时间戳（秒）

    SubtitleEvent() : isFinal(false), timestamp(0.0) {}
    SubtitleEvent(const std::string& orig, const std::string& trans, bool finalFlag, double ts)
        : original(orig), translated(trans), isFinal(finalFlag), timestamp(ts) {}
};

// 字幕显示接口（由 UI 层实现）
class ISubtitleSink {
public:
    virtual ~ISubtitleSink() = default;
    // 更新字幕
    virtual void updateSubtitle(const SubtitleEvent& event) = 0;
};

// 管线配置
struct PipelineConfig {
    // ASR 配置
    std::string asrModelDir;       // ASR 模型目录
    std::string asrProvider;       // "cpu" / "cuda" / "directml"
    int         asrNumThreads     = 2;

    // 翻译配置
    bool        enableTranslation = true;
    std::string translateEngineType = "local"; // "local" / "cloud"
    std::string translateModelDir; // NLLB-200 模型目录 / 云端 API Key
    std::string translateDirection; // "zh" (zh→en) / "en" (en→zh)

    // VAD 配置
    bool        enableVad        = true;
    float       vadThreshold     = 0.5f;

    // 更新频率（Hz），防止 UI 更新过快
    int         uiUpdateRateHz   = 5;

    PipelineConfig() : asrProvider("cpu"), uiUpdateRateHz(5) {}
};

// 管线状态
enum class PipelineState {
    Stopped,
    Initializing,
    Running,
    Error
};

// ISubtitlePipeline — 音频 → ASR → 翻译 → UI 的统一编排接口
class ISubtitlePipeline : public QObject {
    Q_OBJECT
public:
    explicit ISubtitlePipeline(QObject *parent = nullptr) : QObject(parent) {}
    virtual ~ISubtitlePipeline() override = default;

    // 初始化管线（加载模型），需在线程中调用
    virtual bool initialize(const PipelineConfig& config) = 0;

    // 开始运行（启动采集线程）
    virtual bool start() = 0;

    // 停止运行
    virtual void stop() = 0;

    // 注入 UI 层
    virtual void setSubtitleSink(ISubtitleSink* sink) = 0;

    // 状态查询
    virtual PipelineState state() const = 0;
    virtual std::string   lastError() const = 0;

    // 配置访问
    virtual const PipelineConfig& config() const = 0;

signals:
    void stateChanged(rtvs::pipeline::PipelineState state);
    void errorOccurred(const QString& message);
    void subtitleReady(const QString& original, const QString& translated, bool isFinal);
};

} // namespace rtvs::pipeline

Q_DECLARE_METATYPE(rtvs::pipeline::PipelineState)
