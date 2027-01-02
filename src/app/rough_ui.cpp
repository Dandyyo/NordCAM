// The dialog for clearing an area: pockets, the material around a shape, flats, down to a model, and what a larger tool left.
#include "core/mill_model.hpp"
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
#include <QPainterPath>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>

using namespace nc;

namespace {
struct Text { Q_DECLARE_TR_FUNCTIONS(Dialogs) };
QDoubleSpinBox* number(double v, double lo, double hi, const QString& unit = QStringLiteral(" mm"), int decimals = 3) { return millNumber(v, lo, hi, unit, decimals); }

// The way of the tool in an example, seen from above and made with the numbers in the dialog.
class WayPicture : public QWidget {
public:
    WayPicture() { setMinimumSize(250, 200); }
    void set(const Operation& op, const Tool& tool) {
        const bool dynamic = op.process == Process::MillDynamic; // many cuts, so the example is smaller
        const double d = tool.largest(), w = (dynamic ? 3.8 : 6) * d, h = (dynamic ? 3 : 4.4) * d;
        Operation o = op;
        const auto box = [](double x0, double y0, double x1, double y1) {
            const std::array<Point, 4> c{{{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}}};
            Profile p;
            for (std::size_t i = 0; i < 4; ++i) p.push_back({c[i], c[(i + 1) % 4], {}, false});
            return p;
        };
        o.mill.plane = MillPlane::Front;
        o.mill.turning = o.mill.ownAim = false;
        o.mill.angle = o.mill.shapeAngle = 0;
        o.mill.count = 1;
        o.mill.top = 0;
        o.mill.height = MillTop::Own;
        o.mill.shapes.clear();
        o.mill.open.clear();
        o.mill.depths.clear();
        o.mill.floorStock = o.mill.lastCut = o.mill.above = 0;
        o.depth = o.depthOfCut = 1;
        o.clearance = std::max(0.1, o.clearance);
        if (o.mill.area == RoughArea::Inside) o.mill.shapes = {box(-w / 2 + 0.4 * d, -h / 2 + 0.4 * d, w / 2 - (op.mill.openEdges ? 0 : 0.4 * d), h / 2 - 0.4 * d), box(-0.5 * d, -0.2 * d, 0.6 * d, 0.7 * d)};
        if (o.mill.area == RoughArea::Inside && dynamic) o.mill.shapes.pop_back();
        if (o.mill.area == RoughArea::Outside) o.mill.shapes = {box(-0.22 * w, -0.2 * h, 0.22 * w, 0.2 * h)};
        if (o.mill.entry == RoughEntry::Hole) o.mill.entry = RoughEntry::Auto;
        stock_ = {-w / 2, w / 2, -h / 2, h / 2};
        shapes_ = o.mill.shapes;
        area_ = o.mill.area;
        path_ = {};
        radius_ = d / 2;
        op_ = op;
        tool_ = tool;
        if (area_ == RoughArea::Model) return update();
        o.mill.onlyLeft = false;
        if (const auto p = makeMillPath(o, tool, {0, w, -10, Box3{-w / 2, w / 2, -h / 2, h / 2, -10, 0}}, fanucMill())) path_ = *p;
        update();
    }
    const Toolpath& path() const { return path_; }
    void same(const WayPicture& as) { stock_ = as.stock_; op_ = as.op_; tool_ = as.tool_; shapes_ = as.shapes_; area_ = as.area_; path_ = as.path_; radius_ = as.radius_; update(); }
protected:
    void paintEvent(QPaintEvent*) override {
        if (radius_ <= 0) return;
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        if (area_ == RoughArea::Model) return section(p);
        const double edge = 2 * radius_ + 2, k = std::min(width() / (stock_.zMax - stock_.zMin + 2 * edge), height() / (stock_.xMax - stock_.xMin + 2 * edge));
        const auto at = [&](double x, double y) { return QPointF(width() / 2.0 + x * k, height() / 2.0 - y * k); };
        const auto shape = [&](const Profile& s) { QPolygonF q; for (const Point c : toPolyline(s, 0.05)) q << at(c.z, c.x); return q; };
        const QColor stands("#8fb4d6");
        p.setPen(Qt::NoPen);
        p.setBrush(area_ == RoughArea::Inside ? stands : stands.darker(190));
        p.drawRect(QRectF(at(stock_.zMin, stock_.xMax), at(stock_.zMax, stock_.xMin)));
        for (std::size_t i = 0; i < shapes_.size(); ++i) { p.setBrush(area_ == RoughArea::Inside && i == 0 ? stands.darker(190) : stands); p.drawPolygon(shape(shapes_[i])); }
        if (path_.stations.empty()) return;
        Point3 from = path_.stations[0].moves[0].to;
        QPainterPath cut, rapid, heavy;
        for (const MillMove& m : path_.stations[0].moves) {
            QPainterPath& to = m.kind == MoveKind::Rapid ? rapid : m.heavy ? heavy : cut;
            to.moveTo(at(from.x, from.y));
            for (const Point3 q : millPoints(from, m, 0.05)) to.lineTo(at(q.x, q.y));
            from = m.to;
        }
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(235, 90, 70), 1, Qt::DashLine));
        p.drawPath(rapid);
        p.setPen(QPen(QColor(90, 220, 130), path_.engagementLimit > 0 ? 0.8 : 1.4));
        p.drawPath(cut);
        p.setPen(QPen(QColor(255, 170, 40), 1.4));
        p.drawPath(heavy);
        p.setPen(QPen(QColor(240, 190, 60), 1.2));
        p.setBrush(QColor(240, 190, 60, 60));
        p.drawEllipse(at(from.x, from.y), radius_ * k, radius_ * k);
    }
private:
    // From the side: a floor, a slope and a level place on it, with the deep cuts and then those that go up again.
    void section(QPainter& p) const {
        const double d = 2 * radius_, deep = 2.4 * d, shelf = 0.3 * deep, lean = std::tan(radians(40)), foot = 2.2 * d, wide = foot + deep / lean + 1.9 * d;
        const auto edge = [&](double z) { return z < -shelf ? foot + (z + deep) / lean : z < 0 ? foot + (deep - shelf) / lean + 0.9 * d + (z + shelf) / lean : wide; }; // where the part begins at a height
        const double k = std::min((width() - 16) / wide, (height() - 16) / (deep + 1.5 * d));
        const auto at = [&](double x, double z) { return QPointF((width() - wide * k) / 2 + x * k, (height() - (deep + 1.5 * d) * k) / 2 + (d - z) * k); };
        const auto block = [&](double x0, double x1, double z0, double z1) { return QRectF(at(x0, z1), at(x1, z0)); };
        const QColor stands("#8fb4d6"), first(90, 220, 130), then(255, 170, 40);
        p.setPen(Qt::NoPen);
        p.setBrush(stands.darker(190));
        p.drawRect(block(0, wide, -deep, 0));
        // Everything over a cut is gone after it.
        Operation o = op_;
        o.depth = deep; o.mill.floorStock = o.mill.above = 0; o.mill.depths.clear();
        o.depthOfCut = std::max(o.depthOfCut, 0.1 * deep);
        const double step = o.mill.stepUp > 0 ? std::max(o.mill.stepUp, 4 / k) : 0; // no closer than it can be seen
        struct Cut { double z, x; bool up; };
        std::vector<Cut> cuts;
        double above = 0;
        for (const double l : millLevels(o, tool_)) {
            cuts.push_back({-l, edge(-l + 1e-9), false});
            for (const double z : clearing::heightsUp(-l, above, {-shelf}, step)) cuts.push_back({z, edge(z + 1e-9), true});
            above = -l;
        }
        p.setBrush(theme().panel);
        for (const Cut& c : cuts) p.drawRect(block(0, c.x, c.z, 0.02 * d));
        QPolygonF part;
        part << at(0, -deep) << at(foot, -deep) << at(edge(-shelf - 1e-9), -shelf) << at(edge(-shelf), -shelf) << at(edge(-1e-9), 0) << at(wide, 0) << at(wide, -deep - 0.4 * d) << at(0, -deep - 0.4 * d);
        p.setBrush(stands);
        p.drawPolygon(part);
        p.setBrush(Qt::NoBrush);
        for (const Cut& c : cuts) {
            double from = 0;
            if (c.up) for (const Cut& b : cuts) if (!b.up && b.z < c.z) from = std::max(from, b.x);
            if (c.x - from < 0.02 * d) continue;
            p.setPen(QPen(c.up ? then : first, 1.8));
            p.drawLine(at(from, c.z), at(c.x, c.z));
        }
        const double x = std::min(0.9 * d, foot - radius_), z = cuts.front().z;
        p.setPen(QPen(QColor(240, 190, 60), 1.2));
        p.setBrush(QColor(240, 190, 60, 60));
        const Nose nose = Nose::of(tool_);
        QPolygonF end;
        for (int i = -20; i <= 20; ++i) end << at(x + radius_ * i / 20, z + nose.rise(std::min(nose.radius, radius_ * std::abs(i) / 20)));
        end << at(x + radius_, 0.8 * d) << at(x - radius_, 0.8 * d);
        p.drawPolygon(end);
    }
    Box stock_{};
    Operation op_;
    Tool tool_;
    std::vector<Profile> shapes_;
    RoughArea area_{};
    Toolpath path_;
    double radius_{0};
};
} // namespace

Sheet<Operation> roughEditor(const Operation& op, const std::vector<Tool>& tools, const Machine& machine, int material, const MillAt& at, const CoolantRows& coolantRows) {
    auto* w = new QWidget;
    auto* outer = new QVBoxLayout(w);
    outer->setContentsMargins(0, 0, 0, 0);
    auto* tabs = named(new QTabWidget, "millTabs");
    outer->addWidget(tabs);
    const Milling& m = op.mill;
    const bool dynamic = op.process == Process::MillDynamic;
    const auto tick = [](const QString& text, bool on, const char* name) { auto* b = named(new QCheckBox(text), name); b->setChecked(on); return b; };
    const auto choice = [](const QStringList& items, int now, const char* name) { auto* b = named(new QComboBox, name); b->addItems(items); b->setCurrentIndex(now); return b; };

    // The tool, the area and the depths
    auto* first = new QWidget;
    auto* both = new QHBoxLayout(first);
    auto* f = new QFormLayout;
    both->addLayout(f);
    const HeadRows head = headRows(w, f, op, tools, machine, at);
    auto* area = choice({Text::tr("Inside the shape"), Text::tr("Around the shape, out to the stock"), Text::tr("Flat over the shape or the whole stock"), Text::tr("Directly on the model")}, static_cast<int>(m.area), "area");
    area->setToolTip(Text::tr("On the model it is cut deep first, and then up again to the level places and in steps where the faces lean. Only what still stands of the stock is cut."));
    auto* heights = choice({Text::tr("All of them"), Text::tr("Between these")}, m.height == MillTop::Own, "heights");
    auto* height = choice({Text::tr("On the surface"), Text::tr("At the bottom of the cut"), Text::tr("Somewhere else"), Text::tr("Automatic")}, static_cast<int>(m.height), "height");
    height->setToolTip(Text::tr("Automatic: a face or an edge on a model is the bottom, and the cut starts at the surface of the stock. Geometry lies on the surface."));
    auto *top = named(takes(number(m.top, -5000, 5000), Takes::Z), "top"), *depth = named(takes(number(op.depth, 0.01, 5000), Takes::Length), "millDepth"), *step = named(number(op.depthOfCut, 0.01, 1000), "depthOfCut"), *last = named(number(m.lastCut, 0, 1000), "lastCut"), *floor = named(number(m.floorStock, 0, 1000), "floorStock"), *stock = named(number(op.finishStock, 0, 1000), "wallStock");
    auto* depths = named(new LengthsEdit(m.depths), "depths");
    depths->setPlaceholderText(Text::tr("shared evenly"));
    depths->setToolTip(Text::tr("Your own depths from the surface, with a semicolon between them, such as 5; 9; 12. The last one is the bottom. With a minus sign they are above it."));
    last->setSpecialValueText(Text::tr("like the others"));
    last->setToolTip(Text::tr("0 makes it as deep as the others."));
    auto* up = named(number(m.stepUp, 0, 1000), "stepUp");
    up->setSpecialValueText(Text::tr("no steps"));
    up->setToolTip(Text::tr("After each deep cut the tool goes up again, and takes the steps that are left where the faces lean. A smaller height leaves less for the next tool."));
    auto* border = borderChoice(m);
    f->addRow(Text::tr("Area"), area);
    f->addRow(Text::tr("The shape lies"), height);
    f->addRow(Text::tr("Heights"), heights);
    f->addRow(m.plane == MillPlane::Tilted ? Text::tr("Surface, along the tool") : m.plane == MillPlane::Around ? Text::tr("Surface, from the centre") : Text::tr("Surface, Z"), top);
    auto* above = aboveRow(f, m);
    f->addRow(Text::tr("Depth"), depth);
    f->addRow(Text::tr("Depth of each cut, at most"), step);
    f->addRow(Text::tr("Depth of the last cut"), last);
    f->addRow(Text::tr("Own depths"), depths);
    f->addRow(Text::tr("Steps where the faces lean"), up);
    f->addRow(Text::tr("The tool stays"), border);
    f->addRow(Text::tr("Left at the bottom"), floor);
    f->addRow(Text::tr("Left on the wall"), stock);
    auto* column = new QVBoxLayout;
    both->addLayout(column, 1);
    auto* picture = new WayPicture;
    column->addWidget(picture, 1);
    auto *says = named(new QLabel, "millSays"), *warns = named(new QLabel, "millWarns"), *help = helpText("millHelp");
    for (QLabel* l : {says, warns}) l->setWordWrap(true);
    setLook(warns, "warning");
    for (QLabel* l : {says, warns, help}) column->addWidget(l);
    const WorkedHeights worked(top, depth, at.made);

    // How it is cleared, and the way down
    auto* second = new QWidget;
    auto* rows = new QHBoxLayout(second);
    auto* cutting = new QGroupBox(Text::tr("Cuts"));
    auto* cf = new QFormLayout(cutting);
    auto* side = new QVBoxLayout;
    rows->addLayout(side);
    side->addWidget(cutting);
    auto* beside2 = named(new WayPicture, "wayBeside"); // beside the numbers that it is made with
    side->addWidget(beside2, 1);
    auto* way = choice({Text::tr("Rings, from the middle and out"), Text::tr("Rings, from the wall and in"), Text::tr("Rows, back and forth"), Text::tr("Rows, one way"), Text::tr("Rings in one spiral"), Text::tr("Straight down, side by side")}, static_cast<int>(m.way), "way");
    way->setToolTip(Text::tr("One spiral goes from ring to ring without a step between them, where nothing stands in the middle. Straight down takes the area as holes beside each other, for deep places and long tools: the force goes along the tool. The edges have to cut at the bottom."));
    auto* climb = choice({Text::tr("Climb milling"), Text::tr("Conventional milling")}, m.climb ? 0 : 1, "climb");
    auto *beside = named(number(m.sideStep, 0.001, 1000), "sideStep"), *angle = named(takes(number(m.rowAngle, -360, 360, QStringLiteral("°"), 2), Takes::Angle), "rowAngle"), *past = named(number(m.overlap, 0.2, 500), "overlap");
    past->setToolTip(Text::tr("How far the edge of the tool goes past an open side. The tool goes down there when it can."));
    auto* edges = tick(Text::tr("Sides at the edge of the stock are open"), m.openEdges, "openEdges");
    edges->setToolTip(Text::tr("Without this a drawn shape is as it is drawn: sides marked as Air are open, and the tool stays inside the others. On a model the sides where nothing stands beside are open."));
    cf->addRow(Text::tr("Way of the tool"), way);
    cf->addRow(Text::tr("Milling direction"), climb);
    cf->addRow(Text::tr("Stepover"), beside);
    cf->addRow(Text::tr("Angle of the rows"), angle);
    cf->addRow(Text::tr("Past the open sides"), past);
    cf->addRow(edges);
    auto *radius = named(takes(number(m.minRadius, 0, 1000), Takes::Radius), "minRadius"), *lift = named(number(m.lift, 0, 100), "lift"), *between = named(number(m.linkFeed, 1, 100000, Text::tr(" mm/min"), 0), "linkFeed");
    auto* thin = tick(Text::tr("Faster feed for thin chips"), op.thinChips, "thinChips");
    radius->setSpecialValueText(Text::tr("from the tool"));
    radius->setToolTip(Text::tr("The way of the tool is never sharper than this before the corners are taken. A larger radius is gentler, and gives more moves."));
    lift->setToolTip(Text::tr("How far the tool goes up from the bottom on its way back to the next cut."));
    thin->setToolTip(Text::tr("The feed in the operation is for a cut of half the tool. A thinner cut gives thinner chips, and the feed is raised until they are as thick as they should be."));
    cf->addRow(Text::tr("Smallest radius"), radius);
    cf->addRow(Text::tr("Lift on the way back"), lift);
    cf->addRow(Text::tr("Feed on the way back"), between);
    cf->addRow(thin);
    for (QWidget* b : std::initializer_list<QWidget*>{radius, lift, between, thin}) cf->setRowVisible(b, dynamic);
    for (QWidget* b : std::initializer_list<QWidget*>{way, angle}) cf->setRowVisible(b, !dynamic);
    auto* left = new QVBoxLayout;
    rows->addLayout(left, 1);
    auto* down = new QGroupBox(Text::tr("Down into the material"));
    auto* df = new QFormLayout(down);
    left->addWidget(down);
    auto* entry = choice({Text::tr("Automatic"), Text::tr("Spiral"), Text::tr("Ramp along the cut"), Text::tr("Straight down"), Text::tr("In a hole that is there")}, static_cast<int>(m.entry), "entry");
    for (int i = 0; i < entry->count(); ++i) entry->setItemData(i, i);
    if (dynamic) { entry->removeItem(3); entry->removeItem(2); entry->setCurrentIndex(std::max(0, entry->findData(static_cast<int>(m.entry)))); }
    entry->setToolTip(dynamic ? Text::tr("Automatic starts from an open side when there is one, and else in a spiral.") : Text::tr("Automatic starts from an open side when there is one, then in a spiral where there is room, and else with a ramp."));
    auto *spiral = named(takes(number(m.spiralDiameter, 0, 1000), Takes::Diameter), "spiralDiameter"), *ramp = named(takes(number(m.rampAngle, 0.05, 44, QStringLiteral("°"), 2), Takes::Angle), "rampAngle"), *hx = named(takes(number(m.holeX, -5000, 5000), Takes::H), "holeX"), *hy = named(takes(number(m.holeY, -5000, 5000), Takes::V), "holeY"), *clear = named(number(op.clearance, 0.1, 500), "clearance");
    spiral->setSpecialValueText(Text::tr("from the tool"));
    spiral->setToolTip(Text::tr("The diameter that the centre of the tool follows. It is never more than 0.96 of the tool, so that no core is left."));
    df->addRow(Text::tr("Way down"), entry);
    df->addRow(Text::tr("Spiral diameter"), spiral);
    df->addRow(Text::tr("Ramp angle"), ramp);
    df->addRow(Text::tr("Hole at X"), hx);
    df->addRow(Text::tr("Hole at Y"), hy);
    auto* fetch = named(new QPushButton(Text::tr("From the selection")), "holeFromSelection");
    fetch->setToolTip(Text::tr("Select the hole in the workspace: its edge or its wall on a model, a circle or a point."));
    auto* hole = named(new QLabel, "holeSays");
    hole->setWordWrap(true);
    df->addRow(QString(), fetch);
    df->addRow(hole);
    const auto wide = std::make_shared<double>(0); // the hole that was fetched
    df->addRow(Text::tr("Clearance"), clear);
    auto* leads = new QGroupBox(Text::tr("Entry and exit along the wall"));
    auto* lf = new QVBoxLayout(leads);
    const std::array<LeadRow, 2> lead = leadRows(lf, op, Text::tr("Entry"), Text::tr("Exit"), "leadIn", "leadOut");
    auto* about = new QLabel(Text::tr("The last cut along the wall starts and ends on an arc that touches it, and the line continues the arc. Use it when this operation finishes the wall. Radius and line are for the centre of the tool, and they are made smaller where there is no room."));
    about->setWordWrap(true);
    lf->addWidget(about);
    leads->setVisible(!dynamic);
    left->addWidget(leads);
    auto* restBox = new QGroupBox(Text::tr("Rest milling"));
    auto* rf = new QFormLayout(restBox);
    left->addWidget(restBox);
    left->addStretch(1);
    auto* rest = tick(Text::tr("Only what a larger tool left"), m.before > 0, "rest");
    auto *before = named(takes(number(m.before > 0 ? m.before : 20, 0.01, 1000), Takes::Diameter), "before"), *beforeStock = named(number(m.beforeStock, 0, 1000), "beforeStock");
    rf->addRow(rest);
    rf->addRow(Text::tr("Diameter of that tool"), before);
    rf->addRow(Text::tr("It left on the wall"), beforeStock);
    auto* now = leftChoice(m);
    auto* more = named(number(m.leftOver, 0.01, 100), "leftOver");
    more->setToolTip(Text::tr("Places where less than this stands are not milled. On walls the simulation cannot see less than about 0.3 mm on a small workpiece, and over 1 mm on a very large one, so thinner than that is left there."));
    auto* always = new QLabel(Text::tr("On a model only what still stands of the stock is cut, so this operation can come after a larger tool as it is."));
    always->setWordWrap(true);
    rf->addRow(now);
    rf->addRow(always);
    rf->addRow(Text::tr("More than"), more);

    // The feed where the cut is not as usual, the corners, the holder, and what the cut takes
    auto* third = new QWidget;
    auto* halves = new QHBoxLayout(third);
    auto *one = new QVBoxLayout, *two = new QVBoxLayout;
    halves->addLayout(one, 1); halves->addLayout(two, 1);
    const auto group = [](QVBoxLayout* in, const QString& title, const char* name) { auto* b = named(new QGroupBox(title), name); in->addWidget(b); return new QFormLayout(b); };
    const QString percent = QStringLiteral(" %"), perMinute = Text::tr(" mm/min");
    auto *slotFeed = named(number(m.slotFeed, 5, 200, percent, 0), "slotFeed"), *cornerFeed = named(number(m.cornerFeed, 5, 200, percent, 0), "cornerFeed"), *stepFeed = named(number(m.stepFeed, 5, 500, percent, 0), "stepFeed"), *leastStep = named(number(m.leastStep, 0, 100), "leastStep");
    auto *ringRadius = named(takes(number(m.ringRadius, 0, 1000), Takes::Radius), "ringRadius"), *backFeed = named(number(m.backFeed, 0, 100000, perMinute, 0), "backFeed"), *stayDown = named(number(m.stayDown, 0, 10000), "stayDown");
    auto *entryRpm = named(number(m.entryRpm, 0, 100000, Text::tr(" rpm"), 0), "entryRpm"), *entryDwell = named(number(m.entryDwell, 0, 60, QStringLiteral(" s"), 1), "entryDwell"), *firstMore = named(number(m.firstMore, 0, 100), "firstMore");
    auto* rollIn = tick(Text::tr("Roll into the rows from outside"), m.rollIn, "rollIn");
    rollIn->setToolTip(Text::tr("Rows that start outside the work come in on an arc, so that the chip is thin when an edge leaves the work. It is gentler for inserts. Only where nothing stands around the area."));
    auto* evenFeed = tick(Text::tr("Feed follows the chip in small steps"), m.evenFeed, "evenFeed");
    evenFeed->setToolTip(Text::tr("Without this the feed is lowered in three steps where more of the tool cuts. Small steps are closer to the right feed, and give a longer program."));
    auto* backToo = tick(Text::tr("Cut both ways from an open side"), m.bothWays, "cutBothWays");
    backToo->setToolTip(Text::tr("Every other layer from an open side is cut on the way back, so about half of the moves in the air are gone. Those cuts are conventional milling."));
    auto* circles = tick(Text::tr("Circles in narrow slots"), m.circles, "circles");
    circles->setToolTip(Text::tr("A slot less than twice as wide as the tool is opened in circles that move along its middle. Where nothing is cut, the tool goes as quickly as on the way back."));
    auto* holderClear = tick(Text::tr("Keep the holder clear of the work"), m.holderClear, "holderClear");
    holderClear->setToolTip(Text::tr("Where the holder would hit what stands beside, the tool stays that much away from the walls. What is left there has to be taken with a longer tool."));
    backFeed->setSpecialValueText(Text::tr("as the others"));
    ringRadius->setSpecialValueText(Text::tr("sharp"));
    stayDown->setSpecialValueText(Text::tr("always down"));
    entryRpm->setSpecialValueText(Text::tr("no change"));
    auto* feedRows = group(one, Text::tr("Feed where the cut is different"), "feedBox");
    feedRows->addRow(Text::tr("In a full cut"), slotFeed);
    feedRows->addRow(Text::tr("In corners"), cornerFeed);
    feedRows->addRow(evenFeed);
    feedRows->addRow(backToo);
    feedRows->addRow(Text::tr("Feed in those cuts"), backFeed);
    feedRows->addRow(Text::tr("On the steps up"), stepFeed);
    feedRows->addRow(Text::tr("Lowest step"), leastStep);
    auto* wayRows = group(one, Text::tr("Way of the tool"), "cornerBox");
    wayRows->addRow(Text::tr("Radius in the corners"), ringRadius);
    wayRows->addRow(rollIn);
    wayRows->addRow(circles);
    wayRows->addRow(Text::tr("Longest way back down in the cut"), stayDown);
    wayRows->addRow(holderClear);
    auto* downRows = group(one, Text::tr("The way down"), "downBox");
    downRows->addRow(Text::tr("Higher start for the first cut"), firstMore);
    downRows->addRow(Text::tr("Speed in the spiral"), entryRpm);
    downRows->addRow(Text::tr("Wait after it"), entryDwell);
    one->addStretch(1);
    for (QWidget* b : std::initializer_list<QWidget*>{slotFeed, cornerFeed}) feedRows->setRowVisible(b, !dynamic);
    for (QWidget* b : std::initializer_list<QWidget*>{evenFeed, backToo, backFeed}) feedRows->setRowVisible(b, dynamic);
    for (QWidget* b : std::initializer_list<QWidget*>{ringRadius, rollIn}) wayRows->setRowVisible(b, !dynamic);
    for (QWidget* b : std::initializer_list<QWidget*>{circles, stayDown}) wayRows->setRowVisible(b, dynamic);
    auto* cutBox = named(new QGroupBox(Text::tr("In the cut")), "cutBox");
    auto* cutRows = new QVBoxLayout(cutBox);
    auto *cutSays = named(new QLabel, "cutSays"), *cutHint = named(new QLabel, "cutHint");
    for (QLabel* l : {cutSays, cutHint}) { l->setWordWrap(true); l->setTextInteractionFlags(Qt::TextSelectableByMouse); cutRows->addWidget(l); }
    setLook(cutHint, "dim");
    two->addWidget(cutBox);
    auto* fastBox = named(new QGroupBox(Text::tr("High feed")), "fastBox");
    auto* fastRows = new QVBoxLayout(fastBox);
    auto* fastSays = named(new QLabel, "fastSays");
    fastSays->setWordWrap(true);
    auto* useFast = named(new QPushButton(Text::tr("Use this depth and feed")), "useFast");
    fastRows->addWidget(fastSays);
    fastRows->addWidget(useFast);
    two->addWidget(fastBox);
    auto* suits = named(new QLabel(dynamic ? Text::tr("Dynamic is for solid end mills with long edges: as deep as the edges reach, and 5 to 15 % of the diameter to the side. The heat goes out with the chip, and the whole edge wears. For shallow places, face mills and high feed cutters, Rough is better.")
        : Text::tr("Rough is for wide cuts that are not deep: face mills, shoulder mills and high feed cutters, with 50 to 75 % of the diameter to the side. When an end mill can cut deeper than its own diameter, Dynamic usually takes more and is gentler to the tool.")), "suits");
    suits->setWordWrap(true);
    setLook(suits, "dim");
    two->addWidget(suits);
    two->addStretch(1);

    const FormPage rotation = rotationPage(op, machine, [=] { Operation n = op; if (const auto& made = worked.made()) n = *made; head.read(n); return n; });
    const SpeedPage data = speedPage(op, head.toolNow, machine, material, coolantRows, [] { return false; }, true, at.kept);

    const auto read = [=] {
        Operation n = op;
        head.read(n);
        rotation.read(n);
        data.read(n);
        n.depth = depth->value(); n.depthOfCut = step->value(); n.clearance = clear->value(); n.finishStock = stock->value();
        if (!dynamic) { n.entry = lead[0].read(); n.exit = lead[1].read(); }
        Milling& o = n.mill;
        o.area = static_cast<RoughArea>(area->currentIndex());
        o.way = static_cast<RoughWay>(way->currentIndex());
        o.entry = static_cast<RoughEntry>(entry->currentData().toInt());
        const bool model = o.area == RoughArea::Model;
        o.height = !model ? static_cast<MillTop>(height->currentIndex()) : heights->currentIndex() ? MillTop::Own : MillTop::Auto;
        o.climb = climb->currentIndex() == 0;
        o.top = top->value(); o.above = above->value(); o.lastCut = last->value(); o.floorStock = floor->value();
        o.depths = model && !heights->currentIndex() ? std::vector<double>{} : depths->lengths();
        o.stepUp = up->value(); o.border = static_cast<BorderAt>(border->currentIndex()); o.leftOver = more->value();
        if (!model) o.onlyLeft = now->isChecked();
        worked.read(n);
        if (!o.depths.empty()) n.depth = o.depths.back() + o.floorStock;
        o.sideStep = beside->value(); o.rowAngle = angle->value(); o.overlap = past->value(); o.openEdges = edges->isChecked();
        o.spiralDiameter = spiral->value(); o.rampAngle = ramp->value(); o.holeX = hx->value(); o.holeY = hy->value();
        o.before = rest->isChecked() && !model && !o.onlyLeft ? before->value() : 0; o.beforeStock = beforeStock->value();
        o.minRadius = radius->value(); o.lift = lift->value(); o.linkFeed = between->value();
        if (dynamic) n.thinChips = thin->isChecked();
        o.slotFeed = slotFeed->value(); o.cornerFeed = cornerFeed->value(); o.stepFeed = stepFeed->value(); o.leastStep = leastStep->value(); o.ringRadius = ringRadius->value();
        o.rollIn = rollIn->isChecked(); o.evenFeed = evenFeed->isChecked(); o.bothWays = backToo->isChecked(); o.backFeed = backFeed->value(); o.circles = circles->isChecked(); o.holderClear = holderClear->isChecked();
        o.stayDown = stayDown->value(); o.entryRpm = entryRpm->value(); o.entryDwell = entryDwell->value(); o.firstMore = firstMore->value();
        return n;
    };
    const auto look = [=] {
        const Operation n = read();
        const Tool k = head.toolNow();
        const bool model = n.mill.area == RoughArea::Model, heightsTyped = !model || n.mill.height == MillTop::Own;
        const bool own = !n.mill.depths.empty(), inRows = n.mill.way == RoughWay::Rows || n.mill.way == RoughWay::OneWay, drilled = n.mill.entry == RoughEntry::Hole;
        depth->setEnabled(!own && !worked.counts());
        step->setEnabled(!own);
        last->setEnabled(!own);
        floor->setEnabled(!own);
        top->setEnabled(n.mill.height == MillTop::Own);
        angle->setEnabled(inRows);
        climb->setEnabled(dynamic || (n.mill.way != RoughWay::Rows && n.mill.way != RoughWay::Plunge));
        spiral->setEnabled(n.mill.entry == RoughEntry::Auto || n.mill.entry == RoughEntry::Spiral);
        ramp->setEnabled(n.mill.entry != RoughEntry::Straight);
        for (QWidget* b : std::initializer_list<QWidget*>{hx, hy, fetch}) df->setRowVisible(b, drilled);
        df->setRowVisible(hole, drilled && !hole->text().isEmpty());
        for (QWidget* b : std::initializer_list<QWidget*>{top, above, depth, depths}) f->setRowVisible(b, heightsTyped);
        f->setRowVisible(height, !model);
        for (QWidget* b : std::initializer_list<QWidget*>{heights, up, border}) f->setRowVisible(b, model);
        cf->setRowVisible(edges, !model);
        for (QWidget* b : std::initializer_list<QWidget*>{rest, before, beforeStock, now}) rf->setRowVisible(b, !model);
        rf->setRowVisible(always, model);
        for (QWidget* b : std::initializer_list<QWidget*>{stepFeed, leastStep}) feedRows->setRowVisible(b, model);
        backFeed->setEnabled(n.mill.bothWays);
        rollIn->setEnabled(inRows);
        ringRadius->setEnabled(n.mill.way != RoughWay::Plunge);
        entryDwell->setEnabled(n.mill.entryRpm > 0);
        for (QWidget* b : {slotFeed, cornerFeed}) b->setEnabled(n.mill.way != RoughWay::Plunge);
        // What the cut takes, worked out from the numbers.
        {
            const double d = k.largest(), ae = std::min(n.mill.sideStep, d), ap = heightsTyped && !millLevels(n, k).empty() && !own ? std::min(n.depthOfCut, n.depth) : n.depthOfCut;
            const double thinner = dynamic && n.thinChips ? thinChipFactor(ae, d) : 1, feed = n.mill.feed * thinner, each = feed / std::max(1.0, n.rpm) / std::max(1, k.mill.teeth);
            const double angle = degrees(std::acos(std::clamp(1 - 2 * ae / d, -1.0, 1.0))), lead = k.mill.form == MillForm::Face ? std::sin(radians(std::clamp(k.mill.angle, 5.0, 90.0))) : 1;
            const double most = each * (angle >= 90 ? 1 : std::sin(radians(angle))) * lead, mean = each * lead * 2 * ae / d / std::max(0.01, radians(angle)), rate = ap * ae * feed / 1000;
            const double force = materials()[static_cast<std::size_t>(std::clamp(material, 0, 9))].force * std::pow(std::clamp(mean, 0.01, 1.0), -0.25);
            cutSays->setText(Text::tr("Angle of the tool in the cut: %1°\nThickest chip: %2 mm\nRemoved: %3 cm³ in a minute\nPower: about %4 kW").arg(num(angle, 0), QString::number(most, 'f', 3), num(rate, rate < 10 ? 1 : 0), QString::number(rate * force / 60000, 'f', rate * force < 600000 ? 1 : 0)));
            cutHint->setText(Text::tr("For %1, along a straight line with a sharp tool. The power is an estimate, and the spindle needs some more.").arg(materials()[static_cast<std::size_t>(std::clamp(material, 0, 9))].name));
            // A small lead angle makes the chip thin, so the feed can go up by 1 / sin.
            const double lean = k.mill.form == MillForm::HighFeed ? 15 : k.mill.form == MillForm::Face && k.mill.angle < 35 ? k.mill.angle : 0;
            fastBox->setVisible(!dynamic && lean > 0);
            if (lean > 0) fastSays->setText(Text::tr("The edges lean %1° from level, so the chip is only %2 % of the feed for each tooth. Cut no deeper than %3, and %4 mm for each tooth gives a chip as thick as %5 mm does on a square edge. The force goes up along the tool, which is good for a long one.").arg(num(lean, 0), num(100 * std::sin(radians(lean)), 0), lenUnit(k.mill.cut), QString::number(0.15 / std::sin(radians(lean)), 'f', 2), QStringLiteral("0.15")));
        }
        rest->setEnabled(!now->isChecked());
        before->setEnabled(n.mill.before > 0);
        beforeStock->setEnabled(n.mill.before > 0);
        more->setEnabled(model || n.mill.onlyLeft);
        picture->set(n, k);
        beside2->same(*picture);
        QString line;
        if (heightsTyped) {
            Operation cut = n; // with the depth that it gets
            if (worked.counts()) cut.depth = depth->value();
            const std::vector<double> levels = millLevels(cut, k);
            line = Text::tr("%n depths, %1 for the first one.", nullptr, static_cast<int>(levels.size())).arg(lenUnit(levels.front() + n.mill.above)) + " ";
        } else line = Text::tr("The heights come from the stock and the model.") + " ";
        line += Text::tr("%1 rpm, %2 mm/min.").arg(num(n.rpm, 0), num(n.mill.feed, 0)) + " ";
        if (model && n.mill.stepUp <= 0) line += Text::tr("Without steps, what leans is left as it stands between the cuts.") + " ";
        line += Text::tr("The stepover is %1 % of the tool.").arg(QString::number(100 * n.mill.sideStep / std::max(0.001, k.largest()), 'f', 0));
        if (dynamic && picture->path().engagementLimit > 0) line += " " + Text::tr("The cut takes %1° of the tool along a straight wall.").arg(QString::number(picture->path().engagementLimit, 'f', 0));
        if (dynamic && n.thinChips) line += " " + Text::tr("The feed is raised to %1 mm/min for the thin chips.").arg(QString::number(std::round(n.mill.feed * thinChipFactor(n.mill.sideStep, k.largest())), 'f', 0));
        const bool ramps = n.mill.entry != RoughEntry::Straight && !drilled;
        const QString steep = ramps ? rampText(k, n.mill.rampAngle) : QString();
        warns->setText(steep);
        warns->setVisible(!steep.isEmpty());
        QString more2;
        if (n.mill.height == MillTop::Auto && !model) more2 = (worked.counts() ? Text::tr("The depth is from the surface of the stock to the selected place.") : Text::tr("For a face on a model and for the whole stock, the depth is worked out from the stock.")) + " ";
        if (model && !op.mill.faces.empty()) line += " " + Text::tr("It was made on %n faces.", nullptr, static_cast<int>(op.mill.faces.size()));
        says->setText(line);
        help->setText(more2 + (model ? Text::tr("Select a model, or only the faces on it that are to be milled. The tool stays clear of the rest of the model too. Closed geometry or edges on the model make a border around the work.") : n.mill.area == RoughArea::Face ? Text::tr("Select closed shapes or faces, or nothing to take the whole stock.") : Text::tr("Select closed shapes: connected geometry, or faces and edges on a model. Sides marked as Air are open. A shape inside another is an island.")));
    };
    // The example takes a moment when there are many cuts, so it waits until the typing has stopped.
    auto* wait = new QTimer(w);
    wait->setSingleShot(true);
    wait->setInterval(200);
    QObject::connect(wait, &QTimer::timeout, w, look);
    const auto later = [=] { if (dynamic) wait->start(); else look(); };
    const auto ask = [=] { worked.ask(read()); look(); };
    const auto tell = [=] {
        const double d = head.toolNow().largest();
        const bool tight = *wide > 0 && *wide <= d;
        setLook(hole, tight ? "warning" : "dim");
        hole->setText(*wide <= 0 ? QString() : tight ? Text::tr("The hole is ⌀%1 and the tool is ⌀%2, so it does not go down in it.").arg(len(*wide), len(d)) : Text::tr("The hole is ⌀%1, and the tool is ⌀%2.").arg(len(*wide), len(d)));
    };
    QObject::connect(fetch, &QPushButton::clicked, w, [=] {
        const Operation n = read();
        const auto groups = at.pick ? at.pick(n.side) : std::unexpected(QString());
        QString why = groups ? Text::tr("Select one hole.") : groups.error();
        const HoleGroup* g = groups && groups->size() == 1 && groups->front().holes.size() == 1 ? &groups->front() : nullptr;
        if (g && g->plane != MillPlane::Front) { g = nullptr; why = Text::tr("Only a hole in the front can be fetched. Type the place of this one."); }
        if (!g) { setLook(hole, "warning"); hole->setText(why); look(); return; }
        *wide = g->diameter;
        hx->setValue(g->holes[0].x);
        hy->setValue(g->holes[0].y);
        tell();
        look();
    });
    for (auto* b : {hx, hy}) QObject::connect(b, &QDoubleSpinBox::valueChanged, w, [=] { if (b->hasFocus()) { *wide = 0; tell(); look(); } }); // typed is another place
    QObject::connect(useFast, &QPushButton::clicked, w, [=] {
        const Tool k = head.toolNow();
        const double lean = k.mill.form == MillForm::HighFeed ? 15 : std::clamp(k.mill.angle, 5.0, 90.0);
        step->setValue(k.mill.cut);
        if (auto* each = data.widget->findChild<QDoubleSpinBox*>("toothFeed")) each->setValue(0.15 / std::sin(radians(lean)));
        look();
    });
    for (auto* b : {slotFeed, cornerFeed, stepFeed, leastStep, ringRadius, backFeed, stayDown, entryRpm, entryDwell, firstMore}) QObject::connect(b, &QDoubleSpinBox::valueChanged, w, later);
    for (auto* b : {rollIn, evenFeed, backToo, circles, holderClear}) QObject::connect(b, &QCheckBox::toggled, w, later);
    for (auto* b : {above, depth, step, last, floor, stock, beside, angle, past, spiral, ramp, before, beforeStock, radius, lift, between, up, more}) QObject::connect(b, &QDoubleSpinBox::valueChanged, w, later);
    for (auto* b : {area, height, heights, head.aim.plane}) if (b) QObject::connect(b, &QComboBox::currentIndexChanged, w, ask); // these change what is shown
    for (auto* b : {head.aim.tilt, head.aim.angle}) if (b) QObject::connect(b, &QDoubleSpinBox::valueChanged, w, ask);
    QObject::connect(tabs, &QTabWidget::currentChanged, w, later); // the speed is on another of them
    for (auto* b : {way, climb, entry, border}) QObject::connect(b, &QComboBox::currentIndexChanged, w, later);
    for (auto* b : {edges, rest, now, thin, lead[0].on, lead[1].on}) QObject::connect(b, &QCheckBox::toggled, w, later);
    for (const LeadRow& l : lead) for (auto* b : {l.radius, l.angle, l.length}) QObject::connect(b, &QDoubleSpinBox::valueChanged, w, later);
    QObject::connect(depths, &QLineEdit::editingFinished, w, ask);
    QObject::connect(head.tool, &QComboBox::activated, w, [=, last = head.tool->currentIndex()](int i) mutable {
        if (std::exchange(last, i) == i) return;
        Operation n = read();
        fitMillTool(n, head.toolNow(), machine, material);
        step->setValue(n.depthOfCut);
        beside->setValue(n.mill.sideStep);
        ramp->setValue(n.mill.rampAngle);
        up->setValue(n.mill.stepUp);
        area->setCurrentIndex(static_cast<int>(n.mill.area));
        way->setCurrentIndex(static_cast<int>(n.mill.way));
        data.suggest();
        tell();
        ask();
    });
    ask();

    tabs->addTab(first, Text::tr("Area and depth"));
    tabs->addTab(second, Text::tr("Cuts and entry"));
    tabs->addTab(third, Text::tr("Corners and feed"));
    tabs->addTab(rotation.widget, Text::tr("Rotation"));
    tabs->addTab(data.widget, Text::tr("Speed and coolant"));
    explainNumbers(w, op.process);
    Sheet<Operation> sheet{w, [read, op, untouched = read()] { const Operation n = read(); return n == untouched && n.toolId == op.toolId ? op : n; }};
    sheet.again = [=] { data.follow(); worked.ask(read()); later(); }; // the tool and the selection can change while this is open
    return sheet;
}
