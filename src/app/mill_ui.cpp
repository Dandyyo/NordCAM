// The part of the tool dialog that is only for milling tools: the form, its measures and the cutting data.
#include "dialogs.hpp"
#include "icons.hpp"
#include "theme.hpp"
#include "units.hpp"
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QFormLayout>
#include <QGridLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTableWidget>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>
#include <array>

using namespace nc;

namespace {
struct Text { Q_DECLARE_TR_FUNCTIONS(Dialogs) };
const QString kDeg = QStringLiteral("°");
QDoubleSpinBox* number(double lo, double hi, const QString& unit = QStringLiteral(" mm"), int decimals = 3) {
    auto* b = unitBox(unit, decimals);
    b->setRange(lo, hi);
    b->setButtonSymbols(QAbstractSpinBox::NoButtons);
    b->setKeyboardTracking(false);
    return b;
}
bool any(MillForm f, std::initializer_list<MillForm> of) { return std::ranges::find(of, f) != of.end(); }
bool threads(MillForm f) { return any(f, {MillForm::ThreadSingle, MillForm::ThreadMulti}); }
// One short word, for under the picture.
QString shortName(MillForm f) {
    switch (f) {
    case MillForm::End: return Text::tr("Flat");
    case MillForm::Bull: return Text::tr("Corner R");
    case MillForm::Ball: return Text::tr("Ball");
    case MillForm::Shoulder: return Text::tr("Shoulder");
    case MillForm::Face: return Text::tr("Face");
    case MillForm::HighFeed: return Text::tr("High feed");
    case MillForm::Chamfer: return Text::tr("Chamfer");
    case MillForm::Lollipop: return Text::tr("Lollipop");
    case MillForm::ThreadSingle: return Text::tr("Thread, 1");
    case MillForm::ThreadMulti: return Text::tr("Thread, n");
    case MillForm::Slot: return Text::tr("T-slot");
    case MillForm::Dovetail: return Text::tr("Dovetail");
    case MillForm::CornerRound: return Text::tr("Rounding");
    case MillForm::Taper: return Text::tr("Tapered");
    case MillForm::Tap: return Text::tr("Tap");
    case MillForm::Reamer: return Text::tr("Reamer");
    case MillForm::BoringHead: return Text::tr("Boring");
    case MillForm::Own: return Text::tr("Own");
    }
    return {};
}
} // namespace

QString millFormName(MillForm f) {
    switch (f) {
    case MillForm::End: return Text::tr("End mill");
    case MillForm::Bull: return Text::tr("Corner radius mill");
    case MillForm::Ball: return Text::tr("Ball mill");
    case MillForm::Shoulder: return Text::tr("Shoulder mill");
    case MillForm::Face: return Text::tr("Face mill");
    case MillForm::HighFeed: return Text::tr("High feed mill");
    case MillForm::Chamfer: return Text::tr("Chamfer mill");
    case MillForm::Lollipop: return Text::tr("Lollipop");
    case MillForm::ThreadSingle: return Text::tr("Thread mill, one tooth");
    case MillForm::ThreadMulti: return Text::tr("Thread mill, several teeth");
    case MillForm::Slot: return Text::tr("Disc and T-slot mill");
    case MillForm::Dovetail: return Text::tr("Dovetail mill");
    case MillForm::CornerRound: return Text::tr("Corner rounding mill");
    case MillForm::Taper: return Text::tr("Tapered mill");
    case MillForm::Tap: return Text::tr("Tap");
    case MillForm::Reamer: return Text::tr("Reamer");
    case MillForm::BoringHead: return Text::tr("Boring head");
    case MillForm::Own: return Text::tr("Own profile");
    }
    return {};
}
QString millMeasures(const Tool& t) {
    const auto l = [&](double mm) { return len(mm, t.inch); };
    const Mill& m = t.mill;
    QStringList out;
    if (m.form != MillForm::Own) out << "⌀" + l(t.diameter);
    else out << "⌀" + l(t.largest());
    if (m.corner > 0 && any(m.form, {MillForm::Bull, MillForm::Shoulder, MillForm::HighFeed, MillForm::CornerRound, MillForm::Taper, MillForm::Slot})) out << "R" + l(m.corner);
    if (any(m.form, {MillForm::Face, MillForm::Chamfer, MillForm::Dovetail, MillForm::Taper})) out << num(m.angle, 1) + kDeg;
    if (m.form == MillForm::ThreadSingle) out << "P " + num(t.pitchMin) + "–" + num(t.pitchMax);
    if (any(m.form, {MillForm::ThreadMulti, MillForm::Tap})) out << "P " + num(t.pitchMax);
    if (m.form == MillForm::ThreadMulti) out << QStringLiteral("× %1").arg(m.rows);
    if (m.form == MillForm::Slot) out << Text::tr("width %1").arg(l(m.cut));
    out << "z " + QString::number(m.teeth);
    return out.join("  ");
}
std::string millName(const Tool& t) {
    const Mill& m = t.mill;
    const auto l = [&](double mm) { return len(mm, t.inch).toStdString(); };
    const std::string d = "D" + l(m.form == MillForm::Own ? t.largest() : t.diameter) + " ", p = " P" + num(t.pitchMax).toStdString();
    switch (m.form) {
    case MillForm::End: return d + "END MILL";
    case MillForm::Bull: return d + "R" + l(m.corner) + " END MILL";
    case MillForm::Ball: return d + "BALL MILL";
    case MillForm::Shoulder: return d + "SHOULDER MILL";
    case MillForm::Face: return d + "FACE MILL";
    case MillForm::HighFeed: return d + "HIGH FEED MILL";
    case MillForm::Chamfer: return d + "CHAMFER " + num(m.angle, 1).toStdString() + "DEG";
    case MillForm::Lollipop: return d + "LOLLIPOP";
    case MillForm::ThreadSingle: return d + "THREAD MILL P" + num(t.pitchMin).toStdString() + "-" + num(t.pitchMax).toStdString();
    case MillForm::ThreadMulti: return d + "THREAD MILL" + p;
    case MillForm::Slot: return d + "SLOT MILL W" + l(m.cut);
    case MillForm::Dovetail: return d + "DOVETAIL " + num(m.angle, 1).toStdString() + "DEG";
    case MillForm::CornerRound: return "R" + l(m.corner) + " CORNER ROUNDING";
    case MillForm::Taper: return d + "TAPER " + num(m.angle, 2).toStdString() + "DEG";
    case MillForm::Tap: return threadShape(t.threadForm).code == std::string("ISO") ? "TAP M" + num(t.diameter).toStdString() + "X" + num(t.pitchMax).toStdString() : d + "TAP" + p;
    case MillForm::Reamer: return d + "REAMER";
    case MillForm::BoringHead: return d + "BORING HEAD";
    case MillForm::Own: return d + "FORM MILL";
    }
    return {};
}
// Cautious values for coated carbide, by experience and not from one maker. The maker's table wins.
void suggestMilling(Tool& t, int material) {
    static constexpr std::array<std::pair<double, double>, 10> data{{{140, 1}, {110, 0.9}, {80, 0.8}, {75, 0.8}, {120, 1.1}, {300, 1.5}, {180, 1.2}, {50, 0.7}, {25, 0.6}, {200, 1.5}}};
    const auto [speed, soft] = data[static_cast<std::size_t>(std::clamp(material, 0, 9))];
    const MillForm f = t.mill.form;
    const bool inserts = any(f, {MillForm::Shoulder, MillForm::Face});
    t.mill.speed = f == MillForm::Tap ? std::max(3.0, std::round(speed * 0.1)) : f == MillForm::Reamer ? std::max(5.0, std::round(speed * 0.15)) : threads(f) ? std::round(speed * 0.8) : speed;
    double feed = inserts ? 0.12 : f == MillForm::HighFeed ? std::clamp(0.02 * t.diameter, 0.1, 0.6) : std::clamp(0.005 * t.diameter, 0.004, 0.1);
    if (threads(f)) feed = std::clamp(0.004 * t.diameter, 0.004, 0.08);
    if (any(f, {MillForm::Slot, MillForm::Lollipop, MillForm::Dovetail})) feed *= 0.6;
    if (f == MillForm::Reamer) feed = std::clamp(0.002 * t.diameter, 0.01, 0.06);
    if (f == MillForm::BoringHead) feed = 0.06;
    t.mill.feed = f == MillForm::Tap ? 0 : std::round(feed * soft * 1000) / 1000;
}

MillPage millPage(QWidget* owner, const ToolPlace& at, std::function<void(std::function<void(Tool&)>)> change, std::function<const Tool&()> now) {
    auto* page = new QWidget;
    auto* all = new QVBoxLayout(page);
    all->setContentsMargins(0, 0, 0, 0);
    auto* forms = new QButtonGroup(owner);
    auto* grid = new QGridLayout;
    grid->setSpacing(1);
    for (int i = 0; i < kMillForms; ++i) {
        Tool sample;
        sample.kind = ToolKind::Mill;
        sample.diameter = 10;
        sample.setMillForm(static_cast<MillForm>(i));
        if (sample.mill.form == MillForm::Own) sample.mill.drawn = {{0, 1}, {3, 4}, {7, 4}, {9, 2}, {12, 5}, {16, 5}};
        auto* b = new QToolButton;
        b->setIcon(toolIcon(sample));
        b->setIconSize({32, 32});
        b->setText(shortName(sample.mill.form));
        b->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        { QFont small = b->font(); small.setPointSizeF(small.pointSizeF() * 0.82); b->setFont(small); }
        b->setToolTip(millFormName(sample.mill.form));
        b->setAccessibleName(b->toolTip());
        b->setCheckable(true);
        b->setAutoRaise(true);
        b->setFocusPolicy(Qt::NoFocus);
        b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        b->setObjectName(QStringLiteral("mill_%1").arg(i));
        forms->addButton(b, i);
        grid->addWidget(b, i / 9, i % 9);
    }
    all->addLayout(grid);
    auto* title = new QLabel;
    title->setObjectName("millForm");
    setLook(title, "heading");
    all->addWidget(title);
    auto* f = new QFormLayout;
    all->addLayout(f);
    const auto named = [](auto* box, const char* name) { box->setObjectName(name); return box; };
    auto* diameter = named(takes(number(0.05, 1000), Takes::Diameter), "millDiameter");
    auto* corner = named(takes(number(0, 500), Takes::Radius), "millCorner");
    auto* angle = named(number(0, 179, kDeg), "millAngle");
    auto* tip = named(takes(number(0, 500), Takes::Diameter), "millTip");
    auto* thread = named(new QComboBox, "millThread");
    for (int i = 0; i < kThreadForms; ++i) thread->addItem(threadIcon(static_cast<ThreadForm>(i)), coreText(threadShape(static_cast<ThreadForm>(i)).name));
    thread->setIconSize({44, 26});
    auto* side = named(new QComboBox, "millSide");
    side->addItems({Text::tr("Inside thread"), Text::tr("Outside thread")});
    side->setToolTip(Text::tr("The teeth of a full profile are made for one of them. The depth of the thread and the width of the tip are different."));
    auto* pitchMin = named(number(0.1, 50), "millPitchMin"), *pitchMax = named(number(0.1, 50), "millPitchMax");
    auto* rows = named(new WholeBox, "millRows");
    rows->setRange(1, 100);
    auto* flat = named(number(0, 50), "millFlat"), *tooth = named(number(0.01, 100), "millTooth");
    auto* cut = named(number(0.01, 500), "millCut");
    auto* neck = named(takes(number(0, 500), Takes::Diameter), "millNeck"), *neckLength = named(number(0, 1000), "millNeckLength");
    auto* shank = named(takes(number(0, 500), Takes::Diameter), "millShank"), *reach = named(number(0.1, 2000), "millReach");
    auto* teeth = named(new WholeBox, "millTeeth");
    teeth->setRange(1, 200);
    auto* ramp = named(number(0, 90, kDeg, 1), "millRamp");
    auto* centre = named(new QCheckBox(Text::tr("Cuts over the centre")), "millCentre");
    centre->setToolTip(Text::tr("Only a tool that cuts over the centre can go straight down into solid material."));
    auto* hole = named(takes(number(0, 2000), Takes::Diameter), "millHole");
    hole->setSpecialValueText(Text::tr("Not known"));
    hole->setToolTip(Text::tr("The smallest hole the tool can make by going down in a helix, by its maker."));
    auto* speed = named(number(0, 5000, " m/min", 0), "millSpeed"), *feed = named(number(0, 10, " mm", 4), "millFeed");
    for (auto* b : {speed, feed}) b->setSpecialValueText(Text::tr("Not given"));
    auto* result = new QLabel;
    result->setObjectName("millResult");
    result->setWordWrap(true);
    auto* typical = new QPushButton(Text::tr("Typical for %1").arg(materials()[static_cast<std::size_t>(std::clamp(at.material, 0, 9))].name));
    typical->setObjectName("millTypical");
    typical->setToolTip(Text::tr("Cautious values for coated carbide in the material of the document. They are estimates; the table of the maker is better."));
    for (auto* b : {speed, feed}) b->setToolTip(Text::tr("For all materials that have no row of their own in Cutting data."));
    for (auto* b : {neck, neckLength}) b->setSpecialValueText(Text::tr("None"));

    auto* profile = new QWidget;
    auto* pl = new QVBoxLayout(profile);
    pl->setContentsMargins(0, 0, 0, 0);
    auto* table = named(new QTableWidget(0, 2), "millProfile");
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->verticalHeader()->hide();
    table->setMinimumHeight(130);
    auto* add = new QPushButton(Text::tr("Add")), *remove = new QPushButton(Text::tr("Remove")), *drawn = new QPushButton(Text::tr("From the drawing"));
    add->setObjectName("profileAdd");
    drawn->setObjectName("profileDrawn");
    drawn->setToolTip(Text::tr("Takes the shape that is selected in the drawing. Draw half of the tool with the axis along H, the radius along V and the tip to the left."));
    drawn->setEnabled(static_cast<bool>(at.drawing));
    pl->addWidget(table);
    pl->addWidget(rowWidget({add, remove, drawn}));

    f->addRow(Text::tr("Diameter"), diameter);
    f->addRow(Text::tr("Corner radius"), corner);
    f->addRow(Text::tr("Angle"), angle);
    f->addRow(Text::tr("Tip diameter"), tip);
    f->addRow(Text::tr("Thread form"), thread);
    f->addRow(Text::tr("Made for"), side);
    f->addRow(Text::tr("Smallest pitch"), pitchMin);
    f->addRow(Text::tr("Pitch"), pitchMax);
    f->addRow(Text::tr("Teeth along the axis"), rows);
    f->addRow(Text::tr("Tip width and tooth height"), rowWidget({flat, tooth}));
    f->addRow(Text::tr("Profile"), profile);
    f->addRow(Text::tr("Cutting length"), cut);
    f->addRow(Text::tr("Neck diameter and length"), rowWidget({neck, neckLength}));
    f->addRow(Text::tr("Shank diameter"), shank);
    f->addRow(Text::tr("Reach out of the holder"), reach);
    f->addRow(Text::tr("Number of teeth"), teeth);
    f->addRow(Text::tr("Largest ramp angle"), ramp);
    f->addRow(QString(), centre);
    f->addRow(Text::tr("Smallest helical hole"), hole);
    f->addRow(Text::tr("Cutting speed"), speed);
    f->addRow(Text::tr("Feed per tooth"), feed);
    f->addRow(typical, result);
    all->addStretch(1);

    const auto label = [f](QWidget* field, const QString& text) { if (auto* l = qobject_cast<QLabel*>(f->labelForField(field))) l->setText(text); };
    const auto show = [=](const Tool& t) {
        const Mill& m = t.mill;
        std::vector<QSignalBlocker> quiet;
        for (QObject* o : std::initializer_list<QObject*>{forms, diameter, corner, angle, tip, thread, side, pitchMin, pitchMax, rows, flat, tooth, cut, neck, neckLength, shank, reach, teeth, ramp, centre, hole, speed, feed, table}) quiet.emplace_back(o);
        forms->button(static_cast<int>(m.form))->setChecked(true);
        title->setText(millFormName(m.form));
        const bool own = m.form == MillForm::Own, tap = m.form == MillForm::Tap, screw = threads(m.form);
        f->setRowVisible(diameter, !own);
        label(diameter, m.form == MillForm::Taper ? Text::tr("Tip diameter") : tap ? Text::tr("Thread diameter") : m.form == MillForm::Lollipop ? Text::tr("Ball diameter") : Text::tr("Diameter"));
        f->setRowVisible(corner, any(m.form, {MillForm::Bull, MillForm::Shoulder, MillForm::HighFeed, MillForm::CornerRound, MillForm::Taper, MillForm::BoringHead, MillForm::Slot}));
        label(corner, m.form == MillForm::HighFeed ? Text::tr("Radius to program") : m.form == MillForm::CornerRound ? Text::tr("Radius") : m.form == MillForm::Taper ? Text::tr("Tip radius") : Text::tr("Corner radius"));
        f->setRowVisible(angle, any(m.form, {MillForm::Chamfer, MillForm::Face, MillForm::Dovetail, MillForm::Taper}));
        label(angle, m.form == MillForm::Chamfer ? Text::tr("Tip angle") : m.form == MillForm::Face ? Text::tr("Lead angle") : m.form == MillForm::Taper ? Text::tr("Angle on each side") : Text::tr("Angle from the bottom"));
        f->setRowVisible(tip, any(m.form, {MillForm::Chamfer, MillForm::CornerRound}));
        f->setRowVisible(thread, screw || tap);
        f->setRowVisible(side, screw);
        f->setRowVisible(pitchMin, m.form == MillForm::ThreadSingle);
        f->setRowVisible(pitchMax, screw || tap);
        label(pitchMax, m.form == MillForm::ThreadSingle ? Text::tr("Largest pitch") : Text::tr("Pitch"));
        f->setRowVisible(rows, m.form == MillForm::ThreadMulti);
        f->setRowVisible(flat->parentWidget(), screw);
        f->setRowVisible(profile, own);
        f->setRowVisible(cut, !own && !screw && m.form != MillForm::Lollipop);
        label(cut, m.form == MillForm::Slot ? Text::tr("Width") : m.form == MillForm::Dovetail ? Text::tr("Height") : any(m.form, {MillForm::Shoulder, MillForm::Face, MillForm::HighFeed}) ? Text::tr("Largest depth") : Text::tr("Cutting length"));
        f->setRowVisible(ramp, !screw && !any(m.form, {MillForm::Tap, MillForm::Reamer, MillForm::BoringHead, MillForm::Slot, MillForm::Dovetail, MillForm::CornerRound})); // the last three go in from the side
        f->setRowVisible(centre, any(m.form, {MillForm::End, MillForm::Bull, MillForm::Ball, MillForm::Chamfer, MillForm::Taper, MillForm::Lollipop, MillForm::Own}));
        f->setRowVisible(hole, any(m.form, {MillForm::Shoulder, MillForm::HighFeed}));
        f->setRowVisible(feed, !tap);
        label(feed, m.teeth == 1 ? Text::tr("Feed per turn") : Text::tr("Feed per tooth"));
        diameter->setValue(t.diameter); corner->setValue(m.corner); angle->setValue(m.angle); tip->setValue(m.tip);
        thread->setCurrentIndex(static_cast<int>(t.threadForm)); side->setCurrentIndex(m.outside);
        pitchMin->setValue(t.pitchMin); pitchMax->setValue(t.pitchMax); rows->setValue(m.rows); flat->setValue(t.tipFlat); tooth->setValue(t.toothHeight);
        cut->setValue(m.cut); neck->setValue(m.neck); neckLength->setValue(m.neckLength); shank->setValue(m.shank); reach->setValue(t.edgeLength);
        teeth->setValue(m.teeth); ramp->setValue(m.ramp); centre->setChecked(m.centre); hole->setValue(t.minHole); speed->setValue(m.speed); feed->setValue(m.feed);
        table->setHorizontalHeaderLabels({Text::tr("From the tip"), Text::tr("Diameter")});
        if (table->rowCount() != static_cast<int>(m.drawn.size())) table->setRowCount(static_cast<int>(m.drawn.size()));
        for (int r = 0; r < table->rowCount(); ++r)
            for (int c = 0; c < 2; ++c) {
                const Point p = m.drawn[static_cast<std::size_t>(r)];
                if (!table->item(r, c)) table->setItem(r, c, new QTableWidgetItem);
                table->item(r, c)->setText(len(c == 0 ? p.z : 2 * p.x, t.inch));
            }
        const double rpm = t.millRpm(at.millRpm), wanted = rpm > 0 && t.largest() > 0 ? m.speed * 1000 / (std::numbers::pi * t.largest()) : 0;
        QString says = rpm <= 0 ? Text::tr("With speed and feed, the spindle speed is worked out here.") : num(rpm, 0) + Text::tr(" rpm");
        if (const double v = t.millFeed(at.millRpm); v > 0) says += ", " + num(t.inch ? v / 25.4 : v, t.inch ? 1 : 0) + (t.inch ? " in/min" : " mm/min");
        if (tap && threadShape(t.threadForm).lead == 30 && t.diameter > t.pitchMax) says += ". " + Text::tr("Drill ⌀%1 first.").arg(len(t.diameter - t.pitchMax, t.inch)); // leaves about 3/4 of the thread
        if (const double slender = t.diameter > 0 && !tap ? t.edgeLength / t.diameter : 0; slender > 4.05) says += ". " + Text::tr("It reaches out %1 × its diameter, so cut lightly.").arg(num(slender, 1));
        if (at.millRpm > 0 && wanted > at.millRpm + 1) says += ". " + Text::tr("Held at the limit of the machine.");
        result->setText(says);
    };

    QObject::connect(forms, &QButtonGroup::idClicked, page, [=](int id) { change([=](Tool& t) { if (t.mill.form != static_cast<MillForm>(id)) { const auto old = t.mill; t.setMillForm(static_cast<MillForm>(id)); if (old.speed > 0) suggestMilling(t, at.material); } }); });
    const auto edit = [&](QDoubleSpinBox* box, auto what) { QObject::connect(box, &QDoubleSpinBox::valueChanged, page, [=](double v) { change([=](Tool& t) { what(t, v); }); }); };
    edit(diameter, [](Tool& t, double v) {
        const double was = t.diameter;
        t.diameter = v;
        // A ball stays a ball, and the tip diameters keep their place on the tool.
        if (t.mill.form == MillForm::Taper && std::abs(t.mill.corner - was / 2) < 1e-6) t.mill.corner = v / 2;
        if (t.mill.form == MillForm::CornerRound) t.mill.tip = std::max(0.0, t.mill.tip + v - was);
        t.mill.corner = std::min(t.mill.corner, t.mill.form == MillForm::CornerRound ? 1e9 : v / 2);
        if (t.mill.form == MillForm::Chamfer && t.mill.tip >= v) t.mill.tip = v / 5;
    });
    edit(corner, [](Tool& t, double v) { t.mill.corner = v; if (t.mill.form == MillForm::CornerRound) t.diameter = std::max(t.diameter, t.mill.tip + 2 * v); });
    edit(angle, [](Tool& t, double v) { t.mill.angle = v; });
    edit(tip, [](Tool& t, double v) { t.mill.tip = v; });
    edit(pitchMin, [](Tool& t, double v) { t.pitchMin = v; t.pitchMax = std::max(t.pitchMax, v); t.fitThreadMill(); });
    edit(pitchMax, [](Tool& t, double v) { t.pitchMax = v; t.pitchMin = t.mill.form == MillForm::ThreadSingle ? std::min(t.pitchMin, v) : v; if (t.threadMill()) t.fitThreadMill(); });
    edit(flat, [](Tool& t, double v) { t.tipFlat = v; });
    edit(tooth, [](Tool& t, double v) { t.toothHeight = v; });
    edit(cut, [](Tool& t, double v) { t.mill.cut = v; });
    edit(neck, [](Tool& t, double v) { t.mill.neck = v; });
    edit(neckLength, [](Tool& t, double v) { t.mill.neckLength = v; });
    edit(shank, [](Tool& t, double v) { t.mill.shank = v; });
    edit(reach, [](Tool& t, double v) { t.edgeLength = v; });
    edit(ramp, [](Tool& t, double v) { t.mill.ramp = v; });
    edit(hole, [](Tool& t, double v) { t.minHole = v; });
    edit(speed, [](Tool& t, double v) { t.mill.speed = v; });
    edit(feed, [](Tool& t, double v) { t.mill.feed = v; });
    QObject::connect(thread, &QComboBox::activated, page, [=](int i) { change([=](Tool& t) { t.threadForm = static_cast<ThreadForm>(i); if (t.threadMill()) t.fitThreadMill(); }); });
    QObject::connect(side, &QComboBox::activated, page, [=](int i) { change([=](Tool& t) { t.mill.outside = i == 1; t.fitThreadMill(); }); });
    QObject::connect(rows, &QSpinBox::valueChanged, page, [=](int v) { change([=](Tool& t) { t.mill.rows = v; }); });
    QObject::connect(teeth, &QSpinBox::valueChanged, page, [=](int v) { change([=](Tool& t) { t.mill.teeth = v; }); });
    QObject::connect(centre, &QCheckBox::toggled, page, [=](bool on) { change([=](Tool& t) { t.mill.centre = on; }); });
    QObject::connect(typical, &QPushButton::clicked, page, [=] { change([=](Tool& t) { suggestMilling(t, at.material); }); });
    QObject::connect(table, &QTableWidget::cellChanged, page, [=](int r, int c) {
        const auto typed = sumOf(table->item(r, c)->text());
        const double v = typed.value_or(0) * (now().inch ? 25.4 : 1);
        change([=](Tool& t) { if (typed && r < static_cast<int>(t.mill.drawn.size())) { Point& p = t.mill.drawn[static_cast<std::size_t>(r)]; (c == 0 ? p.z : p.x) = c == 0 ? v : v / 2; } });
    });
    QObject::connect(add, &QPushButton::clicked, page, [=] {
        change([=](Tool& t) {
            auto& d = t.mill.drawn;
            const int r = table->currentRow();
            const auto place = d.empty() || r < 0 ? d.end() : d.begin() + r + 1;
            const Point p = place == d.begin() ? Point{0, 1} : *(place - 1);
            d.insert(place, p);
        });
    });
    QObject::connect(remove, &QPushButton::clicked, page, [=] { const int r = table->currentRow(); change([=](Tool& t) { if (r >= 0 && r < static_cast<int>(t.mill.drawn.size())) t.mill.drawn.erase(t.mill.drawn.begin() + r); }); });
    QObject::connect(drawn, &QPushButton::clicked, page, [=] {
        const std::vector<Point> p = at.drawing();
        if (p.empty()) { result->setText(Text::tr("Select a shape in the drawing first.")); return; }
        change([=](Tool& t) { t.mill.drawn = p; });
    });
    return {page, show};
}
