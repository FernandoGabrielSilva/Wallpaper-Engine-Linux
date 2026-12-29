#include "SceneScript.h"
#include "core/Logger.h"
#include <QJSValueIterator>

namespace lwe {

void SceneScript::disable(const QString& reason) {
    m_disabled = true;
    m_lastError = reason;
    Logger::warn("scene-script", "disabled: " + reason);
}

bool SceneScript::load(const QString& source, QString* error) {
    m_disabled = false;
    m_errorCount = 0;
    m_lastError.clear();
    m_loaded = false;
    m_module = m_engine.evaluate(QStringLiteral("(function(){ var module = {exports:{}}; var exports = module.exports;\n%1\n; return module.exports; })()").arg(source));
    if (m_module.isError()) {
        const QString msg = m_module.toString();
        if (error) *error = msg;
        disable(msg);
        return false;
    }
    // Some scripts export functions directly.
    m_updateFn = m_module.property("update");
    if (!m_updateFn.isCallable()) {
        // try global-style
        QJSValue globalUpdate = m_engine.globalObject().property("update");
        if (globalUpdate.isCallable()) m_updateFn = globalUpdate;
    }
    m_loaded = true;
    return true;
}

void SceneScript::applyUserProperties(const QVariantMap& props) {
    m_userProperties = props;
    m_propsArg = m_engine.toScriptValue(props);
}

QVariantMap SceneScript::update(double timeSeconds, const QVariantMap& userProperties) {
    QVariantMap out;
    if (m_disabled) return out;
    if (!m_loaded) return out;
    if (!userProperties.isEmpty()) applyUserProperties(userProperties);

    if (!m_updateFn.isCallable()) return out;

    QJSValueList args;
    args << QJSValue(timeSeconds);
    args << (m_propsArg.isUndefined() ? m_engine.toScriptValue(m_userProperties) : m_propsArg);
    QJSValue ret = m_updateFn.call(args);
    if (ret.isError()) {
        m_errorCount++;
        m_lastError = ret.toString();
        if (m_errorCount >= 3) disable(m_lastError);
        return out;
    }
    if (ret.isObject()) {
        const QVariant v = ret.toVariant();
        if (v.canConvert<QVariantMap>()) out = v.toMap();
    }
    return out;
}

} // namespace lwe
