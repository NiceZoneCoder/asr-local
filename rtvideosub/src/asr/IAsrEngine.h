#pragma once

#include <cstddef>
#include <functional>
#include <string>

namespace rtvs::asr {

struct AsrResult {
    std::string text;        // 累积到当前的识别文本（UTF-8）
    bool        isFinal;     // true：上一段讲话在此结束；false：中间 partial 结果
    double      latencyMs;   // 从最近一次 feed() 到此结果的耗时（~0 表示未测量）
};

using AsrResultCallback = std::function<void(const AsrResult &)>;

// 抽象 ASR 引擎：接受 16 kHz mono float32 PCM，输出文本。
// 具体实现：SherpaOnnxStreamingAsr。
class IAsrEngine {
public:
    virtual ~IAsrEngine() = default;

    // 注册回调后再 start；start 成功返回 true，feed/finish 才可用
    virtual bool start(AsrResultCallback cb)                             = 0;

    // 送入 16 kHz mono float32 PCM（frames = 单通道样本数）
    virtual void feed(const float *samples16k, std::size_t frames)       = 0;

    // 通知输入已结束，flush 尾部
    virtual void finish()                                                = 0;

    // 停止并释放当前会话；stop 之后可再次 start 开启新会话
    virtual void stop()                                                  = 0;

    virtual std::string lastError() const                                = 0;
};

} // namespace rtvs::asr
