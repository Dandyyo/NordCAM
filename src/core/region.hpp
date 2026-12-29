// Areas in the lathe plane, with robust boolean operations (Clipper2, 1 nm grid).
#pragma once
#include "core/geometry.hpp"
#include <utility>

namespace nc {

using Region = std::vector<Polyline>; // outer loops counter-clockwise, holes clockwise

struct Box { double zMin, zMax, xMin, xMax; };

Region normalized(const Region& r);
Region unite(const Region& a, const Region& b);
Region subtract(const Region& a, const Region& b);
Region intersect(const Region& a, const Region& b);
Region inflate(const Region& r, double distance);
Region rectangle(const Box& b);
std::optional<Box> bounds(const Region& r);
double area(const Region& r);
bool strictlyInside(const Region& r, Point p);

Polyline convexHull(Polyline points);

// Minkowski sum of a region and a convex shape that contains the origin.
Region sweep(const Region& r, const Polyline& convexShape);
// Area covered when a convex shape moves along a path.
Region sweepAlong(const Polyline& path, const Polyline& convexShape);

// Inside-intervals [z0, z1] of the region at height x, sorted by z.
std::vector<std::pair<double, double>> scan(const Region& r, double x);

} // namespace nc
