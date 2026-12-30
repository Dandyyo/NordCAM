// Chucks and jaws: how the work is held, seen from its own spindle. The chuck
// is at negative Z of the front of the jaws, as for the workpiece.
#pragma once
#include "core/machine.hpp"
#include "core/region.hpp"
#include <optional>

namespace nc {

enum class JawKind { Soft, Hard, SoftHigh, Own, Segment };
inline constexpr int kJawKinds = 5, kMaxJaws = 12;

struct JawPlace {               // a jaw that is placed by itself; without a value it follows the others
    std::optional<double> radius, angle;
    friend bool operator==(const JawPlace&, const JawPlace&) = default;
};
struct Chucking {               // what is chosen for one spindle
    bool on{false};
    std::string chuck;          // id in the machine definition
    JawKind jaws{JawKind::Soft};
    double jawLength{130}, jawWidth{50}, jawHeight{50}; // along the radius, across it, and from the chuck to the front
    int count{3};
    double angle{0};            // of the first jaw, degrees from X+
    double segmentDiameter{304}, segmentGap{3};
    double endRadius{0};        // of the outer end of the jaws, farthest from the work; 0 = flat
    double grip{20};            // how far the work goes into the jaws
    std::optional<double> front;    // Z of the front of the jaws
    std::optional<double> diameter; // where the jaws hold the work
    std::optional<double> inner;    // radius to the inner end of the jaws, behind the step
    bool each{false};
    std::vector<JawPlace> places;
    friend bool operator==(const Chucking&, const Chucking&) = default;

    void fitJaws(double chuckDiameter); // typical measures for this kind
};

struct HeldJaw {
    double angle{0};            // degrees
    double grip{0}, inner{0}, outer{0}; // radii: at the work, behind the step, and at the outer end
    double left{0}, right{0};   // half the sector of a segment, degrees
    double end{0};              // radius of the outer end, 0 = flat
    friend bool operator==(const HeldJaw&, const HeldJaw&) = default;
};
struct Held {                   // the chuck in its place
    bool on{false}, segments{false};
    double front{0}, step{0};   // Z of the front, and how deep the step is
    double workRadius{0};       // of the work between the jaws; 0 = the work does not reach them
    double jawWidth{0}, jawHeight{0}, gap{0};
    double diameter{0}, height{0}, bore{0}; // the body
    std::vector<HeldJaw> jaws;
    friend bool operator==(const Held&, const Held&) = default;

    [[nodiscard]] double back() const { return front - jawHeight - height; } // the spindle nose
    [[nodiscard]] Region body() const;
    // Outline of a jaw as convex pieces: the step and what is behind it. With `spinning` as far out as its corners reach.
    [[nodiscard]] Region jaw(const HeldJaw& j, bool spinning) const;
    // The same jaw seen along the spindle, z across it and x from the axis: an arc round the work at `inner`, and
    // the outer end. Not for segments, which are parts of a ring.
    [[nodiscard]] Polyline across(const HeldJaw& j, double inner) const;
    [[nodiscard]] Region swept() const; // everything it covers when it turns
};
// Places the chuck on the work. Without a chuck type only the jaws are known.
Held hold(const Chucking& c, const ChuckType* type, const Region& stock);

} // namespace nc
