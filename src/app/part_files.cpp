#include "part_files.hpp"
#include "units.hpp"
#include <QCryptographicHash>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QGridLayout>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QUuid>
#include <array>
#include <chrono>
#include <set>

namespace {
constexpr auto kKeepAfter = std::chrono::minutes(2), kTryAgain = std::chrono::minutes(1);
constexpr int kLast = 10, kDays = 10, kRecent = 10;
const QString kStamp = QStringLiteral("yyyyMMdd-HHmmss");
const std::array kKinds{QString(), QStringLiteral("-changed"), QStringLiteral("-unknown")};

QString folder(const QString& name) { return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/" + name; }
QString lockOf(const QString& file) { return file + ".lock"; }
std::shared_ptr<QLockFile> take(const QString& file) {
    auto l = std::make_shared<QLockFile>(lockOf(file));
    l->setStaleLockTime(std::chrono::seconds(0)); // it is free only when the program that made it is gone
    return l->tryLock(0) ? l : nullptr;
}
QString fullName(const QString& part) { return QDir::cleanPath(QFileInfo(part).absoluteFilePath()); }
constexpr Qt::CaseSensitivity kNames =
#ifdef Q_OS_WIN
    Qt::CaseInsensitive;
#else
    Qt::CaseSensitive;
#endif
// One folder for each part, with a name that can be found again.
QString versionFolder(const QString& part) {
    const QString full = fullName(part), key = kNames == Qt::CaseInsensitive ? full.toLower() : full;
    return folder("versions") + "/" + QFileInfo(full).completeBaseName() + "-" + QString::fromLatin1(QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Sha1).toHex().left(10));
}
bool same(const QString& a, const QString& b) {
    QFile one(a), two(b);
    return one.size() == two.size() && one.open(QIODevice::ReadOnly) && two.open(QIODevice::ReadOnly) && one.readAll() == two.readAll();
}
} // namespace

// ---- What was not saved -------------------------------------------------------------
Recovery::Recovery(Document& doc, QObject* parent) : QObject(parent), doc_(doc), file_(folder("recovery") + "/" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".ncam") {
    timer.setSingleShot(true);
    timer.setInterval(kKeepAfter);
    connect(&timer, &QTimer::timeout, this, &Recovery::keep);
    connect(&doc_, &Document::changed, this, &Recovery::look);
}
Recovery::~Recovery() { if (lock_) QFile::remove(file_); }
void Recovery::look() {
    if (doc_.modified()) {
        dirty_ = true;
        if (!timer.isActive()) timer.start(kKeepAfter); // not started again by the next change, or steady work would never be kept
        return;
    }
    dirty_ = false;
    timer.stop();
    if (!doc_.canRedo() || keptOf_ != std::pair(doc_.opened, doc_.saves)) QFile::remove(file_);
}
void Recovery::notKept(const QString& why) {
    timer.start(kTryAgain);
    if (!std::exchange(told_, true)) emit failed(why);
}
void Recovery::keep() {
    timer.stop();
    if (!dirty_ || !doc_.modified()) return;
    QDir().mkpath(QFileInfo(file_).path());
    if (!lock_) {
        lock_ = std::make_unique<QLockFile>(lockOf(file_));
        lock_->setStaleLockTime(std::chrono::seconds(0));
        if (!lock_->tryLock(0)) { lock_.reset(); return notKept(tr("No access to %1").arg(QDir::toNativeSeparators(QFileInfo(file_).path()))); }
    }
    QSaveFile f(file_);
    if (!f.open(QIODevice::WriteOnly)) return notKept(f.errorString());
    f.write(doc_.contents(QJsonObject{{"recovery", QJsonObject{{"part", doc_.path}, {"at", QDateTime::currentDateTime().toString(Qt::ISODate)}, {"disk", QString::fromLatin1(doc_.onDisk().toHex())}}}}));
    if (!f.commit()) return notKept(f.errorString());
    dirty_ = told_ = false;
    keptOf_ = {doc_.opened, doc_.saves};
}
std::vector<Recovery::Left> Recovery::left() {
    std::vector<Left> out;
    for (const QFileInfo& i : QDir(folder("recovery")).entryInfoList({"*.ncam"}, QDir::Files)) {
        auto lock = take(i.filePath());
        if (!lock) continue; // it belongs to a NordCAM that is running
        QFile f(i.filePath());
        if (!f.open(QIODevice::ReadOnly)) continue;
        const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object(), about = root["recovery"].toObject();
        if (root["format"].toString() != "nordcam") continue;
        const QString part = about["part"].toString();
        out.push_back({i.filePath(), part, part.isEmpty() ? root["setup"].toObject()["name"].toString() : QFileInfo(part).fileName(), QDateTime::fromString(about["at"].toString(), Qt::ISODate), std::move(lock)});
    }
    std::ranges::sort(out, std::greater{}, &Left::at);
    return out;
}
QString Recovery::bring(const Left& l) {
    if (const QString e = doc_.restore(l.file, l.part); !e.isEmpty()) return e;
    keep(); // the old one goes only when there is a new one, in case it was this part that stopped the program
    if (QFile::exists(file_)) drop(l);
    return {};
}
void Recovery::drop(const Left& l) { QFile::remove(l.file); }

bool offerRecovery(QWidget* parent, Recovery& recovery) {
    for (const auto& l : Recovery::left()) {
        QString text = Recovery::tr("NordCAM was not closed the right way. %1 has changes from %2 that are not saved. Do you want them back?").arg(l.name.isEmpty() ? Recovery::tr("A new part") : l.name, whenText(l.at));
        if (const QFileInfo part(l.part); !l.part.isEmpty() && part.exists() && part.lastModified() > l.at) text += "\n\n" + Recovery::tr("The part was saved after that, at %1.").arg(whenText(part.lastModified()));
        QMessageBox box(QMessageBox::Question, "NordCAM", text, QMessageBox::NoButton, parent);
        auto* yes = box.addButton(Recovery::tr("Get them back"), QMessageBox::AcceptRole);
        auto* no = box.addButton(Recovery::tr("Throw them away"), QMessageBox::DestructiveRole);
        auto* later = box.addButton(Recovery::tr("Ask again next time"), QMessageBox::RejectRole);
        box.setDefaultButton(yes);
        box.setEscapeButton(later);
        box.exec();
        if (box.clickedButton() == no) Recovery::drop(l);
        if (box.clickedButton() != yes) continue;
        const QString e = recovery.bring(l);
        if (e.isEmpty()) return true;
        QMessageBox::warning(parent, "NordCAM", e);
    }
    return false;
}

// ---- Earlier versions ---------------------------------------------------------------
std::vector<bool> worthKeeping(const std::vector<QDateTime>& newestFirst) {
    std::vector<bool> keep(newestFirst.size());
    std::set<QDate> days;
    for (std::size_t i = 0; i < newestFirst.size(); ++i) {
        const bool lastThatDay = static_cast<int>(days.size()) < kDays && days.insert(newestFirst[i].date()).second;
        keep[i] = static_cast<int>(i) < kLast || lastThatDay;
    }
    return keep;
}
std::vector<PartVersion> versionsOf(const QString& part) {
    std::vector<PartVersion> out;
    if (part.isEmpty()) return out;
    for (const QFileInfo& i : QDir(versionFolder(part)).entryInfoList(QDir::Files))
        for (std::size_t k = 0; k < kKinds.size(); ++k) if (const QString name = i.completeBaseName(); name.mid(kStamp.size()) == kKinds[k])
            if (const auto t = QDateTime::fromString(name.first(std::min(name.size(), kStamp.size())), kStamp); t.isValid()) out.push_back({i.filePath(), part, t, static_cast<PartVersion::Kind>(k)});
    std::ranges::sort(out, std::greater{}, &PartVersion::saved);
    return out;
}
bool keepVersion(const QString& part, PartVersion::Kind kind) {
    const QFileInfo now(part);
    if (!now.exists()) return true;
    const auto before = versionsOf(part);
    if (!before.empty() && same(part, before.front().file)) return true; // it was saved again without a change
    // They are in the order they were kept, also when an old file has been put back or the clock has been set.
    QDateTime at = now.lastModified();
    if (!before.empty() && at < before.front().saved.addSecs(1)) at = before.front().saved.addSecs(1);
    const QString to = versionFolder(part), file = to + "/" + at.toString(kStamp) + kKinds[static_cast<std::size_t>(kind)] + (now.suffix().isEmpty() ? QString() : "." + now.suffix());
    if (!QDir().mkpath(to) || !QFile::copy(part, file)) return false;
    for (const auto which : {PartVersion::Ours, PartVersion::Changed, PartVersion::Unknown}) {
        auto all = versionsOf(part);
        std::erase_if(all, [which](const PartVersion& v) { return v.kind != which; });
        std::vector<QDateTime> times;
        for (const PartVersion& v : all) times.push_back(v.saved);
        const auto keep = worthKeeping(times);
        for (std::size_t i = 0; i < all.size(); ++i) if (!keep[i]) QFile::remove(all[i].file);
    }
    return true;
}

std::optional<PartVersion> chooseVersion(QWidget* parent, const QString& title, const QString& about, const std::vector<PartVersion>& all, QWidget* beside, const std::function<void(const QString&)>& show, const QString& yes) {
    QDialog d(parent);
    d.setWindowTitle(title);
    auto* list = new QListWidget;
    list->setObjectName("versions");
    list->setAccessibleName(Recovery::tr("Earlier versions"));
    for (const PartVersion& v : all) list->addItem(QLocale().toString(v.saved, "dd.MM.yyyy  HH:mm:ss") + (v.note.isEmpty() ? QString() : "\n" + v.note));
    list->setMinimumWidth(list->sizeHintForColumn(0) + 2 * list->frameWidth() + 24); // there is room for a scroll bar too
    QObject::connect(list, &QListWidget::currentRowChanged, &d, [&](int r) { if (r >= 0) show(all[static_cast<std::size_t>(r)].file); });
    auto* text = new QLabel(about);
    text->setWordWrap(true);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText(yes);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    QObject::connect(list, &QListWidget::itemDoubleClicked, &d, &QDialog::accept);
    auto* grid = new QGridLayout(&d);
    grid->addWidget(text, 0, 0, 1, 2);
    grid->addWidget(list, 1, 0);
    grid->addWidget(beside, 1, 1);
    grid->addWidget(buttons, 2, 0, 1, 2);
    grid->setColumnMinimumWidth(0, 200);
    grid->setRowStretch(1, 1);
    d.resize(d.sizeHint().expandedTo({560, 420}));
    list->setCurrentRow(0);
    if (all.empty() || d.exec() != QDialog::Accepted || list->currentRow() < 0) return {};
    return all[static_cast<std::size_t>(list->currentRow())];
}

// ---- The last parts -----------------------------------------------------------------
QStringList recentParts() { return QSettings().value("recentParts").toStringList(); }
void rememberPart(const QString& part) {
    const QString full = fullName(part);
    QStringList all = recentParts();
    all.removeIf([&](const QString& f) { return f.compare(full, kNames) == 0; });
    all.prepend(full);
    while (all.size() > kRecent) all.removeLast();
    QSettings().setValue("recentParts", all);
}
void forgetPart(const QString& part) {
    QStringList all = recentParts();
    all.removeIf([&](const QString& f) { return f.compare(part, kNames) == 0; });
    QSettings().setValue("recentParts", all);
}

bool samePath(const QString& a, const QString& b) { return !a.isEmpty() && !b.isEmpty() && fullName(a).compare(fullName(b), kNames) == 0; }
bool sameFile(const QString& a, const QString& b) { return samePath(a, b) || (QFileInfo::exists(a) && QFileInfo(a) == QFileInfo(b)); }

QString fileName(QString name) { return name.replace(QRegularExpression(R"([/\\:*?"<>|])"), "-"); }
QString whenText(const QDateTime& t) { return t.toString(t.date() == QDate::currentDate() ? "HH:mm" : "dd.MM.yyyy HH:mm"); }
