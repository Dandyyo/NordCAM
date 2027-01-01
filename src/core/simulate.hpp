// Removes material in the lathe plane and reports collisions and gouges.
#pragma once
#include "core/operation.hpp"
#include <cmath>
#include <expected>
#include <memory>
#include <string_view>

namespace nc {
class Solid;

// One cut along a helix. The tooth is at z = phase + lead * (angle / turn + n), between the two ends.
struct ThreadCut {
    Point low, high;              // tip of the tooth at the smallest and the largest z
    double phase{0}, lead{1};
    bool inside{false};
    Polyline tooth;               // outline around the tip, x is the height
    [[nodiscard]] ThreadCut flipped(double length) const;
    friend bool operator==(const ThreadCut&, const ThreadCut&) = default;
};
// Radius of the surface that the cuts leave at one place; `turn` is the angle as a part of a turn.
double threadedRadius(const std::vector<ThreadCut>& cuts, double z, double turn, double radius);

// The lathe plane at one angle: the stock without the grooves, less the grooves as they are there.
Region threadSection(const Region& solid, const std::vector<ThreadCut>& cuts, double turn);

struct Threads {
    Region solid;                 // the stock without the grooves; empty when there are no threads
    std::vector<ThreadCut> cuts;
    [[nodiscard]] Threads flipped(double length) const;
    friend bool operator==(const Threads&, const Threads&) = default;
};

// What is wrong with an operation, and where. In the text %1 is a length.
struct Problem : std::string {
    Problem(const char* text, double at = -1, double size = 0) : std::string(text), move(at), length(size) {}
    Problem(std::string text, double at = -1, double size = 0) : std::string(std::move(text)), move(at), length(size) {}
    double move{-1};              // how many of the moves are done when it happens; below 0 when it is not at one place
    double length{0};
};

struct Simulation {
    Region stock;                 // after the operation; threads as they look in the cutting plane
    Threads threads;
    std::vector<Problem> problems;
    double removed{0};            // mm3
    double cuttingTime{0};        // minutes, without tool changes
    double rapidTime{0};          // the part of it that is rapid moves
};

// `from` and `to` choose the moves for playback; a fraction stops inside a move.
Simulation simulate(const Operation& op, const Tool& tool, const Toolpath& path, const Region& part, const Region& stock,
                    const Threads& threads = {}, double from = 0, double to = 1e12, double rapid = 20);
// The holder at one place against the stock as it is there.
bool holderHits(const Tool& tool, Point tip, const Region& stock);
Point positionAt(const Toolpath& path, double moves);
double moveMinutes(const Operation& op, Point from, const Move& m, double rapid = 20); // rapid in m/min
// The time from the start of the operation to after each of its moves, in minutes.
std::vector<double> moveTimes(const Operation& op, const Toolpath& path, double rapid = 20);

// What the program says at one place in an operation: the programmed point, with the signs of the NC program. Where the C axis
// turns in the cut, X is the distance from the centre line and C the real angle.
struct Readout {
    Point3 at;                    // X is a diameter when turning. Milling is in the plane of the operation
    bool milling{false};
    std::optional<double> c;      // degrees from 0 up to 360, when the C axis has a place
    MoveKind kind{MoveKind::Rapid};
    bool ccw{false};
    double feed{0};               // in mm for each turn, or mm/min when milling; 0 for a quick move
    double rpm{0};
};
Readout readout(const Operation& op, const Toolpath& path, double moves, bool turns, bool cutterCentre = false); // `turns`: the machine has a C axis; `cutterCentre` as in the job

double revolvedVolume(const Region& r);

// The stock against the finished part. The outline has points close together, so that it can be coloured.
struct Comparison {
    struct At { Point p; double left{0}; bool behind{false}; }; // left: how far outside the part, and negative inside it. Behind the part nothing is compared.
    std::vector<std::vector<At>> outline; // one for each loop of the stock
    double most{0}, least{0};             // the largest and the smallest value, both 0 when there is nothing to tell
    Point mostAt, leastAt;
};
inline constexpr double kSame = 0.02;     // closer than this counts as finished
double leftOver(const Region& part, Point p);
Comparison compare(const Region& stock, const Region& part, double step = 0.5);

// What one tool does for one part.
struct ToolUse {
    double cutting{0};                    // minutes in the cut, for one part
    [[nodiscard]] int parts(double life) const { return life > 0 && cutting > 0 ? static_cast<int>(std::floor(life / cutting + 1e-9)) : 0; }
};

// What is on the spindles at one moment between two operations, each seen from its own spindle.
struct Moment {
    struct Place { Workpiece base; Region stock; Threads threads; double length{0}; friend bool operator==(const Place&, const Place&) = default; };
    std::array<Place, 2> at;
    std::array<std::shared_ptr<const Solid>, 2> solid;
    std::array<std::optional<Held>, 2> held;  // nothing until an operation needs to know where the chuck is
    std::optional<Side> together;             // both chucks hold the part after a transfer, and this spindle gave it
    [[nodiscard]] bool same(const Moment& o, std::size_t spindle) const;
};

struct OperationResult {
    Toolpath path;
    Workpiece before;             // setup frame of the operation
    Region stockAfter;            // setup frame of the operation
    Threads threadsBefore, threadsAfter;
    std::vector<Problem> problems;
    std::string error;
    double cuttingTime{0}, rapidTime{0};
    double stickOut{0};           // the shortest that a milling tool or a drill can reach out of its holder here; 0 = not known
    bool together{false};         // both chucks hold the part during the operation, and the second spindle is where it took hold
    // Both chucks as they are during the operation, each seen from its own spindle. A chuck without a part is at its spindle nose.
    std::array<Held, 2> held;
    // What is on each spindle after the operation, seen from there, and the length of the finished part. Empty = nothing.
    std::array<Region, 2> stocks;
    std::array<Threads, 2> threads;
    std::array<double, 2> lengths{};
    // The workpiece in three dimensions, from the first milling on or when it is rectangular; nothing where it is round.
    std::shared_ptr<const Solid> solidBefore, solidAfter; // on the spindle of the operation
    std::array<std::shared_ptr<const Solid>, 2> solids;   // on each spindle after it
    // What it was calculated from, so that it can be told later whether it still holds.
    std::shared_ptr<const Moment> from, to;
    std::shared_ptr<const Moment> start;  // before the first operation
    std::shared_ptr<const Job> setup;     // the job without its operations and tools; nothing when that is not known any more
    bool outdated{false};                 // something before it or around it has changed after it was calculated
    bool kept{false};                     // it was there from before, and not calculated this time
};
class Progress;
// Calculates every operation in order; each one sees the stock left by the previous. With `progress` another thread can see how
// far it is, and stop it: then Progress::Stopped is thrown.
std::vector<OperationResult> calculate(const Job& job, Progress* progress = nullptr);
// The same with what was calculated before, for the job as it was then. An operation that is new, or that was changed itself or
// has another tool, is calculated. Of the others those that still hold are kept as they are. Those that do not are kept too, and
// are `outdated`, unless `all` is asked for: then they are calculated again. When it is stopped, nothing is thrown: what was
// done comes back, and the rest as it was before, so that the next calculation can go on from there.
struct Earlier { Job job; std::vector<OperationResult> results; };
std::vector<OperationResult> calculate(const Job& job, Progress* progress, const Earlier& earlier, bool all);
std::shared_ptr<const Job> setupOf(const Job& job); // the job without its operations and tools
bool sameSetup(const Job& a, const Job& b, const Operation& op); // as far as this operation is concerned
// Results as bytes, for a file, and back. They belong to the job they were calculated for: whoever keeps them has to make sure
// that it is the same one. Nothing comes back when the bytes cannot be read.
std::string packResults(const Job& job, const std::vector<OperationResult>& results);
std::optional<std::vector<OperationResult>> unpackResults(const Job& job, std::string_view bytes);
// What is inside the chuck or the jaws on the way along the path.
struct ChuckHit { bool insert{false}, holder{false}; double insertAt{-1}, holderAt{-1}; }; // in which move
ChuckHit chuckHit(const Tool& tool, const Toolpath& path, const Region& chuck);
bool chuckHits(const Tool& tool, Point tip, const Region& chuck); // at one place
// Whether a turning tool can go straight on from one operation to the next, first in Z and then in X, or has to go home in between.
// `thread`: the next one is a thread, and its cycle can start at the end of the path instead, where the last pass began.
bool sameToolGoesOn(const Tool& tool, const OperationResult& before, const OperationResult& now, std::size_t side, bool thread);
// A place for the second spindle to start pressing from, by the measures of the chucks. `stock` and `length` are of the part as the giver has it.
std::expected<double, std::string> transferPosition(const Job& job, const Region& stock, Side giver, double length);
Region seenFromOther(const Region& stock, double length);
// The chuck of a spindle on this stock. A chuck that is off gives only a plain spindle nose to look at.
Held chuckOn(const Job& job, int spindle, const Region& stock);
// What the second spindle has or is expected to get, seen from there.
Region secondStock(const Job& job);
// Where Z0 of the second spindle is when it is home, by the distance between the noses and the measures of the chucks.
double secondOrigin(const Job& job);
inline constexpr double kTransferClearance = 10.0; // from there to where the jaws meet the work
const Tool* findTool(const Job& job, const Operation& op);
ToolUse toolUse(const Job& job, const std::vector<OperationResult>& results, const Tool& tool);

} // namespace nc
