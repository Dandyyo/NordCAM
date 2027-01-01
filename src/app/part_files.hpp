#pragma once
#include "document.hpp"
#include <QDateTime>
#include <QLockFile>
#include <QObject>
#include <QTimer>
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

// The files around a part: what was not saved when the program stopped, the ones from before the last save, and the last parts.

// Changes that are not saved are also kept in a file of their own, so a crash or a power cut takes only the last minutes.
// The part itself is not touched. The file is gone as soon as the part is saved, or closed without being saved. It stays
// when everything is undone, because the work can still be done again.
class Recovery : public QObject {
    Q_OBJECT
public:
    explicit Recovery(Document& doc, QObject* parent = nullptr);
    ~Recovery() override;
    void keep(); // now, when there is something to keep
    [[nodiscard]] QString file() const { return file_; }
    // What a NordCAM that stopped has left behind, the newest first. It is locked for as long as it is held here.
    struct Left { QString file, part, name; QDateTime at; std::shared_ptr<QLockFile> lock; };
    [[nodiscard]] static std::vector<Left> left();
    QString bring(const Left& l); // opens it; empty on success, else an error text
    static void drop(const Left& l);
    QTimer timer; // from the first change that is not kept
signals:
    void failed(const QString& why); // the first time it cannot be kept; it goes on trying

private:
    void look();
    void notKept(const QString& why);
    Document& doc_;
    QString file_;
    std::unique_ptr<QLockFile> lock_;
    bool dirty_{false}, told_{false};
    std::pair<int, int> keptOf_{-1, -1}; // the part that the file is about, and how many times one had been saved by then
};
// Asks what to do with what was left behind. True when it was opened.
bool offerRecovery(QWidget* parent, Recovery& recovery);

// The part as it was each time before it was saved. The same is done for the programs.
struct PartVersion {
    QString file, of; // where it is kept, and the file it was in
    QDateTime saved;
    enum Kind { Ours, Changed, Unknown } kind{Ours}; // a program: as NordCAM wrote it, changed after that, or from somewhere else
    QString note{};   // for the list
};
bool keepVersion(const QString& part, PartVersion::Kind kind = PartVersion::Ours); // before something else is written there; false when it could not be kept
std::vector<PartVersion> versionsOf(const QString& part); // the newest first
// Which of them to keep: the ten last, and the last one from each of the ten last days. Each kind is counted on its own.
std::vector<bool> worthKeeping(const std::vector<QDateTime>& newestFirst);

// Lets the user choose one of them. What it holds is shown beside the list.
std::optional<PartVersion> chooseVersion(QWidget* parent, const QString& title, const QString& about, const std::vector<PartVersion>& all, QWidget* beside, const std::function<void(const QString& file)>& show, const QString& yes);

bool samePath(const QString& a, const QString& b); // the disk is not asked
bool sameFile(const QString& a, const QString& b); // also by way of a link

QStringList recentParts();
void rememberPart(const QString& part);
void forgetPart(const QString& part);

QString fileName(QString name); // without what Windows does not take in one
QString whenText(const QDateTime& t); // "14:32", with the date when it is not from today
