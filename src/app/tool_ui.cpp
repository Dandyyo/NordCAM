// The tool dialog: pick the kind, the insert and the holder from the standard geometries.
#include "dialogs.hpp"
#include "icons.hpp"
#include "measure_picture.hpp"
#include "palette.hpp"
#include "theme.hpp"
#include "units.hpp"
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>
#include <map>
#include <memory>
#include <numeric>
#include <optional>
#include <tuple>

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
QToolButton* choice(const QIcon& icon, const QString& text, const QString& tip, int size = 34) {
    auto* b = new QToolButton;
    b->setIcon(icon);
    b->setIconSize({size, size});
    b->setText(text);
    b->setToolTip(tip);
    b->setCheckable(true);
    b->setAutoRaise(true);
    b->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    b->setFocusPolicy(Qt::NoFocus);
    return b;
}

// The name a tool gets by itself.
std::string ownName(const Tool& t) {
    if (t.milling()) return millName(t);
    if (t.kind == ToolKind::Drill && !t.centre.empty()) return "CENTRE DRILL " + t.centre + len(t.diameter, t.inch).toStdString();
    if (t.kind == ToolKind::Drill) return "D" + len(t.diameter, t.inch).toStdString() + " DRILL";
    if (t.groove()) return (t.facing() ? "FACE GROOVE " : "GROOVE ") + len(t.width, t.inch).toStdString() + (t.inch ? " IN R" : " MM R") + len(t.noseRadius, t.inch).toStdString();
    return insertCode(t);
}
// A holder that suits the shape, when the present one would put the front edge below the axis.
char usualStyle(char shape) {
    switch (shape) {
    case 'D': case 'V': case 'T': case 'K': case 'M': return 'J';
    case 'S': case 'L': return 'R';
    case 'P': return 'T';
    case 'H': case 'O': case 'R': return 'S';
    default: return 'L';
    }
}
bool typicalHolder(const Tool& t) {
    Tool u = t;
    u.fitHolder();
    return u == t && !(t.inside() && t.minHole > 0); // a bar with a measure of its maker is a real one
}
// The corner radius in the way of the ANSI codes, where it is one of those.
QString sixtyFourths(double mm) {
    const int n = static_cast<int>(std::lround(mm / 25.4 * 64)), k = n > 0 ? std::gcd(n, 64) : 1;
    return n > 0 && std::abs(mm - n * 25.4 / 64) < 0.03 * n ? QStringLiteral("%1   R%2/%3").arg(n).arg(n / k).arg(64 / k) : "R" + len(mm, true);
}
QString shortList(const QStringList& all) { return all.size() < 9 ? all.join(", ") : all.mid(0, 7).join(", ") + " … " + all.last(); }
// How deep a groove the bar behind an inside blade has room for; 0 when it is not known.
double barRoom(const Tool& t) { return t.kind == ToolKind::GrooveInside && t.holderWidth > 0 ? std::max(0.0, t.holderOffset - t.holderWidth / 2) : 0; }
int family(const Tool& t) { return t.milling() ? 4 : t.kind == ToolKind::Drill ? 3 : t.groove() ? 2 : t.threading() ? 1 : 0; }
void setKind(Tool& t, ToolKind kind) {
    const int before = family(t);
    const std::string old = ownName(t);
    const bool mine = t.name.empty() || t.name == old, typical = typicalHolder(t);
    const double was = std::floor(barRoom(t) * 2) / 2;
    t.kind = kind;
    const int now = family(t);
    if (now != before) {
        t.insert.clear();
        t.tipFlat = t.toothHeight = t.edgeOffset = t.minHole = 0;
        t.centre.clear();
        if (now == 0) { applyInsertCode(t, t.inside() ? "CCMT 09T308" : "CNMG 120408"); setHolderStyle(t, 'L'); }
        if (now == 1) applyInsertCode(t, t.inside() ? "16IR AG60" : "16ER AG60");
        if (now == 2) { t.width = 3; t.noseRadius = 0.2; t.edgeLength = 20; }
        if (now == 3) { t.noseRadius = 0; t.edgeLength = 60; }
        if (now == 4) { t.diameter = 10; t.bAxis = 0; t.rotation = Rotation::Cw; t.mill = {}; t.setMillForm(MillForm::End); }
    } else if (now == 1 && t.toothHeight > 0) fitThreadInsert(t);
    if (typical || (now != before && t.holderWidth > 0)) t.fitHolder(); // a shank is no use for another kind
    // The usual blade is longer than the bar of an inside tool has room for.
    if (const double room = std::floor(barRoom(t) * 2) / 2; room > 0 && t.edgeLength == 20) t.edgeLength = room;
    else if (t.groove() && !t.inside() && was > 0 && t.edgeLength == was) t.edgeLength = 20;
    if (now != before || mine) if (const std::string n = ownName(t); !n.empty()) t.name = n;
}

// The front edge lies below the axis, so the tool can only go along a face.
bool facesOnly(const Tool& t) { return family(t) == 0 && t.insert != "R" && t.leadAngle + t.tipAngle > 180.5; }

// The tool against the work, with its measures.
class Preview : public MeasurePicture {
public:
    explicit Preview(std::shared_ptr<Tool> t) : tool_(std::move(t)) {
        setMinimumSize(320, 270);
        whole_ = new QToolButton(this);
        whole_->setObjectName("wholeTool");
        whole_->setText(Text::tr("Whole tool"));
        whole_->setToolTip(Text::tr("Whole tool"));
        setBalloon(whole_, Text::tr("Shows the holder too, out to what it is mounted in. The picture also does so while a measure of the holder is typed."));
        whole_->setCheckable(true);
        whole_->setFocusPolicy(Qt::NoFocus);
        connect(whole_, &QToolButton::toggled, this, [this] { update(); });
    }
protected:
    void resizeEvent(QResizeEvent* e) override { MeasurePicture::resizeEvent(e); whole_->adjustSize(); whole_->move(width() - whole_->width() - 8, height() - whole_->height() - 6); }
    void draw(QPainter& p) override {
        const Tool& t = *tool_;
        if (!t.problem().empty()) return;
        const Region shapes = t.outline(), body = t.holderShape();
        const bool whole = !body.empty() && (whole_->isChecked() || lit().startsWith("holder"));
        QRectF area = QRectF(rect()).adjusted(14, 14, -14, -34);
        Box b = *bounds(shapes);
        if (t.onAxis()) {
            const double reach = t.centre.empty() || t.milling() ? t.edgeLength : std::max(t.edgeLength, b.zMax), all = reach + t.holderLength, r = std::max({t.largest(), t.milling() ? t.mill.shank : 0.0, t.centre.empty() ? 0.0 : t.bodyDiameter}) / 2;
            const double wide = whole ? std::max({r, t.holderWidth / 2, t.mountDiameter / 2}) * 1.15 : r * 1.5;
            b = {0, whole ? all + 0.12 * all : reach * 1.22, -wide, wide};
            area.adjust(44, 10, 0, -40); // room for the measures to the left and below
            draw(p, area, shapes, b, true, whole);
            measuresOnAxis(p, View{area, b}, whole, r);
        } else if (whole) {
            for (const Polyline& s : body) for (const Point q : s) if (length(q) < t.holderLength + 30) { b.zMin = std::min(b.zMin, q.z); b.zMax = std::max(b.zMax, q.z); b.xMin = std::min(b.xMin, q.x); b.xMax = std::max(b.xMax, q.x); }
            const Line l = axisOf(t);
            for (const double side : {-1.0, 1.0}) {
                const Point q = l.middle + l.along * (t.holderLength + (t.mountDiameter > 0 ? 25 : 0)) + l.across * (side * std::max(t.holderWidth, t.mountDiameter) / 2);
                b.zMin = std::min(b.zMin, q.z); b.zMax = std::max(b.zMax, q.z); b.xMin = std::min(b.xMin, q.x); b.xMax = std::max(b.xMax, q.x);
            }
            area.adjust(34, 24, -34, -24);
            draw(p, area, shapes, b, true, true);
            measuresOfHolder(p, View{area, b}, l);
        } else {
            const double margin = std::max(b.zMax - b.zMin, b.xMax - b.xMin) * (t.groove() ? 0.2 : 0.3);
            b = {b.zMin - margin, b.zMax + margin, b.xMin - margin, b.xMax + margin};
            if (t.threading() && t.toothHeight > 0) {
                const QRectF left(area.left(), area.top(), area.width() * 0.5, area.height()), right(area.left() + area.width() * 0.54, area.top(), area.width() * 0.46, area.height());
                draw(p, left, shapes, b, true, false);
                const double h = t.toothHeight * 0.75, x = t.inside() ? -h + t.noseRadius : h - t.noseRadius;
                const Box close{-h, h, x - h * 1.4, x + h * 1.4};
                draw(p, right, shapes, close, false, false);
                measuresOfTooth(p, View{left, b}, View{right, close});
            } else {
                draw(p, area, shapes, b, true, false);
                if (t.groove()) measuresOfBlade(p, View{area, b}); else if (!t.threading()) measuresOfInsert(p, View{area, b}, shapes);
            }
        }
        p.setPen(Qt::white);
        p.drawText(rect().adjusted(12, 0, -whole_->width() - 14, -10), Qt::AlignBottom | Qt::AlignLeft | Qt::TextWordWrap, caption());
    }
private:
    struct View {
        QRectF to;
        Box b;
        [[nodiscard]] double k() const { return std::min(to.width() / (b.zMax - b.zMin), to.height() / (b.xMax - b.xMin)); }
        [[nodiscard]] QPointF operator()(Point q) const { return {to.center().x() + (q.z - (b.zMin + b.zMax) / 2) * k(), to.center().y() - (q.x - (b.xMin + b.xMax) / 2) * k()}; }
    };
    struct Line { Point middle, along, across; }; // the centre line of the holder, from beside the tip, as in Tool::holderShape()
    static Line axisOf(const Tool& t) {
        const double a = radians(t.bAxis);
        const Point along{std::cos(a), std::sin(a)}, across = Point{along.x, -along.z} * (!t.inside() && t.bAxis < 45.0 ? -1.0 : 1.0);
        Tool standard = t;
        standard.otherCorner = standard.crossing = false;
        return {standard.tipOffset() + across * t.holderOffset, along, across};
    }
    [[nodiscard]] QString mm(double v) const { return len(v, tool_->inch); }
    [[nodiscard]] QString caption() const {
        const Tool& t = *tool_;
        QStringList notes;
        if (t.milling()) notes << millMeasures(t);
        else if (t.kind == ToolKind::Drill && !t.centre.empty()) notes << QString::fromStdString(t.centre) + " " + mm(t.diameter) + " / " + mm(t.bodyDiameter) << (t.centre == "R" ? "R" + mm(t.flareRadius) : t.centre == "B" ? QStringLiteral("60° + 120°") : QStringLiteral("60°"));
        else if (t.threading()) notes << (t.fullProfile ? "P " + num(t.pitchMax) : "P " + num(t.pitchMin) + "–" + num(t.pitchMax));
        else if (t.kind == ToolKind::Drill) notes << Text::tr("point %1").arg(mm(t.diameter / 2 / std::tan(radians(t.pointAngle / 2))));
        else if (!t.groove() && t.insert != "R") {
            const double front = 180 - t.leadAngle - t.tipAngle; // how far the front edge is above the axis
            if (facesOnly(t)) notes << Text::tr("κ %1° to the face").arg(num(270 - t.tipAngle - t.leadAngle));
            else if (front > 0.05) notes << Text::tr("down into a neck at %1° at most").arg(num(front, 1));
        }
        if (!t.onAxis()) notes << "B" + num(t.bAxis) + kDeg << (t.rotation == Rotation::Cw ? QStringLiteral("M203") : QStringLiteral("M204"));
        return notes.join("  ·  ");
    }
    void draw(QPainter& p, const QRectF& to, const Region& shapes, const Box& b, bool holder, bool whole) {
        const Tool& t = *tool_;
        const View at{to, b};
        const double k = at.k(), wide = 1000;
        const Point tip = t.tipOffset();
        const QColor steel(150, 162, 175), work(96, 122, 150), insert(236, 184, 40), edge(20, 28, 38);
        p.save();
        p.setClipRect(t.onAxis() || whole ? QRectF(rect()).adjusted(6, 6, -6, -6) : to.adjusted(-8, -8, 8, 8));
        const auto outline = [](const Polyline& s, const View& v) { QPolygonF poly; for (const Point q : s) poly << v(q); return poly; };
        if (t.milling()) { // the part lies in front of the tip
            p.setPen(Qt::NoPen);
            p.setBrush(work);
            p.drawRect(QRectF(at({-wide, wide}), at({0, -wide})));
            p.setPen(QPen(edge, 1.5));
            const auto one = [&](const Polyline& s, const QColor& c) { p.setBrush(c); p.drawPolygon(outline(s, at)); };
            for (const Polyline& s : t.holderShape()) one(s, steel.darker(130));
            if (shapes.size() > 1) one(shapes[1], steel);
            one(shapes[0], insert);
            p.setPen(QPen(theme().error, 1.2, Qt::DashDotLine));
            p.drawLine(at({b.zMin, 0}), at({b.zMax, 0}));
            p.restore();
            return;
        }
        // The work: finished to the left of the tip, on the side the tool cuts.
        const double side = t.inside() ? -1.0 : 1.0;
        p.setPen(Qt::NoPen);
        p.setBrush(work);
        if (t.kind == ToolKind::Drill) p.drawRect(QRectF(at({-wide, wide}), at({t.centre.empty() ? t.diameter * 0.35 : t.centreDepth(centreMouthOf(t)), -wide})));
        else if (t.facing()) { p.drawRect(QRectF(at({-wide, wide}), at({0, -wide}))); p.drawRect(QRectF(at({-wide, -t.noseRadius}), at({t.edgeLength * 0.55, -wide}))); p.drawRect(QRectF(at({-wide, wide}), at({t.edgeLength * 0.55, t.width - t.noseRadius}))); }
        else if (t.groove()) {
            const double deep = side * (barRoom(t) > 0 ? std::min(t.edgeLength * 0.55, barRoom(t) * 0.8) : t.edgeLength * 0.55);
            p.drawRect(QRectF(at({-wide, 0}), at({wide, side * -wide})).normalized());
            p.drawRect(QRectF(at({-wide, deep}), at({-t.noseRadius, side * -wide})).normalized());
            p.drawRect(QRectF(at({t.width - t.noseRadius, deep}), at({wide, side * -wide})).normalized());
        }
        else if (t.threading()) p.drawRect(QRectF(at({-wide, side * (t.toothHeight > 0 ? t.toothHeight * 0.8 : 1.0) - side * t.noseRadius}), at({wide, side * -wide})).normalized());
        else if (facesOnly(t)) p.drawRect(QRectF(at({-wide, wide}), at({tip.z, -wide})).normalized());
        else { p.drawRect(QRectF(at({-wide, tip.x}), at({wide, side * -wide})).normalized()); p.drawRect(QRectF(at({-wide, side * t.inscribed * 0.3}), at({tip.z, side * -wide})).normalized()); }
        const auto united = [&](const Region& r) { QPainterPath all; for (const Polyline& s : unite(r, {})) { all.addPolygon(outline(s, at)); all.closeSubpath(); } return all; };
        if (const Region body = t.holderShape(); holder && !body.empty()) {
            p.setBrush(steel);
            p.setPen(QPen(edge, 1.5));
            p.drawPath(united(body));
        } else if (holder) { // only a hint of the shank, behind the insert
            const Box s = *bounds(shapes);
            const double zc = (s.zMin + s.zMax) / 2, xc = (s.xMin + s.xMax) / 2, w = std::max(s.zMax - s.zMin, s.xMax - s.xMin);
            p.setBrush(steel);
            p.setPen(QPen(edge, 1.5));
            if (t.inside() || t.kind == ToolKind::Drill) p.drawRect(QRectF(at({zc, xc + w * 0.42}), at({wide, xc - w * 0.42})).normalized());
            else if (t.facing()) p.drawRect(QRectF(at({zc, s.xMax - 0.1 * t.width}), at({wide, s.xMin + 0.1 * t.width})).normalized());
            else p.drawRect(QRectF(at({t.groove() ? s.zMin + 0.1 * t.width : zc - w * 0.18, wide}), at({t.groove() ? s.zMax - 0.1 * t.width : zc + w * 0.75, xc})).normalized());
        }
        p.setPen(QPen(edge, 1.5));
        p.setBrush(t.kind == ToolKind::Drill ? steel.lighter(115) : insert);
        const QPainterPath all = united(shapes);
        p.drawPath(all);
        if (t.crossing && !t.groove() && !t.threading() && t.kind != ToolKind::Drill) { // the two lines the tool is measured along
            p.setPen(QPen(theme().error, 1.2, Qt::DashLine));
            p.drawLine(at({-wide, tip.x}), at({wide, tip.x}));
            p.drawLine(at({tip.z, -wide}), at({tip.z, wide}));
        }
        if (!t.threading() && t.kind != ToolKind::Drill) { p.setPen(QPen(theme().error, 2)); p.setBrush(Qt::NoBrush); p.drawEllipse(at(tip), 5, 5); } // the corner that is measured
        if (holder && !t.groove() && t.kind != ToolKind::Drill) { p.setPen(QPen(edge, 1.5)); p.setBrush(steel); const double r = t.inscribed * 0.2 * k; p.drawEllipse(at(middleOf(shapes.back())), r, r); }
        p.restore();
    }
    static Point middleOf(const Polyline& s) { Point m{}; for (const Point q : s) m = m + q; return m * (1.0 / static_cast<double>(s.size())); }

    // ---- The measures
    void measuresOfInsert(QPainter& p, const View& at, const Region& shapes) {
        const Tool& t = *tool_;
        const double side = t.inside() ? -1.0 : 1.0, first = 180 - t.leadAngle, second = first - t.tipAngle, r = t.noseRadius;
        const QPointF nose = at({0, 0});
        const auto span = [&](double a, double b) { return side > 0 ? std::pair{a, b} : std::pair{-b, -a}; };
        if (t.insert != "R") {
            const auto [k0, k1] = span(first, 180);
            angle(p, nose, 58, k0, k1, "κ " + num(t.leadAngle) + kDeg, "lead");
            const auto [e0, e1] = span(second, first);
            angle(p, nose, 40, e0, e1, "ε " + num(t.tipAngle) + kDeg, "tip");
            if (lit() == "edge") {
                const Point u{std::cos(radians(first)), side * std::sin(radians(first))}, v{std::cos(radians(second)), side * std::sin(radians(second))}, mid = (u + v) * (1 / length(u + v));
                const Point corner = mid * (-r / std::sin(radians(t.tipAngle / 2)));
                measure(p, at(corner), at(corner + u * t.edgeLength), side * 20, mm(t.edgeLength), "edge");
            }
        }
        const double a = radians(side > 0 ? 235 : 125);
        const QPointF on = nose + QPointF(std::cos(a), -std::sin(a)) * r * at.k();
        pointTo(p, on, on + QPointF(-30, side * 34), "R" + mm(r), "nose");
        if (insertShape(t.insert) && t.inscribed > 0) {
            const QPointF c = at(middleOf(shapes.back()));
            const double ring = t.inscribed / 2 * at.k();
            p.save();
            QPen thin = pen("size");
            thin.setStyle(Qt::DashLine);
            if (lit() != "size") thin.setColor(QColor(20, 28, 38, 150));
            p.setPen(thin);
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(c, ring, ring);
            p.restore();
            pointTo(p, c + QPointF(0.707, -0.707 * side) * ring, c + QPointF(0.707 * ring + 34, -side * (0.707 * ring + 20)), "IC " + mm(t.inscribed), "size");
        }
    }
    void measuresOfBlade(QPainter& p, const View& at) {
        const Tool& t = *tool_;
        const double r = t.noseRadius, side = t.inside() ? -1.0 : 1.0;
        if (t.facing()) {
            measure(p, at({-r, -r}), at({-r, t.width - r}), 20, mm(t.width), "width");
            measure(p, at({-r, t.width - r}), at({t.edgeLength - r, t.width - r}), 16, mm(t.edgeLength), "reach");
            pointTo(p, at({-r * 0.7, -r * 0.7}), at({-r * 0.7, -r * 0.7}) + QPointF(-24, 30), "R" + mm(r), "corner");
            return;
        }
        measure(p, at({-r, -side * r}), at({t.width - r, -side * r}), -side * 20, mm(t.width), "width");
        measure(p, at({t.width - r, -side * r}), at({t.width - r, side * (t.edgeLength - r)}), -side * 22, mm(t.edgeLength), "reach");
        pointTo(p, at({-r * 0.7, -side * r * 0.7}), at({-r * 0.7, -side * r * 0.7}) + QPointF(-40, side * 26), "R" + mm(r), "corner");
    }
    void measuresOfTooth(QPainter& p, const View& all, const View& close) {
        const Tool& t = *tool_;
        const double side = t.inside() ? -1.0 : 1.0, r = t.noseRadius, top = side * (t.toothHeight - r);
        const ThreadShape& f = threadShape(t.threadForm);
        const double one = f.lead, other = f.trail;
        if (side > 0) angle(p, close({0, 0}), 52, 90 - other, 90 + one, num(one + other) + kDeg, "form"); else angle(p, close({0, 0}), 52, -90 - one, -90 + other, num(one + other) + kDeg, "form");
        measure(p, close({-t.toothHeight * 0.68, -side * r}), close({-t.toothHeight * 0.68, top}), side * 4, mm(t.toothHeight), "tooth");
        pointTo(p, close({0, -side * r}), close({0, -side * r}) + QPointF(40, side * 30), t.tipFlat > 0 ? Text::tr("flat %1").arg(mm(t.tipFlat)) : "R" + mm(r), "nose");
        if (t.edgeOffset > 0) measure(p, all({-t.edgeOffset, -side * r}), all({0, -side * r}), -side * 22, mm(t.edgeOffset), "offset");
        if (t.inscribed > 0) { const Region s = t.outline(); const QPointF c = all(middleOf(s.back())); pointTo(p, c, c + QPointF(6, -side * 60), "IC " + mm(t.inscribed), "size"); }
    }
    void measuresOfHolder(QPainter& p, const View& at, const Line& l) {
        const Tool& t = *tool_;
        const double half = t.holderWidth / 2, mount = t.mountDiameter > 0 ? t.mountDiameter / 2 : half;
        const auto on = [&](double along, double across) { return at(l.middle + l.along * along + l.across * across); };
        p.save();
        p.setPen(QPen(theme().error, 1.2, Qt::DashDotLine));
        p.drawLine(on(-5, 0), on(t.holderLength + 20, 0));
        p.restore();
        // Which side of the line from the tip to the mount is away from the tip, as it is seen.
        const QPointF way = on(1, 0) - on(0, 0), out = on(0, 1) - on(0, 0);
        const double turn = way.y() * out.x() - way.x() * out.y() > 0 ? 1 : -1;
        measure(p, on(t.holderLength * 0.55, -half), on(t.holderLength * 0.55, half), 0, mm(t.holderWidth), "holderWidth");
        measure(p, at(t.tipOffset()), at(l.middle), -turn * 18, mm(t.holderOffset), "holderOffset");
        measure(p, on(0, mount), on(t.holderLength, mount), turn * 18, mm(t.holderLength), "holderLength");
        if (t.mountDiameter > 0) measure(p, on(t.holderLength + 15, -mount), on(t.holderLength + 15, mount), 0, "⌀" + mm(t.mountDiameter), "holderMount");
    }
    void measuresOnAxis(QPainter& p, const View& at, bool whole, double widest) {
        const Tool& t = *tool_;
        const Mill& m = t.mill;
        const auto any = [&](std::initializer_list<MillForm> f) { return t.milling() && std::ranges::find(f, m.form) != f.end(); };
        const double r = t.largest() / 2, low = -widest;
        const Polyline cutting = t.milling() ? t.millProfile() : Polyline{};
        // Where it is widest. The measure stands in front of the tip.
        double z = 0;
        for (const Point q : cutting) if (q.x > r - 1e-6) { z = q.z; break; }
        const bool pointed = any({MillForm::Chamfer, MillForm::CornerRound});
        if (t.milling() && m.form != MillForm::Own && m.form != MillForm::Taper && m.form != MillForm::Face) {
            const double d = t.diameter / 2;
            measure(p, at({z, -d}), at({z, d}), (at({z, 0}) - at({0, 0})).x() + (pointed ? 42 : 18), "⌀" + mm(t.diameter), "diameter");
        } else if (t.milling()) measure(p, at({0, -t.diameter / 2}), at({0, t.diameter / 2}), 18, "⌀" + mm(m.form == MillForm::Own ? 2 * r : t.diameter), "diameter");
        else measure(p, at({0, -t.diameter / 2}), at({0, t.diameter / 2}), 18, "⌀" + mm(t.diameter), "diameter");
        if (t.milling()) {
            if (pointed && m.tip > 0) measure(p, at({0, -m.tip / 2}), at({0, m.tip / 2}), 14, "⌀" + mm(m.tip), "tip");
            if (m.corner > 0 && any({MillForm::Bull, MillForm::Shoulder, MillForm::HighFeed, MillForm::BoringHead, MillForm::Slot})) {
                const double c = std::min(m.corner, t.diameter / 2);
                const QPointF on = at({c * 0.293, t.diameter / 2 - c * 0.293});
                pointTo(p, on, on + QPointF(-30, -24), "R" + mm(m.corner), "corner");
            }
            if (any({MillForm::CornerRound})) { const QPointF on = at({m.corner * 0.707, m.tip / 2 + m.corner * 0.293}); pointTo(p, on, on + QPointF(-20, -44), "R" + mm(m.corner), "corner"); }
            if (any({MillForm::Taper}) && m.corner > 0) { const QPointF on = at({m.corner * 0.293, std::max(0.0, t.diameter / 2 - m.corner) + m.corner * 0.707}); pointTo(p, on, on + QPointF(-26, -28), "R" + mm(m.corner), "corner"); }
            if (any({MillForm::Chamfer})) angle(p, at({-m.tip / 2 / std::tan(radians(std::clamp(m.angle, 1.0, 179.0) / 2)), 0}), 46, -m.angle / 2, m.angle / 2, num(m.angle) + kDeg, "angle");
            if (any({MillForm::Face})) angle(p, at({0, t.diameter / 2}), 30, 90 - m.angle, 90, num(m.angle) + kDeg, "angle");
            if (any({MillForm::Dovetail})) angle(p, at({0, t.diameter / 2}), 30, -90, -90 + m.angle, num(m.angle) + kDeg, "angle");
            if (any({MillForm::Taper})) angle(p, at({0, t.diameter / 2}), 70, 0, m.angle, num(m.angle) + kDeg, "angle");
            if (lit() == "ramp" && m.ramp > 0) angle(p, at({0, -r}), 60, 270 - m.ramp, 270, num(m.ramp) + kDeg, "ramp");
            const double back = cutting.back().z;
            if (m.form != MillForm::Own && !t.threadMill() && m.form != MillForm::Lollipop) measure(p, at({0, low}), at({m.cut, low}), -14, mm(m.cut), "cut");
            if (m.neck > 0 && m.neckLength > 0) {
                const double end = std::min(std::max(back, t.edgeLength), back + m.neckLength);
                measure(p, at({back, widest}), at({end, widest}), 12, mm(m.neckLength), "neckLength");
                const QPointF on = at({(back + end) / 2, -m.neck / 2});
                pointTo(p, on, on + QPointF(10, 22), "⌀" + mm(m.neck), "neck");
            }
            if (m.shank > 0 && t.edgeLength > back + 1e-6) { const QPointF on = at({t.edgeLength - 0.12 * (t.edgeLength - back), m.shank / 2}); pointTo(p, on, on + QPointF(-12, -24), "⌀" + mm(m.shank), "shank"); }
        } else if (t.centre.empty()) {
            angle(p, at({0, 0}), std::clamp(t.diameter * 0.45 * at.k(), 20.0, 60.0), -t.pointAngle / 2, t.pointAngle / 2, num(t.pointAngle) + kDeg, "point");
        } else {
            const Polyline half = t.centreProfile();
            const auto where = [&](double radius) { for (std::size_t i = 1; i < half.size(); ++i) if (half[i].x >= radius - 1e-9 && half[i].x > half[i - 1].x) return lerp(half[i - 1], half[i], std::clamp((radius - half[i - 1].x) / (half[i].x - half[i - 1].x), 0.0, 1.0)); return half.back(); };
            const QPointF side = at({half.back().z + (t.edgeLength - half.back().z) * 0.4, t.bodyDiameter / 2});
            pointTo(p, side, side + QPointF(0, -24), "⌀" + mm(t.bodyDiameter), "body");
            measure(p, at({0, low}), at({t.pilotLength, low}), -14, mm(t.pilotLength), "pilot");
            if (t.centre == "B") { const QPointF on = at(where(t.chamferDiameter / 2)); pointTo(p, on, on + QPointF(-30, -34), "⌀" + mm(t.chamferDiameter), "chamfer"); }
            if (t.centre == "R") { const QPointF on = at(where((t.diameter + t.bodyDiameter) / 4)); pointTo(p, on, on + QPointF(-30, -34), "R" + mm(t.flareRadius), "flare"); }
        }
        if (t.edgeLength > 0) measure(p, at({0, low}), at({t.edgeLength, low}), t.milling() || !t.centre.empty() ? -38 : -16, mm(t.edgeLength), "reach");
        if (t.holderWidth <= 0 || t.holderLength <= 0) return;
        const double end = t.edgeLength + t.holderLength;
        if (!whole) return;
        measure(p, at({t.edgeLength + t.holderLength * 0.5, -t.holderWidth / 2}), at({t.edgeLength + t.holderLength * 0.5, t.holderWidth / 2}), 0, "⌀" + mm(t.holderWidth), "holderWidth");
        measure(p, at({t.edgeLength, low}), at({end, low}), -38, mm(t.holderLength), "holderLength");
        if (t.mountDiameter > 0) measure(p, at({end + 0.06 * end, -t.mountDiameter / 2}), at({end + 0.06 * end, t.mountDiameter / 2}), 0, "⌀" + mm(t.mountDiameter), "holderMount");
    }
    std::shared_ptr<Tool> tool_;
    QToolButton* whole_;
};
} // namespace

void likeTheOthers(Tool& t, const std::vector<Tool>& others) {
    if (t.onAxis()) return;
    const auto last = std::ranges::find_last(others, t.kind, &Tool::kind);
    if (last.empty()) return;
    const bool typical = typicalHolder(t);
    t.rotation = last.front().rotation;
    t.bAxis = last.front().bAxis;
    if (typical) t.fitHolder();
}
Tool newTool(ToolKind kind, bool inch) {
    Tool t;
    t.inch = inch;
    applyInsertCode(t, "CNMG 120408");
    setHolderStyle(t, 'L');
    t.name = insertCode(t);
    t.fitHolder();
    setKind(t, kind);
    return t;
}
Sheet<Tool> toolEditor(const Tool& first, const ToolPlace& place) {
    auto* w = new QWidget;
    const auto cur = std::make_shared<Tool>(first);
    auto* outer = new QVBoxLayout(w);
    outer->setContentsMargins(0, 0, 0, 0);

    // ---- What kind of tool
    auto* kinds = new QButtonGroup(w);
    auto* kindRow = new QHBoxLayout;
    kindRow->setSpacing(2);
    for (const ToolKind k : {ToolKind::Outside, ToolKind::Inside, ToolKind::Thread, ToolKind::ThreadInside, ToolKind::Groove, ToolKind::Drill}) {
        const Tool sample = newTool(k);
        const QString text = k == ToolKind::Groove ? Text::tr("Grooving") : toolKindName(k); // its side is chosen below
        auto* b = choice(toolIcon(sample), text, text, 40);
        b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        b->setObjectName(QStringLiteral("kind_%1").arg(static_cast<int>(k)));
        kinds->addButton(b, static_cast<int>(k));
        kindRow->addWidget(b);
    }
    constexpr int kCentreButton = 100; // a drill with a form of its own
    {
        Tool sample;
        setKind(sample, ToolKind::Drill);
        setCentreDrill(sample, 'A', 2.5);
        auto* c = choice(toolIcon(sample), Text::tr("Centre drill"), Text::tr("Centre drill"), 40);
        c->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        c->setObjectName("kind_centre");
        kinds->addButton(c, kCentreButton);
        kindRow->addWidget(c);
    }
    {
        Tool sample;
        setKind(sample, ToolKind::Mill);
        auto* m = choice(toolIcon(sample), Text::tr("Milling"), Text::tr("Tools for the milling spindle: end mills, thread mills, chamfer mills, taps and more"), 40);
        m->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        m->setObjectName("kind_mill");
        kinds->addButton(m, static_cast<int>(ToolKind::Mill));
        kindRow->addWidget(m);
    }
    // Only what the machine can use, and the kind this tool has.
    for (auto* x : kinds->buttons()) {
        const int id = kinds->id(x);
        const bool drill = id == kCentreButton || id == static_cast<int>(ToolKind::Drill), mill = id == static_cast<int>(ToolKind::Mill);
        x->setVisible(drill || (mill ? place.mills || first.milling() : place.turns || !(first.onAxis())));
    }
    outer->addLayout(kindRow);
    auto* unit = new QComboBox;
    unit->setObjectName("toolUnit");
    unit->addItems({Text::tr("Millimetres"), Text::tr("Inches")});
    unit->setToolTip(Text::tr("What the measures of this tool are shown and typed in. Tools in millimetres and in inches can be used in the same part. The size of the tool does not change."));
    auto* unitRow = new QHBoxLayout;
    unitRow->addStretch(1);
    unitRow->addWidget(new QLabel(Text::tr("Unit of the tool")));
    unitRow->addWidget(unit);
    outer->addLayout(unitRow);
    auto* columns = new QHBoxLayout;
    outer->addLayout(columns);
    auto* pages = new QStackedWidget;
    columns->addWidget(pages);
    auto* right = new QVBoxLayout;
    columns->addLayout(right, 1);

    // ---- Turning inserts
    auto* turning = new QWidget;
    auto* tl = new QVBoxLayout(turning);
    tl->setContentsMargins(0, 0, 0, 0);
    auto* code = new QLineEdit;
    code->setObjectName("insertCode");
    code->setPlaceholderText("CNMG 120408 / CNMG 432");
    auto* codeForm = new QFormLayout;
    codeForm->addRow(Text::tr("Insert code"), code);
    tl->addLayout(codeForm);
    auto* shapes = new QButtonGroup(w);
    auto* shapeBox = new QGroupBox(Text::tr("Insert shape"));
    auto* sg = new QGridLayout(shapeBox);
    sg->setSpacing(1);
    int n = 0;
    for (const InsertShape& s : insertShapes()) {
        auto* b = choice(insertIcon(s.letter), QString(QLatin1Char(s.letter)) + (s.angle > 0 ? "  " + num(s.angle) + kDeg : QString()), coreText(s.name));
        b->setObjectName(QStringLiteral("shape_") + QLatin1Char(s.letter));
        shapes->addButton(b, s.letter);
        sg->addWidget(b, n / 8, n % 8);
        ++n;
    }
    tl->addWidget(shapeBox);
    auto* styles = new QButtonGroup(w);
    auto* styleBox = new QGroupBox(Text::tr("Holder and approach angle (ISO 5608)"));
    auto* hg = new QGridLayout(styleBox);
    hg->setSpacing(1);
    n = 0;
    for (const HolderStyle& h : holderStyles()) {
        auto* b = choice(holderIcon(h), QString(QLatin1Char(h.letter)) + "  " + num(h.angle) + kDeg, (h.endCutting ? Text::tr("For facing") : Text::tr("For turning along")) + ", " + (h.straight ? Text::tr("straight shank") : Text::tr("offset shank")) + (cornerOf(h, *insertShape("C")) > 90 ? "\n" + Text::tr("C inserts cut with the 100° corner") : QString()));
        b->setObjectName(QStringLiteral("style_") + QLatin1Char(h.letter));
        styles->addButton(b, h.letter);
        hg->addWidget(b, n / 7, n % 7);
        ++n;
    }
    tl->addWidget(styleBox);
    auto* size = new QComboBox, *clearance = new QComboBox, *thickness = new QComboBox, *radius = new QComboBox;
    size->setObjectName("size");
    radius->setObjectName("radius");
    for (const LetterValue& c : clearanceAngles()) clearance->addItem(QString(QLatin1Char(c.letter)) + "  " + num(c.value) + kDeg, QString(QLatin1Char(c.letter)));
    for (const CodeValue& c : insertThicknesses()) thickness->addItem(QString(c.code) + "  " + num(c.value) + " mm", c.value);
    for (const CodeValue& c : noseRadii()) if (c.value > 0) radius->addItem("R" + num(c.value), c.value);
    auto* nose = takes(number(0, 50), Takes::Radius), *tip = number(1, 170, kDeg), *lead = number(1, 179, kDeg), *edge = number(0.1, 1000);
    nose->setObjectName("nose");
    lead->setObjectName("lead");
    auto* measures = new QGridLayout;
    const auto cell = [](QGridLayout* g, int row, int col, const QString& text, QWidget* field) { g->addWidget(new QLabel(text), row, col * 2); g->addWidget(field, row, col * 2 + 1); };
    cell(measures, 0, 0, Text::tr("Size"), size);
    cell(measures, 0, 1, Text::tr("Nose radius"), rowWidget({radius, nose}));
    cell(measures, 1, 0, Text::tr("Clearance"), clearance);
    cell(measures, 1, 1, Text::tr("Lead angle"), lead);
    cell(measures, 2, 0, Text::tr("Thickness"), thickness);
    cell(measures, 2, 1, Text::tr("Insert angle"), tip);
    cell(measures, 3, 1, Text::tr("Cutting edge length / reach"), edge);
    auto* crossing = new QComboBox;
    crossing->setObjectName("crossing");
    crossing->addItems({Text::tr("The nose"), Text::tr("Where the lines cross")});
    crossing->setToolTip(Text::tr("What the tool offset on the machine is measured to. The nose: X and Z both touch the nose radius. Where the lines cross: the outermost points in X and in Z, also when they are not on the nose. That point lies outside the insert, and it is what a touch probe finds when the tool is held at an angle. It is marked in the picture."));
    cell(measures, 3, 0, Text::tr("Measured to"), crossing);
    measures->setColumnStretch(1, 1);
    measures->setColumnStretch(3, 1);
    tl->addLayout(measures);
    tl->addStretch(1);
    pages->addWidget(turning);

    // ---- Threading inserts
    auto* threading = new QWidget;
    auto* tf = new QFormLayout(threading);
    auto* threadCode = new QLineEdit;
    threadCode->setObjectName("threadCode");
    threadCode->setPlaceholderText("16ER AG60  ·  16ER 1.5 ISO  ·  22IR 4 TR");
    tf->addRow(Text::tr("Insert code"), threadCode);
    auto* form = new QComboBox;
    form->setObjectName("threadForm");
    for (int i = 0; i < kThreadForms; ++i) form->addItem(threadIcon(static_cast<ThreadForm>(i)), coreText(threadShape(static_cast<ThreadForm>(i)).name));
    form->setIconSize({44, 26});
    tf->addRow(Text::tr("Thread form"), form);
    auto* range = new QComboBox;
    range->setObjectName("pitchRange");
    for (const PartialProfile& p : partialProfiles()) range->addItem(QStringLiteral("%1   P %2–%3").arg(p.letters, num(p.pitchMin), num(p.pitchMax)));
    range->addItem(Text::tr("Full profile, one pitch"));
    tf->addRow(Text::tr("Pitches"), range);
    auto* pitch = number(0.2, 50);
    auto* tpi = number(0.5, 100, Text::tr(" per inch"), 2);
    pitch->setObjectName("insertPitch");
    tf->addRow(Text::tr("Pitch"), pitch);
    tf->addRow(Text::tr("Threads per inch"), tpi);
    auto* threadSize = new QComboBox;
    for (const ThreadInsertSize& s : threadInsertSizes()) threadSize->addItem(QStringLiteral("%1   IC %2").arg(s.code, num(s.inscribed)), s.inscribed);
    tf->addRow(Text::tr("Size"), threadSize);
    auto* threadNose = number(0, 5), *offset = number(0, 50), *tooth = number(0, 50);
    tf->addRow(Text::tr("Nose radius"), threadNose);
    auto* flatTip = number(0.01, 50);
    flatTip->setObjectName("tipFlat");
    tf->addRow(Text::tr("Tip width"), flatTip);
    tf->addRow(Text::tr("Middle of the tooth to the side of the insert"), offset);
    tf->addRow(Text::tr("Height of the tooth"), tooth);
    auto* threadHint = new QLabel(Text::tr("A partial profile cuts all pitches in its range. A full profile also finishes the crest and makes one pitch only. Check the nose, the height of the tooth and the distance to the side against the box of the insert."));
    threadHint->setWordWrap(true);
    tf->addRow(threadHint);
    pages->addWidget(threading);

    // ---- Grooving
    auto* grooving = new QWidget;
    auto* gf = new QFormLayout(grooving);
    auto* width = number(0.1, 100), *corner = takes(number(0, 50), Takes::Radius), *reach = number(0.1, 1000);
    reach->setObjectName("reach");
    width->setObjectName("width");
    const auto quick = [w](QDoubleSpinBox* box, std::initializer_list<double> values) {
        QList<QWidget*> row;
        for (const double v : values) { auto* b = new QToolButton; b->setText(num(v)); b->setFocusPolicy(Qt::NoFocus); if (dynamic_cast<LengthBox*>(box)) { b->setObjectName("quickLength"); b->setProperty("mm", v); } QObject::connect(b, &QToolButton::clicked, w, [box, v] { box->setValue(v); }); row << b; }
        row << box;
        return rowWidget(row);
    };
    auto* sides = new QButtonGroup(w);
    auto* sideRow = new QHBoxLayout;
    for (const auto& [k, text] : {std::pair{ToolKind::Groove, Text::tr("Outside, cut off")}, {ToolKind::GrooveFace, Text::tr("Front face")}, {ToolKind::GrooveInside, Text::tr("Inside")}}) {
        auto* b = choice(toolIcon(newTool(k)), text, toolKindName(k), 40);
        b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        b->setObjectName(QStringLiteral("side_%1").arg(static_cast<int>(k)));
        sides->addButton(b, static_cast<int>(k));
        sideRow->addWidget(b);
    }
    gf->addRow(sideRow);
    auto* measured = new QComboBox;
    measured->setObjectName("measuredCorner");
    measured->addItems({QString(), QString()});
    measured->setToolTip(Text::tr("The corner of the insert that the tool offset on the machine is measured to. It is marked in the picture."));
    auto* faceMin = takes(number(0, 5000), Takes::Diameter), *faceMax = takes(number(0, 5000), Takes::Diameter);
    faceMin->setObjectName("faceMin");
    faceMax->setObjectName("faceMax");
    for (auto* x : {faceMin, faceMax}) { x->setSpecialValueText(Text::tr("Not known")); x->setToolTip(Text::tr("The outer diameter of the first cut that the curved blade has room for. It is in the catalogue or on the tool.")); }
    auto* round = new QCheckBox(Text::tr("Full radius"));
    round->setObjectName("fullRadius");
    gf->addRow(Text::tr("Width"), quick(width, {1.5, 2, 3, 4, 5, 6, 8}));
    gf->addRow(Text::tr("Corner radius"), quick(corner, {0.1, 0.2, 0.3, 0.4, 0.8}));
    gf->addRow(round);
    gf->addRow(Text::tr("Largest depth"), reach);
    gf->addRow(Text::tr("Measured corner"), measured);
    gf->addRow(Text::tr("First cut, smallest diameter"), faceMin);
    gf->addRow(Text::tr("First cut, largest diameter"), faceMax);
    pages->addWidget(grooving);

    // ---- Drills
    auto* drilling = new QWidget;
    auto* df = new QFormLayout(drilling);
    auto* diameter = takes(number(0.1, 500), Takes::Diameter), *point = number(11, 179, kDeg), *length = number(1, 2000);
    diameter->setObjectName("diameter");
    df->addRow(Text::tr("Diameter"), diameter);
    df->addRow(Text::tr("Point angle"), quick(point, {90, 118, 130, 135, 140, 179}));
    df->addRow(Text::tr("Reach out of the holder"), length);
    auto* centreForm = new QComboBox, *centreSize = new QComboBox;
    centreForm->setObjectName("centreForm");
    centreSize->setObjectName("centreSize");
    centreForm->addItem(Text::tr("A: 60° cone (ISO 866)"), "A");
    centreForm->addItem(Text::tr("B: 60° cone and 120° protecting chamfer (ISO 2540)"), "B");
    centreForm->addItem(Text::tr("R: radius (ISO 2541)"), "R");
    auto* pilot = number(0.1, 200), *bodyWide = takes(number(0.2, 200), Takes::Diameter), *chamfer = takes(number(0.2, 200), Takes::Diameter), *flare = takes(number(0.1, 200), Takes::Radius);
    pilot->setObjectName("pilotLength");
    bodyWide->setObjectName("bodyDiameter");
    chamfer->setObjectName("chamferDiameter");
    flare->setObjectName("flareRadius");
    df->insertRow(0, Text::tr("Form"), centreForm);
    df->insertRow(1, Text::tr("Standard size"), centreSize);
    df->addRow(Text::tr("Body diameter"), bodyWide);
    df->addRow(Text::tr("Tip to the end of the pilot"), pilot);
    df->addRow(Text::tr("Diameter where the chamfer starts"), chamfer);
    df->addRow(Text::tr("Radius"), flare);
    pages->addWidget(drilling);

    // ---- Milling; what the fields do is set below
    const auto changeTool = std::make_shared<std::function<void(std::function<void(Tool&)>)>>();
    const MillPage milling = millPage(w, place, [changeTool](std::function<void(Tool&)> f) { (*changeTool)(std::move(f)); }, [cur]() -> const Tool& { return *cur; });
    pages->addWidget(milling.widget);

    // ---- The same for all tools
    auto* preview = new Preview(cur);
    preview->setObjectName("toolPicture");
    right->addWidget(preview, 1);
    auto* problem = new QLabel;
    problem->setObjectName("toolProblem");
    problem->setWordWrap(true);
    right->addWidget(problem);
    if (!place.usedIn.empty()) {
        QStringList where;
        for (const int i : place.usedIn) where << QString::number(i);
        auto* used = new QLabel(Text::tr("Used in %n operations: %1. A change goes for them too.", nullptr, static_cast<int>(place.usedIn.size())).arg(shortList(where)));
        used->setObjectName("toolUsed");
        used->setWordWrap(true);
        setLook(used, "dim");
        right->addWidget(used);
    }
    auto* common = new QFormLayout;
    right->addLayout(common);
    auto* no = new WholeBox, *suffix = new WholeBox;
    no->setRange(1, 999);
    suffix->setRange(1, 99);
    no->setValue(first.number);
    suffix->setValue(first.suffix);
    no->setObjectName("toolNumber");
    suffix->setObjectName("toolSuffix");
    auto* name = new QLineEdit, *holder = new QLineEdit(QString::fromStdString(first.holder)), *material = new QLineEdit(QString::fromStdString(first.material)), *comment = new QLineEdit(QString::fromStdString(first.comment));
    name->setObjectName("toolName");
    auto* b = number(-30, 210, kDeg);
    b->setValue(first.bAxis);
    auto* turn = new QComboBox;
    turn->addItems({Text::tr("Forward (M203 / M303)"), Text::tr("Reverse (M204 / M304)")});
    turn->setCurrentIndex(static_cast<int>(first.rotation));
    turn->setObjectName("spindleTurn");
    common->addRow(Text::tr("Tool number and ID suffix"), rowWidget({no, suffix}));
    common->addRow(Text::tr("Name"), name);
    common->addRow(Text::tr("B axis, main spindle"), quick(b, {0, 45, 90}));
    common->addRow(Text::tr("Spindle direction"), turn);
    common->addRow(Text::tr("Holder"), holder);
    auto* shank = number(0, 500), *shankOffset = number(-500, 500), *shankLength = number(0, 1000), *mount = number(0, 500), *hole = takes(number(0, 1000), Takes::Diameter);
    shank->setObjectName("shank");
    shankOffset->setObjectName("shankOffset");
    shankLength->setObjectName("shankLength");
    mount->setObjectName("mount");
    auto* life = number(0, 10000, Text::tr(" min"), 1);
    life->setObjectName("life");
    life->setSpecialValueText(Text::tr("Not known"));
    life->setToolTip(Text::tr("How long one edge of the insert lasts in the cut. With it, the tool manager and the job report tell how many parts an edge makes."));
    hole->setObjectName("minHole");
    hole->setToolTip(Text::tr("The smallest hole diameter the bar can work in. 0 = worked out from the diameter of the bar and its centre offset, without any clearance. The maker of the bar gives a somewhat larger value (Dmin); type that one. Operations in a smaller hole get a warning."));
    shank->setToolTip(Text::tr("The width of the shank, or the diameter of a bar or chuck. 0 = not known, and then the holder is not checked."));
    shankOffset->setToolTip(Text::tr("From the tip to the centre line of the holder, away from the work."));
    shankLength->setToolTip(Text::tr("How far the holder reaches out of its mount. For drills, from the end of the drill."));
    mount->setToolTip(Text::tr("The diameter of what the holder is mounted in, behind the reach. 0 = not known."));
    for (auto* x : {shank, shankLength, mount}) x->setSpecialValueText(Text::tr("Not known"));
    auto* fit = new QPushButton(Text::tr("Typical"));
    fit->setObjectName("typicalHolder");
    fit->setToolTip(Text::tr("Fills in common standard measures for this tool. Check them against the holder you use."));
    auto* holderHint = new QLabel;
    holderHint->setObjectName("holderHint");
    holderHint->setWordWrap(true);
    common->addRow(Text::tr("Width and centre offset"), rowWidget({shank, shankOffset}));
    common->addRow(Text::tr("Reach and mount diameter"), rowWidget({shankLength, mount}));
    common->addRow(Text::tr("Smallest hole"), hole);
    common->addRow(fit, holderHint);
    common->addRow(Text::tr("Tool material"), material);
    common->addRow(Text::tr("Life of an edge"), life);
    auto* data = new QPushButton;
    data->setObjectName("editData");
    data->setToolTip(Text::tr("Speed and feed for each material, as the maker gives them or as you have used them. The suggestions in the processes use them."));
    common->addRow(Text::tr("Cutting data"), data);
    common->addRow(Text::tr("Comment"), comment);

    // ---- From the tool to the fields
    const auto typing = std::make_shared<bool>(false); // leave the code field alone while it is typed in
    const auto showCentre = [=](const Tool& t) {
        const bool centre = t.kind == ToolKind::Drill && !t.centre.empty();
        for (QWidget* x : std::initializer_list<QWidget*>{centreForm, centreSize, bodyWide, pilot}) df->setRowVisible(x, centre);
        df->setRowVisible(chamfer, centre && t.centre == "B");
        df->setRowVisible(flare, centre && t.centre == "R");
        df->setRowVisible(point->parentWidget(), !centre);
        qobject_cast<QLabel*>(df->labelForField(diameter))->setText(centre ? Text::tr("Pilot diameter") : Text::tr("Diameter"));
        if (!centre) return;
        const std::vector<QSignalBlocker> quiet = [&] { std::vector<QSignalBlocker> q; for (QObject* o : std::initializer_list<QObject*>{centreForm, centreSize, bodyWide, pilot, chamfer, flare}) q.emplace_back(o); return q; }();
        centreForm->setCurrentIndex(std::max(0, centreForm->findData(QString::fromStdString(t.centre))));
        centreSize->clear();
        int now = -1;
        for (const CentreDrillSize& c : centreDrillSizes(t.centre[0])) {
            Tool standard = t;
            setCentreDrill(standard, c.form, c.pilot);
            if (std::tie(standard.diameter, standard.bodyDiameter, standard.pilotLength, standard.chamferDiameter, standard.flareRadius) == std::tie(t.diameter, t.bodyDiameter, t.pilotLength, t.chamferDiameter, t.flareRadius)) now = centreSize->count();
            centreSize->addItem(QStringLiteral("%1 %2 / %3").arg(QLatin1Char(c.form)).arg(num(c.pilot), num(c.body)), c.pilot);
        }
        centreSize->addItem(Text::tr("Own measures"));
        centreSize->setCurrentIndex(now < 0 ? centreSize->count() - 1 : now);
        bodyWide->setValue(t.bodyDiameter); pilot->setValue(t.pilotLength); chamfer->setValue(t.chamferDiameter); flare->setValue(t.flareRadius);
    };
    // A tool of each kind, as it was. It comes back when a wrong kind was pressed. Cutting data are for one kind too.
    using Kind = std::tuple<int, bool, int>;
    const auto kindOf = [](const Tool& t) { return Kind{family(t), t.centre.empty(), t.milling() ? static_cast<int>(t.mill.form) : 0}; };
    struct Kept { Tool last; std::map<Kind, Tool> was; std::optional<Tool> mill; };
    const auto kept = std::make_shared<Kept>(Kept{*cur, {}, {}});
    // What goes for all tools is as it stands in the fields.
    const auto common_ = [=](Tool& t) { t.number = no->value(); t.suffix = suffix->value(); t.holder = holder->text().toStdString(); t.material = material->text().toStdString(); t.comment = comment->text().toStdString(); };
    const auto warn = [=] {
        Tool t = *cur;
        common_(t);
        t.rotation = static_cast<Rotation>(turn->currentIndex());
        const std::string p = t.problem();
        QStringList notes;
        if (p.empty()) {
            if (facesOnly(t)) notes << Text::tr("The front edge leans below the axis with this insert and holder. The tool is only for facing.");
            if (const double room = barRoom(t); room > 0 && t.edgeLength > room + 1e-6) notes << Text::tr("The bar has only room for a groove that is %1 deep.").arg(len(room, t.inch) + (t.inch ? " in" : " mm"));
            if (const auto same = std::ranges::find_if(place.others, [&](const Tool& o) { return mixedUp(o, t); }); same != place.others.end())
                notes << Text::tr("T%1.%2 is already tool %3 (%4). The machine cannot tell them apart.").arg(t.number).arg(t.suffix, 2, 10, QLatin1Char('0')).arg(same->tile).arg(QString::fromStdString(same->name));
            bool any = false, like = false;
            for (const Tool& o : place.others) if (o.kind == t.kind && !t.onAxis()) { any = true; like |= o.rotation == t.rotation; }
            if (any && !like) notes << Text::tr("The other tools of this kind turn the spindle the other way. Check the direction.");
        }
        setLook(problem, p.empty() ? "warning" : "problem");
        problem->setText(p.empty() ? notes.join("\n") : coreText(p));
        if (place.named) place.named(t);
    };
    const auto show = [=] {
        if (const Kind now = kindOf(*cur), last = kindOf(kept->last); now != last) {
            kept->was[last] = kept->last;
            if (kept->last.milling()) kept->mill = kept->last;
            const auto before = kept->was.find(now);
            cur->data = before == kept->was.end() ? std::vector<CutData>{} : before->second.data;
        }
        kept->last = *cur;
        const Tool& t = *cur;
        showCentre(t);
        if (t.milling()) milling.show(t);
        const QList<QObject*> fields{unit, code, size, clearance, thickness, radius, nose, tip, lead, edge, threadCode, form, range, pitch, tpi, threadSize, threadNose, offset, tooth, width, corner, reach, round, sides, measured, crossing, faceMin, faceMax, diameter, point, length, name, kinds, shapes, styles, shank, shankOffset, shankLength, mount, hole, life};
        std::vector<QSignalBlocker> quiet;
        for (QObject* o : fields) quiet.emplace_back(o);
        kinds->button(t.kind == ToolKind::Drill && !t.centre.empty() ? kCentreButton : static_cast<int>(t.groove() ? ToolKind::Groove : t.kind))->setChecked(true);
        if (t.groove()) sides->button(static_cast<int>(t.kind))->setChecked(true);
        measured->setItemText(0, t.facing() ? Text::tr("Nearest the centre") : Text::tr("Nearest the chuck"));
        measured->setItemText(1, t.facing() ? Text::tr("Farthest from the centre") : Text::tr("Farthest from the chuck"));
        measured->setCurrentIndex(t.otherCorner);
        crossing->setCurrentIndex(t.crossing);
        unit->setCurrentIndex(t.inch);
        showUnits(w, t.inch);
        for (auto* q : w->findChildren<QToolButton*>("quickLength")) q->setText(len(q->property("mm").toDouble(), t.inch));
        faceMin->setValue(t.faceMin); faceMax->setValue(t.faceMax);
        gf->setRowVisible(faceMin, t.facing()); gf->setRowVisible(faceMax, t.facing());
        for (int i = 0; i < pages->count(); ++i) pages->widget(i)->setSizePolicy(QSizePolicy::Preferred, i == family(t) ? QSizePolicy::Preferred : QSizePolicy::Ignored); // only the one that is seen decides the height
        pages->setCurrentIndex(family(t));
        name->setText(QString::fromStdString(t.name));
        const auto mark = [](QButtonGroup* g, const std::string& letter) {
            g->setExclusive(false);
            for (auto* x : g->buttons()) x->setChecked(!letter.empty() && g->id(x) == letter[0]);
            g->setExclusive(true);
        };
        mark(shapes, t.insert);
        mark(styles, t.style);
        const InsertShape* s = insertShape(t.insert);
        const bool ring = t.insert == "R";
        if (!*typing) code->setText(QString::fromStdString(insertCode(t)));
        size->clear();
        if (s) for (const CodeValue& c : insertSizes(s->letter)) size->addItem((t.inch ? num(c.value / 25.4 * 8, 2) : QString(c.code)) + "   IC " + len(c.value, t.inch), c.value); // in inches it is in eighths
        const auto nearest = [](QComboBox* box, double v) { int best = -1; for (int i = 0; i < box->count(); ++i) if (best < 0 || std::abs(box->itemData(i).toDouble() - v) < std::abs(box->itemData(best).toDouble() - v)) best = i; return best; };
        size->setCurrentIndex(nearest(size, t.inscribed));
        size->setEnabled(s);
        for (int i = 0; i < thickness->count(); ++i) thickness->setItemText(i, (t.inch ? num(std::round(thickness->itemData(i).toDouble() / 25.4 * 32) / 2, 1) : QString(insertThicknesses()[static_cast<std::size_t>(i)].code)) + "  " + len(thickness->itemData(i).toDouble(), t.inch) + (t.inch ? " in" : " mm"));
        thickness->setCurrentIndex(nearest(thickness, t.thickness));
        clearance->setCurrentIndex(std::max(0, clearance->findData(QString::fromStdString(t.insertType.substr(0, 1)))));
        const int r = nearest(radius, t.noseRadius);
        for (int i = 0; i < radius->count(); ++i) radius->setItemText(i, t.inch ? sixtyFourths(radius->itemData(i).toDouble()) : "R" + num(radius->itemData(i).toDouble()));
        radius->setCurrentIndex(std::abs(radius->itemData(r).toDouble() - t.noseRadius) < 1e-6 ? r : -1);
        radius->setEnabled(!ring);
        nose->setEnabled(!ring);
        nose->setValue(t.noseRadius); tip->setValue(t.tipAngle); lead->setValue(t.leadAngle); edge->setValue(t.edgeLength);
        edge->setEnabled(!s);
        if (!*typing) threadCode->setText(QString::fromStdString(insertCode(t)));
        form->setCurrentIndex(static_cast<int>(t.threadForm));
        const ThreadShape& f = threadShape(t.threadForm);
        // Partial profiles only exist for the pointed 60 and 55 degree threads.
        const bool pointed = threadTooth(t.threadForm, 3, false).flat <= 0 && f.lead > 20;
        range->setEnabled(pointed);
        int at = range->count() - 1;
        if (!t.fullProfile) for (int i = 0; i < range->count() - 1; ++i) { const PartialProfile& p = partialProfiles()[static_cast<std::size_t>(i)]; if (std::abs(p.pitchMin - t.pitchMin) < 1e-6 && std::abs(p.pitchMax - t.pitchMax) < 1e-6) at = i; }
        range->setCurrentIndex(!t.fullProfile && t.pitchMax <= 0 ? -1 : at);
        pitch->setValue(t.pitchMax);
        tpi->setValue(t.pitchMax > 0 ? 25.4 / t.pitchMax : 0);
        tf->setRowVisible(pitch, t.fullProfile && !f.inch);
        tf->setRowVisible(tpi, t.fullProfile && f.inch);
        threadSize->setCurrentIndex(nearest(threadSize, t.inscribed));
        threadNose->setValue(t.noseRadius); offset->setValue(t.edgeOffset); tooth->setValue(t.toothHeight);
        tf->setRowVisible(threadNose, t.tipFlat <= 0);
        tf->setRowVisible(flatTip, t.tipFlat > 0);
        { const QSignalBlocker still(flatTip); flatTip->setValue(t.tipFlat); }
        width->setValue(t.width); corner->setValue(t.noseRadius); reach->setValue(t.edgeLength);
        round->setChecked(std::abs(t.noseRadius * 2 - t.width) < 1e-6);
        corner->setEnabled(!round->isChecked());
        diameter->setValue(t.diameter); point->setValue(t.pointAngle); length->setValue(t.edgeLength);
        shank->setValue(t.holderWidth); shankOffset->setValue(t.holderOffset); shankLength->setValue(t.holderLength); mount->setValue(t.mountDiameter);
        common->setRowVisible(hole, t.inside());
        Tool own = t;
        own.minHole = 0;
        hole->setSpecialValueText(own.smallestHole() > 0 ? Text::tr("%1 (worked out)").arg(len(own.smallestHole(), t.inch) + (t.inch ? " in" : " mm")) : Text::tr("Not known"));
        hole->setValue(t.minHole);
        life->setValue(t.life);
        data->setText(t.data.empty() ? Text::tr("None for single materials…") : Text::tr("%n rows…", nullptr, static_cast<int>(t.data.size())));
        shankOffset->setVisible(!t.onAxis()); // it is on the centre line
        common->setRowVisible(b->parentWidget(), !t.milling()); // the process decides that for a milling tool
        turn->setItemText(0, t.milling() ? Text::tr("Right-hand (M3)") : Text::tr("Forward (M203 / M303)"));
        turn->setItemText(1, t.milling() ? Text::tr("Left-hand (M4)") : Text::tr("Reverse (M204 / M304)"));
        // A long bar bends, and the surface gets waves. Steel bars are used up to about 4 times their diameter.
        const double slender = t.inside() && t.holderWidth > 0 ? t.holderLength / t.holderWidth : 0;
        const QString bar = slender > 0 ? Text::tr("The bar reaches out %1 × its diameter.").arg(num(slender, 1)) + (slender > 4.05 ? " " + Text::tr("A steel bar is usually not stiff enough over 4.") : QString()) : QString();
        setLook(holderHint, slender > 4.05 ? "warning" : "");
        holderHint->setText(t.holderShape().empty() ? Text::tr("No measures: the holder is not checked.") : typicalHolder(t) ? QStringList{Text::tr("Typical measures. Check them against your holder."), bar}.join(" ").trimmed() : bar);
        warn();
        preview->update();
    };
    // ---- From the fields to the tool; the name follows as long as it is the tool's own
    const auto change = [=](const auto& what) {
        const bool mine = cur->name.empty() || cur->name == ownName(*cur) || (family(*cur) == 0 && insertShape(cur->insert) == nullptr);
        const std::string before = ownName(*cur);
        const Tool old = *cur;
        what(*cur);
        const bool typed = std::tie(cur->holderWidth, cur->holderOffset, cur->holderLength, cur->mountDiameter) != std::tie(old.holderWidth, old.holderOffset, old.holderLength, old.mountDiameter);
        if (cur->milling()) { // so do the lengths and the shank, until they are given
            Tool standard = old, now = *cur;
            standard.fitMill();
            now.fitMill();
            const auto follow = [&](auto Mill::* x) { if (old.mill.*x == standard.mill.*x && cur->mill.*x == old.mill.*x) cur->mill.*x = now.mill.*x; };
            if (cur->mill.form == old.mill.form) {
                for (double Mill::* x : {&Mill::cut, &Mill::neck, &Mill::neckLength, &Mill::shank, &Mill::ramp}) follow(x);
                follow(&Mill::teeth);
                follow(&Mill::centre);
                if (old.edgeLength == standard.edgeLength && cur->edgeLength == old.edgeLength) cur->edgeLength = now.edgeLength;
            }
        }
        if (!typed && typicalHolder(old)) cur->fitHolder(); // it follows the tool until it is given by hand
        if (const std::string now = ownName(*cur); mine && !now.empty() && now != before) cur->name = now;
        show();
    };
    *changeTool = [=](const std::function<void(Tool&)>& f) { change(f); };
    QObject::connect(kinds, &QButtonGroup::idClicked, w, [=](int id) {
        kept->last.rotation = static_cast<Rotation>(turn->currentIndex());
        kept->last.name = cur->name;
        const bool drill = id == kCentreButton || id == static_cast<int>(ToolKind::Drill);
        if (drill) {
            if (cur->kind == ToolKind::Drill && cur->centre.empty() == (id != kCentreButton)) return;
            const std::string old = ownName(*cur);
            const bool mine = cur->name.empty() || cur->name == old || cur->kind != ToolKind::Drill;
            if (cur->kind != ToolKind::Drill) setKind(*cur, ToolKind::Drill);
            cur->centre.clear();
            if (id == kCentreButton) setCentreDrill(*cur, 'A', 2.5);
            else { cur->diameter = 20; cur->pointAngle = 140; cur->edgeLength = 60; }
            cur->fitHolder();
            if (mine) cur->name = ownName(*cur);
        } else if (id != static_cast<int>(ToolKind::Groove) || !cur->groove()) setKind(*cur, static_cast<ToolKind>(id));
        const bool other = kindOf(*cur) != kindOf(kept->last);
        const auto known = kept->was.find(kindOf(*cur));
        if (const Tool* before = cur->milling() ? kept->mill ? &*kept->mill : nullptr : known != kept->was.end() ? &known->second : nullptr; other && before) {
            const bool inch = cur->inch;
            const ToolKind kind = cur->kind;
            *cur = *before;
            if (cur->kind != kind) setKind(*cur, kind);
            cur->inch = inch;
        } else if (other) likeTheOthers(*cur, place.others);
        if (other) { const QSignalBlocker quiet(b); turn->setCurrentIndex(static_cast<int>(cur->rotation)); b->setValue(cur->bAxis); }
        show();
    });
    QObject::connect(sides, &QButtonGroup::idClicked, w, [=](int id) { setKind(*cur, static_cast<ToolKind>(id)); show(); });
    QObject::connect(turn, &QComboBox::currentIndexChanged, w, [=](int i) { cur->rotation = static_cast<Rotation>(i); warn(); preview->update(); });
    for (auto* x : {no, suffix}) QObject::connect(x, &QSpinBox::valueChanged, w, warn);
    QObject::connect(measured, &QComboBox::activated, w, [=](int i) { change([&](Tool& t) { t.otherCorner = i == 1; }); });
    QObject::connect(unit, &QComboBox::activated, w, [=](int i) { change([&](Tool& t) { t.inch = i == 1; }); });
    QObject::connect(crossing, &QComboBox::activated, w, [=](int i) { change([&](Tool& t) { t.crossing = i == 1; }); });
    const auto typed = [=](const QString& text) {
        Tool t = *cur;
        if (!applyInsertCode(t, text.toStdString())) {
            // The other family: a turning code typed on a threading tool, or the other way round.
            Tool other = t;
            setKind(other, t.threading() ? (t.inside() ? ToolKind::Inside : ToolKind::Outside) : t.kind);
            if (!applyInsertCode(other, text.toStdString())) return;
            t = other;
        }
        if (family(t) == 0 && t.insert != "R" && t.leadAngle + t.tipAngle > 180.5) setHolderStyle(t, usualStyle(t.insert[0]));
        else if (!t.style.empty()) setHolderStyle(t, t.style[0]);
        // A name of one's own stays. One that is only the code of an insert does not, or it would tell about the old one.
        Tool k = *cur;
        if (cur->name.empty() || cur->name == ownName(*cur) || (family(*cur) == 0 && insertShape(cur->insert) == nullptr) || applyInsertCode(k, cur->name)) t.name = ownName(t);
        if (typicalHolder(*cur)) t.fitHolder();
        *cur = t;
        *typing = true;
        show();
        *typing = false;
    };
    QObject::connect(code, &QLineEdit::textEdited, w, typed);
    QObject::connect(threadCode, &QLineEdit::textEdited, w, typed);
    QObject::connect(shapes, &QButtonGroup::idClicked, w, [=](int id) {
        change([&](Tool& t) {
            const InsertShape* s = insertShape(std::string(1, static_cast<char>(id)));
            const bool was = t.insert == "R";
            t.insert = std::string(1, s->letter);
            const auto sizes = insertSizes(s->letter);
            t.inscribed = std::ranges::min_element(sizes, {}, [&](const CodeValue& c) { return std::abs(c.value - t.inscribed); })->value;
            if (s->letter == 'R') t.noseRadius = t.inscribed / 2; else { t.tipAngle = s->angle; if (was) t.noseRadius = 0.8; }
            t.edgeLength = t.cornerLength();
            if (s->letter != 'R' && t.leadAngle + t.tipAngle > 180.5) setHolderStyle(t, usualStyle(s->letter));
            else if (!t.style.empty()) setHolderStyle(t, t.style[0]);
        });
    });
    QObject::connect(styles, &QButtonGroup::idClicked, w, [=](int id) { change([&](Tool& t) { setHolderStyle(t, static_cast<char>(id)); }); });
    QObject::connect(size, &QComboBox::activated, w, [=](int i) { change([&](Tool& t) { t.inscribed = size->itemData(i).toDouble(); if (t.insert == "R") t.noseRadius = t.inscribed / 2; t.edgeLength = t.cornerLength(); }); });
    QObject::connect(radius, &QComboBox::activated, w, [=](int i) { change([&](Tool& t) { t.noseRadius = radius->itemData(i).toDouble(); }); });
    QObject::connect(clearance, &QComboBox::activated, w, [=](int i) {
        change([&](Tool& t) {
            const char letter = clearanceAngles()[static_cast<std::size_t>(i)].letter;
            t.clearanceAngle = clearanceAngles()[static_cast<std::size_t>(i)].value;
            t.insertType = std::string(1, letter) + (letter == 'N' ? "MG" : "MT");
        });
    });
    QObject::connect(thickness, &QComboBox::activated, w, [=](int i) { change([&](Tool& t) { t.thickness = thickness->itemData(i).toDouble(); }); });
    const auto edit = [=](QDoubleSpinBox* box, auto what) { QObject::connect(box, &QDoubleSpinBox::valueChanged, w, [=](double v) { change([&](Tool& t) { what(t, v); }); }); };
    edit(nose, [](Tool& t, double v) { t.noseRadius = v; });
    edit(tip, [](Tool& t, double v) { t.tipAngle = v; t.insert.clear(); });       // an insert of one's own
    edit(lead, [](Tool& t, double v) { t.leadAngle = v; t.style.clear(); });
    edit(edge, [](Tool& t, double v) { t.edgeLength = v; });
    edit(faceMin, [](Tool& t, double v) { t.faceMin = v; });
    edit(faceMax, [](Tool& t, double v) { t.faceMax = v; });
    const auto refit = [](Tool& t) {
        if (threadTooth(t.threadForm, 3, false).flat > 0 || threadShape(t.threadForm).lead < 20) { if (!t.fullProfile) { t.fullProfile = true; t.pitchMin = t.pitchMax = threadShape(t.threadForm).inch ? 25.4 / 8 : 3; } }
        else if (t.pitchMax <= 0) { t.pitchMin = 0.5; t.pitchMax = 3; }
        const double need = t.pitchMax <= 3.05 ? 9.525 : t.pitchMax <= 5.1 ? 12.7 : 15.875; // an insert that is large enough
        t.inscribed = t.pitchMax <= 2 && t.inscribed < 7 ? t.inscribed : std::max(need, t.inscribed);
        fitThreadInsert(t);
    };
    QObject::connect(form, &QComboBox::activated, w, [=](int i) { change([&](Tool& t) { t.threadForm = static_cast<ThreadForm>(i); refit(t); }); });
    QObject::connect(range, &QComboBox::activated, w, [=](int i) {
        change([&](Tool& t) {
            const bool full = i == range->count() - 1;
            if (full && t.fullProfile) return; // chosen once more: the pitch stays
            t.fullProfile = full;
            if (t.fullProfile) t.pitchMin = t.pitchMax = threadShape(t.threadForm).inch ? 25.4 / 14 : 1.5;
            else { t.pitchMin = partialProfiles()[static_cast<std::size_t>(i)].pitchMin; t.pitchMax = partialProfiles()[static_cast<std::size_t>(i)].pitchMax; }
            if (t.pitchMax <= 3) t.inscribed = std::min(t.inscribed, 9.525);
            refit(t);
        });
    });
    edit(pitch, [refit](Tool& t, double v) { t.pitchMin = t.pitchMax = v; refit(t); });
    edit(tpi, [refit](Tool& t, double v) { t.pitchMin = t.pitchMax = 25.4 / v; refit(t); });
    QObject::connect(threadSize, &QComboBox::activated, w, [=](int i) { change([&](Tool& t) { t.inscribed = threadSize->itemData(i).toDouble(); fitThreadInsert(t); }); });
    edit(threadNose, [](Tool& t, double v) { t.noseRadius = v; });
    edit(flatTip, [](Tool& t, double v) { t.tipFlat = v; });
    edit(offset, [](Tool& t, double v) { t.edgeOffset = v; });
    edit(tooth, [](Tool& t, double v) { t.toothHeight = v; });
    edit(width, [round](Tool& t, double v) { if (round->isChecked()) t.noseRadius = v / 2; t.width = v; });
    edit(corner, [](Tool& t, double v) { t.noseRadius = v; });
    edit(reach, [](Tool& t, double v) { t.edgeLength = v; });
    QObject::connect(round, &QCheckBox::toggled, w, [=](bool on) { change([&](Tool& t) { t.noseRadius = on ? t.width / 2 : std::min(0.2, t.width / 4); }); });
    edit(diameter, [](Tool& t, double v) { t.diameter = v; });
    edit(point, [](Tool& t, double v) { t.pointAngle = v; });
    edit(bodyWide, [](Tool& t, double v) { t.bodyDiameter = v; });
    edit(pilot, [](Tool& t, double v) { t.pilotLength = v; });
    edit(chamfer, [](Tool& t, double v) { t.chamferDiameter = v; });
    edit(flare, [](Tool& t, double v) { t.flareRadius = v; });
    QObject::connect(centreForm, &QComboBox::activated, w, [=](int i) {
        change([&](Tool& t) {
            const char f = centreForm->itemData(i).toString().toStdString()[0];
            const auto all = centreDrillSizes(f);
            setCentreDrill(t, f, std::ranges::min_element(all, {}, [&](const CentreDrillSize& c) { return std::abs(c.pilot - t.diameter); })->pilot);
        });
    });
    QObject::connect(centreSize, &QComboBox::activated, w, [=](int i) { if (centreSize->itemData(i).isValid()) change([&](Tool& t) { setCentreDrill(t, t.centre[0], centreSize->itemData(i).toDouble()); }); });
    edit(length, [](Tool& t, double v) { t.edgeLength = v; });
    edit(shank, [](Tool& t, double v) { t.holderWidth = v; });
    edit(life, [](Tool& t, double v) { t.life = v; });
    QObject::connect(data, &QPushButton::clicked, w, [=] { if (const auto d = editData(w->window(), *cur, place.material, place.millRpm)) change([&](Tool& t) { t.data = *d; }); });
    edit(hole, [](Tool& t, double v) { t.minHole = v; });
    edit(shankOffset, [](Tool& t, double v) { t.holderOffset = v; });
    edit(shankLength, [](Tool& t, double v) { t.holderLength = v; });
    edit(mount, [](Tool& t, double v) { t.mountDiameter = v; });
    edit(b, [](Tool& t, double v) { t.bAxis = v; });
    QObject::connect(fit, &QPushButton::clicked, w, [=] { change([](Tool& t) { t.fitHolder(); }); });
    QObject::connect(name, &QLineEdit::textEdited, w, [=](const QString& s) { cur->name = s.toStdString(); warn(); });
    // Every measure in the picture belongs to a field.
    const auto explain = [&](const char* key, std::initializer_list<QWidget*> boxes) { for (QWidget* x : boxes) preview->explains(x, key); };
    explain("nose", {nose, radius, threadNose, flatTip}); explain("lead", {lead}); explain("tip", {tip}); explain("edge", {edge}); explain("size", {size, threadSize});
    explain("form", {form}); explain("offset", {offset}); explain("tooth", {tooth});
    explain("width", {width}); explain("corner", {corner}); explain("reach", {reach, length});
    explain("diameter", {diameter}); explain("point", {point}); explain("body", {bodyWide}); explain("pilot", {pilot}); explain("chamfer", {chamfer}); explain("flare", {flare});
    explain("holderWidth", {shank}); explain("holderOffset", {shankOffset}); explain("holderLength", {shankLength}); explain("holderMount", {mount});
    for (const auto& [box, key] : {std::pair{"millDiameter", "diameter"}, {"millCorner", "corner"}, {"millAngle", "angle"}, {"millTip", "tip"}, {"millCut", "cut"}, {"millNeck", "neck"}, {"millNeckLength", "neckLength"}, {"millShank", "shank"}, {"millReach", "reach"}, {"millRamp", "ramp"}})
        preview->explains(milling.widget->findChild<QWidget*>(box), key);
    show();

    const auto read = [=] {
        for (auto* box : pages->currentWidget()->findChildren<QDoubleSpinBox*>()) if (box->hasFocus()) box->interpretText();
        for (auto* box : {shank, shankOffset, shankLength, mount, hole, life, b}) if (box->hasFocus()) box->interpretText();
        Tool t = *cur;
        common_(t);
        t.rotation = static_cast<Rotation>(turn->currentIndex());
        t.bAxis = t.milling() ? 0 : b->value(); // the process decides it for a milling tool
        return t;
    };
    return {w, read, [read] { const std::string p = read().problem(); return p.empty() ? QString() : coreText(p); }};
}
