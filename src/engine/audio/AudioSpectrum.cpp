#include "AudioSpectrum.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <thread>
#include <vector>

#ifdef __linux__
#include <pulse/simple.h>
#include <pulse/error.h>
#endif

namespace lwe {

namespace {
constexpr uint32_t kFftSize = 2048;
constexpr int kBandCount = 64;

void fftRadix2(float* re, float* im, uint32_t n) {
    for (uint32_t i = 1, j = 0; i < n; ++i) {
        uint32_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) {
            std::swap(re[i], re[j]);
            std::swap(im[i], im[j]);
        }
    }
    for (uint32_t len = 2; len <= n; len <<= 1) {
        const float angle = -2.0f * static_cast<float>(M_PI) / static_cast<float>(len);
        const float w_step_re = std::cos(angle);
        const float w_step_im = std::sin(angle);
        for (uint32_t i = 0; i < n; i += len) {
            float w_re = 1.0f;
            float w_im = 0.0f;
            for (uint32_t k = 0; k < len / 2; ++k) {
                const float u_re = re[i + k];
                const float u_im = im[i + k];
                const float v_re = re[i + k + len / 2] * w_re - im[i + k + len / 2] * w_im;
                const float v_im = re[i + k + len / 2] * w_im + im[i + k + len / 2] * w_re;
                re[i + k] = u_re + v_re;
                im[i + k] = u_im + v_im;
                re[i + k + len / 2] = u_re - v_re;
                im[i + k + len / 2] = u_im - v_im;
                const float next_re = w_re * w_step_re - w_im * w_step_im;
                w_im = w_re * w_step_im + w_im * w_step_re;
                w_re = next_re;
            }
        }
    }
}

QVector<float> computeBands(const float* samples, uint32_t sampleRate) {
    std::vector<float> re(kFftSize, 0.0f);
    std::vector<float> im(kFftSize, 0.0f);
    for (uint32_t i = 0; i < kFftSize; ++i) {
        const float window = 0.5f - 0.5f * std::cos(2.0f * static_cast<float>(M_PI) * static_cast<float>(i) / static_cast<float>(kFftSize - 1));
        re[i] = samples[i] * window;
    }
    fftRadix2(re.data(), im.data(), kFftSize);

    const uint32_t half = kFftSize / 2;
    std::vector<float> magnitude(half + 1, 0.0f);
    for (uint32_t i = 0; i <= half; ++i) magnitude[i] = std::sqrt(re[i] * re[i] + im[i] * im[i]);

    const float nyquist = static_cast<float>(sampleRate) * 0.5f;
    const float fMin = 30.0f;
    const float fMax = std::min(16000.0f, nyquist);
    const float ratio = fMax / fMin;
    QVector<float> out;
    out.resize(kBandCount);
    for (int band = 0; band < kBandCount; ++band) {
        const float loHz = fMin * std::pow(ratio, static_cast<float>(band) / static_cast<float>(kBandCount));
        const float hiHz = fMin * std::pow(ratio, static_cast<float>(band + 1) / static_cast<float>(kBandCount));
        uint32_t loBin = static_cast<uint32_t>(std::floor(loHz * static_cast<float>(kFftSize) / static_cast<float>(sampleRate)));
        uint32_t hiBin = static_cast<uint32_t>(std::ceil(hiHz * static_cast<float>(kFftSize) / static_cast<float>(sampleRate)));
        loBin = std::min(std::max(loBin, 1u), half);
        hiBin = std::min(std::max(hiBin, loBin + 1), half + 1);
        float peak = 0.0f;
        for (uint32_t bin = loBin; bin < hiBin; ++bin) peak = std::max(peak, magnitude[bin]);
        const float db = 20.0f * std::log10(peak / static_cast<float>(kFftSize) + 1e-7f);
        const float norm = std::clamp((db + 60.0f) / 60.0f, 0.0f, 1.0f);
        out[band] = norm;
    }
    return out;
}
} // namespace

AudioSpectrum::AudioSpectrum(QObject* parent) : QObject(parent) {}
AudioSpectrum::~AudioSpectrum() { stop(); }

float AudioSpectrum::normalizeSensitivity(float s) {
    if (!std::isfinite(s)) return 1.0f;
    return std::clamp(s, 0.0f, 10.0f);
}

QVector<float> AudioSpectrum::normalizeBands(const QVector<float>& in, float sensitivity) {
    const float sens = normalizeSensitivity(sensitivity);
    QVector<float> out;
    out.reserve(in.size());
    for (float v : in) {
        if (!std::isfinite(v)) v = 0.0f;
        out.push_back(std::clamp(v * sens, 0.0f, 1.0f));
    }
    return out;
}

void AudioSpectrum::setSensitivity(float s) {
    m_sensitivity.store(normalizeSensitivity(s));
}

void AudioSpectrum::start() {
    if (m_running.exchange(true)) return;
    m_thread = std::thread([this]() { runLoop(); });
}

void AudioSpectrum::stop() {
    if (!m_running.exchange(false)) return;
    if (m_thread.joinable()) m_thread.join();
}

void AudioSpectrum::runLoop() {
#ifdef __linux__
    const pa_sample_spec spec{PA_SAMPLE_FLOAT32LE, 48000, 2};
    pa_buffer_attr attr{};
    attr.maxlength = static_cast<uint32_t>(-1);
    attr.tlength = static_cast<uint32_t>(-1);
    attr.prebuf = static_cast<uint32_t>(-1);
    attr.minreq = static_cast<uint32_t>(-1);
    attr.fragsize = static_cast<uint32_t>(kFftSize * sizeof(float) * 2);

    int err = 0;
    pa_simple* pa = pa_simple_new(nullptr, "linux-wallpaper-engine", PA_STREAM_RECORD,
                                  nullptr, "wallpaper audio", &spec, nullptr, &attr, &err);
    if (!pa) {
        // No PulseAudio source; keep thread alive but idle (no crash).
        while (m_running.load()) std::this_thread::sleep_for(std::chrono::milliseconds(200));
        return;
    }

    std::vector<float> windowL(kFftSize, 0.0f);
    std::vector<float> windowR(kFftSize, 0.0f);
    std::vector<float> interleaved(kFftSize * 2, 0.0f);

    while (m_running.load()) {
        if (pa_simple_read(pa, interleaved.data(), interleaved.size() * sizeof(float), &err) < 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            continue;
        }
        for (uint32_t i = 0; i < kFftSize; ++i) {
            windowL[i] = interleaved[i * 2];
            windowR[i] = interleaved[i * 2 + 1];
        }
        QVector<float> left = computeBands(windowL.data(), spec.rate);
        QVector<float> right = computeBands(windowR.data(), spec.rate);
        QVector<float> mixed;
        mixed.resize(left.size());
        for (int i = 0; i < left.size(); ++i) mixed[i] = std::max(left[i], right[i]);
        const QVector<float> out = normalizeBands(mixed, m_sensitivity.load());
        emit bandsUpdated(out);
    }

    pa_simple_free(pa);
#else
    while (m_running.load()) std::this_thread::sleep_for(std::chrono::milliseconds(100));
#endif
}

} // namespace lwe
