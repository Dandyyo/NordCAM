// Removes material in the lathe plane and reports collisions and gouges.
#pragma once
#include "core/operation.hpp"
#include <expected>

namespace nc {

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

struct Simulation {
    Region stock;                 // after the operation; threads as they look in the cutting plane
    Threads threads;
    std::vector<std::string> problems;
    double removed{0};            // mm3
    double cuttingTime{0};        // minutes, without tool changes
    double rapidTime{0};          // the part of it that is rapid moves
};

// `from` and `to` choose the moves for playback; a fraction stops inside a move.
Simulation simulate(const Operation& op, const Tool& tool, const Toolpath& path, const Region& part, const Region& stock,
                    const Threads& threads = {}, double from = 0, double to = 1e12);
// The holder at one place against the stock as it is there.
bool holderHits(const Tool& tool, Point tip, const Region& stock);
Point positionAt(const Toolpath& path, double moves);
double moveMinutes(const Operation& op, Point from, const Move& m);

double revolvedVolume(const Region& r);

struct OperationResult {
    Toolpath path;
    Workpiece before;             // setup frame of the operation
    Region stockAfter;            // setup frame of the operation
    Threads threadsBefore, threadsAfter;
    std::vector<std::string> problems;
    std::string error;
    double cuttingTime{0}, rapidTime{0};
    // Both chucks as they are during the operation, each seen from its own spindle. A chuck without a part is at its spindle nose.
    std::array<Held, 2> held;
    // What is on each spindle after the operation, seen from there, and the length of the finished part. Empty = nothing.
    std::array<Region, 2> stocks;
    std::array<Threads, 2> threads;
    std::array<double, 2> lengths{};
};
// Calculates every operation in order; each one sees the stock left by the previous.
std::vector<OperationResult> calculate(const Job& job);
// What is inside the chuck or the jaws on the way along the path.
struct ChuckHit { bool insert{false}, holder{false}; };
ChuckHit chuckHit(const Tool& tool, const Toolpath& path, const Region& chuck);
bool chuckHits(const Tool& tool, Point tip, const Region& chuck); // at one place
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

} // namespace nc
