// How short a milling tool or a drill can be held. A short tool vibrates less.
#pragma once
#include "core/operation.hpp"

namespace nc {
class Solid;

inline constexpr double kHolderAir = 1; // what has to be free around the holder, and in front of it

// The shortest it can reach from the holder to the tip for this path, with the air; 0 when it is not known.
// Only the holder and its mount are looked at, not the shank, the milling head or the chuck. The flutes of a drill are not known. Nothing is told when the C axis
// turns under a tool on the side of the part.
double stickOut(const Operation& op, const Tool& tool, const Toolpath& path, const Solid& stock);
double stickOut(const Tool& drill, const Toolpath& path, const Region& stock); // on the centre line

} // namespace nc
