#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QPluginLoader>
#include <QtTest>

class LayerShellPluginTests : public QObject {
    Q_OBJECT
private slots:
    void pluginLoadsAndExportsKey() {
        const QString pluginPath = QDir(QStringLiteral(LWE_LAYER_SHELL_PLUGIN_DIR))
                                       .filePath(QStringLiteral("liblwe-layer-shell.so"));
        QVERIFY2(QFileInfo::exists(pluginPath), qPrintable(pluginPath));
        QPluginLoader loader(pluginPath);
        const QJsonObject meta = loader.metaData();
        const QJsonArray keys = meta.value("MetaData").toObject().value("Keys").toArray();
        bool hasKey = false;
        for (const QJsonValue& v : keys) if (v.toString() == "lwe-layer-shell") hasKey = true;
        QVERIFY2(hasKey, "plugin metadata missing lwe-layer-shell key");
    }
};

QTEST_GUILESS_MAIN(LayerShellPluginTests)
#include "LayerShellPluginTests.moc"
