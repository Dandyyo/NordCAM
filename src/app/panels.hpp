// The lists that float over the workspace: workgroups, coordinate systems,
// the body bag, the managers, and the solid palettes.
#pragma once
#include "dialogs.hpp"
#include "cad/solids.hpp"
#include "geometry_ui.hpp"
#include <QTreeWidget>

class QTableWidget;
// A list with headings that rows can be dragged to. Only the document moves them; the list is made again.
class CategoryTree : public QTreeWidget {
public:
    CategoryTree();
    std::function<void(const std::vector<int>& rows, const QString& category)> dropped; // an empty category is none
    void startAgain();
protected:
    void dragEnterEvent(QDragEnterEvent*) override;
    void dragMoveEvent(QDragMoveEvent*) override;
    void dragLeaveEvent(QDragLeaveEvent*) override;
    void dropEvent(QDropEvent*) override;
private:
    void mark(QTreeWidgetItem* i);
    [[nodiscard]] QTreeWidgetItem* headingAt(QPoint p) const;
    QTreeWidgetItem* marked_{nullptr};
};

class GroupPanel : public Palette {
    Q_OBJECT
public:
    GroupPanel(Document& doc, GeometryUi* geometry, QWidget* owner);
    void refresh();
    void run(const QString& command);    // an entry of the right-click menu, by name
    [[nodiscard]] std::vector<int> selected() const;
    void makeCurrent(int number);
    void toggleEye(int number);          // shown also when another one is the current one
    void renameCategory(const QString& name);
    void removeCategory(const QString& name); // what is in it stays
    void chooseCategory(const std::optional<QString>& name) { category_ = name; refresh(); } // new ones are made in it
    static void quickMenu(Document& doc, class QMenu* menu); // for the arrow in the command bar
private:
    void menu(QPoint global);
    [[nodiscard]] std::vector<int> visibleGeometry() const;
    void applyTransform(const QString& what, const std::function<nc::Point(nc::Point)>& map);
    Document& doc_;
    GeometryUi* geometry_;
    CategoryTree* list_;
    std::optional<QString> category_;    // the heading that is chosen
};

class CsPanel : public Palette {
    Q_OBJECT
public:
    CsPanel(Document& doc, Viewer* viewer, GeometryUi* geometry, QWidget* owner);
    void refresh();
    void run(const QString& command);    // a button of the coordinate system palette
    [[nodiscard]] Palette* tools() const { return tools_; }
    void renameCategory(const QString& name);
    void removeCategory(const QString& name);
    void chooseCategory(const std::optional<QString>& name) { category_ = name; refresh(); }
    static void quickMenu(Document& doc, class QMenu* menu); // for the arrow in the command bar
    [[nodiscard]] static QString nameOf(const State& s, int plane);
private:
    void removeSelected();
    Document& doc_;
    Viewer* viewer_;
    GeometryUi* geometry_;
    CategoryTree* list_;
    Palette* tools_;
    std::optional<QString> category_;
};

// The models that are put away, with a picture of each.
class BodyBag : public Palette {
    Q_OBJECT
public:
    BodyBag(Document& doc, QWidget* owner);
    void refresh();
    [[nodiscard]] class QListWidget* list() const { return list_; }
signals:
    void propertiesWanted(int uid);
private:
    void rename(int uid, const QString& name);
    Document& doc_;
    QListWidget* list_;
    QLabel* empty_;
    bool filling_{false};
};
// Name, colour, material and measures of one model. What is typed is kept at once.
class ModelProperties : public Palette {
    Q_OBJECT
public:
    ModelProperties(Document& doc, QWidget* owner);
    void show(int uid);
    void refresh();
    [[nodiscard]] int uid() const { return uid_; }
private:
    void change(const std::function<void(Body&)>& f);
    Document& doc_;
    int uid_{0};
    QLabel *picture_, *facts_;
    class QLineEdit *name_, *comment_;
    class QComboBox* material_;
    class QPushButton* colour_;
    TopoDS_Shape measured_;     // the measures below belong to this one
    nc::cad::Physical physical_;
    nc::cad::Extents box_;
    double turned_{0};
};
// A picture of a model, seen from a corner. The last ones are remembered.
QPixmap modelPicture(const TopoDS_Shape& s, const QColor& colour, QSize size, double ratio);
QColor modelColour(const Body& b);

// A table over workgroups, tools, processes or operations.
class Manager : public Palette {
    Q_OBJECT
public:
    Manager(const QString& title, const QStringList& columns, QWidget* owner);
    std::function<std::vector<QStringList>()> rows;  // the first column is the tile or number; "0.25 mm/rev\t0.25" is sorted by what comes after the tab
    std::function<QString()> summary;                // a line under the table
    void refresh();
signals:
    void opened(int number);
private:
    QTableWidget* table_;
    QLabel* below_;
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
    void add(Palette* p, const std::vector<Tool>& tools, const std::vector<std::pair<QString, int>>& groups); // the heading and how many are under it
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
