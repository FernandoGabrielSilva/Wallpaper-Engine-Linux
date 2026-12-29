#pragma once
#include <QJSEngine>
#include <QJSValue>
#include <QString>
#include <QVariantMap>

namespace lwe {

class SceneScript {
public:
    bool load(const QString& source, QString* error = nullptr);
    QVariantMap update(double timeSeconds, const QVariantMap& userProperties = {});
    void applyUserProperties(const QVariantMap& props);
    bool isDisabled() const { return m_disabled; }
    QString lastError() const { return m_lastError; }

private:
    void disable(const QString& reason);
    QJSEngine m_engine;
    QJSValue m_module;
    QJSValue m_updateFn;
    QJSValue m_propsArg;
    QVariantMap m_userProperties;
    QString m_lastError;
    int m_errorCount = 0;
    bool m_loaded = false;
    bool m_disabled = false;
};

} // namespace lwe
