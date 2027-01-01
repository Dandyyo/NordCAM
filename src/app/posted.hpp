// What NordCAM has written in each program file. With it a change by hand is not written over unseen, and a program that is
// older than the part is found. It is kept beside the settings, so posting does not change the part.
#pragma once
#include <QByteArray>
#include <QDateTime>
#include <QString>
#include <optional>
#include <utility>
#include <vector>

struct Posted {
    QString file, part;      // with their folders; the part is empty when it had not been saved yet
    QDateTime at;
    QString date, version, name; // as they stand in the program; the name is the one of the file of the part
    bool excerpt{false};     // only some of the operations
    bool copy{false};        // in the folder of the machine
    QByteArray sum;          // of the whole file
    // Sums of what is written before the operations and after them, and for each operation with its number in the list. What
    // the post puts in from the three texts above, and the numbers that follow from the other operations, are not in them.
    QByteArray start, end;
    std::vector<std::pair<int, QByteArray>> operations;
    [[nodiscard]] bool saysTheSame(const Posted& o) const { return start == o.start && end == o.end && operations == o.operations; } // but for the date
    bool operator==(const Posted&) const = default;
};
QByteArray sumOfText(const std::string& text);
std::optional<Posted> postedTo(const QString& file); // also when the file has been moved to another folder, as long as nothing in it is changed
std::optional<Posted> lastProgramOf(const QString& part); // the last one with all the operations
void rememberPosted(const Posted& p);

enum class ProgramFile { None, Same, Changed, Unknown }; // as NordCAM wrote it, changed after that, or from somewhere else
ProgramFile programFile(const QString& file);

// What a program made now has in it that the one from before has not, and the other way round.
struct ProgramChanges {
    std::vector<int> changed, gone; // operations; a new one counts as changed
    bool rest{false};               // what stands before or after them
    bool numbers{false};            // nothing but the numbers of the operations
    bool broken{false};             // no program can be made now; `changed` has the operations that are the reason
    [[nodiscard]] bool any() const { return rest || numbers || broken || !changed.empty() || !gone.empty(); }
};
ProgramChanges changesSince(const Posted& then, const Posted& now);

QString rangesOf(const std::vector<int>& numbers);  // "3-5_8"
QString excerptName(const QString& file, const std::vector<int>& tiles); // AKSEL.EIA to AKSEL-OP3-5.EIA
