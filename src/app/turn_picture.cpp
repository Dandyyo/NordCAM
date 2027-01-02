#include "turn_picture.hpp"
#include "core/catalog.hpp"
#include "core/geometry.hpp"
#include "core/turning.hpp"
#include "document.hpp"
#include "theme.hpp"
#include "units.hpp"
#include <QCoreApplication>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <cmath>
#include <numbers>

using namespace nc;

namespace {
struct Text { Q_DECLARE_TR_FUNCTIONS(Dialogs) };
const QColor kWork(96, 122, 150), kStock(96, 122, 150, 95), kInsert(236, 184, 40), kSteel(150, 162, 175), kEdge(20, 28, 38);
const QColor kWay(120, 190, 255); // where the tool goes
QString mm(double v) { return len(v); }
double rad(double deg) { return deg * std::numbers::pi / 180; }
QPen outline(double width) { return QPen(theme().accent.lighter(theme().dark ? 120 : 165), width); } // of the finished shape; the ground is dark in both themes
QPen way(bool rapid = false) { QPen p(rapid ? QColor(255, 255, 255, 150) : kWay, 1.6); if (rapid) p.setStyle(Qt::DashLine); return p; }
void arrowHead(QPainter& p, QPointF tip, QPointF towards) {
    const double l = std::hypot(towards.x(), towards.y());
    if (l < 1e-6) return;
    const QPointF d = towards / l, n(-d.y(), d.x());
    p.save();
    p.setBrush(p.pen().color());
    p.setPen(Qt::NoPen);
    p.drawPolygon(QPolygonF{tip, tip - d * 8 + n * 3.4, tip - d * 8 - n * 3.4});
    p.restore();
}
void go(QPainter& p, QPointF a, QPointF b) { p.drawLine(a, b); arrowHead(p, b, b - a); }
} // namespace

TurnPicture::TurnPicture(QWidget* parent) : MeasurePicture(parent) { setMinimumSize(250, 150); setObjectName("processPicture"); }
bool TurnPicture::has(Process p) { return p == Process::Rough || p == Process::Contour || p == Process::Groove || p == Process::Thread || p == Process::Drill || p == Process::CutOff; }

// Outside the tool comes from above and goes towards the chuck on the left. In a hole it is the same seen from below, and on a
// face the tool goes down towards the centre line with the material to the left of it.
QPointF TurnPicture::View::operator()(double along, double deep) const {
    if (way == Approach::Face) return {to.right() - deep * to.width(), to.top() + along * to.height()};
    return {to.right() - along * to.width(), way == Approach::Inside ? to.bottom() - deep * to.height() : to.top() + deep * to.height()};
}
QPointF TurnPicture::View::into() const { return way == Approach::Face ? QPointF(-1, 0) : way == Approach::Inside ? QPointF(0, -1) : QPointF(0, 1); }
QPointF TurnPicture::View::on() const { return way == Approach::Face ? QPointF(0, 1) : QPointF(-1, 0); }

void TurnPicture::draw(QPainter& p) {
    if (!op_ || !tool_) return;
    const Operation o = op_();
    const Tool t = tool_();
    switch (o.process) {
    case Process::Rough: return rough(p, o);
    case Process::Contour: return contour(p, o);
    case Process::Groove: return groove(p, o, t);
    case Process::Thread: return thread(p, o, t);
    case Process::Drill: return drill(p, o, t);
    case Process::CutOff: return cutOff(p, o, t);
    default: return;
    }
}

void TurnPicture::rough(QPainter& p, const Operation& o) {
    const bool face = o.approach == Approach::Face;
    const QRectF room = QRectF(rect()).adjusted(44, 26, -56, -26);
    const View at{o.approach == Approach::Inside ? room.adjusted(0, 0, 0, 0) : room, o.approach};
    constexpr double deep = 0.74, wall = 0.7, step = 0.2; // the finished shape: a long surface, and a shoulder
    const double left = 9 / (face ? room.width() : room.height()), side = 9 / (face ? room.height() : room.width()); // what is left, drawn larger than it is
    const double extra = o.finishStock + (face ? o.zStock : o.xStock) > 0 ? left : 0, beside = o.finishStock + (face ? o.xStock : o.zStock) > 0 ? side : 0;
    const QPointF into = at.into(), on = at.on();
    p.setPen(Qt::NoPen);
    p.setBrush(kStock);
    p.drawPolygon(QPolygonF{at(0, 0), at(1, 0), at(1, 1.3), at(0, 1.3)});
    p.setBrush(kWork);
    p.drawPolygon(QPolygonF{at(0, deep), at(wall, deep), at(wall, step), at(1, step), at(1, 1.3), at(0, 1.3)});
    constexpr int layers = 3;
    const double end = deep - extra;
    p.setPen(way());
    for (int i = 1; i <= layers; ++i) {
        const double d = end * i / layers, stop = i * end / layers > step - extra ? wall - beside : 1;
        if (o.roughStyle == RoughStyle::Follow) { // the same shape, further out
            const double off = (layers - i) * 0.12;
            const QPointF foot = at(wall - beside - off * 0.6, end - off), top = at(wall - beside - off * 0.6, std::max(-0.1, step - extra - off));
            p.drawPolyline(QPolygonF{at(0, end - off) - on * 14, foot, top});
            if (step - extra - off > 0) go(p, top, at(1, step - extra - off)); else go(p, foot, top);
            continue;
        }
        if (o.roughStyle == RoughStyle::Dynamic) { // in and out on an arc
            QPainterPath roll(at(0, d) - on * 14);
            const QPointF foot = at(stop, d), up = at(stop, std::max(0.0, d - 0.16));
            roll.lineTo(foot - on * 22);
            roll.quadTo(foot, up);
            p.drawPath(roll);
            continue;
        }
        go(p, at(0, o.rampLayers && i % 2 == 1 ? d - end / layers / 2 : d) - on * 14, at(stop, d));
        if (stop < 1) p.drawLine(at(stop, d), at(stop, d) - into * 9 - on * 9);
    }
    if (o.finishPass) {
        QPen thin(kWay, 1.2, Qt::DotLine);
        p.setPen(thin);
        p.drawPolyline(QPolygonF{at(0, end) - on * 14, at(wall - beside, end), at(wall - beside, step - extra), at(1, step - extra)});
    }
    p.setPen(way(true));
    p.drawLine(at(0, 0) - into * 12 - on * 22, at(1, 0) - into * 12);
    const double one = end / layers;
    measure(p, at(0.16, 0), at(0.16, one), 0, mm(o.depthOfCut), "depthOfCut");
    measure(p, at(0.62, 0) - into * 12, at(0.62, 0), 0, mm(o.clearance), "clearance");
    if (o.pullOff > 0) { const QPointF q = at(wall - beside, 2 * one); pointTo(p, q - into * 5 - on * 5, q - on * 34 - into * 20, mm(o.pullOff), "pullOff"); }
    if (extra > 0) {
        const QPointF q = at(0.42, deep - extra / 2);
        pointTo(p, q, q + into * 24, mm(o.finishStock), "finishStock");
        if (const double more = face ? o.zStock : o.xStock; more > 0) { const QPointF r = at(0.16, deep - extra / 2); pointTo(p, r, r + into * 24, face ? "Z " + mm(more) : "X ⌀" + mm(2 * more), face ? "zStock" : "xStock"); }
    }
    if (const double more = face ? o.xStock : o.zStock; beside > 0 && more > 0) { const QPointF r = at(wall - beside / 2, 0.45); pointTo(p, r, r + on * 34, face ? "X ⌀" + mm(2 * more) : "Z " + mm(more), face ? "xStock" : "zStock"); }
    if (o.corners != Corners::Sharp) { const QPointF q = at(0, deep); pointTo(p, q, q - on * 24 + into * 14, (o.corners == Corners::Round ? QStringLiteral("R") : QString()) + mm(o.cornerSize) + (o.corners == Corners::Chamfer ? QStringLiteral(" × 45°") : QString()), "cornerSize"); }
}

void TurnPicture::contour(QPainter& p, const Operation& o) {
    const QRectF room = QRectF(rect()).adjusted(52, 44, -66, -14);
    const View at{room, o.approach};
    const QPointF into = at.into(), on = at.on();
    const QPointF start = at(0, 0.55), corner = at(0.72, 0.55), end = at(0.72, 0);
    p.setPen(Qt::NoPen);
    p.setBrush(kWork);
    p.drawPolygon(QPolygonF{start, corner, end, at(0.72, 0) + on * 200, at(0.72, 0) + on * 200 + into * 400, start + into * 400});
    const bool several = o.cuts > 1 && !o.onLine;
    constexpr double apart = 11;
    const int drawn = several ? std::min(o.cuts, 4) : 1;
    p.setBrush(Qt::NoBrush);
    for (int i = drawn - 1; i > 0; --i) {
        const double d = i * apart;
        p.setPen(QPen(QColor(kWay.red(), kWay.green(), kWay.blue(), 150), 1.2, Qt::DashLine));
        p.drawPolyline(QPolygonF{start - into * d, corner - into * d - on * d, end - on * d});
    }
    // The way in and out: the arc touches the shape, and the line goes on from it.
    const double size = std::min(room.width(), room.height()) * 0.5;
    struct Shape { QPainterPath path; QPointF middle, mouth, line; };
    const auto lead = [&](const Lead& l, QPointF from, QPointF back) { // `back`: away along the shape
        const double all = std::max(1e-9, l.radius + l.length), r = l.radius / all * size, line = l.length / all * size, a = rad(l.angle);
        const QPointF away = std::abs(QPointF::dotProduct(back, on)) > 0.5 ? -into : -on;
        const auto dir = [&](double u) { return back * std::cos(u) + away * std::sin(u); };
        Shape s;
        s.path.moveTo(from);
        QPointF q = from;
        for (int i = 1; i <= 24; ++i) { const double u = a * i / 24; q = from + away * r + back * (r * std::sin(u)) - away * (r * std::cos(u)); s.path.lineTo(q); }
        if (r <= 0) q = from;
        s.middle = from + away * r + back * (r * std::sin(a / 2)) - away * (r * std::cos(a / 2));
        s.mouth = q;
        s.line = q + dir(a) * (line / 2);
        s.path.lineTo(q + dir(a) * line);
        return s;
    };
    p.setPen(outline(2.2));
    p.drawPolyline(QPolygonF{start, corner, end});
    arrowHead(p, at(0.4, 0.55), on);
    for (const bool out : {false, true}) {
        const Lead& l = out ? o.exit : o.entry;
        const QString name = out ? "exit" : "entry";
        const QPointF from = out ? end : start, back = out ? -into : -on;
        if (!l.on) {
            p.setPen(way(true));
            p.drawLine(from, from + back * 22);
            label(p, from + back * (out ? 32 : 40), Text::tr("automatic"), name);
            continue;
        }
        const Shape s = lead(l, from, back);
        p.setPen(way());
        p.setBrush(Qt::NoBrush);
        p.drawPath(s.path);
        if (!out) arrowHead(p, from, -back); else arrowHead(p, s.path.currentPosition(), s.path.currentPosition() - s.mouth);
        const QPointF sideways = out ? -on * 28 : -on * 30;
        if (l.radius > 0) pointTo(p, s.middle, s.middle + (out ? sideways + into * 12 : into * 20 - on * 22), "R" + mm(l.radius) + "  " + num(l.angle, 1) + "°", name + "Radius");
        if (l.length > 0) pointTo(p, s.line, s.line + (out ? QPointF(-on * 24 - into * 14) : QPointF(-on * 26 - into * 6)), mm(l.length), name + "Line");
    }
    if (several) measure(p, at(0.3, 0.55) - into * apart, at(0.3, 0.55), 0, mm(o.cutStep), "cutStep");
    if (o.finishStock > 0 && !o.onLine) { const QPointF q = at(0.55, 0.55); pointTo(p, q, q + into * 26, "+ " + mm(o.finishStock), "finishStock"); }
    if (o.corners != Corners::Sharp) pointTo(p, start, start + into * 22 - on * 14, (o.corners == Corners::Round ? QStringLiteral("R") : QString()) + mm(o.cornerSize) + (o.corners == Corners::Chamfer ? QStringLiteral(" × 45°") : QString()), "cornerSize");
}

void TurnPicture::groove(QPainter& p, const Operation& o, const Tool& t) {
    const QRectF room = QRectF(rect()).adjusted(30, 30, -30, -20);
    const View at{room, o.approach};
    const QPointF into = at.into(), on = at.on();
    const double along = o.approach == Approach::Face ? room.height() : room.width(), down = o.approach == Approach::Face ? room.width() : room.height();
    constexpr double a = 0.16, b = 0.84, deep = 0.8; // the walls and the bottom
    p.setPen(Qt::NoPen);
    p.setBrush(kWork);
    p.drawPolygon(QPolygonF{at(-0.2, 0), at(1.2, 0), at(1.2, 1.5), at(-0.2, 1.5)});
    const double left = o.grooveStock > 0 && o.grooveRough != GrooveRough::None ? 6 : 0;
    p.setBrush(theme().sky);
    p.drawPolygon(QPolygonF{at(a, -0.3), at(b, -0.3), at(b, deep), at(a, deep)});
    p.setBrush(kStock);
    p.drawPolygon(QPolygonF{at(a, 0), at(b, 0), at(b, deep), at(a, deep)});
    const double lo = a + left / along, hi = b - left / along, floor = deep - left / down;
    const auto u = [&](double x) { return o.grooveReverse ? a + b - x : x; }; // from the side where it starts
    const auto number = [&](QPointF q, int n) { p.save(); p.setPen(Qt::white); QFont f = p.font(); f.setBold(true); p.setFont(f); p.drawText(QRectF(q - QPointF(12, 9), q + QPointF(12, 9)), Qt::AlignCenter, QString::number(n)); p.restore(); };
    constexpr int n = 5;
    const double w = (hi - lo) / (n * 0.8 + 0.2), gap = w * 0.8; // the blade, and from one plunge to the next
    const auto plunge = [&](double x, int k) {
        const double c = u(x);
        p.setPen(QPen(kInsert, 1.2));
        p.setBrush(QColor(kInsert.red(), kInsert.green(), kInsert.blue(), 45));
        p.drawPolygon(QPolygonF{at(c - w / 2, 0), at(c + w / 2, 0), at(c + w / 2, floor), at(c - w / 2, floor)});
        p.setPen(way());
        go(p, at(c, -0.1), at(c, floor) - into * 3);
        number(at(c, 0.16) + on * 9, k);
    };
    const double first = lo + w / 2;
    switch (o.grooveRough) {
    case GrooveRough::Side:
        for (int i = 0; i < n; ++i) plunge(first + i * gap, i + 1);
        break;
    case GrooveRough::Centre: {
        constexpr std::array order{2, 1, 3, 0, 4};
        for (int i = 0; i < n; ++i) plunge(first + order[static_cast<std::size_t>(i)] * gap, i + 1);
        break;
    }
    case GrooveRough::Alternate: {
        constexpr std::array order{0, 2, 4, 1, 3};
        for (int i = 0; i < n; ++i) plunge(first + order[static_cast<std::size_t>(i)] * gap, i + 1);
        break;
    }
    case GrooveRough::Layers: case GrooveRough::Turn: case GrooveRough::Dynamic: {
        const bool rolls = o.grooveRough == GrooveRough::Dynamic;
        const int rows = rolls ? 5 : 3;
        for (int i = 1; i <= rows; ++i) {
            const double d = floor * i / rows;
            const bool back = o.zigzag && i % 2 == 0;
            const double from = back ? hi - w / 2 : lo + w / 2, to = back ? lo + w / 2 : hi - w / 2, before = floor * (i - 1) / rows;
            p.setPen(way());
            if (rolls) {
                const double turn = (back ? -1 : 1) * 0.12;
                QPainterPath path(at(u(from), before - 0.02));
                path.quadTo(at(u(from), d), at(u(from + turn), d));
                path.lineTo(at(u(to - turn), d));
                path.quadTo(at(u(to), d), at(u(to), before - 0.02));
                p.setBrush(Qt::NoBrush);
                p.drawPath(path);
                arrowHead(p, at(u((from + to) / 2), d), (back != o.grooveReverse ? -on : on));
            } else {
                go(p, at(u(from), before), at(u(from), d));
                if (o.grooveRough == GrooveRough::Turn) go(p, at(u(from), d), at(u(to), d));
                else for (int k = 1; k < 4; ++k) { const double c = from + (to - from) * k / 3; go(p, at(u(c), before), at(u(c), d)); }
            }
            if (!rolls) number(at(u(from), d) - into * 10 + on * (back != o.grooveReverse ? -11 : 11), i);
        }
        measure(p, at(0.5, floor / rows), at(0.5, 2 * floor / rows), 0, mm(o.depthOfCut), "layer");
        if (rolls) { const QPointF q = at(u(lo + w / 2 + 0.03), floor / rows * 0.75); pointTo(p, q, q - into * 26 + on * (o.grooveReverse ? -26 : 26), o.rollRadius > 0 ? "R" + mm(o.rollRadius) : "R " + Text::tr("from the insert"), "rollRadius"); }
        break;
    }
    default: break;
    }
    const bool plunges = o.grooveRough == GrooveRough::Side || o.grooveRough == GrooveRough::Centre || o.grooveRough == GrooveRough::Alternate;
    if (plunges) {
        measure(p, at(u(first), floor), at(u(first + gap), floor), 0, o.stepover > 0 ? mm(o.stepover) : Text::tr("80 % of %1").arg(mm(t.width)), "stepover");
        if (o.peck > 0) { const double c = u(first + 2 * gap) ; measure(p, at(c, 0.3), at(c, 0.55), 0, mm(o.peck), "peck"); }
    }
    if (o.finishPass || o.grooveRough == GrooveRough::None) {
        p.setPen(outline(2));
        const auto line = [&](std::initializer_list<QPointF> q) { const QPolygonF l(q); p.drawPolyline(l); arrowHead(p, l.last(), l.last() - l[l.size() - 2]); };
        const auto inner = [&](double x, double d) { return at(u(x), d); };
        constexpr double in = 0.012;
        if (o.grooveFinish == GrooveFinish::OneCut) line({inner(a + in, -0.06), inner(a + in, deep - in), inner(b - in, deep - in), inner(b - in, -0.06)});
        else { line({inner(a + in, -0.06), inner(a + in, deep - in), inner(0.49, deep - in)}); line({inner(b - in, -0.06), inner(b - in, deep - in), inner(0.51, deep - in)}); }
    }
    if (left > 0) { const QPointF q = at(u(0.66), deep) - into * (left / 2); pointTo(p, q, q + into * 20 + on * 22, mm(o.grooveStock), "grooveStock"); }
    measure(p, at(0.03, 0) - into * 16, at(0.03, 0), 0, mm(o.clearance), "clearance");
}

void TurnPicture::thread(QPainter& p, const Operation& o, const Tool& t) {
    const bool in = t.inside();
    const std::vector<double> cuts = o.firstCut > 0 && o.threadDepth > 0 && o.pitch > 0 ? threadCuts(o) : std::vector<double>{};
    const ThreadShape& f = threadShape(o.threadForm);
    const double s = in ? -1 : 1, d = std::max(1e-6, o.threadDepth), low = std::min(62.0, height() * 0.36);
    // ---- One groove of the thread, with every cut in it. This part is to scale.
    const QRectF room = QRectF(rect()).adjusted(10, 24, -10, -low - 12);
    const double k = std::min(room.height() / (d * 1.15), room.width() * 0.5 / (d * (std::tan(rad(f.lead)) + std::tan(rad(f.trail))) + 1e-6));
    const double mid = room.left() + room.width() * 0.42, top = in ? room.bottom() : room.top();
    const auto at = [&](double z, double deep) { return QPointF(mid + z * k, top + s * deep * k); };
    p.setPen(Qt::NoPen);
    p.setBrush(kWork);
    p.drawRect(QRectF(QPointF(8, top), QPointF(width() - 8, in ? 8 : room.bottom() + 10)).normalized());
    const double lean = o.flankInfeed ? std::tan(rad(std::max(0.0, f.trail - (o.threadCycle ? 0.0 : o.flankFree)))) : 0;
    const double flat = t.tipFlat > 0 ? t.tipFlat / 2 : t.noseRadius * 0.5;
    for (std::size_t i = cuts.size(); i-- > 0;) {
        const double c = cuts[i], z = (d - c) * lean;
        const QPolygonF v{at(z - flat - c * std::tan(rad(f.lead)), 0), at(z - flat, c), at(z + flat, c), at(z + flat + c * std::tan(rad(f.trail)), 0)};
        p.setPen(QPen(kEdge, 1));
        p.setBrush(i + 1 == cuts.size() ? kInsert.darker(118) : i % 2 ? kInsert : kInsert.lighter(128));
        p.drawPolygon(v);
    }
    if (cuts.empty()) return;
    const double out = d * std::tan(rad(f.lead)) + flat;
    measure(p, at(-out - 0.12 * d, 0), at(-out - 0.12 * d, d), s * 14, mm(o.threadDepth), "threadDepth");
    const double right = d * (std::tan(rad(f.trail)) + lean) + flat;
    { const QPointF q = at((d - cuts[0]) * lean, cuts[0] * 0.5); pointTo(p, q, at(right, 0) + QPointF(30, s * 14), Text::tr("1st %1").arg(mm(o.firstCut)), "firstCut"); }
    if (o.threadAllowance > 0 && o.threadAllowance < d) { const QPointF q = at(0, d - o.threadAllowance / 2); pointTo(p, q, at(right, 0) + QPointF(30, s * 38), Text::tr("last %1").arg(mm(o.threadAllowance)), "threadAllowance"); }
    // ---- The thread from the side, with the way into it and out of it.
    const double y = height() - low / 2, half = low * 0.26, z0 = width() * 0.74, z1 = width() * 0.2, lead = o.pitch * std::max(1, o.threadStarts);
    p.setPen(Qt::NoPen);
    p.setBrush(kWork);
    p.drawRect(QRectF(QPointF(8, y), QPointF(z0, in ? y - half - 8 : height() - 8.0)).normalized());
    const double crest = y, root = y + s * half * 0.6, run = o.threadRunOut > 0 ? 18 : 0;
    p.setPen(QPen(kInsert, 1.4));
    { QPolygonF teeth; const int turns = 11; for (int i = 0; i <= 2 * turns; ++i) teeth << QPointF(z1 + run + (z0 - z1 - run) * i / (2.0 * turns), i % 2 ? root : crest); p.drawPolyline(teeth); }
    const double begin = z0 + std::min(52.0, width() * 0.16);
    p.setPen(way());
    go(p, {begin, root}, {z1 + run, root});
    if (run > 0) go(p, {z1 + run, root}, {z1 + run - std::abs(root - crest) - 8, crest - s * 8});
    else { p.setPen(way(true)); p.drawLine(QPointF(z1, root), QPointF(z1, crest - s * 12)); }
    measure(p, {z0, crest}, {begin, crest}, in ? -10 : 10, mm(threadRunIn(o)), "runIn");
    if (run > 0) pointTo(p, {z1 + run / 2, (root + crest) / 2}, {z1 - 24, crest - s * 8}, num(o.threadRunOut, 1) + " × " + mm(lead), "runOut");
    const int shown = static_cast<int>((cuts.size()));
    label(p, {(z0 + z1) / 2, crest - s * 12}, Text::tr("%1 × pitch %2").arg(shown).arg(mm(o.pitch)), "pitch");
}

void TurnPicture::drill(QPainter& p, const Operation& o, const Tool& t) {
    const bool centre = !t.centre.empty();
    const QRectF room = QRectF(rect()).adjusted(16, 24, -58, -26);
    const double y = room.center().y(), front = room.right();
    const double point = centre ? 0 : t.diameter / 2 / std::tan(rad(std::clamp(t.pointAngle, 11.0, 179.0) / 2));
    const double all = std::max(1e-6, o.depth + point), thick = std::clamp(t.diameter / all * room.width(), 26.0, room.height() * 0.5);
    const double tip = centre ? 0 : std::min(thick / 2 / std::tan(rad(std::clamp(t.pointAngle, 11.0, 179.0) / 2)), room.width() * 0.3);
    const double wide = room.width() - 22 - tip; // full diameter
    const auto x = [&](double depth) { return front - (o.depth > 0 ? depth / o.depth : 0) * wide; };
    p.setPen(Qt::NoPen);
    p.setBrush(kWork);
    p.drawRect(QRectF(QPointF(8, 8), QPointF(front, height() - 8)));
    p.setBrush(theme().sky);
    const double bottom = x(o.depth);
    if (centre) { // the pilot, and the cone that is as wide as the mouth
        const double mouth = std::min(room.height() * 0.8, room.width() * 0.5), pilot = mouth * std::clamp(t.diameter / std::max(t.diameter, t.centreMouth(o.depth)), 0.15, 1.0), cone = (mouth - pilot) / 2 * std::sqrt(3.0), from = front - cone;
        p.drawPolygon(QPolygonF{{front, y - mouth / 2}, {from, y - pilot / 2}, {bottom + pilot * 0.3, y - pilot / 2}, {bottom, y}, {bottom + pilot * 0.3, y + pilot / 2}, {from, y + pilot / 2}, {front, y + mouth / 2}});
        measure(p, {front, y - mouth / 2}, {front, y + mouth / 2}, 20, "⌀" + mm(t.centreMouth(o.depth)), "mouth");
        measure(p, {bottom, height() - 12.0}, {front, height() - 12.0}, 0, mm(o.depth), "holeDepth");
        measure(p, {front, 14}, {front + 26, 14}, 0, mm(o.clearance), "clearance");
        return;
    }
    p.drawPolygon(QPolygonF{{front, y - thick / 2}, {bottom, y - thick / 2}, {bottom - tip, y}, {bottom, y + thick / 2}, {front, y + thick / 2}});
    p.setPen(QPen(theme().error, 1.1, Qt::DashDotLine));
    p.drawLine(QPointF(bottom - tip - 10, y), QPointF(width() - 8.0, y));
    // Down with rapid where the hole is open, and then the pecks.
    const double start = o.drillStart == DrillStart::Surface ? 0 : o.drillStart == DrillStart::Depth ? std::min(o.startDepth, o.depth) : o.depth * 0.4;
    const double feeds = x(start) + 14;
    p.setPen(way(true));
    go(p, {width() - 14.0, y}, {feeds, y});
    p.setPen(way());
    const int pecks = o.peck > 0 ? static_cast<int>(std::ceil((all - start) / o.peck - 1e-9)) : 1;
    if (o.peck > 0 && pecks <= 40) {
        double from = feeds;
        for (int i = 1; i <= pecks; ++i) {
            const double at = std::max(bottom - tip, x(start + i * o.peck));
            go(p, {from, y}, {at, y});
            p.drawLine(QPointF(at, y - thick * 0.3), QPointF(at, y + thick * 0.3));
            from = at;
        }
        measure(p, {x(start + o.peck), y - thick / 2}, {x(start), y - thick / 2}, 14, mm(o.peck), "peck");
        if (pecks > 1 && o.peckShort) { const QPointF q(x(start + o.peck), y + thick * 0.3); pointTo(p, q, q + QPointF(16, thick * 0.2 + 16), "← " + mm(o.peckRetract), "peckRetract"); }
    } else go(p, {feeds, y}, {bottom - tip, y});
    measure(p, {bottom, height() - 14.0}, {front, height() - 14.0}, 0, mm(o.depth), "holeDepth");
    if (o.drillStart == DrillStart::Depth) measure(p, {x(start), 16}, {front, 16}, 0, mm(o.startDepth), "startDepth");
    if (o.drillStart == DrillStart::Surface) measure(p, {front, y}, {feeds, y}, 14, mm(o.clearance), "clearance"); else pointTo(p, {feeds, y}, {feeds + 16, y - thick / 2 - 14}, mm(o.clearance), "clearance");
    if (tip > 3) pointTo(p, {bottom - tip, y}, {bottom - tip + 4, y + thick / 2 + 16}, "+ " + mm(point), "");
}

void TurnPicture::cutOff(QPainter& p, const Operation& o, const Tool& t) {
    const double top = height() * 0.27, centre = height() - 22.0, radius = centre - top;
    const double face = width() * 0.56, blade = std::clamp(width() * 0.1, 22.0, 34.0), end = o.cutOffX > 0 ? centre - radius * 0.16 : o.cutOffX < 0 ? centre + 8 : centre;
    p.setPen(Qt::NoPen);
    p.setBrush(kWork);
    p.drawRect(QRectF(QPointF(8, top), QPointF(face - blade, height() - 8)));
    const double edge = o.edgeBreak > 0 ? 11 : 0;
    p.setBrush(kWork.lighter(122)); // the finished part, which comes loose
    p.drawPolygon(QPolygonF{{face, height() - 8.0}, {face, top + edge}, {face + edge, top}, {width() * 0.86, top}, {width() * 0.86, height() - 8.0}});
    p.setBrush(kStock);
    p.drawRect(QRectF(QPointF(face - blade, end), QPointF(face, height() - 8)));
    const double slow = o.slowLast > 0 ? radius * 0.36 : 0;
    if (slow > 0) { p.setBrush(QColor(kInsert.red(), kInsert.green(), kInsert.blue(), 70)); p.drawRect(QRectF(QPointF(face - blade, end - slow), QPointF(face, end))); }
    p.setPen(QPen(theme().error, 1.1, Qt::DashDotLine));
    p.drawLine(QPointF(8, centre), QPointF(width() - 8.0, centre));
    // The blade on its way in.
    const double tip = top + radius * 0.22;
    p.setPen(QPen(kEdge, 1.2));
    p.setBrush(kInsert);
    p.drawRect(QRectF(QPointF(face - blade, 8), QPointF(face, tip)));
    p.setPen(way());
    const double c = face - blade / 2;
    if (o.peck > 0) { const int n = 4; for (int i = 0; i < n; ++i) go(p, {c, tip + 3 + (end - tip - 3) * i / n}, {c, tip + 3 + (end - tip - 3) * (i + 1) / n}); }
    else go(p, {c, tip + 3}, {c, end});
    measure(p, {face - blade, 18}, {face, 18}, 0, mm(t.width), "");
    if (o.peck > 0) { const double one = (end - tip - 3) / 4; measure(p, {face - blade, tip + 3 + one}, {face - blade, tip + 3 + 2 * one}, 16, mm(o.peck), "peck"); }
    if (slow > 0) measure(p, {face, end}, {face, end - slow}, -18, mm(o.slowLast) + "  " + num(o.slowFeed, 0) + " %", "slowLast");
    if (edge > 0) pointTo(p, {face + edge / 2, top + edge / 2}, {face + 44, top - 16}, mm(o.edgeBreak) + " × 45°", "edgeBreak");
    measure(p, {width() * 0.2, top - 14}, {width() * 0.2, top}, 0, mm(o.clearance), "clearance");
    pointTo(p, {c, end}, {face - blade - 34, end - 14}, "⌀" + mm(2 * o.cutOffX), "endDiameter");
    if (o.limits.zEnd) { p.setPen(outline(1.4)); p.drawLine(QPointF(face, 8), QPointF(face, height() - 8.0)); pointTo(p, {face, centre - 4}, {width() * 0.86, centre - 12}, "Z" + mm(*o.limits.zEnd), "zEnd"); }
}
