// A recipe for holes: each hole gets all its tools at once, from rules instead of numbers. The list of what is going to be made is
// shown before the operations are.
#pragma once
#include "dialogs.hpp"
#include <functional>
#include <vector>

enum class HoleKind { Skip, Drill, Ream, Tap, MillThread, Round };
inline constexpr int kHoleKinds = 6;
QString holeKindName(HoleKind k);

struct HoleRules {
    bool centre{true};          // a centre drill first
    bool chamfer{true};         // and a chamfer at the mouth ..
    double wider{0.5};          // .. this much wider than the hole or the thread, in diameter
    double under{1};            // from the tip of a tap or a reamer to the bottom of the hole
    double past{1};             // how far the full diameter of the drill goes past a hole that goes through
    double peck{3};             // holes deeper than this many diameters are drilled in pecks; 0 = none are
    friend bool operator==(const HoleRules&, const HoleRules&) = default;
};
struct FoundHoles {
    std::vector<HoleGroup> holes;  // those that are wanted
    std::vector<HoleGroup> others; // all those of the same models, to see what is over and under the wanted ones
};
struct HoleWish {               // what is made of the holes in one group that lie in the same way
    HoleGroup holes;
    HoleKind kind{HoleKind::Skip};
    int thread{-1};             // the place in threadSizes()
    double depth{0};            // from the model, or typed when it has none
    std::vector<int> above;     // the wishes for the holes over these, on the same axis
    double under{0};            // how wide those over these are, also when they are not wanted; 0 = there are none
    double inner{0};            // the narrower hole that goes on from the bottom; 0 = none
    bool behind{false};         // the hole over these is narrower, so no tool gets to them
    bool middle{false};         // on the axis of the spindle
};
struct HoleStep {
    int phase{0};               // the order: centre drills, drills, mills, chamfers, and then threads and reamers
    int tool{-1};               // -1: it is missing, or not chosen yet
    nc::Operation op;           // with its places and its tool
    QString text;               // the tool and what it does, or what is missing
    bool needed{true};          // without it nothing is made of this hole
};
using FreshHole = std::function<nc::Operation(nc::Process, int tool)>; // a new process with a tool, as in the process list

std::vector<int> threadsFor(const HoleGroup& g);     // the threads that a hole with this diameter can be for, the most likely one first
std::vector<HoleWish> wishesFor(const FoundHoles& found, const std::vector<nc::Tool>& tools, bool turns); // the first suggestion; `turns`: those in the middle are for the spindle
std::vector<std::vector<HoleStep>> holeSteps(const std::vector<HoleWish>& wishes, const HoleRules& rules, const std::vector<nc::Tool>& tools, const FreshHole& fresh);
// The operations, where holes that are made in the same way share one, and each tool does all of its work before the next one.
std::vector<nc::Operation> holeWork(const std::vector<std::vector<HoleStep>>& steps);
