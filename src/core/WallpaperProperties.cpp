#include "core/WallpaperProperties.h"
#include "core/Logger.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QVariant>

namespace lwe {

namespace {

struct CondToken {
    enum Kind { Ident, Number, String, Op, LParen, RParen, End };
    Kind kind = End;
    QString text;
};

std::vector<CondToken> tokenizeCondition(const QString& s) {
    std::vector<CondToken> tokens;
    int i = 0;
    while (i < s.size()) {
        if (s[i].isSpace()) { ++i; continue; }
        if (s[i] == '(') { tokens.push_back({CondToken::LParen, "("}); ++i; continue; }
        if (s[i] == ')') { tokens.push_back({CondToken::RParen, ")"}); ++i; continue; }
        if (s[i] == '"' || s[i] == '\'') {
            const QChar quote = s[i++];
            QString value;
            while (i < s.size() && s[i] != quote) {
                if (s[i] == '\\' && i + 1 < s.size()) ++i;
                value += s[i++];
            }
            if (i < s.size()) ++i;
            tokens.push_back({CondToken::String, value});
            continue;
        }
        if (s[i] == '&' && i + 1 < s.size() && s[i + 1] == '&') {
            tokens.push_back({CondToken::Op, "&&"}); i += 2; continue;
        }
        if (s[i] == '|' && i + 1 < s.size() && s[i + 1] == '|') {
            tokens.push_back({CondToken::Op, "||"}); i += 2; continue;
        }
        if (s[i] == '=' && i + 1 < s.size() && s[i + 1] == '=') {
            tokens.push_back({CondToken::Op, "=="}); i += 2; continue;
        }
        if (s[i] == '!' && i + 1 < s.size() && s[i + 1] == '=') {
            tokens.push_back({CondToken::Op, "!="}); i += 2; continue;
        }
        if (s[i] == '>' || s[i] == '<') {
            if (i + 1 < s.size() && s[i + 1] == '=') {
                tokens.push_back({CondToken::Op, QString(s[i]) + '='}); i += 2; continue;
            }
            tokens.push_back({CondToken::Op, QString(s[i++])});
            continue;
        }
        if (s[i] == '!') { tokens.push_back({CondToken::Op, "!"}); ++i; continue; }
        if (s[i].isDigit()) {
            int start = i++;
            while (i < s.size() && (s[i].isDigit() || s[i] == '.')) ++i;
            tokens.push_back({CondToken::Number, s.mid(start, i - start)});
            continue;
        }
        if (s[i].isLetter() || s[i] == '_') {
            int start = i++;
            while (i < s.size() && (s[i].isLetterOrNumber() || s[i] == '_' || s[i] == '.')) ++i;
            tokens.push_back({CondToken::Ident, s.mid(start, i - start)});
            continue;
        }
        ++i; // ignore unsupported characters instead of executing them
    }
    tokens.push_back({CondToken::End, {}});
    return tokens;
}

QVariant toComparable(const QString& raw) {
    const QString s = raw.trimmed();
    if (s.compare("true", Qt::CaseInsensitive) == 0) return true;
    if (s.compare("false", Qt::CaseInsensitive) == 0) return false;
    bool ok = false;
    const double n = s.toDouble(&ok);
    if (ok && !s.isEmpty()) return n;
    return s;
}

bool isTruthy(const QVariant& v) {
    if (v.typeId() == QMetaType::Bool) return v.toBool();
    if (v.typeId() == QMetaType::Double || v.typeId() == QMetaType::Int) return v.toDouble() != 0.0;
    const QString s = v.toString().trimmed();
    return !s.isEmpty() && s.compare("false", Qt::CaseInsensitive) != 0 && s != "0";
}

class ConditionParser {
public:
    ConditionParser(std::vector<CondToken> tokens, const QMap<QString, QString>& values)
        : m_tokens(std::move(tokens)), m_values(values) {}

    bool eval() { return isTruthy(parseOr()); }

private:
    const CondToken& peek() const { return m_tokens[m_pos]; }
    const CondToken& next() { return m_tokens[m_pos++]; }

    QVariant parseOr() {
        QVariant left = parseAnd();
        while (peek().kind == CondToken::Op && peek().text == "||") {
            next();
            const QVariant right = parseAnd();
            left = isTruthy(left) || isTruthy(right);
        }
        return left;
    }

    QVariant parseAnd() {
        QVariant left = parseComparison();
        while (peek().kind == CondToken::Op && peek().text == "&&") {
            next();
            const QVariant right = parseComparison();
            left = isTruthy(left) && isTruthy(right);
        }
        return left;
    }

    QVariant parseComparison() {
        QVariant left = parseUnary();
        if (peek().kind != CondToken::Op) return left;
        const QString op = peek().text;
        if (op != "==" && op != "!=" && op != ">" && op != "<" && op != ">=" && op != "<=") return left;
        next();
        const QVariant right = parseUnary();
        if (op == "==" || op == "!=") {
            bool eq = false;
            if (left.typeId() == QMetaType::QString || right.typeId() == QMetaType::QString) {
                eq = left.toString().compare(right.toString(), Qt::CaseInsensitive) == 0;
            } else {
                eq = left.toDouble() == right.toDouble();
            }
            return op == "==" ? eq : !eq;
        }
        const double a = toComparable(left.toString()).toDouble();
        const double b = toComparable(right.toString()).toDouble();
        if (op == ">") return a > b;
        if (op == "<") return a < b;
        if (op == ">=") return a >= b;
        if (op == "<=") return a <= b;
        return isTruthy(left);
    }

    QVariant parseUnary() {
        if (peek().kind == CondToken::Op && peek().text == "!") {
            next();
            return !isTruthy(parseUnary());
        }
        if (peek().kind == CondToken::LParen) {
            next();
            const QVariant result = parseOr();
            if (peek().kind == CondToken::RParen) next();
            return result;
        }
        const CondToken t = next();
        if (t.kind == CondToken::Number) return t.text.toDouble();
        if (t.kind == CondToken::String) return toComparable(t.text);
        if (t.kind == CondToken::Ident) {
            QString name = t.text;
            const int dot = name.lastIndexOf('.');
            if (dot > 0) name = name.left(dot);
            return toComparable(m_values.value(name));
        }
        return false;
    }

    std::vector<CondToken> m_tokens;
    const QMap<QString, QString>& m_values;
    size_t m_pos = 0;
};

} // namespace

QString WallpaperProperties::valueAsString(const QJsonValue& value) {
    if (value.isString()) return value.toString();
    if (value.isBool()) return value.toBool() ? "true" : "false";
    if (value.isDouble()) return QString::number(value.toDouble(), 'g', 17);
    return {};
}

QString WallpaperProperties::valueForType(const QString& type, const QJsonValue& value) {
    const QString t = type.trimmed().toLower();
    if (t == "text") return QString(); // editor label, not a value
    return valueAsString(value);
}

QString WallpaperProperties::colorToHex(const QString& value) {
    const QStringList parts = value.trimmed().split(QRegularExpression(R"([\s,]+)"), Qt::SkipEmptyParts);
    if (parts.size() < 3) return {};
    bool ok = false;
    const double r = parts[0].toDouble(&ok);
    if (!ok) return {};
    const double g = parts[1].toDouble(&ok);
    if (!ok) return {};
    const double b = parts[2].toDouble(&ok);
    if (!ok) return {};
    const auto clampByte = [](double v) -> int {
        return qBound(0, static_cast<int>(qRound(v * 255.0)), 255);
    };
    return QStringLiteral("#%1%2%3")
        .arg(clampByte(r), 2, 16, QLatin1Char('0'))
        .arg(clampByte(g), 2, 16, QLatin1Char('0'))
        .arg(clampByte(b), 2, 16, QLatin1Char('0'));
}

QString WallpaperProperties::hexToColor(const QString& hex) {
    const QColor c(hex);
    if (!c.isValid()) return {};
    return QStringLiteral("%1 %2 %3")
        .arg(c.redF(), 0, 'g', 6)
        .arg(c.greenF(), 0, 'g', 6)
        .arg(c.blueF(), 0, 'g', 6);
}

bool WallpaperProperties::loadProject(const QString& projectJsonPath) {
    m_defs.clear();
    QFile f(projectJsonPath);
    if (!f.open(QIODevice::ReadOnly)) {
        Logger::warn("properties", "cannot open project.json: " + projectJsonPath);
        return false;
    }
    const auto doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) return false;
    const QJsonObject general = doc.object().value("general").toObject();
    const QJsonObject props = general.value("properties").toObject();
    for (auto it = props.begin(); it != props.end(); ++it) {
        const QJsonObject o = it.value().toObject();
        if (o.isEmpty()) continue;
        WallpaperPropertyDef def;
        def.type = o.value("type").toString();
        const QString t = def.type.trimmed().toLower();
        // Editor-only layout/shortcut controls are not runtime user properties.
        if (t.isEmpty() || t == "group" || t == "text" || t == "scenetexture" || t == "usershortcut") continue;
        def.key = it.key();
        def.label = o.value("text").toString();
        def.condition = o.value("condition").toString();
        def.min = o.value("min").toDouble(0.0);
        def.max = o.value("max").toDouble(0.0);
        def.step = o.value("step").toDouble(0.0);
        def.value = valueForType(def.type, o.value("value"));
        const QJsonArray options = o.value("options").toArray();
        for (const auto& opt : options) {
            const QJsonObject oo = opt.toObject();
            def.options.push_back({valueAsString(oo.value("value")), valueAsString(oo.value("label"))});
        }
        m_defs.push_back(std::move(def));
    }
    Logger::info("properties", "loaded " + QString::number(m_defs.size()) + " property definition(s) from " + projectJsonPath);
    return true;
}

bool WallpaperProperties::evaluateCondition(const QString& condition, const QMap<QString, QString>& values) {
    const QString trimmed = condition.trimmed();
    if (trimmed.isEmpty()) return true;
    return ConditionParser(tokenizeCondition(trimmed), values).eval();
}

} // namespace lwe
