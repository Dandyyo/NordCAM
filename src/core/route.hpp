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
// A tool that reaches in from the front has its holder there, so X can only go home when nothing further out lies in front
// of the tip. This holds also when the measures of the holder are not known.
bool openInFront(Point tip, const Region& solid);

// Finds a way that is free. It goes along one axis at a time, because a machine may not keep to a straight line when both
// of them move quickly. It keeps the clearance where there is room for it, and goes closer only where it has to.
class Router {
public:
    // What is in the way: the workpiece as it is there, and the chuck with its jaws. Behind the workpiece there is always
    // something, also when no chuck is chosen. `fromFront`: the tool reaches in from the front.
    Router(const Tool& tool, const Region& stock, const Region& chuck, double clearance, bool fromFront);
    // The corners of the way between two places of the programmed tip, without the first place. Nothing when there is none.
    [[nodiscard]] std::optional<Polyline> between(Point from, Point to) const { return search(from, to); }
    // From a tool change, where Z is in place before X comes in from outside. The first point is where X stops then.
    [[nodiscard]] std::optional<Polyline> in(Point to) const { return search({}, to); }
    // Out to where X can go home. The last point is the one it goes from.
    [[nodiscard]] std::optional<Polyline> out(Point from) const;

private:
    struct Zone { Region along, across; double weight; }; // around what is in the way; `across` has the axes swapped
    [[nodiscard]] std::optional<Polyline> search(std::optional<Point> from, Point to) const;
    [[nodiscard]] bool scrapes(const Polyline& way) const;
    std::vector<Zone> zones_;   // the first one cannot be entered, and the others cost more; the second one is the surface itself
    std::vector<double> z_, x_; // where it can be worth turning
    double top_{0};             // outside everything
    double back_{0};            // the far end of the workpiece
    double clearance_;
    bool fromFront_;
    bool plungesZ_, plungesX_;  // a grooving insert goes straight in and out between two walls
    Region solid_;
};

} // namespace nc
