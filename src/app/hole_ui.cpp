// The dialog for holes that are made with the milling spindle: the work, the places, the C axis and the cutting data.
#include "cad/holes.hpp"
#include "core/milling.hpp"
#include "core/relief.hpp"
#include "dialogs.hpp"
#include "icons.hpp"
#include "mill_form.hpp"
#include "theme.hpp"
#include "units.hpp"
#include <BRepAdaptor_Curve.hxx>
#include <BRep_Tool.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QFormLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>
#include <algorithm>
#include <array>

using namespace nc;

namespace {
struct Text { Q_DECLARE_TR_FUNCTIONS(Dialogs) };
const QString kDeg = QStringLiteral("°");
QDoubleSpinBox* number(double v, double lo, double hi, const QString& unit = QStringLiteral(" mm"), int decimals = 3) { return millNumber(v, lo, hi, unit, decimals); }
} // namespace

QString holeWorkName(HoleWork w) {
    switch (w) {
    case HoleWork::Drill: return Text::tr("Drill or centre");
    case HoleWork::ChipBreak: return Text::tr("Drill, break the chips");
    case HoleWork::Peck: return Text::tr("Deep hole, all the way out");
    case HoleWork::Tap: return Text::tr("Tap");
    case HoleWork::Ream: return Text::tr("Ream or bore, feed out");
    case HoleWork::Spiral: return Text::tr("Mill the hole in a spiral");
    }
    return {};
}
StartRows drillStartRows(QFormLayout* f, const Operation& op) {
    auto* way = named(new QComboBox, "drillStart");
    auto* depth = named(takes(number(op.startDepth, 0, 5000), Takes::Length), "startDepth");
    way->addItems({Text::tr("At the surface"), Text::tr("Where the hole ends"), Text::tr("At a depth")});
    way->setCurrentIndex(static_cast<int>(op.drillStart));
    way->setToolTip(Text::tr("A drill that follows another one in the same hole can go down with rapid. Where the hole ends is taken from the operations before this one, and the feed starts the clearance before the drill meets material."));
    depth->setToolTip(Text::tr("The depth of the tip, from the surface. The feed starts the clearance before it. The hole has to be at least as wide as this drill, otherwise the operation turns red."));
    f->addRow(Text::tr("The feed starts"), way);
    f->addRow(Text::tr("Start depth"), depth);
    const auto show = [=](bool on) {
        f->setRowVisible(way, on);
        f->setRowVisible(depth, on && way->currentIndex() == static_cast<int>(DrillStart::Depth));
    };
    QObject::connect(way, &QComboBox::currentIndexChanged, way, [=] { show(f->isRowVisible(way)); });
    show(true);
    return {show, [=](Operation& o) {
        o.drillStart = f->isRowVisible(way) ? static_cast<DrillStart>(way->currentIndex()) : DrillStart::Surface;
        o.startDepth = depth->value();
    }};
}
void fitMillTool(Operation& o, const Tool& t, const Machine& machine, int material) {
    if (o.process == Process::MillRough) {
        const Mill& k = t.mill;
        const bool wide = k.form == MillForm::Face || k.form == MillForm::HighFeed || k.form == MillForm::Shoulder, ball = k.form == MillForm::Ball || k.form == MillForm::Lollipop;
        const double flat = ball ? t.largest() : k.form == MillForm::Face ? t.diameter : t.largest() - 2 * k.corner;
        const auto two = [](double v) { return std::floor(v * 100 + 1e-6) / 100; };
        o.depthOfCut = two(std::min(k.cut > 0 ? k.cut : 1e9, wide ? k.cut : ball ? t.diameter / 5 : t.diameter / 2));
        o.mill.sideStep = two(std::min((wide ? 0.7 : ball ? 0.2 : 0.5) * t.largest(), 0.95 * flat));
        o.mill.stepUp = two(std::min(o.depthOfCut, std::max(0.5, 0.1 * t.largest())));
        if (k.form == MillForm::Face && o.mill.area != RoughArea::Model) { o.mill.area = RoughArea::Face; if (o.mill.way != RoughWay::OneWay) o.mill.way = RoughWay::Rows; }
        o.mill.rampAngle = std::clamp(k.ramp, 0.1, 10.0);
        suggestMillOperation(o, t, machine, material);
        return;
    }
    if (o.process == Process::MillDynamic) { // deep, and thin to the side
        const Mill& k = t.mill;
        const auto two = [](double v) { return std::floor(v * 100 + 1e-6) / 100; };
        o.depthOfCut = two(std::min(k.cut > 0 ? k.cut : 1e9, 2 * t.diameter));
        o.mill.sideStep = std::max(0.01, two(0.1 * t.largest()));
        o.mill.stepUp = two(std::max(0.5, 0.1 * t.largest()));
        o.mill.rampAngle = std::clamp(k.ramp, 0.1, 10.0);
        suggestMillOperation(o, t, machine, material);
        return;
    }
    if (followsModel(o.process)) { // ridges of a hundredth where there is a radius
        const double corner = Nose::of(t).corner, step = std::clamp(corner > 0 ? cuspStep(t, 0.01, true) : 0.05 * t.largest(), 0.02, 0.5 * t.largest());
        o.mill.sideStep = o.depthOfCut = std::max(0.01, std::floor(step * 100 + 1e-6) / 100);
        o.entry.radius = o.exit.radius = std::max(0.2, std::round(t.largest()) / 10);
        suggestMillOperation(o, t, machine, material);
        return;
    }
    if (o.process == Process::MillThread) {
        fitMillThread(o, t);
        suggestMillOperation(o, t, machine, material);
        return;
    }
    if (o.process == Process::MillContour) {
        const Mill& k = t.mill;
        o.mill.chamfer = k.form == MillForm::Chamfer ? std::min(1.0, 0.4 * (t.diameter - k.tip) / 2) : 0;
        if (k.form == MillForm::Chamfer) o.mill.chamferBelow = std::min(0.5, 0.1 * t.diameter);
        o.depthOfCut = std::round(std::min(k.cut > 0 ? k.cut : 1e9, k.form == MillForm::Face || k.form == MillForm::HighFeed || k.form == MillForm::Slot ? k.cut : t.diameter / 2) * 100) / 100;
        if (k.form == MillForm::CornerRound) o.depth = k.corner;
        o.mill.ramp = !k.centre && k.form != MillForm::Slot && k.form != MillForm::Dovetail && k.form != MillForm::CornerRound; // these come in from the side, at their depth
        o.mill.rampAngle = std::clamp(k.ramp, 0.1, 30.0);
        suggestMillOperation(o, t, machine, material);
        return;
    }
    const bool tap = t.milling() && t.mill.form == MillForm::Tap, finish = t.milling() && (t.mill.form == MillForm::Reamer || t.mill.form == MillForm::BoringHead);
    if (tap) o.mill.work = HoleWork::Tap;
    else if (finish) o.mill.work = HoleWork::Ream;
    else if (o.mill.work == HoleWork::Tap || o.mill.work == HoleWork::Ream) o.mill.work = HoleWork::Drill;
    if (!t.milling() && o.mill.work == HoleWork::Spiral) o.mill.work = HoleWork::Drill;
    if (!t.centre.empty()) { o.depth = std::round(t.centreDepth(1e9) / 2 * 100) / 100; o.mill.toTip = true; }
    if (t.milling() && t.mill.form == MillForm::Chamfer) { o.depth = std::round(depthForDiameter(t, t.diameter * 0.6) * 100) / 100; o.mill.toTip = true; }
    if (!t.centre.empty() || (t.milling() && t.mill.form == MillForm::Chamfer)) { // it makes its own hole, and only goes down a little
        o.drillStart = DrillStart::Surface;
        if (startsInHole(o.mill.work)) o.mill.work = HoleWork::Drill;
    }
    if (o.mill.holeDiameter <= t.largest()) o.mill.holeDiameter = std::ceil(t.largest() * 1.5);
    suggestMillOperation(o, t, machine, material);
}

// ---- Places from the workspace ---------------------------------------------------------------
namespace {
// Every hole knows what it was taken from, also when they change places.
const ModelPart& partAt(const std::vector<ModelPart>& from, std::size_t i) { static const ModelPart none; return i < from.size() ? from[i] : none; }
std::vector<ModelPart> ofModels(const std::vector<ModelPart>& from) { return std::ranges::any_of(from, [](const ModelPart& p) { return p.model > 0; }) ? from : std::vector<ModelPart>{}; }
bool sameHole(const Hole& a, const Hole& b) { return std::abs(a.x - b.x) + std::abs(a.y - b.y) + std::abs(a.angle - b.angle) < 1e-3; }
void join(HoleGroup& to, const HoleGroup& g) { // without those that are there
    for (std::size_t i = 0; i < g.holes.size(); ++i) if (std::ranges::none_of(to.holes, [&](const Hole& h) { return sameHole(h, g.holes[i]); })) { to.holes.push_back(g.holes[i]); to.from.push_back(partAt(g.from, i)); }
}
// The shortest way from hole to hole is roughly the one around.
void shorten(HoleGroup& g) {
    if (g.holes.size() < 3) return;
    std::vector<std::size_t> left, way{0};
    for (std::size_t i = 1; i < g.holes.size(); ++i) left.push_back(i);
    while (!left.empty()) {
        const Hole at = g.holes[way.back()];
        const auto next = std::ranges::min_element(left, {}, [&](std::size_t i) { const Hole& h = g.holes[i]; return 1000 * std::abs(std::remainder(h.angle - at.angle, 360.0)) + std::hypot(h.x - at.x, h.y - at.y); });
        way.push_back(*next);
        left.erase(next);
    }
    const HoleGroup was = g;
    for (std::size_t k = 0; k < way.size(); ++k) { g.holes[k] = was.holes[way[k]]; g.from[k] = was.from[way[k]]; }
}
bool cone(const Tool& t) { return !t.centre.empty() || (t.milling() && t.mill.form == MillForm::Chamfer); } // it goes as deep as its diameter at the surface tells
} // namespace
std::expected<std::vector<HoleGroup>, QString> holesFrom(const State& s, const std::vector<int>& geometry, const std::vector<TopoDS_Shape>& shapes, const std::vector<Uid>& bodies, Side side, bool rims) {
    std::vector<HoleGroup> out;
    const gp_Trsf toSpindle = s.spindleFrame(side == Side::Sub).Inverted();
    bool away = false;
    const auto round = [](double v) { return std::abs(v) < 5e-5 ? 0.0 : std::round(v * 1e4) / 1e4; };
    const auto add = [&](gp_Pnt at, gp_Dir way, double diameter, double depth, bool free, bool through = false, const ModelPart* from = nullptr, const cad::RoundHole* rim = nullptr) {
        at.Transform(toSpindle);
        way.Transform(toSpindle);
        // What is drawn from behind is still machined from the front.
        if (free && way.Z() < -0.999) way.Reverse();
        HoleGroup g;
        Hole h;
        double top = 0;
        if (way.Z() > 0.9999) { h = {round(at.X()), round(at.Y()), 0}; top = at.Z(); }
        else if (std::abs(way.Z()) < 1e-3) {
            const double a = std::atan2(way.Y(), way.X());
            g.plane = MillPlane::Around;
            h = {round(-at.Z()), round(-std::sin(a) * at.X() + std::cos(a) * at.Y()), round(a < -1e-9 ? a * 180 / std::numbers::pi + 360 : a * 180 / std::numbers::pi)};
            top = std::cos(a) * at.X() + std::sin(a) * at.Y();
        } else {
            if (free && way.Z() < 0) way.Reverse();
            if (way.Z() < 0) { away = true; return; } // from behind
            g.plane = MillPlane::Tilted;
            g.tilt = round(std::acos(way.Z()) * 180 / std::numbers::pi);
            const double a = std::atan2(way.Y(), way.X()) * 180 / std::numbers::pi;
            const Frame f = millFrame(g.plane, a, g.tilt);
            const Point3 p = f.local({at.X(), at.Y(), at.Z()});
            h = {round(p.x), round(p.y), round(a < -1e-9 ? a + 360 : a)};
            top = p.z;
        }
        g.diameter = round(diameter); g.top = round(top); g.depth = round(depth); g.through = through;
        g.from = {from ? *from : ModelPart{}};
        g.holes = {h};
        if (rim && rims) { g.rim = round(rim->rim); g.rimDiameter = round(rim->rimDiameter); g.rounded = rim->rounded; }
        for (HoleGroup& e : out) if (e.plane == g.plane && std::abs(e.tilt - g.tilt) < 1e-3 && std::abs(e.diameter - g.diameter) < 1e-3 && std::abs(e.top - g.top) < 1e-3 && std::abs(e.depth - g.depth) < 1e-3 && e.through == g.through && std::abs(e.rim - g.rim) + std::abs(e.rimDiameter - g.rimDiameter) < 1e-3 && e.rounded == g.rounded) {
            join(e, g);
            return;
        }
        out.push_back(std::move(g));
    };
    for (const int id : geometry) if (const Element* e = s.sketch.find(id)) {
        const Cs& cs = s.planeOf(*e);
        if (e->kind != Kind::Point && e->radius <= 0) continue;
        add(cs.at(e->p).Translated(gp_Vec(cs.normal()) * e->depth), cs.normal(), e->kind == Kind::Point ? 0 : 2 * e->radius, 0, true);
    }
    // Faces and edges belong to one of the models.
    for (const Body& b : s.bodies) {
        std::vector<TopoDS_Shape> own;
        const bool whole = std::ranges::find(bodies, b.uid) != bodies.end();
        TopTools_IndexedMapOfShape has;
        TopExp::MapShapes(b.shape, has);
        for (const TopoDS_Shape& p : shapes) if (has.Contains(p) && p.ShapeType() >= TopAbs_FACE) own.push_back(p);
        if (own.empty() && !whole) continue;
        for (const cad::RoundHole& h : cad::roundHoles(b.shape, own)) { const ModelPart part = s.holePart(b, h); add(h.mouth, h.out, h.diameter, h.depth, false, h.through, &part, &h); }
        for (const TopoDS_Shape& p : own) if (p.ShapeType() == TopAbs_VERTEX) { const ModelPart part = s.partsOf({p}).front(); add(BRep_Tool::Pnt(TopoDS::Vertex(p)), s.plane().normal(), 0, 0, true, false, &part); }
    }
    if (out.empty()) return std::unexpected(away ? Text::tr("These holes look away from the front, so the tool cannot reach them from this spindle.") : Text::tr("Select points, circles or holes in the model first."));
    std::ranges::stable_sort(out, std::greater{}, [](const HoleGroup& g) { return g.holes.size(); });
    for (HoleGroup& g : out) shorten(g);
    return out;
}
void addPlaces(Milling& to, const Milling& more) {
    const auto group = [](const Milling& m) { HoleGroup g; g.holes = m.holes; g.from = m.from; g.from.resize(m.holes.size()); return g; };
    HoleGroup all = group(to);
    join(all, group(more));
    shorten(all);
    to.holes = all.holes;
    to.from = ofModels(all.from);
}
QString keepLocked(std::vector<HoleGroup>& groups, const std::optional<MillLock>& lock) {
    if (!lock) return {};
    for (HoleGroup& g : groups) for (std::size_t i = g.holes.size(); i-- > 0;) if (!liesIn(*lock, {{}, g.plane, g.holes[i].angle, 0, {}, g.tilt})) { g.holes.erase(g.holes.begin() + static_cast<std::ptrdiff_t>(i)); g.from.erase(g.from.begin() + static_cast<std::ptrdiff_t>(i)); }
    std::erase_if(groups, [](const HoleGroup& g) { return g.holes.empty(); });
    return groups.empty() ? Text::tr("None of these holes can be made from the coordinate plane that the process is locked to.") : QString();
}
bool takesDepth(const Operation& o, const Tool& t) { return o.process == Process::Holes && o.mill.work != HoleWork::Tap && !cone(t); }
void setDepth(Operation& o, const HoleGroup& g) {
    if (!o.mill.depthOfHole || g.depth <= 0) return; // a point and a circle have none
    o.depth = g.depth + (g.through ? o.mill.pastHole : 0);
    o.mill.toTip = false;
}
std::vector<HoleGroup> holesOf(const Operation& o, const std::vector<Operation>& work, const std::vector<HoleGroup>& all, const std::vector<Tool>& tools) {
    const auto toolOf = [&](const Operation& p) -> const Tool& { return tools[static_cast<std::size_t>(p.toolId)]; };
    const auto taps = [](const Operation& p) { return p.process == Process::Holes && p.mill.work == HoleWork::Tap; };
    const auto pitch = [&](const Operation& p) { return p.process == Process::MillThread ? p.pitch : toolOf(p).pitchMax; };
    // A hole with the diameter that it makes. The diameter of a milled thread is the one between the teeth, as the hole before it.
    const auto exact = [&](const Operation& p, const HoleGroup& g) {
        const bool threads = p.process == Process::MillThread;
        return (threads || !cone(toolOf(p))) && std::abs(g.diameter - (threads ? p.threadDiameter : p.mill.work == HoleWork::Spiral ? p.mill.holeDiameter : toolOf(p).largest())) < (threads ? 0.3 * p.pitch : 0.01);
    };
    const auto core = [&](const Operation& p, const HoleGroup& g) { return taps(p) && std::abs(g.diameter - (toolOf(p).largest() - 1.08 * pitch(p))) < 0.3 * pitch(p); }; // drawn as it is before the thread
    const auto some = [&](auto what) { return std::ranges::any_of(work, [&](const Operation& p) { return atPlaces(p.process) && p.side == o.side && p.mill.holes.empty() && what(p); }); };
    const auto own = [&](const Operation& p) { // the holes that the tool tells it is for
        std::vector<const HoleGroup*> out;
        const auto take = [&](auto wanted) { if (out.empty()) for (const HoleGroup& g : all) if (wanted(g)) out.push_back(&g); };
        if (taps(p)) take([&](const HoleGroup& g) { return core(p, g) && some([&](const Operation& q) { return !taps(q) && q.process == Process::Holes && !cone(toolOf(q)) && std::abs(toolOf(q).largest() - g.diameter) < 0.3 * pitch(p); }); }); // the ones that are drilled for it
        take([&](const HoleGroup& g) { return exact(p, g); });
        take([&](const HoleGroup& g) { return core(p, g); });
        // The drill before a thread is a little wider than the hole in the model when that is drawn to the teeth.
        if (p.process == Process::Holes && !taps(p) && !cone(toolOf(p)))
            take([&](const HoleGroup& g) { return some([&](const Operation& q) { return (core(q, g) || (q.process == Process::MillThread && exact(q, g))) && std::abs(toolOf(p).largest() - g.diameter) < 0.3 * pitch(q); }); });
        return out;
    };
    const Tool& tool = toolOf(o);
    const double wide = cone(tool) || (o.process == Process::MillThread && o.mill.threadOutside) ? 0 : tool.largest();
    std::vector<const HoleGroup*> mine = own(o);
    if (mine.empty()) {
        std::set<const HoleGroup*> theirs;
        for (const Operation& p : work) if (atPlaces(p.process) && p.side == o.side && p.mill.holes.empty()) for (const HoleGroup* g : own(p)) if (g->diameter <= 0 || wide < g->diameter + 0.01) theirs.insert(g);
        for (const HoleGroup& g : all) if (theirs.contains(&g)) mine.push_back(&g);
    }
    if (mine.empty()) { // none of them tell, so it is the first that the tool goes down in, or nearly does
        const auto into = [&](double more) { const auto i = std::ranges::find_if(all, [&](const HoleGroup& g) { return g.diameter <= 0 || wide < g.diameter + more; }); if (mine.empty() && i != all.end()) mine.push_back(&*i); };
        into(0.01);
        into(std::max(0.2, 0.05 * wide));
    }
    // What is made in the same way is one operation. The depth of a thread is typed, and it is another one in a deeper hole.
    const bool typed = cone(tool) || (o.process == Process::Holes && !taps(o) && !o.mill.depthOfHole);
    std::vector<HoleGroup> out;
    for (const HoleGroup* g : mine) for (std::size_t i = 0; i < g->holes.size(); ++i) {
        HoleGroup one = *g;
        one.holes = {g->holes[i]};
        one.from = {partAt(g->from, i)};
        // A hole with steps is one hole for a tool that only makes the mouth of it.
        if (cone(tool)) for (const HoleGroup& e : all) if (e.plane == g->plane && std::abs(e.tilt - g->tilt) < 1e-3 && e.top > one.top + 1e-3) for (std::size_t k = 0; k < e.holes.size(); ++k) if (sameHole(e.holes[k], g->holes[i])) { one = e; one.holes = {e.holes[k]}; one.from = {partAt(e.from, k)}; }
        const auto same = std::ranges::find_if(out, [&](const HoleGroup& e) { return e.plane == one.plane && std::abs(e.tilt - one.tilt) < 1e-3 && std::abs(e.top - one.top) < 1e-3 && (typed || (std::abs(e.depth - one.depth) < 1e-3 && e.through == one.through)); });
        if (same == out.end()) { out.push_back(std::move(one)); continue; }
        if (std::abs(same->diameter - one.diameter) > 1e-3) same->diameter = -1; // several
        join(*same, one);
    }
    for (HoleGroup& g : out) shorten(g);
    return out;
}
QString holeGroupName(const HoleGroup& g) {
    QString t = QStringLiteral("%1 × ").arg(g.holes.size()) + (g.diameter > 0 ? "⌀" + len(g.diameter) : g.diameter < 0 ? Text::tr("hole") : Text::tr("point"));
    if (g.depth > 0) t += ", " + (g.through ? Text::tr("through %1") : Text::tr("depth %1")).arg(len(g.depth));
    return t + ", " + (g.plane == MillPlane::Tilted ? QStringLiteral("B%1°").arg(num(g.tilt, 3)) : g.plane == MillPlane::Around ? Text::tr("from the side") : Text::tr("in the front"));
}

// ---- The table of places ---------------------------------------------------------------------
PlacesPage placesPage(const Operation& op, const Machine& machine, const MillAt& at, const PlacesFor& use) {
    const Milling& m = op.mill;
    auto* w = new QWidget;
    auto* pl = new QVBoxLayout(w);
    auto* row = new QHBoxLayout;
    auto *fetch = named(new QPushButton(Text::tr("From the selection")), "pickHoles"), *more = named(new QPushButton(Text::tr("Add from the selection")), "addHoles");
    fetch->setToolTip(Text::tr("Points and circles in the geometry, or holes, edges and points on a model. With a whole model selected all its holes are found."));
    row->addWidget(fetch);
    row->addWidget(more);
    pl->addLayout(row);
    auto* found = named(new QComboBox, "foundHoles");
    found->hide();
    pl->addWidget(found);
    auto* list = named(new QTableWidget(0, 3), "holes");
    list->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    list->verticalHeader()->setDefaultSectionSize(26);
    list->setColumnHidden(2, !machine.turns());
    list->setMinimumSize(300, 220);
    pl->addWidget(list, 1);
    auto* hint = new QLabel;
    hint->setWordWrap(true);
    pl->addWidget(hint);
    const auto say = [hint](const QString& text, bool important = true) { setLook(hint, important ? "warning" : "dim"); hint->setText(text); };
    // The last row is empty, to write a new place in.
    auto holes = std::make_shared<std::vector<Hole>>(m.holes);
    auto from = std::make_shared<std::vector<ModelPart>>(m.from); // one for each of them
    from->resize(m.holes.size());
    // As they were chosen, so that those in another plane come back when it is no longer locked to this one.
    struct Kept { Milling as; bool locked; QString note; };
    auto kept = std::make_shared<Kept>(Kept{m, m.ownAim, {}});
    const auto fill = [=] {
        const QSignalBlocker quiet(list);
        list->setRowCount(static_cast<int>(holes->size()) + 1);
        for (int r = 0; r < list->rowCount(); ++r) for (int c = 0; c < 3; ++c) {
            const Hole h = static_cast<std::size_t>(r) < holes->size() ? (*holes)[static_cast<std::size_t>(r)] : Hole{};
            list->setItem(r, c, new QTableWidgetItem(static_cast<std::size_t>(r) < holes->size() ? c == 0 ? len(h.x) : c == 1 ? len(h.y) : num(h.angle, 4) : QString()));
        }
    };
    fill();
    // The form may be gone when a table is changed from the outside, so everything hangs on the widgets.
    const auto keep = [=](bool typed) {
        const Milling now = use.now().mill;
        Milling& k = kept->as;
        k.ownAim = now.ownAim; k.aimPlane = now.aimPlane; k.aimAngle = now.aimAngle; k.aimTilt = now.aimTilt;
        k.plane = use.plane(); k.tilt = use.tilt(); k.holes = *holes; k.from = *from; k.typedPlaces = typed;
    };
    QObject::connect(list, &QTableWidget::cellChanged, w, [=](int r, int c) {
        const QString text = list->item(r, c)->text().trimmed();
        const auto sum = sumOf(text);
        const bool ok = sum.has_value();
        const double v = sum.value_or(0);
        const auto k = static_cast<std::size_t>(r);
        const auto lock = use.lock();
        const bool typed = lock && (holes->empty() || kept->as.typedPlaces);
        kept->note.clear();
        if (ok && c == 2 && lock && !liesIn(*lock, use.plane(), v, use.tilt())) {
            kept->note = Text::tr("The process is locked to a coordinate plane at C%1°, so the places cannot have another angle. Several angles are under Rotation.").arg(num(use.angle(), 4));
            say(kept->note);
            QMetaObject::invokeMethod(list, fill, Qt::QueuedConnection);
            return;
        }
        if (text.isEmpty() && k < holes->size() && c == 0) { holes->erase(holes->begin() + r); from->erase(from->begin() + r); } // no X: no hole
        else if (ok) {
            if (k >= holes->size()) { holes->push_back({0, 0, use.angle()}); from->emplace_back(); }
            const std::size_t which = std::min(k, holes->size() - 1);
            Hole& h = (*holes)[which];
            (c == 0 ? h.x : c == 1 ? h.y : h.angle) = c == 2 ? v : typedLength(v);
            (*from)[which] = {}; // it is where it was typed, whatever becomes of the model
            if (std::exchange(kept->as.modelChanged, false)) std::ranges::fill(*from, ModelPart{}); // they were looked at
        }
        keep(typed);
        QMetaObject::invokeMethod(list, fill, Qt::QueuedConnection);
    });

    const auto look = [=] {
        const bool around = use.plane() == MillPlane::Around, tilted = use.plane() == MillPlane::Tilted;
        list->setHorizontalHeaderLabels({around ? Text::tr("X (from Z0)") : "X", "Y", "C " + kDeg});
        QString text = around ? Text::tr("X goes from Z0 and into the part, Y is to the side of the centre line, and C is the angle of each hole. An empty X takes the row away.")
                              : Text::tr("X and Y are measured from the centre line. X points up in the lathe plane. An empty X takes the row away.");
        if (tilted) text = Text::tr("X and Y are measured from the zero point in the tilted plane: X points outwards and back, and Y to the side. The easiest way is to take the holes from the selection. An empty X takes the row away.");
        if (!machine.turns()) text = Text::tr("X and Y are measured from the zero point. An empty X takes the row away.");
        if (holes->empty()) text = Text::tr("With an empty table, the holes that are selected when you press Do It are made.") + " " + text;
        if (!kept->note.isEmpty()) say(kept->note); else say(text, false);
    };
    auto groups = std::make_shared<std::vector<HoleGroup>>();
    struct Before { std::vector<Hole> holes; std::vector<ModelPart> from; bool changed{false}; }; // the other kinds of holes are added to the same ones
    auto before = std::make_shared<Before>();
    const auto take = [=](const HoleGroup& g) {
        const bool add = !before->holes.empty() && g.plane == use.plane() && (g.plane != MillPlane::Tilted || std::abs(g.tilt - use.tilt()) < 1e-3);
        *holes = add ? before->holes : std::vector<Hole>{};
        *from = add ? before->from : std::vector<ModelPart>{};
        kept->as.modelChanged = add && before->changed;
        for (std::size_t i = 0; i < g.holes.size(); ++i) if (std::ranges::find(*holes, g.holes[i]) == holes->end()) { holes->push_back(g.holes[i]); from->push_back(g.from[i]); }
        fill();
        kept->note.clear();
        kept->note = use.chosen(g, add);
        if (!kept->note.isEmpty()) say(kept->note);
        keep(false);
    };
    const auto pick = [=](bool add) {
        auto r = at.pick(use.side());
        found->hide();
        if (!r) { say(r.error()); return; }
        if (const QString e = keepLocked(*r, use.lock()); !e.isEmpty()) { say(e); return; }
        *groups = *r;
        *before = add ? Before{*holes, *from, kept->as.modelChanged} : Before{};
        // With several kinds of holes, the one that the tool fits is the likely one.
        const auto best = std::ranges::min_element(*groups, {}, use.misfit) - groups->begin();
        const QSignalBlocker quiet(found);
        found->clear();
        for (const HoleGroup& g : *groups) found->addItem(holeGroupName(g));
        found->setCurrentIndex(static_cast<int>(best));
        found->setVisible(groups->size() > 1);
        take((*groups)[static_cast<std::size_t>(best)]);
    };
    QObject::connect(fetch, &QPushButton::clicked, w, [=] { pick(false); });
    QObject::connect(more, &QPushButton::clicked, w, [=] { pick(true); });
    QObject::connect(found, &QComboBox::currentIndexChanged, w, [=](int i) { if (i >= 0 && static_cast<std::size_t>(i) < groups->size()) take((*groups)[static_cast<std::size_t>(i)]); });
    const auto relock = [=] {
        Milling& k = kept->as;
        if (!kept->locked) { k.plane = use.plane(); k.tilt = use.tilt(); } // it could be chosen by hand
        Operation n = use.now();
        kept->locked = n.mill.ownAim;
        n.mill.holes = k.holes; n.mill.from = k.from; n.mill.plane = k.plane; n.mill.tilt = k.tilt; n.mill.typedPlaces = k.typedPlaces;
        const std::size_t gone = moveLock(n, k);
        kept->note = gone ? Text::tr("%1 of the places do not go along the coordinate plane that the process is locked to, so they are left out. Get the right ones from the selection.").arg(gone) : QString();
        if (!n.mill.ownAim) k.ownAim = false;
        else if (k.typedPlaces && !gone) k = n.mill;
        *holes = n.mill.holes;
        *from = n.mill.from;
        from->resize(holes->size());
        fill();
        return std::pair(n.mill.plane, n.mill.tilt);
    };
    return {w, hint, [=](Milling& o) { o.holes = *holes; o.typedPlaces = o.ownAim && kept->as.typedPlaces; o.from = ofModels(*from); o.modelChanged = kept->as.modelChanged && !o.from.empty(); }, look, relock};
}

// ---- The dialog ----------------------------------------------------------------------------------
Sheet<Operation> millEditor(const Operation& op, const std::vector<Tool>& tools, const Machine& machine, int material, const MillAt& at, const std::function<std::function<std::vector<CoolantUse>()>(QFormLayout*)>& coolantRows) {
    auto* w = new QWidget;
    auto* outer = new QVBoxLayout(w);
    outer->setContentsMargins(0, 0, 0, 0);
    auto* tabs = named(new QTabWidget, "millTabs");
    outer->addWidget(tabs);
    const Milling& m = op.mill;

    // The work
    auto* page = new QWidget;
    auto* f = new QFormLayout(page);
    auto* tool = named(new QComboBox, "tool");
    for (int i = 0; i < static_cast<int>(tools.size()); ++i) {
        const Tool& t = tools[static_cast<std::size_t>(i)];
        if (i == op.toolId || toolFits(op.process, t)) tool->addItem(toolIcon(t), QStringLiteral("T%1.%2  %3").arg(t.number).arg(t.suffix, 2, 10, QLatin1Char('0')).arg(QString::fromStdString(t.name)), i);
    }
    tool->setCurrentIndex(std::max(0, tool->findData(op.toolId)));
    explainTools(tool, tools, machine.turns());
    const auto toolNow = [tools, tool] { return tools[static_cast<std::size_t>(std::clamp(tool->currentData().toInt(), 0, static_cast<int>(tools.size()) - 1))]; };
    auto* side = named(new QComboBox, "side");
    side->addItems({Text::tr("Main spindle"), Text::tr("Second spindle")});
    side->setCurrentIndex(static_cast<int>(op.side));
    if (machine.spindles < 2 && op.side == Side::Main) side->removeItem(1);
    auto* plane = named(new QComboBox, "plane");
    plane->addItems({machine.turns() ? Text::tr("In the front (B0)") : Text::tr("From above"), Text::tr("From the side (B90)"), Text::tr("Tilted")});
    plane->setCurrentIndex(static_cast<int>(m.plane));
    auto* tilt = named(takes(number(m.tilt, 0.001, 89.999, kDeg), Takes::Angle), "tilt");
    tilt->setToolTip(Text::tr("How far the head leans from the front towards the side. On the second spindle the program has 180° minus this."));
    auto* work = named(new QComboBox, "work");
    for (int i = 0; i < kHoleWorks; ++i) work->addItem(holeWorkName(static_cast<HoleWork>(i)));
    work->setCurrentIndex(static_cast<int>(m.work));
    auto* comment = new QLineEdit(QString::fromStdString(op.comment));
    f->addRow(Text::tr("Tool"), tool);
    if (machine.turns()) f->addRow(Text::tr("Spindle"), side);
    const AimRows aim = aimRows(w, f, op, machine, at, side);
    if (machine.turns()) { f->addRow(Text::tr("The tool comes"), plane); f->addRow(Text::tr("Tilt from the front (B)"), tilt); } else { tilt->setParent(w); tilt->hide(); side->setParent(w); side->hide(); plane->setParent(w); plane->hide(); }
    f->addRow(Text::tr("Work"), work);
    f->addRow(Text::tr("Comment"), comment);
    auto* top = named(takes(number(m.top, -5000, 5000), Takes::Z), "top");
    auto* outside = named(takes(number(2 * m.top, 0, 5000), Takes::Diameter), "topDiameter");
    auto *depth = named(takes(number(op.depth, 0.01, 5000), Takes::Length), "holeDepth"), *mouth = named(takes(number(0, 0, 1000), Takes::Diameter), "mouth");
    auto* to = named(new QComboBox, "depthTo");
    to->addItems({Text::tr("To the full diameter"), Text::tr("To the tip")});
    to->setCurrentIndex(m.toTip);
    auto *hole = named(takes(number(m.holeDiameter, 0.1, 2000), Takes::Diameter), "holeDiameter"), *turn = named(number(op.depthOfCut, 0.01, 100), "depthOfCut"), *peck = named(number(op.peck, 0.01, 500), "peck"), *dwell = named(number(m.dwell, 0, 60, " s", 2), "dwell"), *clear = named(number(op.clearance, 0.1, 500), "clearance");
    auto* climb = new QComboBox;
    climb->addItems({Text::tr("Climb milling"), Text::tr("Conventional milling")});
    climb->setCurrentIndex(m.climb ? 0 : 1);
    mouth->setToolTip(Text::tr("The diameter that the tool makes at the surface. It follows the depth, and the depth follows it."));
    clear->setToolTip(Text::tr("The feed starts this far over the surface. Where the stock is higher, the tool goes over it between the holes."));
    f->addRow(Text::tr("Surface, Z"), top);
    f->addRow(Text::tr("Surface, diameter"), outside);
    f->addRow(Text::tr("Diameter of the hole"), hole);
    f->addRow(Text::tr("Depth"), depth);
    auto* follows = named(new QCheckBox(Text::tr("The depth of the hole in the model")), "depthOfHole");
    auto* past = named(takes(number(m.pastHole, 0, 100), Takes::Length), "pastHole");
    follows->setChecked(m.depthOfHole);
    follows->setToolTip(Text::tr("Holes from a model are made as deep as they are there, at the full diameter. Holes with other depths become operations of their own. The number over this is for points and circles, which have no depth, and it is used for all of them when you type it."));
    past->setToolTip(Text::tr("A hole that goes through the part in the model gets this much more at the full diameter, so the tip comes all the way out."));
    auto* tipAt = named(new QLabel, "tipDepth");
    setLook(tipAt, "dim");
    f->addRow(QString(), tipAt);
    f->addRow(follows);
    f->addRow(Text::tr("Past a hole that goes through"), past);
    f->addRow(Text::tr("The depth is"), to);
    f->addRow(Text::tr("Diameter at the surface"), mouth);
    const StartRows starts = drillStartRows(f, op);
    f->addRow(Text::tr("Down for each turn"), turn);
    f->addRow(Text::tr("Milling direction"), climb);
    f->addRow(Text::tr("Each peck"), peck);
    f->addRow(Text::tr("Wait at the bottom"), dwell);
    f->addRow(Text::tr("Clearance"), clear);

    const auto aimNow = [=] { Operation n = op; aim.read(n); return n; };
    const auto tooling = [=] { const Tool t = toolNow(); return !t.centre.empty() || (t.milling() && t.mill.form == MillForm::Chamfer); };
    auto look = std::make_shared<std::function<void()>>();
    struct Deep { bool setting{false}; double depth{0}; bool through{false}; }; // of the holes that were taken from the model
    const auto deep = std::make_shared<Deep>();
    bool known = false;
    for (const ModelPart& p : m.from) if (p.model > 0 && p.kind == ModelPart::Hole) {
        if (!std::exchange(known, true)) { deep->depth = p.depth; deep->through = p.through; }
        else if (std::abs(p.depth - deep->depth) > 1e-3 || p.through != deep->through) { *deep = {}; break; } // one depth for holes of several
    }
    const auto tapping = [=] { return work->currentIndex() == static_cast<int>(HoleWork::Tap); };
    const auto fromHole = [=] {
        if (!follows->isChecked() || deep->depth <= 0 || tooling() || tapping()) return;
        deep->setting = true;
        depth->setValue(deep->depth + (deep->through ? past->value() : 0));
        deep->setting = false;
        to->setCurrentIndex(0);
    };
    const PlacesPage places = placesPage(op, machine, at, {
        [=] { return static_cast<Side>(std::max(0, side->currentIndex())); }, [=] { return static_cast<MillPlane>(plane->currentIndex()); }, [=] { return tilt->value(); },
        // Holes that are not of this diameter are all the same, so the first group stays.
        [=](const HoleGroup& g) { return std::abs(g.diameter - toolNow().largest()) < 0.01 ? 0.0 : 1.0; },
        [=, look = look.get()](const HoleGroup& g, bool added) { // the widgets keep it; a pointer that counts would keep itself
            const bool cone = tooling(), spiral = work->currentIndex() == static_cast<int>(HoleWork::Spiral);
            const double surface = g.plane == MillPlane::Around ? g.top > 0 ? 2 * g.top : 2 * at.stockRadius(static_cast<Side>(side->currentIndex())) : g.top;
            if (added) { // what is there counts for all of them
                const bool deeper = follows->isChecked() && !cone && !tapping() && g.depth > 0 && (std::abs(g.depth - deep->depth) > 1e-3 || g.through != deep->through);
                const bool higher = std::abs(surface - (g.plane == MillPlane::Around ? outside : top)->value()) > 1e-3;
                if (deeper) { *deep = {}; follows->setChecked(false); }
                (*look)();
                return deeper || higher ? Text::tr("One depth and one surface count for all the places, and the holes that were added have another. Look at the numbers, or make these holes in an operation of their own.") : QString();
            }
            plane->setCurrentIndex(static_cast<int>(g.plane));
            if (g.plane == MillPlane::Tilted) tilt->setValue(g.tilt);
            (g.plane == MillPlane::Around ? outside : top)->setValue(surface);
            *deep = {false, g.depth, g.through};
            if (tapping()) { // the depth is the one of the thread, and there is room for the tip of the tap under it
                deep->setting = true;
                if (const double most = std::floor((g.depth - tipLength(toolNow())) * 10) / 10; g.depth > 0) depth->setValue(g.through ? g.depth : most > 0 ? std::min(depth->value(), most) : depth->value());
                deep->setting = false;
            } else if (follows->isChecked()) fromHole();
            else if (g.depth > 0 && !cone) depth->setValue(g.depth);
            if (g.diameter > 0 && spiral) hole->setValue(g.diameter);
            (*look)();
            const double d = toolNow().largest();
            return g.diameter > 0 && !cone && !spiral && std::abs(d - g.diameter) > 0.01 ? Text::tr("The hole is ⌀%1 in the model, and the tool is ⌀%2.").arg(len(g.diameter), len(d)) : QString();
        }, aimNow});

    const FormPage rotation = rotationPage(op, machine, [=, read = places.read] { Operation n = op; n.side = static_cast<Side>(std::max(0, side->currentIndex())); read(n.mill); return n; });
    const SpeedPage data = speedPage(op, toolNow, machine, material, coolantRows, tapping, false, at.kept);
    const auto follow = data.follow, suggested = data.suggest;

    const auto tellTip = [=] { // how deep the other end of the point is
        const double point = tipLength(toolNow()), deepest = depth->value() + (to->currentIndex() == 1 ? 0 : point);
        tipAt->setText(to->currentIndex() == 1 ? Text::tr("The full diameter goes down to %1.").arg(lenUnit(std::max(0.0, deepest - point))) : Text::tr("The point goes %1 deeper, to %2.").arg(lenUnit(point), lenUnit(deepest)));
    };
    *look = [=] {
        const Tool t = toolNow();
        const auto k = static_cast<HoleWork>(work->currentIndex());
        const bool around = plane->currentIndex() == 1, spiral = k == HoleWork::Spiral, cone = !t.centre.empty() || (t.milling() && t.mill.form == MillForm::Chamfer), tip = tipLength(t) > 1e-6;
        f->setRowVisible(top, !around);
        f->setRowVisible(outside, around);
        static_cast<QLabel*>(f->labelForField(top))->setText(plane->currentIndex() == 2 ? Text::tr("Surface, along the tool") : Text::tr("Surface, Z"));
        if (machine.turns()) { const bool free = !aimNow().mill.ownAim; f->setRowVisible(plane, free); f->setRowVisible(tilt, free && plane->currentIndex() == 2); }
        for (QWidget* x : std::initializer_list<QWidget*>{hole, turn, climb}) f->setRowVisible(x, spiral);
        f->setRowVisible(peck, k == HoleWork::ChipBreak || k == HoleWork::Peck);
        f->setRowVisible(dwell, !spiral && k != HoleWork::Tap);
        starts.show(startsInHole(k) && !cone);
        f->setRowVisible(to, !spiral && !cone && tip);
        Milling there;
        places.read(there);
        const bool model = !cone && k != HoleWork::Tap && (there.holes.empty() || deep->depth > 0); // places that are typed or drawn have no depth
        f->setRowVisible(follows, model);
        f->setRowVisible(past, model && follows->isChecked());
        f->setRowVisible(mouth, !spiral && (cone || (tip && to->currentIndex() == 1 && t.kind == ToolKind::Drill)));
        f->setRowVisible(tipAt, !spiral && !cone && tip);
        tellTip();
        const QSignalBlocker quiet(mouth);
        mouth->setMaximum(t.largest());
        mouth->setValue(diameterAtDepth(t, depth->value()));
        places.look();
        follow();
    };
    QObject::connect(depth, &QDoubleSpinBox::valueChanged, w, [=] { if (!deep->setting) follows->setChecked(false); }); // it is typed
    QObject::connect(depth, &QDoubleSpinBox::valueChanged, w, *look);
    QObject::connect(follows, &QCheckBox::toggled, w, [=, look = look.get()] { fromHole(); (*look)(); });
    QObject::connect(past, &QDoubleSpinBox::valueChanged, w, fromHole);
    QObject::connect(mouth, &QDoubleSpinBox::valueChanged, w, [=](double v) { { const QSignalBlocker quiet(depth); depth->setValue(depthForDiameter(toolNow(), v)); } if (!cone(toolNow())) follows->setChecked(false); tellTip(); });
    QObject::connect(to, &QComboBox::activated, w, [=] { follows->setChecked(false); });
    for (auto* b : {work, to}) QObject::connect(b, &QComboBox::currentIndexChanged, w, *look);
    QObject::connect(plane, &QComboBox::activated, w, [=](int i) { if (i == 1 && outside->value() <= 0) outside->setValue(2 * at.stockRadius(static_cast<Side>(side->currentIndex()))); });
    QObject::connect(plane, &QComboBox::currentIndexChanged, w, *look);
    const auto locked = [=, look = look.get()] {
        const auto [now, lean] = places.relock();
        tilt->setValue(lean);
        plane->setCurrentIndex(static_cast<int>(now));
        if (now == MillPlane::Around && outside->value() <= 0) outside->setValue(2 * at.stockRadius(static_cast<Side>(side->currentIndex())));
        (*look)();
    };
    QObject::connect(aim.plane, &QComboBox::currentIndexChanged, w, locked);
    for (auto* b : {aim.tilt, aim.angle}) QObject::connect(b, &QDoubleSpinBox::valueChanged, w, locked);
    QObject::connect(tool, &QComboBox::activated, w, [=, last = tool->currentIndex()](int i) mutable {
        if (std::exchange(last, i) == i) return;
        Operation n = op;
        n.mill.work = static_cast<HoleWork>(work->currentIndex());
        n.mill.holeDiameter = hole->value();
        n.depth = depth->value();
        n.mill.toTip = to->currentIndex() == 1;
        fitMillTool(n, toolNow(), machine, material);
        work->setCurrentIndex(static_cast<int>(n.mill.work));
        hole->setValue(n.mill.holeDiameter);
        to->setCurrentIndex(n.mill.toTip);
        deep->setting = true;
        depth->setValue(n.depth);
        deep->setting = false;
        suggested();
        fromHole();
        (*look)();
    });
    QObject::connect(work, &QComboBox::currentIndexChanged, w, fromHole);
    if (auto* list = places.widget->findChild<QTableWidget*>("holes")) QObject::connect(list, &QTableWidget::cellChanged, w, *look, Qt::QueuedConnection);
    (*look)();

    auto* first = new QWidget;
    auto* both = new QHBoxLayout(first);
    both->setContentsMargins(0, 0, 0, 0);
    both->addWidget(page);
    both->addWidget(places.widget, 1);
    tabs->addTab(first, Text::tr("Holes"));
    tabs->addTab(rotation.widget, Text::tr("Rotation"));
    tabs->addTab(data.widget, Text::tr("Speed and coolant"));

    const auto read = [=] {
        Operation n = op;
        n.toolId = tool->currentData().toInt();
        n.side = static_cast<Side>(std::max(0, side->currentIndex()));
        n.comment = comment->text().toStdString();
        n.css = false;
        n.depth = depth->value(); n.depthOfCut = turn->value(); n.peck = peck->value(); n.clearance = clear->value();
        starts.read(n);
        rotation.read(n);
        data.read(n);
        Milling& o = n.mill;
        aim.read(n);
        o.plane = o.ownAim ? o.aimPlane : static_cast<MillPlane>(plane->currentIndex());
        o.tilt = o.ownAim ? o.aimTilt : tilt->value();
        o.top = o.plane == MillPlane::Around ? outside->value() / 2 : top->value();
        o.work = static_cast<HoleWork>(work->currentIndex());
        o.depthOfHole = follows->isChecked(); o.pastHole = past->value();
        o.holeDiameter = hole->value(); o.dwell = dwell->value(); o.climb = climb->currentIndex() == 0;
        places.read(o);
        const Tool t = toolNow();
        o.toTip = !t.centre.empty() || (t.milling() && t.mill.form == MillForm::Chamfer) || to->currentIndex() == 1;
        return n;
    };
    explainNumbers(w, op.process);
    Sheet<Operation> sheet{w, [read, op, untouched = read()] { const Operation n = read(); return n == untouched && n.toolId == op.toolId ? op : n; }};
    sheet.again = data.follow; // the tool can change while this is open
    return sheet;
}
