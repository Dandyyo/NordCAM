#include "posted.hpp"
#include "part_files.hpp"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <algorithm>

namespace {
constexpr qsizetype kMost = 600; // programs that are remembered
constexpr int kOfOne = 25;        // and of them in the same file, with the earlier ones that can be put back
constexpr Qt::CaseSensitivity kNames =
#ifdef Q_OS_WIN
    Qt::CaseInsensitive;
#else
    Qt::CaseSensitive;
#endif
QString place() { return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/posted.json"; }
QString fullName(const QString& f) { return f.isEmpty() ? QString() : QDir::cleanPath(QFileInfo(f).absoluteFilePath()); }
bool sameName(const QString& a, const QString& b) { return a.compare(b, kNames) == 0; }
QByteArray sumOf(const QByteArray& all) { return QCryptographicHash::hash(all, QCryptographicHash::Sha1); }
QString text(const QByteArray& sum) { return QString::fromLatin1(sum.toHex()); }
QByteArray sum(const QJsonValue& v) { return QByteArray::fromHex(v.toString().toLatin1()); }

// It is asked for often. Another NordCAM can have written it since. False when the file is there, but cannot be read now.
bool known(QJsonArray& list) {
    static std::pair<QDateTime, qint64> seen;
    static QJsonArray last;
    const QFileInfo i(place());
    bool good = true;
    if (!i.exists()) last = {};
    else if (const std::pair now(i.lastModified(), i.size()); now != seen) {
        QFile f(place());
        good = f.open(QIODevice::ReadOnly);
        if (good) { last = QJsonDocument::fromJson(f.readAll()).object()["programs"].toArray(); seen = now; }
    }
    list = last;
    return good;
}
QJsonArray all() { QJsonArray list; known(list); return list; }
QByteArray sumOfFile(const QString& file) { QFile f(file); return f.open(QIODevice::ReadOnly) ? sumOf(f.readAll()) : QByteArray(); }
Posted read(const QJsonObject& o) {
    Posted p{o["file"].toString(), o["part"].toString(), QDateTime::fromString(o["at"].toString(), Qt::ISODate), o["date"].toString(), o["version"].toString(), o["name"].toString(), o["excerpt"].toBool(), o["copy"].toBool(),
             sum(o["sum"]), sum(o["start"]), sum(o["end"]), {}};
    for (const auto v : o["operations"].toArray()) p.operations.emplace_back(v.toObject()["tile"].toInt(), sum(v.toObject()["sum"]));
    return p;
}
} // namespace

QByteArray sumOfText(const std::string& t) { return sumOf(QByteArray::fromRawData(t.data(), static_cast<qsizetype>(t.size()))); }
std::optional<Posted> postedTo(const QString& file) {
    // An earlier program that was put back is still known. So is one in another folder, when it has the same name.
    const QString full = fullName(file), name = QFileInfo(full).fileName();
    std::optional<QByteArray> now;
    std::optional<QJsonObject> last, elsewhere;
    for (const auto v : all()) {
        const QJsonObject o = v.toObject();
        const QString other = o["file"].toString();
        const bool here = sameName(other, full);
        if (!here && !sameName(QFileInfo(other).fileName(), name)) continue;
        if (!now) now = sumOfFile(full);
        const bool same = sum(o["sum"]) == *now;
        if (here && same) return read(o);
        if (here && !last) last = o;
        if (!here && same && !elsewhere) elsewhere = o;
    }
    if (last) return read(*last);
    return elsewhere ? std::optional(read(*elsewhere)) : std::nullopt;
}
std::optional<Posted> lastProgramOf(const QString& part) {
    if (part.isEmpty()) return {};
    for (const auto v : all()) if (const QJsonObject o = v.toObject(); !o["excerpt"].toBool() && !o["copy"].toBool() && sameName(o["part"].toString(), fullName(part))) return read(o); // the last one is first
    return {};
}
void rememberPosted(const Posted& p) {
    QJsonArray operations, list;
    for (const auto& [tile, s] : p.operations) operations.append(QJsonObject{{"tile", tile}, {"sum", text(s)}});
    list.append(QJsonObject{{"file", fullName(p.file)}, {"part", fullName(p.part)}, {"at", p.at.toString(Qt::ISODate)}, {"date", p.date}, {"version", p.version}, {"name", p.name}, {"excerpt", p.excerpt}, {"copy", p.copy},
                            {"sum", text(p.sum)}, {"start", text(p.start)}, {"end", text(p.end)}, {"operations", operations}});
    QJsonArray before;
    if (!known(before)) return; // or all of them would be lost
    for (int n = 1; const auto v : before) {
        const QJsonObject o = v.toObject();
        const bool here = sameName(o["file"].toString(), fullName(p.file));
        if (list.size() < kMost && !(here && (sum(o["sum"]) == p.sum || ++n > kOfOne))) list.append(v);
    }
    QDir().mkpath(QFileInfo(place()).path());
    QSaveFile f(place());
    if (!f.open(QIODevice::WriteOnly)) return; // then the next one asks before it writes over the program
    f.write(QJsonDocument(QJsonObject{{"programs", list}}).toJson(QJsonDocument::Compact));
    f.commit();
}

ProgramFile programFile(const QString& file) {
    if (!QFileInfo::exists(file)) return ProgramFile::None;
    const auto p = postedTo(file);
    if (!p) return ProgramFile::Unknown;
    return sumOfFile(file) == p->sum ? ProgramFile::Same : ProgramFile::Changed;
}

// Operations are found again by what they do. One that has got another number, or stands where a deleted one was, is the same.
ProgramChanges changesSince(const Posted& then, const Posted& now) {
    ProgramChanges c;
    if (then.sum == now.sum) return c;
    const auto &a = then.operations, &b = now.operations;
    std::vector<std::vector<int>> most(a.size() + 1, std::vector<int>(b.size() + 1)); // how many of the rest are the same, in the same order
    for (std::size_t i = a.size(); i-- > 0;) for (std::size_t k = b.size(); k-- > 0;) most[i][k] = a[i].second == b[k].second ? most[i + 1][k + 1] + 1 : std::max(most[i + 1][k], most[i][k + 1]);
    std::vector<std::pair<int, QByteArray>> before, after;
    std::size_t i = 0, k = 0;
    while (i < a.size() && k < b.size()) {
        if (a[i].second == b[k].second) { ++i; ++k; }
        else if (most[i + 1][k] >= most[i][k + 1]) before.push_back(a[i++]);
        else after.push_back(b[k++]);
    }
    before.insert(before.end(), a.begin() + static_cast<std::ptrdiff_t>(i), a.end());
    after.insert(after.end(), b.begin() + static_cast<std::ptrdiff_t>(k), b.end());
    for (const auto& [tile, s] : after) c.changed.push_back(tile);
    for (const auto& o : before) if (std::ranges::none_of(after, [&](const auto& n) { return n.first == o.first || n.second == o.second; })) c.gone.push_back(o.first);
    c.rest = then.start != now.start || then.end != now.end;
    c.numbers = !c.any();
    return c;
}

QString rangesOf(const std::vector<int>& numbers) {
    std::vector<int> n = numbers;
    std::ranges::sort(n);
    QStringList parts;
    for (std::size_t i = 0; i < n.size();) {
        std::size_t k = i;
        while (k + 1 < n.size() && n[k + 1] <= n[k] + 1) ++k;
        parts << QString::number(n[i]) + (n[k] > n[i] ? "-" + QString::number(n[k]) : QString());
        i = k + 1;
    }
    return parts.join("_");
}
QString excerptName(const QString& file, const std::vector<int>& tiles) {
    if (tiles.empty()) return file;
    QString which = rangesOf(tiles);
    if (which.size() > 20) { // the control has little room for names, and two selections are not to get the same one
        const QByteArray mark = sumOf(which.toLatin1()).toHex().left(3).toUpper();
        which = QString::number(std::ranges::min(tiles)) + "-" + QString::number(std::ranges::max(tiles)) + "x" + QString::number(tiles.size()) + QString::fromLatin1(mark);
    }
    const QFileInfo i(file);
    const QString ending = i.suffix(), base = ending.isEmpty() ? i.fileName() : i.completeBaseName();
    return (i.path() == "." && !file.startsWith("./") ? QString() : i.path() + "/") + base + "-OP" + which + (ending.isEmpty() ? QString() : "." + ending);
}
