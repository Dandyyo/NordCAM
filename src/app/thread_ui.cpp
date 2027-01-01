// The dialog for threads that are milled: the thread, how it is cut, the places, the C axis and the cutting data.
#include "core/milling.hpp"
#include "dialogs.hpp"
#include "icons.hpp"
#include "mill_form.hpp"
#include "units.hpp"
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTabWidget>
#include <QVBoxLayout>
#include <algorithm>

using namespace nc;

namespace {
struct Text { Q_DECLARE_TR_FUNCTIONS(Dialogs) };
QDoubleSpinBox* number(double v, double lo, double hi, const QString& unit = QStringLiteral(" mm"), int decimals = 3) { return millNumber(v, lo, hi, unit, decimals); }
bool formOf(const ThreadSize& z, ThreadForm f) { return z.form == f || (f == ThreadForm::MetricJ && z.form == ThreadForm::Metric); }
} // namespace

QString milledThreadName(const Operation& o) {
    for (const ThreadSize& z : threadSizes()) if (formOf(z, o.threadForm) && std::abs(z.pitch - o.pitch) < 0.002 && std::abs(threadDiameterOf(z, !o.mill.threadOutside) - o.threadDiameter) < 0.002)
        return QString::fromStdString(z.name) + (o.mill.threadLeft ? " " + Text::tr("left-hand") : QString());
    return "⌀" + lenUnit(o.threadDiameter) + " × " + lenUnit(o.pitch) + (o.mill.threadLeft ? " " + Text::tr("left-hand") : QString());
}
int threadCuts(double pitch) { return pitch <= 1 ? 1 : pitch <= 2 ? 2 : 3; }
void fitMillThread(Operation& o, const Tool& t) {
    if (!t.threadMill()) return;
    Milling& m = o.mill;
    m.threadOutside = t.mill.outside;
    m.threadUp = m.threadOutside == m.threadLeft; // climb milling
    o.threadForm = t.threadForm;
    if (o.pitch < t.pitchMin - 0.001 || o.pitch > t.pitchMax + 0.001) o.pitch = t.pitchMax;
    // The smallest standard thread the cutter has room in, when the one that is there does not fit.
    const auto fits = [&](double d) { return m.threadOutside ? d > 0 : t.diameter <= 0.95 * d; };
    const auto known = [&] { return std::ranges::any_of(threadSizes(), [&](const ThreadSize& z) { return formOf(z, o.threadForm) && std::abs(z.pitch - o.pitch) < 0.002 && std::abs(threadDiameterOf(z, !m.threadOutside) - o.threadDiameter) < 0.002; }); };
    if (!fits(o.threadDiameter) || !known()) {
        const ThreadSize* best = nullptr;
        for (const ThreadSize& z : threadSizes()) if (formOf(z, o.threadForm) && z.pitch <= t.pitchMax + 0.001 && z.pitch >= t.pitchMin - 0.001 && fits(threadDiameterOf(z, !m.threadOutside)))
            if (!best || std::abs(z.pitch - o.pitch) < std::abs(best->pitch - o.pitch) - 1e-6 || (std::abs(z.pitch - o.pitch) < std::abs(best->pitch - o.pitch) + 1e-6 && z.major < best->major)) best = &z;
        if (best) { o.pitch = best->pitch; o.threadDiameter = threadDiameterOf(*best, !m.threadOutside); }
        else if (!fits(o.threadDiameter)) o.threadDiameter = std::ceil(1.4 * t.diameter);
    }
    o.threadDepth = std::round(millThreadDepth(o.threadForm, o.pitch, !m.threadOutside, t) * 1000) / 1000;
    m.sideCuts = threadCuts(o.pitch);
}

Sheet<Operation> threadMillEditor(const Operation& op, const std::vector<Tool>& tools, const Machine& machine, int material, const MillAt& at, const CoolantRows& coolantRows) {
    auto* w = new QWidget;
    auto* outer = new QVBoxLayout(w);
    outer->setContentsMargins(0, 0, 0, 0);
    auto* tabs = named(new QTabWidget, "millTabs");
    outer->addWidget(tabs);
    const Milling& m = op.mill;
    const auto tick = [](const QString& text, bool on, const char* name) { auto* b = named(new QCheckBox(text), name); b->setChecked(on); return b; };
    const auto choice = [](const QStringList& items, int now, const char* name) { auto* b = named(new QComboBox, name); b->addItems(items); b->setCurrentIndex(now); return b; };
    const auto whole = [](int v, int lo, int hi, const char* name) { auto* b = named(new WholeBox, name); b->setRange(lo, hi); b->setValue(v); return b; };

    // The thread
    auto* first = new QWidget;
    auto* both = new QHBoxLayout(first);
    auto* f = new QFormLayout;
    both->addLayout(f);
    const HeadRows head = headRows(w, f, op, tools, machine, at);
    auto* plane = choice({machine.turns() ? Text::tr("In the front (B0)") : Text::tr("From above"), Text::tr("From the side (B90)"), Text::tr("Tilted")}, static_cast<int>(m.plane), "plane");
    auto* tilt = named(takes(number(m.tilt, 0.001, 89.999, QStringLiteral("°")), Takes::Angle), "tilt");
    tilt->setToolTip(Text::tr("How far the head leans from the front towards the side. On the second spindle the program has 180° minus this."));
    auto* kind = choice({Text::tr("Inside, in a hole"), Text::tr("Outside, around a boss")}, m.threadOutside, "threadSide");
    auto* hand = choice({Text::tr("Right-hand"), Text::tr("Left-hand")}, m.threadLeft, "threadHand");
    auto *form = named(new QComboBox, "form"), *standard = named(new QComboBox, "standard");
    for (int i = 0; i < kThreadForms; ++i) form->addItem(threadIcon(static_cast<ThreadForm>(i)), coreText(threadShape(static_cast<ThreadForm>(i)).name));
    form->setIconSize({44, 26});
    form->setCurrentIndex(static_cast<int>(op.threadForm));
    standard->setMaxVisibleItems(24);
    auto *major = named(takes(number(op.threadDiameter, 0.1, 5000), Takes::Diameter), "threadDiameter"), *pitch = named(number(op.pitch, 0.05, 100, QStringLiteral(" mm"), 4), "pitch"), *tpi = named(number(25.4 / op.pitch, 0.25, 600, Text::tr(" per inch")), "tpi"), *deep = named(number(op.threadDepth, 0.001, 50), "threadDepth");
    auto* starts = whole(op.threadStarts, 1, 12, "threadStarts");
    if (machine.turns()) { f->addRow(Text::tr("The tool comes"), plane); f->addRow(Text::tr("Tilt from the front (B)"), tilt); } else for (QWidget* b : std::initializer_list<QWidget*>{plane, tilt}) { b->setParent(w); b->hide(); }
    f->addRow(Text::tr("The thread is"), kind);
    f->addRow(Text::tr("Hand"), hand);
    f->addRow(Text::tr("Thread form"), form);
    f->addRow(Text::tr("Standard thread"), standard);
    f->addRow(Text::tr("Diameter (outside: major, inside: hole)"), major);
    f->addRow(Text::tr("Pitch"), pitch);
    f->addRow(Text::tr("Threads per inch"), tpi);
    f->addRow(Text::tr("Number of starts"), starts);

    // How it is cut
    auto* column = new QVBoxLayout;
    both->addLayout(column, 1);
    auto* box = new QGroupBox(Text::tr("Cuts"));
    auto* c = new QFormLayout(box);
    column->addWidget(box);
    auto *top = named(takes(number(m.top, -5000, 5000), Takes::Z), "top"), *outside = named(takes(number(2 * m.top, 0, 5000), Takes::Diameter), "topDiameter"), *depth = named(takes(number(op.depth, 0.01, 5000), Takes::Length), "holeDepth"), *clear = named(number(op.clearance, 0.1, 500), "clearance");
    auto* to = choice({Text::tr("To the last full thread"), Text::tr("To the tip of the tool")}, m.toTip, "depthTo");
    auto* up = choice({Text::tr("From the bottom and up"), Text::tr("From the surface and down")}, m.threadUp ? 0 : 1, "threadUp");
    auto* best = new QPushButton(Text::tr("Calculate"));
    best->setToolTip(Text::tr("The depth where the flanks of this cutter end up in the right place"));
    auto* cuts = whole(m.sideCuts, 1, 50, "sideCuts");
    auto* share = choice({Text::tr("The same chip in each"), Text::tr("The same depth in each")}, m.evenChip ? 0 : 1, "evenChip");
    auto* null = whole(m.nullCuts, 0, 20, "nullCuts");
    null->setToolTip(Text::tr("The finished measure again, without a new infeed. With several heights each of them gets its own."));
    auto* comp = tick(Text::tr("Radius compensation (G41 or G42)"), m.compensation, "compensation");
    auto* slower = tick(Text::tr("Slower feed for the centre of the tool in a hole"), m.innerFeed, "innerFeed");
    slower->setToolTip(Text::tr("The feed is for the edge, which goes faster than the centre in a hole."));
    c->addRow(Text::tr("Surface, Z"), top);
    c->addRow(Text::tr("Surface, diameter"), outside);
    c->addRow(Text::tr("Length of the thread"), depth);
    c->addRow(Text::tr("The length is"), to);
    c->addRow(Text::tr("Way of the tool"), up);
    auto* line = new QHBoxLayout;
    line->addWidget(best);
    line->addWidget(deep, 1);
    c->addRow(Text::tr("Thread depth (radius)"), line);
    c->addRow(Text::tr("Number of cuts"), cuts);
    c->addRow(Text::tr("The cuts take"), share);
    c->addRow(Text::tr("Null cuts"), null);
    c->addRow(Text::tr("Clearance"), clear);
    c->addRow(comp);
    c->addRow(slower);
    auto* says = named(new QLabel, "millSays");
    says->setWordWrap(true);
    says->setMinimumWidth(320);
    column->addWidget(says);
    column->addStretch(1);

    const auto formNow = [=] { return static_cast<ThreadForm>(form->currentIndex()); };
    const auto inside = [=] { return kind->currentIndex() == 0; };
    const auto fill = [=] { // the standard threads of this form
        const QSignalBlocker quiet(standard);
        standard->clear();
        standard->addItem(Text::tr("Own measures"), -1);
        const auto& all = threadSizes();
        for (int i = 0; i < static_cast<int>(all.size()); ++i) {
            const ThreadSize& z = all[static_cast<std::size_t>(i)];
            if (!formOf(z, formNow())) continue;
            standard->addItem(QString::fromStdString(z.name), i);
            if (std::abs(z.pitch - pitch->value()) < 0.002 && std::abs(threadDiameterOf(z, inside()) - major->value()) < 0.002) standard->setCurrentIndex(standard->count() - 1);
        }
    };
    const auto calculate = [=] { deep->setValue(std::round(millThreadDepth(formNow(), pitch->value(), inside(), head.toolNow()) * 1000) / 1000); };

    const auto aimNow = [=] { Operation n = op; head.read(n); return n; };
    const PlacesPage places = placesPage(op, machine, at, {
        [=] { Operation n = op; head.read(n); return n.side; }, [=] { return static_cast<MillPlane>(plane->currentIndex()); }, [=] { return tilt->value(); },
        [=](const HoleGroup& g) { return std::abs(g.diameter - major->value()); },
        [=](const HoleGroup& g, bool added) {
            Operation n = op;
            head.read(n);
            const double surface = g.plane == MillPlane::Around ? g.top > 0 ? 2 * g.top : 2 * at.stockRadius(n.side) : g.top;
            auto* const height = g.plane == MillPlane::Around ? outside : top;
            if (added) return std::abs(surface - height->value()) > 1e-3 || (g.depth > 0 && g.depth < depth->value() - 1e-3) ? Text::tr("One depth and one surface count for all the places, and the holes that were added have another. Look at the numbers, or make these holes in an operation of their own.") : QString();
            plane->setCurrentIndex(static_cast<int>(g.plane));
            if (g.plane == MillPlane::Tilted) tilt->setValue(g.tilt);
            height->setValue(surface);
            if (g.depth > 0) depth->setValue(g.depth);
            if (g.diameter <= 0) return QString();
            // The standard thread that goes with this hole or boss, or the measure as it is.
            const Tool t = head.toolNow();
            const ThreadSize* fit = nullptr;
            double off = 0;
            for (const ThreadSize& z : threadSizes()) if (formOf(z, formNow()) && z.pitch >= t.pitchMin - 0.001 && z.pitch <= t.pitchMax + 0.001) {
                const double now = std::min(std::abs(threadDiameterOf(z, inside()) - g.diameter), std::abs(z.major - g.diameter)); // models have either of them
                if (now < 0.15 * z.pitch && (!fit || now < off)) { fit = &z; off = now; }
            }
            if (fit) pitch->setValue(fit->pitch);
            major->setValue(fit ? threadDiameterOf(*fit, inside()) : g.diameter);
            return QString();
        }, aimNow});
    const FormPage rotation = rotationPage(op, machine, [=] { Operation n = aimNow(); places.read(n.mill); return n; });
    const SpeedPage data = speedPage(op, head.toolNow, machine, material, coolantRows, [] { return false; }, false, at.kept);

    const auto read = [=] {
        Operation n = op;
        head.read(n);
        rotation.read(n);
        data.read(n);
        n.threadForm = formNow(); n.threadDiameter = major->value(); n.pitch = pitch->value(); n.threadDepth = deep->value(); n.threadStarts = starts->value();
        n.depth = depth->value(); n.clearance = clear->value();
        Milling& o = n.mill;
        o.plane = o.ownAim ? o.aimPlane : static_cast<MillPlane>(plane->currentIndex());
        o.tilt = o.ownAim ? o.aimTilt : tilt->value();
        o.top = o.plane == MillPlane::Around ? outside->value() / 2 : top->value();
        o.threadOutside = !inside(); o.threadLeft = hand->currentIndex() == 1; o.threadUp = up->currentIndex() == 0; o.evenChip = share->currentIndex() == 0;
        o.toTip = to->currentIndex() == 1; o.sideCuts = cuts->value(); o.nullCuts = null->value(); o.compensation = comp->isChecked(); o.innerFeed = slower->isChecked();
        places.read(o);
        return n;
    };
    const auto look = [=] {
        const Operation n = read();
        const Tool t = head.toolNow();
        const bool around = n.mill.plane == MillPlane::Around;
        c->setRowVisible(top, !around);
        c->setRowVisible(outside, around);
        static_cast<QLabel*>(c->labelForField(top))->setText(n.mill.plane == MillPlane::Tilted ? Text::tr("Surface, along the tool") : Text::tr("Surface, Z"));
        if (machine.turns()) { f->setRowVisible(plane, !n.mill.ownAim); f->setRowVisible(tilt, !n.mill.ownAim && n.mill.plane == MillPlane::Tilted); }
        share->setEnabled(n.mill.sideCuts > 1);
        slower->setEnabled(inside());
        places.look();
        QStringList l{milledThreadName(n) + "."};
        l << (inside() ? Text::tr("The teeth reach out to ⌀%1.") : Text::tr("The teeth reach in to ⌀%1.")).arg(lenUnit(n.threadDiameter + (inside() ? 2 : -2) * n.threadDepth));
        l << (threadClimbs(n.mill, t) ? Text::tr("This is climb milling.") : Text::tr("This is conventional milling."));
        l << Text::tr("The cutter is %1 % of the diameter, and makes each flank %2 wider than its tooth.").arg(num(100 * t.diameter / (n.threadDiameter + (inside() ? 2 * n.threadDepth : 0)), 0), lenUnit(threadFlankError(n, t)));
        says->setText(l.join(" "));
    };
    QObject::connect(best, &QPushButton::clicked, w, calculate);
    QObject::connect(form, &QComboBox::activated, w, [=] { fill(); calculate(); });
    const auto sideNow = std::make_shared<int>(kind->currentIndex()); // another tool changes it too
    QObject::connect(kind, &QComboBox::activated, w, [=](int i) { // the same thread, on the other side of the material
        if (std::exchange(*sideNow, i) == i) return;
        if (const int k = standard->currentData().toInt(); k >= 0) major->setValue(threadDiameterOf(threadSizes()[static_cast<std::size_t>(k)], i == 0));
        Operation n = read();
        up->setCurrentIndex(n.mill.threadOutside == n.mill.threadLeft ? 0 : 1);
        fill();
        calculate();
    });
    QObject::connect(hand, &QComboBox::activated, w, [=, last = hand->currentIndex()](int i) mutable { if (std::exchange(last, i) != i) up->setCurrentIndex(1 - up->currentIndex()); }); // climb milling stays that
    QObject::connect(standard, &QComboBox::activated, w, [=](int i) {
        const int k = standard->itemData(i).toInt();
        if (k < 0) return;
        const ThreadSize& z = threadSizes()[static_cast<std::size_t>(k)];
        major->setValue(threadDiameterOf(z, inside()));
        pitch->setValue(z.pitch);
        calculate();
    });
    QObject::connect(pitch, &QDoubleSpinBox::valueChanged, w, [=](double p) { { const QSignalBlocker quiet(tpi); tpi->setValue(25.4 / p); } fill(); calculate(); });
    QObject::connect(tpi, &QDoubleSpinBox::valueChanged, w, [=](double n) { pitch->setValue(25.4 / n); });
    QObject::connect(major, &QDoubleSpinBox::valueChanged, w, fill);
    QObject::connect(plane, &QComboBox::activated, w, [=](int i) { Operation n = op; head.read(n); if (i == 1 && outside->value() <= 0) outside->setValue(2 * at.stockRadius(n.side)); });
    QObject::connect(head.tool, &QComboBox::activated, w, [=, last = head.tool->currentIndex()](int i) mutable {
        if (std::exchange(last, i) == i) return;
        Operation n = read();
        fitMillThread(n, head.toolNow());
        kind->setCurrentIndex(*sideNow = n.mill.threadOutside);
        up->setCurrentIndex(n.mill.threadUp ? 0 : 1);
        form->setCurrentIndex(static_cast<int>(n.threadForm));
        pitch->setValue(n.pitch);
        major->setValue(n.threadDiameter);
        deep->setValue(n.threadDepth);
        cuts->setValue(n.mill.sideCuts);
        data.suggest();
        fill();
        look();
    });
    for (auto* b : {major, pitch, deep, depth, top, outside}) QObject::connect(b, &QDoubleSpinBox::valueChanged, w, look);
    for (auto* b : {plane, kind, hand, form, up, share, to}) QObject::connect(b, &QComboBox::currentIndexChanged, w, look);
    const auto locked = [=] {
        const auto [now, lean] = places.relock();
        tilt->setValue(lean);
        plane->setCurrentIndex(static_cast<int>(now));
        if (now == MillPlane::Around && outside->value() <= 0) outside->setValue(2 * at.stockRadius(aimNow().side));
        look();
    };
    QObject::connect(head.aim.plane, &QComboBox::currentIndexChanged, w, locked);
    for (auto* b : {head.aim.tilt, head.aim.angle}) QObject::connect(b, &QDoubleSpinBox::valueChanged, w, locked);
    for (auto* b : {cuts, null, starts}) QObject::connect(b, &QSpinBox::valueChanged, w, look);
    fill();
    look();

    tabs->addTab(first, Text::tr("Thread"));
    tabs->addTab(places.widget, Text::tr("Places"));
    tabs->addTab(rotation.widget, Text::tr("Rotation"));
    tabs->addTab(data.widget, Text::tr("Speed and coolant"));
    explainNumbers(w, op.process);
    Sheet<Operation> sheet{w, [read, op, untouched = read()] { const Operation n = read(); return n == untouched && n.toolId == op.toolId ? op : n; }};
    sheet.again = data.follow; // the tool can change while this is open
    return sheet;
}
