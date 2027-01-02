// Main window: command bar, tile columns, floating palettes and the way of
// working with processes and operations (Do It and Redo).
#pragma once
#include "library.hpp"
#include "core/post.hpp"
#include "dialogs.hpp"
#include "geometry_ui.hpp"
#include "panels.hpp"
#include "part_files.hpp"
#include "pick_ui.hpp"
#include "report.hpp"
#include "viewer.hpp"
#include "playback.hpp"
#include "posted.hpp"
#include "progress_ui.hpp"
#include <QDateTime>
#include <QElapsedTimer>
#include <QFutureWatcher>
#include <QMainWindow>
#include <QPointer>
#include <QTimer>

class QCheckBox;
class QComboBox;
class QMenu;
class QDoubleSpinBox;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSlider;
class QSplitter;
class QToolBar;

// A palette with a form that is saved by itself when it is left.
template <class T> struct Open {
    Palette* palette{nullptr};
    Sheet<T> sheet;
    T shown{};                  // the value the form was filled with
    int tile{0};
};

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(Document& doc);
    ~MainWindow() override;

    // Everything below works without a dialog, so tests can drive it.
    void openPath(const QString& file);   // part or model
    void openVersion(const QString& version); // an earlier version of the part that is open
    void earlierVersions();                // asks which one to open
    bool write(const QString& file);       // the part, with what is in the file now kept as an earlier version
    void saveCopy();                       // beside the part that is open
    [[nodiscard]] static QString defaultsFile(); // what new parts start with
    bool importModel(const QString& file);
    bool exportModel(const QString& file);
    bool usePart();                       // the selected model, or the current workgroup
    bool useStock();
    void takeGeometry(Take how) { geometry_->take(how); }
    void newGroup(const QString& name);
    void moveSelection(const MoveValues& v) { solids_->move(v); }
    bool stockToModel();
    void waitForCalculation(); // of the operation that was worked on; the others can be outdated
    void waitForPaths();       // calculates what is outdated too, so that everything is right
    void calculateAgain() { recalculate(Calculate::All); }
    void calculateOutdated() { recalculate(Calculate::Outdated); }
    [[nodiscard]] std::vector<int> outdated() const; // the operations that are; none while it calculates
    void setPlayback(int position);
    struct ProblemPlace { std::size_t operation{0}; double move{0}; auto operator<=>(const ProblemPlace&) const = default; }; // it can be inside a move
    void showProblem(ProblemPlace p);
    [[nodiscard]] std::vector<ProblemPlace> problemPlaces() const;
    void simulateOnly(int tile);          // one operation, on the part as it is when it starts; 0 = all of them
    void simulateTo(int tile);            // to where the operation starts
    void stopBefore(const std::set<int>& tiles, bool on); // optional stops of the simulation
    void activate(const std::set<int>& tiles, bool on); // an operation that is off stays in the list, and is not calculated, simulated or posted
    void activateSelected();              // the other way than now; one that is on turns all of them off
    [[nodiscard]] int playbackLength() const;
    [[nodiscard]] const nc::Region& shownStock() const { return shownStock_; }
    [[nodiscard]] bool pictureIsShown() const { return !cutting_; } // the simulation has no picture on its way
    bool post(const QString& file, bool selectedOnly = false); // false when the program is not written everywhere it should be
    void earlierPrograms();                // asks which one to put back
    bool putBack(const QString& file, const QString& earlier);
    [[nodiscard]] std::optional<ProgramChanges> changesSincePosting() const { return stale_ || !checked_ ? std::nullopt : std::optional(checked_->changes); }
    [[nodiscard]] const std::vector<nc::OperationResult>& results() const { return results_; }
    [[nodiscard]] Viewer* viewer() const { return viewer_; }
    void selectBody(Uid uid) { viewer_->selectBodies({uid}); }
    void selectGroup(int number);         // makes it current and selects all its geometry

    void placeTool(int toolTile, int processTile);              // drop a tool on the process list
    void placeProcess(nc::Process p, int processTile, int toolTile = 0); // drop a machining function on it; without a tool it finds one
    void newProcess(int processTile);     // step by step: the function, the tool, and then its dialog
    void makeRoom(int processTile, int count); // moves processes down, for a drop between two tiles
    void placeMarker(bool end, nc::Point at);  // start or end marker, on the shape that has them
    QString moveMarker(bool end, double number); // past (+) or inside (-) the end of its line or arc; an error text or nothing
    [[nodiscard]] bool markerAtEnd(bool end) const; // where the start or the end of the cut is, for the two above
    void resetMarkers();                       // to where they were before they were moved
    [[nodiscard]] std::optional<nc::Markers> markers() const { return shown_ ? std::optional(marked_[shownSlot_]->at) : std::nullopt; }
    void moveWay(bool out, int index, nc::Point from, nc::Point to); // a point of a way in or out was dragged
    void showWays();
    [[nodiscard]] std::array<std::vector<nc::Point>, 2> waysNow() const;
    void turnDirection();                 // the cut runs the other way along the shape
    void chooseOffset(Offset o);          // the side of the shape the tool runs on, or the shape itself
    // Process groups: lists of processes with their tools, kept as files in one folder.
    [[nodiscard]] static QString groupFolder();
    [[nodiscard]] static QStringList processGroups();
    QString saveGroup(const QString& name, bool replace = false);
    QString insertGroup(const QString& name, int processTile);
    bool doIt(bool redo = false);
    void keepLayout() const;             // where the window and the palettes are, for the next time
    void palettesBack();                 // the palettes and the lists, to how they were at first
    void clearProcesses();
    void openOperation(int tile);         // the operation and its companions, back as processes
    void restAfter(int tile);             // a process for what it leaves, with a smaller tool
    void openTool(int tile);
    void keepNumbers();
    void startLike(int tile);
    void openProcess(int tile);
    void openSetup();
    void openMachine();
    void newMachine();                                   // from a template or another machine                   // the machine definition (MDD)
    void commitForms(bool give = true); // `give`: a process without a tool gets the one that its form shows
    [[nodiscard]] nc::Region stockFor(int spindle) const;    // what a spindle takes hold of, seen from it
    nc::cad::Result<double> transferAt(nc::Side giver);      // suggested W for a transfer
    void setLevel(int level);
    [[nodiscard]] GeometryUi* geometry() const { return geometry_; }
    [[nodiscard]] PickBar* pickBar() const { return picks_; }
    [[nodiscard]] PartList* partList() const { return partList_; }
    [[nodiscard]] GroupPanel* groups() const { return groups_; }
    [[nodiscard]] CsPanel* systems() const { return systems_; }
    [[nodiscard]] BodyBag* bag() const { return bag_; }
    [[nodiscard]] ModelProperties* modelProperties() const { return model_; }
    [[nodiscard]] Library* library() const { return library_; }
    [[nodiscard]] class HoleRecipeUi* recipe() const { return recipe_; }
    [[nodiscard]] ReportPalette* report() const { return report_; }
    [[nodiscard]] QString totalText() const { return total_->text(); }
    [[nodiscard]] SolidsUi* solids() const { return solids_; }
    [[nodiscard]] TileList* toolList() const { return tools_; }
    [[nodiscard]] TileList* processList() const { return processes_; }
    [[nodiscard]] TileList* operationList() const { return operations_; }
    [[nodiscard]] Palette* toolPalette() const { return tool_.palette; }
    [[nodiscard]] Palette* processPalette() const { return process_.palette; }
    [[nodiscard]] Palette* setupPalette() const { return setup_.palette; }
    [[nodiscard]] Palette* machinePalette() const { return machineForm_.palette; }
    [[nodiscard]] const nc::Machine& machine() const { return machine_; }
    [[nodiscard]] Palette* postPalette() const { return post_; }
    [[nodiscard]] Palette* camPalette() const { return cam_; }
    [[nodiscard]] Palette* newPalette() const { return new_; }
    [[nodiscard]] double played() const { return played_; }
    [[nodiscard]] Palette* simPalette() const { return sim_; }

signals:
    void appearanceChanged(); // another language or other colours: the window must be built again

protected:
    void closeEvent(QCloseEvent*) override;
    void changeEvent(QEvent*) override;
    void moveEvent(QMoveEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void showEvent(QShowEvent*) override;
    bool eventFilter(QObject* o, QEvent* e) override;

private:
    void buildMenus();
    void fitBar();                      // all its buttons, also in a narrow window
    // The number field that a click on the model with Alt held down fills in.
    [[nodiscard]] QDoubleSpinBox* fieldToFill() const;
    [[nodiscard]] std::optional<double> valueFor(const QDoubleSpinBox* field, const nc::cad::Reading& r, bool second) const;
    void fillField(const nc::cad::Reading& r, bool second);
    QPointer<QDoubleSpinBox> field_;
    [[nodiscard]] QString viewerHelp() const;
    void buildColumns();
    void buildPalettes();
    void buildCam();
    void buildSim();
    void buildPost();
    void fillPost();
    void refresh();
    void refreshTiles();
    void showPostNotes();
    void showNoted(const QString& link);  // the operations that a note is about
    void lookFromCorner();
    void refreshForms();
    enum class Calculate { Changed, Outdated, All }; // only what was worked on, also what depends on it, or everything from the start
    void recalculate(Calculate what = Calculate::Changed);
    static QString outdatedText();
    [[nodiscard]] QByteArray madeBy() const;  // what the results depend on besides the part
    [[nodiscard]] Underway underway() const;    // what the progress window tells about
    void beside(const QString& title, const QString& what, const std::function<void()>& work); // on another thread, and comes back when it is done
    void readModels(const std::vector<Uid>& turning, const std::vector<std::pair<Uid, nc::Side>>& milling = {});
    void showResults();
    struct Times { double cutting{0}, rapid{0}, changing{0}; int changes{0}; [[nodiscard]] double all() const { return cutting + rapid + changing; } }; // minutes
    // Nothing while the toolpaths are being calculated. With a number it is until that operation begins, with its tool change.
    [[nodiscard]] std::optional<Times> times(std::optional<std::size_t> until = {}) const;
    void showPlayback();                 // the picture is there when it returns
    void playOn();                       // it comes when it is made, and the window goes on meanwhile
    void settlePlayback();               // waits for the picture that is on its way, and leaves it
    void showPicture(std::size_t i, double n, PlayPicture picture);
    [[nodiscard]] static QString reachText(const nc::Tool& tool, double least); // empty when it cannot be much shorter
    QHBoxLayout* numbersRow();
    void showNumbers(std::size_t i, double n);
    void step(int by);                    // one move, without waiting for the picture
    void toOperation(bool next);
    bool simKey(const QWidget* at, const QKeyEvent* k); // true when the simulation has used it
    void showRange();                     // the operations that can be chosen, and how far the slider goes
    void fillStops();
    [[nodiscard]] int startOf(std::size_t operation) const; // moves
    [[nodiscard]] QString operationTitle(std::size_t operation) const;
    [[nodiscard]] bool stopsBefore(std::size_t operation) const;
    void showSetting();
    [[nodiscard]] nc::Region arrived() const;
    [[nodiscard]] std::size_t steps(std::size_t operation) const;
    [[nodiscard]] bool sourceAtSecond(Source from, int id) const;
    void copyToOther(const std::vector<Uid>& bodies);
    void updateMarkers();
    void showMarkers();
    void updateButtons();
    void showChanged();                          // marks the operations that their processes have been changed after
    [[nodiscard]] std::set<int> changedSince() const;
    void workspaceMenu(QPoint at);
    void toolMenu(int tile, QPoint at);
    void processMenu(int tile, QPoint at);
    void operationMenu(int tile, QPoint at);
    void ask(const QString& title, const std::vector<Field>& fields, const std::function<QString(const Input&)>& f);
    void moveTiles(char list, const std::set<int>& from, int to);
    void properties();
    void operationData(int tile);
    void deleteSelected();
    void deleteTiles(const QString& kind, const QList<int>& tiles);
    bool confirmDiscard();
    void error(const QString& text);
    void error(const std::string& text) { error(coreText(text)); }
    void newPart();
    void openFile();
    bool save(bool as);
    void fillRecent(QMenu* menu);

    void print();
    void operationToGeometry(int tile);
    void applyState(const QString& what, State next, const std::string& e);
    [[nodiscard]] nc::Job programJob() const;
    std::optional<std::pair<nc::PostResult, Posted>> program(bool selectedOnly);
    QString writeProgram(QString file, const std::string& text, Posted made, bool copy = false);
    QString askProgram(const QString& now, bool copy);
    [[nodiscard]] std::pair<std::vector<int>, bool> toPost(bool selectedOnly) const; // the operations, and whether those are all of them
    void chooseProgram(const std::optional<QString>& file);
    [[nodiscard]] QString suggestedProgram() const;
    [[nodiscard]] QString programEnding() const; // .EIA, or what the post says
    [[nodiscard]] std::vector<PartVersion> programVersions(const QString& file) const;
    void showProgram();
    void showText(const QString& file);
    void checkProgram();
    void checkAgain();                  // something that the program is made of has changed
    void edit(const QString& file);     // in the editor that was chosen
    void fileChanged();                 // the program or the post, perhaps
    [[nodiscard]] std::optional<Posted> lastProgram() const; // from this part, with all the operations
    [[nodiscard]] bool fromAnotherPart(const std::optional<Posted>& p) const;
    std::pair<Source, int> source() const;
    std::optional<nc::Box> limitsFromSelection(nc::Side side) const;
    std::vector<nc::Point> profileFromSelection() const; // for a milling tool of one's own
    [[nodiscard]] std::pair<std::size_t, double> locate(double position) const;
    [[nodiscard]] double playSpeed() const;
    [[nodiscard]] int toolAt(int tile) const;       // index in the document, or -1
    [[nodiscard]] int processAt(int tile) const;
    [[nodiscard]] nc::RpmLimit limitOn(nc::Side side) const; // the fastest that spindle may turn
    [[nodiscard]] int operationAt(int tile) const;
    [[nodiscard]] int suitableTool(nc::Process p) const;
    // What a process is applied to: a connected shape, or a model with the faces that were picked on it.
    struct Cut {
        std::vector<int> features;
        Uid model{0};
        std::vector<TopoDS_Shape> faces;
        std::optional<MillOutline> outline{}; // milling: out of picked faces or edges
        Uid on{0};                            // the model that the outline is on
        std::optional<LineWall> wall{};       // and its wall there, when it was asked for
        [[nodiscard]] bool same(const Cut& o) const;
    };
    struct Marked { Cut cut; nc::Side side{nc::Side::Main}; nc::Profile line; nc::Markers at; bool second{false}; std::optional<nc::cad::Plane> plane{}; bool around{false}, round{false}, own{false}; }; // the plane is for milling. `second`: drawn at the second spindle. `round`: goesRound(). `own`: the markers were moved
    [[nodiscard]] std::vector<Cut> cuts() const;
    [[nodiscard]] std::optional<ShapeFacts> shapeFacts(const nc::Operation& of) const;
    [[nodiscard]] std::optional<nc::Operation> madeNow(const nc::Operation& of) const;
    void findWalls(std::vector<Cut>& cuts, nc::Side side) const; // for milling along outlines of a model
    std::vector<Cut> reopened_; // shapes from a model that came back with an operation; used until something is selected
    [[nodiscard]] nc::cad::Result<std::vector<Cut>> millCuts(const nc::Operation& process) const; // for milling along a shape
    [[nodiscard]] std::expected<std::vector<nc::Operation>, std::string> roughOperations(const State& s, const nc::Operation& process) const; // clearing what is selected
    std::optional<nc::Operation> reopenedSurface_; // the same for milling on a model: its faces and the border around them
    [[nodiscard]] std::vector<Uid> milledModels(const State& s, nc::Side side) const;
    [[nodiscard]] std::expected<std::vector<nc::Operation>, std::string> surfaceOperations(const State& s, const nc::Operation& process) const;
    [[nodiscard]] nc::cad::Result<Marked> markMill(const State& s, const Cut& cut, const nc::Operation& o) const;
    [[nodiscard]] nc::cad::Result<Marked> mark(const State& s, const Cut& cut, const nc::Operation& o) const; // keeps markers that were moved
    void setMarked(std::size_t which, const nc::Markers& m);
    [[nodiscard]] static std::size_t markedSlot(const State& s, const nc::Operation& o) { return nc::followsShape(o.process) ? 4 : faceGroove(s.tools, o) ? 3 : static_cast<std::size_t>(o.approach); }
    void askMarker(bool end);
    [[nodiscard]] const ProcessTile* markerProcess() const;
    void chooseTool(nc::Process p, int processTile);
    [[nodiscard]] nc::Operation freshProcess(const State& s, nc::Process kind, int toolId, bool hasTool, nc::Side side, bool* own = nullptr, QString* trouble = nullptr) const;
    void makeToolFor(nc::Process p, int processTile);
    void tellNumbers(const std::vector<NewNumber>& changed);
    std::map<std::pair<int, int>, NewNumber> renumbered_; // by the number and the suffix it has now
    QMetaObject::Connection afterTool_; // opens the process when the tool that is made for it is finished
    void groupMenu(const QString& name, int processTile, QPoint at);
    QString writeProcesses(const QString& file);
    static void addProcess(State& s, class ToolsAlong& tool, ProcessTile p);
    [[nodiscard]] QString postDir() const;
    QString askFile(bool save, const QString& title, const QString& filter, const QString& name = {}, const QString& in = {}, bool remember = true); // `in`: another folder than the last one

    Document& doc_;
    Viewer* viewer_;
    GeometryUi* geometry_;
    SolidsUi* solids_;
    GroupPanel* groups_;
    CsPanel* systems_;
    BodyBag* bag_;
    ModelProperties* model_;
    Library* library_;
    ReportPalette* report_;
    class HoleRecipeUi* recipe_;
    QAction* recipeAction_;
    TileList *tools_, *processes_, *operations_;
    Palette *view_, *cam_, *sim_, *post_, *doItBox_, *data_, *new_;
    QWidget* choices_{nullptr};         // the step shown in new_
    Manager *groupManager_, *toolManager_, *processManager_, *operationManager_;
    Open<nc::Tool> tool_;
    Open<nc::Operation> process_;
    int processMaterial_{0};            // that its form was made for
    std::vector<nc::Tool> processTools_; // and the tools it had then
    nc::Operation processFilled_;        // what it gives back when nobody touches it
    bool otherInProcess();              // and when one of them is another, it is made again
    void fillProcess(const ProcessTile& p);
    void ownTitle(int tile);            // it started with the user's own values
    int own_{0};                        // the last new process, when it did
    Open<Setup> setup_;
    Open<nc::Machine> machineForm_;
    nc::Machine machine_;               // the MDD chosen in the document
    bool seenTurning_{true};            // the way the view was last turned
    QString machineName_;
    std::function<void()> saveData_;    // the operation data form
    QToolBar* bar_;
    PickBar* picks_;
    QSplitter *columns_, *left_;
    PartList* partList_;
    void followProcess();               // a click on a model takes what the process that waits can use
    std::vector<QAction*> levelTwo_;
    QAction *undo_, *redo_, *paths_;
    QPushButton *doIt_, *redoIt_, *clear_, *boxDoIt_, *boxRedo_, *formDoIt_;
    QLabel *cursor_, *info_, *hint_, *simText_, *simNumbers_, *simTime_, *total_, *postOff_;
    ScrolledText* postNotes_;
    QComboBox *postChoice_, *postWhich_;
    QSlider* speed_;
    QLabel* speedText_;
    double played_{0};                  // moves, with a part of the one that is running
    std::vector<double> moveTimes_;     // of the operation that was shown last
    int timesOf_{-1};
    QLineEdit* postFile_;
    std::optional<QString> postAll_, postSome_; // the program file that was chosen for all the operations, and for some of them
    QString partPath_;                   // where the part was the last time
    QLabel* postState_;
    QPushButton *postEarlier_, *postOpen_, *postPrint_;
    QAction* postAction_;
    QTimer checkLater_;
    struct Checked { Posted then; ProgramChanges changes; }; // the part as it is now against a program from before
    std::optional<Checked> checked_;
    bool stale_{false};                  // that was before the last change
    QFutureWatcher<Checked> checker_;
    QCheckBox* postSend_;
    QPlainTextEdit* postText_;
    struct TextOf { QString file; QDateTime at; qint64 size{0}; bool operator==(const TextOf&) const = default; } textOf_; // where the text comes from
    QLabel* difference_;                 // what the comparison says
    QToolButton *cut_, *glass_, *compare_, *playButton_;
    QToolButton *oneSpindle_, *close_;   // how the spindles are drawn
    QSlider* slider_;
    QComboBox* only_;                    // what is simulated
    QToolButton* stops_;
    QMenu* stopMenu_;
    int onlyTile_{0}, passed_{-1};       // passed_: the operation whose stop has been used
    QTimer timer_;
    bool balloons_{false}, committing_{false}, calculated_{false}, loading_{false};

    // The markers of each approach, in the frame of their spindle; facing has its own, so that turning does not move them.
    std::array<std::optional<Marked>, 5> marked_; // for each approach, then grooves in the front face, and milling
    // The processes as they were when they made an operation, or came back from it. `before`: what was there until then.
    struct MadeFrom { int link{0}, tile{0}; std::vector<ProcessTile> processes, before; std::vector<nc::Tool> tools; std::array<std::optional<Marked>, 5> marked; std::vector<int> geometry; std::vector<Uid> bodies; std::vector<TopoDS_Shape> faces; };
    [[nodiscard]] bool madeThese(const nc::Operation& o) const { return madeFrom_ && (madeFrom_->link ? o.link == madeFrom_->link : o.tile == madeFrom_->tile); }
    [[nodiscard]] bool differs(bool locked) const; // would Redo make something else than what is there?
    bool markersMoved_{false}; // since then, by the user
    QTimer layout_;            // until the places of the window and the palettes are written down
    void remember(int link, int tile, std::vector<ProcessTile> before);
    std::optional<MadeFrom> madeFrom_;
    std::set<int> changed_; // the tiles that say so
    std::size_t shownSlot_{0};
    nc::Side waySide_{nc::Side::Main}; // where the points of the ways are shown
    bool shownReverse_{false};
    std::optional<nc::Approach> shown_; // the markers in the workspace

    QFutureWatcher<std::vector<nc::OperationResult>> watcher_;
    std::vector<nc::OperationResult> results_;
    nc::Job job_;                       // the job the results belong to
    Playback playback_;
    QFutureWatcher<PlayPicture> cutter_;  // makes the next picture of the simulation beside the window
    std::pair<std::size_t, double> cuttingAt_;
    bool cutting_{false}, behind_{false}, shownSolid_{false};
    QElapsedTimer clock_;                 // since the last step of the playing
    nc::Threads shownThreads_;
    nc::Region shownStock_;             // from the simulation, in the frame it was made
    bool waiting_{false};               // for the paths of job_: the results are still those of the one before
    std::shared_ptr<nc::Progress> progress_; // of the calculation of job_
    std::map<int, std::pair<nc::Process, nc::Progress::Effort>> took_; // for each operation, the last time
    Underway reading_;                  // what the window waits for
    ProgressWindow* progressWindow_;
    int opened_{0};
    bool again_{false}, shownSub_{false};
    Calculate asked_{Calculate::Changed};     // by the calculation that is running, and what waits for it
    nc::Job calculating_;                     // what it calculates, and for which of the parts that were opened
    int calculatedFor_{0};
    nc::Job resultsOf_;                       // what the results were calculated for
    bool saveAgain_{false};                   // the part was saved before its paths were there
};
