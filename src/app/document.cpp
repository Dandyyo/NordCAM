#include "document.hpp"
#include "core/turning.hpp"
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <algorithm>
#include <deque>
#include <map>
#include <tuple>

using namespace nc;

nc::Job State::job() const {
    Job j;
    j.name = setup.name.toStdString();
    j.comment = setup.comment.toStdString();
    j.programNumber = setup.programNumber;
    j.partLength = setup.partLength;
    j.work.part = part;
    j.work.arcs = partArcs;
    j.work.stock = !stock.empty() ? stock : cylinderStock(setup.partLength, setup.stockDiameter, setup.stockBore, setup.faceAllowance, setup.backAllowance);
    j.home = setup.home;
    j.chucking = setup.chucking;
    j.tools = tools;
    j.operations = operations;
    return j;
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
void State::removeBody(Uid uid) {
    std::erase_if(bodies, [uid](const Body& b) { return b.uid == uid; });
    if (partFrom == Source::Model && partId == uid) { partFrom = Source::None; part.clear(); partArcs.clear(); }
    if (stockFrom == Source::Model && stockId == uid) { stockFrom = Source::Cylinder; stock.clear(); }
}
const Workgroup* State::group(int n) const { const auto i = std::ranges::find(groups, n, &Workgroup::number); return i == groups.end() ? nullptr : &*i; }
Workgroup* State::group(int n) { const auto i = std::ranges::find(groups, n, &Workgroup::number); return i == groups.end() ? nullptr : &*i; }
int State::addGroup(const QString& name) {
    int n = 1;
    while (group(n)) ++n;
    const Workgroup* now = group(activeGroup);
    groups.push_back({n, name, now ? now->category : QString(), true, false});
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
    if (partFrom == Source::Workgroup && partId == n) { partFrom = Source::None; part.clear(); partArcs.clear(); }
    if (stockFrom == Source::Workgroup && stockId == n) { stockFrom = Source::Cylinder; stock.clear(); }
}
bool State::lathe() const { const Cs& p = plane(); return p.h.IsEqual(gp_Dir(0, 0, 1), 1e-9) && p.v.IsEqual(gp_Dir(1, 0, 0), 1e-9); }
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
std::string State::refreshPart() {
    if (partFrom == Source::Workgroup) {
        auto o = groupOutline(*this, partId);
        if (!o) return o.error();
        part = std::move(o->region);
        partArcs = std::move(o->arcs);
    } else if (partFrom == Source::Model) {
        const Body* b = body(partId);
        if (!b) return "The model is gone.";
        const auto e = turnedModel(b->shape);
        if (!*e) return e->error();
        part = (*e)->part;
        partArcs = (*e)->arcs;
    }
    if (const auto b = bounds(part)) setup.partLength = std::max(0.1, b->zMax - b->zMin);
    return {};
}
std::string State::refreshStock() {
    stock.clear();
    if (stockFrom == Source::Workgroup) {
        auto o = groupOutline(*this, stockId);
        if (!o) return o.error();
        stock = std::move(o->region);
    } else if (stockFrom == Source::Model) {
        const Body* b = body(stockId);
        if (!b) return "The model is gone.";
        const auto e = turnedModel(b->shape);
        if (!*e) return e->error();
        stock = (*e)->part;
    }
    return {};
}
void State::refresh() {
    // While an outline is being redrawn it may be open; keep the last good one.
    if (partFrom == Source::Workgroup && groupOutline(*this, partId)) refreshPart();
    if (stockFrom == Source::Workgroup && groupOutline(*this, stockId)) refreshStock();
    for (Operation& o : operations) if (!o.features.empty() || o.model) refreshShape(*this, o);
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
} // namespace
std::vector<int> State::transformGeometry(const std::vector<int>& selected, const gp_Trsf& t, bool copy) {
    std::vector<int> ids = sketch.withPoints(selected);
    if (copy) ids = sketch.copy(ids);
    std::map<int, std::vector<int>> byPlane;
    for (const int id : ids) if (const Element* e = sketch.find(id)) byPlane[e->plane].push_back(id);
    for (const auto& [index, part] : byPlane) {
        const cad::Plane from = planes[static_cast<std::size_t>(index)];
        cad::Plane to = from;
        to.origin.Transform(t);
        to.h.Transform(t);
        to.v.Transform(t);
        const bool flat = std::abs(gp_Vec(from.origin, to.origin).Dot(gp_Vec(from.normal()))) < 1e-7 && to.normal().IsParallel(from.normal(), 1e-9);
        if (flat) { sketch.apply(part, [&](Point p) { return from.local(to.at(p)); }); continue; }
        const auto known = std::ranges::find_if(planes, [&](const cad::Plane& p) { return samePlane(p, to); });
        const int plane = static_cast<int>(known - planes.begin());
        if (known == planes.end()) { Cs c; static_cast<cad::Plane&>(c) = to; c.name = from.name + "'"; planes.push_back(c); }
        sketch.detach(part);
        for (const int id : part) sketch.find(id)->plane = plane;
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
    for (const Element& e : s.sketch.items) {
        if (e.group != group || !e.feature()) continue;
        for (const Segment& g : s.sketch.segments(e.id)) {
            const auto m = toLathe(s.planeOf(e), g);
            if (!m) return std::unexpected("The outline must lie in the lathe plane (ZX).");
            segs.push_back(*m);
        }
    }
    if (segs.empty()) return std::unexpected("The workgroup has no connected lines or arcs.");
    Outline out;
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
namespace { std::deque<std::pair<TopoDS_Shape, std::shared_ptr<const cad::Result<cad::TurnEnvelope>>>> turnedModels; } // newest first
cad::Result<Profile> latheProfile(const State& s, const std::vector<int>& features, Side side) {
    if (features.empty()) return std::unexpected("Select the shape to machine.");
    const OrderedShape shape = s.sketch.connected(features.front());
    for (const int f : features) if (std::ranges::find(shape.features, f) == shape.features.end()) return std::unexpected("Select one connected shape.");
    Profile out;
    const Element* e = s.sketch.find(features.front());
    for (const Segment& g : shape.profile()) {
        auto m = toLathe(s.planeOf(*e), g);
        if (!m) return std::unexpected("The outline must lie in the lathe plane (ZX).");
        if (side == Side::Sub) {
            const auto flip = [&](Point p) { return Point{-(p.z + s.setup.partLength), p.x}; };
            m = Segment{flip(m->a), flip(m->b), m->center ? std::optional(flip(*m->center)) : std::nullopt, !m->ccw};
        }
        out.push_back(*m);
    }
    if (out.empty()) return std::unexpected("The shape is not connected. Connect its features first.");
    return out;
}
std::shared_ptr<const cad::Result<cad::TurnEnvelope>> turnedModel(const TopoDS_Shape& shape) {
    for (const auto& [known, e] : turnedModels) if (known.IsEqual(shape)) return e;
    turnedModels.emplace_front(shape, std::make_shared<const cad::Result<cad::TurnEnvelope>>(cad::turningEnvelope(shape, 24)));
    if (turnedModels.size() > 8) turnedModels.pop_back();
    return turnedModels.front().second;
}
bool turnedModelReady(const TopoDS_Shape& shape) { return std::ranges::any_of(turnedModels, [&](const auto& m) { return m.first.IsEqual(shape); }); }
cad::Result<Profile> modelProfile(const State& s, Uid model, Side side, bool inside) {
    const Body* b = s.body(model);
    if (!b) return std::unexpected("The model is gone.");
    const auto e = turnedModel(b->shape);
    if (!*e) return std::unexpected(e->error());
    Workpiece w{(*e)->part, (*e)->arcs, {}};
    if (const auto box = bounds(w.part); box && std::abs(box->zMax) > 0.01) return std::unexpected("The front face of the part must be at Z0. Use Align to spindle, or move the model.");
    if (side == Side::Sub) w = w.flipped(s.setup.partLength);
    TurnLines l = turnLines(w.part, w.arcs);
    if (inside && l.inside.empty()) return std::unexpected("The model has no hole to turn from this side.");
    return std::move(inside ? l.inside : l.outside);
}
cad::Result<Profile> cuttingProfile(const State& s, const Operation& op) {
    const bool inside = op.approach == Approach::Inside;
    if (op.features.empty() && op.model) return modelProfile(s, op.model, op.side, inside);
    auto p = latheProfile(s, op.features, op.side);
    if (p) p = cuttingLine(std::move(*p), inside);
    return p;
}
Limits markerLimits(const Profile& line, const Operation& op) {
    Limits l = limitsBetween(line, op.markerA, op.markerB, op.approach);
    // Nothing is known about the material in front of a shape that starts behind the front face, so it is left alone.
    if (op.approach != Approach::Face && !l.zStart) if (const auto b = bounds({toPolyline(line, 0.01)}); b && b->zMax < -1e-3) l.zStart = b->zMax;
    // The front face of a model with a hole is still faced to the centre when the stock is solid there.
    if (op.model && op.approach == Approach::Face && !line.empty() && distance(op.markerA, line.front().a) < 1e-6) l.xMin.reset();
    return l;
}
std::string refreshShape(const State& s, Operation& op) {
    const auto p = op.features.empty() && op.model ? cuttingProfile(s, op) : latheProfile(s, op.features, op.side);
    if (!p) return p.error();
    Region stock = s.job().work.stock;
    if (op.side == Side::Sub) stock = Workpiece{{}, {}, stock}.flipped(s.setup.partLength).stock;
    auto c = cutShape(*p, op.approach == Approach::Inside, stock);
    if (!c) return c.error();
    op.shape = std::move(c->region);
    op.shapeArcs = std::move(c->arcs);
    return {};
}
std::pair<Point, Point> defaultMarkers(const Profile& shape, Approach approach) {
    if (shape.empty()) return {};
    Point end = shape.back().b;
    if (approach == Approach::Face) { // only the front face; the rest of the shape is not faced unless it is asked for
        end = shape.front().a;
        for (const Segment& s : shape) { if (s.center || std::abs(s.b.z - shape.front().a.z) > 1e-6) break; end = s.b; }
    }
    return {shape.front().a, end};
}
Limits limitsBetween(const Profile& whole, Point a, Point b, Approach approach) {
    Limits l;
    const auto all = bounds({toPolyline(whole, 0.01)}), part = bounds({toPolyline(between(whole, a, b), 0.01)});
    if (!all || !part) return l;
    l.zEnd = part->zMin;
    if (approach == Approach::Face) { if (part->xMin > 1e-6) l.xMin = part->xMin; }
    else if (part->zMax < all->zMax - 1e-6) l.zStart = part->zMax;
    return l;
}
std::optional<Measure> measure(const State& s, const Dimension& d) {
    const Element *a = s.sketch.find(d.on[0]), *b = s.sketch.find(d.on[1]);
    const Cs& cs = s.planes[static_cast<std::size_t>(d.plane)];
    const bool dia = s.setup.diameters && cs.h.IsEqual(gp_Dir(0, 0, 1), 1e-9) && cs.v.IsEqual(gp_Dir(1, 0, 0), 1e-9);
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
        m.text = num(distance(p, q));
        return m;
    }
    case DimKind::Horizontal: if (!two) return {}; span(p, q, {p.z, d.at.x}, {q.z, d.at.x}); m.text = num(std::abs(p.z - q.z)); return m;
    case DimKind::Vertical: if (!two) return {}; span(p, q, {d.at.z, p.x}, {d.at.z, q.x}); m.text = num(std::abs(p.x - q.x)); return m;
    case DimKind::FromOriginH: if (!a || a->feature()) return {}; span({0, 0}, a->p, {0, d.at.x}, {a->p.z, d.at.x}); m.text = num(a->p.z); return m;
    case DimKind::FromOriginV: if (!a || a->feature()) return {}; span({0, 0}, a->p, {d.at.z, 0}, {d.at.z, a->p.x}); m.text = x + num(a->p.x * k); return m;
    case DimKind::Point: if (!a || a->feature()) return {}; line(a->p, d.at); arrow(a->p, d.at); m.text = (cs.h.IsEqual(gp_Dir(0, 0, 1), 1e-9) ? "Z" : "H") + num(a->p.z) + "  " + (cs.v.IsEqual(gp_Dir(1, 0, 0), 1e-9) && cs.h.IsEqual(gp_Dir(0, 0, 1), 1e-9) ? "X" : "V") + x + num(a->p.x * k); return m;
    case DimKind::Radius: case DimKind::Diameter: {
        if (!a || a->kind != Kind::Circle) return {};
        const double l = std::max(1e-9, distance(d.at, a->p));
        const Point on = a->p + (d.at - a->p) * (a->radius / l);
        line(d.kind == DimKind::Radius ? a->p : a->p * 2 - on, l > a->radius ? d.at : on);
        arrow(on, a->p);
        if (d.kind == DimKind::Diameter) arrow(a->p * 2 - on, a->p);
        m.text = (d.kind == DimKind::Radius ? "R" : "⌀") + num(a->radius * (d.kind == DimKind::Radius ? 1 : 2));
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

std::vector<Tool> defaultTools() {
    const auto make = [](int n, ToolKind k, const char* code, double lead, const char* style, double b, Rotation r) {
        Tool t;
        t.number = n; t.name = code; t.kind = k; t.bAxis = b; t.rotation = r;
        applyInsertCode(t, code);
        if (lead > 0) { t.leadAngle = lead; t.style = style; }
        return t;
    };
    using enum ToolKind;
    std::vector<Tool> v{
        make(1, Outside, "CNMG 120412", 95, "L", 45, Rotation::Ccw),
        make(7, Outside, "CNMG 120404", 95, "L", 45, Rotation::Ccw),
        make(18, Outside, "VBMT 160404", 93, "J", 0, Rotation::Cw),
        make(12, Groove, "GROOVE 3 MM R0.2", 0, "", 0, Rotation::Ccw),
        make(17, Inside, "DCMT 11T308", 93, "J", 0, Rotation::Cw),
        make(16, Inside, "DCMT 11T304", 93, "J", 0, Rotation::Cw),
        make(20, Thread, "16ER AG60", 0, "", 0, Rotation::Cw),
        make(21, ThreadInside, "16IR AG60", 0, "", 0, Rotation::Cw),
        make(66, Drill, "D25 DRILL", 0, "", 0, Rotation::Cw),
    };
    v[3].noseRadius = 0.2; v[3].edgeLength = 20;
    v[8].diameter = 25; v[8].pointAngle = 140; v[8].noseRadius = 0; v[8].edgeLength = 60;
    for (Tool& t : v) { t.tile = t.number; t.fitHolder(); }
    std::ranges::sort(v, {}, &Tool::tile);
    return v;
}

Document::Document(QObject* parent) : QObject(parent) { reset(); }

void Document::reset() {
    auto s = std::make_shared<State>();
    s->tools = defaultTools();
    history_ = {s};
    names_ = {QString()};
    at_ = 0;
    saved_ = s;
    path.clear();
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
void Document::undo() { if (canUndo()) { --at_; emit changed(); } }
void Document::redo() { if (canRedo()) { ++at_; emit changed(); } }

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
    void operator()(const char* k, std::optional<double>& v) { if (v) o[k] = *v; }
    template <class E> requires std::is_enum_v<E> void operator()(const char* k, E& v) { o[k] = static_cast<int>(v); }
    template <class E> void range(const char* k, E& v, int) { (*this)(k, v); }
};
struct Reader {
    const QJsonObject& o;
    void operator()(const char* k, double& v) const { v = o[QLatin1String(k)].toDouble(v); }
    void operator()(const char* k, int& v) const { v = o[QLatin1String(k)].toInt(v); }
    void operator()(const char* k, bool& v) const { v = o[QLatin1String(k)].toBool(v); }
    void operator()(const char* k, std::string& v) const { v = o[QLatin1String(k)].toString(QString::fromStdString(v)).toStdString(); }
    void operator()(const char* k, std::optional<double>& v) const { if (o.contains(QLatin1String(k))) v = o[QLatin1String(k)].toDouble(); }
    template <class E> void range(const char* k, E& v, int count) const {
        const int n = o[QLatin1String(k)].toInt(static_cast<int>(v));
        if (n >= 0 && n < count) v = static_cast<E>(n);
    }
};
template <class V> void fields(V&& f, Tool& t) {
    f("number", t.number); f("suffix", t.suffix); f("name", t.name); f.range("kind", t.kind, 7); f("nose", t.noseRadius);
    f("tip", t.tipAngle); f("lead", t.leadAngle); f("edge", t.edgeLength); f("width", t.width); f("diameter", t.diameter);
    f("point", t.pointAngle); f("b", t.bAxis); f.range("rotation", t.rotation, 2);
    f("tile", t.tile); f("comment", t.comment); f("holder", t.holder); f("material", t.material);
    f("insert", t.insert); f("type", t.insertType); f("style", t.style); f("ic", t.inscribed); f("thickness", t.thickness); f("clearance", t.clearanceAngle);
    f.range("form", t.threadForm, kThreadForms); f("full", t.fullProfile); f("pitchMin", t.pitchMin); f("pitchMax", t.pitchMax);
    f("flat", t.tipFlat); f("tooth", t.toothHeight); f("side", t.edgeOffset);
    f("shank", t.holderWidth); f("shankOffset", t.holderOffset); f("shankLength", t.holderLength); f("mount", t.mountDiameter);
}
template <class V> void fields(V&& f, Operation& o) {
    f("id", o.id); f.range("process", o.process, 8); f.range("approach", o.approach, 3); f.range("side", o.side, 2); f("tool", o.toolId);
    f("comment", o.comment); f("zStart", o.limits.zStart); f("zEnd", o.limits.zEnd); f("xMin", o.limits.xMin); f("xMax", o.limits.xMax);
    f("depthOfCut", o.depthOfCut); f("finishStock", o.finishStock); f("xStock", o.xStock); f("zStock", o.zStock); f("clearance", o.clearance);
    f("pullOff", o.pullOff); f("finishPass", o.finishPass); f("undercuts", o.undercuts); f("css", o.css); f("speed", o.cuttingSpeed);
    f("rpm", o.rpm); f("maxRpm", o.maxRpm); f("feed", o.feed); f("threadDiameter", o.threadDiameter);
    f("pitch", o.pitch); f("threadDepth", o.threadDepth); f("firstCut", o.firstCut); f("allowance", o.threadAllowance);
    f("springPasses", o.springPasses); f("threadCycle", o.threadCycle); f.range("threadForm", o.threadForm, kThreadForms);
    f("threadFromShape", o.threadFromShape); f("flankInfeed", o.flankInfeed); f("threadStarts", o.threadStarts); f("threadRunOut", o.threadRunOut); f("depth", o.depth); f("peck", o.peck); f("cutOffX", o.cutOffX); f("code", o.code);
    f("tile", o.tile); f("link", o.link); f("model", o.model); f("step", o.step); f("lock", o.lockData); f("stop", o.stop); f("before", o.textBefore); f("after", o.textAfter);
    f("az", o.markerA.z); f("ax", o.markerA.x); f("bz", o.markerB.z); f("bx", o.markerB.x); f("endByMarker", o.endByMarker);
    f("transferW", o.transferW); f("press", o.pressDistance); f("pressFeed", o.pressFeed); f("thrust", o.thrust); f("orient", o.orient); f("c1", o.mainAngle); f("c2", o.secondAngle);
}
template <class V> void fields(V&& f, Home& h) { f("xOn", h.xOn); f("x", h.x); f("zOn", h.zOn); f("z", h.z); }
template <class V> void fields(V&& f, Chucking& c) {
    f("on", c.on); f("chuck", c.chuck); f.range("jaws", c.jaws, kJawKinds); f("jawLength", c.jawLength); f("jawWidth", c.jawWidth); f("jawHeight", c.jawHeight);
    f("count", c.count); f("angle", c.angle); f("segmentDiameter", c.segmentDiameter); f("segmentGap", c.segmentGap); f("topRadius", c.topRadius);
    f("grip", c.grip); f("front", c.front); f("diameter", c.diameter); f("inner", c.inner); f("each", c.each);
}
template <class V> void fields(V&& f, JawPlace& p) { f("radius", p.radius); f("angle", p.angle); }
template <class V> void fields(V&& f, ChuckType& c) { f("id", c.id); f("name", c.name); f("diameter", c.diameter); f("height", c.height); f("bore", c.bore); f("main", c.main); f("second", c.second); }
template <class V> void fields(V&& f, Element& e) {
    f("id", e.id); f.range("kind", e.kind, 4); f("group", e.group); f("plane", e.plane); f("depth", e.depth); f("h", e.p.z); f("v", e.p.x);
    f("angle", e.angle); f("r", e.radius); f("ccw", e.ccw); f("major", e.major); f("air", e.air); f("rapid", e.rapid); f("l0", e.links[0]); f("l1", e.links[1]);
}
QJsonArray json(const Region& r) { QJsonArray out; for (const Polyline& l : r) { QJsonArray a; for (const Point p : l) a.append(json(p)); out.append(a); } return out; }
Region region(const QJsonValue& v) { Region r; for (const auto l : v.toArray()) { Polyline o; for (const auto p : l.toArray()) o.push_back(point(p)); r.push_back(std::move(o)); } return r; }
QJsonObject json(Operation o) {
    Writer w;
    fields(w, o);
    if (!o.shape.empty()) {
        QJsonArray arcs, features;
        for (const Segment& a : o.shapeArcs) arcs.append(json(a));
        for (const int f : o.features) features.append(f);
        w.o["shape"] = json(o.shape); w.o["arcs"] = arcs; w.o["features"] = features;
    }
    QJsonArray coolants;
    for (const CoolantUse& c : o.coolants) coolants.append(QJsonObject{{"id", QString::fromStdString(c.id)}, {"level", QString::fromStdString(c.level)}});
    w.o["coolants"] = coolants;
    return w.o;
}
Operation operation(const QJsonObject& o) {
    Operation p;
    fields(Reader{o}, p);
    if (o.contains("coolants")) for (const auto c : o["coolants"].toArray()) p.coolants.push_back({c.toObject()["id"].toString().toStdString(), c.toObject()["level"].toString().toStdString()});
    else if (o["coolant"].toBool(true)) p.coolants = {{"high", "10 bar"}}; // what older files meant by "coolant"
    p.shape = region(o["shape"]);
    for (const auto a : o["arcs"].toArray()) if (const Segment g = segment(a.toObject()); g.center) p.shapeArcs.push_back(g);
    for (const auto f : o["features"].toArray()) p.features.push_back(f.toInt());
    return p;
}
} // namespace

QString machineFile(const QString& post) { return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/mdd/" + QFileInfo(post).completeBaseName() + ".mdd"; }
Machine loadMachine(const QString& post) {
    QFile f(machineFile(post));
    if (!f.open(QIODevice::ReadOnly)) return integrexMachine();
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    if (o["format"].toString() != "nordcam-mdd") return integrexMachine();
    const auto text = [](const QJsonValue& v) { return v.toString().toStdString(); };
    Machine m = integrexMachine(); // an older file says nothing about spindles and chucks
    m.name = text(o["name"]);
    m.coolantOff = text(o["coolantOff"]);
    m.coolants.clear();
    m.spindles = std::clamp(o["spindles"].toInt(m.spindles), 1, 2);
    m.spindleDistance = o["spindleDistance"].toDouble(m.spindleDistance);
    if (o.contains("chucks")) {
        m.chucks.clear();
        for (const auto v : o["chucks"].toArray()) { const QJsonObject c = v.toObject(); fields(Reader{c}, m.chucks.emplace_back()); }
    }
    for (const auto v : o["coolants"].toArray()) {
        const QJsonObject c = v.toObject();
        CoolantType t{text(c["id"]), text(c["name"]), text(c["code"]), {}, c["standard"].toBool(), text(c["standardLevel"])};
        for (const auto l : c["levels"].toArray()) t.levels.push_back({text(l.toObject()["name"]), text(l.toObject()["code"])});
        m.coolants.push_back(std::move(t));
    }
    return m;
}
QString saveMachine(const QString& post, const Machine& m) {
    const auto q = [](const std::string& s) { return QString::fromStdString(s); };
    QJsonArray coolants;
    for (const CoolantType& t : m.coolants) {
        QJsonArray levels;
        for (const CoolantLevel& l : t.levels) levels.append(QJsonObject{{"name", q(l.name)}, {"code", q(l.code)}});
        coolants.append(QJsonObject{{"id", q(t.id)}, {"name", q(t.name)}, {"code", q(t.code)}, {"levels", levels}, {"standard", t.standard}, {"standardLevel", q(t.standardLevel)}});
    }
    QJsonArray chucks;
    for (ChuckType c : m.chucks) { Writer w; fields(w, c); chucks.append(w.o); }
    const QString file = machineFile(post);
    QDir().mkpath(QFileInfo(file).path());
    QSaveFile f(file);
    if (!f.open(QIODevice::WriteOnly)) return f.errorString();
    f.write(QJsonDocument(QJsonObject{{"format", "nordcam-mdd"}, {"name", q(m.name)}, {"coolantOff", q(m.coolantOff)}, {"coolants", coolants},
        {"spindles", m.spindles}, {"spindleDistance", m.spindleDistance}, {"chucks", chucks}}).toJson());
    return f.commit() ? QString() : f.errorString();
}

QString Document::save(const QString& file) {
    State s = state();
    QJsonObject root{{"format", "nordcam"}, {"version", 2}};
    root["setup"] = QJsonObject{{"name", s.setup.name}, {"number", s.setup.programNumber}, {"stockDiameter", s.setup.stockDiameter},
        {"stockBore", s.setup.stockBore}, {"face", s.setup.faceAllowance}, {"back", s.setup.backAllowance}, {"length", s.setup.partLength}, {"post", s.setup.post},
        {"comment", s.setup.comment}, {"material", s.setup.material}, {"diameters", s.setup.diameters}, {"clearance", s.setup.clearance}, {"tolerance", s.setup.tolerance}};
    QJsonArray chucking;
    for (Chucking& c : s.setup.chucking) {
        Writer w;
        fields(w, c);
        QJsonArray places;
        for (JawPlace& p : c.places) { Writer one; fields(one, p); places.append(one.o); }
        w.o["places"] = places;
        chucking.append(w.o);
    }
    Writer home;
    fields(home, s.setup.home);
    root["home"] = home.o;
    root["chucking"] = chucking;
    QJsonArray bodies, geometry, planes, arcs, tools, operations, processes, groups, dimensions;
    for (const Body& b : s.bodies)
        bodies.append(QJsonObject{{"uid", b.uid}, {"name", b.name}, {"visible", b.visible}, {"shape", QString::fromLatin1(qCompress(QByteArray::fromStdString(cad::toText(b.shape))).toBase64())}});
    for (Element& e : s.sketch.items) {
        Writer w;
        fields(w, e);
        if (!e.curve.empty()) { QJsonArray c; for (const Point p : e.curve) c.append(json(p)); w.o["curve"] = c; }
        geometry.append(w.o);
    }
    for (const Cs& p : s.planes) planes.append(QJsonObject{{"name", QString::fromStdString(p.name)}, {"category", p.category}, {"origin", json(p.origin.XYZ())}, {"h", json(p.h.XYZ())}, {"v", json(p.v.XYZ())}});
    for (const Segment& a : s.partArcs) arcs.append(json(a));
    for (Tool& t : s.tools) { Writer w; fields(w, t); tools.append(w.o); }
    for (const Operation& o : s.operations) operations.append(json(o));
    for (const ProcessTile& p : s.processes) processes.append(QJsonObject{{"tile", p.tile}, {"process", p.hasProcess}, {"tool", p.hasTool}, {"op", json(p.op)}});
    for (const Workgroup& g : s.groups) groups.append(QJsonObject{{"number", g.number}, {"name", g.name}, {"category", g.category}, {"visible", g.visible}, {"stock", g.stock}});
    for (const Dimension& d : s.dimensions)
        dimensions.append(QJsonObject{{"id", d.id}, {"kind", static_cast<int>(d.kind)}, {"a", d.on[0]}, {"b", d.on[1]}, {"at", json(d.at)}, {"text", d.text}, {"group", d.group}, {"plane", d.plane}});
    root["bodies"] = bodies; root["geometry"] = geometry; root["planes"] = planes; root["activePlane"] = s.activePlane;
    root["part"] = json(s.part); root["arcs"] = arcs; root["tools"] = tools; root["operations"] = operations; root["processes"] = processes;
    root["groups"] = groups; root["dimensions"] = dimensions; root["activeGroup"] = s.activeGroup; root["stock"] = json(s.stock); root["nextUid"] = s.nextUid;
    root["partFrom"] = static_cast<int>(s.partFrom); root["partId"] = s.partId;
    root["stockFrom"] = static_cast<int>(s.stockFrom); root["stockId"] = s.stockId;
    QSaveFile f(file); // the old file survives if anything goes wrong
    if (!f.open(QIODevice::WriteOnly)) return f.errorString();
    f.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
    if (!f.commit()) return f.errorString();
    path = file;
    saved_ = history_[at_];
    emit changed();
    return {};
}
QString Document::saveDefault(const QString& file) {
    Document d;
    State s;
    s.setup = state().setup;
    s.setup.name = "PART";
    s.setup.comment.clear();
    s.tools = state().tools;
    d.edit({}, [&](State& n) { n = s; });
    return d.save(file);
}
void Document::begin(const QString& defaults) {
    if (!QFile::exists(defaults) || !load(defaults).isEmpty()) { reset(); return; }
    path.clear();
    emit changed();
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

QString Document::load(const QString& file) {
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) return f.errorString();
    QJsonParseError error;
    const QJsonObject root = QJsonDocument::fromJson(f.readAll(), &error).object();
    if (error.error != QJsonParseError::NoError) return error.errorString();
    if (root["format"].toString() != "nordcam") return tr("This is not a NordCAM file.");
    const int version = root["version"].toInt();
    if (version > 2) return tr("The file was made with a newer version of NordCAM.");
    auto s = std::make_shared<State>();
    const QJsonObject u = root["setup"].toObject();
    s->setup = {u["name"].toString(), u["number"].toInt(1), u["stockDiameter"].toDouble(100), u["stockBore"].toDouble(), u["face"].toDouble(),
                u["back"].toDouble(), u["length"].toDouble(100), u["post"].toString(), u["comment"].toString(), u["material"].toInt(), u["diameters"].toBool(true),
                u["clearance"].toDouble(2), u["tolerance"].toDouble(0.01), {}, {}};
    { const QJsonObject home = root["home"].toObject(); fields(Reader{home}, s->setup.home); }
    const QJsonArray chucking = root["chucking"].toArray();
    for (std::size_t i = 0; i < s->setup.chucking.size(); ++i) {
        const QJsonObject o = chucking.at(static_cast<int>(i)).toObject();
        Chucking& c = s->setup.chucking[i];
        fields(Reader{o}, c);
        c.count = std::clamp(c.count, 1, kMaxJaws);
        for (const auto v : o["places"].toArray()) { const QJsonObject p = v.toObject(); if (c.places.size() < kMaxJaws) fields(Reader{p}, c.places.emplace_back()); }
    }
    for (const auto v : root["bodies"].toArray()) {
        const QJsonObject o = v.toObject();
        auto shape = cad::fromText(qUncompress(QByteArray::fromBase64(o["shape"].toString().toLatin1())).toStdString());
        if (!shape) return coreText(shape.error());
        s->bodies.push_back({o["uid"].toInt(), o["name"].toString(), *shape, o["visible"].toBool(true)});
    }
    s->planes.clear();
    for (const auto v : root["planes"].toArray()) {
        const QJsonObject o = v.toObject();
        const gp_XYZ h = xyz(o["h"]), n = xyz(o["v"]);
        if (h.Modulus() < 1e-6 || n.Modulus() < 1e-6 || h.Crossed(n).Modulus() < 1e-6) return tr("The file has an invalid coordinate system.");
        Cs c;
        c.name = o["name"].toString().toStdString(); c.origin = gp_Pnt(xyz(o["origin"])); c.h = gp_Dir(h); c.v = gp_Dir(n); c.category = o["category"].toString();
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
    for (const auto v : root["processes"].toArray()) { const QJsonObject o = v.toObject(); s->processes.push_back({o["tile"].toInt(1), o["process"].toBool(), o["tool"].toBool(), operation(o["op"].toObject())}); }
    history_ = {s};
    names_ = {QString()};
    at_ = 0;
    saved_ = s;
    path = file;
    emit changed();
    return {};
}

QString coreText(const std::string& s) { return QCoreApplication::translate("Core", s.c_str()); }
