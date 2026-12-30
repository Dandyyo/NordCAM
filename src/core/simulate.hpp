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
};
// Radius of the surface that the cuts leave at one place; `turn` is the angle as a part of a turn.
double threadedRadius(const std::vector<ThreadCut>& cuts, double z, double turn, double radius);

// The lathe plane at one angle: the stock without the grooves, less the grooves as they are there.
Region threadSection(const Region& solid, const std::vector<ThreadCut>& cuts, double turn);

struct Threads {
    Region solid;                 // the stock without the grooves; empty when there are no threads
    std::vector<ThreadCut> cuts;
    [[nodiscard]] Threads flipped(double length) const;
};

struct Simulation {
    Region stock;                 // after the operation; threads as they look in the cutting plane
    Threads threads;
    std::vector<std::string> problems;
    double removed{0};            // mm3
    double cuttingTime{0};        // minutes, without tool changes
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
    double cuttingTime{0};
    // Both chucks as they are during the operation, each seen from its own spindle. The one without the part is in its home position.
    std::array<Held, 2> held;
};
// Calculates every operation in order; each one sees the stock left by the previous.
std::vector<OperationResult> calculate(const Job& job);
// What is inside the chuck or the jaws on the way along the path.
struct ChuckHit { bool insert{false}, holder{false}; };
ChuckHit chuckHit(const Tool& tool, const Toolpath& path, const Region& chuck);
bool chuckHits(const Tool& tool, Point tip, const Region& chuck); // at one place
// A place for the second spindle to start pressing from, by the measures of the chucks. `stock` is seen from the main spindle.
std::expected<double, std::string> transferPosition(const Job& job, const Region& stock, Side giver);
inline constexpr double kTransferClearance = 10.0; // from there to where the jaws meet the work
const Tool* findTool(const Job& job, const Operation& op);

} // namespace nc
