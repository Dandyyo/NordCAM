// Main window: command bar, workspace, palettes and tiles in the GibbsCAM manner.
#pragma once
#include "dialogs.hpp"
#include "viewer.hpp"
#include <QFutureWatcher>
#include <QMainWindow>
#include <QTimer>

class QLabel;
class QLineEdit;
class QListWidget;
class QSlider;
class QTreeWidget;
class QTreeWidgetItem;

enum class Draw { None, Point, Line, Arc, Circle, Rectangle };
enum class Take { Section, Spun, Picked };

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(Document& doc);
    ~MainWindow() override;

    // Everything below works without a dialog, so tests can drive it.
    void openPath(const QString& file);   // project, model
    bool importModel(const QString& file);
    bool exportModel(const QString& file);
    bool usePart();
    bool useStock();
    void takeGeometry(Take how);
    void newGroup(const QString& name);
    void moveSelection(const MoveValues& v);
    bool stockToModel();
    void waitForPaths();
    void setPlayback(int position);
    [[nodiscard]] int playbackLength() const;
    bool post(const QString& file);
    [[nodiscard]] const std::vector<nc::OperationResult>& results() const { return results_; }
    [[nodiscard]] Viewer* viewer() const { return viewer_; }
    // Selects models or a workgroup in the parts tree.
    void selectBody(Uid uid);
    void selectGroup(int index);

signals:
    void languageChanged();

protected:
    void closeEvent(QCloseEvent*) override;

private:
    void buildMenus();
    void buildDocks();
    void refresh();
    void refreshTree();
    void refreshTiles();
    void recalculate();
    void showResults();
    void showPlayback();
    bool confirmDiscard();
    void error(const QString& text);
    void error(const std::string& text) { error(coreText(text)); }
    bool save(bool as);
    void startDraw(Draw d);
    void drawPoint(nc::Point p);
    void typedPoint();
    void addSegments(const QString& what, const std::vector<nc::Segment>& s);
    void corner(int kind);
    void solidFromGeometry(bool revolve);
    void combine(nc::cad::Boolean op);
    void edges(bool fillet);
    void changeBody(const QString& what, const std::function<nc::cad::Result<TopoDS_Shape>(const TopoDS_Shape&)>& f);
    void deleteSelected();
    void newPlane(int how);
    void addOperation(nc::Process p);
    void editOperationAt(int row);
    void moveOperation(int by);
    std::optional<nc::Box> limitsFromSelection(nc::Side side) const;
    [[nodiscard]] std::vector<Uid> selectedBodies() const;
    [[nodiscard]] std::vector<int> selectedGeometry() const; // or the whole active workgroup
    [[nodiscard]] bool lathePlane() const;
    [[nodiscard]] QString postDir() const;
    [[nodiscard]] std::pair<std::size_t, std::size_t> locate(int position) const; // operation, move
    [[nodiscard]] QString askFile(bool save, const QString& title, const QString& filter, const QString& name = {});
    void withStateError(const QString& what, State next, const std::string& error);

    Document& doc_;
    Viewer* viewer_;
    QTreeWidget* tree_{};
    QListWidget *tools_{}, *ops_{};
    QSlider* slider_{};
    QLabel *cursor_{}, *info_{}, *hint_{};
    QLineEdit* typed_{};
    QAction *undo_{}, *redo_{}, *play_{}, *section_{}, *paths_{};
    QTimer timer_;
    Draw draw_{Draw::None};
    std::vector<nc::Point> clicked_;
    QFutureWatcher<std::vector<nc::OperationResult>> watcher_;
    std::vector<nc::OperationResult> results_;
    nc::Job job_;                       // what results_ belongs to
    bool again_{false};
    nc::Region shownStock_;
    bool shownSub_{false};
    bool filling_{false};
};
