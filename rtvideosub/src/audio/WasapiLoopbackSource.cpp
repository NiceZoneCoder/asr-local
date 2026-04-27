// KSDATAFORMAT_SUBTYPE_* 仍通过 DEFINE_GUID 声明，所以保留 INITGUID 让它们在本
// TU 里落成定义。接口 / CLSID 则统一用 `__uuidof(...)`，在 MSVC / MinGW 下都原生可用。
#define INITGUID
#include "WasapiLoopbackSource.h"

#include <windows.h>
#include <initguid.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <ksmedia.h>

#include <cstdio>
#include <cstring>
#include <vector>

namespace rtvs::audio {

namespace {

constexpr REFERENCE_TIME REFTIMES_PER_SEC = 10'000'000;    // 100ns units
constexpr REFERENCE_TIME kBufferDuration  = REFTIMES_PER_SEC / 5; // 200 ms

std::string hrToString(HRESULT hr) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "0x%08lX", static_cast<unsigned long>(hr));
    return buf;
}

template <typename T>
void safeRelease(T *&p) {
    if (p) { p->Release(); p = nullptr; }
}

} // namespace

struct WasapiLoopbackSource::Impl {
    bool                 coInited      = false;
    IMMDeviceEnumerator *enumerator    = nullptr;
    IMMDevice           *device        = nullptr;
    IAudioClient        *audioClient   = nullptr;
    IAudioCaptureClient *captureClient = nullptr;
    WAVEFORMATEX        *mixFormat     = nullptr;
    UINT32               bufferFrames  = 0;

    ~Impl() {
        safeRelease(captureClient);
        safeRelease(audioClient);
        safeRelease(device);
        safeRelease(enumerator);
        if (mixFormat) {
            CoTaskMemFree(mixFormat);
            mixFormat = nullptr;
        }
        if (coInited) {
            CoUninitialize();
        }
    }
};

WasapiLoopbackSource::WasapiLoopbackSource() : m_impl(std::make_unique<Impl>()) {}

WasapiLoopbackSource::~WasapiLoopbackSource() {
    stop();
}

bool WasapiLoopbackSource::initialize() {
    m_lastError.clear();

    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (hr == RPC_E_CHANGED_MODE) {
        m_impl->coInited = false;
    } else if (SUCCEEDED(hr)) {
        m_impl->coInited = true;
    } else {
        m_lastError = "CoInitializeEx 失败 " + hrToString(hr);
        return false;
    }

    hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                         __uuidof(IMMDeviceEnumerator),
                         reinterpret_cast<void **>(&m_impl->enumerator));
    if (FAILED(hr)) {
        m_lastError = "CoCreateInstance(MMDeviceEnumerator) " + hrToString(hr);
        return false;
    }

    hr = m_impl->enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &m_impl->device);
    if (FAILED(hr)) {
        m_lastError = "GetDefaultAudioEndpoint " + hrToString(hr);
        return false;
    }

    hr = m_impl->device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                                   reinterpret_cast<void **>(&m_impl->audioClient));
    if (FAILED(hr)) {
        m_lastError = "IMMDevice::Activate(IAudioClient) " + hrToString(hr);
        return false;
    }

    hr = m_impl->audioClient->GetMixFormat(&m_impl->mixFormat);
    if (FAILED(hr)) {
        m_lastError = "GetMixFormat " + hrToString(hr);
        return false;
    }

    m_format.sampleRate    = static_cast<int>(m_impl->mixFormat->nSamplesPerSec);
    m_format.channels      = static_cast<int>(m_impl->mixFormat->nChannels);
    m_format.bitsPerSample = static_cast<int>(m_impl->mixFormat->wBitsPerSample);

    return true;
}

bool WasapiLoopbackSource::start(PcmCallback cb) {
    if (m_running.load()) return true;
    m_callback  = std::move(cb);
    m_lastError.clear();

    if (!initialize()) {
        return false;
    }

    HRESULT hr = m_impl->audioClient->Initialize(
        AUDCLNT_SHAREMODE_SHARED,
        AUDCLNT_STREAMFLAGS_LOOPBACK,
        kBufferDuration, 0, m_impl->mixFormat, nullptr);
    if (FAILED(hr)) {
        m_lastError = "IAudioClient::Initialize " + hrToString(hr);
        return false;
    }

    hr = m_impl->audioClient->GetBufferSize(&m_impl->bufferFrames);
    if (FAILED(hr)) {
        m_lastError = "GetBufferSize " + hrToString(hr);
        return false;
    }

    hr = m_impl->audioClient->GetService(__uuidof(IAudioCaptureClient),
                                         reinterpret_cast<void **>(&m_impl->captureClient));
    if (FAILED(hr)) {
        m_lastError = "GetService(IAudioCaptureClient) " + hrToString(hr);
        return false;
    }

    hr = m_impl->audioClient->Start();
    if (FAILED(hr)) {
        m_lastError = "IAudioClient::Start " + hrToString(hr);
        return false;
    }

    m_running.store(true);
    m_thread = std::thread(&WasapiLoopbackSource::captureLoop, this);
    return true;
}

void WasapiLoopbackSource::stop() {
    if (!m_running.load()) return;
    m_running.store(false);
    if (m_thread.joinable()) m_thread.join();
    if (m_impl && m_impl->audioClient) {
        m_impl->audioClient->Stop();
    }
}

void WasapiLoopbackSource::captureLoop() {
    const WAVEFORMATEX *fmt = m_impl->mixFormat;
    const int channels      = fmt->nChannels;

    bool isFloat = false;
    bool isPcm16 = false;

    if (fmt->wFormatTag == WAVE_FORMAT_IEEE_FLOAT) {
        isFloat = true;
    } else if (fmt->wFormatTag == WAVE_FORMAT_PCM && fmt->wBitsPerSample == 16) {
        isPcm16 = true;
    } else if (fmt->wFormatTag == WAVE_FORMAT_EXTENSIBLE) {
        const auto *ext = reinterpret_cast<const WAVEFORMATEXTENSIBLE *>(fmt);
        if (std::memcmp(&ext->SubFormat, &KSDATAFORMAT_SUBTYPE_IEEE_FLOAT, sizeof(GUID)) == 0) {
            isFloat = true;
        } else if (std::memcmp(&ext->SubFormat, &KSDATAFORMAT_SUBTYPE_PCM, sizeof(GUID)) == 0
                   && fmt->wBitsPerSample == 16) {
            isPcm16 = true;
        }
    }

    if (!isFloat && !isPcm16) {
        m_lastError = "不支持的混音格式 (wFormatTag=" + std::to_string(fmt->wFormatTag)
                      + " bits=" + std::to_string(fmt->wBitsPerSample) + ")";
        m_running.store(false);
        return;
    }

    // 一半缓冲时长作为轮询粒度
    const REFERENCE_TIME actualDurHns =
        static_cast<REFERENCE_TIME>(REFTIMES_PER_SEC) * m_impl->bufferFrames / fmt->nSamplesPerSec;
    DWORD sleepMs = static_cast<DWORD>(actualDurHns / 2 / 10000);
    if (sleepMs == 0) sleepMs = 5;

    std::vector<float> scratch;

    while (m_running.load()) {
        Sleep(sleepMs);

        UINT32 pktLen = 0;
        HRESULT hr = m_impl->captureClient->GetNextPacketSize(&pktLen);
        if (FAILED(hr)) {
            m_lastError = "GetNextPacketSize " + hrToString(hr);
            break;
        }

        while (pktLen != 0 && m_running.load()) {
            BYTE   *data    = nullptr;
            UINT32  nframes = 0;
            DWORD   flags   = 0;

            hr = m_impl->captureClient->GetBuffer(&data, &nframes, &flags, nullptr, nullptr);
            if (FAILED(hr)) {
                m_lastError = "GetBuffer " + hrToString(hr);
                pktLen = 0;
                break;
            }

            const float *pcmFloat = nullptr;

            if (flags & AUDCLNT_BUFFERFLAGS_SILENT) {
                scratch.assign(static_cast<std::size_t>(nframes) * channels, 0.0f);
                pcmFloat = scratch.data();
            } else if (isFloat) {
                pcmFloat = reinterpret_cast<const float *>(data);
            } else { // isPcm16
                const int16_t *src = reinterpret_cast<const int16_t *>(data);
                const std::size_t n = static_cast<std::size_t>(nframes) * channels;
                scratch.resize(n);
                constexpr float kInv = 1.0f / 32768.0f;
                for (std::size_t i = 0; i < n; ++i) scratch[i] = src[i] * kInv;
                pcmFloat = scratch.data();
            }

            if (m_callback && nframes > 0) {
                m_callback(pcmFloat, nframes, channels);
            }

            m_impl->captureClient->ReleaseBuffer(nframes);

            hr = m_impl->captureClient->GetNextPacketSize(&pktLen);
            if (FAILED(hr)) {
                m_lastError = "GetNextPacketSize " + hrToString(hr);
                break;
            }
        }
    }
}

} // namespace rtvs::audio
