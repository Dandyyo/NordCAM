// The open part: solids, geometry, coordinate systems, tools and operations,
// with undo by immutable snapshots.
#pragma once
#include "cad/shapes.hpp"
#include "core/milling.hpp"
#include "core/simulate.hpp"
#include "core/sketch.hpp"
#include "posted.hpp"
#include <QByteArray>
#include <QJsonObject>
#include <QObject>
#include <array>
#include <memory>
#include <optional>

// Id of a model; stays the same when the model is moved or changed.
using Uid = int;
namespace nc::cad { struct RoundHole; }
struct Body {
    Uid uid{0};
    QString name;
    TopoDS_Shape shape;
    bool visible{true};
    bool second{false};         // it stands at the second spindle, and follows it
    int material{-1};           // as in the list of materials; -1 is the material of the document
    QString colour;             // "#rrggbb"; empty is the usual one
    QString comment;
};
// A workgroup holds geometry. Only the current one can be changed.
struct Workgroup {
    int number{1};
    QString name;               // the comment column
    QString category;
    bool visible{false};        // its eye: shown also when another workgroup is the current one
    bool stock{false};          // "part stock" instead of "part geometry"
};
struct Cs : nc::cad::Plane {
    QString category;
    bool second{false};         // it belongs to the second spindle, and follows it
    [[nodiscard]] bool lathe() const; // H is Z of its spindle, and V is X
};
// These are always there, in this order: ZX, XY and YZ of the main spindle, and the same of the second one.
inline constexpr int kStandardPlanes = 6, kSecondPlane = 3;
std::vector<Cs> standardPlanes(double secondZ);
// The stock and the finished part can each come from a workgroup or a model.
enum class Source { None, Cylinder, Workgroup, Model };
// The finished part and the stock on one spindle, seen from that spindle.
struct Work {
    Source partFrom{Source::None}, stockFrom{Source::Cylinder};
    int partId{0}, stockId{0};  // workgroup number or model uid
    nc::Region part;            // turned outline used for toolpaths
    std::vector<nc::Segment> partArcs;
    nc::Region stock;           // empty when the stock is the cylinder
};
struct SecondStock {            // a stock of its own on the second spindle; when it is off, the part comes from the main spindle
    bool on{false};
    double diameter{100}, bore{0}, face{2}, back{30}, length{100};
    bool ownLength{false};
    nc::Block block{};          // instead of the diameter
    friend bool operator==(const SecondStock&, const SecondStock&) = default;
};
struct JobInfo {                // what is only written in the job report
    QString customer, order, drawing, revision, quantity, programmer, date, clamping, notes;
    friend bool operator==(const JobInfo&, const JobInfo&) = default;
};
struct Setup {                  // the "document control" values
    QString name{"PART"};
    int programNumber{1};
    double stockDiameter{100};
    double stockBore{0};
    double faceAllowance{2};
    double backAllowance{30};
    double partLength{100};     // follows the finished part
    bool ownLength{false};      // ... unless it is typed
    QString post{"mazak-integrex-i450hs.lua"};
    QString comment;            // shown when opening, and written in the program
    int material{0};
    bool diameters{true};       // X shown as a diameter
    double clearance{2};        // given to new processes
    double tolerance{0.01};     // for curves taken out of models
    nc::Home home;              // for tool changes
    std::array<nc::Chucking, 2> chucking; // main and second spindle
    SecondStock second;
    QString machine{"mazak-integrex-i450hs.mdd"}; // the machine definition, a file in the folder mdd
    bool inch{false};           // inches in the fields and in the program; everything is kept in millimetres
    JobInfo info;
    nc::Block block;            // a rectangular stock instead of the diameter
    bool cutterCentre{false};   // milling with cutter compensation: the program has the path of the centre, and otherwise the shape
    [[nodiscard]] QString size() const; // of the stock, to read
    friend bool operator==(const Setup&, const Setup&) = default;
};
// One tile in the process list: a process, a tool, or both.
struct ProcessTile { int tile{1}; bool hasProcess{false}, hasTool{false}; nc::Operation op; friend bool operator==(const ProcessTile&, const ProcessTile&) = default; };
enum class DimKind { Text, Aligned, Horizontal, Vertical, FromOriginH, FromOriginV, Point, Angle, Radius, Diameter, AngleToH, AngleToV };
struct Dimension {
    int id{0};
    DimKind kind{DimKind::Text};
    std::array<int, 2> on{};    // elements it measures
    nc::Point at;               // place of the text
    QString text;
    int group{1}, plane{0};
};
struct State : Work {           // the work on the main spindle, and everything else
    Work second;
    Setup setup;
    std::vector<Body> bodies;
    nc::Sketch sketch;
    std::vector<Dimension> dimensions;
    std::shared_ptr<const nc::Machine> machine; // from the MDD; not saved with the part
    bool close{false};          // the spindles are drawn close together; a way to look at it, so it is not saved
    double secondZ{1000};       // Z0 of the second spindle at home, seen from the main spindle
    std::vector<Cs> planes{standardPlanes(secondZ)};
    int activePlane{0};
    std::vector<Workgroup> groups{Workgroup{1, QString(), QString(), false, false}};
    QStringList groupCategories, planeCategories{"Main", "Sub"}; // in the order they are listed; also empty ones
    int activeGroup{1};         // workgroup number
    int nextUid{1};
    std::vector<nc::Tool> tools;
    std::vector<ProcessTile> processes;
    std::vector<nc::Operation> operations; // sorted by tile

    void addBody(const QString& name, const TopoDS_Shape& s) { addBody(name, s, plane().second); }
    void addBody(const QString& name, const TopoDS_Shape& s, bool atSecond); // a name that is taken gets a number
    [[nodiscard]] const Body* body(Uid uid) const;
    void removeBody(Uid uid);
    [[nodiscard]] const Workgroup* group(int number) const;
    [[nodiscard]] Workgroup* group(int number);
    // The current workgroup is always seen, the others when their eye is on.
    [[nodiscard]] bool shown(const Workgroup& g) const { return g.visible || g.number == activeGroup; }
    int addGroup(const QString& name); // takes the first free number, and makes it current
    void removeGroup(int number);
    [[nodiscard]] const Cs& plane() const { return planes[static_cast<std::size_t>(activePlane)]; }
    [[nodiscard]] const Cs& planeOf(const nc::Element& e) const { return planes[static_cast<std::size_t>(e.plane)]; }
    [[nodiscard]] bool lathe() const;  // the current CS is the lathe plane
    [[nodiscard]] double vScale() const { return lathe() && setup.diameters ? 2.0 : 1.0; } // shown V per real V
    nc::Sketch& pen();                 // the sketch, set to draw in the current workgroup and CS
    std::vector<int> addExtracted(const nc::cad::Extracted& e);
    // Recalculates the outlines after their sources changed; returns an error or nothing.
    std::string refreshPart(bool second = false);
    std::string refreshStock(bool second = false);
    void followLength(bool second);    // of the finished part
    std::string refreshModel(Uid uid); // the model was changed
    [[nodiscard]] std::vector<nc::ModelPart> partsOf(const std::vector<TopoDS_Shape>& picked) const; // faces, edges and corners of the models
    [[nodiscard]] nc::ModelPart holePart(const Body& b, const nc::cad::RoundHole& h) const;
    void checkModels(const State& before); // marks the milling whose faces, edges or holes are not there any more
    [[nodiscard]] Work& work(bool atSecond) { return atSecond ? second : *this; }
    [[nodiscard]] const Work& work(bool atSecond) const { return atSecond ? second : *this; }
    // Seen from the second spindle, a point in the workspace is at Z = -(z + this). Things at the main spindle are seen as they are after a transfer.
    [[nodiscard]] double turnLength(bool atSecond) const { return atSecond ? -secondZ : setup.partLength; }
    [[nodiscard]] gp_Trsf spindleFrame(bool atSecond) const; // from the coordinates of the spindle to the workspace
    [[nodiscard]] nc::Region stockSeen(nc::Side side) const;
    // The rectangular stock of a spindle, seen from there; nothing when it is round or comes from geometry.
    [[nodiscard]] std::optional<nc::Box3> stockBox(bool atSecond) const;
    void useMachine(const nc::Machine& m, bool chosen); // what a part needs when it is made for another machine
    [[nodiscard]] bool shapeAtSecond(const std::vector<int>& features, Uid model) const;
    void placeSecond();   // moves everything at the second spindle to where that spindle is
    void refresh();       // cheap; keeps everything that comes from geometry live
    // Moves geometry; a move out of its plane gives it a coordinate system of its own.
    std::vector<int> transformGeometry(const std::vector<int>& items, const gp_Trsf& t, bool copy);
    [[nodiscard]] nc::Job job() const;
    [[nodiscard]] int freeTile(const std::vector<int>& used) const;
    [[nodiscard]] std::string freePlaneName(const std::string& wanted) const; // operations find their coordinate system by its name
    void sortOperations();
    void removeTool(int index);
};

class Document : public QObject {
    Q_OBJECT
public:
    explicit Document(QObject* parent = nullptr);
    [[nodiscard]] const State& state() const { return *history_[at_]; }
    // Applies an edit as one undo step.
    template <class F> void edit(const QString& what, F&& change) {
        auto next = std::make_shared<State>(state());
        change(*next);
        next->machine = machine_;
        next->checkModels(state());
        next->refresh();
        push(what, std::move(next));
    }
    void undo();
    void redo();
    [[nodiscard]] bool canUndo() const { return at_ > 0; }
    [[nodiscard]] bool canRedo() const { return at_ + 1 < history_.size(); }
    [[nodiscard]] QString undoText() const { return canUndo() ? names_[at_] : QString(); }
    [[nodiscard]] QString redoText() const { return canRedo() ? names_[at_ + 1] : QString(); }
    [[nodiscard]] bool modified() const { return history_[at_] != saved_; }

    void reset();
    QString save(const QString& file); // empty on success, else an error text
    QString load(const QString& file);
    QString restore(const QString& file, const QString& part); // an older copy of the part: it counts as changed until it is saved
    [[nodiscard]] QByteArray contents(const QJsonObject& more = {}) const; // the part as it would be written now
    // The same with what was calculated for it, so that it is there when the part is opened again.
    [[nodiscard]] QByteArray file() const;
    struct Paths { QByteArray madeBy, data, part{}; }; // `madeBy`: what else the results depend on, as the program and the machine
    std::function<Paths()> calculated;         // what there is now; no data when there is nothing
    Paths paths;                               // from the file that was opened, and a sum of the part they are for
    [[nodiscard]] bool changedOnDisk() const; // by something else, since it was opened or saved here
    QString saveDefault(const QString& file); // setup and tools for new parts
    void begin(const QString& defaults);     // a new part, from the defaults when they exist
    // The machine definition decides where the second spindle is. It is not a step to undo.
    void setMachine(const nc::Machine& m);
    void setClose(bool on); // neither is this
    [[nodiscard]] QByteArray onDisk() const { return onDisk_; } // a sum of what the file held then
    QString path; // with the whole folder
    QString savedWith; // the version of NordCAM that saved the file
    std::vector<Posted> posted; // programs that were made from this part before it was saved
    int opened{0}; // counts the parts that have been opened or started
    int saves{0};  // and how many times one has been saved

signals:
    void changed();

private:
    void push(const QString& what, std::shared_ptr<const State> next);
    QString open(const QString& file, const QString& part, bool saved);
    QByteArray onDisk_;
    std::vector<std::shared_ptr<const State>> history_;
    std::vector<QString> names_;
    std::size_t at_{0};
    void fitMachine();
    std::shared_ptr<const State> saved_;
    std::shared_ptr<const nc::Machine> machine_;
    bool close_{false};
};

struct Outline { nc::Region region; std::vector<nc::Segment> arcs; bool second{false}; };
// Closed outline of a workgroup in the lathe plane; open ends are closed to the centre line.
// It is seen from the spindle it is drawn at.
nc::cad::Result<Outline> groupOutline(const State& s, int group);
// A connected shape in the lathe plane, seen from one spindle.
nc::cad::Result<nc::Profile> latheProfile(const State& s, const std::vector<int>& features, nc::Side side);
// The turned outline of a model. It takes time for a detailed model, so the last ones are remembered. This and the next can
// be called from any thread.
std::shared_ptr<const nc::cad::Result<nc::cad::TurnEnvelope>> turnedModel(const TopoDS_Shape& shape);
bool turnedModelReady(const TopoDS_Shape& shape);
// A model in triangles, for milling directly on it, seen from the spindle. The last ones are remembered.
std::shared_ptr<const nc::ModelMesh> milledModel(const State& s, const Body& b, nc::Side side);
bool milledModelReady(const State& s, const Body& b, nc::Side side);
std::shared_ptr<const nc::FinishedModel> finishedModel(const State& s, const Body& b, nc::Side side);
// The outline of a model seen from the spindle it stands at.
nc::cad::Result<nc::Workpiece> seatedModel(const State& s, const Body& b);
// The line on a model that a tool follows, seen from one spindle.
nc::cad::Result<nc::Profile> modelProfile(const State& s, Uid model, nc::Side side, nc::Approach way);
// The line an operation cuts along, from its geometry or its model, in the direction the tool goes.
nc::cad::Result<nc::Profile> cuttingProfile(const State& s, const nc::Operation& op);
// Whether that line goes round the material, so that there is one side to cut from: a model, or a closed shape.
bool goesRound(const State& s, const nc::Operation& op);
// Fills in the cutting shape of an operation from its geometry or its model.
std::string refreshShape(const State& s, nc::Operation& op);
// ---- Milling along a shape ----
// A shape in a plane that the milling spindle can reach. Closed ones run against the clock.
struct MillOutline { nc::Profile line; nc::MillPlane plane{nc::MillPlane::Front}; double angle{0}, height{0}; nc::Profile open{}; double tilt{45}; bool rolled{false}; }; // `open`: the sides without a wall; `rolled`: it comes from a cylinder, so C has to turn
// The coordinate systems as directions for the tool, seen from a spindle.
struct NamedAim { std::string name; nc::MillPlane plane{nc::MillPlane::Front}; double angle{0}, tilt{45}; };
bool liesIn(const nc::MillLock& lock, const struct MillOutline& at);
std::vector<NamedAim> millAims(const State& s, nc::Side side);
void followAim(const State& s, nc::Operation& op); // its coordinate system may have been turned
// After the choice of plane has changed from what it `was`: typed places go along, and of the others only those in the plane stay. Gives how many went.
std::size_t moveLock(nc::Operation& op, const nc::Milling& was);
void settleAim(const State& s, nc::Operation& op); // from another part: a system with that name that points another way is not the one it was locked to
void renamePlane(State& s, int plane, const std::string& name); // together with what is locked to it
nc::cad::Result<MillOutline> millOutline(const State& s, const std::vector<int>& features, nc::Side side, const std::optional<nc::MillLock>& lock = {});
// The same out of picked faces and edges. A face gives its outline and the outlines of the holes in it.
// Locked to a plane, walls along the tool give the line at their foot.
nc::cad::Result<std::vector<MillOutline>> millOutlines(const State& s, const std::vector<TopoDS_Shape>& shapes, nc::Side side, const std::optional<nc::MillLock>& lock = {});
// Whether some of the faces do not lie in the plane, so that an area cannot be cleared down to them.
bool standsInPlane(const State& s, const std::vector<TopoDS_Shape>& shapes, nc::Side side, const nc::MillLock& lock);
nc::cad::Plane millPlane(const State& s, nc::Side side, const MillOutline& at); // where it is in the workspace
nc::Profile millLine(const nc::Profile& outline, const nc::Markers& m); // the part that is cut
std::string refreshMill(const State& s, nc::Operation& op);
// ---- Clearing an area ----
// Finds the sides of a shape on a model where nothing stands beside it. `hole`: it lies inside another shape.
void findOpenSides(const State& s, const TopoDS_Shape& body, nc::Side side, bool hole, MillOutline& m);
// An open line at the foot of a wall runs with the wall on its left, so that the tool starts out on the free side.
// Where the material is beside a closed line on a model, seen along the tool. `rises`: the wall goes up from the line, so the
// tool has room on one side only, and the line is the bottom. Otherwise the material ends there, and goes down from the line.
struct LineWall { bool rises{false}, inside{false}; }; // `inside`: the free side is inside the line
std::vector<std::optional<LineWall>> wallsAt(const State& s, const TopoDS_Shape& body, nc::Side side, const std::vector<MillOutline>& lines);
void besideTheWall(const State& s, const TopoDS_Shape& body, nc::Side side, MillOutline& m);
// A hole in a floor is inside its outline, but it is no island: nothing stands there, and the tool goes straight over it.
void withoutHoles(const State& s, const Body& b, nc::Side side, std::vector<MillOutline>& shapes);
bool samePlane(const MillOutline& a, const MillOutline& b);
void setArea(nc::Operation& op, const std::vector<MillOutline>& from); // out of a model
std::string refreshArea(const State& s, nc::Operation& op);
std::string refreshSurface(const State& s, nc::Operation& op); // the border around milling on a model
// Grooves in the front face, where the markers are at the two walls.
bool faceGroove(const std::vector<nc::Tool>& tools, const nc::Operation& op);
// Where the markers are at first: the whole of an open line, or what the tool reaches of one that goes round the material.
// Grooves in the front are looked for between its two edges, and grooves in a hole all the way to the back.
nc::Markers defaultMarkers(const nc::Profile& line, nc::Approach approach, bool groove = false, bool round = false);
// The machining markers of an operation as limits.
nc::Limits markerLimits(const nc::Profile& line, const nc::Operation& op, bool groove = false, bool round = false);
nc::Limits limitsBetween(const nc::Profile& p, const nc::Markers& m, nc::Approach approach);
inline nc::Markers markersOf(const nc::Operation& o) { return {o.markerA, o.markerB, o.beyondA, o.beyondB}; }
// The same on the line of the operation as it is now. In older files some lines ran the other way.
nc::Markers markersOf(const nc::Operation& o, const nc::Profile& line);
struct Measure { QString text; std::vector<nc::Segment> lines; }; // lines and arrows in the plane of the dimension
std::optional<Measure> measure(const State& s, const Dimension& d);
QString num(double v, int decimals = 3); // without trailing zeros
std::vector<nc::Profile> closedToAxis(std::vector<nc::Profile> loops);

// ---- Operations that are made again (replace.cpp) ----
void keepData(nc::Operation& to, const nc::Operation& from); // speed, feed, coolant and comment, which a locked one keeps
void asOneCut(nc::Operation& o); // a half of a contour that stops to be measured, as the process that made it
// Divides the contours from `first` on: the cuts before the last one, one stop to measure, and the last cut of each.
void stopToMeasure(std::vector<nc::Operation>& made, std::size_t first);
std::set<int> duplicateOperations(State& s, const std::set<int>& tiles);
// Puts new operations where the others were. Each takes over what belongs to the operation itself: that it is deactivated or
// locked, its own lines and its stop. The places of those that keep other numbers than were asked for, because they are locked.
std::vector<int> replaceOperations(State& s, const std::set<int>& tiles, std::vector<nc::Operation>& made);

// The machine definitions (MDD) are plain files in the folder mdd next to the program, like the
// post processors, so they can be copied to another computer.
QString& machineDir();
QString postDir();                           // the folder with the post processors
std::optional<nc::Box3> boxOf(const TopoDS_Shape& s);
QStringList machineFiles();                  // the names of the files there
QString machineFile(const QString& name);    // with its path
std::optional<nc::Machine> loadMachine(const QString& name); // nothing when it is missing or not an MDD
// Makes a machine of its own from another one; the name of the file, or an error text.
std::expected<QString, QString> createMachine(const QString& name, nc::Machine from);
QByteArray machineText(const nc::Machine& m); // what the file of it says
QString saveMachine(const QString& name, const nc::Machine& m); // an error text or nothing
// Up to version 0.1 changes to the MDD were kept with the settings of the user. Moves them, once, to the folder mdd.
void adoptOldMachines(const QString& from);
// Drawn jaws are plain files too, in the folder jaws next to the program. The name of the file is the name of the jaw.
QString& jawDir();
QStringList jawFiles();
std::optional<nc::JawShape> loadJaw(const QString& name); // nothing when it is missing or cannot be used
QString saveJaw(const QString& name, const nc::JawShape& j); // an error text or nothing
QString coreText(const std::string& s); // translated message from the core
inline QString coreText(const char* s) { return coreText(std::string(s)); }
QString coreText(const nc::Problem& p); // with the length in it
