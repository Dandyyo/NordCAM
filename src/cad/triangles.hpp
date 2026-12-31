// The surface of a model in triangles, for milling directly on it.
#pragma once
#include "cad/shapes.hpp"

namespace nc::cad {

// No further from the model than the tolerance, and seen from the spindle. The faces are numbered as in `faceNumbers`.
Result<ModelMesh> triangles(const TopoDS_Shape& s, const gp_Trsf& toSpindle, double tolerance);
// The numbers of the picked faces of a model, in order. What is not a face of it is left out.
std::vector<int> faceNumbers(const TopoDS_Shape& s, const std::vector<TopoDS_Shape>& picked);
std::vector<TopoDS_Shape> facesOf(const TopoDS_Shape& s, const std::vector<int>& numbers);

} // namespace nc::cad
