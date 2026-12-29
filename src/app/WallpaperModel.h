#pragma once
#include "core/WallpaperProject.h"
#include <QAbstractListModel>
#include <QMap>
#include <QSet>
#include <QVector>

namespace lwe {

class WallpaperModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QString searchText READ searchText WRITE setSearchText NOTIFY filtersChanged)
    Q_PROPERTY(QString filterType READ filterType WRITE setFilterType NOTIFY filtersChanged)
    Q_PROPERTY(bool onlyFavorites READ onlyFavorites WRITE setOnlyFavorites NOTIFY filtersChanged)
    Q_PROPERTY(QString tagFilter READ tagFilter WRITE setTagFilter NOTIFY filtersChanged)
    Q_PROPERTY(int page READ page WRITE setPage NOTIFY paginationChanged)
    Q_PROPERTY(int pageSize READ pageSize WRITE setPageSize NOTIFY paginationChanged)
    Q_PROPERTY(int pageCount READ pageCount NOTIFY paginationChanged)
    Q_PROPERTY(int totalPages READ pageCount NOTIFY paginationChanged)
    Q_PROPERTY(int totalFiltered READ totalFiltered NOTIFY paginationChanged)
    Q_PROPERTY(int resultCount READ totalFiltered NOTIFY paginationChanged)
    Q_PROPERTY(QString sortBy READ sortBy WRITE setSortBy NOTIFY sortChanged)
    Q_PROPERTY(QString sortMode READ sortBy WRITE setSortBy NOTIFY sortChanged)
    Q_PROPERTY(bool sortAscending READ sortAscending WRITE setSortAscending NOTIFY sortChanged)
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
        ActiveOutputsRole,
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
    QString tagFilter() const { return m_tagFilter; }
    void setTagFilter(const QString& tag);

    int page() const { return m_page; }
    int pageSize() const { return m_pageSize; }
    int pageCount() const;
    int totalFiltered() const { return m_filtered.size(); }
    QString sortBy() const { return m_sortBy; }
    bool sortAscending() const { return m_sortAscending; }

    Q_INVOKABLE void setPage(int page);
    Q_INVOKABLE void nextPage() { setPage(m_page + 1); }
    Q_INVOKABLE void previousPage() { setPage(m_page - 1); }
    Q_INVOKABLE void setPageSize(int size);
    Q_INVOKABLE void setSortBy(const QString& sortBy);
    Q_INVOKABLE void setSortAscending(bool ascending);
    void setActiveWallpapers(const QMap<QString, QString>& outputToPath);

signals:
    void filtersChanged();
    void paginationChanged();
    void sortChanged();

private:
    void rebuild(bool resetPage = true);
    bool matches(const WallpaperProject& p) const;
    const WallpaperProject* projectAt(int row) const;
    QString activeOutputsForPath(const QString& path) const;

    QVector<WallpaperProject> m_projects;
    QVector<int> m_filtered;
    QVector<int> m_visible;
    QSet<QString> m_favorites;
    QMap<QString, QString> m_activeOutputs; // output -> path
    QString m_searchText;
    QString m_filterType = QStringLiteral("all");
    QString m_tagFilter;
    QString m_sortBy = QStringLiteral("title");
    bool m_onlyFavorites = false;
    bool m_sortAscending = true;
    int m_page = 1;
    int m_pageSize = 24;
};

} // namespace lwe
