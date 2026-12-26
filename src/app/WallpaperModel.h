#pragma once
#include "core/WallpaperProject.h"
#include <QAbstractListModel>
#include <QSet>
#include <QVector>

namespace lwe {

class WallpaperModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QString searchText READ searchText WRITE setSearchText NOTIFY filtersChanged)
    Q_PROPERTY(QString filterType READ filterType WRITE setFilterType NOTIFY filtersChanged)
    Q_PROPERTY(bool onlyFavorites READ onlyFavorites WRITE setOnlyFavorites NOTIFY filtersChanged)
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

    QString searchText() const { return m_searchText; }
    void setSearchText(const QString& text);
    QString filterType() const { return m_filterType; }
    void setFilterType(const QString& type);
    bool onlyFavorites() const { return m_onlyFavorites; }
    void setOnlyFavorites(bool enabled);

signals:
    void filtersChanged();

private:
    void rebuild();
    bool matches(const WallpaperProject& p) const;
    const WallpaperProject* projectAt(int row) const;

    QVector<WallpaperProject> m_projects;
    QVector<int> m_visible;
    QSet<QString> m_favorites;
    QString m_searchText;
    QString m_filterType = QStringLiteral("all");
    bool m_onlyFavorites = false;
};

} // namespace lwe
