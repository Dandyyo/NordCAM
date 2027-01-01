// Chucks and jaws: how the work is held, seen from its own spindle. The chuck
// is at negative Z of the front of the jaws, as for the workpiece.
#pragma once
#include "core/machine.hpp"
#include "core/region.hpp"
#include <algorithm>
#include <optional>

namespace nc {

enum class JawKind { Soft, Hard, SoftHigh, Own, Segment, Drawn };
inline constexpr int kJawKinds = 6, kMaxJaws = 12, kMaxJawSteps = 8;

// A jaw the user has drawn, one file each. It is measured as it is bored: the diameters are where the jaws stood then.
struct JawStep {                // from the front and in, so the steps get smaller
    double depth{20};           // of the bottom of the step, from the front of the jaw
    double diameter{80};        // at the bottom
    double angle{0};            // of the wall, degrees; wider at the front when it is positive
    double radius{0};           // in the corner at the bottom
    friend bool operator==(const JawStep&, const JawStep&) = default;
};
struct JawShape {
    std::string name, comment;
    double length{130}, width{50}, height{50}; // along the radius, across it, and from the chuck to the front
    double inner{50};           // diameter of the inner end, behind the steps
    double endRadius{0};        // of the outer end; 0 = flat
    double noseWidth{0};        // of the inner end; 0 = as wide as the jaw
    double noseAngle{45};       // how fast it gets wider from there, degrees on each side
    double chamfer{0};          // of the outer edge at the front, 45 degrees
    std::vector<JawStep> steps{{}};
    friend bool operator==(const JawShape&, const JawShape&) = default;

    [[nodiscard]] std::string problem() const; // empty when it can be used
    // The jaw from the side as slices from the front and back: depths, the radius of the wall at both, and what is taken off outside.
    struct Slice { double from, to, wallFrom, wallTo, offFrom, offTo; };
    [[nodiscard]] std::vector<Slice> slices() const;
};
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
    double maxRpm{0};           // for this work in these jaws; 0 = not known. It counts also when the chuck is not shown
    std::optional<double> front;    // Z of the front of the jaws
    std::optional<double> diameter; // where the jaws hold the work
    std::optional<double> inner;    // radius to the inner end of the jaws, behind the step
    bool each{false};
    std::vector<JawPlace> places;
    std::optional<JawShape> drawn; // the drawn jaw goes with the part, also when the file is not here
    int holdStep{0};            // the step of it that the work is in
    friend bool operator==(const Chucking&, const Chucking&) = default;

    void fitJaws(double chuckDiameter); // typical measures for this kind
    void useJaw(const JawShape& j, int step);
    [[nodiscard]] const JawShape* shape() const { return jaws == JawKind::Drawn && drawn && drawn->problem().empty() ? &*drawn : nullptr; }
};

struct HeldJaw {
    double angle{0};            // degrees
    double grip{0}, inner{0}, outer{0}; // radii: at the work, behind the step, and at the outer end
    double left{0}, right{0};   // half the sector of a segment, degrees
    double end{0};              // radius of the outer end, 0 = flat
    double shift{0};            // drawn jaws: how far out they stand from where they were bored
    friend bool operator==(const HeldJaw&, const HeldJaw&) = default;
};
struct Held {                   // the chuck in its place
    bool on{false}, segments{false};
    double front{0}, step{0};   // Z of the front, and how deep the step is
    double workRadius{0};       // of the work between the jaws; 0 = the work does not reach them
    double jawWidth{0}, jawHeight{0}, gap{0};
    double diameter{0}, height{0}, bore{0}; // the body
    std::vector<HeldJaw> jaws;
    std::optional<JawShape> drawn;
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
// The fastest this spindle may turn: the lowest of what is known about it, its chuck and how the work is held.
struct RpmLimit {
    enum class By { Nothing, Spindle, Chuck, Clamping } by{By::Nothing};
    double rpm{0};
    [[nodiscard]] bool over(double wanted) const { return by != By::Nothing && wanted > rpm + 0.5; }
    [[nodiscard]] double held(double wanted) const { return by == By::Nothing ? wanted : std::min(wanted, rpm); }
};
RpmLimit rpmLimit(const Machine& machine, const std::array<Chucking, 2>& chucking, int spindle);

} // namespace nc
