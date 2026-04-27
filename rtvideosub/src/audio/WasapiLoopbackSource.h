#pragma once

#include "AudioSource.h"

#include <atomic>
#include <memory>
#include <string>
#include <thread>

namespace rtvs::audio {

// Windows WASAPI 环回采集（系统输出声音）。
// 使用默认音频输出端点（eRender / eConsole），共享模式 + AUDCLNT_STREAMFLAGS_LOOPBACK。
// 底层混音格式（通常 48 kHz / 2ch / float32）原样交给回调，由调用方决定是否重采样。
class WasapiLoopbackSource : public AudioSource {
public:
    WasapiLoopbackSource();
    ~WasapiLoopbackSource() override;

    WasapiLoopbackSource(const WasapiLoopbackSource &)            = delete;
    WasapiLoopbackSource &operator=(const WasapiLoopbackSource &) = delete;

    bool start(PcmCallback cb) override;
    void stop() override;
    bool initialize();

    AudioFormat nativeFormat() const override { return m_format; }
    std::string lastError()    const override { return m_lastError; }

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;

    std::thread       m_thread;
    std::atomic<bool> m_running{false};
    PcmCallback       m_callback;
    AudioFormat       m_format{};
    std::string       m_lastError;

    void captureLoop();
};

} // namespace rtvs::audio
