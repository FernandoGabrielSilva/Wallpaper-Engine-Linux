#include "app/PropertyModel.h"

namespace lwe {

PropertyModel::PropertyModel(QObject* parent) : QAbstractListModel(parent) {}

int PropertyModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) return 0;
    return m_defs.size();
}

QVariant PropertyModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_defs.size()) return {};
    const auto& d = m_defs[index.row()];
    const QString effective = m_overrides.value(d.key, d.value).toString();
    switch (role) {
    case KeyRole: return d.key;
    case TypeRole: return d.type;
    case LabelRole: return d.label.isEmpty() ? d.key : d.label;
    case ValueRole: return effective;
    case MinRole: return d.min;
    case MaxRole: return d.max;
    case StepRole: return d.step;
    case ConditionRole: return d.condition;
    case OptionsRole: {
        QVariantList list;
        for (const auto& o : d.options) {
            QVariantMap m;
            m["value"] = o.first;
            m["label"] = o.second.isEmpty() ? o.first : o.second;
            list.push_back(m);
        }
        return list;
    }
    case EditableRole: {
        const QString t = d.type.trimmed().toLower();
        return t != "text" && t != "group";
    }
    default: return {};
    }
}

QHash<int, QByteArray> PropertyModel::roleNames() const {
    return {
        {KeyRole, "key"},
        {TypeRole, "typeName"},
        {LabelRole, "label"},
        {ValueRole, "value"},
        {MinRole, "minValue"},
        {MaxRole, "maxValue"},
        {StepRole, "step"},
        {ConditionRole, "condition"},
        {OptionsRole, "options"},
        {EditableRole, "editable"},
    };
}

void PropertyModel::setDefinitions(QVector<WallpaperPropertyDef> defs, const QVariantMap& overrides) {
    beginResetModel();
    m_defs = std::move(defs);
    m_overrides = overrides;
    endResetModel();
}

QString PropertyModel::keyAt(int row) const {
    if (row < 0 || row >= m_defs.size()) return {};
    return m_defs[row].key;
}

QString PropertyModel::valueAt(int row) const {
    if (row < 0 || row >= m_defs.size()) return {};
    const auto& d = m_defs[row];
    return m_overrides.value(d.key, d.value).toString();
}

bool PropertyModel::setValueByKey(const QString& key, const QString& value) {
    for (int i = 0; i < m_defs.size(); ++i) {
        if (m_defs[i].key == key) {
            m_overrides.insert(key, value);
            emit dataChanged(index(i), index(i), {ValueRole});
            emit valueChanged(key, value);
            return true;
        }
    }
    return false;
}

} // namespace lwe
