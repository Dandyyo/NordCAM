#pragma once
#include "core/tool.hpp"
#include <cstdint>

namespace nc {

enum class Process { Rough, Contour, Groove, Thread, Drill, CutOff, Code };
enum class Approach { Outside, Inside, Face };
enum class Side { Main, Sub };

struct Limits { // the machining markers; radius values
    std::optional<double> zStart, zEnd, xMin, xMax;
};

struct Operation {
    int id{0};
    Process process{Process::Rough};
    Approach approach{Approach::Outside};
    Side side{Side::Main};
    int toolId{0};              // index key of the tool in the job
    std::string comment;
    Limits limits;
    double depthOfCut{2.0};
    double finishStock{0.0};
    double xStock{0.0};         // extra, radius
    double zStock{0.0};
    double clearance{2.0};
    double pullOff{0.5};
    bool finishPass{true};
    bool undercuts{false};
    bool css{true};
    double cuttingSpeed{200.0}; // m/min
    double rpm{1000.0};
    double maxRpm{1200.0};
    double feed{0.25};          // mm/rev
    bool coolant{true};
    // Thread
    double threadDiameter{30.0};
    double pitch{1.5};
    double threadDepth{0.92};
    double firstCut{0.25};
    double threadAllowance{0.05};
    int springPasses{1};
    bool threadCycle{true};
    // Drill / cut-off
    double depth{30.0};
    double peck{0.0};
    double cutOffX{0.0};
    // Code
    std::string code;
};

enum class MoveKind { Rapid, Feed, Arc, Thread };
struct Move {
    MoveKind kind{MoveKind::Rapid};
    Point to;                   // programmed tip, local setup frame
    std::optional<Point> center;
    bool ccw{};
    double feed{};
};
struct Toolpath {
    std::vector<Move> moves;
    std::vector<std::string> warnings;
};

// The workpiece as seen in one setup. The chucked end is at negative z and the
// machined face at z = 0, for both spindles; the post mirrors Z for the sub side.
struct Workpiece {
    Region part;
    std::vector<Segment> arcs;  // exact arcs of the part, for G2/G3 recovery
    Region stock;
    [[nodiscard]] Workpiece flipped(double length) const;
};

struct Job {
    std::string name{"PART"};
    int programNumber{1};
    double partLength{100.0};
    Workpiece work;
    std::vector<Tool> tools;
    std::vector<Operation> operations;
};

} // namespace nc
