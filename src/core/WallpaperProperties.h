#pragma once
#include <QColor>
#include <QJsonObject>
#include <QString>
#include <QVector>

namespace lwe {

struct WallpaperPropertyDef {
    QString key;
    QString type;        // slider, bool, combo, color, textinput...
    QString label;
    QString condition;   // editor condition string
    double min = 0.0;
    double max = 0.0;
    double step = 0.0;
    QString value;       // string form for --set-property
    QVector<QPair<QString, QString>> options; // (value, label)
};

class WallpaperProperties {
public:
    bool loadProject(const QString& projectJsonPath);
    QVector<WallpaperPropertyDef> all() const { return m_defs; }
    int count() const { return m_defs.size(); }

    static QString valueAsString(const QJsonValue& value);
    static QString valueForType(const QString& type, const QJsonValue& value);
    // Converts Wallpaper Engine "r g b" (0..1 floats) to #RRGGBB and back.
    static QString colorToHex(const QString& value);
    static QString hexToColor(const QString& hex);
    // Evaluates a Wallpaper Engine property editor condition (e.g. "a.value && b.value == 1").
    static bool evaluateCondition(const QString& condition, const QMap<QString, QString>& values);

private:
    QVector<WallpaperPropertyDef> m_defs;
};

} // namespace lwe
