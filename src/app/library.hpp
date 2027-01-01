// Tools, and operations with their tools, kept as files in one folder so that they can be used again
// and shared with other computers.
#pragma once
#include "document.hpp"
#include "palette.hpp"
#include <array>

class QComboBox;
class QListWidget;
class QLineEdit;

// A tool that could not keep its T number, because another one has it here. It stands in the magazine with the one from before.
struct NewNumber { int from{0}, to{0}, suffix{1}; QString name, taken; }; // `taken`: the name of the tool that has the number
[[nodiscard]] QString numbersText(const std::vector<NewNumber>& changed);
// The same tool when it is there already; its number and place are not a part of what it is. Returns its index.
int adoptTool(State& s, const nc::Tool& t, bool newest = false, const std::set<int>& except = {}, std::vector<NewNumber>* changed = nullptr); // `newest`: its cutting data come before those of the same tool there
// The tools of a set that is brought along. Two that are alike, such as one for roughing and one that is kept for finishing, stay two.
class ToolsAlong {
public:
    ToolsAlong(State& to, const std::vector<nc::Tool>& from);
    int operator()(int id); // from the index in the set to the index in the part
    std::vector<NewNumber> changed;
private:
    State& to_;
    const std::vector<nc::Tool>& from_;
    std::map<int, int> known_;
    std::set<int> taken_;
};
// Only some operations, with the tools, shapes and models they use.
State operationsOnly(const State& s, const std::set<int>& tiles);
// Puts the operations of another part last, or their processes in the process list. Returns the tiles they got.
std::set<int> addOperations(State& s, const State& from, bool asProcesses, std::vector<NewNumber>* changed = nullptr); // empty when there is no room for all the processes: the state is then not to be used

// A list with a second, dim line under the text of each item, and a mark at the end when kDone is set.
enum ItemRole { kSecondLine = Qt::UserRole + 1, kDone };
void twoLines(QListWidget* list);

class Library : public Palette {
    Q_OBJECT
public:
    enum Kind { Tools, Operations };
    Library(Document& doc, QWidget* owner);
    std::function<std::set<int>(Kind)> chosen;          // the tiles that are selected in the window
    std::function<void()> before;                       // called before anything is read from the document
    void show(Kind k);
    [[nodiscard]] static QString folder();
    [[nodiscard]] static QString file(Kind k, const QString& name);
    [[nodiscard]] static QStringList names(Kind k);
    // An error text or nothing. Tools are added to a list that is there; operations replace it only when told to.
    QString saveTools(const QString& name, const std::set<int>& tiles);
    QString saveOperations(const QString& name, const std::set<int>& tiles, bool replace = false);
    QString takeTools(const QString& name, const std::vector<int>& rows);   // no rows = all
    QString takeOperations(const QString& name, bool asProcesses);
signals:
    void problem(const QString& text);
    void added(int kind, const std::set<int>& tiles);
    void numbered(const std::vector<NewNumber>& changed); // after it
private:
    struct Page { QWidget* widget; QComboBox* files; QLineEdit* search; QListWidget* list; QLabel* empty; };
    void build(Kind k);
    void fill(Kind k, const QString& choose = {});
    void showList(Kind k);
    void report(const QString& e) { if (!e.isEmpty()) emit problem(e); }
    [[nodiscard]] QString askName(const QString& title, const QString& now = {});
    void askAndSave(Kind k);
    void menu(Kind k, QPoint at);
    void markHere();     // the tools in the file that the part has already
    Document& doc_;
    class QTabWidget* tabs_;
    std::vector<nc::Tool> shown_; // the tools in the file that is chosen
    std::array<Page, 2> pages_{};
};
