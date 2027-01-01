// Tools, and operations with their tools, kept as files in one folder so that they can be used again
// and shared with other computers.
#pragma once
#include "document.hpp"
#include "palette.hpp"

class QComboBox;
class QListWidget;
class QLineEdit;

// The same tool when it is there already; its number and place are not a part of what it is. Returns its index.
int adoptTool(State& s, const nc::Tool& t, bool newest = false); // `newest`: its cutting data come before those of the same tool there
// Only some operations, with the tools, shapes and models they use.
State operationsOnly(const State& s, const std::set<int>& tiles);
// Puts the operations of another part last, or their processes in the process list. Returns the tiles they got.
std::set<int> addOperations(State& s, const State& from, bool asProcesses);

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
private:
    struct Page { QWidget* widget; QComboBox* files; QLineEdit* search; QListWidget* list; QLabel* empty; };
    void build(Kind k);
    void fill(Kind k, const QString& choose = {});
    void showList(Kind k);
    void report(const QString& e) { if (!e.isEmpty()) emit problem(e); }
    [[nodiscard]] QString askName(const QString& title, const QString& now = {});
    void askAndSave(Kind k);
    void menu(Kind k, QPoint at);
    Document& doc_;
    class QTabWidget* tabs_;
    std::array<Page, 2> pages_{};
};
