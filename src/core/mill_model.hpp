// Clearing directly on a model: where the tool can be at each height, and what stands there of the stock. The planners in
// mill_area.hpp get their areas from here, one height at a time.
#pragma once
#include "core/mill_area.hpp"
#include "core/relief.hpp"

namespace nc::clearing {

// What is still there of the stock, seen along the tool. It is told what the operation cuts, and that is known exactly.
// What was there before comes from a grid.
class Standing {
public:
    Standing(const Operation& op, const Tool& tool, const Reach& stock, const Machine& machine, const Box& over);
    [[nodiscard]] Region at(double z) const;             // all of it that goes higher than this
    [[nodiscard]] double over(Point p) const;            // the highest of it under the tool, kNothing where there is none
    [[nodiscard]] double highest(const Region& in) const;
    [[nodiscard]] std::optional<Region> reach(double least) const; // where there is stock under the tool, by more than this from the side; nothing when it is not known
    [[nodiscard]] double blur() const { return known_ ? 1.6 * grid_.step : 0; } // walls from before can be this much too thick
    void cut(const Region& centres, double z);           // the centre has been everywhere here
    void follow(const std::vector<Polyline>& lines, double z); // the centre has been along these

private:
    struct Cut { double z; Region centres; std::vector<Polyline> lines; };
    const Milling* mill_;
    const Reach* stock_;
    bool turns_, known_{false};
    Nose nose_;
    Grid grid_;
    std::vector<double> top_;
    std::vector<Cut> cuts_;
    [[nodiscard]] double wide(double up) const; // the radius of the tool this far over its tip
};

// Where the centre of the tool can be. With more than one place it is where it can be at all of them.
class Reachable {
public:
    Reachable(const Operation& op, const Tool& tool, const Reach& stock, const Machine& machine, const Box& over, std::optional<Region> border);
    [[nodiscard]] Region at(double z) const;
    [[nodiscard]] double bottom() const { return bottom_; }  // of what is to be milled
    // The lowest that the tip comes over the stock, whether that is cut there already or not: the heights are then the same in
    // rest milling. Nothing when it does not come there.
    [[nodiscard]] std::optional<double> lowest(const Standing& stock, double least) const;
    [[nodiscard]] double top() const { return top_; }
    [[nodiscard]] const std::vector<double>& flats() const { return flats_; } // the heights of the level places, from the top
    [[nodiscard]] const std::optional<Region>& asked() const { return asked_; } // over the faces that are chosen, and in front of walls
    [[nodiscard]] bool found() const { return found_; }

private:
    struct Place { Relief relief; std::vector<double> heights; };
    std::vector<Place> places_;
    Grid grid_;
    double floor_{0}, bottom_{0}, top_{0};
    bool found_{false};
    std::optional<Region> limit_, asked_;
    Region beside_; // next to the walls that are chosen
    std::vector<double> flats_;
};

// The heights of the deep cuts from `top` to `bottom`, no deeper than `most` each and no more of them than it takes. They
// lie on level places where they can, because what is left over a level place has to be cut once more.
std::vector<double> deepCuts(double top, double bottom, double most, const std::vector<double>& flats);
// From one deep cut and up to the one above it: the level places and the steps on what leans. All of it is then cut with the
// side of the tool, and never deeper than the deep one.
std::vector<double> heightsUp(double deep, double above, const std::vector<double>& flats, double step);

} // namespace nc::clearing
