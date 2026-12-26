#include "app/WallpaperModel.h"

namespace lwe {

WallpaperModel::WallpaperModel(QObject* parent) : QAbstractListModel(parent) {}

int WallpaperModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) return 0;
    return m_visible.size();
}

const WallpaperProject* WallpaperModel::projectAt(int row) const {
    if (row < 0 || row >= m_visible.size()) return nullptr;
    return &m_projects[m_visible[row]];
}

QVariant WallpaperModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid()) return {};
    const WallpaperProject* p = projectAt(index.row());
    if (!p) return {};
    switch (role) {
    case IdRole: return p->id;
    case PathRole: return p->path;
    case TitleRole: return p->title;
    case PreviewRole: return p->preview;
    case TypeRole: return wallpaperTypeName(p->type);
    case AuthorRole: return p->author;
    case TagsRole: return p->tags.join(", ");
    case ValidRole: return p->valid;
    case IsWorkshopRole: return p->isWorkshop;
    case FavoriteRole: return isFavorite(p->path);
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

bool WallpaperModel::matches(const WallpaperProject& p) const {
    if (m_onlyFavorites && !isFavorite(p.path)) return false;
    if (!m_filterType.isEmpty() && m_filterType != QLatin1String("all") &&
        wallpaperTypeName(p.type) != m_filterType) return false;
    if (!m_searchText.trimmed().isEmpty()) {
        const QString q = m_searchText.trimmed().toLower();
        const QString haystack = (p.title + ' ' + p.author + ' ' + p.tags.join(' ') + ' ' + p.id + ' ' + p.path).toLower();
        if (!haystack.contains(q)) return false;
    }
    return true;
}

void WallpaperModel::rebuild() {
    beginResetModel();
    m_visible.clear();
    for (int i = 0; i < m_projects.size(); ++i) {
        if (matches(m_projects[i])) m_visible.append(i);
    }
    endResetModel();
}

void WallpaperModel::setProjects(QVector<WallpaperProject> projects) {
    m_projects = std::move(projects);
    rebuild();
}

bool WallpaperModel::isFavorite(const QString& path) const {
    return m_favorites.contains(path);
}

void WallpaperModel::setFavorites(const QSet<QString>& favorites) {
    m_favorites = favorites;
    if (m_onlyFavorites) {
        rebuild();
    } else if (!m_visible.isEmpty()) {
        emit dataChanged(index(0), index(m_visible.size() - 1), {FavoriteRole});
    }
}

QString WallpaperModel::pathAt(int row) const {
    const WallpaperProject* p = projectAt(row);
    return p ? p->path : QString();
}

QVariantMap WallpaperModel::detailsForPath(const QString& path) const {
    for (const auto& p : m_projects) {
        if (p.path == path) {
            return {
                {"title", p.title},
                {"preview", p.preview},
                {"typeName", wallpaperTypeName(p.type)},
            };
        }
    }
    return {};
}

void WallpaperModel::setSearchText(const QString& text) {
    if (m_searchText == text) return;
    m_searchText = text;
    rebuild();
    emit filtersChanged();
}

void WallpaperModel::setFilterType(const QString& type) {
    if (m_filterType == type) return;
    m_filterType = type;
    rebuild();
    emit filtersChanged();
}

void WallpaperModel::setOnlyFavorites(bool enabled) {
    if (m_onlyFavorites == enabled) return;
    m_onlyFavorites = enabled;
    rebuild();
    emit filtersChanged();
}

} // namespace lwe
