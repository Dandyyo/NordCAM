// Picking on models: the bar over the workspace, the list of what a model has, and the words for all of it.
#pragma once
#include "palette.hpp"
#include "viewer.hpp"
#include <QLabel>
#include <QMenu>
#include <QToolBar>
#include <QTreeWidget>

// What something is, with its measures: "Hole ⌀10, 20 deep". `second`: it is seen from the second spindle.
QString pickName(const nc::cad::What& w, const State& s, bool second);
QString pickName(const Target& t, const State& s, const Viewer& v);
QString pickPlace(const nc::cad::What& w, const State& s, bool second); // where it is, to tell alike ones apart
QString groupName(const nc::cad::Group& g);
QString selectionText(const Viewer::Selection& sel, const State& s, const Viewer& v);

// Always over the workspace: what a click takes, and what is selected.
class PickBar : public QWidget {
    Q_OBJECT
public:
    PickBar(Viewer* viewer, QWidget* parent = nullptr);
    void setText(const QString& t);
    [[nodiscard]] QString text() const { return text_->text(); }
    [[nodiscard]] QAction* action(PickMode m) const { return modes_.at(m); }
    [[nodiscard]] QAction* adding() const { return adding_; }
signals:
    void listWanted();
private:
    std::map<PickMode, QAction*> modes_;
    QAction* adding_;
    QLabel* text_;
    QToolButton* none_;
};

// Holes, flat faces, diameters and radii of the models, sorted. A click in the list selects them in the workspace.
class PartList : public Palette {
    Q_OBJECT
public:
    PartList(Document& doc, Viewer* viewer, QWidget* owner);
    [[nodiscard]] QTreeWidget* tree() const { return tree_; }
    void refresh();                     // when the models have changed
protected:
    bool eventFilter(QObject* o, QEvent* e) override;
private:
    Document& doc_;
    Viewer* viewer_;
    QTreeWidget* tree_;
    std::vector<TopoDS_Shape> shown_;
    std::vector<std::vector<Target>> rows_; // what each line in the list stands for
    bool choosing_{false};
    [[nodiscard]] std::vector<Target> of(const QTreeWidgetItem* i) const;
};

// The part of the menu in the workspace that is about picking: what is under the mouse, and what belongs together with the selection.
void addPickMenus(QMenu& m, Viewer* viewer, const State& s);
