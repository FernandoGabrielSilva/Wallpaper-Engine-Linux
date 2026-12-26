#pragma once
#include <QJsonObject>
#include <QString>
#include <QVector>

namespace lwe {

struct WallpaperPropertyDef {
    QString key;
    QString type;        // slider, bool, combo, color, textinput, text, group, scenetexture...
    QString label;
    QString condition;   // editor condition string (not evaluated yet)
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

private:
    QVector<WallpaperPropertyDef> m_defs;
};

} // namespace lwe
