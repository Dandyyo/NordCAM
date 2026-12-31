// Moves a drawn shape sideways. Lines stay lines and arcs stay arcs, so the NC code does too.
#pragma once
#include "core/geometry.hpp"

namespace nc {

double sweepAngle(const Segment& s);            // radians, positive against the clock; 0 for a line
double lengthOf(const Segment& s);
double lengthOf(const Profile& p);
Point pointAt(const Segment& s, double t);      // 0 is the start and 1 is the end
Point directionAt(const Segment& s, double t);  // of length 1
Profile reversed(const Profile& p);
double distanceTo(const Profile& p, Point q);
double signedArea(const Profile& closed);       // positive when it is drawn against the clock

// The part from one length along the shape to another. A closed shape goes on round.
Profile stretch(const Profile& p, double from, double to);
double placeOf(const Profile& p, Point q);      // the length along the shape to the point that is nearest
// A closed shape that starts at the point that is nearest.
Profile startingAt(const Profile& closed, Point q);

std::vector<Point> meetings(const Segment& a, const Segment& b); // where they meet, ends included

// `left` is how far to the left of its own direction, negative to the right. A narrow place can split it, and
// nothing is left where there is no room. Corners are rounded, or run out to a point.
std::vector<Profile> offsetProfile(const Profile& p, double left, bool round = true);

// Finds the arcs in a line of many short pieces, so that the program gets G2 and G3 again.
Profile withArcs(const Polyline& p, double tolerance = 0.004);

} // namespace nc
