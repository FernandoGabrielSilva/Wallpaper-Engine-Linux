#include "AudioSpectrum.h"
#include <algorithm>
#include <cmath>
#include <chrono>

namespace lwe {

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
    // Minimal safe loop: when PulseAudio/FFTW integration is unavailable or no source,
    // do not crash; emit no bands. Full capture can be added behind PulseAudio/FFTW.
    while (m_running.load()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}

} // namespace lwe
