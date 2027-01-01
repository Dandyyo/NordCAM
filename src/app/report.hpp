// The job report: what the one at the machine needs on paper, with the parts of it that are filled in by hand.
#pragma once
#include "document.hpp"
#include "palette.hpp"
#include <QImage>
#include <array>

class QTextBrowser;

struct ReportData {
    nc::Job job;                              // the one the results belong to
    std::vector<nc::OperationResult> results; // empty while the toolpaths are being calculated
    double minutes{0}, changing{0};           // everything, and the tool changes in it
    QImage picture;                           // may be empty
    QString file, program;                    // the file of the part, and the program that was made from it with the time
    std::array<QString, 2> zero;              // the zero point of each spindle as the post calls it, such as G54; may be empty
    bool older{false};                        // the part has been changed since then
};
[[nodiscard]] QString clockText(double minutes);
[[nodiscard]] QString partsText(const nc::ToolUse& use, double life); // how many parts an edge makes; empty when that is not known
// What a tool is, in the same words wherever there is a list of them.
[[nodiscard]] QString toolId(const nc::Tool& t);                                 // T12.01
[[nodiscard]] QString toolId(const nc::Tool& t, const std::vector<nc::Tool>& all); // T12 when no other tool there has that number
[[nodiscard]] QString toolMeasures(const nc::Tool& t);
[[nodiscard]] QString toolAbout(const nc::Tool& t, bool turns = true); // the kind, the measures, the head, the spindle direction, the holder and the comment; not the name. `turns`: what the machine can do
// The numbers of an operation that count for its process, with their units. Empty or 0 where it has none.
[[nodiscard]] QString speedOf(const nc::Operation& o, const QString& between = QStringLiteral("<br>"));
[[nodiscard]] QString feedOf(const nc::Operation& o);
[[nodiscard]] double depthOfCutIn(const nc::Operation& o);
[[nodiscard]] QString sideOf(const nc::Operation& o);                        // outside, inside or face
[[nodiscard]] QString operationAbout(const nc::Operation& o, const nc::Tool* t); // three lines: the side and the tool, the work, and the speed and the feed
// A complete page in HTML, simple enough for both a browser and the printer.
[[nodiscard]] QString reportHtml(const State& s, const ReportData& d);
QString saveReport(const QString& html, const QString& file); // *.pdf or *.html; an error text or nothing

class ReportPalette : public Palette {
    Q_OBJECT
public:
    ReportPalette(Document& doc, QWidget* owner);
    std::function<ReportData()> data;           // without the picture
    std::function<QImage()> photograph;         // the workspace on white; it is seen when it is taken, so not for every change
    std::function<QString(const QString& title, const QString& filter, const QString& name)> askFile;
    void refresh();             // what is typed belongs to the document, and the page follows everything
    void commit();              // what was typed
    void partChanged() { picture_ = {}; later_ = true; } // the picture waits until the new part is seen
    void partSeen() { later_ = false; refresh(); }
    [[nodiscard]] QString html() const { return html_; }
signals:
    void problem(const QString& text);
protected:
    void showEvent(QShowEvent* e) override;
    bool eventFilter(QObject* o, QEvent* e) override;
private:
    void rebuild(bool newPicture = false);
    Document& doc_;
    std::vector<std::pair<QString JobInfo::*, QWidget*>> fields_;
    QTextBrowser* page_;
    QString html_;
    QImage picture_;
    bool later_{false}; // the view is not of this part yet
    class QCheckBox* withPicture_;
};
