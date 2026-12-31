// Round holes in a model, for drilling and milling.
#pragma once
#include "cad/shapes.hpp"

namespace nc::cad {

struct RoundHole {
    gp_Pnt mouth;               // on the axis, where the full diameter starts
    gp_Dir out;                 // the way the tool comes from
    double diameter{0}, depth{0};
    bool through{false};        // open at both ends
};
// The holes that the picked faces and edges belong to, or all of them when `picked` is empty.
std::vector<RoundHole> roundHoles(const TopoDS_Shape& solid, const std::vector<TopoDS_Shape>& picked = {});

} // namespace nc::cad
