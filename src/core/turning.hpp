#pragma once
#include "core/operation.hpp"
#include <expected>

namespace nc {

using Error = std::string;

// Region and exact arcs from a closed outline.
Workpiece makeWorkpiece(const std::vector<Profile>& loops, const Region& stock);
Region cylinderStock(double length, double diameter, double bore, double faceAllowance, double extraBack);

std::expected<Toolpath, Error> makeToolpath(const Operation& op, const Tool& tool, const Workpiece& work);

// Replace polyline runs with lines and exact arcs.
Profile fitArcs(const Polyline& points, const std::vector<Segment>& arcs, const std::vector<Point>& corners,
                const std::vector<double>& cornerRadii, double tolerance);

} // namespace nc
