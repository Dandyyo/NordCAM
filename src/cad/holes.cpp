#include "cad/holes.hpp"
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRep_Tool.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <gp_Ax2.hxx>
#include <gp_Cone.hxx>
#include <gp_Lin.hxx>
#include <gp_Torus.hxx>
#include <algorithm>
#include <bitset>
#include <cmath>
#include <numbers>

namespace nc::cad {

std::vector<Bore> bores(const TopoDS_Shape& solid) {
    struct Wall : Bore { std::vector<gp_Pnt> round; }; // points all the way along the wall
    // Takes another piece of the same hole in, and tells whether it was one.
    const auto absorb = [](Wall& o, const Wall& b) {
        if (std::abs(o.radius - b.radius) >= 1e-5 || !o.axis.IsCoaxial(b.axis, 1e-6, 1e-5)) return false;
        const double k = o.axis.Direction().Dot(b.axis.Direction()) > 0 ? 1 : -1, d = gp_Vec(o.axis.Location(), b.axis.Location()).Dot(gp_Vec(o.axis.Direction()));
        const double lo = std::min(d + k * b.from, d + k * b.to), hi = std::max(d + k * b.from, d + k * b.to);
        if (lo > o.to + 1e-3 || hi < o.from - 1e-3) return false;
        o.from = std::min(o.from, lo);
        o.to = std::max(o.to, hi);
        o.faces.insert(o.faces.end(), b.faces.begin(), b.faces.end());
        o.round.insert(o.round.end(), b.round.begin(), b.round.end());
        return true;
    };
    std::vector<Wall> all;
    for (TopExp_Explorer f(solid, TopAbs_FACE); f.More(); f.Next()) {
        const TopoDS_Face& face = TopoDS::Face(f.Current());
        const BRepAdaptor_Surface s(face);
        if (s.GetType() != GeomAbs_Cylinder) continue;
        const gp_Cylinder c = s.Cylinder();
        // The normal points out of the material, and in a hole that is towards the axis.
        if ((face.Orientation() == TopAbs_REVERSED) != c.Direct()) continue;
        Wall b;
        b.axis = c.Axis();
        b.radius = c.Radius();
        b.from = 1e300;
        b.to = -1e300;
        b.faces = {face};
        for (TopExp_Explorer e(face, TopAbs_EDGE); e.More(); e.Next()) {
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
        const double first = s.FirstUParameter(), last = s.LastUParameter(), middle = (s.FirstVParameter() + s.LastVParameter()) / 2;
        const int steps = std::max(1, static_cast<int>(std::ceil((last - first) * 180 / std::numbers::pi / 2.5)));
        for (int i = 0; i < steps; ++i) b.round.push_back(s.Value(first + (last - first) * (i + 0.5) / steps, middle));
        if (std::ranges::none_of(all, [&](Wall& o) { return absorb(o, b); })) all.push_back(std::move(b));
    }
    for (std::size_t i = 0; i < all.size(); ++i) for (std::size_t k = i + 1; k < all.size();) if (absorb(all[i], all[k])) { all.erase(all.begin() + static_cast<std::ptrdiff_t>(k)); k = i + 1; } else ++k;
    std::vector<Bore> out;
    for (Wall& b : all) {
        std::bitset<72> filled; // of a turn, 5 degrees each
        const gp_Ax2 zero(b.axis.Location(), b.axis.Direction());
        for (const gp_Pnt& p : b.round) {
            const gp_Vec r(zero.Location(), p);
            filled.set(static_cast<std::size_t>(std::floor((std::atan2(r.Dot(gp_Vec(zero.YDirection())), r.Dot(gp_Vec(zero.XDirection()))) / (2 * std::numbers::pi) + 1) * 72)) % 72);
        }
        if (filled.count() > 38) out.push_back(std::move(static_cast<Bore&>(b)));
    }
    return out;
}

RoundHole roundHole(const Bore& b, BRepClass3d_SolidClassifier& inside) {
    const auto at = [&](double t) { return b.axis.Location().Translated(gp_Vec(b.axis.Direction()) * t); };
    const auto open = [&](double t) { inside.Perform(at(t), 1e-6); return inside.State() == TopAbs_OUT; };
    // A drilled hole ends in a point, so the material is looked for behind that. When the hole goes on with a smaller diameter, as
    // under the head of a screw, it is open in the middle, but there is material just inside the wall.
    const gp_Ax2 frame(b.axis.Location(), b.axis.Direction());
    const auto ring = [&](double t) {
        const double r = 0.9 * b.radius;
        for (int i = 0; i < 8; ++i) {
            const double a = (i + 0.5) * std::numbers::pi / 4;
            inside.Perform(at(t).Translated(gp_Vec(frame.XDirection()) * (r * std::cos(a)) + gp_Vec(frame.YDirection()) * (r * std::sin(a))), 1e-6);
            if (inside.State() != TopAbs_OUT) return false;
        }
        return true;
    };
    const auto end = [&](double t, double way) { return open(t + way * (0.8 * b.radius + 0.05)) && ring(t + way * 0.05) && ring(t + way * (0.25 * b.radius + 0.05)); };
    const bool low = end(b.from, -1), high = end(b.to, 1);
    const double rl = std::hypot(at(b.from).X(), at(b.from).Y()), rh = std::hypot(at(b.to).X(), at(b.to).Y());
    // Open at both ends: from the front, or from the outside.
    const bool up = low != high ? high : std::abs(b.axis.Direction().Z()) > 0.5 ? b.axis.Direction().Z() > 0 : rh >= rl;
    return {at(up ? b.to : b.from), up ? b.axis.Direction() : b.axis.Direction().Reversed(), 2 * b.radius, b.to - b.from, low && high};
}

namespace {
// Looks for a chamfer or a rounding that begins where the hole ends.
void findRim(RoundHole& h, const TopoDS_Shape& solid) {
    const gp_Lin axis(h.mouth, h.out);
    for (TopExp_Explorer f(solid, TopAbs_FACE); f.More(); f.Next()) {
        const BRepAdaptor_Surface s(TopoDS::Face(f.Current()));
        if (s.GetType() != GeomAbs_Cone && s.GetType() != GeomAbs_Torus) continue;
        const gp_Ax1 own = s.GetType() == GeomAbs_Cone ? s.Cone().Axis() : s.Torus().Axis();
        if (!own.Direction().IsParallel(h.out, 1e-5) || axis.Distance(own.Location()) > 1e-4) continue;
        double low = 1e300, high = -1e300, inner = 0, outer = 0;
        for (TopExp_Explorer e(f.Current(), TopAbs_EDGE); e.More(); e.Next()) {
            const TopoDS_Edge& edge = TopoDS::Edge(e.Current());
            if (BRep_Tool::Degenerated(edge)) continue;
            const BRepAdaptor_Curve curve(edge);
            for (int i = 0; i <= 8; ++i) {
                const gp_Pnt p = curve.Value(curve.FirstParameter() + (curve.LastParameter() - curve.FirstParameter()) * i / 8);
                const double t = gp_Vec(h.mouth, p).Dot(gp_Vec(h.out)), r = axis.Distance(p);
                if (t < low) { low = t; inner = r; }
                if (t > high) { high = t; outer = r; }
            }
        }
        if (std::abs(low) > 1e-3 || std::abs(inner - h.diameter / 2) > 1e-3 || high < 1e-3 || outer < inner + 1e-3) continue;
        h.rim = high;
        h.rimDiameter = 2 * outer;
        h.rounded = s.GetType() == GeomAbs_Torus;
        return;
    }
}
} // namespace

std::vector<RoundHole> roundHoles(const TopoDS_Shape& solid, const std::vector<TopoDS_Shape>& picked) {
    TopTools_IndexedMapOfShape wanted;
    for (const TopoDS_Shape& p : picked) { TopExp::MapShapes(p, TopAbs_FACE, wanted); TopExp::MapShapes(p, TopAbs_EDGE, wanted); }
    try {
        std::vector<RoundHole> out;
        BRepClass3d_SolidClassifier inside(solid);
        for (const Bore& b : bores(solid)) {
            const auto chosen = [&](const TopoDS_Shape& face) {
                if (wanted.Contains(face)) return true;
                for (TopExp_Explorer e(face, TopAbs_EDGE); e.More(); e.Next()) if (wanted.Contains(e.Current())) return true;
                return false;
            };
            if (picked.empty() || std::ranges::any_of(b.faces, chosen)) { out.push_back(roundHole(b, inside)); findRim(out.back(), solid); }
        }
        return out;
    } catch (const Standard_Failure&) { return {}; }
}

} // namespace nc::cad
