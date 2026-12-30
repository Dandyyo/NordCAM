// The lists that float over the workspace: workgroups, coordinate systems,
// the body bag, the managers, and the solid palettes.
#pragma once
#include "dialogs.hpp"
#include "cad/solids.hpp"
#include "geometry_ui.hpp"

class QTableWidget;
class QTreeWidget;
class QTreeWidgetItem;

class GroupPanel : public Palette {
    Q_OBJECT
public:
    GroupPanel(Document& doc, GeometryUi* geometry, QWidget* owner);
    void refresh();
    void run(const QString& command);    // an entry of the right-click menu, by name
    [[nodiscard]] std::vector<int> selected() const;
    void makeCurrent(int number);
    static void quickMenu(Document& doc, class QMenu* menu); // for the arrow in the command bar
private:
    void menu(QPoint global);
    [[nodiscard]] std::vector<int> visibleGeometry() const;
    void applyTransform(const QString& what, const std::function<nc::Point(nc::Point)>& map);
    Document& doc_;
    GeometryUi* geometry_;
    QTreeWidget* list_;
    QStringList categories_;    // also empty ones
    bool filling_{false};
};

class CsPanel : public Palette {
    Q_OBJECT
public:
    CsPanel(Document& doc, Viewer* viewer, GeometryUi* geometry, QWidget* owner);
    void refresh();
    void run(const QString& command);    // a button of the coordinate system palette
    [[nodiscard]] Palette* tools() const { return tools_; }
private:
    void removeSelected();
    Document& doc_;
    Viewer* viewer_;
    GeometryUi* geometry_;
    QTreeWidget* list_;
    Palette* tools_;
    QStringList categories_;
    bool filling_{false};
};

class BodyBag : public Palette {
    Q_OBJECT
public:
    BodyBag(Document& doc, QWidget* owner);
    void refresh();
private:
    Document& doc_;
    class QListWidget* list_;
};

// A table over workgroups, tools, processes or operations.
class Manager : public Palette {
    Q_OBJECT
public:
    Manager(const QString& title, const QStringList& columns, QWidget* owner);
    std::function<std::vector<QStringList>()> rows;  // the first column is the tile or number
    void refresh();
signals:
    void opened(int number);
private:
    QTableWidget* table_;
};

class SolidsUi : public QObject {
    Q_OBJECT
public:
    SolidsUi(Document& doc, Viewer* viewer, GeometryUi* geometry, QWidget* owner);
    [[nodiscard]] Palette* palette() const { return main_; }
    void press(const QString& tool);
    // Changes the selected models, and what is made from them.
    void change(const QString& what, const std::function<nc::cad::Result<TopoDS_Shape>(const TopoDS_Shape&)>& f, bool seat = false); // `seat`: the result is seen from the spindle
    void move(const MoveValues& v);
    [[nodiscard]] std::vector<Uid> selectedBodies() const; // or the only visible one
signals:
    void problem(const QString& text);
private:
    struct Tool { QString name, label, balloon; std::function<void()> run; };
    void add(Palette* p, const std::vector<Tool>& tools, int columns);
    void report(const QString& e) { if (!e.isEmpty()) emit problem(e); }
    void insert(const QString& what, nc::cad::Result<TopoDS_Shape> r);
    void replaceWith(const QString& what, Uid uid, nc::cad::Result<std::vector<TopoDS_Shape>> r);
    [[nodiscard]] std::vector<nc::cad::Placed> placed() const; // selected shapes, or the current workgroup
    void combine(nc::cad::Boolean op);
    Document& doc_;
    Viewer* viewer_;
    GeometryUi* geometry_;
    Palette *main_, *create_, *advanced_, *sheets_;
    std::map<QString, std::function<void()>> tools_;
};
