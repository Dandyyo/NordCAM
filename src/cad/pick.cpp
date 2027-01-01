#include "cad/pick.hpp"
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepBndLib.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepGProp.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <GCPnts_AbscissaPoint.hxx>
#include <GProp_GProps.hxx>
#include <Geom2d_Curve.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Vertex.hxx>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <set>
#include <tuple>

namespace nc::cad {
namespace {
constexpr double kDegree = std::numbers::pi / 180, kLevel = 1e-3;
const gp_Dir kFront(0, 0, 1);

Pieces each(const TopTools_IndexedMapOfShape& m) { Pieces out; for (int i = 1; i <= m.Extent(); ++i) out.push_back(m(i)); return out; }
std::vector<gp_Pnt> cornersOf(const Pieces& shapes) {
    TopTools_IndexedMapOfShape all;
    for (const TopoDS_Shape& s : shapes) TopExp::MapShapes(s, TopAbs_VERTEX, all);
    std::vector<gp_Pnt> out;
    for (const TopoDS_Shape& v : each(all)) out.push_back(BRep_Tool::Pnt(TopoDS::Vertex(v)));
    return out;
}

struct Middle { gp_Pnt at; gp_Dir out, into; }; // of an edge: straight out of the face there, and along the face away from the edge
std::optional<Middle> middle(const TopoDS_Edge& e, const TopoDS_Face& f) {
    if (BRep_Tool::Degenerated(e)) return {};
    for (TopExp_Explorer x(f, TopAbs_EDGE); x.More(); x.Next()) {
        if (!x.Current().IsSame(e)) continue;
        const TopoDS_Edge mine = TopoDS::Edge(x.Current()); // the way it runs in this face
        double a = 0, b = 0;
        const Handle(Geom2d_Curve) c = BRep_Tool::CurveOnSurface(mine, f, a, b);
        if (c.IsNull()) return {};
        const BRepAdaptor_Surface s(f, false);
        const double t = a + 0.4871 * (b - a); // not in the very middle, where something may be symmetric
        const gp_Pnt2d uv = c->Value(t);
        gp_Pnt p;
        gp_Vec du, dv, along;
        s.D1(uv.X(), uv.Y(), p, du, dv);
        gp_Vec n = du.Crossed(dv);
        if (n.Magnitude() < 1e-12) return {};
        if (f.Orientation() == TopAbs_REVERSED) n.Reverse();
        BRepAdaptor_Curve(mine).D1(t, p, along);
        if (along.Magnitude() < 1e-12) return {};
        if (mine.Orientation() == TopAbs_REVERSED) along.Reverse();
        return Middle{p, gp_Dir(n), gp_Dir(n.Crossed(along))}; // the face is to the left of its edges
    }
    return {};
}
bool flat(const TopoDS_Shape& f) { return BRepAdaptor_Surface(TopoDS::Face(f), false).GetType() == GeomAbs_Plane; }
gp_Dir outOf(const TopoDS_Shape& f) { // a flat face
    gp_Dir n = BRepAdaptor_Surface(TopoDS::Face(f), false).Plane().Axis().Direction();
    if (!BRepAdaptor_Surface(TopoDS::Face(f), false).Plane().Direct()) n.Reverse();
    if (f.Orientation() == TopAbs_REVERSED) n.Reverse();
    return n;
}
gp_Pnt onFace(const TopoDS_Shape& f) { GProp_GProps g; BRepGProp::SurfaceProperties(f, g); return g.CentreOfMass(); }
// How far out a flat face is.
double level(const TopoDS_Shape& f, const gp_Dir& out) { return gp_Vec(gp_Pnt(0, 0, 0), BRepAdaptor_Surface(TopoDS::Face(f), false).Plane().Location()).Dot(gp_Vec(out)); }
bool sameSet(const Pieces& a, const Pieces& b) { return a.size() == b.size() && std::ranges::all_of(a, [&](const TopoDS_Shape& s) { return std::ranges::any_of(b, [&](const TopoDS_Shape& o) { return o.IsSame(s); }); }); }
// The part of a turn that a face goes round its own axis.
double turnOf(const BRepAdaptor_Surface& s) { return std::abs(s.LastUParameter() - s.FirstUParameter()); }
struct Rounding { double radius{0}; bool inside{false}; };
// The radius of a face that rounds a corner; not one that goes all the way round.
std::optional<Rounding> rounding(const TopoDS_Shape& f) {
    const BRepAdaptor_Surface s(TopoDS::Face(f));
    const bool turned = f.Orientation() == TopAbs_REVERSED;
    if (s.GetType() == GeomAbs_Cylinder && turnOf(s) < std::numbers::pi + 0.05) return Rounding{s.Cylinder().Radius(), turned == s.Cylinder().Direct()};
    if (s.GetType() == GeomAbs_Torus) {
        const gp_Torus t = s.Torus();
        return Rounding{t.MinorRadius(), turned == t.Direct()};
    }
    if (s.GetType() == GeomAbs_Sphere && turnOf(s) < std::numbers::pi + 0.05) return Rounding{s.Sphere().Radius(), turned == s.Sphere().Direct()};
    return {};
}
bool aroundSpindle(const gp_Ax1& a) { return std::abs(std::abs(a.Direction().Z()) - 1) < 1e-9 && std::hypot(a.Location().X(), a.Location().Y()) < 1e-4; }
double lengthOf(const TopoDS_Edge& e) { const BRepAdaptor_Curve c(e); return std::abs(c.LastParameter() - c.FirstParameter()) < 1e7 ? GCPnts_AbscissaPoint::Length(c) : 0; }
gp_Pnt halfway(const TopoDS_Edge& e) { const BRepAdaptor_Curve c(e); return c.Value((c.FirstParameter() + c.LastParameter()) / 2); }
// Whether all of an edge lies at one height.
bool across(const TopoDS_Edge& e, const gp_Dir& way, double height) {
    if (BRep_Tool::Degenerated(e)) return false;
    const BRepAdaptor_Curve c(e);
    const int n = c.GetType() == GeomAbs_Line ? 1 : 6;
    for (int i = 0; i <= n; ++i) if (std::abs(gp_Vec(gp_Pnt(0, 0, 0), c.Value(c.FirstParameter() + (c.LastParameter() - c.FirstParameter()) * i / n)).Dot(gp_Vec(way)) - height) > kLevel) return false;
    return true;
}
double heightOf(const TopoDS_Edge& e, const gp_Dir& way) { return gp_Vec(gp_Pnt(0, 0, 0), halfway(e)).Dot(gp_Vec(way)); }
// The way an edge leaves one of its corners.
gp_Vec leaves(const TopoDS_Edge& e, const gp_Pnt& corner) {
    const BRepAdaptor_Curve c(e);
    const bool last = c.Value(c.LastParameter()).SquareDistance(corner) < c.Value(c.FirstParameter()).SquareDistance(corner);
    gp_Pnt p;
    gp_Vec v;
    c.D1(last ? c.LastParameter() : c.FirstParameter(), p, v);
    if (last) v.Reverse();
    return v.Magnitude() > 1e-12 ? v.Normalized() : v;
}
} // namespace

PartMap::PartMap(const TopoDS_Shape& shape) : shape_(shape) {
    TopExp::MapShapes(shape, TopAbs_FACE, faces_);
    TopExp::MapShapes(shape, TopAbs_EDGE, edges_);
    all_ = each(faces_);
    TopExp::MapShapesAndAncestors(shape, TopAbs_EDGE, TopAbs_FACE, edgeFaces_);
    TopExp::MapShapesAndAncestors(shape, TopAbs_VERTEX, TopAbs_EDGE, vertexEdges_);
    try { bores_ = bores(shape); } catch (const Standard_Failure&) {}
    for (const Bore& b : bores_) {
        const int n = static_cast<int>(holes_.size());
        Pieces& all = holes_.emplace_back();
        for (const TopoDS_Shape& f : b.faces) if (boreOfFace_.emplace(faces_.FindIndex(f), n).second) all.push_back(f);
        // The point the drill leaves.
        for (std::size_t i = 0, walls = all.size(); i < walls; ++i) for (TopExp_Explorer e(all[i], TopAbs_EDGE); e.More(); e.Next())
            for (const TopoDS_Shape& f : edgeFaces_.FindFromKey(e.Current())) {
                const BRepAdaptor_Surface s(TopoDS::Face(f));
                if (s.GetType() != GeomAbs_Cone || !s.Cone().Axis().IsCoaxial(b.axis, 1e-6, 1e-5)) continue;
                const bool point = std::ranges::any_of(cornersOf({f}), [&](const gp_Pnt& p) { return p.Distance(s.Cone().Apex()) < 1e-5; });
                if (point && boreOfFace_.emplace(faces_.FindIndex(f), n).second) all.push_back(f);
            }
    }
}

PartMap::Bend PartMap::bend(int edge) const {
    if (const auto known = bends_.find(edge); known != bends_.end()) return known->second;
    const TopoDS_Edge& e = TopoDS::Edge(edges_(edge));
    const TopTools_ListOfShape& f = edgeFaces_.FindFromKey(e);
    Bend out = Bend::Open;
    if (f.Extent() == 2) {
        if (f.First().IsSame(f.Last())) out = Bend::Smooth; // the seam of a cylinder
        else if (const auto a = middle(e, TopoDS::Face(f.First())), b = middle(e, TopoDS::Face(f.Last())); a && b)
            out = a->out.Angle(b->out) < 2 * kDegree ? Bend::Smooth : a->into.Dot(b->out) < 0 ? Bend::Convex : Bend::Concave;
    }
    return bends_[edge] = out;
}
int PartMap::holeOf(const TopoDS_Shape& p) const {
    const auto of = [&](const TopoDS_Shape& f) { const auto i = boreOfFace_.find(faces_.FindIndex(f)); return i == boreOfFace_.end() ? -1 : i->second; };
    if (p.ShapeType() == TopAbs_FACE) return of(p);
    if (p.ShapeType() != TopAbs_EDGE || !edgeFaces_.Contains(p)) return -1;
    // The circle where a hole becomes wider belongs to the smaller one.
    int best = -1;
    for (const TopoDS_Shape& f : edgeFaces_.FindFromKey(p)) if (const int k = of(f); k >= 0 && (best < 0 || bores_[static_cast<std::size_t>(k)].radius < bores_[static_cast<std::size_t>(best)].radius)) best = k;
    return best;
}
Pieces PartMap::hole(const TopoDS_Shape& p) const { const int k = holeOf(p); return k < 0 ? Pieces{} : holes_[static_cast<std::size_t>(k)]; }
double PartMap::holeDiameter(const TopoDS_Shape& p) const { const int k = holeOf(p); return k < 0 ? 0 : 2 * bores_[static_cast<std::size_t>(k)].radius; }
const RoundHole& PartMap::asHole(int bore) const {
    if (const auto known = known_.find(bore); known != known_.end()) return known->second;
    if (!inside_) inside_ = std::make_shared<BRepClass3d_SolidClassifier>(shape_); // slow to make
    return known_[bore] = roundHole(bores_[static_cast<std::size_t>(bore)], *inside_);
}
std::vector<int> PartMap::likeHoles(int bore, bool depth) const {
    const auto of = [&](int k) -> const Bore& { return bores_[static_cast<std::size_t>(k)]; };
    const auto lean = [](const Bore& b) { return std::abs(b.axis.Direction().Z()); }; // holes around the part are alike at every angle
    std::vector<int> out;
    for (int k = 0; k < static_cast<int>(bores_.size()); ++k)
        if (std::abs(of(k).radius - of(bore).radius) < 5e-4 && std::abs(lean(of(k)) - lean(of(bore))) < 1e-4 && (!depth || std::abs((of(k).to - of(k).from) - (of(bore).to - of(bore).from)) < 0.01)) out.push_back(k);
    return out;
}
Pieces PartMap::piecesOf(const std::vector<int>& which) const {
    Pieces out;
    for (const int k : which) out.insert(out.end(), holes_[static_cast<std::size_t>(k)].begin(), holes_[static_cast<std::size_t>(k)].end());
    return out;
}
template <class Cross> Pieces PartMap::flood(const TopoDS_Shape& from, Cross cross) const {
    Pieces out{from};
    std::set<int> been{faces_.FindIndex(from)};
    for (std::size_t i = 0; i < out.size(); ++i) for (TopExp_Explorer e(out[i], TopAbs_EDGE); e.More(); e.Next())
        for (const TopoDS_Shape& f : edgeFaces_.FindFromKey(e.Current())) {
            const int n = faces_.FindIndex(f);
            if (!been.contains(n) && cross(bend(edges_.FindIndex(e.Current())), out[i], f)) { been.insert(n); out.push_back(f); }
        }
    return out;
}

// Goes from edge to edge, at one height or else where they run smoothly into each other.
Pieces PartMap::walk(const TopoDS_Edge& from, const std::optional<gp_Dir>& way, bool& closed) const {
    closed = false;
    TopoDS_Vertex a, b;
    TopExp::Vertices(from, a, b);
    if (a.IsNull() || b.IsNull()) return {from};
    if (a.IsSame(b)) { closed = true; return {from}; }
    const double height = way ? heightOf(from, *way) : 0;
    std::set<int> been{edges_.FindIndex(from)};
    const auto next = [&](const TopoDS_Edge& at, const TopoDS_Vertex& corner) {
        TopoDS_Edge best;
        double most = -2;
        const gp_Pnt p = BRep_Tool::Pnt(corner);
        const gp_Vec here = leaves(at, p);
        for (const TopoDS_Shape& s : vertexEdges_.FindFromKey(corner)) {
            const TopoDS_Edge& e = TopoDS::Edge(s);
            if (been.contains(edges_.FindIndex(e)) || BRep_Tool::Degenerated(e) || (way && !across(e, *way, height))) continue;
            double score = -here.Dot(leaves(e, p)); // 1 is straight on
            if (!way && score < std::cos(2 * kDegree)) continue;
            // Along the same flat face, when there is a choice.
            if (way) for (const TopoDS_Shape& f : edgeFaces_.FindFromKey(at)) for (const TopoDS_Shape& g : edgeFaces_.FindFromKey(e)) if (f.IsSame(g) && flat(f) && outOf(f).IsParallel(*way, 1e-6)) score += 10;
            if (score > most) { most = score; best = e; }
        }
        return best;
    };
    Pieces out{from};
    const auto go = [&](TopoDS_Edge at, TopoDS_Vertex corner, const TopoDS_Vertex& goal) {
        Pieces found;
        while (true) {
            const TopoDS_Edge e = next(at, corner);
            if (e.IsNull()) return found;
            been.insert(edges_.FindIndex(e));
            found.push_back(e);
            TopoDS_Vertex u, v;
            TopExp::Vertices(e, u, v);
            if (u.IsNull() || v.IsNull()) return found;
            corner = u.IsSame(corner) ? v : u;
            at = e;
            if (corner.IsSame(goal)) { closed = true; return found; }
        }
    };
    const Pieces on = go(from, b, a);
    out.insert(out.end(), on.begin(), on.end());
    if (!closed) { const Pieces back = go(from, a, b); out.insert(out.begin(), back.rbegin(), back.rend()); closed = false; }
    return out;
}
Pieces PartMap::outline(const TopoDS_Shape& edge, const std::vector<gp_Dir>& ways) const {
    if (edge.IsNull() || edge.ShapeType() != TopAbs_EDGE || !edges_.Contains(edge)) return {};
    try {
        const TopoDS_Edge& e = TopoDS::Edge(edges_(edges_.FindIndex(edge)));
        if (BRep_Tool::Degenerated(e)) return {};
        Pieces open;
        bool closed = false;
        for (const gp_Dir& w : ways) {
            if (!across(e, w, heightOf(e, w))) continue;
            Pieces p = walk(e, w, closed);
            if (closed) return p;
            if (p.size() > open.size()) open = std::move(p);
        }
        // Round a flat face that looks another way.
        Pieces best;
        double most = -1;
        for (const TopoDS_Shape& f : edgeFaces_.FindFromKey(e)) {
            if (!flat(f)) continue;
            const double towards = ways.empty() ? 0 : std::abs(outOf(f).Dot(ways.front()));
            if (towards <= most) continue;
            for (TopExp_Explorer w(f, TopAbs_WIRE); w.More(); w.Next()) {
                Pieces p;
                bool here = false;
                for (TopExp_Explorer x(w.Current(), TopAbs_EDGE); x.More(); x.Next()) { p.push_back(x.Current()); here = here || x.Current().IsSame(e); }
                if (here) { best = std::move(p); most = towards; }
            }
        }
        if (open.size() > 1) return open;
        if (!best.empty()) return best;
        return walk(e, {}, closed);
    } catch (const Standard_Failure&) { return {edge}; }
}
TopoDS_Shape PartMap::nearestEdge(const TopoDS_Shape& face, const gp_Pnt& to) const {
    TopoDS_Shape best;
    double least = 1e300;
    try {
        const TopoDS_Vertex v = BRepBuilderAPI_MakeVertex(to).Vertex();
        for (TopExp_Explorer e(face, TopAbs_EDGE); e.More(); e.Next()) {
            const TopoDS_Edge& edge = TopoDS::Edge(e.Current());
            const TopTools_ListOfShape& f = edgeFaces_.FindFromKey(edge);
            if (BRep_Tool::Degenerated(edge) || (f.Extent() == 2 && f.First().IsSame(f.Last()))) continue;
            const BRepExtrema_DistShapeShape d(v, edge);
            if (d.IsDone() && d.Value() < least) { least = d.Value(); best = edge; }
        }
    } catch (const Standard_Failure&) {}
    return best;
}

std::vector<Group> PartMap::around(const Pieces& p, const std::vector<gp_Dir>& ways) const {
    std::vector<Group> out;
    if (p.empty()) return out;
    const auto add = [&](Together how, Pieces all, int count = 0) {
        if (all.size() < 2 && how != Together::Outline) return;
        if (all.empty() || sameSet(all, p) || std::ranges::any_of(out, [&](const Group& g) { return sameSet(g.shapes, all); })) return;
        const int n = count ? count : static_cast<int>(all.size());
        out.push_back({how, std::move(all), n});
    };
    try {
        const TopoDS_Shape& first = p.front();
        if (first.ShapeType() == TopAbs_EDGE && edges_.Contains(first)) {
            const int k = holeOf(first);
            const BRepAdaptor_Curve c(TopoDS::Edge(first));
            if (k >= 0 && c.GetType() == GeomAbs_Circle) { // the same circle of holes that are alike
                // Which end of the hole it is at: the one at the front or the outside of the part, or the other.
                const auto high = [&](int hole, const TopoDS_Shape& e) {
                    const Bore& h = bores_[static_cast<std::size_t>(hole)];
                    const auto outward = [&](double t) { const gp_Pnt q = h.axis.Location().Translated(gp_Vec(h.axis.Direction()) * t); return std::abs(h.axis.Direction().Z()) > 0.5 ? q.Z() : std::hypot(q.X(), q.Y()); };
                    const double at = gp_Vec(h.axis.Location(), BRepAdaptor_Curve(TopoDS::Edge(e)).Circle().Location()).Dot(gp_Vec(h.axis.Direction()));
                    return (outward(h.to) >= outward(h.from)) == (at > (h.from + h.to) / 2);
                };
                const Bend sharp = bend(edges_.FindIndex(first));
                const bool top = high(k, first);
                Pieces all;
                const auto like = likeHoles(k, true);
                if (like.size() > 1) for (const int h : like) {
                    Pieces here;
                    for (const TopoDS_Shape& f : bores_[static_cast<std::size_t>(h)].faces) for (TopExp_Explorer e(f, TopAbs_EDGE); e.More(); e.Next()) {
                        const TopoDS_Edge& o = TopoDS::Edge(e.Current());
                        if (BRep_Tool::Degenerated(o) || BRepAdaptor_Curve(o).GetType() != GeomAbs_Circle || bend(edges_.FindIndex(o)) != sharp) continue;
                        if (std::ranges::none_of(here, [&](const TopoDS_Shape& s) { return s.IsSame(o); })) here.push_back(o);
                    }
                    // A blind hole has one mouth, whichever side it is drilled from. One that goes through has two.
                    const auto up = std::ranges::count_if(here, [&](const TopoDS_Shape& e) { return high(h, e); });
                    for (const TopoDS_Shape& e : here) if (up == 0 || up == std::ssize(here) || high(h, e) == top) all.push_back(e);
                }
                add(Together::LikeHoles, std::move(all), static_cast<int>(like.size()));
            }
            add(Together::Outline, outline(first, ways));
            bool closed = false;
            add(Together::Chain, walk(TopoDS::Edge(first), {}, closed));
            return out;
        }
        if (first.ShapeType() != TopAbs_FACE || !faces_.Contains(first)) return out;
        const int k = holeOf(first);
        if (k >= 0) {
            const auto like = likeHoles(k, true), all = likeHoles(k, false);
            if (like.size() > 1) add(Together::LikeHoles, piecesOf(like), static_cast<int>(like.size()));
            if (all.size() > 1) add(Together::SameDiameter, piecesOf(all), static_cast<int>(all.size()));
        }
        const auto round = rounding(first);
        add(Together::Smooth, flood(first, [](Bend b, const TopoDS_Shape&, const TopoDS_Shape&) { return b == Bend::Smooth; }));
        // Everything inside the sharp corners: a rounding at the top edge is on the way out.
        add(Together::Pocket, flood(first, [](Bend b, const TopoDS_Shape&, const TopoDS_Shape& to) { if (b == Bend::Concave) return true; if (b != Bend::Smooth) return false; const auto r = rounding(to); return !r || r->inside; }));
        if (flat(first)) {
            const gp_Dir n = outOf(first);
            const double at = level(first, n);
            Pieces all;
            for (const TopoDS_Shape& f : all_) if (flat(f) && outOf(f).IsEqual(n, 1e-4) && std::abs(level(f, n) - at) < kLevel) all.push_back(f);
            add(Together::Level, std::move(all));
        }
        if (round) {
            Pieces all;
            for (const TopoDS_Shape& f : all_) if (const auto r = rounding(f); r && r->inside == round->inside && std::abs(r->radius - round->radius) < 1e-3) all.push_back(f);
            add(Together::SameRadius, std::move(all));
        }
    } catch (const Standard_Failure&) {}
    return out;
}

What PartMap::what(const Pieces& p) const {
    What w;
    if (p.empty()) return w;
    w.count = static_cast<int>(p.size());
    const TopoDS_Shape& first = p.front();
    try {
        if (first.ShapeType() == TopAbs_VERTEX) { w.form = Form::Corner; w.at = BRep_Tool::Pnt(TopoDS::Vertex(first)); return w; }
        if (first.ShapeType() == TopAbs_EDGE) {
            const TopoDS_Edge& e = TopoDS::Edge(first);
            w.at = halfway(e);
            double all = 0;
            for (const TopoDS_Shape& s : p) all += lengthOf(TopoDS::Edge(s));
            w.length = all;
            const BRepAdaptor_Curve c(e);
            const bool whole = c.GetType() == GeomAbs_Circle && std::abs(c.LastParameter() - c.FirstParameter()) > 2 * std::numbers::pi - 1e-6;
            if (p.size() > 1) {
                w.form = Form::Outline;
                std::map<int, int> ends, line; // the corners, and which line each of them is on
                for (const TopoDS_Shape& s : p) {
                    TopoDS_Vertex a, b;
                    TopExp::Vertices(TopoDS::Edge(s), a, b);
                    const int i = vertexEdges_.FindIndex(a), k = vertexEdges_.FindIndex(b);
                    ++ends[i];
                    ++ends[k];
                    line.try_emplace(i, i);
                    line.try_emplace(k, k);
                    if (const int from = line[k], to = line[i]; from != to) for (auto& [v, l] : line) if (l == from) l = to;
                }
                std::set<int> lines;
                for (const auto& [v, l] : line) lines.insert(l);
                w.loops = static_cast<int>(lines.size());
                w.closed = std::ranges::all_of(ends, [](const auto& n) { return n.second == 2; });
                return w;
            }
            w.closed = whole;
            if (c.GetType() == GeomAbs_Circle) {
                w.form = whole ? Form::Circle : Form::Arc;
                (whole ? w.diameter : w.radius) = c.Circle().Radius() * (whole ? 2 : 1);
                w.turned = aroundSpindle(c.Circle().Axis());
                if (whole) w.at = c.Circle().Location();
            } else w.form = c.GetType() == GeomAbs_Line ? Form::Line : Form::Curve;
            return w;
        }
        if (first.ShapeType() != TopAbs_FACE) { w.form = Form::Model; return w; }
        if (const int k = holeOf(first); k >= 0 && std::ranges::all_of(p, [&](const TopoDS_Shape& f) { return holeOf(f) == k; })) {
            const RoundHole& h = asHole(k);
            w.form = Form::Hole;
            w.diameter = h.diameter;
            w.length = h.depth;
            w.through = h.through;
            w.inside = true;
            w.at = h.mouth;
            w.way = h.out;
            w.turned = aroundSpindle(bores_[static_cast<std::size_t>(k)].axis);
            return w;
        }
        const BRepAdaptor_Surface s(TopoDS::Face(first));
        w.at = onFace(first);
        Bnd_Box box;
        BRepBndLib::AddOptimal(first, box, false, false);
        const auto along = [&](const gp_Ax1& a) { // how long it is along its own axis
            double lo = 1e300, hi = -1e300;
            for (TopExp_Explorer e(first, TopAbs_EDGE); e.More(); e.Next()) {
                const TopoDS_Edge& edge = TopoDS::Edge(e.Current());
                if (BRep_Tool::Degenerated(edge)) continue;
                const BRepAdaptor_Curve c(edge);
                for (int i = 0; i <= 8; ++i) { const double t = gp_Vec(a.Location(), c.Value(c.FirstParameter() + (c.LastParameter() - c.FirstParameter()) * i / 8)).Dot(gp_Vec(a.Direction())); lo = std::min(lo, t); hi = std::max(hi, t); }
            }
            return std::max(0.0, hi - lo);
        };
        const auto round = rounding(first);
        switch (s.GetType()) {
        case GeomAbs_Plane: w.form = Form::Flat; w.way = outOf(first); w.angle = w.way.Angle(kFront) / kDegree; break;
        case GeomAbs_Cylinder:
            w.turned = aroundSpindle(s.Cylinder().Axis());
            w.inside = (first.Orientation() == TopAbs_REVERSED) == s.Cylinder().Direct();
            w.form = round && !w.turned ? Form::Fillet : Form::Round;
            (w.form == Form::Fillet ? w.radius : w.diameter) = s.Cylinder().Radius() * (w.form == Form::Fillet ? 1 : 2);
            w.length = along(s.Cylinder().Axis());
            break;
        case GeomAbs_Cone:
            w.form = Form::Cone;
            w.turned = aroundSpindle(s.Cone().Axis());
            w.inside = (first.Orientation() == TopAbs_REVERSED) == s.Cone().Direct();
            w.angle = std::abs(s.Cone().SemiAngle()) / kDegree;
            w.length = along(s.Cone().Axis());
            break;
        case GeomAbs_Torus: w.form = Form::Fillet; w.radius = s.Torus().MinorRadius(); w.inside = round && round->inside; w.turned = aroundSpindle(s.Torus().Axis()); break;
        case GeomAbs_Sphere: w.form = Form::Ball; w.radius = s.Sphere().Radius(); w.inside = round && round->inside; break;
        default: w.form = Form::Free;
        }
    } catch (const Standard_Failure&) {}
    return w;
}

std::vector<PartMap::Found> PartMap::found() const {
    std::vector<Found> out;
    std::vector<bool> done(bores_.size(), false);
    for (int k = 0; k < static_cast<int>(bores_.size()); ++k) {
        if (done[static_cast<std::size_t>(k)]) continue;
        Found f{what(holes_[static_cast<std::size_t>(k)]), {}};
        for (const int o : likeHoles(k, true)) if (!done[static_cast<std::size_t>(o)]) { done[static_cast<std::size_t>(o)] = true; f.each.push_back(holes_[static_cast<std::size_t>(o)]); }
        out.push_back(std::move(f));
    }
    // The other faces: those that look alike are one line.
    std::map<std::tuple<int, long long, long long, long long, long long, int>, std::size_t> known;
    const auto part = [](double v, double k = 1000) { return std::llround(v * k); };
    for (int i = 1; i <= faces_.Extent(); ++i) {
        if (boreOfFace_.contains(i)) continue;
        const TopoDS_Shape& f = faces_(i);
        const What w = what({f});
        std::tuple<int, long long, long long, long long, long long, int> key{static_cast<int>(w.form), 0, 0, 0, 0, w.inside + 2 * w.turned};
        if (w.form == Form::Flat) { std::get<1>(key) = part(level(f, w.way), 200); std::get<2>(key) = part(w.way.X()); std::get<3>(key) = part(w.way.Y()); std::get<4>(key) = part(w.way.Z()); }
        else { std::get<1>(key) = part(w.diameter.value_or(0)); std::get<2>(key) = part(w.radius.value_or(0)); std::get<3>(key) = part(w.angle.value_or(0)); }
        if (const auto [it, fresh] = known.emplace(key, out.size()); fresh) out.push_back({w, {{f}}}); else out[it->second].each.push_back({f});
    }
    // Holes by diameter, flat faces from the front and back, and the round ones by size.
    std::ranges::stable_sort(out, [](const Found& a, const Found& b) {
        const auto rank = [](const Found& f) {
            const What& w = f.what;
            const double side = w.form != Form::Flat ? 0 : w.way.Z() > 0.9999 ? 0 : w.way.Z() < -0.9999 ? 2 : 1;
            return std::tuple{static_cast<int>(w.form == Form::Hole ? Form::Flat : w.form == Form::Flat ? Form::Hole : w.form), side, w.form == Form::Flat ? -w.at.Z() : w.diameter.value_or(w.radius.value_or(w.angle.value_or(0)))};
        };
        return rank(a) < rank(b);
    });
    return out;
}

// ---- Walls and floors -------------------------------------------------------------------------
std::vector<Pieces> heaps(const Pieces& faces) {
    TopTools_IndexedDataMapOfShapeListOfShape sides;
    for (const TopoDS_Shape& f : faces) TopExp::MapShapesAndAncestors(f, TopAbs_EDGE, TopAbs_FACE, sides);
    std::vector<Pieces> out;
    TopTools_IndexedMapOfShape been;
    for (const TopoDS_Shape& f : faces) {
        if (been.Contains(f)) continue;
        been.Add(f);
        Pieces heap{f};
        for (std::size_t i = 0; i < heap.size(); ++i) for (TopExp_Explorer e(heap[i], TopAbs_EDGE); e.More(); e.Next())
            for (const TopoDS_Shape& o : sides.FindFromKey(e.Current())) if (!been.Contains(o)) { been.Add(o); heap.push_back(o); }
        out.push_back(std::move(heap));
    }
    return out;
}
namespace {
bool isOutside(const TopoDS_Shape& f) { return (f.Orientation() == TopAbs_REVERSED) != BRepAdaptor_Surface(TopoDS::Face(f), false).Cylinder().Direct(); } // of a cylinder
// Whether the whole face is along an axis, as a wall.
bool standsAlong(const TopoDS_Shape& f, const gp_Dir& axis) {
    const BRepAdaptor_Surface s(TopoDS::Face(f), false);
    if (s.GetType() == GeomAbs_Plane) return std::abs(outOf(f).Dot(axis)) < 1e-4;
    if (s.GetType() == GeomAbs_Cylinder) return s.Cylinder().Axis().Direction().IsParallel(axis, 1e-4);
    return s.GetType() == GeomAbs_SurfaceOfExtrusion && s.Direction().IsParallel(axis, 1e-4);
}
// The edges at the bottom of walls, when all of them end at the same height.
Pieces footOf(const Pieces& walls, const gp_Dir& up) {
    double low = 1e300;
    for (const gp_Pnt& p : cornersOf(walls)) low = std::min(low, gp_Vec(gp_Pnt(0, 0, 0), p).Dot(gp_Vec(up)));
    Pieces foot;
    for (const TopoDS_Shape& f : walls) {
        bool stands = false;
        for (TopExp_Explorer e(f, TopAbs_EDGE); e.More(); e.Next()) if (across(TopoDS::Edge(e.Current()), up, low)) { foot.push_back(e.Current()); stands = true; }
        if (!stands) return {};
    }
    return foot;
}
} // namespace
Pieces withoutWalls(const Pieces& faces, const gp_Dir& front, bool sideways) {
    Pieces out;
    for (const Pieces& heap : heaps(faces)) {
        std::vector<gp_Dir> ways;
        for (const TopoDS_Shape& f : heap) if (flat(f) && std::ranges::none_of(ways, [&](const gp_Dir& d) { return d.IsEqual(outOf(f), 1e-4); })) ways.push_back(outOf(f));
        // The floor is the face that everything else stands on, with walls along more of its edge than any of the walls has.
        TopTools_IndexedDataMapOfShapeListOfShape sides;
        for (const TopoDS_Shape& f : heap) TopExp::MapShapesAndAncestors(f, TopAbs_EDGE, TopAbs_FACE, sides);
        const std::vector<gp_Pnt> corners = cornersOf(heap);
        std::optional<gp_Dir> best;
        double most = 0;
        if (ways.size() > 1) for (const TopoDS_Shape& f : heap) {
            if (!flat(f)) continue;
            const gp_Dir n = outOf(f);
            const double at = level(f, n);
            // Nothing looks down on a floor; that is the wall on the other side of a pocket.
            if ((!sideways && !n.IsEqual(front, 1e-4)) || std::ranges::any_of(ways, [&](const gp_Dir& d) { return d.IsOpposite(n, 1e-4); })) continue;
            if (!std::ranges::all_of(corners, [&](const gp_Pnt& p) { return gp_Vec(gp_Pnt(0, 0, 0), p).Dot(gp_Vec(n)) > at - kLevel; })) continue;
            double shared = 0, all = 0;
            for (TopExp_Explorer e(f, TopAbs_EDGE); e.More(); e.Next()) { const double l = lengthOf(TopoDS::Edge(e.Current())); all += l; if (sides.FindFromKey(e.Current()).Extent() > 1) shared += l; }
            const double part = shared / std::max(1e-9, all) + 0.01 * std::max(0.0, n.Dot(front));
            if (part > most + 1e-6) { most = part; best = n; }
        }
        for (const TopoDS_Shape& f : heap) if (!best || (flat(f) && outOf(f).IsEqual(*best, 1e-4))) out.push_back(f);
    }
    return out;
}
Pieces footOfWalls(const Pieces& heap, const gp_Ax1& spindle) {
    Pieces walls; // without the point of the drill and the chamfer at the mouth
    for (const TopoDS_Shape& f : heap) if (BRepAdaptor_Surface(TopoDS::Face(f), false).GetType() != GeomAbs_Cone) walls.push_back(f);
    if (walls.empty() || heaps(walls).size() != 1) return {};
    bool flats = true, turned = true, hollow = false;
    for (const TopoDS_Shape& f : walls) {
        const BRepAdaptor_Surface s(TopoDS::Face(f), false);
        const bool round = s.GetType() == GeomAbs_Cylinder;
        flats = flats && flat(f);
        // What a lathe makes on the outside is worked round, not along its foot.
        turned = turned && round && isOutside(f) && s.Cylinder().Axis().IsCoaxial(spindle, 1e-4, 1e-3);
        if (flat(f)) for (const TopoDS_Shape& o : walls) if (flat(o)) for (const gp_Pnt& p : cornersOf({o})) hollow = hollow || gp_Vec(gp_Pnt(0, 0, 0), p).Dot(gp_Vec(outOf(f))) > level(f, outOf(f)) + kLevel;
    }
    if (turned || (flats && !hollow)) return {}; // and flats on the outside are each a face to mill
    // Along the spindle first, and else along what is round or across the first two flat walls.
    const gp_Dir front = spindle.Direction();
    std::vector<gp_Dir> ways{front};
    for (const TopoDS_Shape& f : walls) if (const BRepAdaptor_Surface s(TopoDS::Face(f), false); s.GetType() == GeomAbs_Cylinder) ways.push_back(s.Cylinder().Axis().Direction());
    for (const TopoDS_Shape& a : walls) for (const TopoDS_Shape& b : walls) if (flat(a) && flat(b) && !outOf(a).IsParallel(outOf(b), 1e-3)) { ways.push_back(outOf(a).Crossed(outOf(b))); break; }
    const auto way = std::ranges::find_if(ways, [&](const gp_Dir& w) { return std::ranges::all_of(walls, [&](const TopoDS_Shape& f) { return standsAlong(f, w); }); });
    if (way == ways.end()) return {};
    // Up is towards the front, and on the side of the part it is out from the centre line.
    gp_Dir up = *way;
    const std::vector<gp_Pnt> corners = cornersOf(walls);
    double out = up.Dot(front);
    if (std::abs(out) < 1e-4) { const gp_Vec from(spindle.Location(), corners.front()); out = from.Dot(gp_Vec(up)); }
    if (out < 0) up.Reverse();
    return footOf(walls, up);
}
Pieces facingAlong(const Pieces& faces, const gp_Dir& up) {
    Pieces out;
    for (const TopoDS_Shape& f : faces) if (f.ShapeType() == TopAbs_FACE && flat(f) && outOf(f).IsEqual(up, 1.7e-4)) out.push_back(f); // 0.01 degrees
    return out;
}
Pieces footAlong(const Pieces& heap, const gp_Dir& up) {
    Pieces walls; // without what is rounded or leans at the foot of them
    for (const TopoDS_Shape& f : heap) if (standsAlong(f, up)) walls.push_back(f);
    return walls.empty() ? walls : footOf(walls, up);
}
double lowestAlong(const Pieces& shapes, const gp_Dir& up) {
    double low = 1e300;
    for (const TopoDS_Shape& s : shapes) for (TopExp_Explorer e(s, TopAbs_EDGE); e.More(); e.Next()) if (const TopoDS_Edge& edge = TopoDS::Edge(e.Current()); !BRep_Tool::Degenerated(edge)) {
        const BRepAdaptor_Curve c(edge);
        for (int i = 0; i <= 8; ++i) low = std::min(low, gp_Vec(gp_Pnt(0, 0, 0), c.Value(c.FirstParameter() + (c.LastParameter() - c.FirstParameter()) * i / 8)).Dot(gp_Vec(up)));
    }
    return low;
}
double highestAlong(const Pieces& shapes, const gp_Dir& up) { return -lowestAlong(shapes, up.Reversed()); }

} // namespace nc::cad
