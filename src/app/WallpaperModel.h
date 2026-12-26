#pragma once
#include "core/WallpaperProject.h"
#include <QAbstractListModel>
#include <QSet>
#include <QVector>

namespace lwe {

class WallpaperModel : public QAbstractListModel {
    Q_OBJECT
public:
    enum Roles {
        IdRole = Qt::UserRole + 1,
        PathRole,
        TitleRole,
        PreviewRole,
        TypeRole,
        AuthorRole,
        TagsRole,
        ValidRole,
        IsWorkshopRole,
        FavoriteRole,
    };

    explicit WallpaperModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setProjects(QVector<WallpaperProject> projects);
    Q_INVOKABLE QString pathAt(int row) const;
    Q_INVOKABLE QVariantMap detailsForPath(const QString& path) const;
    bool isFavorite(const QString& path) const;
    void setFavorites(const QSet<QString>& favorites);
    QStringList favorites() const { return m_favorites.values(); }

private:
    QVector<WallpaperProject> m_projects;
    QSet<QString> m_favorites;
};

} // namespace lwe
