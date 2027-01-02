#pragma once
#include "document.hpp"
#include <QColor>
#include <QDialog>
#include <QDoubleSpinBox>
#include <array>
#include <functional>
#include <optional>

class QPainter;

// A small dialog with number fields; returns nothing when cancelled.
struct NumberField { QString label; double value{0}; double min{-10000}; double max{10000}; QString unit{" mm"}; };
std::optional<std::vector<double>> askNumbers(QWidget* parent, const QString& title, const std::vector<NumberField>& fields, const QString& note = {});

bool toolFits(nc::Process p, const nc::Tool& t);
QString processName(nc::Process p);
QString operationName(const nc::Operation& o); // with what it does of a contour that stops to be measured
QString measuredText(const nc::Toolpath& path); // the diameters to measure at that stop, or empty
QString approachName(nc::Approach a);
QString toolKindName(nc::ToolKind k);
// The approach a tool needs, or the one that is wanted when it can do that.
nc::Approach approachFor(const nc::Tool& t, nc::Process p, nc::Approach wanted);

// A form that lives inside a palette. `read` gives the values as they stand.
template <class T> struct Sheet {
    QWidget* widget{nullptr};
    std::function<T()> read;
    std::function<QString()> problem = [] { return QString(); };
    std::function<void()> again = [] {}; // something outside the form has changed
};
// What the tool dialog has to know about where the tool is used.
struct ToolPlace {
    bool turns{true}, mills{true}; // what the machine can do
    double millRpm{0};             // the limit of the milling spindle; 0 = not known
    int material{0};
    std::function<std::vector<nc::Point>()> drawing; // the selected lines as a profile, from the tip and back; empty when there is none
    std::vector<nc::Tool> others{};                  // the other tools in the part
    std::vector<int> usedIn{};                       // the operations that are made with it
    std::function<void(const nc::Tool&)> named{};    // its number or name is another one now
};
Sheet<nc::Tool> toolEditor(const nc::Tool& t, const ToolPlace& at = {});
QString millFormName(nc::MillForm f);
QString millMeasures(const nc::Tool& t);  // the most important ones, for lists
std::string millName(const nc::Tool& t);  // the name it gets by itself
void suggestMilling(nc::Tool& t, int material); // cautious cutting data for carbide
// The part of the tool dialog that is only for milling tools.
struct MillPage { QWidget* widget{nullptr}; std::function<void(const nc::Tool&)> show; };
MillPage millPage(QWidget* owner, const ToolPlace& at, std::function<void(std::function<void(nc::Tool&)>)> change, std::function<const nc::Tool&()> now);
nc::Tool newTool(nc::ToolKind kind, bool inch = false); // a complete standard tool to start from
void likeTheOthers(nc::Tool& t, const std::vector<nc::Tool>& others); // the spindle direction and the B axis of the last one of its kind
// `pick` returns the extents (z min, z max, x min, x max) of the
// selection in the model, in the frame of the given spindle.
using PickLimits = std::function<std::optional<nc::Box>(nc::Side)>;
// Works out where the second spindle starts to press, for a transfer from the given spindle.
using TransferAt = std::function<nc::cad::Result<double>(nc::Side)>;
// Holes that can be made in one operation, found in the workspace.
struct HoleGroup { nc::MillPlane plane{nc::MillPlane::Front}; std::vector<nc::Hole> holes; double diameter{0}, top{0}, depth{0}, tilt{45}; bool through{false}; std::vector<nc::ModelPart> from; double rim{0}, rimDiameter{0}; bool rounded{false}; };
std::expected<std::vector<HoleGroup>, QString> holesFrom(const State& s, const std::vector<int>& geometry, const std::vector<TopoDS_Shape>& shapes, const std::vector<Uid>& bodies, nc::Side side, bool rims = false); // `rims`: holes with another chamfer over the mouth are another group
// The holes of `all` that one operation of a Do It makes. A tool as wide as some of them takes those, and the others go with it:
// a centre drill, a smaller drill and a tap work in the holes that the rest of `work` makes. Each group is an operation of its own.
std::vector<HoleGroup> holesOf(const nc::Operation& o, const std::vector<nc::Operation>& work, const std::vector<HoleGroup>& all, const std::vector<nc::Tool>& tools);
bool takesDepth(const nc::Operation& o, const nc::Tool& t); // from the hole in the model
void setDepth(nc::Operation& o, const HoleGroup& g);
void addPlaces(nc::Milling& to, const nc::Milling& more); // without those that are there, and then the shortest way around
QString holeGroupName(const HoleGroup& g);
QString keepLocked(std::vector<HoleGroup>& groups, const std::optional<nc::MillLock>& lock); // only those that are made from that plane; an error text when none are
// The cutting data that are kept in a tool.
struct ToolData {
    std::function<std::vector<nc::CutData>(const nc::Tool&)> now; // as they are now, also when the form was opened before they were changed
    std::function<void()> keep;                                   // the numbers of the process that is open
    [[nodiscard]] nc::Tool of(nc::Tool t) const { if (now) t.data = now(t); return t; }
};
// What the dialog for milling has to know about the workspace.
struct MillAt {
    std::function<std::expected<std::vector<HoleGroup>, QString>(nc::Side)> pick;
    std::function<double(nc::Side)> stockRadius;
    std::function<std::vector<NamedAim>(nc::Side)> aims; // the coordinate systems that an operation can be locked to
    ToolData kept{};
    std::function<std::optional<nc::Operation>(const nc::Operation&)> made{}; // the operation of what is selected now, with its heights
    std::function<std::array<std::vector<nc::Point>, 2>()> ways{}; // in and out, in the toolpath of the process as it is now
};
// What the shape that is selected now gives an operation: the limits at its markers, the diameter of a thread on it, and the largest radius that is turned.
struct ShapeFacts { nc::Limits limits; std::optional<double> diameter; double widest{0}; };
using ShapeNow = std::function<std::optional<ShapeFacts>(const nc::Operation&)>;
Sheet<nc::Operation> operationEditor(const nc::Operation& op, const std::vector<nc::Tool>& tools, const nc::Machine& machine, int material, const PickLimits& pick,
                                    const TransferAt& transferAt = {}, const MillAt& mill = {}, const std::function<nc::RpmLimit(nc::Side)>& limits = {}, const ShapeNow& shapeNow = {});
QString limitText(const nc::RpmLimit& limit); // how fast the spindle may turn, and what decides it
Sheet<nc::Operation> millEditor(const nc::Operation& op, const std::vector<nc::Tool>& tools, const nc::Machine& machine, int material, const MillAt& at,
                                const std::function<std::function<std::vector<nc::CoolantUse>()>(class QFormLayout*)>& coolantRows);
Sheet<nc::Operation> contourEditor(const nc::Operation& op, const std::vector<nc::Tool>& tools, const nc::Machine& machine, int material, const MillAt& at,
                                   const std::function<std::function<std::vector<nc::CoolantUse>()>(class QFormLayout*)>& coolantRows);
Sheet<nc::Operation> roughEditor(const nc::Operation& op, const std::vector<nc::Tool>& tools, const nc::Machine& machine, int material, const MillAt& at,
                                 const std::function<std::function<std::vector<nc::CoolantUse>()>(class QFormLayout*)>& coolantRows);
Sheet<nc::Operation> surfaceEditor(const nc::Operation& op, const std::vector<nc::Tool>& tools, const nc::Machine& machine, int material, const MillAt& at,
                                   const std::function<std::function<std::vector<nc::CoolantUse>()>(class QFormLayout*)>& coolantRows);
Sheet<nc::Operation> threadMillEditor(const nc::Operation& op, const std::vector<nc::Tool>& tools, const nc::Machine& machine, int material, const MillAt& at,
                                      const std::function<std::function<std::vector<nc::CoolantUse>()>(class QFormLayout*)>& coolantRows);
QString milledThreadName(const nc::Operation& op); // a standard one by its name, such as M10
void fitMillThread(nc::Operation& o, const nc::Tool& t); // a thread that this cutter can make
int threadCuts(double pitch);                            // how many cuts a milled thread is suggested in
QString holeWorkName(nc::HoleWork w);
std::vector<double> millAngles(const nc::Milling& m); // the C axis at every place, from 0 to 360
void fitMillTool(nc::Operation& o, const nc::Tool& t, const nc::Machine& machine, int material); // the work and the cutting data for this tool
Sheet<nc::Machine> machineEditor(const nc::Machine& m);
QString coolantText(const nc::Machine& m, const nc::Operation& op);

struct FileButtons { std::function<void()> create, open, close, save, saveAs, saveCopy, machine, newMachine; };
// The stock as a spindle sees it when it takes hold; 0 is the main spindle.
using StockOf = std::function<nc::Region(int spindle)>;
// Where the stock and the length on a spindle come from, when it is not the numbers.
struct StockInfo { QString stock; bool part{false}; double partLength{0}; std::function<void()> useNumbers; std::optional<nc::Box3> size; }; // the size is of the finished part when it is a model
Sheet<Setup> setupEditor(const Setup& s, const QStringList& posts, const FileButtons& files, const nc::Machine& machine = nc::integrexMachine(), const StockOf& stock = {}, const std::array<StockInfo, 2>& info = {});
Sheet<std::array<nc::Chucking, 2>> chuckEditor(const std::array<nc::Chucking, 2>& c, const nc::Machine& machine, const StockOf& stock);
QString jawName(nc::JawKind k);
// The window for drawing a jaw, and the step that holds the work.
std::optional<std::pair<nc::JawShape, int>> editJaw(QWidget* parent, const nc::JawShape& start, int step, int count);
void drawJawEnd(QPainter& p, const nc::Held& h, const nc::HeldJaw& j, double k, const QColor& colour); // seen from the tool, the jaw up

struct Material { QString name; double rough, finish, thread, drill, feed, density, force; }; // suggested m/min and mm/rev, g/cm³, and N/mm² to cut a chip of 1 mm, about
const std::vector<Material>& materials();
void suggest(nc::Operation& op, int material);
double grooveLayer(nc::GrooveRough r, double width); // the depth of a cut that is suggested for an insert
int clearRpm(double speed, double diameter); // for a cutting speed in m/min, and never more than 4000
double centreFeed(const nc::Tool& t); // of a centre drill, mm/rev
void easeFeed(nc::Operation& op, const nc::Tool& tool); // what was suggested, held down for a small tool
// ---- Cutting data that are kept in the tool (cut_data_ui.cpp)
void useToolData(nc::Operation& op, const nc::Tool& tool, int material);    // turning: what the tool has for this material, when it has something
std::expected<nc::CutData, QString> usedData(const nc::Operation& op, const nc::Tool& tool, int material); // the numbers of a process, as the tool keeps them
double drillSpeedDiameter(const nc::Tool& t);                               // where the cutting speed of a drill in the milling spindle is measured
QString dataText(const nc::CutData& d, const nc::Tool& t);                  // the numbers in one line
QString dataOffer(const nc::Tool& t, int material, nc::Process p);          // the text on the button that fills in the speed and the feed
QString dataSource(const nc::Tool& t, int material, nc::Process p);         // where those numbers come from
QWidget* dataButtons(class QPushButton* fill, const ToolData& data);        // that button, and the one that keeps the numbers
std::optional<std::vector<nc::CutData>> editData(QWidget* parent, const nc::Tool& t, int material, double millRpm = 0); // the limit of the milling spindle; 0 = not known

struct MoveValues { std::array<double, 3> offset{}, angle{}; int copies{0}; };
std::optional<MoveValues> askMove(QWidget* parent, const QString& planeName);
bool editPlane(QWidget* parent, nc::cad::Plane& p, bool diameters = false); // `diameters`: X of the origin is typed as a diameter
bool editSettings(QWidget* parent); // language, editor; true when something changed

QWidget* rowWidget(const QList<QWidget*>& widgets);
