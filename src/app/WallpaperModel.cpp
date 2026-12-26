#include "app/WallpaperModel.h"

namespace lwe {

WallpaperModel::WallpaperModel(QObject* parent) : QAbstractListModel(parent) {}

int WallpaperModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) return 0;
    return m_projects.size();
}

QVariant WallpaperModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_projects.size()) return {};
    const auto& p = m_projects[index.row()];
    switch (role) {
    case IdRole: return p.id;
    case PathRole: return p.path;
    case TitleRole: return p.title;
    case PreviewRole: return p.preview;
    case TypeRole: return wallpaperTypeName(p.type);
    case AuthorRole: return p.author;
    case TagsRole: return p.tags.join(", ");
    case ValidRole: return p.valid;
    case IsWorkshopRole: return p.isWorkshop;
    case FavoriteRole: return isFavorite(p.path);
    default: return {};
    }
}

QHash<int, QByteArray> WallpaperModel::roleNames() const {
    return {
        {IdRole, "workshopId"},
        {PathRole, "path"},
        {TitleRole, "title"},
        {PreviewRole, "preview"},
        {TypeRole, "typeName"},
        {AuthorRole, "author"},
        {TagsRole, "tags"},
        {ValidRole, "valid"},
        {IsWorkshopRole, "isWorkshop"},
        {FavoriteRole, "isFavorite"},
    };
}

void WallpaperModel::setProjects(QVector<WallpaperProject> projects) {
    beginResetModel();
    m_projects = std::move(projects);
    endResetModel();
}

bool WallpaperModel::isFavorite(const QString& path) const {
    return m_favorites.contains(path);
}

void WallpaperModel::setFavorites(const QSet<QString>& favorites) {
    m_favorites = favorites;
    if (!m_projects.isEmpty()) emit dataChanged(index(0), index(m_projects.size() - 1), {FavoriteRole});
}

void WallpaperModel::toggleFavorite(const QString& path) {
    if (path.isEmpty()) return;
    if (m_favorites.contains(path)) m_favorites.remove(path);
    else m_favorites.insert(path);
    emit favoritesChanged(favorites());
    for (int i = 0; i < m_projects.size(); ++i) {
        if (m_projects[i].path == path) emit dataChanged(index(i), index(i), {FavoriteRole});
    }
}

QString WallpaperModel::pathAt(int row) const {
    if (row < 0 || row >= m_projects.size()) return {};
    return m_projects[row].path;
}

} // namespace lwe
