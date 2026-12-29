#include "document.hpp"
#include "core/turning.hpp"
#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <algorithm>

using namespace nc;

nc::Job State::job() const {
    Job j;
    j.name = setup.name.toStdString();
    j.programNumber = setup.programNumber;
    j.partLength = setup.partLength;
    j.work.part = part;
    j.work.arcs = partArcs;
    j.work.stock = !stock.empty() ? stock : cylinderStock(setup.partLength, setup.stockDiameter, setup.stockBore, setup.faceAllowance, setup.backAllowance);
    j.tools = tools;
    j.operations = operations;
    return j;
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
void State::removeGroup(int index) {
    if (groups.size() < 2) return;
    std::erase_if(geometry, [index](const GeoItem& g) { return g.group == index; });
    for (GeoItem& g : geometry) if (g.group > index) --g.group;
    groups.erase(groups.begin() + index);
    if (activeGroup >= index && activeGroup > 0) --activeGroup;
    if (partFrom == Source::Workgroup) {
        if (partId == index) { partFrom = Source::None; part.clear(); partArcs.clear(); }
        else if (partId > index) --partId;
    }
    if (stockFrom == Source::Workgroup) {
        if (stockId == index) { stockFrom = Source::Cylinder; stock.clear(); }
        else if (stockId > index) --stockId;
    }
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
        auto e = cad::turningEnvelope(b->shape, 24);
        if (!e) return e.error();
        part = std::move(e->part);
        partArcs = std::move(e->arcs);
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
        auto e = cad::turningEnvelope(b->shape, 24);
        if (!e) return e.error();
        stock = std::move(e->part);
    }
    return {};
}
void State::refreshGroups() {
    // While an outline is being redrawn it may be open; keep the last good one.
    if (partFrom == Source::Workgroup && groupOutline(*this, partId)) refreshPart();
    if (stockFrom == Source::Workgroup && groupOutline(*this, stockId)) refreshStock();
}

namespace {
bool samePlane(const cad::Plane& a, const cad::Plane& b) {
    return a.origin.Distance(b.origin) < 1e-7 && a.h.IsEqual(b.h, 1e-9) && a.v.IsEqual(b.v, 1e-9);
}
} // namespace
void State::transformGeometry(const std::vector<int>& items, const gp_Trsf& t, bool copy) {
    for (const int i : items) {
        GeoItem g = geometry.at(static_cast<std::size_t>(i));
        const cad::Plane from = planes[static_cast<std::size_t>(g.plane)];
        cad::Plane to = from;
        to.origin.Transform(t);
        to.h.Transform(t);
        to.v.Transform(t);
        const bool flat = std::abs(gp_Vec(from.origin, to.origin).Dot(gp_Vec(from.normal()))) < 1e-7 && to.normal().IsParallel(from.normal(), 1e-9);
        if (flat) {
            const auto map = [&](Point p) { return from.local(to.at(p)); };
            g.seg.a = map(g.seg.a);
            g.seg.b = map(g.seg.b);
            if (g.seg.center) g.seg.center = map(*g.seg.center);
            if (to.normal().Dot(from.normal()) < 0) g.seg.ccw = !g.seg.ccw;
        } else {
            const auto known = std::ranges::find_if(planes, [&](const cad::Plane& p) { return samePlane(p, to); });
            g.plane = static_cast<int>(known - planes.begin());
            if (known == planes.end()) { to.name = from.name + "'"; planes.push_back(to); }
        }
        if (copy) geometry.push_back(g); else geometry[static_cast<std::size_t>(i)] = g;
    }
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
    for (const GeoItem& g : s.geometry) {
        if (g.group != group || g.isPoint()) continue;
        const cad::Plane& p = s.planes[static_cast<std::size_t>(g.plane)];
        bool flat = true;
        const auto map = [&](Point q) { const gp_Pnt w = p.at(q); flat = flat && std::abs(w.Y()) < 1e-4; return Point{w.Z(), w.X()}; };
        Segment m{map(g.seg.a), map(g.seg.b), {}, g.seg.ccw};
        if (g.seg.center) m.center = map(*g.seg.center);
        if (p.h.Z() * p.v.X() - p.h.X() * p.v.Z() < 0) m.ccw = !m.ccw;
        if (!flat) return std::unexpected("The outline must lie in the lathe plane (ZX).");
        segs.push_back(m);
    }
    if (segs.empty()) return std::unexpected("The workgroup has no lines or arcs.");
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

std::vector<Tool> defaultTools() {
    const auto make = [](int n, const char* name, ToolKind k, double nose, double tip, double lead, double edge, double b, Rotation r) {
        Tool t;
        t.number = n; t.name = name; t.kind = k; t.noseRadius = nose; t.tipAngle = tip; t.leadAngle = lead; t.edgeLength = edge; t.bAxis = b; t.rotation = r;
        return t;
    };
    using enum ToolKind;
    std::vector<Tool> v{
        make(1, "CNMG 120412", Outside, 1.2, 80, 95, 12, 45, Rotation::Ccw),
        make(7, "CNMG 120404", Outside, 0.4, 80, 95, 12, 45, Rotation::Ccw),
        make(18, "VBMT 160404", Outside, 0.4, 35, 93, 16, 0, Rotation::Cw),
        make(12, "GROOVE 3 MM R0.2", Groove, 0.2, 80, 95, 20, 0, Rotation::Ccw),
        make(17, "DCMT 11T308", Inside, 0.8, 55, 93, 11, 0, Rotation::Cw),
        make(16, "DCMT 11T304", Inside, 0.4, 55, 93, 11, 0, Rotation::Cw),
        make(20, "THREAD 60 DEG", Thread, 0.1, 60, 60, 10, 0, Rotation::Cw),
        make(21, "THREAD 60 DEG INSIDE", ThreadInside, 0.1, 60, 60, 10, 0, Rotation::Cw),
        make(66, "D25 DRILL", Drill, 0, 80, 95, 60, 0, Rotation::Cw),
    };
    v[8].diameter = 25;
    v[8].pointAngle = 140;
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
}
template <class V> void fields(V&& f, Operation& o) {
    f("id", o.id); f.range("process", o.process, 7); f.range("approach", o.approach, 3); f.range("side", o.side, 2); f("tool", o.toolId);
    f("comment", o.comment); f("zStart", o.limits.zStart); f("zEnd", o.limits.zEnd); f("xMin", o.limits.xMin); f("xMax", o.limits.xMax);
    f("depthOfCut", o.depthOfCut); f("finishStock", o.finishStock); f("xStock", o.xStock); f("zStock", o.zStock); f("clearance", o.clearance);
    f("pullOff", o.pullOff); f("finishPass", o.finishPass); f("undercuts", o.undercuts); f("css", o.css); f("speed", o.cuttingSpeed);
    f("rpm", o.rpm); f("maxRpm", o.maxRpm); f("feed", o.feed); f("coolant", o.coolant); f("threadDiameter", o.threadDiameter);
    f("pitch", o.pitch); f("threadDepth", o.threadDepth); f("firstCut", o.firstCut); f("allowance", o.threadAllowance);
    f("springPasses", o.springPasses); f("threadCycle", o.threadCycle); f("depth", o.depth); f("peck", o.peck); f("cutOffX", o.cutOffX); f("code", o.code);
}
} // namespace

QString Document::save(const QString& file) {
    State s = state();
    QJsonObject root{{"format", "nordcam"}, {"version", 1}};
    root["setup"] = QJsonObject{{"name", s.setup.name}, {"number", s.setup.programNumber}, {"stockDiameter", s.setup.stockDiameter},
        {"stockBore", s.setup.stockBore}, {"face", s.setup.faceAllowance}, {"back", s.setup.backAllowance}, {"length", s.setup.partLength}, {"post", s.setup.post}};
    QJsonArray bodies, geometry, planes, part, arcs, tools, operations;
    for (const Body& b : s.bodies)
        bodies.append(QJsonObject{{"uid", b.uid}, {"name", b.name}, {"visible", b.visible}, {"shape", QString::fromLatin1(qCompress(QByteArray::fromStdString(cad::toText(b.shape))).toBase64())}});
    for (const GeoItem& g : s.geometry) { QJsonObject o = json(g.seg); o["plane"] = g.plane; o["group"] = g.group; geometry.append(o); }
    for (const cad::Plane& p : s.planes) planes.append(QJsonObject{{"name", QString::fromStdString(p.name)}, {"origin", json(p.origin.XYZ())}, {"h", json(p.h.XYZ())}, {"v", json(p.v.XYZ())}});
    for (const Polyline& l : s.part) { QJsonArray a; for (Point p : l) a.append(json(p)); part.append(a); }
    for (const Segment& a : s.partArcs) arcs.append(json(a));
    for (Tool& t : s.tools) { Writer w; fields(w, t); tools.append(w.o); }
    for (Operation& o : s.operations) { Writer w; fields(w, o); operations.append(w.o); }
    root["bodies"] = bodies; root["geometry"] = geometry; root["planes"] = planes; root["activePlane"] = s.activePlane;
    root["part"] = part; root["arcs"] = arcs; root["tools"] = tools; root["operations"] = operations;
    QJsonArray groups, stock;
    for (const Workgroup& g : s.groups) groups.append(QJsonObject{{"name", g.name}, {"visible", g.visible}});
    for (const Polyline& l : s.stock) { QJsonArray a; for (Point p : l) a.append(json(p)); stock.append(a); }
    root["groups"] = groups; root["activeGroup"] = s.activeGroup; root["stock"] = stock; root["nextUid"] = s.nextUid;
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

QString Document::load(const QString& file) {
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) return f.errorString();
    QJsonParseError error;
    const QJsonObject root = QJsonDocument::fromJson(f.readAll(), &error).object();
    if (error.error != QJsonParseError::NoError) return error.errorString();
    if (root["format"].toString() != "nordcam") return tr("This is not a NordCAM file.");
    if (root["version"].toInt() > 1) return tr("The file was made with a newer version of NordCAM.");
    auto s = std::make_shared<State>();
    const QJsonObject u = root["setup"].toObject();
    s->setup = {u["name"].toString(), u["number"].toInt(1), u["stockDiameter"].toDouble(100), u["stockBore"].toDouble(), u["face"].toDouble(),
                u["back"].toDouble(), u["length"].toDouble(100), u["post"].toString()};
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
        s->planes.push_back({o["name"].toString().toStdString(), gp_Pnt(xyz(o["origin"])), gp_Dir(h), gp_Dir(n)});
    }
    if (s->planes.empty()) s->planes.emplace_back();
    const int planes = static_cast<int>(s->planes.size());
    s->activePlane = std::clamp(root["activePlane"].toInt(), 0, planes - 1);
    s->groups.clear();
    for (const auto v : root["groups"].toArray()) s->groups.push_back({v.toObject()["name"].toString(), v.toObject()["visible"].toBool(true)});
    if (s->groups.empty()) s->groups.push_back({"1", true});
    const int groups = static_cast<int>(s->groups.size());
    s->activeGroup = std::clamp(root["activeGroup"].toInt(), 0, groups - 1);
    s->nextUid = root["nextUid"].toInt(1);
    for (const Body& b : s->bodies) s->nextUid = std::max(s->nextUid, b.uid + 1);
    s->partFrom = static_cast<Source>(std::clamp(root["partFrom"].toInt(), 0, 3));
    s->stockFrom = static_cast<Source>(std::clamp(root["stockFrom"].toInt(1), 0, 3));
    s->partId = root["partId"].toInt();
    s->stockId = root["stockId"].toInt();
    for (const auto v : root["stock"].toArray()) { Polyline l; for (const auto p : v.toArray()) l.push_back(point(p)); s->stock.push_back(std::move(l)); }
    for (const auto v : root["geometry"].toArray()) {
        const QJsonObject o = v.toObject();
        s->geometry.push_back({segment(o), std::clamp(o["plane"].toInt(), 0, planes - 1), std::clamp(o["group"].toInt(), 0, groups - 1)});
    }
    for (const auto v : root["part"].toArray()) { Polyline l; for (const auto p : v.toArray()) l.push_back(point(p)); s->part.push_back(std::move(l)); }
    for (const auto v : root["arcs"].toArray()) { const Segment a = segment(v.toObject()); if (a.center) s->partArcs.push_back(a); }
    for (const auto v : root["tools"].toArray()) { Tool t; const QJsonObject o = v.toObject(); fields(Reader{o}, t); s->tools.push_back(t); }
    for (const auto v : root["operations"].toArray()) { Operation p; const QJsonObject o = v.toObject(); fields(Reader{o}, p); s->operations.push_back(p); }
    history_ = {s};
    names_ = {QString()};
    at_ = 0;
    saved_ = s;
    path = file;
    emit changed();
    return {};
}

QString coreText(const std::string& s) { return QCoreApplication::translate("Core", s.c_str()); }
