#pragma once
#include <QJsonObject>
#include <QString>
#include <QVariantList>
#include <QVector>

namespace lwe {

struct SceneLayer {
    QString name;
    QString imageFile; // absolute path to image/tex (or empty)
    double x = 0;
    double y = 0;
    double width = 0;
    double height = 0;
    double opacity = 1.0;
    double rotation = 0.0;
    double scale = 1.0;
    bool visible = true;
};

class SceneFileLoader {
public:
    bool load(const QString& sceneJsonPath, QString* error = nullptr);
    QVector<SceneLayer> layers() const { return m_layers; }
    double sceneWidth() const { return m_sceneWidth; }
    double sceneHeight() const { return m_sceneHeight; }

private:
    QVector<SceneLayer> m_layers;
    double m_sceneWidth = 1920;
    double m_sceneHeight = 1080;
};

} // namespace lwe
