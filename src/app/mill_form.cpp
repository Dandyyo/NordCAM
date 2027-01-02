// The parts that every dialog for milling has: the places around the C axis, and the speed, feed and coolant.
#include "mill_form.hpp"
#include "core/milling.hpp"
#include "icons.hpp"
#include "report.hpp"
#include "theme.hpp"
#include <QAbstractSpinBox>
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
    std::function<void()> before; // the places can be others than the last time it was seen
    AnglePicture() { setMinimumSize(210, 210); }
    void showEvent(QShowEvent* e) override { if (before) before(); QWidget::showEvent(e); }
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
struct WorkedHeights::State {
    QDoubleSpinBox *top, *depth;
    std::function<std::optional<Operation>(const Operation&)> make;
    std::optional<Operation> made{};
    std::optional<double> typedTop{}, typedDepth{};
};
WorkedHeights::WorkedHeights(QDoubleSpinBox* top, QDoubleSpinBox* depth, std::function<std::optional<Operation>(const Operation&)> made) : s_(std::make_shared<State>(State{top, depth, std::move(made)})) {}
const std::optional<Operation>& WorkedHeights::made() const { return s_->made; }
bool WorkedHeights::counts() const { return s_->typedDepth.has_value(); }
void WorkedHeights::read(Operation& o) const {
    if (s_->typedTop) o.mill.top = *s_->typedTop;
    if (s_->typedDepth) o.depth = *s_->typedDepth;
}
void WorkedHeights::ask(const Operation& now) const {
    s_->made = s_->make ? s_->make(now) : std::nullopt;
    const bool worked = s_->made && s_->made->mill.height == MillTop::Auto && s_->made->features.empty() && now.mill.depths.empty();
    const auto show = [](QDoubleSpinBox* box, std::optional<double>& typed, const std::optional<double>& value) {
        const QSignalBlocker quiet(box);
        if (value) { if (!typed) typed = box->value(); box->setValue(*value); }
        else if (typed) { box->setValue(*typed); typed.reset(); }
    };
    show(s_->top, s_->typedTop, worked ? std::optional(s_->made->mill.top) : std::nullopt);
    show(s_->depth, s_->typedDepth, worked ? std::optional(s_->made->depth) : std::nullopt);
}
void explainTools(QComboBox* list, const std::vector<Tool>& tools, bool turns) {
    for (int i = 0; i < list->count(); ++i) list->setItemData(i, toolAbout(tools[static_cast<std::size_t>(std::clamp(list->itemData(i).toInt(), 0, static_cast<int>(tools.size()) - 1))], turns), Qt::ToolTipRole);
    const auto now = [list] { list->setToolTip(list->currentData(Qt::ToolTipRole).toString()); };
    QObject::connect(list, &QComboBox::currentIndexChanged, list, now);
    now();
}
QLabel* helpText(const char* name) {
    auto* l = named(new QLabel, name);
    l->setWordWrap(true);
    l->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    l->setMinimumWidth(250);
    setLook(l, "dim");
    return l;
}
QString rampText(const Tool& t, double angle) {
    if (!t.milling() || t.mill.ramp <= 0 || angle <= t.mill.ramp + 1e-6) return {};
    return Text::tr("The ramp is steeper than the %1° that the tool can take.").arg(num(t.mill.ramp, 2));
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
        const int chosen = plane->currentData().toInt();
        const bool front = !first && chosen >= 0 && chosen < static_cast<int>(known->size()) && (*known)[static_cast<std::size_t>(chosen)].plane == MillPlane::Front;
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
        if (!first) { // the other spindle has coordinate systems of its own, but there is only one front
            int to = plane->findText(now);
            if (const auto same = std::ranges::find(*known, MillPlane::Front, &NamedAim::plane); to < 0 && front && same != known->end()) to = plane->findData(static_cast<int>(same - known->begin()));
            plane->setCurrentIndex(std::max(0, to));
            return;
        }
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
void suggestMillOperation(Operation& o, const Tool& tool, const Machine& machine, int material) {
    Tool t = tool;
    const CutData* own = tool.dataFor(material, static_cast<int>(o.process));
    if (t.milling()) {
        if (t.mill.speed <= 0) suggestMilling(t, material);
        if (own) { t.mill.speed = own->speed; if (own->feed > 0) t.mill.feed = own->feed; }
        o.rpm = std::max(1.0, t.millRpm(machine.millRpm));
        o.mill.feed = std::max(1.0, std::round(t.millFeed(machine.millRpm)));
        o.mill.plungeFeed = std::max(1.0, std::round(o.mill.feed / 3));
        return;
    }
    // Numbers that were kept are measured as in the main spindle, where a centre drill is as wide as the hole that it makes.
    const double speed = own ? own->speed : materials()[static_cast<std::size_t>(std::clamp(material, 0, 9))].drill, n = speed * 1000 / (std::numbers::pi * (own && !t.centre.empty() ? centreMouthOf(t) : drillSpeedDiameter(t)));
    o.rpm = std::max(1.0, std::round(machine.millRpm > 0 ? std::min(n, machine.millRpm) : std::min(n, 12000.0)));
    o.mill.feed = std::max(1.0, std::round(o.rpm * (own && own->feed > 0 ? own->feed : std::clamp(0.015 * t.diameter, 0.01, 0.3))));
}

HeadRows headRows(QWidget* owner, QFormLayout* f, const Operation& op, const std::vector<Tool>& tools, const Machine& machine, const MillAt& at) {
    auto* tool = named(new QComboBox, "tool");
    for (int i = 0; i < static_cast<int>(tools.size()); ++i) {
        const Tool& t = tools[static_cast<std::size_t>(i)];
        if (i == op.toolId || toolFits(op.process, t)) tool->addItem(toolIcon(t), QStringLiteral("T%1.%2  %3").arg(t.number).arg(t.suffix, 2, 10, QLatin1Char('0')).arg(QString::fromStdString(t.name)), i);
    }
    tool->setCurrentIndex(std::max(0, tool->findData(op.toolId)));
    explainTools(tool, tools, machine.turns());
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

void explainNumbers(QWidget* form, Process p) {
    const bool holes = p == Process::Holes, contour = p == Process::MillContour, thread = p == Process::MillThread, model = p == Process::Mill3D, dynamic = p == Process::MillDynamic;
    const std::vector<std::pair<const char*, QString>> all{
        {"millSpeed", Text::tr("The speed of the edge at the largest diameter of the tool. It follows the spindle speed, and the spindle speed follows it.")},
        {"millRpm", Text::tr("How fast the tool turns. This is what is written in the program.")},
        {"toothFeed", Text::tr("How far the tool goes for each tooth, or for each turn when it is a drill. The feed follows it, and it follows the feed.")},
        {"millFeed", dynamic ? Text::tr("The feed in an ordinary cut, half as wide as the tool or more. With faster feed for thin chips the program gets a higher number, and it is shown in the form.")
                  : contour || thread ? Text::tr("The feed along a straight wall. In hollow radii and in inside threads the program gets a lower one, when the tick for that is on.") : Text::tr("How fast the tool goes in the cut. This is what is written in the program.")},
        {"plungeFeed", Text::tr("The feed when the tool goes straight down into the material.")},
        {"aimAngle", Text::tr("The angle of the C axis where the tool comes from, seen from the front and against the clock.")},
        {"startAngle", Text::tr("How far C is turned from where the shape or the hole was selected. 0 is right there. The other places follow from the first one.")},
        {"count", Text::tr("How many times the work is done around the part. 1 does it only in the first place.")},
        {"stepAngle", Text::tr("How far C turns from one place to the next. A number below 0 goes the other way.")},
        {"centreX", Text::tr("The places are turned around this point. X is measured from the zero point.")},
        {"centreY", Text::tr("The places are turned around this point. Y is measured from the zero point.")},
        {"top", Text::tr("Where the cut starts, and where the depth is measured from.")},
        {"topDiameter", Text::tr("The diameter where the tool meets the part from the side. The depth is measured from there.")},
        {"holeDiameter", Text::tr("The finished diameter that the tool makes when it goes round and down. It has to be larger than the tool.")},
        {"holeDepth", thread ? Text::tr("How long the thread is, measured from the surface.") : Text::tr("How deep the hole is, measured from the surface. A drill is measured to where it has its full diameter, unless it says to the tip.")},
        {"millDepth", model ? Text::tr("How far down the tool may go, measured from the highest place.") : Text::tr("How deep the cut is, measured from the surface.")},
        {"depthOfCut", holes ? Text::tr("How far down the tool goes for each turn around the hole.") : model ? Text::tr("How far down it is from one level to the next on the steep places.") : Text::tr("The most that is taken in each layer. All of the depth is shared evenly, so the layers can be a little thinner.")},
        {"lastCut", Text::tr("0 makes it as deep as the others.")},
        {"peck", Text::tr("How deep each peck goes. Between them the tool goes up to get rid of the chips.")},
        {"dwell", Text::tr("How long the tool waits at the bottom before it goes out. 0 does not wait.")},
        {"clearance", Text::tr("How far over the surface the tool goes from rapid to feed. On its way to the next place it goes this far over the workpiece.")},
        {"floorStock", Text::tr("What is left at the bottom for a later operation. The cut stops this much higher. Your own depths are cut exactly as they are typed.")},
        {"wallStock", model ? Text::tr("What is left on all the surfaces for a later operation, straight out from them.") : Text::tr("What is left on the walls for a later operation, straight out from them.")},
        {"chamfer", Text::tr("How wide the chamfer is, straight out from the wall. 0 follows the shape without making a chamfer.")},
        {"sideCuts", thread ? Text::tr("How many rounds the depth of the thread is shared between.") : Text::tr("How many rounds are made from the outside and in to the finished measure.")},
        {"sideStep", contour ? Text::tr("How much each of the rounds takes sideways.") : dynamic ? Text::tr("How thin the cut is sideways. Dynamic milling takes little to the side, and much in depth.") : model ? Text::tr("How far it is from one line to the next. A smaller distance gives lower ridges.") : Text::tr("How far it is sideways from one round or row to the next.")},
        {"overlap", Text::tr("How far the tool goes on past the start of a closed shape, so that there is no mark.")},
        {"rampAngle", Text::tr("How steeply the tool goes down, from level. What the tool can take is in its dialog.")},
        {"rowAngle", Text::tr("Which way the rows go. 0 is along X, and the angle is against the clock.")},
        {"linkFeed", Text::tr("The feed when the tool is lifted and goes back to the next cut.")},
        {"holeX", Text::tr("Where the middle of the hole that the tool goes down in is, in the plane of the cut.")},
        {"holeY", Text::tr("Where the middle of the hole that the tool goes down in is, in the plane of the cut.")},
        {"before", Text::tr("The diameter of the tool that cleared the area first. Only what it could not reach is cut.")},
        {"beforeStock", Text::tr("What that tool left on the walls. It is taken now.")},
        {"finishStep", Text::tr("What the other cuts leave on the wall for the finishing cut.")},
        {"finishFeed", Text::tr("The feed of the finishing cut. 0 is the same as for the others.")},
        {"entryFeed", Text::tr("The feed on the arc and the line into the cut. 0 is the same as in the cut.")},
        {"exitFeed", Text::tr("The feed on the arc and the line out of the cut. 0 is the same as in the cut.")},
        {"startMore", Text::tr("How much longer an open shape gets before its start, straight on.")},
        {"endMore", Text::tr("How much longer an open shape gets after its end, straight on.")},
        {"thickness", Text::tr("The selected line is one side of a thin wall, and the other side is this far away. Both sides are cut at each depth before the next one, so the wall is held as long as possible. 0 is for an ordinary wall.")},
        {"wallAngle", Text::tr("How many degrees the wall leans from the tool, out at the bottom. The shape is measured at the height where it was drawn. Every depth is a step, so use small depths.")},
        {"slotFeed", Text::tr("Where the whole width of the tool is in the cut, as in the first cut down in the middle. 100 is the whole feed.")},
        {"cornerFeed", Text::tr("Where a corner puts more of the tool in the cut than a straight line does. 100 is the whole feed.")},
        {"ringRadius", Text::tr("Corners between straight lines in the rings, and the turns from one row to the next, get this radius. The cut along the wall keeps its corners. 0 leaves them sharp.")},
        {"stepFeed", Text::tr("The feed on the steps on the way up, where the cut is thin. More than 100 is faster.")},
        {"leastStep", Text::tr("Steps lower than this on the way up are not cut, and are left for the next tool. 0 takes all of them.")},
        {"backFeed", Text::tr("The feed in the cuts that go the other way, which are the ones that mill conventionally. 0 is the same as in the others.")},
        {"entryRpm", Text::tr("The speed of the spindle in the spiral down. It gets its own speed back at the bottom. 0 is no change.")},
        {"entryDwell", Text::tr("How long the tool waits at the bottom for the spindle to reach its speed.")},
        {"firstMore", Text::tr("The first cut starts to feed this much higher up. Use it where the stock is uneven.")},
        {"stayDown", Text::tr("When the way back to the next cut is longer than this, the tool goes up and over the work instead. 0 always stays down.")},
        {"leftOver", Text::tr("Places where less than this stands over the finished surface are not milled.")},
        {"slopeFrom", Text::tr("Only surfaces that lean at least this much are milled. 0 is level, and 90 is a wall.")},
        {"slopeTo", Text::tr("Only surfaces that lean at most this much are milled. 0 is level, and 90 is a wall.")},
        {"threadDiameter", Text::tr("The major diameter of an outside thread, or the hole before an inside thread is cut.")},
        {"pitch", Text::tr("From one thread to the next. With several starts, the tool goes the pitch times the number of starts in each round.")},
        {"tpi", Text::tr("The pitch in another way: how many threads there are in one inch. The two follow each other.")},
        {"threadStarts", Text::tr("How many threads run beside each other. 1 is an ordinary thread.")},
        {"threadDepth", Text::tr("From the crest to the bottom of the thread, in radius. Calculate finds it from the pitch and the tool.")}};
    for (const auto& [name, text] : all) for (auto* b : form->findChildren<QAbstractSpinBox*>(name)) if (b->toolTip().isEmpty()) b->setToolTip(text);
    for (auto* b : form->findChildren<QAbstractSpinBox*>()) if (b->toolTip().isEmpty()) {
        if (b->objectName().endsWith("Radius")) b->setToolTip(Text::tr("The radius of the arc between the line and the shape. 0 gives only the line."));
        else if (b->objectName().endsWith("Angle")) b->setToolTip(Text::tr("How far the arc turns away from the shape. With 90° the line stands straight out from it."));
        else if (b->objectName().endsWith("Line")) b->setToolTip(Text::tr("The length of the straight line at the other end of the arc."));
    }
}
FormPage rotationPage(const Operation& op, const Machine& machine, const std::function<Operation()>& now) {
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
    auto* count = named(new WholeBox, "count");
    count->setRange(1, 360);
    count->setValue(m.count);
    auto* even = named(new QCheckBox(Text::tr("Evenly over a full turn")), "even");
    even->setChecked(m.even);
    auto* step = named(number(m.stepAngle(), -360, 360, kDeg, 4), "stepAngle");
    auto *cx = named(number(m.centreX, -5000, 5000), "centreX"), *cy = named(number(m.centreY, -5000, 5000), "centreY");
    auto* angles = named(new QLabel, "angles");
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
        // The C that the program gets: the angle of each hole or shape, and the rotation on top of it.
        const Operation o = now();
        std::vector<double> own;
        if (atPlaces(o.process)) for (const Hole& h : o.mill.holes) own.push_back(h.angle); else own = {o.mill.shapeAngle};
        if (own.empty()) own = {0};
        std::vector<double> all;
        for (const double a : millAngles(n)) for (const double b : own) {
            double c = std::remainder(a + b, 360.0);
            if (c < -1e-6) c += 360;
            if (std::ranges::none_of(all, [&](double d) { return std::abs(std::remainder(c - d, 360.0)) < 1e-6; })) all.push_back(c);
        }
        picture->angles = all;
        QStringList l;
        for (const double a : all) l << (machine.turns() ? "C" : "") + num(o.side == Side::Sub && a > 0 ? 360 - a : a, 3) + kDeg; // the C axis of the second spindle counts the other way
        QString text = l.size() > 24 ? l.mid(0, 24).join("  ") + "  …" : l.join("  ");
        if (atPlaces(op.process) && own.size() > 1 && n.count > 1) text = Text::tr("%1 holes at %2 places make %3.").arg(own.size()).arg(n.count).arg(own.size() * static_cast<std::size_t>(n.count)) + "\n" + text;
        angles->setText(text);
        picture->update();
    };
    picture->before = turned;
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

SpeedPage speedPage(const Operation& op, const ToolNow& toolNow, const Machine& machine, int material, const CoolantRows& coolantRows, const std::function<bool()>& tapping, bool plunge, const ToolData& kept) {
    const Milling& m = op.mill;
    auto* data = new QWidget;
    auto* dl = new QVBoxLayout(data);
    auto* g3 = new QFormLayout;
    dl->addLayout(g3);
    const double limit = machine.millRpm > 0 ? machine.millRpm : 60000;
    auto *vc = named(number(0, 0, 3000, " m/min", 1), "millSpeed"), *rpm = named(number(op.rpm, 1, limit, Text::tr(" rpm"), 0), "millRpm"), *each = named(number(0, 0, 20, Text::tr(" mm/tooth"), 4), "toothFeed"), *feed = named(number(m.feed, 0.1, 50000, Text::tr(" mm/min"), 1), "millFeed"), *down = named(number(m.plungeFeed, 0.1, 50000, Text::tr(" mm/min"), 1), "plungeFeed");
    auto* suggestion = named(new QPushButton, "suggestMill");
    g3->addRow(Text::tr("Cutting speed"), vc);
    g3->addRow(Text::tr("Spindle speed"), rpm);
    g3->addRow(Text::tr("Feed for each tooth"), each);
    g3->addRow(Text::tr("Feed"), feed);
    g3->addRow(Text::tr("Feed straight down"), down);
    g3->setRowVisible(down, plunge);
    g3->addRow(dataButtons(suggestion, kept));
    auto* fast = named(new QLabel, "speedNote"); // one number for all materials can be far too much for this one
    fast->setWordWrap(true);
    setLook(fast, "warning");
    g3->addRow(fast);
    if (machine.millRpm > 0) { auto* l = new QLabel(Text::tr("The milling spindle turns %1 rpm at most (MDD).").arg(num(machine.millRpm, 0))); l->setWordWrap(true); g3->addRow(l); }
    auto* cool = new QGroupBox(Text::tr("Coolant"));
    const auto coolants = coolantRows(new QFormLayout(cool));
    dl->addWidget(cool);
    auto* checks = named(new QGroupBox(Text::tr("Tool check")), "toolCheckBox");
    auto* cf = new QFormLayout(checks);
    auto* check = named(new QCheckBox(Text::tr("Check for a broken tool afterwards")), "toolCheck");
    check->setChecked(m.toolCheck);
    check->setToolTip(Text::tr("The tool is measured at home, with the spindle and the coolant off and B at 0. When several operations in a row use the same tool, it is checked once, after the last of them."));
    auto* differ = named(number(m.checkTolerance, 0.001, 99), "checkTolerance");
    differ->setToolTip(Text::tr("How much the tool may differ before the machine stops with an alarm. It is E in the program. Operations in a row with the same tool share the smallest one."));
    differ->setEnabled(m.toolCheck);
    QObject::connect(check, &QCheckBox::toggled, differ, &QWidget::setEnabled);
    cf->addRow(check);
    cf->addRow(Text::tr("Largest difference (E)"), differ);
    checks->setVisible(machine.toolCheck.on || m.toolCheck); // one that is on can always be turned off
    dl->addWidget(checks);
    const Smoothing& smoothing = machine.smoothing;
    auto* control = named(new QGroupBox(Text::tr("The control")), "smoothBox");
    auto* sf = new QFormLayout(control);
    auto* smooth = named(new QCheckBox(smoothing.name().empty() ? Text::tr("Smooth the path") : Text::tr("Smooth the path, %1").arg(QString::fromStdString(smoothing.name()))), "smooth");
    smooth->setChecked(m.smooth);
    smooth->setToolTip(Text::tr("The control keeps the feed better through corners and many short lines, and decides how much it rounds them. It is turned on after the approach, and off again after the last cut. The codes are in the machine definition (MDD)."));
    auto* strategy = named(new WholeBox, "smoothLevel");
    strategy->setRange(std::min(smoothing.first, m.smoothLevel), std::max(smoothing.last, m.smoothLevel)); // a number from before stays
    strategy->setValue(m.smoothLevel);
    strategy->setToolTip(Text::tr("It chooses one of the strategies that are set up in the control. The numbers there are, are in the machine definition (MDD)."));
    strategy->setEnabled(m.smooth);
    QObject::connect(smooth, &QCheckBox::toggled, strategy, &QWidget::setEnabled);
    sf->addRow(smooth);
    sf->addRow(Text::tr("Strategy (%1)").arg(QString::fromStdString(smoothing.word())), strategy);
    sf->setRowVisible(strategy, smoothing.numbered());
    control->setVisible(m.smooth || smoothing.on);
    dl->addWidget(control);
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
        const Tool own = kept.of(t);
        suggestion->setText(dataOffer(own, material, op.process));
        suggestion->setToolTip(dataSource(own, material, op.process));
        const CutData* d = own.dataFor(material, static_cast<int>(op.process));
        Tool bare = own;
        bare.data.clear();
        bare.mill.speed = 0;
        Operation careful = op;
        suggestMillOperation(careful, bare, machine, material);
        const bool general = d ? d->material < 0 : own.milling() && own.mill.speed > 0, much = general && rpm->value() > 2 * careful.rpm;
        g3->setRowVisible(fast, much);
        if (much) fast->setText(Text::tr("The speed in the tool is for all materials. It is more than twice the estimate for %1, which is %2.").arg(materials()[static_cast<std::size_t>(std::clamp(material, 0, 9))].name, speedText(std::round(careful.rpm * std::numbers::pi * own.largest() / 1000))));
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
        suggestMillOperation(n, kept.of(toolNow()), machine, material);
        { const QSignalBlocker a(rpm), b(feed); rpm->setValue(n.rpm); feed->setValue(n.mill.feed); down->setValue(n.mill.plungeFeed); }
        follow();
    };
    QObject::connect(suggestion, &QPushButton::clicked, data, suggested);
    SpeedPage out;
    out.widget = data;
    out.read = [=](Operation& n) { n.rpm = rpm->value(); n.mill.feed = feed->value(); n.mill.plungeFeed = down->value(); n.coolants = coolants(); n.mill.smooth = smooth->isChecked(); n.mill.smoothLevel = strategy->value(); n.mill.toolCheck = check->isChecked(); n.mill.checkTolerance = differ->value(); };
    out.follow = follow;
    out.suggest = suggested;
    follow(); // the cutting speed and the feed for each tooth are not kept in the operation
    return out;
}
