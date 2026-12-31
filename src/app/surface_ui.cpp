// The dialog for milling over the surfaces of a model.
#include "core/milling.hpp"
#include "core/relief.hpp"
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
#include <QSignalBlocker>
#include <QTabWidget>
#include <QVBoxLayout>

using namespace nc;

namespace {
struct Text { Q_DECLARE_TR_FUNCTIONS(Dialogs) };
const QString kDeg = QStringLiteral("°");
QDoubleSpinBox* number(double v, double lo, double hi, const QString& unit = QStringLiteral(" mm"), int decimals = 3) { return millNumber(v, lo, hi, unit, decimals); }

// A cut through an example of a surface, with a dot for every line that the tool follows over it.
class SectionPicture : public QWidget {
public:
    SectionPicture() { setMinimumSize(260, 190); }
    void set(const Operation& op, const Tool& tool) { op_ = op; nose_ = Nose::of(tool); update(); }
protected:
    void paintEvent(QPaintEvent*) override {
        const double r = nose_.radius;
        if (r <= 0) return;
        const double wide = 9 * r, k = std::min(width() / wide, height() / (6.2 * r));
        // From a level place down a wall, over a dome, and up a slope.
        const auto surface = [&](double x) {
            const double u = x / r;
            if (u < 1.6) return 3.0 * r;
            if (u < 2.2) return (3.0 - 5.0 * (u - 1.6)) * r;
            if (u < 3.4) return 0.0;
            if (u < 6.0) return std::max(0.0, std::sqrt(std::max(0.0, 2.4 * 2.4 - (u - 4.7) * (u - 4.7))) - 2.017) * 3 * r;
            return (u - 6.0) * 0.55 * r;
        };
        constexpr int n = 900;
        std::array<double, n + 1> tip{};
        const double dx = wide / n;
        for (int i = 0; i <= n; ++i) {
            double z = -1e9;
            for (double d = -r; d <= r; d += r / 60) z = std::max(z, surface(std::clamp(i * dx + d, 0.0, wide)) - nose_.rise(std::abs(d)));
            tip[static_cast<std::size_t>(i)] = z;
        }
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const double low = height() - 0.6 * r * k;
        const auto at = [&](double x, double z) { return QPointF((width() - wide * k) / 2 + x * k, low - z * k); };
        QPolygonF part;
        for (int i = 0; i <= n; ++i) part << at(i * dx, surface(i * dx));
        part << at(wide, -r) << at(0, -r);
        p.setPen(QPen(theme().dim, 1.2));
        p.setBrush(QColor("#8fb4d6"));
        p.drawPolygon(part);
        // The dots of the pattern, and those of the levels
        const Milling& m = op_.mill;
        const auto lean = [&](int i) { const auto a = static_cast<std::size_t>(std::max(0, i - 2)), b = static_cast<std::size_t>(std::min(n, i + 2)); return degrees(std::atan(std::abs(tip[b] - tip[a]) / (static_cast<double>(b - a) * dx))); };
        const bool both = m.surface == SurfaceWork::Both;
        const QColor flat(90, 220, 130), steep(255, 170, 40);
        const auto dot = [&](int i, const QColor& c) { p.setPen(Qt::NoPen); p.setBrush(c); p.drawEllipse(at(i * dx, tip[static_cast<std::size_t>(i)]), 2.1, 2.1); };
        const double side = std::max(m.sideStep, 3.5 / k), down = std::max(op_.depthOfCut, 3.5 / k); // no closer than it can be seen
        if (m.surface != SurfaceWork::Levels) {
            for (double x = 0; x <= wide; x += side) { const int i = static_cast<int>(std::lround(x / dx)); if (const double a = lean(i); a >= m.slopeFrom && a <= (both ? std::min(m.steep, m.slopeTo) : m.slopeTo)) dot(i, flat); }
        }
        if (m.surface != SurfaceWork::Pattern) for (int i = 1; i <= n; ++i) {
            const double a = tip[static_cast<std::size_t>(i - 1)], b = tip[static_cast<std::size_t>(i)], s = lean(i);
            if (std::floor(a / down) != std::floor(b / down) && s >= (both ? std::max(m.steep, m.slopeFrom) : m.slopeFrom) && s <= m.slopeTo) dot(i, steep);
        }
        // The tool, on top of the dome
        const int here = static_cast<int>(std::lround(4.7 * r / dx));
        QPolygonF end;
        for (double d = -r; d <= r + 1e-9; d += r / 40) end << at(here * dx + d, tip[static_cast<std::size_t>(here)] + nose_.rise(std::min(std::abs(d), r)));
        end << at(here * dx + r, 5.6 * r) << at(here * dx - r, 5.6 * r);
        p.setPen(QPen(QColor(240, 190, 60), 1.2));
        p.setBrush(QColor(240, 190, 60, 60));
        p.drawPolygon(end);
    }
private:
    Operation op_;
    Nose nose_;
};
} // namespace

Sheet<Operation> surfaceEditor(const Operation& op, const std::vector<Tool>& tools, const Machine& machine, int material, const CoolantRows& coolantRows) {
    auto* w = new QWidget;
    auto* outer = new QVBoxLayout(w);
    outer->setContentsMargins(0, 0, 0, 0);
    auto* tabs = named(new QTabWidget, "millTabs");
    outer->addWidget(tabs);
    const Milling& m = op.mill;
    const auto tick = [](const QString& text, bool on, const char* name) { auto* b = named(new QCheckBox(text), name); b->setChecked(on); return b; };
    const auto choice = [](const QStringList& items, int now, const char* name) { auto* b = named(new QComboBox, name); b->addItems(items); b->setCurrentIndex(now); return b; };

    // The tool, and how it goes over the surfaces
    auto* first = new QWidget;
    auto* both = new QHBoxLayout(first);
    auto* f = new QFormLayout;
    both->addLayout(f);
    const HeadRows head = headRows(w, f, op, tools, machine);
    auto* method = choice({Text::tr("Levels where it is steep, a pattern on the rest"), Text::tr("A pattern over everything"), Text::tr("Levels everywhere")}, static_cast<int>(m.surface), "surfaceWork");
    auto* way = choice({Text::tr("Rings, from the middle and out"), Text::tr("Rings, from the outside and in"), Text::tr("Rows, back and forth"), Text::tr("Rows, one way")}, static_cast<int>(m.way), "way");
    auto* climb = choice({Text::tr("Climb milling"), Text::tr("Conventional milling")}, m.climb ? 0 : 1, "climb");
    auto *angle = named(takes(number(m.rowAngle, -360, 360, kDeg, 2), Takes::Angle), "rowAngle"), *beside = named(number(m.sideStep, 0.01, 1000), "sideStep"), *down = named(number(op.depthOfCut, 0.01, 1000), "depthOfCut"), *ridge = named(number(0, 0, 100, QStringLiteral(" mm"), 4), "ridge");
    auto *steep = named(takes(number(m.steep, 0.1, 89.9, kDeg, 1), Takes::Angle), "steep"), *over = named(number(m.overlap, 0, 100), "overlap"), *stock = named(number(op.finishStock, 0, 100), "wallStock");
    ridge->setToolTip(Text::tr("Between two lines on a level place, and between two levels on a wall. On a slope of 45° they are up to twice as high. A new height sets both of the distances above."));
    steep->setToolTip(Text::tr("Degrees from level. What leans more than this is milled in levels."));
    over->setToolTip(Text::tr("How far the levels and the pattern go in over each other, so that there is no mark between them."));
    f->addRow(Text::tr("Method"), method);
    f->addRow(Text::tr("Pattern"), way);
    f->addRow(Text::tr("Angle of the rows"), angle);
    f->addRow(Text::tr("Direction"), climb);
    f->addRow(Text::tr("Stepover"), beside);
    f->addRow(Text::tr("Height between the levels"), down);
    f->addRow(Text::tr("Height of the ridges"), ridge);
    f->addRow(Text::tr("Steep from"), steep);
    f->addRow(Text::tr("Over each other"), over);
    f->addRow(Text::tr("Left on the surfaces"), stock);
    auto* column = new QVBoxLayout;
    both->addLayout(column, 1);
    auto* picture = new SectionPicture;
    column->addWidget(picture, 1);
    auto* says = named(new QLabel, "millSays");
    says->setWordWrap(true);
    column->addWidget(says);

    // Where it is done, and the ways on and off
    auto* second = new QWidget;
    auto* halves = new QHBoxLayout(second);
    auto *left = new QVBoxLayout, *right = new QVBoxLayout;
    halves->addLayout(left);
    halves->addLayout(right);
    auto* limits = new QGroupBox(Text::tr("Only a part of the surfaces"));
    auto* lf = new QFormLayout(limits);
    left->addWidget(limits);
    auto* height = choice({Text::tr("All of them"), Text::tr("Between these")}, m.height == MillTop::Own, "height");
    auto *top = named(takes(number(m.top, -5000, 5000), Takes::Z), "top"), *depth = named(takes(number(op.depth, 0.01, 5000), Takes::Length), "millDepth");
    auto *from = named(takes(number(m.slopeFrom, 0, 90, kDeg, 1), Takes::Angle), "slopeFrom"), *to = named(takes(number(m.slopeTo, 0, 90, kDeg, 1), Takes::Angle), "slopeTo");
    auto* border = choice({Text::tr("Inside the shape"), Text::tr("With the centre on the shape"), Text::tr("Past the shape by its radius")}, static_cast<int>(m.border), "border");
    border->setToolTip(Text::tr("Select closed geometry, or edges on the model, together with the model or its faces. The tool then stays there, and a shape inside another is left out."));
    auto* rest = tick(Text::tr("Only where stock is left"), m.onlyLeft, "onlyLeft");
    auto* more = named(number(m.leftOver, 0.01, 100), "leftOver");
    rest->setToolTip(Text::tr("The stock is as it stands after the operations before this one, so corners and steps that a larger tool left are found."));
    lf->addRow(Text::tr("Heights"), height);
    lf->addRow(Text::tr("The highest one"), top);
    lf->addRow(Text::tr("Depth"), depth);
    lf->addRow(Text::tr("Leans from"), from);
    lf->addRow(Text::tr("Leans to"), to);
    lf->addRow(Text::tr("The tool stays"), border);
    lf->addRow(rest);
    lf->addRow(Text::tr("More than"), more);
    left->addStretch(1);
    auto* aim = new QGroupBox(Text::tr("Where the tool comes from"));
    auto* af = new QFormLayout(aim);
    right->addWidget(aim);
    auto* plane = choice({Text::tr("Automatic, from the selection"), Text::tr("The front (B0)"), Text::tr("The side (B90)"), Text::tr("Tilted")}, m.ownAim ? 1 + static_cast<int>(m.plane) : 0, "plane");
    auto *tilt = named(takes(number(m.tilt, 0.001, 89.999, kDeg), Takes::Angle), "tilt"), *c = named(takes(number(m.shapeAngle, -360, 360, kDeg, 4), Takes::Angle), "aimAngle");
    plane->setToolTip(Text::tr("Automatic looks at the selected faces from where most of them can be seen. The whole model is milled from the front. A shape around the work always decides it."));
    tilt->setToolTip(Text::tr("How far the head leans from the front towards the side. On the second spindle the program has 180° minus this."));
    af->addRow(Text::tr("Direction"), plane);
    af->addRow(Text::tr("Tilt from the front (B)"), tilt);
    af->addRow(Text::tr("Angle (C)"), c);
    aim->setVisible(machine.turns());
    auto* leads = new QGroupBox(Text::tr("Entry and exit"));
    auto* ll = new QVBoxLayout(leads);
    const std::array<LeadRow, 2> lead = leadRows(ll, op, Text::tr("Entry"), Text::tr("Exit"), "leadIn", "leadOut");
    auto* about = new QLabel(Text::tr("Arcs that touch the surface: from above on the pattern, and from the side at the levels. They are made smaller where there is no room."));
    about->setWordWrap(true);
    ll->addWidget(about);
    right->addWidget(leads);
    auto* moves = new QGroupBox(Text::tr("Between the cuts"));
    auto* mf = new QFormLayout(moves);
    auto *clear = named(number(op.clearance, 0.1, 500), "clearance"), *between = named(number(m.linkFeed, 1, 100000, Text::tr(" mm/min"), 0), "linkFeed");
    between->setToolTip(Text::tr("Over the work, below the safe height."));
    mf->addRow(Text::tr("Clearance"), clear);
    mf->addRow(Text::tr("Feed between cuts"), between);
    right->addWidget(moves);
    right->addStretch(1);

    const FormPage rotation = rotationPage(op, machine);
    const SpeedPage data = speedPage(op, head.toolNow, machine, material, coolantRows, [] { return false; }, true);

    const auto read = [=] {
        Operation n = op;
        head.read(n);
        rotation.read(n);
        data.read(n);
        n.depthOfCut = down->value(); n.finishStock = stock->value(); n.depth = depth->value(); n.clearance = clear->value();
        n.entry = lead[0].read(); n.exit = lead[1].read();
        Milling& o = n.mill;
        o.surface = static_cast<SurfaceWork>(method->currentIndex());
        o.way = static_cast<RoughWay>(way->currentIndex());
        o.border = static_cast<BorderAt>(border->currentIndex());
        o.height = height->currentIndex() ? MillTop::Own : MillTop::Auto;
        o.climb = climb->currentIndex() == 0;
        o.rowAngle = angle->value(); o.sideStep = beside->value(); o.steep = steep->value(); o.overlap = over->value();
        o.top = top->value(); o.slopeFrom = from->value(); o.slopeTo = to->value(); o.onlyLeft = rest->isChecked(); o.leftOver = more->value(); o.linkFeed = between->value();
        o.ownAim = machine.turns() && plane->currentIndex() > 0;
        if (o.ownAim) { o.plane = static_cast<MillPlane>(plane->currentIndex() - 1); o.tilt = tilt->value(); o.shapeAngle = o.plane == MillPlane::Front ? 0 : c->value(); }
        return n;
    };
    const auto ridges = [=](const Tool& t) { const QSignalBlocker quiet(ridge); ridge->setValue(cuspHeight(t, method->currentIndex() == 2 ? down->value() : beside->value(), true)); };
    const auto look = [=] {
        const Operation n = read();
        const Tool t = head.toolNow();
        const bool pattern = n.mill.surface != SurfaceWork::Levels, levels = n.mill.surface != SurfaceWork::Pattern, rows = n.mill.way == RoughWay::Rows || n.mill.way == RoughWay::OneWay, round = Nose::of(t).corner > 0;
        f->setRowVisible(way, pattern);
        f->setRowVisible(angle, pattern && rows);
        f->setRowVisible(beside, pattern);
        f->setRowVisible(down, levels);
        f->setRowVisible(steep, pattern && levels);
        f->setRowVisible(over, pattern && levels);
        f->setRowVisible(ridge, round);
        climb->setEnabled(levels || n.mill.way != RoughWay::Rows);
        const bool own = n.mill.height == MillTop::Own;
        lf->setRowVisible(top, own);
        lf->setRowVisible(depth, own);
        more->setEnabled(n.mill.onlyLeft);
        const int aimed = plane->currentIndex();
        af->setRowVisible(tilt, aimed == 3);
        af->setRowVisible(c, aimed >= 2);
        picture->set(n, t);
        QStringList l;
        if (!round) l << Text::tr("A sharp corner leaves steps where the surface leans. A ball nose or a corner radius makes it smoother.");
        if (!op.mill.faces.empty()) l << Text::tr("It was made on %n faces.", nullptr, static_cast<int>(op.mill.faces.size()));
        l << Text::tr("Select a model, or only the faces on it that are to be milled. The tool stays clear of the rest of the model too. Closed geometry or edges on the model make a border around the work.");
        says->setText(l.join(" "));
    };
    for (auto* b : {angle, beside, down, steep, over, stock, top, depth, from, to, more, tilt, c, clear, between}) QObject::connect(b, &QDoubleSpinBox::valueChanged, w, look);
    for (auto* b : {beside, down}) QObject::connect(b, &QDoubleSpinBox::valueChanged, w, [=] { ridges(head.toolNow()); });
    QObject::connect(ridge, &QDoubleSpinBox::valueChanged, w, [=](double v) {
        const double step = std::max(0.01, std::floor(cuspStep(head.toolNow(), v, true) * 1000) / 1000);
        { const QSignalBlocker a(beside), b(down); beside->setValue(step); down->setValue(step); }
        look();
    });
    for (auto* b : {method, way, climb, height, border, plane}) QObject::connect(b, &QComboBox::currentIndexChanged, w, look);
    QObject::connect(method, &QComboBox::currentIndexChanged, w, [=] { ridges(head.toolNow()); });
    QObject::connect(rest, &QCheckBox::toggled, w, look);
    QObject::connect(head.tool, &QComboBox::activated, w, [=] {
        Operation n = read();
        fitMillTool(n, head.toolNow(), machine, material);
        beside->setValue(n.mill.sideStep);
        down->setValue(n.depthOfCut);
        data.suggest();
        ridges(head.toolNow());
        look();
    });
    ridges(head.toolNow());
    look();

    tabs->addTab(first, Text::tr("Surfaces"));
    tabs->addTab(second, Text::tr("Limits and entry"));
    tabs->addTab(rotation.widget, Text::tr("Rotation"));
    tabs->addTab(data.widget, Text::tr("Speed and coolant"));
    return {w, [read, op, untouched = read()] { const Operation n = read(); return n == untouched && n.toolId == op.toolId ? op : n; }};
}
