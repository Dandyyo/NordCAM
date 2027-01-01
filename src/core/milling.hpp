// The paths of milling operations, and what they do to the workpiece in three dimensions.
#pragma once
#include "core/simulate.hpp"
#include "core/solid.hpp"
#include <expected>
#include <functional>

namespace nc {

// The plane of an operation seen from the spindle that has the part, with the C axis at this angle.
Frame millFrame(MillPlane plane, double angle, double tilt);
inline Frame millFrame(const Milling& m, double angle) { return millFrame(m.plane, angle, m.tilt); }
// Whether the C axis turns in the cut, and the radius that a shape on the side is rolled around.
inline bool cutsTurning(const Operation& op) { return op.mill.turning && (followsShape(op.process) || clearsArea(op.process)); }
inline double rolledRadius(const Milling& m) { return m.rolled > 0 ? m.rolled : m.top; }
inline constexpr double kTurningRapid = 5; // m/min: quick moves with the C axis are written with this feed
inline double toolTilt(const Milling& m) { return m.plane == MillPlane::Front ? 0 : m.plane == MillPlane::Around ? 90 : m.tilt; }
std::string millPlaneProblem(const Milling& m, const Machine& machine); // empty when the machine can do it

// How far out the workpiece reaches: in front, and to the side.
struct Reach {
    double front{0}, radius{0}, back{-1e4};
    std::optional<Box3> block{};
    const Solid* solid{nullptr}; // as it is when the operation starts
    const ModelMesh* model{nullptr}; // the one that the operation mills directly
};
// Where the work of an operation starts, at the surface or higher: at the material that stands over a part of its plane, at
// each of the angles.
double startHeight(const Operation& op, const Reach& stock, const Machine& machine, double surface, const Region& part, const std::vector<double>& angles);
inline constexpr double kBeside = 0.07; // a wall this near the edge of the part is not in the way
std::vector<double> placeAngles(const Milling& m); // of a shape or an area
inline constexpr const char* kStartsHigher = "The stock stands higher than the surface here, so the work starts up at the stock.";
// The highest place of the workpiece, along the tool.
double highest(const Reach& stock, const Milling& m);
// The same over a part of the plane only.
double highestOver(const Reach& stock, const Milling& m, const Region& part, bool turns);
// The stock in the plane of the operation, at one height. In a tilted plane it is everything from there and up, seen along the tool.
Region stockOutline(const Reach& stock, const Milling& m, double height, bool turns);
// The plane that an operation is locked to, as the way out of the work from it. `exact`: the tool cannot come from the other side either.
struct MillLock { Point3 way; bool exact{false}; };
std::optional<MillLock> lockOf(const Operation& op);
bool liesIn(const MillLock& lock, MillPlane plane, double angle, double tilt);
std::string lockProblem(const Operation& op); // when the shape, or some of the places, are in another plane than that
std::expected<Toolpath, std::string> makeMillPath(const Operation& op, const Tool& tool, const Reach& stock, const Machine& machine);

// The same for a path along a shape.
std::expected<Toolpath, std::string> makeMillContour(const Operation& op, const Tool& tool, const Reach& stock, const Machine& machine);
std::expected<Toolpath, std::string> makeMillRough(const Operation& op, const Tool& tool, const Reach& stock, const Machine& machine);
std::expected<Toolpath, std::string> makeMillThread(const Operation& op, const Tool& tool, const Reach& stock, const Machine& machine);
std::expected<Toolpath, std::string> makeMillSurface(const Operation& op, const Tool& tool, const Reach& stock, const Machine& machine);
// Where the tool sees the most of some faces: from the front, or from the side at an angle.
struct Aim { MillPlane plane{MillPlane::Front}; double angle{0}; };
Aim aimAt(const ModelMesh& mesh, const std::vector<int>& faces, const Machine& machine);
// How high the ridges are between two lines this far apart, on a level place or on a wall, and the other way round.
double cuspHeight(const Tool& tool, double step, bool wall = false);
double cuspStep(const Tool& tool, double cusp, bool wall = false);
double millThreadDepth(ThreadForm form, double pitch, bool inside, const Tool& tool); // in radius, so that the flanks of this cutter end up in the right place
bool threadRunsCcw(const Milling& m);                    // the way round, seen along the tool
bool threadClimbs(const Milling& m, const Tool& tool);
// The tool stands straight while the thread leans, so it cuts a little too much. This is how much on each flank, along the axis.
double threadFlankError(const Operation& op, const Tool& tool);
std::vector<MillStation> placesOf(const Milling& m, const Machine& machine); // one for each angle, with the holes there
bool cutsOnLeft(const Operation& op, const Tool& tool);  // of the way it goes
bool runsBackwards(const Operation& op, const Tool& tool); // against the way the shape is drawn
double wallRadius(const Tool& tool, const Milling& m);   // from the axis to the wall it makes
double thinChipFactor(double sideStep, double diameter); // how much faster a thin cut is fed, so that the chip is as thick as in a cut of half the tool
std::vector<double> millLevels(const Operation& op, const Tool& tool); // depths from the surface, below 0 when the cut starts over it

Polyline cutterProfile(const Tool& tool); // half of what cuts, from the tip and back
// Half of the rest: the shank and the holder. They go a little inside the cutter behind it, so that nothing is counted twice.
std::vector<Polyline> holderProfiles(const Tool& tool);
double tipLength(const Tool& tool);        // from the tip to the full diameter
double depthForDiameter(const Tool& tool, double diameter); // to the tip, for a countersink of this diameter
double threadMillTip(const Tool& tool, double pitch); // how far the tip of a thread mill goes below the last whole thread
double diameterAtDepth(const Tool& tool, double depth);

// The flat list of the moves: a whole number is a place between two of them.
struct MillPlaceNow { Point3 at; double angle{0}; };
// Where the tool and the C axis are for a place in the path: with a turning C axis Y stays at the centre line.
// With more points where a line is bent around the part.
std::vector<Point3> roundPoints(const Toolpath& path, Point3 from, const std::vector<Point3>& line);
MillPlaceNow millPlace(const Toolpath& path, double angle, Point3 p);
// The moves at every place, made fit for the C axis when it turns in the cut.
void finishMillPath(Toolpath& path, const Operation& op, std::vector<MillMove> moves, const Machine& machine);
double millMoves(const Toolpath& path);
MillPlaceNow millPosition(const Toolpath& path, double moves, bool onEdge = false); // `onEdge`: what the program has with G41 and G42
double millMinutes(const Toolpath& path, std::size_t move, double rapid = 20); // for one move, rapid in m/min
std::vector<Point3> millPoints(Point3 from, const MillMove& m, double tolerance = 0.005); // without `from`

// How many of the moves are done when the edges come to a place; 0 when they never do.
double movesUntil(const Operation& op, const Tool& tool, const Toolpath& path, Point3 place);

// A stock that is fine enough for the threads that are milled in it.
Solid stockSolid(const Job& job, const std::function<Solid(int rays)>& make);
struct MillRun {
    std::shared_ptr<const Solid> stock;
    std::vector<Problem> problems;
    double cuttingTime{0}, rapidTime{0}; // minutes; the first includes the second
    double removed{0};                   // mm3
};
// `check` looks for collisions, which playback has no use for.
MillRun mill(const Operation& op, const Tool& tool, const Toolpath& path, const std::shared_ptr<const Solid>& stock, double from = 0, double to = 1e12, double rapid = 20, bool check = true);
// What goes into the chuck or the jaws. They are taken as round, as they are when the spindle turns.
// Every station at its angle, or turned around a point when the machine has no C axis.
std::vector<MillStation> repeated(const Milling& m, const std::vector<MillMove>& moves, const Machine& machine);
ChuckHit millChuckHit(const Operation& op, const Tool& tool, const Toolpath& path, const Region& chuck);

} // namespace nc
