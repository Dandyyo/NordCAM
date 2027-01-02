#include "document.hpp"
#include "cad/pick.hpp"
#include "cad/triangles.hpp"
#include "core/milling.hpp"
#include "core/finished.hpp"
#include "core/offset.hpp"
#include "core/relief.hpp"
#include "units.hpp"
#include <BRepBndLib.hxx>
#include <BRep_Builder.hxx>
#include <Bnd_Box.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS_Compound.hxx>
#include <gp_Quaternion.hxx>
#include <numbers>
#include "core/turning.hpp"
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <algorithm>
#include <deque>
#include <map>
#include <mutex>
#include <tuple>

using namespace nc;

nc::Job State::job() const {
    Job j;
    j.name = setup.name.toStdString();
    j.comment = setup.comment.toStdString();
    j.programNumber = setup.programNumber;
    j.inch = setup.inch;
    j.partLength = setup.partLength;
    j.work.part = part;
    j.work.arcs = partArcs;
    j.work.stock = !stock.empty() ? stock : cylinderStock(setup.partLength, setup.block.on ? setup.block.corners() : setup.stockDiameter, setup.stockBore, setup.faceAllowance, setup.backAllowance);
    j.second.part = second.part;
    j.second.arcs = second.partArcs;
    const SecondStock& own = setup.second;
    j.secondLength = own.length;
    if (!second.stock.empty()) j.second.stock = second.stock;
    else if (own.on) j.second.stock = cylinderStock(own.length, own.block.on ? own.block.corners() : own.diameter, own.bore, own.face, own.back);
    j.blocks = {stockBox(false), stockBox(true)};
    j.cutterCentre = setup.cutterCentre;
    if (machine) j.machine = *machine;
    j.home = setup.home;
    if (j.machine.turns()) j.chucking = setup.chucking;
    j.tools = tools;
    for (Tool& t : j.tools) t.data.clear(); // they change no toolpath
    j.operations = operations;
    for (const Operation& o : operations) if (mills(o.process) && o.model)
        if (std::ranges::none_of(j.models, [&](const ModelAt& m) { return m.id == o.model && m.side == o.side; })) if (const Body* b = body(o.model)) j.models.push_back({o.model, o.side, milledModel(*this, *b, o.side)});
    for (const bool k : {false, true}) {
        const Side side = k ? Side::Sub : Side::Main;
        if (std::ranges::none_of(operations, [&](const Operation& o) { return !o.off && o.side == side && (mills(o.process) || o.process == Process::Drill); })) continue;
        // A part that comes over from the other spindle is the one that is drawn there.
        const Work& w = work(k).part.empty() && j.second.stock.empty() ? work(!k) : work(k);
        if (const Body* b = w.partFrom == Source::Model ? body(w.partId) : nullptr) j.finished[k ? 1 : 0] = finishedModel(*this, *b, side);
    }
    return j;
}
QString Setup::size() const {
    const QString length = " × " + lenUnit(faceAllowance + partLength + backAllowance);
    return block.on ? len(block.x) + " × " + len(block.y) + length : "⌀" + lenUnit(stockDiameter) + length;
}
std::optional<Box3> State::stockBox(bool atSecond) const {
    const Work& w = work(atSecond);
    if (w.stockFrom != Source::Cylinder || !w.stock.empty()) return {};
    const bool turns = !machine || machine->turns();
    if (atSecond) { const SecondStock& o = setup.second; return o.on && o.block.on ? std::optional(o.block.centred().box(o.length, o.face, o.back)) : std::nullopt; }
    if (!setup.block.on) return {};
    return (turns ? setup.block.centred() : setup.block).box(setup.partLength, setup.faceAllowance, setup.backAllowance);
}
void State::useMachine(const Machine& m, bool chosen) {
    const bool before = machine ? machine->turns() : true;
    if (chosen && !m.post.empty()) setup.post = QString::fromStdString(m.post);
    if (m.turns() == before) return;
    setup.diameters = m.turns();
    if (m.turns()) { setup.block.on = false; if (plane().name == planes[1].name) activePlane = 0; return; }
    // A milling machine starts with a rectangular stock, drawn from above.
    if (setup.second.on) setup.second.on = false;
    setup.block.on = true;
    setup.backAllowance = 0;
    activePlane = 1;
}
QString num(double v, int decimals) {
    QString s = QString::number(v, 'f', decimals);
    if (s.contains('.')) { while (s.endsWith('0')) s.chop(1); if (s.endsWith('.')) s.chop(1); }
    return s == "-0" ? "0" : s;
}

const Body* State::body(Uid uid) const {
    const auto i = std::ranges::find(bodies, uid, &Body::uid);
    return i == bodies.end() ? nullptr : &*i;
}
namespace {
void forget(Work& w, Source from, int id) {
    if (w.partFrom == from && w.partId == id) { w.partFrom = Source::None; w.part.clear(); w.partArcs.clear(); }
    if (w.stockFrom == from && w.stockId == id) { w.stockFrom = Source::Cylinder; w.stock.clear(); }
}
} // namespace
void State::addBody(const QString& name, const TopoDS_Shape& s, bool atSecond) {
    QString own = name;
    for (int n = 2; std::ranges::find(bodies, own, &Body::name) != bodies.end(); ++n) own = name + " " + QString::number(n);
    bodies.push_back({nextUid++, own, s, true, atSecond, -1, {}, {}});
}
void State::removeBody(Uid uid) {
    std::erase_if(bodies, [uid](const Body& b) { return b.uid == uid; });
    forget(*this, Source::Model, uid);
    forget(second, Source::Model, uid);
}
const Workgroup* State::group(int n) const { const auto i = std::ranges::find(groups, n, &Workgroup::number); return i == groups.end() ? nullptr : &*i; }
Workgroup* State::group(int n) { const auto i = std::ranges::find(groups, n, &Workgroup::number); return i == groups.end() ? nullptr : &*i; }
int State::addGroup(const QString& name) {
    int n = 1;
    while (group(n)) ++n;
    const Workgroup* now = group(activeGroup);
    groups.push_back({n, name, now ? now->category : QString(), false, false});
    std::ranges::stable_sort(groups, {}, &Workgroup::number);
    return activeGroup = n;
}
void State::removeGroup(int n) {
    if (groups.size() < 2) return;
    std::vector<int> ids;
    for (const Element& e : sketch.items) if (e.group == n) ids.push_back(e.id);
    sketch.erase(ids);
    std::erase_if(groups, [n](const Workgroup& g) { return g.number == n; });
    if (activeGroup == n) activeGroup = groups.front().number;
    forget(*this, Source::Workgroup, n);
    forget(second, Source::Workgroup, n);
}
bool Cs::lathe() const { return h.IsEqual(gp_Dir(0, 0, second ? -1 : 1), 1e-9) && v.IsEqual(gp_Dir(1, 0, 0), 1e-9); }
bool State::lathe() const { return plane().lathe(); }
std::vector<Cs> standardPlanes(double secondZ) {
    std::vector<Cs> out;
    // The second spindle looks the other way: Z and Y are turned, and X is the same.
    for (const bool second : {false, true}) {
        const double k = second ? -1 : 1;
        const gp_Dir x(1, 0, 0), y(0, k, 0), z(0, 0, k);
        for (const auto& [name, h, v] : {std::tuple{"ZX", z, x}, {"XY", x, y}, {"YZ", y, z}}) {
            Cs c;
            c.name = std::string(second ? "Sub " : "Main ") + name;
            c.origin = gp_Pnt(0, 0, second ? secondZ : 0);
            c.h = h;
            c.v = v;
            c.second = second;
            c.category = second ? "Sub" : "Main";
            out.push_back(c);
        }
    }
    return out;
}
gp_Trsf State::spindleFrame(bool atSecond) const {
    gp_Trsf t;
    if (!atSecond) return t;
    t.SetRotation(gp_Ax1(gp_Pnt(0, 0, 0), gp_Dir(1, 0, 0)), std::numbers::pi);
    t.SetTranslationPart(gp_Vec(0, 0, secondZ));
    return t;
}
Region State::stockSeen(Side side) const {
    const Job j = job();
    if (side == Side::Main) return j.work.stock;
    return !j.second.stock.empty() ? j.second.stock : seenFromOther(j.work.stock, setup.partLength);
}
bool State::shapeAtSecond(const std::vector<int>& features, Uid model) const {
    if (!features.empty()) { const Element* e = sketch.find(features.front()); return e && planeOf(*e).second; }
    const Body* b = body(model);
    return b && b->second;
}
namespace { constexpr double kCloseGap = 200; }
void State::placeSecond() {
    if (!machine) return;
    if (machine->spindles < 2 && plane().second) activePlane = 0;
    const Job j = job();
    double z = secondOrigin(j);
    if (close) { // room enough to see both, and to take the view in between
        const auto reach = [](const Region& r) { const auto b = bounds(r); return b ? std::max(b->zMax, 0.0) : 0.0; };
        z = std::min(z, reach(j.work.stock) + reach(secondStock(j)) + kCloseGap);
    }
    const double move = z - secondZ;
    if (std::abs(move) < 1e-9) return;
    const gp_Vec by(0, 0, move);
    gp_Trsf t;
    t.SetTranslation(by);
    for (Cs& p : planes) if (p.second) p.origin.Translate(by);
    for (Body& b : bodies) if (b.second) b.shape.Move(TopLoc_Location(t));
    secondZ = z;
}
Sketch& State::pen() { sketch.group = activeGroup; sketch.plane = activePlane; sketch.depth = 0; return sketch; }
std::vector<int> State::addExtracted(const cad::Extracted& e) {
    std::vector<int> out;
    Sketch& s = pen();
    for (const Profile& p : chain(e.segments, 1e-3)) { const auto ids = s.shape(p); out.insert(out.end(), ids.begin(), ids.end()); }
    for (const Point p : e.points) out.push_back(s.point(p));
    return out;
}
int State::freeTile(const std::vector<int>& used) const { int n = 1; while (std::ranges::find(used, n) != used.end()) ++n; return n; }
void State::sortOperations() { std::ranges::stable_sort(operations, {}, &Operation::tile); }
void State::removeTool(int index) {
    tools.erase(tools.begin() + index);
    std::erase_if(operations, [&](const Operation& o) { return usesTool(o.process) && o.toolId == index; });
    for (Operation& o : operations) if (o.toolId > index) --o.toolId;
    for (ProcessTile& p : processes) { if (p.op.toolId == index) p.hasTool = false; if (p.op.toolId > index) --p.op.toolId; }
    std::erase_if(processes, [](const ProcessTile& p) { return !p.hasTool && !p.hasProcess; });
}
std::string State::refreshPart(bool atSecond) {
    Work& w = work(atSecond);
    if (w.partFrom == Source::Workgroup) {
        auto o = groupOutline(*this, w.partId);
        if (!o) return o.error();
        w.part = std::move(o->region);
        w.partArcs = std::move(o->arcs);
    } else if (w.partFrom == Source::Model) {
        const Body* b = body(w.partId);
        if (!b) return "The model is gone.";
        auto m = seatedModel(*this, *b);
        if (!m) return m.error();
        w.part = std::move(m->part);
        w.partArcs = std::move(m->arcs);
    }
    followLength(atSecond);
    return {};
}
void State::followLength(bool atSecond) {
    if (atSecond ? setup.second.ownLength : setup.ownLength) return;
    if (const auto b = bounds(work(atSecond).part)) (atSecond ? setup.second.length : setup.partLength) = std::max(0.1, b->zMax - b->zMin);
}
std::string State::refreshStock(bool atSecond) {
    Work& w = work(atSecond);
    w.stock.clear();
    if (w.stockFrom == Source::Workgroup) {
        auto o = groupOutline(*this, w.stockId);
        if (!o) return o.error();
        w.stock = std::move(o->region);
    } else if (w.stockFrom == Source::Model) {
        const Body* b = body(w.stockId);
        if (!b) return "The model is gone.";
        auto m = seatedModel(*this, *b);
        if (!m) return m.error();
        w.stock = std::move(m->part);
    }
    return {};
}
std::string State::refreshModel(Uid uid) {
    std::string e;
    for (const bool k : {false, true}) {
        if (e.empty() && work(k).partFrom == Source::Model && work(k).partId == uid) e = refreshPart(k);
        if (e.empty() && work(k).stockFrom == Source::Model && work(k).stockId == uid) e = refreshStock(k);
    }
    return e;
}
void State::refresh() {
    // While an outline is being redrawn it may be open; keep the last good one.
    for (const bool k : {false, true}) {
        if (work(k).partFrom == Source::Workgroup && groupOutline(*this, work(k).partId)) refreshPart(k);
        followLength(k);
        if (work(k).stockFrom == Source::Workgroup && groupOutline(*this, work(k).stockId)) refreshStock(k);
    }
    placeSecond();
    for (Operation& o : operations) if (onModel(o)) refreshSurface(*this, o); else if (followsShape(o.process)) refreshMill(*this, o); else if (clearsArea(o.process)) refreshArea(*this, o); else if (atPlaces(o.process)) followAim(*this, o); else if (!o.features.empty() || o.model) refreshShape(*this, o);
    std::erase_if(dimensions, [this](const Dimension& d) { return !group(d.group) || std::ranges::any_of(d.on, [this](int id) { return id && !sketch.find(id); }); });
}

namespace {
bool samePlane(const cad::Plane& a, const cad::Plane& b) {
    return a.origin.Distance(b.origin) < 1e-7 && a.h.IsEqual(b.h, 1e-9) && a.v.IsEqual(b.v, 1e-9);
}
// A segment of any coordinate system in the lathe plane; nothing when it lies outside it.
std::optional<Segment> toLathe(const cad::Plane& p, const Segment& g) {
    bool flat = true;
    const auto map = [&](Point q) { const gp_Pnt w = p.at(q); flat = flat && std::abs(w.Y()) < 1e-4; return Point{w.Z(), w.X()}; };
    Segment m{map(g.a), map(g.b), {}, g.ccw};
    if (g.center) m.center = map(*g.center);
    if (p.h.Z() * p.v.X() - p.h.X() * p.v.Z() < 0) m.ccw = !m.ccw;
    return flat ? std::optional(m) : std::nullopt;
}
// The same segment seen from the other spindle.
Segment turned(const Segment& g, double length) {
    const auto flip = [length](Point p) { return Point{-(p.z + length), p.x}; };
    return {flip(g.a), flip(g.b), g.center ? std::optional(flip(*g.center)) : std::nullopt, !g.ccw};
}
} // namespace
std::vector<int> State::transformGeometry(const std::vector<int>& selected, const gp_Trsf& t, bool copy) {
    std::vector<int> ids = sketch.withPoints(selected);
    if (copy) ids = sketch.copy(ids);
    std::map<int, std::vector<int>> byPlane;
    for (const int id : ids) if (const Element* e = sketch.find(id)) byPlane[e->plane].push_back(id);
    for (const auto& [index, moved] : byPlane) {
        const cad::Plane from = planes[static_cast<std::size_t>(index)];
        cad::Plane to = from;
        to.origin.Transform(t);
        to.h.Transform(t);
        to.v.Transform(t);
        const bool flat = std::abs(gp_Vec(from.origin, to.origin).Dot(gp_Vec(from.normal()))) < 1e-7 && to.normal().IsParallel(from.normal(), 1e-9);
        if (flat) { sketch.apply(moved, [&](Point p) { return from.local(to.at(p)); }); continue; }
        const auto known = std::ranges::find_if(planes, [&](const cad::Plane& p) { return samePlane(p, to); });
        const int plane = static_cast<int>(known - planes.begin());
        if (known == planes.end()) { Cs c; static_cast<cad::Plane&>(c) = to; c.name = freePlaneName(from.name + "'"); c.second = planes[static_cast<std::size_t>(index)].second; planes.push_back(c); }
        sketch.detach(moved);
        for (const int id : moved) sketch.find(id)->plane = plane;
    }
    return ids;
}

std::vector<Profile> closedToAxis(std::vector<Profile> loops) {
    for (Profile& p : loops) {
        if (p.empty() || isClosed(p, 1e-3)) continue;
        const Point a = p.front().a, b = p.back().b;
        const Point fa{a.z, 0}, fb{b.z, 0};
        if (distance(b, fb) > 1e-7) p.push_back({b, fb, {}, false});
        if (distance(fb, fa) > 1e-7) p.push_back({fb, fa, {}, false});
        if (distance(fa, a) > 1e-7) p.push_back({fa, a, {}, false});
    }
    return loops;
}
cad::Result<Outline> groupOutline(const State& s, int group) {
    std::vector<Segment> segs;
    Outline out;
    for (const Element& e : s.sketch.items) {
        if (e.group != group || !e.feature()) continue;
        const bool second = s.planeOf(e).second;
        if (!segs.empty() && second != out.second) return std::unexpected("The workgroup has geometry at both spindles.");
        out.second = second;
        for (const Segment& g : s.sketch.segments(e.id)) {
            const auto m = toLathe(s.planeOf(e), g);
            if (!m) return std::unexpected("The outline must lie in the lathe plane (ZX).");
            segs.push_back(second ? turned(*m, s.turnLength(true)) : *m);
        }
    }
    if (segs.empty()) return std::unexpected("The workgroup has no connected lines or arcs.");
    for (const Segment& g : segs) if (g.center) out.arcs.push_back(g);
    for (const Profile& loop : closedToAxis(chain(segs, 1e-3))) {
        Polyline line = toPolyline(loop, 0.001);
        for (Point& p : line) {
            if (p.x < -1e-3) return std::unexpected("The outline must stay on one side of the centre line.");
            p.x = std::max(0.0, p.x);
        }
        if (line.size() < 4) return std::unexpected("The outline has no area.");
        line.pop_back();
        out.region.push_back(std::move(line));
    }
    out.region = normalized(out.region);
    if (area(out.region) < 1e-3) return std::unexpected("The outline has no area.");
    return out;
}
// What is known about the models, with the newest first. The window reads them on a thread of its own.
namespace {
using Turned = std::shared_ptr<const cad::Result<cad::TurnEnvelope>>;
struct Milled { TopoDS_Shape shape; gp_Trsf at; double tolerance; std::shared_ptr<const ModelMesh> mesh; };
std::mutex modelsKnown;
std::deque<std::pair<TopoDS_Shape, Turned>> turnedModels;
std::deque<Milled> milledModels;
struct FinishedAt { TopoDS_Shape shape; gp_Trsf place; double tolerance; std::shared_ptr<const FinishedModel> model; };
std::deque<FinishedAt> finishedModels;
bool samePlace(const gp_Trsf& a, const gp_Trsf& b) { for (int i = 1; i <= 3; ++i) for (int k = 1; k <= 4; ++k) if (std::abs(a.Value(i, k) - b.Value(i, k)) > 1e-9) return false; return true; }
template <class T> void remember(std::deque<T>& all, T one) {
    const std::scoped_lock lock(modelsKnown);
    all.push_front(std::move(one));
    if (all.size() > 8) all.pop_back();
}
Turned knownTurned(const TopoDS_Shape& shape) {
    const std::scoped_lock lock(modelsKnown);
    for (const auto& [known, e] : turnedModels) if (known.IsEqual(shape)) return e;
    // A model that has only moved along the spindle, as those at the second spindle do, keeps its outline.
    for (const auto& [known, e] : turnedModels) {
        if (!known.IsPartner(shape) || known.Orientation() != shape.Orientation() || !*e) continue;
        const gp_Trsf t = shape.Location().Transformation() * known.Location().Transformation().Inverted();
        const gp_XYZ d = t.TranslationPart();
        if (t.Form() > gp_Translation && !t.GetRotation().IsEqual(gp_Quaternion())) continue;
        if (std::hypot(d.X(), d.Y()) > 1e-9 || std::abs(t.ScaleFactor() - 1) > 1e-12) continue;
        cad::TurnEnvelope moved = **e;
        const Point by{d.Z(), 0};
        for (auto& p : moved.part) for (Point& q : p) q = q + by;
        for (Segment& g : moved.arcs) { g.a = g.a + by; g.b = g.b + by; if (g.center) g.center = *g.center + by; }
        auto out = std::make_shared<const cad::Result<cad::TurnEnvelope>>(std::move(moved));
        turnedModels.emplace_front(shape, out);
        if (turnedModels.size() > 8) turnedModels.pop_back();
        return out;
    }
    return {};
}
double milledTolerance(const State& s) { return std::clamp(s.setup.tolerance, 0.001, 0.05); }
std::optional<std::shared_ptr<const ModelMesh>> knownMilled(const TopoDS_Shape& shape, const gp_Trsf& at, double tolerance) { // without triangles when none could be made
    const std::scoped_lock lock(modelsKnown);
    for (const Milled& m : milledModels) if (m.shape.IsEqual(shape) && m.tolerance == tolerance && samePlace(m.at, at)) return m.mesh;
    return std::nullopt;
}
std::shared_ptr<const ModelMesh> trianglesOf(const TopoDS_Shape& shape, const gp_Trsf& at, double tolerance) {
    if (auto m = knownMilled(shape, at, tolerance)) return *m;
    auto made = cad::triangles(shape, at, tolerance);
    std::shared_ptr<const ModelMesh> mesh = made ? std::make_shared<const ModelMesh>(std::move(*made)) : nullptr;
    remember(milledModels, {shape, at, tolerance, mesh});
    return mesh;
}
gp_Trsf seenFrom(const State& s, Side side) { return s.spindleFrame(side == Side::Sub).Inverted(); }
} // namespace
cad::Result<Profile> latheProfile(const State& s, const std::vector<int>& features, Side side) {
    if (features.empty()) return std::unexpected("Select the shape to machine.");
    const OrderedShape shape = s.sketch.connected(features.front());
    for (const int f : features) if (std::ranges::find(shape.features, f) == shape.features.end()) return std::unexpected("Select one connected shape.");
    Profile out;
    const Element* e = s.sketch.find(features.front());
    const bool second = s.planeOf(*e).second;
    if (second && side == Side::Main) return std::unexpected("The shape is at the second spindle. Choose that spindle in the process.");
    for (const Segment& g : shape.profile()) {
        auto m = toLathe(s.planeOf(*e), g);
        if (!m) return std::unexpected("The outline must lie in the lathe plane (ZX).");
        if (side == Side::Sub) m = turned(*m, s.turnLength(second));
        out.push_back(*m);
    }
    if (out.empty()) return std::unexpected("The shape is not connected. Connect its features first.");
    return out;
}
Turned turnedModel(const TopoDS_Shape& shape) {
    if (Turned e = knownTurned(shape)) return e;
    auto made = std::make_shared<const cad::Result<cad::TurnEnvelope>>(cad::turningEnvelope(shape, 24));
    remember(turnedModels, {shape, made});
    return made;
}
bool turnedModelReady(const TopoDS_Shape& shape) { return knownTurned(shape) != nullptr; }
std::shared_ptr<const ModelMesh> milledModel(const State& s, const Body& b, Side side) { return trianglesOf(b.shape, seenFrom(s, side), milledTolerance(s)); }
bool milledModelReady(const State& s, const Body& b, Side side) { return knownMilled(b.shape, seenFrom(s, side), milledTolerance(s)).has_value(); }
// Only what is solid: a file can have loose surfaces too, such as a thread that is drawn as a cylinder around its hole.
static TopoDS_Shape solidsOf(const TopoDS_Shape& shape) {
    if (!TopExp_Explorer(shape, TopAbs_SOLID).More() || !TopExp_Explorer(shape, TopAbs_FACE, TopAbs_SOLID).More()) return shape;
    TopoDS_Compound all;
    BRep_Builder make;
    make.MakeCompound(all);
    for (TopExp_Explorer e(shape, TopAbs_SOLID); e.More(); e.Next()) make.Add(all, e.Current());
    return all;
}
// The triangles are made by the calculation. The same model gives the same answer, so nothing is calculated again for it.
std::shared_ptr<const FinishedModel> finishedModel(const State& s, const Body& b, Side side) {
    gp_Trsf at = seenFrom(s, b.second ? Side::Sub : Side::Main);
    if (b.second != (side == Side::Sub)) { // the part has been moved over, and is seen from its other end; see seenFromOther()
        gp_Trsf turn, over;
        turn.SetRotation(gp_Ax1(gp_Pnt(0, 0, 0), gp_Dir(1, 0, 0)), std::numbers::pi);
        over.SetTranslation(gp_Vec(0, 0, -(b.second ? s.setup.second.length : s.setup.partLength)));
        at = over * turn * at;
    }
    const double tolerance = milledTolerance(s);
    // A model at the second spindle moves together with it, and then nothing is new.
    const gp_Trsf place = at * b.shape.Location().Transformation();
    const std::scoped_lock lock(modelsKnown);
    for (const FinishedAt& m : finishedModels) if (m.shape.IsPartner(b.shape) && m.shape.Orientation() == b.shape.Orientation() && m.tolerance == tolerance && samePlace(m.place, place)) return m.model;
    auto model = std::make_shared<const FinishedModel>([shape = b.shape, at, tolerance] { return trianglesOf(solidsOf(shape), at, tolerance); });
    finishedModels.push_front({b.shape, place, tolerance, model});
    if (finishedModels.size() > 4) finishedModels.pop_back();
    return model;
}
cad::Result<Workpiece> seatedModel(const State& s, const Body& b) {
    const auto e = turnedModel(b.shape);
    if (!*e) return std::unexpected(e->error());
    Workpiece w{(*e)->part, (*e)->arcs, {}};
    return b.second ? w.flipped(s.turnLength(true)) : w;
}
cad::Result<Profile> modelProfile(const State& s, Uid model, Side side, Approach way) {
    const Body* b = s.body(model);
    if (!b) return std::unexpected("The model is gone.");
    if (b->second && side == Side::Main) return std::unexpected("The shape is at the second spindle. Choose that spindle in the process.");
    auto seated = seatedModel(s, *b);
    if (!seated) return std::unexpected(seated.error());
    Workpiece w = std::move(*seated);
    if (const auto box = bounds(w.part); box && std::abs(box->zMax) > 0.01) return std::unexpected("The front face of the part must be at Z0. Use Align to spindle, or move the model.");
    if (side == Side::Sub && !b->second) w = w.flipped(s.setup.partLength);
    TurnLines l = turnLines(w.part, w.arcs);
    if (way == Approach::Inside && l.inside.empty()) return std::unexpected("The model has no hole to turn from this side.");
    return way == Approach::Inside ? std::move(l.inside) : way == Approach::Face ? reversed(l.outside) : std::move(l.outside);
}
cad::Result<Profile> cuttingProfile(const State& s, const Operation& op) {
    if (op.features.empty() && op.model) return modelProfile(s, op.model, op.side, op.approach);
    auto p = latheProfile(s, op.features, op.side);
    if (p) p = cuttingLine(std::move(*p), op.approach);
    return p;
}
bool goesRound(const State& s, const Operation& op) {
    if (op.features.empty()) return op.model != 0;
    const auto p = latheProfile(s, op.features, op.side);
    return p && isClosed(*p, 1e-3);
}
namespace {
constexpr const char *kOtherPlane = "The shape lies in another plane than the one the operation is locked to.", *kFacesAway = "The face looks away from the plane that the operation is locked to.";
// The plane that is worked in, from any plane of the workspace: which way the tool points, and where the shape is.
std::expected<MillOutline, std::string> millFrameOf(const gp_Trsf& toSpindle, gp_Pnt at, gp_Dir way, bool face = false, const std::optional<MillLock>& lock = {}) {
    at.Transform(toSpindle);
    way.Transform(toSpindle);
    MillOutline m;
    if (lock) {
        const double along = way.X() * lock->way.x + way.Y() * lock->way.y + way.Z() * lock->way.z;
        const bool either = !lock->exact && std::abs(lock->way.z) < 1e-4;
        if (std::abs(along) < 1 - 1.5e-8) return std::unexpected(kOtherPlane); // 0.01 degrees
        if (along < 0 && face && !either) return std::unexpected(kFacesAway);
        if (along < 0 && !(face && either)) way.Reverse();
    }
    if (std::abs(way.Z()) > 0.99999) { m.height = at.Z(); return m; }
    if (std::abs(way.Z()) > 1e-4) { // the head leans; the zero point stays where it is
        if (way.Z() < 0) {
            if (face) return std::unexpected("The face looks away from the front, so the tool cannot reach it from this spindle.");
            way.Reverse();
        }
        m.plane = MillPlane::Tilted;
        m.tilt = std::round(std::acos(way.Z()) * 180 / std::numbers::pi * 1e6) / 1e6;
        m.angle = std::round(std::atan2(way.Y(), way.X()) * 180 / std::numbers::pi * 1e6) / 1e6;
        if (m.angle < 0) m.angle += 360;
        const Point3 up = millFrame(m.plane, m.angle, m.tilt).z;
        m.height = at.X() * up.x + at.Y() * up.y + at.Z() * up.z;
        return m;
    }
    // What is drawn on the inner side of the centre line is reached from the other side.
    double d = at.X() * way.X() + at.Y() * way.Y();
    if (d < -1e-6 && !(lock && lock->exact)) { way.Reverse(); d = -d; }
    m.plane = MillPlane::Around;
    m.angle = std::atan2(way.Y(), way.X()) * 180 / std::numbers::pi;
    if (m.angle < -1e-9) m.angle += 360;
    if (std::abs(m.angle) < 1e-9) m.angle = 0;
    m.height = d;
    return m;
}
Profile against(Profile p) { return isClosed(p, 1e-3) && signedArea(p) < 0 ? reversed(p) : p; }
// Lines and arcs of a plane in the workspace, in the plane of the tool. A whole circle becomes two halves.
Profile inMill(const Profile& from, const cad::Plane& plane, const cad::Plane& to) {
    Profile out;
    const auto map = [&](Point q) { const Point p = to.local(plane.at(q)); return Point{std::abs(p.z) < 1e-9 ? 0 : p.z, std::abs(p.x) < 1e-9 ? 0 : p.x}; };
    const bool turned = plane.normal().Dot(to.normal()) < 0;
    for (const Segment& g : from) {
        Segment s{map(g.a), map(g.b), {}, g.center && g.ccw != turned};
        if (g.center) s.center = map(*g.center);
        if (s.center && distance(s.a, s.b) < 1e-6) { const Point other = *s.center * 2.0 - s.a; out.push_back({s.a, other, s.center, s.ccw}); out.push_back({other, s.a, s.center, s.ccw}); }
        else out.push_back(s);
    }
    return against(std::move(out));
}
} // namespace
cad::Plane millPlane(const State& s, Side side, const MillOutline& at) {
    const Frame f = millFrame(at.plane, at.angle, at.tilt);
    const gp_Trsf t = s.spindleFrame(side == Side::Sub);
    cad::Plane p;
    const Point3 o = f.z * at.height;
    p.origin = gp_Pnt(o.x, o.y, o.z).Transformed(t);
    p.h = gp_Dir(f.x.x, f.x.y, f.x.z).Transformed(t);
    p.v = gp_Dir(f.y.x, f.y.y, f.y.z).Transformed(t);
    return p;
}
bool liesIn(const MillLock& lock, const MillOutline& at) { return liesIn(lock, at.plane, at.angle, at.tilt); }
std::vector<NamedAim> millAims(const State& s, Side side) {
    std::vector<NamedAim> out;
    const gp_Trsf toSpindle = s.spindleFrame(side == Side::Sub).Inverted();
    for (const Cs& p : s.planes) if (p.second == (side == Side::Sub)) if (const auto m = millFrameOf(toSpindle, p.origin, p.normal())) out.push_back({p.name, m->plane, m->angle, m->tilt});
    return out;
}
namespace {
// Typed places go along with the plane they were typed in.
void carryPlaces(Milling& m, const Milling& was) {
    const auto turned = [](const Milling& k) { return k.aimPlane == MillPlane::Front ? 0 : k.aimAngle; };
    if (const double by = turned(m) - turned(was); std::abs(by) > 1e-9) for (Hole& h : m.holes) { h.angle = std::remainder(h.angle + by, 360.0); if (h.angle < -1e-9) h.angle += 360; }
    m.plane = m.aimPlane;
    m.tilt = m.aimTilt;
}
} // namespace
void followAim(const State& s, Operation& op) {
    Milling& m = op.mill;
    if (!mills(op.process) || !m.ownAim) return;
    const Milling was = m;
    if (!m.aimName.empty()) for (const NamedAim& a : millAims(s, op.side)) if (a.name == m.aimName) { m.aimPlane = a.plane; m.aimAngle = a.angle; m.aimTilt = a.tilt; break; }
    // A border that was picked on the model stays where it is.
    if (onModel(op) && (m.shapes.empty() || !op.features.empty())) { m.plane = m.aimPlane; m.shapeAngle = m.aimPlane == MillPlane::Front ? 0 : m.aimAngle; m.tilt = m.aimTilt; }
    if (atPlaces(op.process) && m.typedPlaces) carryPlaces(m, was);
}
std::size_t moveLock(Operation& op, const Milling& was) {
    Milling& m = op.mill;
    const auto lock = lockOf(op);
    if (!lock || !atPlaces(op.process)) return 0;
    if (was.ownAim && m.typedPlaces) { carryPlaces(m, was); return 0; }
    std::size_t gone = 0;
    for (std::size_t i = m.holes.size(); i-- > 0;) if (!liesIn(*lock, m.plane, m.holes[i].angle, m.tilt)) {
        if (m.from.size() == m.holes.size()) m.from.erase(m.from.begin() + static_cast<std::ptrdiff_t>(i));
        m.holes.erase(m.holes.begin() + static_cast<std::ptrdiff_t>(i));
        ++gone;
    }
    m.plane = m.aimPlane;
    m.tilt = m.aimTilt;
    return gone;
}
void settleAim(const State& s, Operation& op) {
    Milling& m = op.mill;
    if (!mills(op.process) || !m.ownAim || m.aimName.empty()) return;
    for (const NamedAim& a : millAims(s, op.side)) if (a.name == m.aimName && a.plane == m.aimPlane && (a.plane == MillPlane::Front || std::abs(std::remainder(a.angle - m.aimAngle, 360.0)) < 1e-6) && (a.plane != MillPlane::Tilted || std::abs(a.tilt - m.aimTilt) < 1e-6)) return;
    m.aimName.clear();
}
std::string State::freePlaneName(const std::string& wanted) const {
    const auto taken = [&](const std::string& n) {
        const auto looksFor = [&](const Operation& o) { return o.mill.aimName == n; };
        return std::ranges::any_of(planes, [&](const Cs& p) { return p.name == n; }) || std::ranges::any_of(operations, looksFor) || std::ranges::any_of(processes, [&](const ProcessTile& p) { return looksFor(p.op); });
    };
    if (!taken(wanted)) return wanted;
    const std::size_t digits = wanted.find_last_not_of("0123456789") + 1;
    const bool counts = digits < wanted.size() && wanted.size() - digits < 6;
    const std::string stem = counts ? wanted.substr(0, digits) : wanted + " ";
    int n = counts ? std::stoi(wanted.substr(digits)) : 1;
    do ++n; while (taken(stem + std::to_string(n)));
    return stem + std::to_string(n);
}
void renamePlane(State& s, int plane, const std::string& name) {
    Cs& p = s.planes[static_cast<std::size_t>(plane)];
    const auto follow = [&](Operation& op) { if (!p.name.empty() && op.mill.aimName == p.name && (op.side == Side::Sub) == p.second) op.mill.aimName = name; };
    for (Operation& op : s.operations) follow(op);
    for (ProcessTile& q : s.processes) follow(q.op);
    p.name = name;
}
cad::Result<MillOutline> millOutline(const State& s, const std::vector<int>& features, Side side, const std::optional<MillLock>& lock) {
    if (features.empty()) return std::unexpected("Select the shape to machine.");
    const OrderedShape shape = s.sketch.connected(features.front());
    for (const int f : features) if (std::ranges::find(shape.features, f) == shape.features.end()) return std::unexpected("Select one connected shape.");
    const Element* e = s.sketch.find(features.front());
    if (!e) return std::unexpected("Select the shape to machine.");
    const Cs& cs = s.planeOf(*e);
    if (cs.second && side == Side::Main) return std::unexpected("The shape is at the second spindle. Choose that spindle in the process.");
    auto m = millFrameOf(s.spindleFrame(side == Side::Sub).Inverted(), cs.at({}).Translated(gp_Vec(cs.normal()) * e->depth), cs.normal(), false, lock);
    if (!m) return std::unexpected(m.error());
    m->line = inMill(shape.profile(), cs, millPlane(s, side, *m));
    if (m->line.empty()) return std::unexpected("The shape is not connected. Connect its features first.");
    const cad::Plane to = millPlane(s, side, *m);
    for (std::size_t i = 0; i < shape.features.size(); ++i) if (const Element* k = s.sketch.find(shape.features[i]); k && k->air) for (const Segment& g : inMill(shape.parts[i], cs, to)) m->open.push_back(g);
    return *m;
}
namespace {
// Which way a tool that is locked to a plane comes at some faces or edges.
gp_Dir comesFrom(const MillLock& lock, const gp_Trsf& frame, const cad::Pieces& at) {
    gp_Dir up(lock.way.x, lock.way.y, lock.way.z);
    up.Transform(frame);
    // On the side of the part it is from outside, when both sides of the plane will do.
    if (!lock.exact && std::abs(lock.way.z) < 1e-4 && cad::facingAlong(at, up).empty() && (!cad::facingAlong(at, up.Reversed()).empty() || cad::lowestAlong(at, up) + cad::highestAlong(at, up) < -1e-6)) up.Reverse();
    return up;
}
} // namespace
bool standsInPlane(const State& s, const std::vector<TopoDS_Shape>& shapes, Side side, const MillLock& lock) {
    cad::Pieces faces;
    for (const TopoDS_Shape& p : shapes) if (p.ShapeType() == TopAbs_FACE) faces.push_back(p);
    const gp_Trsf frame = s.spindleFrame(side == Side::Sub);
    return std::ranges::any_of(cad::heaps(faces), [&](const cad::Pieces& heap) { return cad::facingAlong(heap, comesFrom(lock, frame, heap)).empty() && !cad::rolledOut(heap, frame.Inverted()); });
}
cad::Result<std::vector<MillOutline>> millOutlines(const State& s, const std::vector<TopoDS_Shape>& shapes, Side side, const std::optional<MillLock>& lock) {
    const gp_Trsf toSpindle = s.spindleFrame(side == Side::Sub).Inverted();
    std::vector<MillOutline> out;
    std::vector<TopoDS_Shape> edges;
    std::string why = "Select connected geometry, or flat faces and edges on a model.";
    const auto take = [&](const std::vector<TopoDS_Shape>& picked, const cad::Plane& plane, bool face) {
        auto m = millFrameOf(toSpindle, plane.origin, plane.normal(), face, lock);
        if (!m) { why = m.error(); return; }
        const cad::Plane to = millPlane(s, side, *m);
        const auto e = cad::project(picked, to);
        if (!e) { why = e.error(); return; }
        for (const Profile& p : chain(e->segments, 1e-3)) { MillOutline one = *m; one.line = inMill(p, to, to); out.push_back(std::move(one)); }
    };
    // On a cylinder around the spindle: rolled out flat, for a C axis that turns.
    const auto roll = [&](const std::vector<TopoDS_Shape>& picked) {
        const auto r = cad::rolledOut(picked, toSpindle);
        if (!r) return false;
        MillOutline m;
        m.plane = MillPlane::Around;
        m.angle = r->angle;
        m.height = r->radius;
        m.rolled = true;
        for (const Profile& p : chain(r->segments, 2e-3)) { MillOutline one = m; one.line = against(p); out.push_back(std::move(one)); }
        return true;
    };
    cad::Pieces faces;
    for (const TopoDS_Shape& p : shapes) if (p.ShapeType() == TopAbs_EDGE) edges.push_back(p); else if (p.ShapeType() == TopAbs_FACE) faces.push_back(p);
    const gp_Trsf frame = s.spindleFrame(side == Side::Sub);
    const gp_Ax1 spindle = gp_Ax1(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)).Transformed(frame);
    const auto across = [](const gp_Dir& up, double height) { const gp_Ax2 a(gp_Pnt(0, 0, 0).Translated(gp_Vec(up) * height), up); cad::Plane p; p.origin = a.Location(); p.h = a.XDirection(); p.v = a.YDirection(); return p; };
    for (const cad::Pieces& heap : cad::heaps(faces)) {
        if (lock) { // the faces in the plane, or else the foot of the walls that stand on it
            const gp_Dir up = comesFrom(*lock, frame, heap);
            if (const cad::Pieces in = cad::facingAlong(heap, up); !in.empty()) { for (const TopoDS_Shape& p : in) if (const auto plane = cad::planeFrom(p)) take({p}, *plane, true); continue; }
            if (std::abs(lock->way.z) < 1e-4 && std::ranges::any_of(heap, [&](const TopoDS_Shape& p) { return roll({p}); })) continue;
            if (const cad::Pieces foot = cad::footAlong(heap, up); !foot.empty()) take(foot, across(up, cad::lowestAlong(foot, up)), false);
            else why = "The faces cannot be milled from the plane that the operation is locked to.";
            continue;
        }
        // Of a pocket with its walls the floor is worked, and of walls alone what is at their foot.
        cad::Pieces left = cad::withoutWalls(heap, spindle.Direction(), !s.machine || s.machine->turns());
        if (left.size() == heap.size()) if (const cad::Pieces foot = cad::footOfWalls(heap, spindle); !foot.empty())
            if (const auto plane = cad::planeOf(foot, frame)) { take(foot, *plane, false); continue; }
        // The floor can also be round about the spindle.
        cad::Pieces round;
        for (const TopoDS_Shape& p : left) if (!cad::planeFrom(p) && cad::rolledOut({p}, toSpindle)) round.push_back(p);
        if (!round.empty()) left = std::move(round);
        for (const TopoDS_Shape& p : left) if (const auto plane = cad::planeFrom(p)) take({p}, *plane, true); else roll({p});
    }
    if (!edges.empty() && lock) { // seen along the tool, with the deepest place as the bottom
        const gp_Dir up = comesFrom(*lock, frame, edges);
        take(edges, across(up, cad::lowestAlong(edges, up)), false);
    } else if (!edges.empty()) {
        if (const auto plane = cad::planeOf(edges, frame)) take(edges, *plane, false); else if (!roll(edges)) why = plane.error();
    }
    if (out.empty()) return std::unexpected(why);
    std::ranges::stable_sort(out, std::greater{}, [](const MillOutline& m) { const auto b = bounds({toPolyline(m.line, 0.1)}); return b ? (b->zMax - b->zMin) * (b->xMax - b->xMin) : 0; });
    return out;
}
Profile millLine(const Profile& outline, const Markers& m) {
    if (!isClosed(outline, 1e-3)) return markedLine(outline, m);
    return markedLine(startingAt(outline, m.a), m);
}
namespace {
// The surface, and the depth when both ends of the cut are known.
void setHeights(const State& s, Operation& op, double at) {
    Milling& m = op.mill;
    if (m.height == MillTop::Own) return;
    m.top = at + (m.height == MillTop::Below ? op.depth : 0);
    if (m.height != MillTop::Auto || !op.features.empty()) return;
    const auto b = bounds(s.stockSeen(op.side));
    if (!b) return;
    const auto box = s.stockBox(op.side == Side::Sub);
    m.top = m.plane == MillPlane::Around ? b->xMax : box ? box->z1 : b->zMax;
    if (m.plane == MillPlane::Tilted) { // the highest place of the stock over the shape
        Region over;
        if (m.area != RoughArea::Outside) for (const Profile& p : m.shapes) { // with the holes in it, because the tool goes over them too
            Polyline l = toPolyline(p, 0.05);
            if (area({l}) < 0) std::ranges::reverse(l);
            over = unite(over, {l});
        }
        if (over.empty() && !m.outline.empty()) over = strip({toPolyline(m.outline, 0.05)}, 1);
        else over = grown(over, 1);
        const Reach reach{b->zMax, b->xMax, b->zMin, box};
        m.top = std::max(at + 0.01, over.empty() ? highest(reach, m) : highestOver(reach, m, over, true));
    }
    if (m.depths.empty()) op.depth = m.top - at;
}
} // namespace
bool samePlane(const MillOutline& a, const MillOutline& b) { return a.plane == b.plane && a.rolled == b.rolled && (a.plane != MillPlane::Tilted || std::abs(a.tilt - b.tilt) < 1e-4) && std::abs(std::remainder(a.angle - b.angle, 360.0)) < 1e-6 && std::abs(a.height - b.height) < 1e-6; }
void findOpenSides(const State& s, const TopoDS_Shape& body, Side side, bool hole, MillOutline& m) {
    // A wall is where something stands on one side of the line, just above it. When the line is the upper edge of the
    // wall, it goes down from there on the outside. A hole in a face does too, but the face is outside it.
    const cad::Plane p = millPlane(s, side, m);
    const gp_Trsf world = s.spindleFrame(side == Side::Sub);
    std::vector<gp_Pnt> at;
    for (const Segment& g : m.line) for (const double up : {0.05, -0.05}) for (const double off : {0.05, -0.05}) { // the inside first
        const Point d = directionAt(g, 0.5);
        const Point q = pointAt(g, 0.5) + Point{-d.x, d.z} * off;
        if (m.rolled) { const double a = radians(m.angle) + q.x / m.height, r = m.height + up; at.push_back(gp_Pnt(r * std::cos(a), r * std::sin(a), -q.z).Transformed(world)); }
        else at.push_back(p.at(q).Translated(gp_Vec(p.normal()) * up));
    }
    const std::vector<bool> there = cad::filled(body, at);
    m.open.clear();
    for (std::size_t i = 0; i < m.line.size(); ++i) {
        const bool over = there[4 * i] || there[4 * i + 1], edge = !hole && !there[4 * i + 2] && there[4 * i + 3];
        if (!over && !edge) m.open.push_back(m.line[i]);
    }
}
void besideTheWall(const State& s, const TopoDS_Shape& body, Side side, MillOutline& m) {
    if (isClosed(m.line, 1e-3) || m.rolled || m.line.empty()) return;
    const cad::Plane p = millPlane(s, side, m);
    const Point at = pointAt(m.line[0], 0.5), d = directionAt(m.line[0], 0.5), left{-d.x, d.z};
    const gp_Vec up = gp_Vec(p.normal()) * 0.05;
    const std::vector<bool> there = cad::filled(body, {p.at(at + left * 0.05).Translated(up), p.at(at - left * 0.05).Translated(up)});
    if (!there[0] && there[1]) m.line = reversed(m.line);
}
std::vector<std::optional<LineWall>> wallsAt(const State& s, const TopoDS_Shape& body, Side side, const std::vector<MillOutline>& lines) {
    std::vector<std::optional<LineWall>> out(lines.size());
    // Close to the line first, and then further out, where there is a radius at the foot of the wall.
    constexpr std::array kOut{0.05, 0.5, 2.0};
    std::vector<gp_Pnt> at;
    std::vector<std::pair<std::size_t, bool>> from; // the line, and whether its left side is inside
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const MillOutline& m = lines[i];
        if (m.rolled || !isClosed(m.line, 1e-3)) continue;
        const cad::Plane p = millPlane(s, side, m);
        const gp_Vec up = gp_Vec(p.normal()) * 0.05;
        const bool leftInside = area({toPolyline(m.line, 0.02)}) > 0;
        const std::size_t step = std::max<std::size_t>(1, m.line.size() / 6);
        for (std::size_t k = 0; k < m.line.size(); k += step) {
            if (distance(m.line[k].a, pointAt(m.line[k], 0.5)) < 0.2) continue;
            const Point c = pointAt(m.line[k], 0.5), d = directionAt(m.line[k], 0.5), left{-d.x, d.z};
            from.emplace_back(i, leftInside);
            for (const double w : kOut) for (const double h : {1.0, -1.0}) for (const double q : {1.0, -1.0}) at.push_back(p.at(c + left * (q * w)).Translated(up * h));
        }
    }
    if (at.empty()) return out;
    const std::vector<bool> there = cad::filled(body, at);
    std::vector<char> differs(lines.size(), 0), open(lines.size(), 0);
    for (std::size_t n = 0; n < from.size(); ++n) {
        const auto [i, leftInside] = from[n];
        std::optional<LineWall> here;
        for (std::size_t w = 0; w < kOut.size() && !here; ++w) {
            const std::size_t k = (n * kOut.size() + w) * 4;
            if (there[k] != there[k + 1]) here = LineWall{true, there[k] != leftInside};
            else if (w == 0 && !there[k] && there[k + 2] != there[k + 3]) { // nothing above it, unless a radius begins there
                here = LineWall{false, there[k + 2] != leftInside};
            }
        }
        if (!here) { open[i] = 1; continue; }
        // A pocket can be open to a side, and the walls that are there still tell where the tool has room.
        if (!out[i] || (here->rises && !out[i]->rises)) { if (out[i]) open[i] = 1; out[i] = here; }
        else if (out[i]->rises && !here->rises) open[i] = 1;
        else if (out[i]->inside != here->inside) differs[i] = 1;
    }
    for (std::size_t i = 0; i < out.size(); ++i) if (differs[i] || (open[i] && out[i] && !out[i]->rises)) out[i].reset(); // it is not the same all the way around
    return out;
}
void withoutHoles(const State& s, const Body& b, Side side, std::vector<MillOutline>& shapes) {
    if (shapes.size() < 2 || shapes[0].rolled) return;
    const auto mesh = milledModel(s, b, side);
    if (!mesh) return;
    Milling at;
    at.plane = shapes[0].plane; at.tilt = shapes[0].tilt; at.shapeAngle = shapes[0].angle;
    const Frame f = placeFrame(at, placeAngles(at).front(), s.machine ? *s.machine : integrexMachine());
    const double floor = shapes[0].height + 0.05;
    std::vector<Region> loops;
    for (const MillOutline& m : shapes) { Polyline l = toPolyline(m.line, 0.02); if (area({l}) < 0) std::ranges::reverse(l); loops.push_back({std::move(l)}); }
    std::vector<char> hole(shapes.size(), 0);
    for (std::size_t i = 0; i < shapes.size(); ++i) hole[i] = std::ranges::any_of(loops, [&](const Region& k) { return &k != &loops[i] && area(k) > area(loops[i]) && strictlyInside(k, loops[i][0][0]); }) ? 1 : 0;
    std::vector<std::optional<Box>> boxes;
    for (const Region& k : loops) boxes.push_back(bounds(k));
    for (const auto& t : mesh->triangles) {
        // What is left of the triangle over the floor, seen along the tool.
        Polyline seen;
        std::array<Point3, 3> p;
        for (std::size_t k = 0; k < 3; ++k) p[k] = f.local(mesh->nodes[static_cast<std::size_t>(t[k])]);
        if (std::max({p[0].z, p[1].z, p[2].z}) <= floor) continue;
        for (std::size_t k = 0; k < 3; ++k) {
            const Point3 a = p[k], c = p[(k + 1) % 3];
            if (a.z > floor) seen.push_back({a.x, a.y});
            if ((a.z > floor) != (c.z > floor)) { const Point3 q = lerp(a, c, (floor - a.z) / (c.z - a.z)); seen.push_back({q.x, q.y}); }
        }
        const auto box = seen.size() > 2 ? bounds({seen}) : std::nullopt;
        if (!box) continue;
        if (area({seen}) < 0) std::ranges::reverse(seen);
        for (std::size_t i = 0; i < loops.size(); ++i) {
            const auto& o = boxes[i];
            if (!hole[i] || !o || box->zMin > o->zMax || box->zMax < o->zMin || box->xMin > o->xMax || box->xMax < o->xMin) continue;
            if (area(intersect({seen}, grown(loops[i], -0.02))) > 1e-4) hole[i] = 0; // something stands in it
        }
    }
    std::size_t i = 0;
    std::erase_if(shapes, [&](const MillOutline&) { return hole[i++] != 0; });
}
void setArea(Operation& op, const std::vector<MillOutline>& from) {
    Milling& m = op.mill;
    m.shapes.clear();
    m.open.clear();
    for (const MillOutline& o : from) { m.plane = o.plane; m.tilt = o.tilt; m.shapeAngle = o.angle; m.shapeHeight = o.height; m.onCylinder = o.rolled; m.shapes.push_back(o.line); m.open.insert(m.open.end(), o.open.begin(), o.open.end()); }
}
namespace {
// The closed shapes in the geometry of an operation.
cad::Result<std::vector<MillOutline>> drawnShapes(const State& s, const Operation& op, const char* open) {
    std::vector<MillOutline> all;
    std::vector<int> left = op.features;
    while (!left.empty()) {
        const int first = left.front();
        const std::vector<int> one = s.sketch.connected(first).features;
        auto o = millOutline(s, {first}, op.side, lockOf(op));
        if (!o) return std::unexpected(o.error());
        if (!isClosed(o->line, 1e-3)) return std::unexpected(open);
        if (!all.empty() && !samePlane(all[0], *o)) return std::unexpected("The shapes have to lie in the same plane.");
        all.push_back(std::move(*o));
        std::erase_if(left, [&](int f) { return f == first || std::ranges::find(one, f) != one.end(); });
    }
    return all;
}
} // namespace
std::string refreshSurface(const State& s, Operation& op) {
    const Milling was = op.mill;
    followAim(s, op);
    if (op.features.empty()) return {};
    const auto all = drawnShapes(s, op, "The shape around the work has to be closed.");
    if (!all) { op.mill.plane = was.plane; op.mill.shapeAngle = was.shapeAngle; op.mill.tilt = was.tilt; return all.error(); } // where the old shape is
    setArea(op, *all);
    return {};
}
std::string refreshArea(const State& s, Operation& op) {
    Milling& m = op.mill;
    followAim(s, op);
    if (!op.features.empty()) {
        auto all = drawnShapes(s, op, "The shape has to be closed to clear an area.");
        if (!all) return all.error();
        if (m.area == RoughArea::Face) for (MillOutline& o : *all) o.open = o.line; // nothing stands around a flat that is drawn
        setArea(op, *all);
    } else if (m.shapes.empty() && m.area != RoughArea::Face) return {}; // it is chosen by Do It
    double at = m.shapeHeight;
    if (m.plane == MillPlane::Around && at < 1e-6) if (const auto b = bounds(s.stockSeen(op.side))) at = b->xMax;
    m.rolled = m.plane == MillPlane::Around ? at : 0;
    m.turning = m.turning || m.onCylinder;
    setHeights(s, op, at);
    return {};
}
std::string refreshMill(const State& s, Operation& op) {
    if (op.features.empty() && op.mill.outline.empty()) return {}; // it is chosen by Do It
    followAim(s, op);
    MillOutline now{op.mill.outline, op.mill.plane, op.mill.shapeAngle, op.mill.shapeHeight, {}, op.mill.tilt, op.mill.onCylinder};
    if (!op.features.empty()) {
        auto m = millOutline(s, op.features, op.side, lockOf(op));
        if (!m) return m.error();
        now = std::move(*m);
    }
    Milling& m = op.mill;
    m.plane = now.plane; m.tilt = now.tilt; m.onCylinder = now.rolled; m.shapeAngle = now.angle; m.shapeHeight = now.height;
    double at = now.height;
    if (now.plane == MillPlane::Around && at < 1e-6) if (const auto b = bounds(s.stockSeen(op.side))) at = b->xMax; // drawn through the centre line
    m.rolled = m.plane == MillPlane::Around ? at : 0;
    m.turning = m.turning || m.onCylinder;
    setHeights(s, op, at);
    op.line = millLine(now.line, markersOf(op));
    return op.line.empty() ? "The machining markers leave nothing of the shape." : "";
}
bool faceGroove(const std::vector<Tool>& tools, const Operation& op) {
    if (op.approach != Approach::Face) return false;
    return op.process == Process::Groove || (usesTool(op.process) && op.toolId >= 0 && op.toolId < static_cast<int>(tools.size()) && tools[static_cast<std::size_t>(op.toolId)].facing());
}
namespace {
Point pointOf(const Profile& line, std::size_t i) { return i < line.size() ? line[i].a : line.back().b; } // the last one has the number size()
// The corner of the front face that is nearest to the centre.
std::size_t frontCorner(const Profile& line) {
    std::size_t best = 0;
    for (std::size_t i = 1; i <= line.size(); ++i) if (const Point p = pointOf(line, i), q = pointOf(line, best); p.z > q.z + 1e-6 || (p.z > q.z - 1e-6 && p.x < q.x)) best = i;
    return best;
}
// Whether facing goes on to the centre: a part with a hole is still faced there when the stock is solid. Behind Z0 something
// may stand in front of the shape, such as the hub of a flange.
bool facesHole(const Profile& line, const Operation& op, const Markers& m, bool round) {
    if (op.approach != Approach::Face || line.empty() || m.beyondB > 0) return false;
    const std::size_t front = frontCorner(line);
    const Point p = pointOf(line, front);
    return (round || front < line.size()) && p.z > -0.02 && distance(m.b, p) < 1e-6;
}
} // namespace
Markers markersOf(const Operation& op, const Profile& line) {
    const Markers m = markersOf(op);
    if (line.empty()) return m;
    if (op.process == Process::Thread && distance(m.a, m.b) < 1e-9) return defaultMarkers(line, op.approach, false, true); // all the way round has two cylinders
    // All the way round a closed shape, from when that could be chosen.
    if (op.approach != Approach::Face && distance(m.a, m.b) < 1e-9) return {line.front().a, line.back().b, m.beyondA, m.beyondB};
    return markersOn(line, m);
}
Limits markerLimits(const Profile& line, const Operation& op, bool groove, bool round) {
    const Markers m = markersOf(op, line);
    Limits l = limitsBetween(line, m, op.approach);
    // Nothing is known about the material in front of a shape that starts behind the front face, so it is left alone.
    if (op.approach != Approach::Face && !l.zStart) if (const auto b = bounds({toPolyline(markedMaterial(line, m), 0.01)}); b && b->zMax < -1e-3) l.zStart = b->zMax;
    if (groove) {
        if (const auto b = bounds({toPolyline(markedLine(line, m), 0.01)})) { l.xMin = std::max(0.0, b->xMin); l.xMax = b->xMax; }
        return l;
    }
    if (facesHole(line, op, m, round)) l.xMin.reset();
    return l;
}
std::string refreshShape(const State& s, Operation& op) {
    const auto cut = cuttingProfile(s, op);
    if (!cut) { op.offShape = true; return cut.error(); }
    const Markers m = markersOf(op, *cut);
    const auto off = [&](Point p) { return distance(nearest(*cut, p).p, p) > 0.02; };
    op.offShape = !cut->empty() && distance(op.markerA, op.markerB) > 1e-9 && (off(op.markerA) || off(op.markerB));
    op.markerA = m.a; op.markerB = m.b; op.beyondA = m.beyondA; op.beyondB = m.beyondB;
    op.line = op.onLine ? markedLine(*cut, m) : Profile{};
    const Region stock = s.stockSeen(op.side);
    Profile line = *cut, whole = line;
    if (const std::size_t front = frontCorner(line); !faceGroove(s.tools, op) && facesHole(line, op, m, false)) { // without the hole, which the tool would go down into
        const auto edge = bounds(stock);
        if (front > 0) line.resize(front);
        else if (const Point mouth = line.front().a; m.beyondA <= 0 && edge && edge->xMax > mouth.x + 1e-3) line = {{{mouth.z, edge->xMax + 1}, mouth, {}, false}}; // only the hole is drawn
        whole = line;
    } else if (!op.features.empty()) if (const auto drawn = latheProfile(s, op.features, op.side); drawn && isClosed(*drawn, 1e-3)) whole = *drawn;
    // A corner at the front that is going to be broken is there on the shape as it was drawn. The cut comes from the air to it anyway.
    Markers made = m;
    if (const Profile way = markedLine(*cut, m); op.corners != Corners::Sharp && m.beyondA > 0 && !way.empty() && !way.front().center) {
        const Point u = (way.front().a - m.a) * (1 / m.beyondA);
        if (op.approach != Approach::Face && u.z > 0.93 && (op.approach == Approach::Inside ? -u.x : u.x) < 1e-3 && m.a.z > -1e-3) made.beyondA = 0; // sharp enough to be broken, and not inside the part
    }
    const bool longer = made.beyondA > 0 || made.beyondB > 0;
    auto c = cutShape(longer ? markedMaterial(line, made) : whole, op.approach, stock);
    if (!c && !(op.onLine && op.process == Process::Contour)) { op.offShape = op.offShape || op.process != Process::Thread; return c.error(); }
    if (!c) c = CutShape{}; // a straight line across has no area, but the tool can still follow it
    // Facing that starts past the end of a line inside the part leaves what is outside the start.
    if (op.approach == Approach::Face && m.beyondA > 0) if (const auto all = cutShape(whole, op.approach, stock)) {
        const auto part = bounds({toPolyline(markedLine(*cut, m), 0.01)}), box = bounds(all->region);
        if (part && box && part->xMax < box->xMax - 1e-6) c->region = unite(c->region, intersect(all->region, rectangle({box->zMin, box->zMax, part->xMax, box->xMax})));
    }
    op.shape = std::move(c->region);
    op.shapeArcs = std::move(c->arcs);
    return {};
}
Markers defaultMarkers(const Profile& line, Approach approach, bool groove, bool round) {
    if (line.empty()) return {};
    const auto point = [&](std::size_t i) { return pointOf(line, i); };
    const std::size_t n = line.size(), front = frontCorner(line);
    // A shape with an outside and a hole, also when it was drawn open at the back.
    const auto behind = [&](std::size_t i) { return point(i).z < point(front).z - 1e-6 && point(i).x > 1e-6; };
    const bool sides = round || (behind(0) && behind(n));
    Markers m{point(0), point(n), 0, 0};
    if (approach == Approach::Face) {
        const auto there = [&](std::size_t i) { return std::abs(point(i).z - point(front).z) < 1e-6; };
        if (groove) { // everything between the first and the last point at the front
            std::size_t first = 0, last = n;
            while (!there(first)) ++first;
            while (!there(last)) --last;
            return first < last ? Markers{point(first), point(last), 0, 0} : m;
        }
        std::size_t outer = front, inner = front; // only the front face; the rest of the shape is not faced unless it is asked for
        while (outer > 0 && !line[outer - 1].center && there(outer - 1)) --outer;
        if (sides && outer == front) { // the front is a point or an arc: from its largest diameter to its smallest
            while (outer > 0 && point(outer - 1).x > point(outer).x + 1e-6) --outer;
            while (inner < n && point(inner + 1).x < point(inner).x - 1e-6) ++inner;
        }
        return {point(outer), point(inner), 0, 0};
    }
    if (!sides || front == n) return m;
    m.a = point(front);
    if (approach == Approach::Outside) { // to the back, but not across it
        const double back = std::ranges::min(line, {}, [](const Segment& g) { return g.b.z; }).b.z;
        std::size_t last = front + 1;
        while (last < n && point(last).z > back + 1e-6) ++last;
        m.b = point(last);
    } else if (!groove) { // a bar comes through the smallest diameter. Clearance behind it is bored too, but a wide room is for the other side
        std::size_t last = front + 1;
        for (std::size_t i = last + 1; i <= n; ++i) if (point(i).x < point(last).x + 1e-6) last = i;
        // With no more of the outside than a chamfer, all of an open line is the hole.
        double outside = 0;
        for (std::size_t i = 0; i < front; ++i) outside = std::min(outside, point(i).z);
        if (!round && outside > point(last).z + 1e-6) return m;
        const double wide = point(last).x + 3;
        for (std::size_t i = last + 1; i <= n; ++i) if (point(i).x < wide && point(i).z < point(last).z - 1e-6) last = i;
        m.b = point(last);
    }
    return m;
}
Limits limitsBetween(const Profile& whole, const Markers& m, Approach approach) {
    Limits l;
    const auto all = bounds({toPolyline(whole, 0.01)}), part = bounds({toPolyline(markedLine(whole, m), 0.01)});
    if (!all || !part) return l;
    l.zEnd = part->zMin;
    if (approach == Approach::Face) {
        if (std::abs(part->xMin) > 1e-6) l.xMin = part->xMin; // below zero is past the centre
        if (m.beyondA > 0 && part->xMax < all->xMax - 1e-6) l.xMax = part->xMax; // what is outside the start stays
    } else if (part->zMax < all->zMax - 1e-6) l.zStart = part->zMax;
    return l;
}
std::optional<Measure> measure(const State& s, const Dimension& d) {
    const Element *a = s.sketch.find(d.on[0]), *b = s.sketch.find(d.on[1]);
    const Cs& cs = s.planes[static_cast<std::size_t>(d.plane)];
    const bool dia = s.setup.diameters && cs.lathe();
    const double k = dia ? 2 : 1;
    const QString x = dia ? QStringLiteral("⌀") : QString();
    Measure m;
    const auto line = [&m](Point p, Point q) { if (distance(p, q) > 1e-6) m.lines.push_back({p, q, {}, false}); };
    const auto arrow = [&](Point tip, Point from) { // the size follows the length it measures
        const double l = distance(tip, from);
        if (l < 1e-6) return;
        const Point u = (from - tip) * (1 / l), n{-u.x, u.z};
        const double size = std::min(2.0, l * 0.15);
        line(tip, tip + u * size + n * (size * 0.3));
        line(tip, tip + u * size - n * (size * 0.3));
    };
    const auto span = [&](Point p, Point q, Point p2, Point q2) { line(p, p2); line(q, q2); line(p2, q2); arrow(p2, q2); arrow(q2, p2); };
    // Two points, or a trimmed line.
    Point p, q;
    bool two = false;
    if (a && b && !a->feature() && !b->feature()) { p = a->p; q = b->p; two = true; }
    else if (a && !b && a->kind == Kind::Line && s.sketch.trimmed(a->id)) { const auto g = s.sketch.segments(a->id); p = g[0].a; q = g[0].b; two = true; }
    switch (d.kind) {
    case DimKind::Text: m.text = d.text; return m;
    case DimKind::Aligned: {
        if (!two || distance(p, q) < 1e-9) return {};
        const Point u = (q - p) * (1 / distance(p, q)), n{-u.x, u.z}, r = d.at - p;
        const double o = r.z * n.z + r.x * n.x;
        span(p, q, p + n * o, q + n * o);
        m.text = len(distance(p, q));
        return m;
    }
    case DimKind::Horizontal: if (!two) return {}; span(p, q, {p.z, d.at.x}, {q.z, d.at.x}); m.text = len(std::abs(p.z - q.z)); return m;
    case DimKind::Vertical: if (!two) return {}; span(p, q, {d.at.z, p.x}, {d.at.z, q.x}); m.text = len(std::abs(p.x - q.x)); return m;
    case DimKind::FromOriginH: if (!a || a->feature()) return {}; span({0, 0}, a->p, {0, d.at.x}, {a->p.z, d.at.x}); m.text = len(a->p.z); return m;
    case DimKind::FromOriginV: if (!a || a->feature()) return {}; span({0, 0}, a->p, {d.at.z, 0}, {d.at.z, a->p.x}); m.text = x + len(a->p.x * k); return m;
    case DimKind::Point: if (!a || a->feature()) return {}; line(a->p, d.at); arrow(a->p, d.at); m.text = (cs.lathe() ? "Z" : "H") + len(a->p.z) + "  " + (cs.lathe() ? "X" : "V") + x + len(a->p.x * k); return m;
    case DimKind::Radius: case DimKind::Diameter: {
        if (!a || a->kind != Kind::Circle) return {};
        const double l = std::max(1e-9, distance(d.at, a->p));
        const Point on = a->p + (d.at - a->p) * (a->radius / l);
        line(d.kind == DimKind::Radius ? a->p : a->p * 2 - on, l > a->radius ? d.at : on);
        arrow(on, a->p);
        if (d.kind == DimKind::Diameter) arrow(a->p * 2 - on, a->p);
        m.text = (d.kind == DimKind::Radius ? "R" : "⌀") + len(a->radius * (d.kind == DimKind::Radius ? 1 : 2));
        return m;
    }
    case DimKind::Angle: case DimKind::AngleToH: case DimKind::AngleToV: {
        if (!a || a->kind != Kind::Line || (d.kind == DimKind::Angle && (!b || b->kind != Kind::Line))) return {};
        Element axis;
        axis.kind = Kind::Line;
        axis.p = d.kind == DimKind::AngleToV ? Point{d.at.z, 0} : Point{0, 0};
        axis.angle = d.kind == DimKind::AngleToV ? std::numbers::pi / 2 : 0;
        const Element& o = d.kind == DimKind::Angle ? *b : axis;
        const auto hit = intersections(*a, o);
        double deg = std::abs(std::remainder((a->angle - o.angle) * 180 / std::numbers::pi, 180.0));
        if (!hit.empty()) { line(hit[0], hit[0] + a->dir() * std::copysign(distance(d.at, hit[0]), (d.at - hit[0]).z * a->dir().z + (d.at - hit[0]).x * a->dir().x));
                            line(hit[0], hit[0] + o.dir() * std::copysign(distance(d.at, hit[0]), (d.at - hit[0]).z * o.dir().z + (d.at - hit[0]).x * o.dir().x)); }
        m.text = num(deg) + "°";
        return m;
    }
    }
    return {};
}

Document::Document(QObject* parent) : QObject(parent) { reset(); }

void Document::reset() {
    auto s = std::make_shared<State>();
    s->machine = machine_;
    s->close = close_;
    s->placeSecond();
    history_ = {s};
    names_ = {QString()};
    at_ = 0;
    saved_ = s;
    path.clear();
    posted.clear();
    ++opened;
    emit changed();
}
void Document::push(const QString& what, std::shared_ptr<const State> next) {
    history_.resize(at_ + 1);
    names_.resize(at_ + 1);
    history_.push_back(std::move(next));
    names_.push_back(what);
    constexpr std::size_t kKeep = 200;
    if (history_.size() > kKeep) { history_.erase(history_.begin()); names_.erase(names_.begin()); }
    at_ = history_.size() - 1;
    emit changed();
}
void Document::undo() { if (canUndo()) { --at_; fitMachine(); emit changed(); } }
void Document::redo() { if (canRedo()) { ++at_; fitMachine(); emit changed(); } }
void Document::setMachine(const Machine& m) {
    if (machine_ && *machine_ == m) return;
    machine_ = std::make_shared<const Machine>(m);
    fitMachine();
}
void Document::setClose(bool on) { close_ = on; fitMachine(); }
void Document::fitMachine() {
    if (state().machine == machine_ && state().close == close_) return;
    auto s = std::make_shared<State>(state());
    s->machine = machine_;
    s->close = close_;
    s->placeSecond();
    if (saved_ == history_[at_]) saved_ = s;
    history_[at_] = std::move(s);
}

namespace {
QJsonArray json(Point p) { return {p.z, p.x}; }
Point point(const QJsonValue& v) { const auto a = v.toArray(); return {a.at(0).toDouble(), a.at(1).toDouble()}; }
QJsonArray json(const gp_XYZ& p) { return {p.X(), p.Y(), p.Z()}; }
gp_XYZ xyz(const QJsonValue& v) { const auto a = v.toArray(); return {a.at(0).toDouble(), a.at(1).toDouble(), a.at(2).toDouble()}; }
QJsonObject json(const Segment& s) {
    QJsonObject o{{"a", json(s.a)}, {"b", json(s.b)}};
    if (s.center) { o["c"] = json(*s.center); o["ccw"] = s.ccw; }
    return o;
}
Segment segment(const QJsonObject& o) {
    Segment s{point(o["a"]), point(o["b"]), {}, o["ccw"].toBool()};
    if (o.contains("c")) s.center = point(o["c"]);
    return s;
}
// One list of fields serves both reading and writing, so they cannot drift apart.
struct Writer {
    QJsonObject o;
    void operator()(const char* k, double& v) { o[k] = v; }
    void operator()(const char* k, int& v) { o[k] = v; }
    void operator()(const char* k, bool& v) { o[k] = v; }
    void operator()(const char* k, std::string& v) { o[k] = QString::fromStdString(v); }
    void operator()(const char* k, QString& v) { o[k] = v; }
    void operator()(const char* k, std::optional<double>& v) { if (v) o[k] = *v; }
    void operator()(const char* k, std::vector<Point>& v) { if (v.empty()) return; QJsonArray a; for (const Point p : v) a.append(json(p)); o[k] = a; }
    void operator()(const char* k, std::vector<double>& v) { if (v.empty()) return; QJsonArray a; for (const double d : v) a.append(d); o[k] = a; }
    void operator()(const char* k, std::vector<int>& v) { if (v.empty()) return; QJsonArray a; for (const int i : v) a.append(i); o[k] = a; }
    void operator()(const char* k, std::vector<CutData>& v) {
        if (v.empty()) return;
        QJsonArray a;
        for (const CutData& d : v) a.append(QJsonObject{{"material", d.material}, {"process", d.process}, {"vc", d.speed}, {"feed", d.feed}, {"depth", d.depth}, {"side", d.side}, {"tried", d.tried}, {"note", QString::fromStdString(d.note)}});
        o[k] = a;
    }
    void operator()(const char* k, std::vector<ModelPart>& v) { if (v.empty()) return; QJsonArray a; for (const ModelPart& p : v) a.append(QJsonArray{p.model, static_cast<int>(p.kind), p.size, p.depth, p.at.x, p.at.y, p.at.z, p.through}); o[k] = a; }
    void operator()(const char* k, std::vector<Hole>& v) { QJsonArray a; for (const Hole& h : v) a.append(QJsonArray{h.x, h.y, h.angle}); o[k] = a; }
    template <class E> requires std::is_enum_v<E> void operator()(const char* k, E& v) { o[k] = static_cast<int>(v); }
    template <class E> void range(const char* k, E& v, int) { (*this)(k, v); }
};
struct Reader {
    const QJsonObject& o;
    void operator()(const char* k, double& v) const { v = o[QLatin1String(k)].toDouble(v); }
    void operator()(const char* k, int& v) const { v = o[QLatin1String(k)].toInt(v); }
    void operator()(const char* k, bool& v) const { v = o[QLatin1String(k)].toBool(v); }
    void operator()(const char* k, std::string& v) const { v = o[QLatin1String(k)].toString(QString::fromStdString(v)).toStdString(); }
    void operator()(const char* k, QString& v) const { v = o[QLatin1String(k)].toString(v); }
    void operator()(const char* k, std::vector<Point>& v) const { v.clear(); for (const QJsonValue& p : o[QLatin1String(k)].toArray()) v.push_back(point(p)); }
    void operator()(const char* k, std::vector<double>& v) const { v.clear(); for (const QJsonValue& d : o[QLatin1String(k)].toArray()) v.push_back(d.toDouble()); }
    void operator()(const char* k, std::vector<int>& v) const { v.clear(); for (const QJsonValue& i : o[QLatin1String(k)].toArray()) v.push_back(i.toInt()); }
    void operator()(const char* k, std::vector<CutData>& v) const {
        v.clear();
        for (const QJsonValue& p : o[QLatin1String(k)].toArray()) {
            const auto d = p.toObject();
            v.push_back({d["material"].toInt(-1), d["process"].toInt(-1), d["vc"].toDouble(), d["feed"].toDouble(), d["depth"].toDouble(), d["side"].toDouble(), d["tried"].toBool(), d["note"].toString().toStdString()});
        }
    }
    void operator()(const char* k, std::vector<ModelPart>& v) const {
        v.clear();
        for (const QJsonValue& p : o[QLatin1String(k)].toArray()) { const auto a = p.toArray(); const auto d = [&](int i) { return a.at(i).toDouble(); }; v.push_back({a.at(0).toInt(), static_cast<ModelPart::Kind>(std::clamp(a.at(1).toInt(), 0, 3)), d(2), d(3), {d(4), d(5), d(6)}, a.at(7).toBool()}); }
    }
    void operator()(const char* k, std::vector<Hole>& v) const { v.clear(); for (const QJsonValue& p : o[QLatin1String(k)].toArray()) { const auto a = p.toArray(); v.push_back({a.at(0).toDouble(), a.at(1).toDouble(), a.at(2).toDouble()}); } }
    void operator()(const char* k, std::optional<double>& v) const { if (o.contains(QLatin1String(k))) v = o[QLatin1String(k)].toDouble(); }
    template <class E> void range(const char* k, E& v, int count) const {
        const int n = o[QLatin1String(k)].toInt(static_cast<int>(v));
        if (n >= 0 && n < count) v = static_cast<E>(n);
    }
};
template <class V> void fields(V&& f, Tool& t) {
    f("number", t.number); f("suffix", t.suffix); f("name", t.name); f.range("kind", t.kind, 9); f("nose", t.noseRadius);
    f("tip", t.tipAngle); f("lead", t.leadAngle); f("edge", t.edgeLength); f("width", t.width); f("diameter", t.diameter);
    f("point", t.pointAngle); f("centre", t.centre); f("pilot", t.pilotLength); f("body", t.bodyDiameter); f("chamfer", t.chamferDiameter); f("flare", t.flareRadius); f("b", t.bAxis); f.range("rotation", t.rotation, 2);
    f("tile", t.tile); f("comment", t.comment); f("holder", t.holder); f("material", t.material);
    f("insert", t.insert); f("type", t.insertType); f("style", t.style); f("ic", t.inscribed); f("thickness", t.thickness); f("clearance", t.clearanceAngle);
    f.range("form", t.threadForm, kThreadForms); f("full", t.fullProfile); f("pitchMin", t.pitchMin); f("pitchMax", t.pitchMax);
    f("otherCorner", t.otherCorner); f("crossing", t.crossing); f("inch", t.inch); f("faceMin", t.faceMin); f("faceMax", t.faceMax);
    f("flat", t.tipFlat); f("tooth", t.toothHeight); f("side", t.edgeOffset);
    f("shank", t.holderWidth); f("shankOffset", t.holderOffset); f("shankLength", t.holderLength); f("mount", t.mountDiameter); f("minHole", t.minHole); f("life", t.life); f("cutData", t.data);
    if (t.kind != ToolKind::Mill) return;
    Mill& m = t.mill;
    f.range("millForm", m.form, kMillForms); f("teeth", m.teeth); f("cut", m.cut); f("corner", m.corner); f("angle", m.angle); f("tipDiameter", m.tip);
    f("neck", m.neck); f("neckLength", m.neckLength); f("millShank", m.shank); f("rows", m.rows); f("outsideThread", m.outside); f("overCentre", m.centre);
    f("ramp", m.ramp); f("vc", m.speed); f("fz", m.feed); f("profile", m.drawn);
}
template <class V> void fields(V&& f, Operation& o) {
    f("id", o.id); f.range("process", o.process, kProcesses); f.range("approach", o.approach, 3); f.range("side", o.side, 2); f("tool", o.toolId);
    f("comment", o.comment); f("zStart", o.limits.zStart); f("zEnd", o.limits.zEnd); f("xMin", o.limits.xMin); f("xMax", o.limits.xMax);
    f("depthOfCut", o.depthOfCut); f("finishStock", o.finishStock); f("xStock", o.xStock); f("zStock", o.zStock); f("clearance", o.clearance);
    f("pullOff", o.pullOff); f("finishPass", o.finishPass); f("undercuts", o.undercuts); f("css", o.css); f("speed", o.cuttingSpeed);
    f("rpm", o.rpm); f("maxRpm", o.maxRpm); f("feed", o.feed); f("threadDiameter", o.threadDiameter);
    f("pitch", o.pitch); f("threadDepth", o.threadDepth); f("firstCut", o.firstCut); f("allowance", o.threadAllowance);
    f("springPasses", o.springPasses); f("threadCycle", o.threadCycle); f.range("threadForm", o.threadForm, kThreadForms);
    f("threadFromShape", o.threadFromShape); f("flankInfeed", o.flankInfeed); f("threadStarts", o.threadStarts); f("threadRunOut", o.threadRunOut); f("depth", o.depth); f("peck", o.peck); f.range("drillStart", o.drillStart, kDrillStarts); f("startDepth", o.startDepth); f("cutOffX", o.cutOffX);
    f("threadRunIn", o.threadRunIn); f("smallestCut", o.smallestCut); f("flankFree", o.flankFree); f("peckShort", o.peckShort);
    f.range("roughStyle", o.roughStyle, kRoughStyles); f("bothWays", o.bothWays); f("rampLayers", o.rampLayers); f("roundFeed", o.roundFeed);
    f.range("insertChange", o.insertChange, kInsertChanges); f("insertLength", o.insertLength); f("insertTime", o.insertTime);
    f("chipBreak", o.chipBreak); f("chipLength", o.chipLength); f("chipRetract", o.chipRetract);
    f("cuts", o.cuts); f("cutStep", o.cutStep); f("springCuts", o.springCuts); f("measure", o.measure); f("part", o.part);
    f.range("corners", o.corners, kCorners); f("cornerSize", o.cornerSize);
    f("slowLast", o.slowLast); f("slowFeed", o.slowFeed); f("slowRpm", o.slowRpm); f("edgeBreak", o.edgeBreak);
    f.range("grooveRough", o.grooveRough, kGrooveRoughs); f("roll", o.rollRadius); f("thinChips", o.thinChips); f.range("grooveFinish", o.grooveFinish, 3); f("grooveStock", o.grooveStock); f("stepover", o.stepover); f("grooveReverse", o.grooveReverse);
    f("zigzag", o.zigzag); f("peckFull", o.peckFull); f("peckFirst", o.peckFirst); f("peckRetract", o.peckRetract); f("firstFeed", o.firstFeed);
    f("code", o.code);
    f("tile", o.tile); f("link", o.link); f("model", o.model); f("step", o.step); f("lock", o.lockData); f("stop", o.stop); f("off", o.off); f("simulationStop", o.simulationStop); f("mayCutPart", o.mayCutPart); f("offShape", o.offShape); f("before", o.textBefore); f("after", o.textAfter);
    f("az", o.markerA.z); f("ax", o.markerA.x); f("bz", o.markerB.z); f("bx", o.markerB.x); f("endByMarker", o.endByMarker);
    f("beyondA", o.beyondA); f("beyondB", o.beyondB); f("onLine", o.onLine); f("within", o.within); f("reverse", o.reverse);
    f("entry", o.entry.on); f("entryRadius", o.entry.radius); f("entryAngle", o.entry.angle); f("entryLine", o.entry.length);
    f("exit", o.exit.on); f("exitRadius", o.exit.radius); f("exitAngle", o.exit.angle); f("exitLine", o.exit.length);
    if (choosesWay(o.process)) { f.range("wayIn", o.wayIn.kind, kWayKinds); f("wayInPoints", o.wayIn.points); f.range("wayOut", o.wayOut.kind, kWayKinds); f("wayOutPoints", o.wayOut.points); }
    if (mills(o.process)) {
        Milling& m = o.mill;
        f.range("plane", m.plane, kMillPlanes); f("tilt", m.tilt); f("cTurns", m.turning); f("onCylinder", m.onCylinder); f("rolled", m.rolled); f("startAngle", m.angle); f("places", m.count); f("evenly", m.even); f("stepAngle", m.step); f("centreX", m.centreX); f("centreY", m.centreY);
        f("top", m.top); f("millFeed", m.feed); f("dwell", m.dwell); f("climb", m.climb); f.range("holeWork", m.work, kHoleWorks); f("holes", m.holes); f("typedPlaces", m.typedPlaces); f("holeDiameter", m.holeDiameter); f("toTip", m.toTip); f("depthOfHole", m.depthOfHole); f("pastHole", m.pastHole);
        f("ownAim", m.ownAim); f.range("aimPlane", m.aimPlane, kMillPlanes); f("aimAngle", m.aimAngle); f("aimTilt", m.aimTilt); f("aimName", m.aimName);
        f("plungeFeed", m.plungeFeed); f("smooth", m.smooth); f("smoothLevel", m.smoothLevel); f("toolCheck", m.toolCheck); f("checkTolerance", m.checkTolerance); f("modelFaces", m.faces); f("modelFaceCount", m.faceCount); f("modelParts", m.from); f("modelChanged", m.modelChanged);
        if (followsShape(o.process) || clearsArea(o.process)) {
            f.range("height", m.height, 4); f("shapeHeight", m.shapeHeight); f("shapeAngle", m.shapeAngle); f("startAbove", m.above); f("floorStock", m.floorStock); f("lastCut", m.lastCut); f("depths", m.depths); f("spiral", m.spiral);
            f("sideCuts", m.sideCuts); f("sideStep", m.sideStep); f("nullCuts", m.nullCuts); f("overlap", m.overlap); f("roundCorners", m.roundCorners); f("compensation", m.compensation);
            if (followsShape(o.process)) {
                f("finishCut", m.finishCut); f("finishStep", m.finishStep); f("finishFeed", m.finishFeed); f("finishWhole", m.finishWhole); f("depthFirst", m.depthFirst); f("bothWays", m.bothWays);
                f("entryFeed", m.entryFeed); f("exitFeed", m.exitFeed); f("startMore", m.startMore); f("endMore", m.endMore); f("loopCorners", m.loopCorners); f("thickness", m.thickness); f("wallAngle", m.wallAngle);
                f("toolBefore", m.before); f("beforeStock", m.beforeStock);
            }
            f("ramp", m.ramp); f("rampAngle", m.rampAngle); f("innerFeed", m.innerFeed); f("millChamfer", m.chamfer); f("chamferBelow", m.chamferBelow);
        }
        if (followsModel(o.process)) {
            f.range("height", m.height, 4); f("shapeHeight", m.shapeHeight); f("shapeAngle", m.shapeAngle); f.range("surface", m.surface, 3); f.range("way", m.way, 4); f("rowAngle", m.rowAngle);
            f("sideStep", m.sideStep); f("overlap", m.overlap); f("steep", m.steep); f("slopeFrom", m.slopeFrom); f("slopeTo", m.slopeTo); f("onlyLeft", m.onlyLeft); f("leftOver", m.leftOver); f.range("border", m.border, 3); f("linkFeed", m.linkFeed);
        }
        if (o.process == Process::MillThread) {
            f("threadOutside", m.threadOutside); f("threadLeft", m.threadLeft); f("threadUp", m.threadUp); f("evenChip", m.evenChip);
            f("sideCuts", m.sideCuts); f("nullCuts", m.nullCuts); f("compensation", m.compensation); f("innerFeed", m.innerFeed);
        }
        if (clearsArea(o.process)) {
            f.range("area", m.area, 4); f.range("way", m.way, 6); f("rowAngle", m.rowAngle); f("edgesOpen", m.openEdges); f.range("entryKind", m.entry, 5); f("spiralDiameter", m.spiralDiameter);
            f("holeX", m.holeX); f("holeY", m.holeY); f("toolBefore", m.before); f("beforeStock", m.beforeStock);
            f("minRadius", m.minRadius); f("lift", m.lift); f("linkFeed", m.linkFeed);
            f("slotFeed", m.slotFeed); f("cornerFeed", m.cornerFeed); f("ringRadius", m.ringRadius); f("rollIn", m.rollIn); f("holderClear", m.holderClear); f("stepFeed", m.stepFeed); f("leastStep", m.leastStep);
            f("circles", m.circles); f("cutBothWays", m.bothWays); f("backFeed", m.backFeed); f("evenFeed", m.evenFeed); f("entryRpm", m.entryRpm); f("entryDwell", m.entryDwell); f("firstMore", m.firstMore); f("stayDown", m.stayDown);
            f("stepUp", m.stepUp); f("onlyLeft", m.onlyLeft); f("leftOver", m.leftOver); f.range("border", m.border, 3);
        }
    }
    f("transferW", o.transferW); f("press", o.pressDistance); f("pressFeed", o.pressFeed); f("thrust", o.thrust); f("orient", o.orient); f("keepHold", o.keepHold); f("c1", o.mainAngle); f("c2", o.secondAngle);
}
template <class V> void fields(V&& f, Home& h) { f("xOn", h.xOn); f("x", h.x); f("zOn", h.zOn); f("z", h.z); }
template <class V> void fields(V&& f, Chucking& c) {
    f("on", c.on); f("chuck", c.chuck); f.range("jaws", c.jaws, kJawKinds); f("jawLength", c.jawLength); f("jawWidth", c.jawWidth); f("jawHeight", c.jawHeight);
    f("count", c.count); f("angle", c.angle); f("segmentDiameter", c.segmentDiameter); f("segmentGap", c.segmentGap); f("endRadius", c.endRadius);
    f("grip", c.grip); f("front", c.front); f("diameter", c.diameter); f("inner", c.inner); f("each", c.each); f("holdStep", c.holdStep); f("maxRpm", c.maxRpm);
}
template <class V> void fields(V&& f, JawStep& s) { f("depth", s.depth); f("diameter", s.diameter); f("angle", s.angle); f("radius", s.radius); }
template <class V> void fields(V&& f, JawShape& j) {
    f("name", j.name); f("comment", j.comment); f("length", j.length); f("width", j.width); f("height", j.height); f("inner", j.inner);
    f("endRadius", j.endRadius); f("noseWidth", j.noseWidth); f("noseAngle", j.noseAngle); f("chamfer", j.chamfer);
}
template <class V> void fields(V&& f, Block& b) { f("on", b.on); f("x", b.x); f("y", b.y); f("zeroX", b.zeroX); f("zeroY", b.zeroY); f("zeroBelow", b.zeroBelow); }
QJsonObject json(Block b) { Writer w; fields(w, b); return w.o; }
Block block(const QJsonValue& v) { const QJsonObject o = v.toObject(); Block b; fields(Reader{o}, b); return b; }
template <class V> void fields(V&& f, JobInfo& i) {
    f("customer", i.customer); f("order", i.order); f("drawing", i.drawing); f("revision", i.revision); f("quantity", i.quantity);
    f("programmer", i.programmer); f("date", i.date); f("clamping", i.clamping); f("notes", i.notes);
}
template <class V> void fields(V&& f, JawPlace& p) { f("radius", p.radius); f("angle", p.angle); }
template <class V> void fields(V&& f, Machine& m) { // what came with milling; the rest is read and written by hand
    f.range("kind", m.kind, 3); f("travelX", m.travel[0]); f("travelY", m.travel[1]); f("travelZ", m.travel[2]); f("rapid", m.rapid); f("millRpm", m.millRpm); f("mainRpm", m.turnRpm[0]); f("secondRpm", m.turnRpm[1]);
    f("taper", m.taper); f("toolPlaces", m.toolPlaces); f("tableX", m.tableX); f("tableY", m.tableY); f("post", m.post);
    f("toolCheck", m.toolCheck.on); f("checkBefore", m.toolCheck.before); f("checkCode", m.toolCheck.code); f("checkAfter", m.toolCheck.after); f("checkTolerance", m.toolCheck.tolerance);
    f("smoothing", m.smoothing.on); f("smoothingCode", m.smoothing.code); f("smoothingOff", m.smoothing.off); f("smoothingFirst", m.smoothing.first); f("smoothingLast", m.smoothing.last); f("smoothingUsual", m.smoothing.usual);
}
template <class V> void fields(V&& f, ChuckType& c) { f("id", c.id); f("name", c.name); f("diameter", c.diameter); f("height", c.height); f("bore", c.bore); f("main", c.main); f("second", c.second); f("maxRpm", c.maxRpm); }
template <class V> void fields(V&& f, Element& e) {
    f("id", e.id); f.range("kind", e.kind, 4); f("group", e.group); f("plane", e.plane); f("depth", e.depth); f("h", e.p.z); f("v", e.p.x);
    f("angle", e.angle); f("r", e.radius); f("ccw", e.ccw); f("major", e.major); f("air", e.air); f("rapid", e.rapid); f("l0", e.links[0]); f("l1", e.links[1]);
}
QJsonArray json(const Region& r) { QJsonArray out; for (const Polyline& l : r) { QJsonArray a; for (const Point p : l) a.append(json(p)); out.append(a); } return out; }
Region region(const QJsonValue& v) { Region r; for (const auto l : v.toArray()) { Polyline o; for (const auto p : l.toArray()) o.push_back(point(p)); r.push_back(std::move(o)); } return r; }
QJsonObject json(Operation o) {
    Writer w;
    fields(w, o);
    if (!o.shape.empty() || !o.features.empty()) {
        QJsonArray arcs, features;
        for (const Segment& a : o.shapeArcs) arcs.append(json(a));
        for (const int f : o.features) features.append(f);
        w.o["shape"] = json(o.shape); w.o["arcs"] = arcs; w.o["features"] = features;
    }
    if (!o.line.empty()) { QJsonArray line; for (const Segment& a : o.line) line.append(json(a)); w.o["line"] = line; }
    if (!o.mill.outline.empty()) { QJsonArray line; for (const Segment& a : o.mill.outline) line.append(json(a)); w.o["outline"] = line; }
    if (!o.mill.shapes.empty()) { QJsonArray all; for (const Profile& s : o.mill.shapes) { QJsonArray line; for (const Segment& a : s) line.append(json(a)); all.append(line); } w.o["shapes"] = all; }
    if (!o.mill.open.empty()) { QJsonArray line; for (const Segment& a : o.mill.open) line.append(json(a)); w.o["open"] = line; }
    QJsonArray coolants;
    for (const CoolantUse& c : o.coolants) coolants.append(QJsonObject{{"id", QString::fromStdString(c.id)}, {"level", QString::fromStdString(c.level)}});
    w.o["coolants"] = coolants;
    return w.o;
}
Operation operation(const QJsonObject& o) {
    Operation p;
    fields(Reader{o}, p);
    if (p.process == Process::Thread || p.process == Process::Drill || mills(p.process)) p.css = false; // these turn with one speed, whatever an older version has written
    if (Milling& m = p.mill; m.ownAim && !o.contains("aimPlane")) { m.aimPlane = m.plane; m.aimAngle = m.shapeAngle; m.aimTilt = m.tilt; } // from when only work on a model had it
    if (!o.contains("toolBefore") && o["before"].isDouble()) p.mill.before = o["before"].toDouble(); // it had the same name as the lines before
    if (o.contains("coolants")) for (const auto c : o["coolants"].toArray()) p.coolants.push_back({c.toObject()["id"].toString().toStdString(), c.toObject()["level"].toString().toStdString()});
    else if (o["coolant"].toBool(true)) p.coolants = {{"high", "10 bar"}}; // what older files meant by "coolant"
    p.shape = region(o["shape"]);
    for (const auto a : o["arcs"].toArray()) if (const Segment g = segment(a.toObject()); g.center) p.shapeArcs.push_back(g);
    for (const auto f : o["features"].toArray()) p.features.push_back(f.toInt());
    for (const auto a : o["line"].toArray()) p.line.push_back(segment(a.toObject()));
    for (const auto a : o["outline"].toArray()) p.mill.outline.push_back(segment(a.toObject()));
    for (const auto l : o["shapes"].toArray()) { Profile s; for (const auto a : l.toArray()) s.push_back(segment(a.toObject())); p.mill.shapes.push_back(std::move(s)); }
    for (const auto a : o["open"].toArray()) p.mill.open.push_back(segment(a.toObject()));
    return p;
}
} // namespace

// ---- Drawn jaws. The files are in millimetres.
namespace {
QJsonObject json(JawShape j) {
    Writer w;
    fields(w, j);
    QJsonArray steps;
    for (JawStep& s : j.steps) { Writer one; fields(one, s); steps.append(one.o); }
    w.o["steps"] = steps;
    return w.o;
}
JawShape jawShape(const QJsonObject& o) {
    JawShape j;
    fields(Reader{o}, j);
    j.steps.clear();
    for (const auto v : o["steps"].toArray()) { const QJsonObject s = v.toObject(); if (j.steps.size() < kMaxJawSteps) fields(Reader{s}, j.steps.emplace_back()); }
    return j;
}
} // namespace
QString& jawDir() { static QString dir = QCoreApplication::applicationDirPath() + "/jaws"; return dir; }
QStringList jawFiles() { return QDir(jawDir()).entryList({"*.ncamjaw"}, QDir::Files, QDir::Name | QDir::IgnoreCase); }
std::optional<JawShape> loadJaw(const QString& name) {
    QFile f(jawDir() + "/" + QFileInfo(name).fileName());
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    if (o["format"].toString() != "nordcam-jaw") return {};
    JawShape j = jawShape(o);
    if (!j.problem().empty()) return {};
    j.name = QFileInfo(name).completeBaseName().toStdString(); // a file that was given another name
    return j;
}
QString saveJaw(const QString& name, const JawShape& given) {
    if (const std::string p = given.problem(); !p.empty()) return coreText(p);
    JawShape j = given;
    j.name = QFileInfo(name).completeBaseName().toStdString();
    const QString file = jawDir() + "/" + QFileInfo(name).fileName();
    QDir().mkpath(jawDir());
    QSaveFile f(file);
    if (!f.open(QIODevice::WriteOnly)) return QDir::toNativeSeparators(file) + "\n" + f.errorString();
    QJsonObject o = json(j);
    o["format"] = "nordcam-jaw";
    f.write(QJsonDocument(o).toJson());
    return f.commit() ? QString() : QDir::toNativeSeparators(file) + "\n" + f.errorString();
}

QString& machineDir() { static QString dir = QCoreApplication::applicationDirPath() + "/mdd"; return dir; }
QString postDir() { return QCoreApplication::applicationDirPath() + "/posts"; }
std::optional<Box3> boxOf(const TopoDS_Shape& s) {
    Bnd_Box b;
    BRepBndLib::AddOptimal(s, b, false, false);
    if (b.IsVoid()) return {};
    Box3 o;
    b.Get(o.x0, o.y0, o.z0, o.x1, o.y1, o.z1);
    return o;
}
QStringList machineFiles() { return QDir(machineDir()).entryList({"*.mdd"}, QDir::Files); }
QString machineFile(const QString& name) { return machineDir() + "/" + QFileInfo(name).fileName(); }
namespace {
std::optional<Machine> readMachine(const QString& file) {
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    if (o["format"].toString() != "nordcam-mdd") return {};
    const auto text = [](const QJsonValue& v) { return v.toString().toStdString(); };
    Machine m = integrexMachine(); // an older file says nothing about spindles and chucks
    m.name = text(o["name"]);
    m.coolantOff = text(o["coolantOff"]);
    m.coolants.clear();
    m.spindles = std::clamp(o["spindles"].toInt(m.spindles), 1, 2);
    m.spindleDistance = o["spindleDistance"].toDouble(m.spindleDistance);
    m.toolChange = o["toolChange"].toDouble(m.toolChange);
    if (o.contains("chucks")) {
        m.chucks.clear();
        for (const auto v : o["chucks"].toArray()) { const QJsonObject c = v.toObject(); fields(Reader{c}, m.chucks.emplace_back()); }
    }
    fields(Reader{o}, m);
    if (!o.contains("toolCheck") && (m.kind != MachineKind::MillTurn || m.post != integrexMachine().post)) m.toolCheck = {}; // only known for this one
    if (!o.contains("smoothing") && (m.kind != MachineKind::MillTurn || m.post != integrexMachine().post)) m.smoothing = {};
    for (const auto v : o["coolants"].toArray()) {
        const QJsonObject c = v.toObject();
        CoolantType t{text(c["id"]), text(c["name"]), text(c["code"]), {}, c["standard"].toBool(), text(c["standardLevel"])};
        for (const auto l : c["levels"].toArray()) t.levels.push_back({text(l.toObject()["name"]), text(l.toObject()["code"])});
        m.coolants.push_back(std::move(t));
    }
    return m;
}
} // namespace
std::optional<Machine> loadMachine(const QString& name) { return readMachine(machineFile(name)); }
void adoptOldMachines(const QString& from) {
    for (const QString& name : QDir(from).entryList({"*.mdd"}, QDir::Files)) {
        const QString old = from + "/" + name;
        const auto mine = readMachine(old), there = loadMachine(name);
        if (!mine || (there && !(*there == integrexMachine()))) continue; // never over one that has been changed
        if (saveMachine(name, *mine).isEmpty()) QFile::rename(old, old + ".moved");
    }
}
QByteArray machineText(const Machine& m) {
    const auto q = [](const std::string& s) { return QString::fromStdString(s); };
    QJsonArray coolants;
    for (const CoolantType& t : m.coolants) {
        QJsonArray levels;
        for (const CoolantLevel& l : t.levels) levels.append(QJsonObject{{"name", q(l.name)}, {"code", q(l.code)}});
        coolants.append(QJsonObject{{"id", q(t.id)}, {"name", q(t.name)}, {"code", q(t.code)}, {"levels", levels}, {"standard", t.standard}, {"standardLevel", q(t.standardLevel)}});
    }
    QJsonArray chucks;
    for (ChuckType c : m.chucks) { Writer w; fields(w, c); chucks.append(w.o); }
    Writer w{QJsonObject{{"format", "nordcam-mdd"}, {"name", q(m.name)}, {"coolantOff", q(m.coolantOff)}, {"coolants", coolants},
        {"spindles", m.spindles}, {"spindleDistance", m.spindleDistance}, {"toolChange", m.toolChange}, {"chucks", chucks}}};
    { Machine own = m; fields(w, own); }
    return QJsonDocument(w.o).toJson();
}
QString saveMachine(const QString& name, const Machine& m) {
    const QString file = machineFile(name);
    QDir().mkpath(QFileInfo(file).path());
    QSaveFile f(file);
    if (!f.open(QIODevice::WriteOnly)) return QDir::toNativeSeparators(file) + "\n" + f.errorString();
    f.write(machineText(m));
    return f.commit() ? QString() : QDir::toNativeSeparators(file) + "\n" + f.errorString();
}

std::expected<QString, QString> createMachine(const QString& name, Machine from) {
    QString base = name.trimmed().toLower().replace(QRegularExpression("[^\\p{L}\\p{N}]+"), "-");
    base = base.replace(QRegularExpression("^-+|-+$"), "");
    if (base.isEmpty()) return std::unexpected(Document::tr("Give the machine a name."));
    const QString file = base + ".mdd";
    if (machineFiles().contains(file, Qt::CaseInsensitive)) return std::unexpected(Document::tr("There is already a machine with this name."));
    from.name = name.trimmed().toStdString();
    if (const QString e = saveMachine(file, from); !e.isEmpty()) return std::unexpected(e);
    return file;
}

namespace {
// The lowest version of the file that an older program can read right. Count it up when a field comes that changes the NC code:
// a program that does not know the field would skip it in silence, and make another program for the machine.
constexpr int kFileVersion = 9;
QByteArray sumOf(const QByteArray& b) { return QCryptographicHash::hash(b, QCryptographicHash::Sha1); }

// A model as text. Writing a large one takes time, and models are seldom changed, so the last ones are remembered.
struct ShapeText { TopoDS_Shape shape; QByteArray text; };
std::mutex shapeTextLock;
std::deque<ShapeText> shapeTexts; // the one used last is first
std::size_t shapeTextsKept = 16;
void keepTexts(std::size_t models) { // room for all the models of a part, and for some of them as they were before
    const std::lock_guard hold(shapeTextLock);
    shapeTextsKept = std::max<std::size_t>(16, models + 8);
}
void rememberText(const TopoDS_Shape& shape, QByteArray text) {
    const std::lock_guard hold(shapeTextLock);
    shapeTexts.push_front({shape, std::move(text)});
    while (shapeTexts.size() > shapeTextsKept) shapeTexts.pop_back();
}
QByteArray textOf(const TopoDS_Shape& shape) {
    {
        const std::lock_guard hold(shapeTextLock);
        if (const auto i = std::ranges::find_if(shapeTexts, [&](const ShapeText& t) { return t.shape.IsEqual(shape); }); i != shapeTexts.end()) {
            std::rotate(shapeTexts.begin(), i, i + 1);
            return shapeTexts.front().text;
        }
    }
    QByteArray text = qCompress(QByteArray::fromStdString(cad::toText(shape))).toBase64();
    rememberText(shape, text);
    return text;
}
} // namespace
QByteArray Document::contents(const QJsonObject& more) const {
    State s = state();
    QJsonObject root = more;
    root["format"] = "nordcam";
    root["version"] = kFileVersion;
    root["savedWith"] = QCoreApplication::applicationVersion();
    root["setup"] = QJsonObject{{"name", s.setup.name}, {"number", s.setup.programNumber}, {"stockDiameter", s.setup.stockDiameter},
        {"stockBore", s.setup.stockBore}, {"face", s.setup.faceAllowance}, {"back", s.setup.backAllowance}, {"length", s.setup.partLength}, {"post", s.setup.post}, {"mdd", s.setup.machine},
        {"comment", s.setup.comment}, {"material", s.setup.material}, {"diameters", s.setup.diameters}, {"clearance", s.setup.clearance}, {"tolerance", s.setup.tolerance}, {"inch", s.setup.inch}, {"cutterCentre", s.setup.cutterCentre}, {"block", json(s.setup.block)}};
    { Writer w; fields(w, s.setup.info); root["info"] = w.o; }
    QJsonArray chucking;
    for (Chucking& c : s.setup.chucking) {
        Writer w;
        fields(w, c);
        QJsonArray places;
        for (JawPlace& p : c.places) { Writer one; fields(one, p); places.append(one.o); }
        w.o["places"] = places;
        if (c.drawn) w.o["drawn"] = json(*c.drawn);
        chucking.append(w.o);
    }
    Writer home;
    fields(home, s.setup.home);
    root["home"] = home.o;
    root["chucking"] = chucking;
    QJsonArray bodies, geometry, planes, arcs, tools, operations, processes, groups, dimensions;
    keepTexts(s.bodies.size());
    for (const Body& b : s.bodies)
        bodies.append(QJsonObject{{"uid", b.uid}, {"name", b.name}, {"visible", b.visible}, {"second", b.second}, {"material", b.material}, {"colour", b.colour}, {"comment", b.comment}, {"shape", QString::fromLatin1(textOf(b.shape))}});
    for (Element& e : s.sketch.items) {
        Writer w;
        fields(w, e);
        if (!e.curve.empty()) { QJsonArray c; for (const Point p : e.curve) c.append(json(p)); w.o["curve"] = c; }
        geometry.append(w.o);
    }
    for (const Cs& p : s.planes) planes.append(QJsonObject{{"name", QString::fromStdString(p.name)}, {"category", p.category}, {"second", p.second}, {"origin", json(p.origin.XYZ())}, {"h", json(p.h.XYZ())}, {"v", json(p.v.XYZ())}});
    for (const Segment& a : s.partArcs) arcs.append(json(a));
    for (Tool& t : s.tools) { Writer w; fields(w, t); tools.append(w.o); }
    for (const Operation& o : s.operations) operations.append(json(o));
    for (const ProcessTile& p : s.processes) processes.append(QJsonObject{{"tile", p.tile}, {"process", p.hasProcess}, {"tool", p.hasTool}, {"op", json(p.op)}});
    for (const Workgroup& g : s.groups) groups.append(QJsonObject{{"number", g.number}, {"name", g.name}, {"category", g.category}, {"visible", g.visible}, {"stock", g.stock}});
    for (const Dimension& d : s.dimensions)
        dimensions.append(QJsonObject{{"id", d.id}, {"kind", static_cast<int>(d.kind)}, {"a", d.on[0]}, {"b", d.on[1]}, {"at", json(d.at)}, {"text", d.text}, {"group", d.group}, {"plane", d.plane}});
    root["bodies"] = bodies; root["geometry"] = geometry; root["planes"] = planes; root["activePlane"] = s.activePlane;
    root["part"] = json(s.part); root["arcs"] = arcs; root["tools"] = tools; root["operations"] = operations; root["processes"] = processes;
    root["groups"] = groups; root["dimensions"] = dimensions; root["activeGroup"] = s.activeGroup; root["stock"] = json(s.stock); root["nextUid"] = s.nextUid; root["nextId"] = s.sketch.nextId;
    root["partFrom"] = static_cast<int>(s.partFrom); root["partId"] = s.partId;
    root["stockFrom"] = static_cast<int>(s.stockFrom); root["stockId"] = s.stockId;
    root["groupCategories"] = QJsonArray::fromStringList(s.groupCategories); root["planeCategories"] = QJsonArray::fromStringList(s.planeCategories);
    root["standardPlanes"] = true; root["secondZ"] = s.secondZ; root["ownLength"] = s.setup.ownLength;
    const SecondStock& own = s.setup.second;
    QJsonArray secondArcs;
    for (const Segment& a : s.second.partArcs) secondArcs.append(json(a));
    root["second"] = QJsonObject{{"on", own.on}, {"diameter", own.diameter}, {"bore", own.bore}, {"face", own.face}, {"back", own.back}, {"length", own.length}, {"ownLength", own.ownLength}, {"block", json(own.block)},
        {"partFrom", static_cast<int>(s.second.partFrom)}, {"partId", s.second.partId}, {"stockFrom", static_cast<int>(s.second.stockFrom)}, {"stockId", s.second.stockId},
        {"part", json(s.second.part)}, {"arcs", secondArcs}, {"stock", json(s.second.stock)}};
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}
namespace {
QByteArray sumOfPart(const QByteArray& contents) { return QCryptographicHash::hash(contents, QCryptographicHash::Sha256).toHex(); }
}
QByteArray Document::file() const {
    QByteArray all = contents();
    const Paths p = calculated ? calculated() : Paths{};
    if (p.data.isEmpty() || !all.endsWith('}')) return all;
    const QJsonObject o{{"part", QString::fromLatin1(sumOfPart(all))}, {"madeBy", QString::fromLatin1(p.madeBy)}, {"data", QString::fromLatin1(p.data.toBase64())}};
    all.chop(1);
    return all + ",\"paths\":" + QJsonDocument(o).toJson(QJsonDocument::Compact) + "}";
}
QString Document::save(const QString& file) {
    QSaveFile f(file); // the old file survives if anything goes wrong
    if (!f.open(QIODevice::WriteOnly)) return f.errorString();
    const QByteArray all = this->file();
    f.write(all);
    if (!f.commit()) return f.errorString();
    path = QFileInfo(file).absoluteFilePath(); // the folder that the program was started from is another one next time
    onDisk_ = sumOf(all);
    savedWith = QCoreApplication::applicationVersion();
    ++saves;
    saved_ = history_[at_];
    emit changed();
    return {};
}
bool Document::changedOnDisk() const {
    if (path.isEmpty() || onDisk_.isEmpty()) return false;
    QFile f(path);
    return f.open(QIODevice::ReadOnly) && sumOf(f.readAll()) != onDisk_;
}
QString Document::saveDefault(const QString& file) {
    Document d;
    State s;
    s.setup = state().setup;
    s.setup.name = "PART";
    s.setup.comment.clear();
    s.setup.info = {{}, {}, {}, {}, {}, s.setup.info.programmer, {}, {}, {}}; // the rest belongs to this part
    for (Chucking& c : s.setup.chucking) c.maxRpm = 0; // it is for this part in these jaws
    s.tools = state().tools;
    d.edit({}, [&](State& n) { n = s; });
    return d.save(file);
}
void Document::begin(const QString& defaults) {
    if (!QFile::exists(defaults) || !open(defaults, QString(), true).isEmpty()) reset();
}

namespace {
// Version 1 kept loose segments; join them into shapes again.
void readOldGeometry(State& s, const QJsonArray& items) {
    std::map<std::pair<int, int>, cad::Extracted> parts;
    for (const auto v : items) {
        const QJsonObject o = v.toObject();
        const Segment g = segment(o);
        auto& e = parts[{std::clamp(o["group"].toInt() + 1, 1, static_cast<int>(s.groups.size())), std::clamp(o["plane"].toInt(), 0, static_cast<int>(s.planes.size()) - 1)}];
        if (!g.center && distance(g.a, g.b) < 1e-7) e.points.push_back(g.a); else e.segments.push_back(g);
    }
    const int group = s.activeGroup, plane = s.activePlane;
    for (const auto& [where, e] : parts) { std::tie(s.activeGroup, s.activePlane) = where; s.addExtracted(e); }
    s.activeGroup = group;
    s.activePlane = plane;
}
} // namespace

namespace {
// Lines to turn run the way the tool goes, and in older files some ran the other way. The tool still goes as it did, and the
// operation is at once what it would be after the first change.
void bringUpToDate(const State& s, Operation& o) {
    if (mills(o.process) || (o.features.empty() && !(o.model && o.approach == Approach::Face))) return;
    if (o.onLine && o.process == Process::Contour) if (const auto cut = cuttingProfile(s, o); cut && !cut->empty()) {
        double along = 0;
        for (const Segment& g : o.line) {
            if (const Point middle = pointAt(g, 0.5); distance(nearest(*cut, middle).p, middle) > 1e-3) continue;
            const OnProfile a = nearest(*cut, pointAt(g, 0.45)), b = nearest(*cut, pointAt(g, 0.55));
            along += (a.segment == b.segment ? a.t < b.t : a.segment < b.segment) ? lengthOf(g) : -lengthOf(g);
        }
        if (along < 0) o.reverse = !o.reverse;
        // All the way round was no way to face a shape, and has no line to follow.
        if (o.approach == Approach::Face && distance(o.markerA, o.markerB) < 1e-9 && goesRound(s, o)) { const Markers m = defaultMarkers(*cut, o.approach, false, true); o.markerA = m.a; o.markerB = m.b; }
    }
    refreshShape(s, o);
}
} // namespace
QString Document::load(const QString& file) { return open(file, file, true); }
QString Document::restore(const QString& file, const QString& part) { return open(file, part, false); }
QString Document::open(const QString& file, const QString& part, bool saved) {
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) return f.errorString();
    QJsonParseError error;
    const QByteArray all = f.readAll();
    QJsonObject root = QJsonDocument::fromJson(all, &error).object();
    if (error.error != QJsonParseError::NoError) return error.errorString();
    Paths found;
    if (const QJsonObject p = root.take("paths").toObject(); !p.isEmpty()) found = {p["madeBy"].toString().toLatin1(), QByteArray::fromBase64(p["data"].toString().toLatin1()), p["part"].toString().toLatin1()};
    // Somebody has changed the file by hand: then the paths in it are not for it any more.
    if (const auto at = all.lastIndexOf(",\"paths\":"); at < 0 || sumOfPart(all.left(at) + "}") != found.part) found = {};
    if (root["format"].toString() != "nordcam") return tr("This is not a NordCAM file.");
    const int version = root["version"].toInt();
    const QString with = root["savedWith"].toString();
    if (version > kFileVersion) return tr("The file was made with a newer version of NordCAM.") + (with.isEmpty() ? QString() : " (" + with + ")") + "\n" + tr("Update NordCAM on this computer to open it.");
    for (const auto* list : {"operations", "processes"}) for (const auto v : root[QLatin1String(list)].toArray()) {
        const QJsonObject o = v.toObject();
        const int process = (o.contains("op") ? o["op"].toObject() : o)["process"].toInt();
        if (process < 0 || process >= kProcesses) return tr("The file has a kind of operation that this version of NordCAM does not know.") + "\n" + tr("Update NordCAM on this computer to open it.");
    }
    auto s = std::make_shared<State>();
    const QJsonObject u = root["setup"].toObject();
    s->setup = {u["name"].toString(), u["number"].toInt(1), u["stockDiameter"].toDouble(100), u["stockBore"].toDouble(), u["face"].toDouble(),
                u["back"].toDouble(), u["length"].toDouble(100), u["ownLength"].toBool(), u["post"].toString(), u["comment"].toString(), u["material"].toInt(), u["diameters"].toBool(true),
                u["clearance"].toDouble(2), u["tolerance"].toDouble(0.01), {}, {}, {}, u["mdd"].toString(), u["inch"].toBool(), {}, block(u["block"]), u["cutterCentre"].toBool()};
    { const QJsonObject info = root["info"].toObject(); fields(Reader{info}, s->setup.info); }
    if (s->setup.machine.isEmpty()) { // older files used the MDD with the name of the post processor
        const QString same = QFileInfo(s->setup.post).completeBaseName() + ".mdd";
        s->setup.machine = machineFiles().contains(same) ? same : Setup{}.machine;
    }
    { const QJsonObject home = root["home"].toObject(); fields(Reader{home}, s->setup.home); }
    const QJsonArray chucking = root["chucking"].toArray();
    for (std::size_t i = 0; i < s->setup.chucking.size(); ++i) {
        const QJsonObject o = chucking.at(static_cast<int>(i)).toObject();
        Chucking& c = s->setup.chucking[i];
        fields(Reader{o}, c);
        c.count = std::clamp(c.count, 1, kMaxJaws);
        for (const auto v : o["places"].toArray()) { const QJsonObject p = v.toObject(); if (c.places.size() < kMaxJaws) fields(Reader{p}, c.places.emplace_back()); }
        if (o.contains("drawn")) c.drawn = jawShape(o["drawn"].toObject());
    }
    keepTexts(static_cast<std::size_t>(root["bodies"].toArray().size()));
    for (const auto v : root["bodies"].toArray()) {
        const QJsonObject o = v.toObject();
        QByteArray text = o["shape"].toString().toLatin1();
        auto shape = cad::fromText(qUncompress(QByteArray::fromBase64(text)).toStdString());
        if (!shape) return coreText(shape.error());
        rememberText(*shape, std::move(text));
        s->bodies.push_back({o["uid"].toInt(), o["name"].toString(), *shape, o["visible"].toBool(true), o["second"].toBool(),
            o["material"].toInt(-1), o["colour"].toString(), o["comment"].toString()});
    }
    s->planes.clear();
    for (const auto v : root["planes"].toArray()) {
        const QJsonObject o = v.toObject();
        const gp_XYZ h = xyz(o["h"]), n = xyz(o["v"]);
        if (h.Modulus() < 1e-6 || n.Modulus() < 1e-6 || h.Crossed(n).Modulus() < 1e-6) return tr("The file has an invalid coordinate system.");
        Cs c;
        c.name = o["name"].toString().toStdString(); c.origin = gp_Pnt(xyz(o["origin"])); c.h = gp_Dir(h); c.v = gp_Dir(n); c.category = o["category"].toString(); c.second = o["second"].toBool();
        s->planes.push_back(c);
    }
    if (s->planes.empty()) s->planes.emplace_back();
    const int planes = static_cast<int>(s->planes.size());
    s->activePlane = std::clamp(root["activePlane"].toInt(), 0, planes - 1);
    s->groups.clear();
    for (const auto v : root["groups"].toArray()) {
        const QJsonObject o = v.toObject();
        const int n = version < 2 ? static_cast<int>(s->groups.size()) + 1 : o["number"].toInt();
        if (n > 0 && !s->group(n)) s->groups.push_back({n, o["name"].toString(), o["category"].toString(), o["visible"].toBool(true), o["stock"].toBool()});
    }
    if (s->groups.empty()) s->groups.push_back({1, {}, {}, true, false});
    const int old = version < 2 ? 1 : 0; // version 1 counted workgroups from 0
    s->activeGroup = root["activeGroup"].toInt() + old;
    if (!s->group(s->activeGroup)) s->activeGroup = s->groups.front().number;
    s->nextUid = root["nextUid"].toInt(1);
    for (const Body& b : s->bodies) s->nextUid = std::max(s->nextUid, b.uid + 1);
    s->partFrom = static_cast<Source>(std::clamp(root["partFrom"].toInt(), 0, 3));
    s->stockFrom = static_cast<Source>(std::clamp(root["stockFrom"].toInt(1), 0, 3));
    s->partId = root["partId"].toInt() + (s->partFrom == Source::Workgroup ? old : 0);
    s->stockId = root["stockId"].toInt() + (s->stockFrom == Source::Workgroup ? old : 0);
    s->part = region(root["part"]);
    s->stock = region(root["stock"]);
    if (version < 2) readOldGeometry(*s, root["geometry"].toArray());
    else {
        for (const auto v : root["geometry"].toArray()) {
            const QJsonObject o = v.toObject();
            Element e;
            fields(Reader{o}, e);
            for (const auto p : o["curve"].toArray()) e.curve.push_back(point(p));
            if (e.id <= 0 || s->sketch.find(e.id) || !s->group(e.group) || e.plane < 0 || e.plane >= planes) continue;
            s->sketch.nextId = std::max(s->sketch.nextId, e.id + 1);
            s->sketch.items.push_back(std::move(e));
        }
        for (Element& e : s->sketch.items) for (int& l : e.links) if (const Element* t = s->sketch.find(l); l && (!t || !t->feature())) l = 0;
    }
    for (const auto v : root["dimensions"].toArray()) {
        const QJsonObject o = v.toObject();
        const int plane = o["plane"].toInt(), kind = o["kind"].toInt();
        if (plane >= 0 && plane < planes && kind >= 0 && kind <= static_cast<int>(DimKind::AngleToV))
            s->dimensions.push_back({o["id"].toInt(), static_cast<DimKind>(kind), {o["a"].toInt(), o["b"].toInt()}, point(o["at"]), o["text"].toString(), o["group"].toInt(1), plane});
    }
    for (const auto v : root["arcs"].toArray()) { const Segment a = segment(v.toObject()); if (a.center) s->partArcs.push_back(a); }
    std::vector<int> used;
    for (const auto v : root["tools"].toArray()) {
        Tool t;
        const QJsonObject o = v.toObject();
        fields(Reader{o}, t);
        if (t.milling()) t.bAxis = 0; // the process decides it, and older versions could write the one of a turning tool
        if (!o.contains("insert")) { // an older file: find the standard insert behind the name
            Tool known = t;
            if (t.threading()) { if (std::abs(t.tipAngle - 60) < 1 && applyInsertCode(known, t.inside() ? "16IR AG60" : "16ER AG60")) { known.noseRadius = t.noseRadius; t = known; } }
            else if (applyInsertCode(known, t.name) && std::abs(known.tipAngle - t.tipAngle) < 0.1 && std::abs(known.noseRadius - t.noseRadius) < 1e-3) t = known;
        }
        if (t.tile < 1 || t.tile > 999 || std::ranges::find(used, t.tile) != used.end()) t.tile = std::ranges::find(used, t.number) == used.end() ? t.number : s->freeTile(used);
        used.push_back(t.tile);
        s->tools.push_back(t);
    }
    for (const auto v : root["operations"].toArray()) {
        Operation o = operation(v.toObject());
        if (o.tile < 1) o.tile = static_cast<int>(s->operations.size()) + 1;
        s->operations.push_back(std::move(o));
    }
    s->sortOperations();
    const auto there = [&](const Operation& o) { return o.toolId >= 0 && o.toolId < static_cast<int>(s->tools.size()); };
    for (Operation& o : s->operations) if (!there(o)) { if (usesTool(o.process)) return tr("The file is damaged: operation %1 uses a tool that is not in it.").arg(o.tile); o.toolId = 0; }
    for (const auto v : root["processes"].toArray()) {
        const QJsonObject o = v.toObject();
        ProcessTile p{o["tile"].toInt(1), o["process"].toBool(), o["tool"].toBool(), operation(o["op"].toObject())};
        if (!there(p.op)) { p.op.toolId = 0; p.hasTool = false; }
        s->processes.push_back(std::move(p));
    }
    // A number that an operation still knows is not given to new geometry, also when what had it is deleted.
    s->sketch.nextId = std::max(s->sketch.nextId, root["nextId"].toInt(1));
    const auto past = [&](const Operation& o) { for (const int id : o.features) s->sketch.nextId = std::max(s->sketch.nextId, id + 1); };
    for (const Operation& o : s->operations) past(o);
    for (const ProcessTile& p : s->processes) past(p.op);
    s->setup.ownLength = root["ownLength"].toBool();
    const QJsonObject two = root["second"].toObject();
    if (!two.isEmpty()) {
        s->setup.second = {two["on"].toBool(), two["diameter"].toDouble(100), two["bore"].toDouble(), two["face"].toDouble(2), two["back"].toDouble(30), two["length"].toDouble(100), two["ownLength"].toBool(), block(two["block"])};
        Work& w = s->second;
        w.partFrom = static_cast<Source>(std::clamp(two["partFrom"].toInt(), 0, 3));
        w.stockFrom = static_cast<Source>(std::clamp(two["stockFrom"].toInt(1), 0, 3));
        w.partId = two["partId"].toInt();
        w.stockId = two["stockId"].toInt();
        w.part = region(two["part"]);
        w.stock = region(two["stock"]);
        for (const auto v : two["arcs"].toArray()) { const Segment a = segment(v.toObject()); if (a.center) w.partArcs.push_back(a); }
    }
    const auto names = [&](const char* key, QStringList& list, const auto& items) {
        if (root.contains(QLatin1String(key))) { list.clear(); for (const auto v : root[QLatin1String(key)].toArray()) list << v.toString(); }
        for (const auto& i : items) if (!i.category.isEmpty() && !list.contains(i.category)) list << i.category;
    };
    s->secondZ = root["secondZ"].toDouble(s->secondZ);
    if (!root["standardPlanes"].toBool() || planes < kStandardPlanes) { // an older file has only the lathe plane, and then its own
        const auto to = [](int p) { return p == 0 ? 0 : p + kStandardPlanes - 1; };
        std::vector<Cs> those = standardPlanes(s->secondZ);
        those.insert(those.end(), s->planes.begin() + 1, s->planes.end());
        s->planes = std::move(those);
        for (Element& e : s->sketch.items) e.plane = to(e.plane);
        for (Dimension& d : s->dimensions) d.plane = to(d.plane);
        s->activePlane = to(s->activePlane);
    }
    if (!root.contains("planeCategories")) for (std::size_t i = 0; i < static_cast<std::size_t>(kStandardPlanes); ++i) if (s->planes[i].category.isEmpty()) s->planes[i].category = s->planes[i].second ? "Sub" : "Main";
    names("groupCategories", s->groupCategories, s->groups);
    names("planeCategories", s->planeCategories, s->planes);
    s->machine = machine_;
    s->close = close_;
    s->placeSecond();
    for (Operation& o : s->operations) bringUpToDate(*s, o);
    history_ = {s};
    names_ = {QString()};
    at_ = 0;
    saved_ = saved ? s : nullptr;
    const QString full = part.isEmpty() ? QString() : QFileInfo(part).absoluteFilePath();
    // What others have written in the part since it was opened is still unseen when only an older copy of it is brought in.
    if (const QJsonObject kept = root["recovery"].toObject(); saved) onDisk_ = sumOf(all);
    else if (kept.contains("disk")) onDisk_ = QByteArray::fromHex(kept["disk"].toString().toLatin1());
    else if (full != path) {
        QFile now(full);
        onDisk_ = !full.isEmpty() && now.open(QIODevice::ReadOnly) ? sumOf(now.readAll()) : QByteArray();
    }
    path = full;
    savedWith = with;
    posted.clear();
    paths = std::move(found);
    ++opened;
    emit changed();
    return {};
}

QString coreText(const std::string& s) { return QCoreApplication::translate("Core", s.c_str()); }
QString coreText(const Problem& p) { const QString t = coreText(static_cast<const std::string&>(p)); return p.length > 0 ? t.arg(lenUnit(std::round(p.length * 100) / 100)) : t; }
