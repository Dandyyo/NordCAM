// The dialog for milling along a shape.
#include "core/milling.hpp"
#include "mill_form.hpp"
#include "theme.hpp"
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QRegularExpression>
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
    double stock{0}, floor{0}, radius{5}, step{0};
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
        const double k = std::min((width() - 90) / std::max(1.0, wide * 1.25), (height() - 40) / std::max(1.0, deep * 1.15));
        const double x0 = 64, y0 = 22; // the drawn wall and the surface
        const auto at = [&](double x, double z) { return QPointF(x0 + x * k, y0 + z * k); };
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#8fb4d6"));
        p.drawRect(QRectF(QPointF(0, y0), QPointF(width(), height())));
        p.setBrush(palette().window());
        const double left = onLine ? 0 : stock;
        p.drawRect(QRectF(at(left, 0) - QPointF(0, y0), at(onLine ? 2 * radius : wide, levels.back())));
        QPen lines(QColor("#1f6fd0"), 1.2);
        p.setPen(lines);
        double before = 0;
        for (const double z : levels) {
            if (spiral) p.drawLine(at(left, before), at(onLine ? 2 * radius : wide, z)); else p.drawLine(at(left, z), at(onLine ? 2 * radius : wide, z));
            before = z;
        }
        if (!onLine) for (int i = 1; i < cuts; ++i) p.drawLine(at(stock + i * step, 0), at(stock + i * step, levels.back()));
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
        const double above = 0.6 * tip, flat = std::max(0.0, radius - below * slope), wide = radius + (tip + above) * slope + flat;
        const double k = std::min((width() - 60) / std::max(0.1, wide + 2 * chamfer), (height() - 20) / std::max(0.1, 2.4 * tip));
        const double x0 = 40 + 2 * chamfer * k, y0 = 10 + above * k;
        const auto at = [&](double x, double z) { return QPointF(x0 + x * k, y0 + z * k); };
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#8fb4d6"));
        p.drawPolygon(QPolygonF{QPointF(0, y0), at(-chamfer, 0), at(0, high), QPointF(x0, height()), QPointF(0, height())});
        p.setBrush(QColor(230, 180, 60, 110));
        p.setPen(QPen(theme().dim, 1));
        const double edge = radius - flat, top = edge + (tip + above) * slope - edge;
        p.drawPolygon(QPolygonF{at(radius - flat - top, -above), at(radius - flat, tip), at(radius + flat, tip), at(radius + flat + top, -above)});
        p.setPen(QPen(theme().dim, 1, Qt::DashDotLine));
        p.drawLine(at(radius, -above), at(radius, tip * 1.25));
        p.setPen(QPen(theme().accent, 2));
        p.drawLine(at(-chamfer, 0), at(0, high));
    }
};
} // namespace

Sheet<Operation> contourEditor(const Operation& op, const std::vector<Tool>& tools, const Machine& machine, int material, const CoolantRows& coolantRows) {
    auto* w = new QWidget;
    auto* outer = new QVBoxLayout(w);
    outer->setContentsMargins(0, 0, 0, 0);
    auto* tabs = named(new QTabWidget, "millTabs");
    outer->addWidget(tabs);
    const Milling& m = op.mill;
    const auto count = [](int v, int lo, int hi, const char* name) { auto* b = named(new QSpinBox, name); b->setRange(lo, hi); b->setValue(v); return b; };
    const auto tick = [](const QString& text, bool on, const char* name) { auto* b = named(new QCheckBox(text), name); b->setChecked(on); return b; };
    const auto choice = [](const QStringList& items, int now, const char* name) { auto* b = named(new QComboBox, name); b->addItems(items); b->setCurrentIndex(now); return b; };

    // The tool, the side and the depths
    auto* first = new QWidget;
    auto* both = new QHBoxLayout(first);
    auto* f = new QFormLayout;
    both->addLayout(f);
    const HeadRows head = headRows(w, f, op, tools, machine);
    auto* side = choice({Text::tr("Outside, or right of an open line"), Text::tr("On the line"), Text::tr("Inside, or left of an open line")}, op.onLine ? 1 : op.within ? 2 : 0, "millSide");
    auto* way = choice({Text::tr("Climb milling"), Text::tr("Conventional milling")}, m.climb ? 0 : 1, "climb");
    auto* height = choice({Text::tr("On the surface"), Text::tr("At the bottom of the cut"), Text::tr("Somewhere else")}, static_cast<int>(m.height), "height");
    auto *top = named(takes(number(m.top, -5000, 5000), Takes::Z), "top"), *depth = named(takes(number(op.depth, 0.01, 5000), Takes::Length), "millDepth"), *step = named(number(op.depthOfCut, 0.01, 1000), "depthOfCut"), *last = named(number(m.lastCut, 0, 1000), "lastCut"), *floor = named(number(m.floorStock, 0, 1000), "floorStock");
    QStringList typed;
    for (const double d : m.depths) typed << len(d);
    auto* depths = named(new QLineEdit(typed.join("; ")), "depths");
    depths->setPlaceholderText(Text::tr("shared evenly"));
    depths->setToolTip(Text::tr("Your own depths from the surface, with a semicolon between them, such as 5; 9; 12. The last one is the bottom."));
    auto* spiral = tick(Text::tr("Down in a spiral all the way round, and once more at the bottom"), m.spiral, "spiral");
    auto *chamfer = named(number(m.chamfer, 0, 100), "chamfer"), *below = named(number(m.chamferBelow, 0, 100), "chamferBelow");
    below->setToolTip(Text::tr("How far the tip goes under the chamfer. It moves the cut up along the edge, away from the tip."));
    last->setToolTip(Text::tr("0 makes it as deep as the others."));
    f->addRow(Text::tr("Side of the shape"), side);
    f->addRow(Text::tr("Direction"), way);
    f->addRow(Text::tr("The shape lies"), height);
    f->addRow(m.plane == MillPlane::Around ? Text::tr("Surface, from the centre") : Text::tr("Surface, Z"), top);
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
    auto* says = named(new QLabel, "millSays");
    says->setWordWrap(true);
    column->addWidget(says);

    // The wall, and the way in and out
    auto* second = new QWidget;
    auto* rows = new QHBoxLayout(second);
    auto* wall = new QGroupBox(Text::tr("Wall"));
    auto* wf = new QFormLayout(wall);
    rows->addWidget(wall);
    auto *cuts = count(m.sideCuts, 1, 200, "sideCuts"), *nulls = count(m.nullCuts, 0, 50, "nullCuts");
    auto *apart = named(number(m.sideStep, 0.001, 1000), "sideStep"), *stock = named(number(op.finishStock, 0, 1000), "wallStock"), *over = named(number(m.overlap, 0, 1000), "overlap");
    nulls->setToolTip(Text::tr("Extra rounds at the finished measure, without a new infeed."));
    auto* corners = choice({Text::tr("Rolls around them"), Text::tr("Runs out to a point")}, m.roundCorners ? 0 : 1, "corners");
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
    auto* t = new QGridLayout;
    right->addLayout(t);
    const QStringList heads{Text::tr("Radius"), Text::tr("Angle"), Text::tr("Line")};
    for (int i = 0; i < 3; ++i) t->addWidget(new QLabel(heads[i]), 0, i + 1);
    struct LeadRow { QCheckBox* on; QDoubleSpinBox *radius, *angle, *length; [[nodiscard]] Lead read() const { return {on->isChecked(), radius->value(), angle->value(), length->value()}; } };
    std::array<LeadRow, 2> lead;
    for (const int i : {0, 1}) {
        const Lead& l = i ? op.exit : op.entry;
        const QByteArray name = i ? "exit" : "entry";
        LeadRow& r = lead[static_cast<std::size_t>(i)];
        r = {tick(i ? Text::tr("Own exit") : Text::tr("Own entry"), l.on, name), named(takes(number(l.radius, 0, 500), Takes::Radius), name + "Radius"), named(number(l.angle, 0, 180, QStringLiteral("°"), 1), name + "Angle"), named(number(l.length, 0, 500), name + "Line")};
        t->addWidget(r.on, i + 1, 0);
        int c = 1;
        for (auto* b : {r.radius, r.angle, r.length}) { t->addWidget(b, i + 1, c++); b->setEnabled(l.on); QObject::connect(r.on, &QCheckBox::toggled, b, &QWidget::setEnabled); }
    }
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
    right->addStretch(1);

    const FormPage rotation = rotationPage(op, machine);
    const SpeedPage data = speedPage(op, head.toolNow, machine, material, coolantRows, [] { return false; }, true);

    const auto list = [=] {
        std::vector<double> out;
        for (const QString& s : depths->text().split(QRegularExpression(QStringLiteral("[;\\s]+")), Qt::SkipEmptyParts)) { bool ok = false; const double v = QString(s).replace(',', '.').toDouble(&ok); if (ok) out.push_back(typedLength(v)); }
        return out;
    };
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
        o.top = top->value();
        o.lastCut = last->value(); o.floorStock = floor->value(); o.depths = list(); o.spiral = spiral->isChecked();
        if (!o.depths.empty() && !o.spiral) n.depth = o.depths.back() + o.floorStock;
        o.sideCuts = cuts->value(); o.sideStep = apart->value(); o.nullCuts = nulls->value(); o.overlap = over->value();
        o.roundCorners = corners->currentIndex() == 0; o.innerFeed = inner->isChecked(); o.compensation = comp->isChecked();
        o.ramp = ramp->isChecked(); o.rampAngle = angle->value(); o.chamfer = chamfer->value(); o.chamferBelow = below->value();
        return n;
    };
    const auto look = [=] {
        const Operation n = read();
        const Tool k = head.toolNow();
        const bool bevel = k.milling() && k.mill.form == MillForm::Chamfer, own = !list().empty() && !n.mill.spiral, flat = bevel && n.mill.chamfer > 0;
        f->setRowVisible(chamfer, bevel);
        f->setRowVisible(below, bevel);
        for (QWidget* x : std::initializer_list<QWidget*>{depth, step, last, depths, floor, spiral}) f->setRowVisible(x, !flat);
        depth->setEnabled(!own);
        step->setEnabled(!own);
        last->setEnabled(!own && !n.mill.spiral);
        depths->setEnabled(!n.mill.spiral);
        top->setEnabled(n.mill.height == MillTop::Own);
        apart->setEnabled(n.mill.sideCuts > 1 && !n.onLine);
        for (QWidget* x : std::initializer_list<QWidget*>{cuts, stock, corners, inner, comp}) x->setEnabled(!n.onLine);
        angle->setEnabled(ramp->isChecked());
        ramp->setEnabled(!n.mill.spiral && !flat);
        picture->levels = millLevels(n, k);
        picture->stock = n.finishStock; picture->floor = n.mill.floorStock; picture->radius = wallRadius(k, n.mill); picture->step = n.mill.sideStep; picture->cuts = n.mill.sideCuts;
        picture->spiral = n.mill.spiral; picture->onLine = n.onLine; picture->chamfer = flat ? n.mill.chamfer : 0; picture->below = n.mill.chamferBelow;
        picture->update();
        QString line;
        if (flat) line = Text::tr("The tip goes %1 down, and the centre is %2 from the shape.").arg(lenUnit(picture->levels.back()), lenUnit(picture->radius));
        else if (n.mill.spiral) line = Text::tr("%1 rounds down, %2 for each.").arg(picture->levels.size()).arg(lenUnit(picture->levels.front()));
        else line = Text::tr("%1 depths, %2 for the first one.").arg(picture->levels.size()).arg(lenUnit(picture->levels.front()));
        says->setText(line + " " + Text::tr("Select the shape in the workspace: connected geometry, or faces and edges of a model. The markers there set the start, the end and the side."));
    };
    for (auto* b : {depth, step, last, floor, chamfer, below, apart, stock}) QObject::connect(b, &QDoubleSpinBox::valueChanged, w, look);
    for (auto* b : {cuts, nulls}) QObject::connect(b, &QSpinBox::valueChanged, w, look);
    for (auto* b : {side, height}) QObject::connect(b, &QComboBox::currentIndexChanged, w, look);
    for (auto* b : {spiral, ramp, comp}) QObject::connect(b, &QCheckBox::toggled, w, look);
    QObject::connect(depths, &QLineEdit::editingFinished, w, look);
    QObject::connect(head.tool, &QComboBox::activated, w, [=] {
        Operation n = read();
        fitMillTool(n, head.toolNow(), machine, material);
        depth->setValue(n.depth);
        step->setValue(n.depthOfCut);
        chamfer->setValue(n.mill.chamfer);
        ramp->setChecked(n.mill.ramp);
        data.suggest();
        look();
    });
    look();

    tabs->addTab(first, Text::tr("Shape and depth"));
    tabs->addTab(second, Text::tr("Wall and entry"));
    tabs->addTab(rotation.widget, Text::tr("Rotation"));
    tabs->addTab(data.widget, Text::tr("Speed and coolant"));
    return {w, [read, op, untouched = read()] { const Operation n = read(); return n == untouched && n.toolId == op.toolId ? op : n; }};
}
