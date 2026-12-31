// Dynamic grooving. The middle of the groove is opened first, in thin layers that roll down from one wall and up at the
// other one without touching them. Then every wall and corner is cut by itself, downwards and out along the bottom, with
// arcs that get smaller until the corner is sharp. No cut is thicker than a layer.
#pragma once
#include "core/offset.hpp"
#include "core/region.hpp"

namespace nc {

struct RollSettings {
    double layer{0.5};              // the thickest cut
    double radius{5};               // of the way of the nose centre at the walls
    double pull{0.2};               // how far the tool goes from the work between two cuts
    double top{0};                  // above everything
    double lift{0}, slim{0};        // how much too low the bottom is, and what is kept free at the walls
    bool right{false};              // the first cut goes towards +z
    bool bothWays{true};
    bool openLeft{false}, openRight{false}; // nothing but air on that side
};
// Everything is the way of the nose centre, in the order it is run.
struct RollStep {
    enum class Kind {
        Rapid,  // over what is cut
        Ease,   // a short way to the start of the next cut
        Layer,
        Corner, // a wall or a corner
        Plunge, // `rest` is too narrow to roll in
    } kind;
    Polyline points; // Rapid and Ease: where to go
    Profile way;     // Layer and Corner
    Region rest;
};
// `room` is where the centre of the nose can be without touching the part, and `cut` is where it has something to cut there.
std::vector<RollStep> rollGroove(const Region& cut, const Region& room, const RollSettings& settings);

} // namespace nc
