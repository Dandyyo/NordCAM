// The dialog for milling along a shape.
#include "core/milling.hpp"
#include "mill_form.hpp"
#include "theme.hpp"
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QSpinBox>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>

using namespace nc;

namespace {
struct Text { Q_DECLARE_TR_FUNCTIONS(Dialogs) };
QDoubleSpinBox* number(double v, double lo, double hi, const QString& unit = QStringLiteral(" mm"), int decimals = 3) { return millNumber(v, lo, hi, unit, decimals); }

// The wall seen from its end, with the depths and the cuts sideways.
class CutPicture : public QWidget {
public:
    std::vector<double> levels;
    double stock{0}, floor{0}, radius{5}, step{0}, above{0};
    int cuts{1};
    bool spiral{false}, onLine{false};
    double chamfer{0}, below{0}; // the width of a chamfer, and how far the tip goes under it
    CutPicture() { setMinimumSize(230, 200); }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        if (levels.empty()) return;
        if (chamfer > 0) { paintChamfer(p); return; }
        const double deep = levels.back() + floor, wide = 2 * radius + stock + (onLine ? 0 : (cuts - 1) * step);
        const double k = std::min((width() - 90) / std::max(1.0, wide * 1.25), (height() - 40) / std::max(1.0, (deep + above) * 1.15));
        const double x0 = 64, y0 = 22 + above * k; // the drawn wall and the surface
        const auto at = [&](double x, double z) { return QPointF(x0 + x * k, y0 + z * k); };
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#8fb4d6"));
        p.drawRect(QRectF(QPointF(0, y0), QPointF(width(), height())));
        p.setBrush(palette().window());
        const double left = onLine ? 0 : stock;
        p.drawRect(QRectF(at(left, 0) - QPointF(0, y0), at(onLine ? 2 * radius : wide, levels.back())));
        QPen lines(QColor("#1f6fd0"), 1.2);
        p.setPen(lines);
        double before = -above;
        for (const double z : levels) {
            if (spiral) p.drawLine(at(left, before), at(onLine ? 2 * radius : wide, z)); else p.drawLine(at(left, z), at(onLine ? 2 * radius : wide, z));
            before = z;
        }
        if (!onLine) for (int i = 1; i < cuts; ++i) p.drawLine(at(stock + i * step, -above), at(stock + i * step, levels.back()));
        p.setPen(QPen(theme().accent, 2));
        if (!onLine) p.drawLine(at(0, -0.02 * deep), at(0, deep));
        p.setPen(theme().text);
        QFont f = p.font();
        f.setPointSizeF(f.pointSizeF() * 0.85);
        p.setFont(f);
        double last = -1e9;
        for (const double z : levels) if (const double y = at(0, z).y(); y - last > 13) { p.drawText(QRectF(0, y - 8, x0 - 8, 16), Qt::AlignRight | Qt::AlignVCenter, len(z)); last = y; }
        if (floor > 0) { p.setPen(QPen(theme().dim, 1, Qt::DashLine)); p.drawLine(at(0, deep), at(wide, deep)); }
    }

private:
    // The edge with the chamfer, and the cone that cuts it.
    void paintChamfer(QPainter& p) const {
        const double tip = levels.back(), high = std::max(1e-6, tip - below), slope = chamfer / high;
        const double over = 0.6 * tip, flat = std::max(0.0, radius - below * slope), wide = radius + (tip + over) * slope + flat;
        const double k = std::min((width() - 60) / std::max(0.1, wide + 2 * chamfer), (height() - 20) / std::max(0.1, 2.4 * tip));
        const double x0 = 40 + 2 * chamfer * k, y0 = 10 + over * k;
        const auto at = [&](double x, double z) { return QPointF(x0 + x * k, y0 + z * k); };
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#8fb4d6"));
        p.drawPolygon(QPolygonF{QPointF(0, y0), at(-chamfer, 0), at(0, high), QPointF(x0, height()), QPointF(0, height())});
        p.setBrush(QColor(230, 180, 60, 110));
        p.setPen(QPen(theme().dim, 1));
        const double edge = radius - flat, top = edge + (tip + over) * slope - edge;
        p.drawPolygon(QPolygonF{at(radius - flat - top, -over), at(radius - flat, tip), at(radius + flat, tip), at(radius + flat + top, -over)});
        p.setPen(QPen(theme().dim, 1, Qt::DashDotLine));
        p.drawLine(at(radius, -over), at(radius, tip * 1.25));
        p.setPen(QPen(theme().accent, 2));
        p.drawLine(at(-chamfer, 0), at(0, high));
    }
};
} // namespace

Sheet<Operation> contourEditor(const Operation& op, const std::vector<Tool>& tools, const Machine& machine, int material, const MillAt& at, const CoolantRows& coolantRows) {
    auto* w = new QWidget;
    auto* outer = new QVBoxLayout(w);
    outer->setContentsMargins(0, 0, 0, 0);
    auto* tabs = named(new QTabWidget, "millTabs");
    outer->addWidget(tabs);
    const Milling& m = op.mill;
    const auto count = [](int v, int lo, int hi, const char* name) { auto* b = named(new WholeBox, name); b->setRange(lo, hi); b->setValue(v); return b; };
    const auto tick = [](const QString& text, bool on, const char* name) { auto* b = named(new QCheckBox(text), name); b->setChecked(on); return b; };
    const auto choice = [](const QStringList& items, int now, const char* name) { auto* b = named(new QComboBox, name); b->addItems(items); b->setCurrentIndex(now); return b; };

    // The tool, the side and the depths
    auto* first = new QWidget;
    auto* both = new QHBoxLayout(first);
    auto* f = new QFormLayout;
    both->addLayout(f);
    const HeadRows head = headRows(w, f, op, tools, machine, at);
    auto* side = choice({Text::tr("Outside, or right of an open line"), Text::tr("On the line"), Text::tr("Inside, or left of an open line")}, op.onLine ? 1 : op.within ? 2 : 0, "millSide");
    auto* way = choice({Text::tr("Climb milling"), Text::tr("Conventional milling")}, m.climb ? 0 : 1, "climb");
    auto* height = choice({Text::tr("On the surface"), Text::tr("At the bottom of the cut"), Text::tr("Somewhere else"), Text::tr("Automatic")}, static_cast<int>(m.height), "height");
    height->setItemData(3, Text::tr("A face or an edge on a model is the bottom, and the cut starts at the surface of the stock. Geometry lies on the surface."), Qt::ToolTipRole);
    auto *top = named(takes(number(m.top, -5000, 5000), Takes::Z), "top"), *depth = named(takes(number(op.depth, 0.01, 5000), Takes::Length), "millDepth"), *step = named(number(op.depthOfCut, 0.01, 1000), "depthOfCut"), *last = named(number(m.lastCut, 0, 1000), "lastCut"), *floor = named(number(m.floorStock, 0, 1000), "floorStock");
    auto* depths = named(new LengthsEdit(m.depths), "depths");
    last->setSpecialValueText(Text::tr("like the others"));
    depths->setPlaceholderText(Text::tr("shared evenly"));
    depths->setToolTip(Text::tr("Your own depths from the surface, with a semicolon between them, such as 5; 9; 12. The last one is the bottom. With a minus sign they are above it."));
    auto* spiral = tick(Text::tr("Down in a spiral all the way round, and once more at the bottom"), m.spiral, "spiral");
    auto *chamfer = named(number(m.chamfer, 0, 100), "chamfer"), *below = named(number(m.chamferBelow, 0, 100), "chamferBelow");
    below->setToolTip(Text::tr("How far the tip goes under the chamfer. It moves the cut up along the edge, away from the tip."));
    last->setToolTip(Text::tr("0 makes it as deep as the others."));
    f->addRow(Text::tr("Side of the shape"), side);
    f->addRow(Text::tr("Milling direction"), way);
    f->addRow(Text::tr("The shape lies"), height);
    f->addRow(m.plane == MillPlane::Tilted ? Text::tr("Surface, along the tool") : m.plane == MillPlane::Around ? Text::tr("Surface, from the centre") : Text::tr("Surface, Z"), top);
    auto* above = aboveRow(f, m);
    f->addRow(Text::tr("Depth"), depth);
    f->addRow(Text::tr("Depth of each cut, at most"), step);
    f->addRow(Text::tr("Depth of the last cut"), last);
    f->addRow(Text::tr("Own depths"), depths);
    f->addRow(Text::tr("Left at the bottom"), floor);
    f->addRow(spiral);
    f->addRow(Text::tr("Width of the chamfer"), chamfer);
    f->addRow(Text::tr("Tip below the chamfer"), below);
    auto* picture = new CutPicture;
    auto* column = new QVBoxLayout;
    both->addLayout(column, 1);
    column->addWidget(picture, 1);
    auto *says = named(new QLabel, "millSays"), *warns = named(new QLabel, "millWarns"), *help = helpText("millHelp");
    for (QLabel* l : {says, warns}) l->setWordWrap(true);
    setLook(warns, "warning");
    for (QLabel* l : {says, warns, help}) column->addWidget(l);
    const WorkedHeights heights(top, depth, at.made);

    // The wall, and the way in and out
    auto* second = new QWidget;
    auto* rows = new QHBoxLayout(second);
    auto* wall = new QGroupBox(Text::tr("Wall"));
    auto* wf = new QFormLayout(wall);
    rows->addWidget(wall);
    auto *cuts = count(m.sideCuts, 1, 200, "sideCuts"), *nulls = count(m.nullCuts, 0, 50, "nullCuts");
    auto *apart = named(number(m.sideStep, 0.001, 1000), "sideStep"), *stock = named(number(op.finishStock, -5, 1000), "wallStock"), *over = named(number(m.overlap, 0, 1000), "overlap");
    nulls->setToolTip(Text::tr("Extra rounds at the finished measure, without a new infeed."));
    auto* corners = choice({Text::tr("Rolls around them"), Text::tr("Runs out to a point"), Text::tr("Goes past them and round in the air")}, !m.roundCorners ? 1 : m.loopCorners ? 2 : 0, "corners");
    corners->setToolTip(Text::tr("Round in the air keeps the corner sharp: the tool goes straight on past it, makes a loop, and comes in along the next side. Where there is no room for the loop it rolls."));
    stock->setToolTip(Text::tr("What is left on the walls for a later operation, straight out from them. Below 0 it cuts that much past the shape, as when a correction is set in the operation."));
    auto* inner = tick(Text::tr("Slower in hollow radii, so that the feed at the edge stays the same"), m.innerFeed, "innerFeed");
    auto* comp = tick(Text::tr("Radius compensation, G41 or G42"), m.compensation, "compensation");
    comp->setToolTip(Text::tr("Whether the program has the edge or the centre of the cutter is chosen for the whole part in Document > Machining preferences."));
    wf->addRow(Text::tr("Cuts sideways"), cuts);
    wf->addRow(Text::tr("Distance between them"), apart);
    wf->addRow(Text::tr("Left on the wall"), stock);
    wf->addRow(Text::tr("Null cuts"), nulls);
    wf->addRow(Text::tr("Past the start"), over);
    wf->addRow(Text::tr("Outside corners"), corners);
    wf->addRow(inner);
    wf->addRow(comp);
    auto* leads = new QGroupBox(Text::tr("Entry and exit"));
    auto* right = new QVBoxLayout(leads);
    rows->addWidget(leads, 1);
    const std::array<LeadRow, 2> lead = leadRows(right, op, Text::tr("Own entry"), Text::tr("Own exit"), "entry", "exit");
    auto* about = new QLabel(Text::tr("The arc touches the shape and turns this angle away from it, and the line continues the arc. Unticked, they are made as large as there is room for. Radius and line are for the centre of the tool."));
    about->setWordWrap(true);
    right->addWidget(about);
    auto* down = new QFormLayout;
    right->addLayout(down);
    auto* ramp = tick(Text::tr("Down along the shape, not straight down"), m.ramp, "ramp");
    auto* angle = named(takes(number(m.rampAngle, 0.05, 44, QStringLiteral("°"), 2), Takes::Angle), "rampAngle");
    auto* clear = named(number(op.clearance, 0.1, 500), "clearance");
    down->addRow(ramp);
    down->addRow(Text::tr("Ramp angle"), angle);
    down->addRow(Text::tr("Clearance"), clear);
    auto *inFeed = named(number(m.entryFeed, 0, 50000, Text::tr(" mm/min"), 0), "entryFeed"), *outFeed = named(number(m.exitFeed, 0, 50000, Text::tr(" mm/min"), 0), "exitFeed");
    for (auto* b : {inFeed, outFeed}) b->setSpecialValueText(Text::tr("as in the cut"));
    down->addRow(Text::tr("Feed on the way in"), inFeed);
    down->addRow(Text::tr("Feed on the way out"), outFeed);
    right->addStretch(1);

    // The finishing cut, the order, and walls that need more than one way around them
    auto* third = new QWidget;
    auto* halves = new QHBoxLayout(third);
    auto *one = new QVBoxLayout, *two = new QVBoxLayout;
    halves->addLayout(one, 1);
    halves->addLayout(two, 1);
    auto* fine = named(new QGroupBox(Text::tr("Finishing cut of its own")), "finishCut");
    fine->setCheckable(true);
    fine->setChecked(m.finishCut);
    auto* ff = new QFormLayout(fine);
    auto *leaves = named(number(m.finishStep, 0.001, 100), "finishStep"), *fineFeed = named(number(m.finishFeed, 0, 50000, Text::tr(" mm/min"), 0), "finishFeed");
    fineFeed->setSpecialValueText(Text::tr("as the others"));
    auto* whole = choice({Text::tr("Once, at the full depth"), Text::tr("At every depth")}, m.finishWhole ? 0 : 1, "finishWhole");
    ff->addRow(Text::tr("The others leave"), leaves);
    ff->addRow(Text::tr("Feed"), fineFeed);
    ff->addRow(Text::tr("It is made"), whole);
    one->addWidget(fine);
    auto* order = new QGroupBox(Text::tr("Order"));
    auto* of = new QFormLayout(order);
    auto* sequence = choice({Text::tr("All the cuts sideways at each depth"), Text::tr("All the depths at each cut sideways")}, m.depthFirst ? 1 : 0, "depthFirst");
    auto* turns = tick(Text::tr("Cut both ways along an open shape"), m.bothWays, "bothWays");
    turns->setToolTip(Text::tr("Every other cut goes back along the shape, so there are fewer moves in the air. Half of the cuts are then conventional milling. G41 and G42 keep one direction."));
    auto *early = named(number(m.startMore, 0, 1000), "startMore"), *late = named(number(m.endMore, 0, 1000), "endMore");
    of->addRow(Text::tr("First"), sequence);
    of->addRow(turns);
    of->addRow(Text::tr("Longer at the start"), early);
    of->addRow(Text::tr("Longer at the end"), late);
    one->addWidget(order);
    one->addStretch(1);
    auto* rest = named(new QGroupBox(Text::tr("Only what a larger tool left")), "rest");
    rest->setCheckable(true);
    rest->setChecked(m.before > 0);
    rest->setToolTip(Text::tr("Only the corners and the narrow places where the larger tool did not get to the wall are cut."));
    auto* rf = new QFormLayout(rest);
    auto *before = named(takes(number(m.before > 0 ? m.before : 20, 0.01, 1000), Takes::Diameter), "before"), *beforeStock = named(number(m.beforeStock, 0, 1000), "beforeStock");
    rf->addRow(Text::tr("Diameter of that tool"), before);
    rf->addRow(Text::tr("It left on the wall"), beforeStock);
    two->addWidget(rest);
    auto* special = new QGroupBox(Text::tr("Thin and leaning walls"));
    auto* tf = new QFormLayout(special);
    auto *thick = named(number(m.thickness, 0, 1000), "thickness"), *leanBy = named(takes(number(m.wallAngle, 0, 75, QStringLiteral("°"), 3), Takes::Angle), "wallAngle");
    thick->setSpecialValueText(Text::tr("Not a thin wall"));
    auto* ridges = named(new QLabel, "wallRidges");
    ridges->setWordWrap(true);
    setLook(ridges, "dim");
    tf->addRow(Text::tr("Thickness of the wall"), thick);
    tf->addRow(Text::tr("The wall leans"), leanBy);
    tf->addRow(ridges);
    two->addWidget(special);
    two->addStretch(1);

    const FormPage rotation = rotationPage(op, machine, [=] { Operation n = op; if (const auto& made = heights.made()) n = *made; head.read(n); return n; });
    const SpeedPage data = speedPage(op, head.toolNow, machine, material, coolantRows, [] { return false; }, true, at.kept);

    const auto list = [=] { return depths->lengths(); };
    const auto read = [=] {
        Operation n = op;
        head.read(n);
        rotation.read(n);
        data.read(n);
        n.onLine = side->currentIndex() == 1;
        n.within = side->currentIndex() == 2;
        n.depth = depth->value(); n.depthOfCut = step->value(); n.clearance = clear->value(); n.finishStock = stock->value();
        n.entry = lead[0].read(); n.exit = lead[1].read();
        Milling& o = n.mill;
        o.climb = way->currentIndex() == 0;
        o.height = static_cast<MillTop>(height->currentIndex());
        o.top = top->value(); o.above = above->value();
        heights.read(n);
        o.lastCut = last->value(); o.floorStock = floor->value(); o.depths = list(); o.spiral = spiral->isChecked();
        if (!o.depths.empty() && !o.spiral) n.depth = o.depths.back() + o.floorStock;
        o.sideCuts = cuts->value(); o.sideStep = apart->value(); o.nullCuts = nulls->value(); o.overlap = over->value();
        o.finishCut = fine->isChecked(); o.finishStep = leaves->value(); o.finishFeed = fineFeed->value(); o.finishWhole = whole->currentIndex() == 0;
        o.depthFirst = sequence->currentIndex() == 1; o.bothWays = turns->isChecked(); o.startMore = early->value(); o.endMore = late->value();
        o.entryFeed = inFeed->value(); o.exitFeed = outFeed->value(); o.thickness = thick->value(); o.wallAngle = leanBy->value();
        o.before = rest->isChecked() ? before->value() : 0; o.beforeStock = beforeStock->value();
        o.loopCorners = corners->currentIndex() == 2;
        o.roundCorners = corners->currentIndex() != 1; o.innerFeed = inner->isChecked(); o.compensation = comp->isChecked();
        o.ramp = ramp->isChecked(); o.rampAngle = angle->value(); o.chamfer = chamfer->value(); o.chamferBelow = below->value();
        return n;
    };
    const auto look = [=] {
        const Operation n = read();
        const Tool k = head.toolNow();
        const bool bevel = k.milling() && k.mill.form == MillForm::Chamfer, own = !list().empty() && !n.mill.spiral, flat = bevel && n.mill.chamfer > 0;
        f->setRowVisible(chamfer, bevel);
        f->setRowVisible(below, bevel);
        for (QWidget* x : std::initializer_list<QWidget*>{above, depth, step, last, depths, floor, spiral}) f->setRowVisible(x, !flat);
        depth->setEnabled(!own && !heights.counts());
        step->setEnabled(!own);
        last->setEnabled(!own && !n.mill.spiral);
        floor->setEnabled(!own);
        depths->setEnabled(!n.mill.spiral);
        top->setEnabled(n.mill.height == MillTop::Own);
        apart->setEnabled(n.mill.sideCuts > 1 && !n.onLine);
        for (QWidget* x : std::initializer_list<QWidget*>{cuts, stock, corners, inner, comp}) x->setEnabled(!n.onLine);
        for (QWidget* x : std::initializer_list<QWidget*>{fine, rest, special}) x->setEnabled(!n.onLine && !flat);
        spiral->setEnabled(n.mill.wallAngle <= 0 || n.mill.spiral);
        tf->setRowVisible(ridges, n.mill.wallAngle > 0);
        angle->setEnabled(ramp->isChecked());
        ramp->setEnabled(!n.mill.spiral && !flat);
        Operation cut = n; // with the depth that it gets
        if (heights.counts()) cut.depth = depth->value();
        picture->levels = millLevels(cut, k);
        picture->stock = n.finishStock; picture->floor = n.mill.floorStock; picture->above = flat ? 0 : n.mill.above; picture->radius = wallRadius(k, n.mill); picture->step = n.mill.sideStep; picture->cuts = n.mill.sideCuts;
        picture->spiral = n.mill.spiral; picture->onLine = n.onLine; picture->chamfer = flat ? n.mill.chamfer : 0; picture->below = n.mill.chamferBelow;
        picture->update();
        if (n.mill.wallAngle > 0) ridges->setText(Text::tr("The steps in the wall are %1 wide. Smaller depths make it smoother.").arg(lenUnit((picture->levels.size() > 1 ? picture->levels[1] - picture->levels[0] : picture->levels[0]) * std::tan(radians(n.mill.wallAngle)))));
        QString line;
        if (flat) line = Text::tr("The tip goes %1 down, and the centre is %2 from the shape.").arg(lenUnit(picture->levels.back()), lenUnit(picture->radius));
        else if (n.mill.spiral) line = Text::tr("%1 rounds down, %2 for each.").arg(picture->levels.size()).arg(lenUnit(picture->levels.front() + n.mill.above));
        else line = Text::tr("%n depths, %1 for the first one.", nullptr, static_cast<int>(picture->levels.size())).arg(lenUnit(picture->levels.front() + n.mill.above));
        says->setText(line + " " + Text::tr("%1 rpm, %2 mm/min.").arg(num(n.rpm, 0), num(n.mill.feed, 0)));
        const QString steep = ramp->isEnabled() && ramp->isChecked() ? rampText(k, n.mill.rampAngle) : QString();
        warns->setText(steep);
        warns->setVisible(!steep.isEmpty());
        help->setText((heights.counts() ? Text::tr("The depth is from the surface of the stock to the selected place.") + " " : QString())
                      + Text::tr("Select the shape in the workspace: connected geometry, or faces and edges of a model. The markers there set the start, the end and the side."));
    };
    const auto ask = [=] { heights.ask(read()); look(); };
    for (auto* b : {above, depth, step, last, floor, chamfer, below, apart, stock, leanBy}) QObject::connect(b, &QDoubleSpinBox::valueChanged, w, look);
    for (auto* b : {cuts, nulls}) QObject::connect(b, &QSpinBox::valueChanged, w, look);
    QObject::connect(side, &QComboBox::currentIndexChanged, w, look);
    for (auto* b : {height, head.aim.plane}) if (b) QObject::connect(b, &QComboBox::currentIndexChanged, w, ask);
    for (auto* b : {head.aim.tilt, head.aim.angle}) if (b) QObject::connect(b, &QDoubleSpinBox::valueChanged, w, ask);
    QObject::connect(angle, &QDoubleSpinBox::valueChanged, w, look);
    QObject::connect(tabs, &QTabWidget::currentChanged, w, look); // the speed is on another of them
    for (auto* b : {spiral, ramp, comp}) QObject::connect(b, &QCheckBox::toggled, w, look);
    QObject::connect(depths, &QLineEdit::editingFinished, w, ask);
    QObject::connect(head.tool, &QComboBox::activated, w, [=, last = head.tool->currentIndex()](int i) mutable {
        if (std::exchange(last, i) == i) return;
        Operation n = read();
        fitMillTool(n, head.toolNow(), machine, material);
        depth->setValue(n.depth);
        step->setValue(n.depthOfCut);
        chamfer->setValue(n.mill.chamfer);
        ramp->setChecked(n.mill.ramp);
        angle->setValue(n.mill.rampAngle);
        below->setValue(n.mill.chamferBelow);
        data.suggest();
        ask();
    });
    ask();

    tabs->addTab(first, Text::tr("Shape and depth"));
    tabs->addTab(second, Text::tr("Wall and entry"));
    tabs->addTab(third, Text::tr("Order and finishing"));
    tabs->addTab(rotation.widget, Text::tr("Rotation"));
    tabs->addTab(data.widget, Text::tr("Speed and coolant"));
    explainNumbers(w, op.process);
    Sheet<Operation> sheet{w, [read, op, untouched = read()] { const Operation n = read(); return n == untouched && n.toolId == op.toolId ? op : n; }};
    sheet.again = [=] { data.follow(); ask(); }; // the tool and the selection can change while this is open
    return sheet;
}
