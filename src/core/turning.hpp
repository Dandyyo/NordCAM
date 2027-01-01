#pragma once
#include "core/operation.hpp"
#include <expected>

namespace nc {

using Error = std::string;

// Region and exact arcs from a closed outline.
Workpiece makeWorkpiece(const std::vector<Profile>& loops, const Region& stock);
Region cylinderStock(double length, double diameter, double bore, double faceAllowance, double extraBack);

// The corners of the way in to the first cut, without the place where the cut starts, and of the way out from the last one.
std::array<std::vector<Point>, 2> waysOf(const Toolpath& path);
// `chuck` is what the quick moves go around besides the workpiece. Without `around` they do not go around anything: what is
// in the way is cut at the feed.
std::expected<Toolpath, Error> makeToolpath(const Operation& op, const Tool& tool, const Workpiece& work, const Region& chuck = {}, bool around = true);
std::vector<double> threadCuts(const Operation& op);   // how deep each cut of a thread goes, in radius
double threadRunIn(const Operation& op);               // how far in front of the thread the first start begins
double mostFeed(const Operation& op, const Tool& tool); // per turn; more looks mistyped. 0 where nothing is known
std::vector<std::string> doubts(const Operation& op, const Tool& tool); // numbers that look mistyped

// Replace polyline runs with lines and exact arcs.
Profile fitArcs(const Polyline& points, const std::vector<Segment>& arcs, const std::vector<Point>& corners,
                const std::vector<double>& cornerRadii, double tolerance);

// The lines a turning tool follows on a finished part, from the front face backwards: the outside with
// the front face, and the hole when the part has one. The face at the back is left out.
struct TurnLines { Profile outside, inside; };
TurnLines turnLines(const Region& part, const std::vector<Segment>& arcs);

} // namespace nc
