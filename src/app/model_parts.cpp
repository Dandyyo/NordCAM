// What the milling was taken from on a model, and whether it still is there after the model was changed.
#include "document.hpp"
#include "cad/holes.hpp"
#include "cad/triangles.hpp"
#include <BRepGProp.hxx>
#include <BRep_Tool.hxx>
#include <GProp_GProps.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <algorithm>
#include <map>
#include <ranges>

using namespace nc;

namespace {
// A model at the second spindle moves along with it, so its parts are measured from there.
Point3 seen(const State& s, const Body& b, const gp_Pnt& p) { return {p.X(), p.Y(), p.Z() - (b.second ? s.secondZ : 0)}; }
ModelPart partOf(const State& s, const Body& b, const TopoDS_Shape& p) {
    ModelPart m{b.uid, p.ShapeType() == TopAbs_FACE ? ModelPart::Face : p.ShapeType() == TopAbs_EDGE ? ModelPart::Edge : ModelPart::Corner, 0, 0, {}};
    if (m.kind == ModelPart::Corner) { m.at = seen(s, b, BRep_Tool::Pnt(TopoDS::Vertex(p))); return m; }
    GProp_GProps g;
    if (m.kind == ModelPart::Face) BRepGProp::SurfaceProperties(p, g); else BRepGProp::LinearProperties(p, g);
    m.size = g.Mass();
    m.at = seen(s, b, g.CentreOfMass());
    return m;
}
TopAbs_ShapeEnum shapeOf(ModelPart::Kind k) { return k == ModelPart::Face ? TopAbs_FACE : k == ModelPart::Edge ? TopAbs_EDGE : TopAbs_VERTEX; }
bool alike(const ModelPart& a, const ModelPart& b) { return a.kind == b.kind && std::abs(a.size - b.size) < std::max(1e-3, 1e-4 * std::abs(a.size)) && std::abs(a.depth - b.depth) < 1e-3 && a.through == b.through; }
bool there(const ModelPart& a, const ModelPart& b) { const Point3 d = a.at - b.at; return alike(a, b) && std::hypot(d.x, d.y, d.z) < 5e-3; }
} // namespace

ModelPart State::holePart(const Body& b, const cad::RoundHole& h) const { return {b.uid, ModelPart::Hole, h.diameter, h.depth, seen(*this, b, h.mouth), h.through}; }
std::vector<ModelPart> State::partsOf(const std::vector<TopoDS_Shape>& picked) const {
    std::vector<ModelPart> out;
    for (const Body& b : bodies) {
        TopTools_IndexedMapOfShape has;
        TopExp::MapShapes(b.shape, has);
        for (const TopoDS_Shape& p : picked) if (p.ShapeType() >= TopAbs_FACE && has.Contains(p)) out.push_back(partOf(*this, b, p));
    }
    return out;
}
void State::checkModels(const State& before) {
    // Models that are not as they were, or are gone.
    std::vector<Uid> other;
    for (const Body& b : before.bodies) if (const Body* now = body(b.uid); !now || !now->shape.IsSame(b.shape) || now->second != b.second) other.push_back(b.uid);
    for (const Body& b : bodies) if (!before.body(b.uid)) other.push_back(b.uid);
    if (other.empty()) return;
    const auto parts = [](const State& s, const Body& b, ModelPart::Kind k) {
        std::vector<ModelPart> out;
        try {
            if (k == ModelPart::Hole) for (const cad::RoundHole& h : cad::roundHoles(b.shape)) out.push_back(s.holePart(b, h));
            else {
                TopTools_IndexedMapOfShape map;
                TopExp::MapShapes(b.shape, shapeOf(k), map);
                for (int n = 1; n <= map.Extent(); ++n) out.push_back(partOf(s, b, map(n)));
            }
        } catch (const Standard_Failure&) {}
        return out;
    };
    std::map<std::pair<Uid, ModelPart::Kind>, std::vector<ModelPart>> known;
    const auto all = [&](const Body& b, ModelPart::Kind k) -> const std::vector<ModelPart>& {
        const auto i = known.find({b.uid, k});
        return i != known.end() ? i->second : known.emplace(std::pair{b.uid, k}, parts(*this, b, k)).first->second;
    };
    std::map<Uid, bool> wentAlong;
    // Every face is as it was, and as far from the others. Then the model was only moved.
    const auto moved = [&](const Body& b) {
        const auto [i, fresh] = wentAlong.try_emplace(b.uid, false);
        if (!fresh) return i->second;
        const Body* was = before.body(b.uid);
        if (!was) return false;
        const std::vector<ModelPart>& now = all(b, ModelPart::Face);
        const std::vector<ModelPart> then = parts(before, *was, ModelPart::Face);
        bool same = now.size() == then.size() && !now.empty();
        for (std::size_t k = 0; same && k < now.size(); ++k) {
            same = alike(now[k], then[k]);
            for (const std::size_t from : {std::size_t{0}, now.size() / 3, 2 * now.size() / 3}) same = same && std::abs(distance(now[k].at, now[from].at) - distance(then[k].at, then[from].at)) < 5e-3;
        }
        return i->second = same;
    };
    const auto check = [&](Operation& o) {
        Milling& m = o.mill;
        if (std::ranges::none_of(m.from, [&](const ModelPart& p) { return p.model > 0 && (!body(p.model) || std::ranges::find(other, p.model) != other.end()); })) return;
        const Body* own = onModel(o) && !m.faces.empty() ? body(o.model) : nullptr;
        std::vector<std::pair<int, ModelPart>> faces; // that are milled, with their numbers in the model as it is now; -1 when it is not there
        std::vector<ModelPart> rest;
        bool found = true;
        for (ModelPart& p : m.from) {
            const auto in = [&](const Body& b) {
                const auto& list = all(b, p.kind);
                const auto i = std::ranges::find_if(list, [&](const ModelPart& q) { return there(p, q); });
                return i == list.end() ? -1 : static_cast<int>(i - list.begin());
            };
            if (own && p.kind == ModelPart::Face && p.model == own->uid) { faces.emplace_back(in(*own), p); continue; }
            if (p.model > 0) {
                const Body* b = body(p.model);
                if (!b) if (const auto i = std::ranges::find_if(bodies, [&](const Body& k) { return in(k) >= 0; }); i != bodies.end()) { p.model = i->uid; b = &*i; } // the same part, read again
                found = found && b && in(*b) >= 0;
            }
            rest.push_back(p);
        }
        if (own) {
            const auto& list = all(*own, ModelPart::Face);
            const bool gone = faces.size() != m.faces.size() || std::ranges::any_of(faces, [](const auto& f) { return f.first < 0; });
            // A model that is moved takes the work on its faces along.
            bool along = gone && faces.size() == m.faces.size() && static_cast<int>(list.size()) == m.faceCount && moved(*own);
            if (along) {
                const std::vector<ModelPart> then = parts(before, *before.body(own->uid), ModelPart::Face);
                for (std::size_t i = 0; i < faces.size(); ++i) along = along && m.faces[i] >= 0 && static_cast<std::size_t>(m.faces[i]) < then.size() && there(faces[i].second, then[static_cast<std::size_t>(m.faces[i])]);
            }
            if (along) for (std::size_t i = 0; i < faces.size(); ++i) faces[i] = {m.faces[i], list[static_cast<std::size_t>(m.faces[i])]};
            if (along || !gone) { // they can have other numbers
                std::ranges::sort(faces, {}, &std::pair<int, ModelPart>::first);
                m.faces.clear();
                for (const auto& f : faces) m.faces.push_back(f.first);
                m.faceCount = static_cast<int>(list.size());
            } else {
                found = false;
                m.faceCount = -1; // the numbers can be other faces now, so nothing is milled
            }
            m.from.clear();
            for (const auto& f : faces) m.from.push_back(f.second);
            m.from.insert(m.from.end(), rest.begin(), rest.end());
        }
        m.modelChanged = !found;
    };
    for (Operation& o : operations) check(o);
    for (ProcessTile& p : processes) check(p.op);
}
