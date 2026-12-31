#include "cad/holes.hpp"
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRep_Tool.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <algorithm>
#include <cmath>

namespace nc::cad {

std::vector<RoundHole> roundHoles(const TopoDS_Shape& solid, const std::vector<TopoDS_Shape>& picked) {
    struct Bore { gp_Ax1 axis; double radius, from, to; bool wanted; };
    std::vector<Bore> bores;
    TopTools_IndexedMapOfShape wanted;
    for (const TopoDS_Shape& p : picked) { TopExp::MapShapes(p, TopAbs_FACE, wanted); TopExp::MapShapes(p, TopAbs_EDGE, wanted); }
    try {
        for (TopExp_Explorer f(solid, TopAbs_FACE); f.More(); f.Next()) {
            const TopoDS_Face& face = TopoDS::Face(f.Current());
            const BRepAdaptor_Surface s(face);
            if (s.GetType() != GeomAbs_Cylinder) continue;
            const gp_Cylinder c = s.Cylinder();
            // The normal points out of the material, and in a hole that is towards the axis.
            if ((face.Orientation() == TopAbs_REVERSED) != c.Direct()) continue;
            Bore b{c.Axis(), c.Radius(), 1e300, -1e300, picked.empty() || wanted.Contains(face)};
            double turn = std::abs(s.LastUParameter() - s.FirstUParameter());
            for (TopExp_Explorer e(face, TopAbs_EDGE); e.More(); e.Next()) {
                b.wanted = b.wanted || wanted.Contains(e.Current());
                const TopoDS_Edge& edge = TopoDS::Edge(e.Current());
                if (BRep_Tool::Degenerated(edge)) continue;
                const BRepAdaptor_Curve curve(edge);
                for (int i = 0; i <= 16; ++i) {
                    const double t = gp_Vec(b.axis.Location(), curve.Value(curve.FirstParameter() + (curve.LastParameter() - curve.FirstParameter()) * i / 16)).Dot(gp_Vec(b.axis.Direction()));
                    b.from = std::min(b.from, t);
                    b.to = std::max(b.to, t);
                }
            }
            if (b.to - b.from < 1e-6) continue;
            // Many programs write a hole as two halves.
            const auto same = std::ranges::find_if(bores, [&](const Bore& o) { return std::abs(o.radius - b.radius) < 1e-5 && o.axis.IsCoaxial(b.axis, 1e-6, 1e-5); });
            const auto shift = [&](const Bore& o) { return gp_Vec(o.axis.Location(), b.axis.Location()).Dot(gp_Vec(o.axis.Direction())); };
            if (same != bores.end()) {
                const double k = same->axis.Direction().Dot(b.axis.Direction()) > 0 ? 1 : -1, d = shift(*same), lo = std::min(d + k * b.from, d + k * b.to), hi = std::max(d + k * b.from, d + k * b.to);
                if (lo <= same->to + 1e-3 && hi >= same->from - 1e-3) { same->from = std::min(same->from, lo); same->to = std::max(same->to, hi); same->wanted = same->wanted || b.wanted; continue; }
            }
            // A rounded corner of a pocket is not a hole. Half a turn has another half somewhere.
            if (turn < 3.1) continue;
            bores.push_back(b);
        }
        std::vector<RoundHole> out;
        BRepClass3d_SolidClassifier inside(solid);
        for (const Bore& b : bores) {
            if (!b.wanted) continue;
            const auto at = [&](double t) { return b.axis.Location().Translated(gp_Vec(b.axis.Direction()) * t); };
            const auto open = [&](double t) { inside.Perform(at(t), 1e-6); return inside.State() == TopAbs_OUT; };
            // A drilled hole ends in a point, so the material is looked for behind that.
            const double past = 0.8 * b.radius + 0.05;
            const bool low = open(b.from - past), high = open(b.to + past);
            const double rl = std::hypot(at(b.from).X(), at(b.from).Y()), rh = std::hypot(at(b.to).X(), at(b.to).Y());
            // Open at both ends: from the front, or from the outside.
            const bool up = low != high ? high : std::abs(b.axis.Direction().Z()) > 0.5 ? b.axis.Direction().Z() > 0 : rh >= rl;
            out.push_back({at(up ? b.to : b.from), up ? b.axis.Direction() : b.axis.Direction().Reversed(), 2 * b.radius, b.to - b.from, low && high});
        }
        return out;
    } catch (const Standard_Failure&) { return {}; }
}

} // namespace nc::cad
