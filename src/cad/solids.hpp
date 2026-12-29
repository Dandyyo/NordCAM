// The rest of the solid palette: sheets, lofts, sweeps, shells and extraction.
#pragma once
#include "cad/shapes.hpp"

namespace nc::cad {

struct Placed { Profile profile; Plane plane; };

Result<TopoDS_Shape> sphere(const gp_Pnt& centre, double radius);
Result<TopoDS_Shape> loft(const std::vector<Placed>& sections, bool solid);
Result<TopoDS_Shape> sweep(const Placed& section, const Placed& path, bool solid);
Result<TopoDS_Shape> flatSheet(const std::vector<Profile>& loops, const Plane& plane);
Result<TopoDS_Shape> extrudeSheet(const Placed& shape, double length);
Result<TopoDS_Shape> revolveSheet(const Placed& shape, double degrees);
Result<TopoDS_Shape> coons(const std::vector<Placed>& border);          // a patch between edges that meet
Result<TopoDS_Shape> sheetFrom(const std::vector<TopoDS_Shape>& faces);
Result<TopoDS_Shape> stitch(const std::vector<TopoDS_Shape>& sheets);
Result<TopoDS_Shape> extendSheet(const TopoDS_Shape& sheet, double length);
Result<TopoDS_Shape> solidify(const TopoDS_Shape& closedSheet);
Result<TopoDS_Shape> heal(const TopoDS_Shape& s);
Result<std::vector<TopoDS_Shape>> unstitch(const TopoDS_Shape& s);
Result<TopoDS_Shape> shell(const TopoDS_Shape& s, const std::vector<TopoDS_Shape>& openFaces, double thickness);
Result<TopoDS_Shape> offset(const TopoDS_Shape& s, double distance);
// Tilts faces around the H/V plane; the direction out of the mould is D.
Result<TopoDS_Shape> draft(const TopoDS_Shape& s, const std::vector<TopoDS_Shape>& faces, double degrees, const Plane& neutral);
Result<std::vector<TopoDS_Shape>> slice(const TopoDS_Shape& s, const Plane& plane);
Result<std::vector<TopoDS_Shape>> separate(const TopoDS_Shape& s);

struct Hole { Point centre; double radius; };
Result<std::vector<Hole>> holes(const TopoDS_Shape& s, const Plane& plane, double tolerance); // along D
Result<Extracted> silhouette(const TopoDS_Shape& s, const Plane& plane, double tolerance);    // outline seen along D

} // namespace nc::cad
