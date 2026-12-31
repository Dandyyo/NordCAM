// The dialog for holes that are made with the milling spindle: the work, the places, the C axis and the cutting data.
#include "cad/holes.hpp"
#include "core/milling.hpp"
#include "dialogs.hpp"
#include "icons.hpp"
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
QDoubleSpinBox* number(double v, double lo, double hi, const QString& unit = QStringLiteral(" mm"), int decimals = 3) {
    auto* b = unitBox(unit, decimals);
    b->setRange(lo, hi);
    b->setValue(v);
    b->setButtonSymbols(QAbstractSpinBox::NoButtons);
    b->setKeyboardTracking(false);
    return b;
}
template <class W> W* named(W* w, const char* name) { w->setObjectName(name); return w; }

// The part seen from the front, with the places the C axis goes to.
class AnglePicture : public QWidget {
public:
    std::vector<double> angles;
    AnglePicture() { setMinimumSize(210, 210); }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const double r = std::min(width(), height()) / 2.0 - 26;
        const QPointF c(width() / 2.0, height() / 2.0);
        p.setPen(QPen(theme().dim, 1.5));
        p.setBrush(QColor("#8fb4d6"));
        p.drawEllipse(c, r, r);
        p.setPen(QPen(theme().dim, 1, Qt::DashLine));
        p.drawLine(c, c + QPointF(0, -r - 6));
        for (std::size_t i = 0; i < angles.size(); ++i) { // X is up, as in the lathe plane, and C is counted against the clock
            const double a = radians(angles[i]);
            const QPointF d(-std::sin(a), -std::cos(a));
            p.setPen(Qt::NoPen);
            p.setBrush(i == 0 ? theme().accent : QColor("#2c3a48"));
            p.drawEllipse(c + d * r * 0.78, 6, 6);
            if (angles.size() > 16) continue;
            p.setPen(theme().text);
            p.drawText(QRectF(c + d * (r + 14) - QPointF(24, 9), QSizeF(48, 18)), Qt::AlignCenter, num(angles[i], 1) + kDeg);
        }
    }
};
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
std::vector<double> millAngles(const Milling& m) {
    std::vector<double> out;
    for (int i = 0; i < m.count; ++i) { const double a = std::remainder(m.angle + i * m.stepAngle(), 360.0); out.push_back(a < -1e-9 ? a + 360 : a); }
    return out;
}
void suggestMillOperation(Operation& o, const Tool& tool, const Machine& machine, int material) {
    Tool t = tool;
    if (t.milling()) {
        if (t.mill.speed <= 0) suggestMilling(t, material);
        o.rpm = std::max(1.0, t.millRpm(machine.millRpm));
        o.mill.feed = std::max(1.0, std::round(t.millFeed(machine.millRpm)));
        return;
    }
    const double d = t.centre.empty() ? t.diameter : t.centreMouth(t.centreDepth(1e9) / 2), n = materials()[static_cast<std::size_t>(std::clamp(material, 0, 9))].drill * 1000 / (std::numbers::pi * std::max(0.5, d));
    o.rpm = std::max(1.0, std::round(machine.millRpm > 0 ? std::min(n, machine.millRpm) : std::min(n, 12000.0)));
    o.mill.feed = std::max(1.0, std::round(o.rpm * std::clamp(0.015 * t.diameter, 0.01, 0.3)));
}
void fitMillTool(Operation& o, const Tool& t, const Machine& machine, int material) {
    const bool tap = t.milling() && t.mill.form == MillForm::Tap, finish = t.milling() && (t.mill.form == MillForm::Reamer || t.mill.form == MillForm::BoringHead);
    if (tap) o.mill.work = HoleWork::Tap;
    else if (finish) o.mill.work = HoleWork::Ream;
    else if (o.mill.work == HoleWork::Tap || o.mill.work == HoleWork::Ream) o.mill.work = HoleWork::Drill;
    if (!t.milling() && o.mill.work == HoleWork::Spiral) o.mill.work = HoleWork::Drill;
    if (!t.centre.empty()) { o.depth = std::round(t.centreDepth(1e9) / 2 * 100) / 100; o.mill.toTip = true; }
    if (t.milling() && t.mill.form == MillForm::Chamfer) { o.depth = std::round(depthForDiameter(t, t.diameter * 0.6) * 100) / 100; o.mill.toTip = true; }
    if (o.mill.holeDiameter <= t.largest()) o.mill.holeDiameter = std::ceil(t.largest() * 1.5);
    suggestMillOperation(o, t, machine, material);
}

// ---- Places from the workspace ---------------------------------------------------------------
std::expected<std::vector<HoleGroup>, QString> holesFrom(const State& s, const std::vector<int>& geometry, const std::vector<TopoDS_Shape>& shapes, const std::vector<Uid>& bodies, Side side) {
    std::vector<HoleGroup> out;
    const gp_Trsf toSpindle = s.spindleFrame(side == Side::Sub).Inverted();
    bool slanted = false;
    const auto round = [](double v) { return std::abs(v) < 5e-5 ? 0.0 : std::round(v * 1e4) / 1e4; };
    const auto add = [&](gp_Pnt at, gp_Dir way, double diameter, double depth, bool free) {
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
        } else { slanted = true; return; }
        g.diameter = round(diameter); g.top = round(top); g.depth = round(depth);
        for (HoleGroup& e : out) if (e.plane == g.plane && std::abs(e.diameter - g.diameter) < 1e-3 && std::abs(e.top - g.top) < 1e-3 && std::abs(e.depth - g.depth) < 1e-3) {
            if (std::ranges::none_of(e.holes, [&](const Hole& o) { return std::abs(o.x - h.x) + std::abs(o.y - h.y) + std::abs(o.angle - h.angle) < 1e-3; })) e.holes.push_back(h);
            return;
        }
        g.holes = {h};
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
        for (const cad::RoundHole& h : cad::roundHoles(b.shape, own)) add(h.mouth, h.out, h.diameter, h.depth, false);
        for (const TopoDS_Shape& p : own) if (p.ShapeType() == TopAbs_VERTEX) add(BRep_Tool::Pnt(TopoDS::Vertex(p)), s.plane().normal(), 0, 0, true);
    }
    if (out.empty()) return std::unexpected(slanted ? Text::tr("These holes are slanted. Only holes along the spindle or straight in from the side can be made here.") : Text::tr("Select points, circles or holes in the model first."));
    std::ranges::stable_sort(out, std::greater{}, [](const HoleGroup& g) { return g.holes.size(); });
    // The shortest way from hole to hole is roughly the one around.
    for (HoleGroup& g : out) if (g.holes.size() > 2) {
        std::vector<Hole> way{g.holes.front()};
        g.holes.erase(g.holes.begin());
        while (!g.holes.empty()) {
            const Hole at = way.back();
            const auto next = std::ranges::min_element(g.holes, {}, [&](const Hole& h) { return 1000 * std::abs(std::remainder(h.angle - at.angle, 360.0)) + std::hypot(h.x - at.x, h.y - at.y); });
            way.push_back(*next);
            g.holes.erase(next);
        }
        g.holes = std::move(way);
    }
    return out;
}
QString holeGroupName(const HoleGroup& g) {
    QString t = QStringLiteral("%1 × ").arg(g.holes.size()) + (g.diameter > 0 ? "⌀" + len(g.diameter) : Text::tr("point"));
    if (g.depth > 0) t += ", " + Text::tr("depth %1").arg(len(g.depth));
    return t + ", " + (g.plane == MillPlane::Around ? Text::tr("from the side") : Text::tr("in the front"));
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
    const auto toolNow = [tools, tool] { return tools[static_cast<std::size_t>(std::clamp(tool->currentData().toInt(), 0, static_cast<int>(tools.size()) - 1))]; };
    auto* side = named(new QComboBox, "side");
    side->addItems({Text::tr("Main spindle"), Text::tr("Second spindle")});
    side->setCurrentIndex(static_cast<int>(op.side));
    if (machine.spindles < 2 && op.side == Side::Main) side->removeItem(1);
    auto* plane = named(new QComboBox, "plane");
    plane->addItems({machine.turns() ? Text::tr("In the front (B0)") : Text::tr("From above"), Text::tr("From the side (B90)")});
    plane->setCurrentIndex(static_cast<int>(m.plane));
    auto* work = named(new QComboBox, "work");
    for (int i = 0; i < kHoleWorks; ++i) work->addItem(holeWorkName(static_cast<HoleWork>(i)));
    work->setCurrentIndex(static_cast<int>(m.work));
    auto* comment = new QLineEdit(QString::fromStdString(op.comment));
    f->addRow(Text::tr("Tool"), tool);
    if (machine.turns()) { f->addRow(Text::tr("Spindle"), side); f->addRow(Text::tr("Works"), plane); } else { side->setParent(w); side->hide(); plane->setParent(w); plane->hide(); }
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
    f->addRow(Text::tr("The depth is"), to);
    f->addRow(Text::tr("Diameter at the surface"), mouth);
    f->addRow(Text::tr("Down for each turn"), turn);
    f->addRow(Text::tr("Direction"), climb);
    f->addRow(Text::tr("Each peck"), peck);
    f->addRow(Text::tr("Wait at the bottom"), dwell);
    f->addRow(Text::tr("Clearance"), clear);

    // The places
    auto* places = new QWidget;
    auto* pl = new QVBoxLayout(places);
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
    // The last row is empty, to write a new place in.
    auto holes = std::make_shared<std::vector<Hole>>(m.holes);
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
    QObject::connect(list, &QTableWidget::cellChanged, w, [=](int r, int c) {
        const QString text = list->item(r, c)->text().trimmed().replace(',', '.');
        bool ok = false;
        const double v = text.toDouble(&ok);
        const auto k = static_cast<std::size_t>(r);
        if (text.isEmpty() && k < holes->size() && c == 0) holes->erase(holes->begin() + r); // no X: no hole
        else if (ok) {
            if (k >= holes->size()) holes->push_back({});
            Hole& h = (*holes)[std::min(k, holes->size() - 1)];
            (c == 0 ? h.x : c == 1 ? h.y : h.angle) = c == 2 ? v : typedLength(v);
        }
        QMetaObject::invokeMethod(list, fill, Qt::QueuedConnection);
    });

    // The C axis
    auto* turning = new QWidget;
    auto* tl = new QHBoxLayout(turning);
    auto* tf = new QFormLayout;
    tl->addLayout(tf);
    auto* picture = new AnglePicture;
    tl->addWidget(picture, 1);
    auto* start = named(takes(number(m.angle, -360, 360, kDeg, 4), Takes::Angle), "startAngle");
    auto* count = named(new QSpinBox, "count");
    count->setRange(1, 360);
    count->setValue(m.count);
    auto* even = named(new QCheckBox(Text::tr("Evenly over a full turn")), "even");
    even->setChecked(m.even);
    auto* step = named(number(m.stepAngle(), -360, 360, kDeg, 4), "stepAngle");
    auto *cx = number(m.centreX, -5000, 5000), *cy = number(m.centreY, -5000, 5000);
    auto* angles = new QLabel;
    angles->setWordWrap(true);
    angles->setMinimumWidth(230);
    tf->addRow(Text::tr("First place"), start);
    tf->addRow(Text::tr("Number of places in all"), count);
    tf->addRow(even);
    tf->addRow(Text::tr("Degrees between them"), step);
    tf->addRow(Text::tr("Turned around X"), cx);
    tf->addRow(Text::tr("Turned around Y"), cy);
    for (auto* b : {cx, cy}) tf->setRowVisible(b, !machine.turns());
    tf->addRow(angles);
    auto* note = new QLabel(machine.turns() ? Text::tr("Everything in this operation is done at every place, with the C axis locked. The angles are seen from the front, against the clock. Check the direction on the machine the first time.")
                                            : Text::tr("The machine has no C axis, so the places are written as turned coordinates."));
    note->setWordWrap(true);
    tf->addRow(note);
    const auto turned = [=] {
        Milling n;
        n.angle = start->value(); n.count = count->value(); n.even = even->isChecked(); n.step = step->value();
        step->setEnabled(!n.even);
        if (n.even) { const QSignalBlocker quiet(step); step->setValue(n.stepAngle()); }
        picture->angles = millAngles(n);
        QStringList l;
        for (const double a : picture->angles) l << num(a, 3) + kDeg;
        angles->setText(l.size() > 24 ? l.mid(0, 24).join("  ") + "  …" : l.join("  "));
        picture->update();
    };
    for (auto* b : {start, step}) QObject::connect(b, &QDoubleSpinBox::valueChanged, w, turned);
    QObject::connect(count, &QSpinBox::valueChanged, w, turned);
    QObject::connect(even, &QCheckBox::toggled, w, turned);
    turned();

    // Speed, feed and coolant
    auto* data = new QWidget;
    auto* dl = new QVBoxLayout(data);
    auto* g3 = new QFormLayout;
    dl->addLayout(g3);
    const double limit = machine.millRpm > 0 ? machine.millRpm : 60000;
    auto *vc = named(number(0, 0, 3000, " m/min", 1), "millSpeed"), *rpm = named(number(op.rpm, 1, limit, Text::tr(" rpm"), 0), "millRpm"), *each = named(number(0, 0, 20, Text::tr(" mm/tooth"), 4), "toothFeed"), *feed = named(number(m.feed, 0.1, 50000, Text::tr(" mm/min"), 1), "millFeed");
    auto* suggestion = named(new QPushButton(Text::tr("Suggest for %1").arg(materials()[static_cast<std::size_t>(std::clamp(material, 0, 9))].name)), "suggestMill");
    g3->addRow(Text::tr("Cutting speed"), vc);
    g3->addRow(Text::tr("Spindle speed"), rpm);
    g3->addRow(Text::tr("Feed for each tooth"), each);
    g3->addRow(Text::tr("Feed"), feed);
    g3->addRow(suggestion);
    if (machine.millRpm > 0) { auto* l = new QLabel(Text::tr("The milling spindle turns %1 rpm at most (MDD).").arg(num(machine.millRpm, 0))); l->setWordWrap(true); g3->addRow(l); }
    auto* cool = new QGroupBox(Text::tr("Coolant"));
    const auto coolants = coolantRows(new QFormLayout(cool));
    dl->addWidget(cool);
    dl->addStretch(1);
    // rpm and mm/min are what is kept; the others are worked out from them.
    const auto tapping = [=] { return work->currentIndex() == static_cast<int>(HoleWork::Tap); };
    const auto follow = [=] {
        const Tool t = toolNow();
        const QSignalBlocker a(vc), b(each), c(feed);
        vc->setValue(rpm->value() * std::numbers::pi * t.largest() / 1000);
        if (tapping()) feed->setValue(rpm->value() * t.pitchMax);
        each->setValue(feed->value() / std::max(1.0, rpm->value()) / (t.milling() ? std::max(1, t.mill.teeth) : 1));
        qobject_cast<QLabel*>(g3->labelForField(each))->setText(t.milling() ? Text::tr("Feed for each tooth") : Text::tr("Feed for each turn"));
        static_cast<LengthBox*>(each)->setPer((t.milling() ? Text::tr(" mm/tooth") : Text::tr(" mm/rev")).mid(3));
        g3->setRowVisible(each, !tapping());
        feed->setEnabled(!tapping());
    };
    QObject::connect(vc, &QDoubleSpinBox::valueChanged, w, [=](double v) { // the chip keeps its thickness
        const double keep = each->value(), d = std::max(0.01, toolNow().largest());
        { const QSignalBlocker q(rpm); rpm->setValue(std::round(v * 1000 / (std::numbers::pi * d))); }
        const Tool t = toolNow();
        { const QSignalBlocker q(feed); feed->setValue(keep * rpm->value() * (t.milling() ? std::max(1, t.mill.teeth) : 1)); }
        follow();
    });
    QObject::connect(rpm, &QDoubleSpinBox::valueChanged, w, [=](double n) {
        const Tool t = toolNow();
        { const QSignalBlocker q(feed); feed->setValue(each->value() * n * (t.milling() ? std::max(1, t.mill.teeth) : 1)); }
        follow();
    });
    QObject::connect(each, &QDoubleSpinBox::valueChanged, w, [=](double v) { const Tool t = toolNow(); feed->setValue(v * rpm->value() * (t.milling() ? std::max(1, t.mill.teeth) : 1)); });
    QObject::connect(feed, &QDoubleSpinBox::valueChanged, w, follow);
    const auto suggested = [=] {
        Operation n = op;
        suggestMillOperation(n, toolNow(), machine, material);
        { const QSignalBlocker a(rpm), b(feed); rpm->setValue(n.rpm); feed->setValue(n.mill.feed); }
        follow();
    };
    QObject::connect(suggestion, &QPushButton::clicked, w, suggested);

    const auto look = [=] {
        const Tool t = toolNow();
        const auto k = static_cast<HoleWork>(work->currentIndex());
        const bool around = plane->currentIndex() == 1, spiral = k == HoleWork::Spiral, cone = !t.centre.empty() || (t.milling() && t.mill.form == MillForm::Chamfer), tip = tipLength(t) > 1e-6;
        f->setRowVisible(top, !around);
        f->setRowVisible(outside, around);
        for (QWidget* x : std::initializer_list<QWidget*>{hole, turn, climb}) f->setRowVisible(x, spiral);
        f->setRowVisible(peck, k == HoleWork::ChipBreak || k == HoleWork::Peck);
        f->setRowVisible(dwell, !spiral && k != HoleWork::Tap);
        f->setRowVisible(to, !spiral && !cone && tip);
        f->setRowVisible(mouth, !spiral && (cone || (tip && to->currentIndex() == 1 && t.kind == ToolKind::Drill)));
        const QSignalBlocker quiet(mouth);
        mouth->setMaximum(t.largest());
        mouth->setValue(diameterAtDepth(t, depth->value()));
        list->setHorizontalHeaderLabels({around ? Text::tr("X (from Z0)") : "X", "Y", "C " + kDeg});
        hint->setText(around ? Text::tr("X goes from Z0 and into the part, Y is to the side of the centre line, and C is the angle of each hole. An empty X takes the row away.")
                             : Text::tr("X and Y are measured from the centre line. X points up in the lathe plane. An empty X takes the row away."));
        if (!machine.turns()) hint->setText(Text::tr("X and Y are measured from the zero point. An empty X takes the row away."));
        follow();
    };
    QObject::connect(depth, &QDoubleSpinBox::valueChanged, w, look);
    QObject::connect(mouth, &QDoubleSpinBox::valueChanged, w, [=](double v) { const QSignalBlocker quiet(depth); depth->setValue(depthForDiameter(toolNow(), v)); });
    for (auto* b : {work, to}) QObject::connect(b, &QComboBox::currentIndexChanged, w, look);
    QObject::connect(plane, &QComboBox::activated, w, [=](int i) { if (i == 1 && outside->value() <= 0) outside->setValue(2 * at.stockRadius(static_cast<Side>(side->currentIndex()))); });
    QObject::connect(plane, &QComboBox::currentIndexChanged, w, look);
    QObject::connect(tool, &QComboBox::activated, w, [=] {
        Operation n = op;
        n.mill.work = static_cast<HoleWork>(work->currentIndex());
        n.mill.holeDiameter = hole->value();
        n.depth = depth->value();
        n.mill.toTip = to->currentIndex() == 1;
        fitMillTool(n, toolNow(), machine, material);
        work->setCurrentIndex(static_cast<int>(n.mill.work));
        hole->setValue(n.mill.holeDiameter);
        to->setCurrentIndex(n.mill.toTip);
        depth->setValue(n.depth);
        suggested();
        look();
    });
    look();

    auto groups = std::make_shared<std::vector<HoleGroup>>();
    const auto use = [=](const HoleGroup& g, bool add) {
        const bool same = static_cast<int>(g.plane) == plane->currentIndex();
        if (!add || !same) holes->clear();
        for (const Hole& h : g.holes) if (std::ranges::find(*holes, h) == holes->end()) holes->push_back(h);
        plane->setCurrentIndex(static_cast<int>(g.plane));
        if (g.plane == MillPlane::Around) outside->setValue(g.top > 0 ? 2 * g.top : 2 * at.stockRadius(static_cast<Side>(side->currentIndex()))); else top->setValue(g.top);
        const Tool t = toolNow();
        const bool cone = !t.centre.empty() || (t.milling() && t.mill.form == MillForm::Chamfer);
        if (g.depth > 0 && !cone) depth->setValue(g.depth);
        if (g.diameter > 0 && work->currentIndex() == static_cast<int>(HoleWork::Spiral)) hole->setValue(g.diameter);
        fill();
        look();
        if (g.diameter > 0 && !cone && work->currentIndex() != static_cast<int>(HoleWork::Spiral) && std::abs(t.largest() - g.diameter) > 0.01)
            hint->setText(Text::tr("The hole is ⌀%1 in the model, and the tool is ⌀%2.").arg(len(g.diameter), len(t.largest())));
    };
    const auto pick = [=](bool add) {
        const auto r = at.pick(static_cast<Side>(side->currentIndex()));
        found->hide();
        if (!r) { hint->setText(r.error()); return; }
        *groups = *r;
        // With several kinds of holes, the one that the tool fits is the likely one.
        const Tool t = toolNow();
        std::size_t best = 0;
        for (std::size_t i = groups->size(); i-- > 0;) if (std::abs((*groups)[i].diameter - t.largest()) < 0.01) best = i;
        const QSignalBlocker quiet(found);
        found->clear();
        for (const HoleGroup& g : *groups) found->addItem(holeGroupName(g));
        found->setCurrentIndex(static_cast<int>(best));
        found->setVisible(groups->size() > 1);
        use((*groups)[best], add);
    };
    QObject::connect(fetch, &QPushButton::clicked, w, [=] { pick(false); });
    QObject::connect(more, &QPushButton::clicked, w, [=] { pick(true); });
    QObject::connect(found, &QComboBox::currentIndexChanged, w, [=](int i) { if (i >= 0 && static_cast<std::size_t>(i) < groups->size()) use((*groups)[static_cast<std::size_t>(i)], false); });

    auto* first = new QWidget;
    auto* both = new QHBoxLayout(first);
    both->setContentsMargins(0, 0, 0, 0);
    both->addWidget(page);
    both->addWidget(places, 1);
    tabs->addTab(first, Text::tr("Holes"));
    tabs->addTab(turning, Text::tr("Rotation"));
    tabs->addTab(data, Text::tr("Speed and coolant"));

    const auto read = [=] {
        Operation n = op;
        n.toolId = tool->currentData().toInt();
        n.side = static_cast<Side>(std::max(0, side->currentIndex()));
        n.comment = comment->text().toStdString();
        n.css = false;
        n.depth = depth->value(); n.depthOfCut = turn->value(); n.peck = peck->value(); n.clearance = clear->value(); n.rpm = rpm->value();
        n.coolants = coolants();
        Milling& o = n.mill;
        o.plane = static_cast<MillPlane>(plane->currentIndex());
        o.top = o.plane == MillPlane::Around ? outside->value() / 2 : top->value();
        o.work = static_cast<HoleWork>(work->currentIndex());
        o.holeDiameter = hole->value(); o.dwell = dwell->value(); o.climb = climb->currentIndex() == 0; o.feed = feed->value(); o.holes = *holes;
        const Tool t = toolNow();
        o.toTip = !t.centre.empty() || (t.milling() && t.mill.form == MillForm::Chamfer) || to->currentIndex() == 1;
        o.angle = start->value(); o.count = count->value(); o.even = even->isChecked(); if (!o.even) o.step = step->value();
        o.centreX = cx->value(); o.centreY = cy->value();
        return n;
    };
    return {w, [read, op, untouched = read()] { const Operation n = read(); return n == untouched && n.toolId == op.toolId ? op : n; }};
}
