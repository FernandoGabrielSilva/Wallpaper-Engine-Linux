#include "backend/ControlClient.h"
#include "core/Logger.h"
#include "core/Paths.h"
#include "core/PkgMaterializer.h"
#include "core/TexReader.h"
#include "core/WallpaperResolver.h"
#include "SceneDocument.h"

#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#ifdef LWE_HAVE_WEBENGINE
#include <QtWebEngineQuick/qtwebenginequickglobal.h>
#endif
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QScreen>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QImage>
#include <QCryptographicHash>

#include <csignal>
#include <atomic>

static std::atomic<bool> g_quit{false};
static void onSignal(int) { g_quit.store(true); }

static QString detectType(const QString& path) {
    const QString ext = QFileInfo(path).suffix().toLower();
    if (ext == "mp4" || ext == "webm" || ext == "mkv" || ext == "avi" || ext == "mov") return "video";
    if (ext == "html" || ext == "htm") return "web";
    if (ext == "gif") return "image";
    if (ext == "png" || ext == "jpg" || ext == "jpeg" || ext == "bmp" || ext == "webp") return "image";
    if (ext == "pkg") return "scene";
    if (QFileInfo(path).isDir()) return "scene";
    return "unknown";
}

struct EngineState {
    QString source;
    QString type;
    bool paused = false;
    int fps = 0;
    float volume = 1.0f;
    bool muted = false;
};

static QJsonObject okReply(const QJsonObject& extra = {}) {
    QJsonObject o = extra;
    o["ok"] = true;
    return o;
}
static QJsonObject errReply(const QString& msg) {
    return QJsonObject{{"ok", false}, {"error", msg}};
}

static QString ensureTexPng(const QString& texPath) {
    const QFileInfo fi(texPath);
    const QByteArray key = fi.absoluteFilePath().toUtf8() + "|" + QByteArray::number(fi.lastModified().toMSecsSinceEpoch());
    const QString hash = QString::fromLatin1(QCryptographicHash::hash(key, QCryptographicHash::Sha1).toHex());
    const QString out = QDir(lwe::Paths::cacheDir()).filePath("tex/" + hash + ".png");
    if (QFileInfo::exists(out)) return out;
    lwe::TexReader reader;
    QString err;
    if (!reader.load(texPath, &err)) {
        lwe::Logger::warn("lwe-engine", "tex decode failed: " + texPath + ": " + err);
        return {};
    }
    QDir().mkpath(QFileInfo(out).absolutePath());
    if (!reader.image().save(out, "PNG")) {
        lwe::Logger::warn("lwe-engine", "tex png save failed: " + out);
        return {};
    }
    return out;
}

static QVariantList buildSceneLayers(const QString& source, double& sceneW, double& sceneH) {
    QVariantList out;
    QString sceneJson;
    const QFileInfo info(source);
    if (info.isDir()) {
        sceneJson = QDir(info.absoluteFilePath()).filePath("scene.json");
    } else if (info.suffix().compare("pkg", Qt::CaseInsensitive) == 0) {
        QString err;
        const QString dir = lwe::PkgMaterializer::materialize(info.absoluteFilePath(), &err);
        if (dir.isEmpty()) {
            lwe::Logger::warn("lwe-engine", "pkg materialize failed: " + err);
            return out;
        }
        sceneJson = QDir(dir).filePath("scene.json");
    } else if (info.fileName().compare("scene.json", Qt::CaseInsensitive) == 0) {
        sceneJson = info.absoluteFilePath();
    } else {
        sceneJson = QDir(info.absolutePath()).filePath("scene.json");
    }

    lwe::SceneDocument doc;
    QString err;
    if (!doc.load(sceneJson, &err)) {
        lwe::Logger::warn("lwe-engine", "scene load failed: " + err);
        return out;
    }
    sceneW = doc.sceneWidth();
    sceneH = doc.sceneHeight();
    for (const auto& layer : doc.layers()) {
        QString img = layer.imageFile;
        if (img.endsWith(".tex", Qt::CaseInsensitive)) {
            const QString png = ensureTexPng(img);
            if (png.isEmpty()) continue;
            img = png;
        }
        if (img.isEmpty() || !QFileInfo::exists(img)) continue;
        QVariantMap m;
        m["name"] = layer.name;
        m["image"] = QUrl::fromLocalFile(img).toString();
        m["x"] = layer.x;
        m["y"] = layer.y;
        m["width"] = layer.width;
        m["height"] = layer.height;
        m["opacity"] = layer.opacity;
        m["visible"] = layer.visible;
        out.push_back(m);
    }
    return out;
}

int main(int argc, char* argv[]) {
    // Layer-shell integration must be selected before QGuiApplication on Wayland.
    const bool hasWayland = !qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY");
    bool windowMode = false;
    for (int i = 1; i < argc; ++i) {
        if (QString::fromLocal8Bit(argv[i]) == "--window") { windowMode = true; break; }
    }
    if (hasWayland && !windowMode) {
        qputenv("QT_WAYLAND_SHELL_INTEGRATION", "lwe-layer-shell");
        const QString appDir = QDir(QCoreApplication::applicationDirPath()).absolutePath();
        const QString pluginRoot = QDir(appDir).filePath("plugins");
        const QString existing = QString::fromLocal8Bit(qgetenv("QT_PLUGIN_PATH"));
        if (QDir(pluginRoot).exists()) {
            qputenv("QT_PLUGIN_PATH", existing.isEmpty() ? pluginRoot.toUtf8() : (pluginRoot + ":" + existing).toUtf8());
        }
    }

#ifdef LWE_HAVE_WEBENGINE
    QtWebEngineQuick::initialize();
#endif
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName("lwe-engine");
    QGuiApplication::setOrganizationName("linux-wallpaper-engine");

    QCommandLineParser parser;
    parser.setApplicationDescription("Linux Wallpaper Engine native renderer");
    parser.addHelpOption();
    parser.addPositionalArgument("source", "Wallpaper file/dir/pkg");
    QCommandLineOption windowOpt("window", "Render in window (debug)");
    QCommandLineOption screenOpt("screen-root", "Output name", "output");
    QCommandLineOption layerOpt("layer", "Layer (background/bottom/top/overlay)", "layer", "background");
    QCommandLineOption fpsOpt("fps", "FPS limit", "fps", "0");
    QCommandLineOption volumeOpt("volume", "Volume 0-100", "volume", "100");
    QCommandLineOption silentOpt("silent", "Mute audio");
    QCommandLineOption scalingOpt("scaling", "Scaling mode", "mode", "fill");
    QCommandLineOption widthOpt("width", "Window width", "w", "1280");
    QCommandLineOption heightOpt("height", "Window height", "h", "720");
    QCommandLineOption transitionOpt("transition", "Transition (reserved)", "name", "fade");
    QCommandLineOption transitionDurOpt("transition-duration", "Transition ms", "ms", "1000");
    QCommandLineOption transitionModeOpt("transition-mode", "Transition mode", "mode", "freeze");
    QCommandLineOption audioDevOpt("audio-device", "Audio device", "dev");
    QCommandLineOption sensitivityOpt("audio-sensitivity", "Audio sensitivity", "v", "1.0");
    QCommandLineOption effectsOpt("effects", "Effects JSON", "json");
    QCommandLineOption setPropOpt("set-property", "Property key=value", "kv");
    QCommandLineOption disableOpt("disable-object", "Disable object name", "name");
    parser.addOption(windowOpt);
    parser.addOption(screenOpt);
    parser.addOption(layerOpt);
    parser.addOption(fpsOpt);
    parser.addOption(volumeOpt);
    parser.addOption(silentOpt);
    parser.addOption(scalingOpt);
    parser.addOption(widthOpt);
    parser.addOption(heightOpt);
    parser.addOption(transitionOpt);
    parser.addOption(transitionDurOpt);
    parser.addOption(transitionModeOpt);
    parser.addOption(audioDevOpt);
    parser.addOption(sensitivityOpt);
    parser.addOption(effectsOpt);
    parser.addOption(setPropOpt);
    parser.addOption(disableOpt);
    parser.process(app);

    const QStringList pos = parser.positionalArguments();
    if (pos.isEmpty()) {
        fprintf(stderr, "lwe-engine: missing source\n");
        return 2;
    }

    EngineState state;
    state.source = QFileInfo(pos.first()).absoluteFilePath();
    state.type = detectType(state.source);
    state.fps = parser.value(fpsOpt).toInt();
    state.muted = parser.isSet(silentOpt);
    state.volume = state.muted ? 0.0f : (parser.value(volumeOpt).toFloat() / 100.0f);

    lwe::Logger::setLevel(lwe::LogLevel::Info);
    lwe::Logger::info("lwe-engine", "source=" + state.source + " type=" + state.type);

    double sceneW = 1920.0;
    double sceneH = 1080.0;
    QVariantList sceneLayers;
    if (state.type == "scene") {
        sceneLayers = buildSceneLayers(state.source, sceneW, sceneH);
        lwe::Logger::info("lwe-engine", "scene layers loaded: " + QString::number(sceneLayers.size()));
    }

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("engineSource", QUrl::fromLocalFile(state.source));
    engine.rootContext()->setContextProperty("engineType", state.type);
    engine.rootContext()->setContextProperty("enginePaused", state.paused);
    engine.rootContext()->setContextProperty("engineVolume", state.volume);
    engine.rootContext()->setContextProperty("engineMuted", state.muted);
    engine.rootContext()->setContextProperty("engineScaling", parser.value(scalingOpt));
    engine.rootContext()->setContextProperty("sceneLayers", sceneLayers);
    engine.rootContext()->setContextProperty("sceneWidth", sceneW);
    engine.rootContext()->setContextProperty("sceneHeight", sceneH);

    engine.loadFromModule(QStringLiteral("LweEngine"), QStringLiteral("EngineRoot"));
    if (engine.rootObjects().isEmpty()) {
        lwe::Logger::error("lwe-engine", "failed to load QML");
        return 1;
    }

    QQuickWindow* win = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
    if (!win) {
        lwe::Logger::error("lwe-engine", "root is not a window");
        return 1;
    }

    win->setProperty("lweLayer", parser.value(layerOpt));
    win->setProperty("lweScope", QStringLiteral("lwe-wallpaper"));
    win->setProperty("lweMouseInput", false);
    win->setProperty("lweKeyboard", false);
    win->setProperty("lweExclusiveZone", -1);

    if (parser.isSet(windowOpt)) {
        win->resize(parser.value(widthOpt).toInt(), parser.value(heightOpt).toInt());
        win->setTitle(QStringLiteral("lwe-engine preview"));
        win->show();
    } else {
        // On Wayland layer-shell, the shell sets size; on X11 show fullscreen-ish.
        win->setWidth(1920);
        win->setHeight(1080);
        win->show();
    }

    // Control socket
    QLocalServer server;
    const QString screenRoot = parser.isSet(windowOpt) ? QString() : parser.value(screenOpt);
    const QString key = lwe::ControlClient::controlKey(screenRoot, screenRoot.isEmpty() ? QString() : parser.value(layerOpt));
    const QString socketPath = lwe::ControlClient::socketPath(key);
    QDir().mkpath(QFileInfo(socketPath).absolutePath());
    QFile::remove(socketPath);
    if (server.listen(socketPath)) {
        lwe::Logger::info("lwe-engine", "control socket: " + socketPath);
    } else {
        lwe::Logger::warn("lwe-engine", "failed to listen control socket: " + server.errorString());
    }

    QObject::connect(&server, &QLocalServer::newConnection, &server, [&]() {
        while (QLocalSocket* client = server.nextPendingConnection()) {
            QObject::connect(client, &QLocalSocket::readyRead, win, [client, &state, &engine, win]() {
                while (client->canReadLine()) {
                    const QByteArray line = client->readLine().trimmed();
                    const QJsonObject cmd = QJsonDocument::fromJson(line).object();
                    const QString name = cmd.value("cmd").toString(cmd.value("action").toString());
                    if (name == "pause") {
                        state.paused = true;
                        engine.rootContext()->setContextProperty("enginePaused", true);
                        client->write(QJsonDocument(okReply()).toJson(QJsonDocument::Compact) + "\n");
                    } else if (name == "play" || name == "resume") {
                        state.paused = false;
                        engine.rootContext()->setContextProperty("enginePaused", false);
                        client->write(QJsonDocument(okReply()).toJson(QJsonDocument::Compact) + "\n");
                    } else if (name == "stop" || name == "quit") {
                        client->write(QJsonDocument(okReply()).toJson(QJsonDocument::Compact) + "\n");
                        client->flush();
                        QTimer::singleShot(0, qApp, &QCoreApplication::quit);
                    } else if (name == "fps") {
                        state.fps = cmd.value("fps").toInt();
                        client->write(QJsonDocument(okReply({{"fps", state.fps}})).toJson(QJsonDocument::Compact) + "\n");
                    } else if (name == "volume") {
                        if (cmd.contains("volume")) state.volume = cmd.value("volume").toDouble(100.0) / 100.0;
                        if (cmd.contains("muted")) state.muted = cmd.value("muted").toBool();
                        engine.rootContext()->setContextProperty("engineVolume", state.muted ? 0.0 : state.volume);
                        engine.rootContext()->setContextProperty("engineMuted", state.muted);
                        client->write(QJsonDocument(okReply()).toJson(QJsonDocument::Compact) + "\n");
                    } else if (cmd.contains("path") || name == "switch") {
                        const QString newPath = cmd.value("path").toString();
                        if (!newPath.isEmpty()) {
                            state.source = newPath;
                            state.type = detectType(newPath);
                            engine.rootContext()->setContextProperty("engineSource", QUrl::fromLocalFile(state.source));
                            engine.rootContext()->setContextProperty("engineType", state.type);
                            if (state.type == "scene") {
                                double sw = 1920.0, sh = 1080.0;
                                const QVariantList layers = buildSceneLayers(state.source, sw, sh);
                                engine.rootContext()->setContextProperty("sceneLayers", layers);
                                engine.rootContext()->setContextProperty("sceneWidth", sw);
                                engine.rootContext()->setContextProperty("sceneHeight", sh);
                            } else {
                                engine.rootContext()->setContextProperty("sceneLayers", QVariantList{});
                            }
                        }
                        if (cmd.contains("muted")) { state.muted = cmd.value("muted").toBool(); engine.rootContext()->setContextProperty("engineMuted", state.muted); }
                        if (cmd.contains("volume")) { state.volume = cmd.value("volume").toDouble(1.0); engine.rootContext()->setContextProperty("engineVolume", state.muted ? 0.0 : state.volume); }
                        client->write(QJsonDocument(okReply()).toJson(QJsonDocument::Compact) + "\n");
                    } else {
                        client->write(QJsonDocument(errReply("unknown command")).toJson(QJsonDocument::Compact) + "\n");
                    }
                    client->flush();
                }
            });
            QObject::connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
        }
    });

    std::signal(SIGTERM, onSignal);
    std::signal(SIGINT, onSignal);
    QTimer quitPoll;
    QObject::connect(&quitPoll, &QTimer::timeout, &app, [&]() { if (g_quit.load()) app.quit(); });
    quitPoll.start(200);

    const int rc = app.exec();
    server.close();
    QFile::remove(socketPath);
    return rc;
}
