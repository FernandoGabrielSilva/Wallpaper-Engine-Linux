#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QVariantMap>
#include <QVector>

namespace lwe {

struct SceneLayer {
    QString id;
    QString name;
    QString image;
    double originX = 0;
    double originY = 0;
    double sizeX = 0;
    double sizeY = 0;
    double scaleX = 1;
    double scaleY = 1;
    double alpha = 1;
    bool visible = true;
};

struct SceneDocument {
    QVector<SceneLayer> layers;
    double width = 1920;
    double height = 1080;
};

struct ScenePoint {
    double x = 0;
    double y = 0;
};

class SceneLoader {
public:
    static SceneDocument load(const QByteArray& sceneJsonBytes, const QVariantMap& projectProperties = {});
    static ScenePoint mapOriginToItem(double originX, double originY, double sizeX, double sizeY,
                                      double scaleX, double scaleY, double sceneWidth, double sceneHeight);
    static double sampleScalarKeyframes(const QJsonArray& frames, double timeSeconds, double defaultValue = 0.0);
};

} // namespace lwe
