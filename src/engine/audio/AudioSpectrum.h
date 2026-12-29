#pragma once
#include <QObject>
#include <QVector>
#include <atomic>
#include <thread>

namespace lwe {

class AudioSpectrum : public QObject {
    Q_OBJECT
public:
    explicit AudioSpectrum(QObject* parent = nullptr);
    ~AudioSpectrum() override;

    void start();
    void stop();
    void setSensitivity(float s);
    float sensitivity() const { return m_sensitivity; }

    static float normalizeSensitivity(float s);
    static QVector<float> normalizeBands(const QVector<float>& in, float sensitivity);

signals:
    void bandsUpdated(const QVector<float>& bands);

private:
    void runLoop();
    std::atomic<bool> m_running{false};
    std::atomic<float> m_sensitivity{1.0f};
    std::thread m_thread;
};

} // namespace lwe
