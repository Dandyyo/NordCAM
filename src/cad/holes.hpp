// Round holes in a model, for drilling and milling.
#pragma once
#include "cad/shapes.hpp"
#include <gp_Ax1.hxx>

class BRepClass3d_SolidClassifier;

namespace nc::cad {

struct RoundHole {
    gp_Pnt mouth;               // on the axis, where the full diameter starts
    gp_Dir out;                 // the way the tool comes from
    double diameter{0}, depth{0};
    bool through{false};        // open at both ends
    double rim{0}, rimDiameter{0}; // a chamfer or a rounding that is drawn over the mouth: its height, and how wide it is at the top
    bool rounded{false};
};
// The faces of one hole with the same diameter all the way. Many programs write it as two halves.
struct Bore {
    gp_Ax1 axis;
    double radius{0}, from{0}, to{0}; // along the axis
    std::vector<TopoDS_Shape> faces;
};
// The end of a slot and the corners of a pocket are round too, but they do not go round more than half a turn.
std::vector<Bore> bores(const TopoDS_Shape& solid);
RoundHole roundHole(const Bore& b, BRepClass3d_SolidClassifier& solid);
// The holes that the picked faces and edges belong to, or all of them when `picked` is empty. They know their rims.
std::vector<RoundHole> roundHoles(const TopoDS_Shape& solid, const std::vector<TopoDS_Shape>& picked = {});

} // namespace nc::cad
