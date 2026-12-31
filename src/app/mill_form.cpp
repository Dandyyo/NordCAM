// The parts that every dialog for milling has: the places around the C axis, and the speed, feed and coolant.
#include "mill_form.hpp"
#include "core/milling.hpp"
#include "icons.hpp"
#include "theme.hpp"
#include <QRegularExpression>
#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>
#include <QCoreApplication>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QVBoxLayout>

using namespace nc;

namespace {
struct Text { Q_DECLARE_TR_FUNCTIONS(Dialogs) };
const QString kDeg = QStringLiteral("°");
QDoubleSpinBox* number(double v, double lo, double hi, const QString& unit = QStringLiteral(" mm"), int decimals = 3) { return millNumber(v, lo, hi, unit, decimals); }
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

QDoubleSpinBox* millNumber(double v, double lo, double hi, const QString& unit, int decimals) {
    auto* b = unitBox(unit, decimals);
    b->setRange(lo, hi);
    b->setValue(v);
    b->setButtonSymbols(QAbstractSpinBox::NoButtons);
    b->setKeyboardTracking(false);
    return b;
}
std::vector<double> millAngles(const Milling& m) {
    std::vector<double> out;
    for (int i = 0; i < m.count; ++i) { const double a = std::remainder(m.angle + i * m.stepAngle(), 360.0); out.push_back(a < -1e-9 ? a + 360 : a); }
    return out;
}
Lead LeadRow::read() const { return {on->isChecked(), radius->value(), angle->value(), length->value()}; }
std::array<LeadRow, 2> leadRows(QBoxLayout* to, const Operation& op, const QString& entry, const QString& exit, const char* entryName, const char* exitName) {
    auto* t = new QGridLayout;
    to->addLayout(t);
    const QStringList heads{Text::tr("Radius"), Text::tr("Angle"), Text::tr("Line")};
    for (int i = 0; i < 3; ++i) t->addWidget(new QLabel(heads[i]), 0, i + 1);
    std::array<LeadRow, 2> out;
    for (const int i : {0, 1}) {
        const Lead& l = i ? op.exit : op.entry;
        const QByteArray name = i ? exitName : entryName;
        auto* on = named(new QCheckBox(i ? exit : entry), name);
        on->setChecked(l.on);
        LeadRow& r = out[static_cast<std::size_t>(i)];
        r = {on, named(takes(number(l.radius, 0, 500), Takes::Radius), name + "Radius"), named(number(l.angle, 0, 180, kDeg, 1), name + "Angle"), named(number(l.length, 0, 500), name + "Line")};
        t->addWidget(on, i + 1, 0);
        int c = 1;
        for (auto* b : {r.radius, r.angle, r.length}) { t->addWidget(b, i + 1, c++); b->setEnabled(l.on); QObject::connect(on, &QCheckBox::toggled, b, &QWidget::setEnabled); }
    }
    return out;
}
AimRows aimRows(QWidget* owner, QFormLayout* f, const Operation& op, const Machine& machine, const MillAt& at, QComboBox* side) {
    enum { Picked = -1, Side90 = -2, Leaning = -3 }; // else the number of a coordinate system
    const Milling& m = op.mill;
    auto* plane = named(new QComboBox, "aim");
    auto* tilt = named(takes(number(m.aimTilt, 0.001, 89.999, kDeg), Takes::Angle), "aimTilt");
    auto* angle = named(takes(number(m.aimAngle, -360, 360, kDeg, 4), Takes::Angle), "aimAngle");
    plane->setToolTip(Text::tr("Automatic: the tool comes straight at what is selected. Locked to a coordinate system, or to an angle of your own, it always comes from there, and faces that stand on the plane are milled with the side of the tool."));
    tilt->setToolTip(Text::tr("How far the head leans from the front towards the side. On the second spindle the program has 180° minus this."));
    auto known = std::make_shared<std::vector<NamedAim>>();
    const auto fill = [=, name = m.aimName, own = m.ownAim, kind = m.aimPlane](bool first) {
        const QString now = plane->currentText();
        const QSignalBlocker quiet(plane);
        plane->clear();
        plane->addItem(Text::tr("Automatic, from the selection"), Picked);
        *known = at.aims ? at.aims(static_cast<Side>(std::max(0, side->currentIndex()))) : std::vector<NamedAim>{};
        for (int i = 0; i < static_cast<int>(known->size()); ++i) {
            const NamedAim& a = (*known)[static_cast<std::size_t>(i)];
            const QString from = a.plane == MillPlane::Front ? Text::tr("the front (B0)") : a.plane == MillPlane::Around ? Text::tr("the side (B90), C%1°").arg(num(a.angle)) : QStringLiteral("B%1° C%2°").arg(num(a.tilt), num(a.angle));
            plane->addItem(QString::fromStdString(a.name) + QStringLiteral(": ") + from, i);
        }
        plane->addItem(Text::tr("Own angle on the side (B90)"), Side90);
        plane->addItem(Text::tr("Own angle, tilted"), Leaning);
        if (!first) { plane->setCurrentIndex(std::max(0, plane->findText(now))); return; }
        if (!own) return;
        auto is = std::ranges::find(*known, name, &NamedAim::name);
        if (is == known->end() && kind == MillPlane::Front) is = std::ranges::find(*known, kind, &NamedAim::plane); // there is only one front
        plane->setCurrentIndex(plane->findData(is != known->end() ? static_cast<int>(is - known->begin()) : kind == MillPlane::Tilted ? Leaning : Side90));
    };
    fill(true);
    if (machine.turns()) {
        f->addRow(Text::tr("Coordinate plane"), plane);
        f->addRow(Text::tr("Tilt from the front (B)"), tilt);
        f->addRow(Text::tr("Angle (C)"), angle);
    } else for (QWidget* b : std::initializer_list<QWidget*>{plane, tilt, angle}) { b->setParent(owner); b->hide(); }
    const auto show = [=, turns = machine.turns()] {
        if (!turns) return;
        const int k = plane->currentData().toInt();
        f->setRowVisible(tilt, k == Leaning);
        f->setRowVisible(angle, k == Leaning || k == Side90);
    };
    show();
    QObject::connect(side, &QComboBox::currentIndexChanged, plane, [=] { fill(false); show(); emit plane->currentIndexChanged(plane->currentIndex()); });
    QObject::connect(plane, &QComboBox::currentIndexChanged, plane, show);
    return {plane, tilt, angle, [=, turns = machine.turns()](Operation& n) {
        Milling& o = n.mill;
        const int k = plane->currentData().toInt();
        o.ownAim = turns && k != Picked;
        if (!o.ownAim) return;
        if (k >= 0) { const NamedAim& a = (*known)[static_cast<std::size_t>(k)]; o.aimPlane = a.plane; o.aimAngle = a.angle; o.aimTilt = a.tilt; o.aimName = a.name; return; }
        o.aimPlane = k == Leaning ? MillPlane::Tilted : MillPlane::Around;
        o.aimAngle = angle->value(); o.aimTilt = tilt->value(); o.aimName.clear();
    }};
}
QComboBox* borderChoice(const Milling& m) {
    auto* border = named(new QComboBox, "border");
    border->addItems({Text::tr("Inside the shape"), Text::tr("With the centre on the shape"), Text::tr("Past the shape by its radius")});
    border->setCurrentIndex(static_cast<int>(m.border));
    border->setToolTip(Text::tr("Select closed geometry, or edges on the model, together with the model or its faces. The tool then stays there, and a shape inside another is left out."));
    return border;
}
QCheckBox* leftChoice(const Milling& m) {
    auto* rest = named(new QCheckBox(Text::tr("Only where stock is left")), "onlyLeft");
    rest->setChecked(m.onlyLeft);
    rest->setToolTip(Text::tr("The stock is as it stands after the operations before this one, so corners and steps that a larger tool left are found."));
    return rest;
}
QDoubleSpinBox* aboveRow(QFormLayout* f, const Milling& m) {
    auto* above = named(number(m.above, 0, 1000), "startAbove");
    above->setToolTip(Text::tr("0 starts the first cut at the surface. Use more when the workpiece stands higher than the surface, or when the tool is to be on its way down before it meets the material. The depth is still from the surface."));
    f->addRow(Text::tr("Start above the surface"), above);
    return above;
}
std::vector<double> typedDepths(const QString& text) {
    std::vector<double> out;
    for (const QString& s : text.split(QRegularExpression(QStringLiteral("[;\\s]+")), Qt::SkipEmptyParts)) { bool ok = false; const double v = QString(s).replace(',', '.').toDouble(&ok); if (ok) out.push_back(typedLength(v)); }
    return out;
}
void suggestMillOperation(Operation& o, const Tool& tool, const Machine& machine, int material) {
    Tool t = tool;
    if (t.milling()) {
        if (t.mill.speed <= 0) suggestMilling(t, material);
        o.rpm = std::max(1.0, t.millRpm(machine.millRpm));
        o.mill.feed = std::max(1.0, std::round(t.millFeed(machine.millRpm)));
        o.mill.plungeFeed = std::max(1.0, std::round(o.mill.feed / 3));
        return;
    }
    const double d = t.centre.empty() ? t.diameter : t.centreMouth(t.centreDepth(1e9) / 2), n = materials()[static_cast<std::size_t>(std::clamp(material, 0, 9))].drill * 1000 / (std::numbers::pi * std::max(0.5, d));
    o.rpm = std::max(1.0, std::round(machine.millRpm > 0 ? std::min(n, machine.millRpm) : std::min(n, 12000.0)));
    o.mill.feed = std::max(1.0, std::round(o.rpm * std::clamp(0.015 * t.diameter, 0.01, 0.3)));
}

HeadRows headRows(QWidget* owner, QFormLayout* f, const Operation& op, const std::vector<Tool>& tools, const Machine& machine, const MillAt& at) {
    auto* tool = named(new QComboBox, "tool");
    for (int i = 0; i < static_cast<int>(tools.size()); ++i) {
        const Tool& t = tools[static_cast<std::size_t>(i)];
        if (i == op.toolId || toolFits(op.process, t)) tool->addItem(toolIcon(t), QStringLiteral("T%1.%2  %3").arg(t.number).arg(t.suffix, 2, 10, QLatin1Char('0')).arg(QString::fromStdString(t.name)), i);
    }
    tool->setCurrentIndex(std::max(0, tool->findData(op.toolId)));
    auto* side = named(new QComboBox, "side");
    side->addItems({Text::tr("Main spindle"), Text::tr("Second spindle")});
    side->setCurrentIndex(static_cast<int>(op.side));
    if (machine.spindles < 2 && op.side == Side::Main) side->removeItem(1);
    auto* comment = new QLineEdit(QString::fromStdString(op.comment));
    f->addRow(Text::tr("Tool"), tool);
    if (machine.turns()) f->addRow(Text::tr("Spindle"), side); else { side->setParent(owner); side->hide(); }
    const AimRows aim = aimRows(owner, f, op, machine, at, side);
    f->addRow(Text::tr("Comment"), comment);
    return {tool, aim, [tools, tool] { return tools[static_cast<std::size_t>(std::clamp(tool->currentData().toInt(), 0, static_cast<int>(tools.size()) - 1))]; },
            [=](Operation& n) { n.toolId = tool->currentData().toInt(); n.side = static_cast<Side>(std::max(0, side->currentIndex())); n.comment = comment->text().toStdString(); n.css = false; aim.read(n); }};
}

FormPage rotationPage(const Operation& op, const Machine& machine) {
    const Milling& m = op.mill;
    auto* turning = new QWidget;
    auto* tl = new QHBoxLayout(turning);
    auto* tf = new QFormLayout;
    tl->addLayout(tf);
    auto* picture = new AnglePicture;
    tl->addWidget(picture, 1);
    const bool canTurn = machine.turns() && (followsShape(op.process) || clearsArea(op.process));
    auto* turns = named(new QComboBox, "cAxis");
    turns->addItems({Text::tr("Locked during the cut"), Text::tr("Turns during the cut")});
    turns->setCurrentIndex(m.turning ? 1 : 0);
    if (m.onCylinder) turns->setEnabled(false); // it can only be milled that way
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
    tf->addRow(Text::tr("C axis"), turns);
    tf->setRowVisible(turns, canTurn);
    tf->addRow(Text::tr("First place"), start);
    tf->addRow(Text::tr("Number of places in all"), count);
    tf->addRow(even);
    tf->addRow(Text::tr("Degrees between them"), step);
    tf->addRow(Text::tr("Turned around X"), cx);
    tf->addRow(Text::tr("Turned around Y"), cy);
    for (auto* b : {cx, cy}) tf->setRowVisible(b, !machine.turns());
    tf->addRow(angles);
    auto* note = new QLabel;
    note->setWordWrap(true);
    tf->addRow(note);
    const auto turned = [=] {
        Milling n;
        n.angle = start->value(); n.count = count->value(); n.even = even->isChecked(); n.step = step->value();
        note->setText(!machine.turns() ? Text::tr("The machine has no C axis, so the places are written as turned coordinates.")
                      : canTurn && turns->currentIndex() == 1 ? Text::tr("X and C move together, and Y stays on the centre line. In the front (G12.1) it reaches further than Y can go. From the side (G7.1) the shape is drawn flat and rolled around the part, so 10 mm across it is 10 mm around the surface. The walls point at the centre line there, and only a tool as wide as a groove gives it straight walls. Dry-run it the first time, and check which way C turns.")
                      : Text::tr("Everything in this operation is done at every place, with the C axis locked. The angles are seen from the front, against the clock. Check the direction on the machine the first time."));
        step->setEnabled(!n.even);
        if (n.even) { const QSignalBlocker quiet(step); step->setValue(n.stepAngle()); }
        picture->angles = millAngles(n);
        QStringList l;
        for (const double a : picture->angles) l << num(a, 3) + kDeg;
        angles->setText(l.size() > 24 ? l.mid(0, 24).join("  ") + "  …" : l.join("  "));
        picture->update();
    };
    for (auto* b : {start, step}) QObject::connect(b, &QDoubleSpinBox::valueChanged, turning, turned);
    QObject::connect(count, &QSpinBox::valueChanged, turning, turned);
    QObject::connect(turns, &QComboBox::currentIndexChanged, turning, turned);
    QObject::connect(even, &QCheckBox::toggled, turning, turned);
    turned();
    return {turning, [=](Operation& n) {
        Milling& o = n.mill;
        o.turning = canTurn && turns->currentIndex() == 1;
        o.angle = start->value(); o.count = count->value(); o.even = even->isChecked(); if (!o.even) o.step = step->value();
        o.centreX = cx->value(); o.centreY = cy->value();
    }};
}

SpeedPage speedPage(const Operation& op, const ToolNow& toolNow, const Machine& machine, int material, const CoolantRows& coolantRows, const std::function<bool()>& tapping, bool plunge) {
    const Milling& m = op.mill;
    auto* data = new QWidget;
    auto* dl = new QVBoxLayout(data);
    auto* g3 = new QFormLayout;
    dl->addLayout(g3);
    const double limit = machine.millRpm > 0 ? machine.millRpm : 60000;
    auto *vc = named(number(0, 0, 3000, " m/min", 1), "millSpeed"), *rpm = named(number(op.rpm, 1, limit, Text::tr(" rpm"), 0), "millRpm"), *each = named(number(0, 0, 20, Text::tr(" mm/tooth"), 4), "toothFeed"), *feed = named(number(m.feed, 0.1, 50000, Text::tr(" mm/min"), 1), "millFeed"), *down = named(number(m.plungeFeed, 0.1, 50000, Text::tr(" mm/min"), 1), "plungeFeed");
    auto* suggestion = named(new QPushButton(Text::tr("Suggest for %1").arg(materials()[static_cast<std::size_t>(std::clamp(material, 0, 9))].name)), "suggestMill");
    g3->addRow(Text::tr("Cutting speed"), vc);
    g3->addRow(Text::tr("Spindle speed"), rpm);
    g3->addRow(Text::tr("Feed for each tooth"), each);
    g3->addRow(Text::tr("Feed"), feed);
    g3->addRow(Text::tr("Feed straight down"), down);
    g3->setRowVisible(down, plunge);
    g3->addRow(suggestion);
    if (machine.millRpm > 0) { auto* l = new QLabel(Text::tr("The milling spindle turns %1 rpm at most (MDD).").arg(num(machine.millRpm, 0))); l->setWordWrap(true); g3->addRow(l); }
    auto* cool = new QGroupBox(Text::tr("Coolant"));
    const auto coolants = coolantRows(new QFormLayout(cool));
    dl->addWidget(cool);
    dl->addStretch(1);
    // rpm and mm/min are what is kept; the others are worked out from them.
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
    QObject::connect(vc, &QDoubleSpinBox::valueChanged, data, [=](double v) { // the chip keeps its thickness
        const double keep = each->value(), d = std::max(0.01, toolNow().largest());
        { const QSignalBlocker q(rpm); rpm->setValue(std::round(v * 1000 / (std::numbers::pi * d))); }
        const Tool t = toolNow();
        { const QSignalBlocker q(feed); feed->setValue(keep * rpm->value() * (t.milling() ? std::max(1, t.mill.teeth) : 1)); }
        follow();
    });
    QObject::connect(rpm, &QDoubleSpinBox::valueChanged, data, [=](double n) {
        const Tool t = toolNow();
        { const QSignalBlocker q(feed); feed->setValue(each->value() * n * (t.milling() ? std::max(1, t.mill.teeth) : 1)); }
        follow();
    });
    QObject::connect(each, &QDoubleSpinBox::valueChanged, data, [=](double v) { const Tool t = toolNow(); feed->setValue(v * rpm->value() * (t.milling() ? std::max(1, t.mill.teeth) : 1)); });
    QObject::connect(feed, &QDoubleSpinBox::valueChanged, data, follow);
    const auto suggested = [=] {
        Operation n = op;
        suggestMillOperation(n, toolNow(), machine, material);
        { const QSignalBlocker a(rpm), b(feed); rpm->setValue(n.rpm); feed->setValue(n.mill.feed); down->setValue(n.mill.plungeFeed); }
        follow();
    };
    QObject::connect(suggestion, &QPushButton::clicked, data, suggested);
    SpeedPage out;
    out.widget = data;
    out.read = [=](Operation& n) { n.rpm = rpm->value(); n.mill.feed = feed->value(); n.mill.plungeFeed = down->value(); n.coolants = coolants(); };
    out.follow = follow;
    out.suggest = suggested;
    follow(); // the cutting speed and the feed for each tooth are not kept in the operation
    return out;
}
