// The way of a turning tool through the air: from the tool change to the cut, from one cut to the next, and out again.
#pragma once
#include "core/tool.hpp"
#include <optional>

namespace nc {

// Where the pieces of a holder pass through the stock. The stock is one half; the other is reached across the centre line.
Region holderOverlap(const Region& pieces, const Polyline& line, const Region& stock);
bool solidHit(const Region& hit); // skin left by the discretisation is not a collision
// Whether the insert or the holder meets something on the way of the programmed tip.
bool wayHits(const Tool& tool, const Polyline& tips, const Region& stock);

// Finds a way that is free. It goes along one axis at a time, because a machine may not keep to a straight line when both
// of them move quickly. It keeps the clearance where there is room for it, and goes closer only where it has to.
class Router {
public:
    // What is in the way: the workpiece as it is there, and the chuck with its jaws.
    Router(const Tool& tool, const Region& stock, const Region& chuck, double clearance);
    // The corners of the way between two places of the programmed tip, without the first place. Nothing when there is none.
    [[nodiscard]] std::optional<Polyline> between(Point from, Point to) const { return search(from, to); }
    // From a tool change, where Z is in place before X comes in from outside. The first point is where X stops then.
    [[nodiscard]] std::optional<Polyline> in(Point to) const { return search({}, to); }
    // Out to where X can go home. The last point is the one it goes from.
    [[nodiscard]] std::optional<Polyline> out(Point from) const;

private:
    struct Zone { Region along, across; double weight; }; // around what is in the way; `across` has the axes swapped
    [[nodiscard]] std::optional<Polyline> search(std::optional<Point> from, Point to) const;
    std::vector<Zone> zones_;   // the first one cannot be entered, and the others cost more
    std::vector<double> z_, x_; // where it can be worth turning
    double top_{0};             // outside everything
};

} // namespace nc
