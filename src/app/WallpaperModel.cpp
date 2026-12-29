#include "app/WallpaperModel.h"
#include <QCollator>
#include <algorithm>

namespace lwe {

WallpaperModel::WallpaperModel(QObject* parent) : QAbstractListModel(parent) {}

int WallpaperModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) return 0;
    return m_visible.size();
}

const WallpaperProject* WallpaperModel::projectAt(int row) const {
    if (row < 0 || row >= m_visible.size()) return nullptr;
    const int source = m_visible[row];
    if (source < 0 || source >= m_projects.size()) return nullptr;
    return &m_projects[source];
}

QString WallpaperModel::activeOutputsForPath(const QString& path) const {
    if (path.isEmpty() || m_activeOutputs.isEmpty()) return {};
    QStringList outputs;
    for (auto it = m_activeOutputs.constBegin(); it != m_activeOutputs.constEnd(); ++it) {
        if (it.value() == path) outputs.push_back(it.key());
    }
    outputs.sort();
    return outputs.join(", ");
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
    case ActiveOutputsRole: return activeOutputsForPath(p->path);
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
        {FavoriteRole, "favorite"},
        {ActiveOutputsRole, "activeOutputs"},
    };
}

bool WallpaperModel::matches(const WallpaperProject& p) const {
    if (m_onlyFavorites && !isFavorite(p.path)) return false;
    if (m_filterType != "all" && wallpaperTypeName(p.type) != m_filterType) return false;
    if (!m_tagFilter.isEmpty()) {
        bool hasTag = false;
        for (const QString& tag : p.tags) {
            if (tag.compare(m_tagFilter, Qt::CaseInsensitive) == 0) { hasTag = true; break; }
        }
        if (!hasTag) return false;
    }
    if (m_searchText.isEmpty()) return true;
    const QString needle = m_searchText.toLower();
    if (p.title.toLower().contains(needle)) return true;
    if (p.author.toLower().contains(needle)) return true;
    if (p.id.toLower().contains(needle)) return true;
    for (const auto& t : p.tags) if (t.toLower().contains(needle)) return true;
    return false;
}

static QString sortKey(const WallpaperProject& p, const QString& sortBy) {
    if (sortBy == "author") return p.author;
    if (sortBy == "type") return wallpaperTypeName(p.type);
    if (sortBy == "id") return p.id;
    return p.title;
}

void WallpaperModel::rebuild(bool resetPage) {
    beginResetModel();
    m_filtered.clear();
    for (int i = 0; i < m_projects.size(); ++i) {
        if (matches(m_projects[i])) m_filtered.push_back(i);
    }

    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    const QString key = m_sortBy;
    const bool asc = m_sortAscending;
    std::stable_sort(m_filtered.begin(), m_filtered.end(), [&](int a, int b) {
        const QString ka = sortKey(m_projects[a], key);
        const QString kb = sortKey(m_projects[b], key);
        const int cmp = collator.compare(ka, kb);
        if (cmp != 0) return asc ? (cmp < 0) : (cmp > 0);
        return asc ? (a < b) : (a > b);
    });

    if (resetPage) m_page = 1;
    const int pc = pageCount();
    if (m_page > pc) m_page = pc;
    if (m_page < 1) m_page = 1;

    m_visible.clear();
    const int start = (m_page - 1) * m_pageSize;
    const int end = qMin(start + m_pageSize, m_filtered.size());
    for (int i = qMax(0, start); i < end; ++i) m_visible.push_back(m_filtered[i]);
    endResetModel();
    emit paginationChanged();
}

int WallpaperModel::pageCount() const {
    const int total = m_filtered.size();
    const int size = qMax(1, m_pageSize);
    return qMax(1, (total + size - 1) / size);
}

void WallpaperModel::setProjects(QVector<WallpaperProject> projects) {
    m_projects = std::move(projects);
    rebuild(false);
}

QString WallpaperModel::pathAt(int row) const {
    const WallpaperProject* p = projectAt(row);
    return p ? p->path : QString();
}

QVariantMap WallpaperModel::detailsForPath(const QString& path) const {
    for (const auto& p : m_projects) {
        if (p.path != path) continue;
        return {
            {"path", p.path},
            {"title", p.title},
            {"author", p.author},
            {"tags", p.tags.join(", ")},
            {"typeName", wallpaperTypeName(p.type)},
            {"preview", p.preview},
            {"id", p.id},
            {"favorite", isFavorite(p.path)},
            {"activeOutputs", activeOutputsForPath(p.path)},
        };
    }
    return {};
}

bool WallpaperModel::isFavorite(const QString& path) const {
    return m_favorites.contains(path);
}

void WallpaperModel::setFavorites(const QSet<QString>& favorites) {
    if (m_favorites == favorites) return;
    m_favorites = favorites;
    rebuild(false);
    if (!m_onlyFavorites) {
        emit dataChanged(index(0, 0), index(rowCount() - 1, 0), {FavoriteRole});
    }
}

void WallpaperModel::setSearchText(const QString& text) {
    if (m_searchText == text) return;
    m_searchText = text;
    rebuild(true);
    emit filtersChanged();
}

void WallpaperModel::setFilterType(const QString& type) {
    if (m_filterType == type) return;
    m_filterType = type;
    rebuild(true);
    emit filtersChanged();
}

void WallpaperModel::setOnlyFavorites(bool enabled) {
    if (m_onlyFavorites == enabled) return;
    m_onlyFavorites = enabled;
    rebuild(true);
    emit filtersChanged();
}

void WallpaperModel::setTagFilter(const QString& tag) {
    if (m_tagFilter == tag) return;
    m_tagFilter = tag;
    rebuild(true);
    emit filtersChanged();
}

void WallpaperModel::setPage(int page) {
    const int clamped = qMax(1, qMin(page, pageCount()));
    if (m_page == clamped) return;
    m_page = clamped;
    rebuild(false);
}

void WallpaperModel::setPageSize(int size) {
    const int next = qMax(1, size);
    if (m_pageSize == next) return;
    m_pageSize = next;
    rebuild(true);
    emit filtersChanged();
}

void WallpaperModel::setSortBy(const QString& sortBy) {
    if (m_sortBy == sortBy) return;
    m_sortBy = sortBy;
    rebuild(true);
    emit sortChanged();
    emit filtersChanged();
}

void WallpaperModel::setSortAscending(bool ascending) {
    if (m_sortAscending == ascending) return;
    m_sortAscending = ascending;
    rebuild(true);
    emit sortChanged();
    emit filtersChanged();
}

void WallpaperModel::setActiveWallpapers(const QMap<QString, QString>& outputToPath) {
    if (m_activeOutputs == outputToPath) return;
    m_activeOutputs = outputToPath;
    if (rowCount() > 0)
        emit dataChanged(index(0, 0), index(rowCount() - 1, 0), {ActiveOutputsRole});
}

} // namespace lwe
