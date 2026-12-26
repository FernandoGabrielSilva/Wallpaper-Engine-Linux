#pragma once
#include "core/WallpaperProperties.h"
#include <QAbstractListModel>

namespace lwe {

class PropertyModel : public QAbstractListModel {
    Q_OBJECT
public:
    enum Roles {
        KeyRole = Qt::UserRole + 1,
        TypeRole,
        LabelRole,
        ValueRole,
        MinRole,
        MaxRole,
        StepRole,
        ConditionRole,
        OptionsRole,
        EditableRole,
        VisibleRole
    };

    explicit PropertyModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setDefinitions(QVector<WallpaperPropertyDef> defs, const QVariantMap& overrides = {});
    Q_INVOKABLE QString keyAt(int row) const;
    Q_INVOKABLE QString valueAt(int row) const;
    Q_INVOKABLE bool setValueByKey(const QString& key, const QString& value);
    Q_INVOKABLE static QString colorToHex(const QString& value);
    Q_INVOKABLE static QString hexToColor(const QString& hex);

signals:
    void valueChanged(const QString& key, const QString& value);

private:
    QMap<QString, QString> effectiveValues() const;

    QVector<WallpaperPropertyDef> m_defs;
    QVariantMap m_overrides;
};

} // namespace lwe
