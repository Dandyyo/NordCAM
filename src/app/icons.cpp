#include "icons.hpp"
#include "core/simulate.hpp"
#include "theme.hpp"
#include <QFile>
#include <QIconEngine>
#include <QSvgRenderer>
#include <functional>
#include <memory>
#include <QPainter>
#include <QHash>
#include <QPainterPath>
#include <QStringList>

using namespace nc;
namespace {
// Pictures are painted again for every size, so they are sharp on every screen.
class Picture : public QIconEngine {
public:
    using Paint = std::function<void(QPainter&, bool on)>;
    Picture(Paint f, QSizeF size) : paint_(std::move(f)), size_(size) {}
    void paint(QPainter* p, const QRect& to, QIcon::Mode mode, QIcon::State state) override {
        const double k = std::min(to.width() / size_.width(), to.height() / size_.height());
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        if (mode == QIcon::Disabled) p->setOpacity(p->opacity() * 0.35);
        p->translate(QRectF(to).center());
        p->scale(k, k);
        p->translate(-size_.width() / 2, -size_.height() / 2);
        paint_(*p, state == QIcon::On);
        p->restore();
    }
    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override {
        QPixmap pm(size);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        paint(&p, QRect({}, size), mode, state);
        return pm;
    }
    [[nodiscard]] QIconEngine* clone() const override { return new Picture(*this); }
private:
    Paint paint_;
    QSizeF size_;
};
template <class F> QIcon draw(F f, QSizeF size = {96, 96}) { return QIcon(new Picture([f](QPainter& p, bool) { f(p); }, size)); }
const QColor kMetal(150, 162, 175), kDark(48, 58, 68), kInsert(236, 184, 40);
QColor cutColour() { return theme().accent; }
} // namespace

QIcon toolIcon(const Tool& t) {
    return draw([=](QPainter& p) {
        Region s = t.outline();
        if (!t.centre.empty() && t.kind == ToolKind::Drill) { for (Point& q : s.back()) q.z = std::min(q.z, t.centreProfile().back().z + t.bodyDiameter / 2); s = unite(s, {}); }
        else if (t.kind == ToolKind::Drill) for (Point& q : s[0]) q.z = std::min(q.z, t.diameter * 3);
        if (t.milling()) { // the end of the tool; the rest of a long one says nothing
            const double end = std::max(s[0].size() > 1 ? bounds({s[0]})->zMax * 1.3 : 0.0, t.largest() * 1.4);
            for (Polyline& part : s) for (Point& q : part) q.z = std::min(q.z, end);
        }
        const Box b = *bounds(s);
        // What holds it tells an inside tool from an outside one: a shank above, or a bar behind.
        const bool held = t.groove() || (t.inside() && !t.onAxis());
        const double k = (held && !t.groove() ? 56.0 : 74.0) / std::max({b.zMax - b.zMin, b.xMax - b.xMin, 0.1});
        const QPointF middle = !held ? QPointF(48, 48) : t.facing() ? QPointF(48, 40) : t.groove() ? QPointF(30, 48) : QPointF(36, 40);
        p.setPen(QPen(kDark, 3));
        if (held) {
            p.setBrush(kMetal);
            p.drawRect(t.facing() ? QRectF(46, 30, 46, 48) : t.kind == ToolKind::Groove ? QRectF(25, 8, 52, 42) : t.groove() ? QRectF(25, 48, 67, 38) : QRectF(40, 34, 52, 44));
        }
        p.setBrush(t.kind == ToolKind::Drill ? kMetal : kInsert);
        QPolygonF poly;
        for (const Polyline& part : s) {
        if (t.milling() && &part != &s[0]) p.setBrush(kMetal);
        poly.clear();
        for (Point q : part) poly << middle + QPointF((q.z - (b.zMin + b.zMax) / 2) * k, -(q.x - (b.xMin + b.xMax) / 2) * k);
        p.drawPolygon(poly);
        }
        if (!t.groove() && !t.onAxis()) { p.setBrush(kDark); p.drawEllipse(poly.boundingRect().center(), 7, 7); }
    });
}
namespace {
void drawOutline(QPainter& p, const Region& s, QRectF to) {
    const Box b = *bounds(s);
    const double k = std::min(to.width() / (b.zMax - b.zMin), to.height() / (b.xMax - b.xMin));
    for (const Polyline& part : s) {
        QPolygonF poly;
        for (const Point q : part) poly << QPointF(to.center().x() + (q.z - (b.zMin + b.zMax) / 2) * k, to.center().y() - (q.x - (b.xMin + b.xMax) / 2) * k);
        p.drawPolygon(poly);
    }
}
} // namespace
QIcon insertIcon(char letter) {
    return draw([=](QPainter& p) {
        Tool t;
        t.insert = std::string(1, letter);
        const InsertShape* s = insertShape(t.insert);
        t.tipAngle = s->angle > 0 ? s->angle : 80;
        t.leadAngle = 90 - t.tipAngle / 2; // the corner straight down
        t.noseRadius = letter == 'R' ? t.inscribed / 2 : 0.6;
        p.setPen(QPen(kDark, 3));
        p.setBrush(kInsert);
        drawOutline(p, {t.shape()}, {8, 8, 80, 80});
        p.setBrush(kDark);
        p.drawEllipse(QPointF(48, 48), 6, 6);
    });
}
QIcon holderIcon(const HolderStyle& h) {
    return draw([=](QPainter& p) {
        Tool t;
        // The insert that is usual with this angle.
        const double lean = h.endCutting ? h.angle - 90 : 90 - h.angle;
        applyInsertCode(t, h.straight && h.angle > 60 && h.angle < 74 ? "VNMG 160408" : h.angle > 100 ? "DNMG 110408" : h.angle < 90 || lean < -0.1 ? (h.angle < 75 ? "SNMG 120408" : "CNMG 120408") : "CNMG 120408");
        setHolderStyle(t, h.letter);
        const Polyline s = t.shape();
        const Box b = *bounds({s});
        const double k = 40.0 / std::max(b.zMax - b.zMin, b.xMax - b.xMin);
        QPolygonF poly;
        for (const Point q : s) poly << QPointF(14 + (q.z - b.zMin) * k, 88 - (q.x - b.xMin) * k);
        const QPointF c = poly.boundingRect().center();
        p.setPen(QPen(kDark, 3));
        p.setBrush(kMetal);
        const double shift = h.straight ? 0 : 14;
        p.drawPolygon(QPolygonF({{c.x() - 12, c.y()}, {c.x() - 16 + shift, 34}, {c.x() - 16 + shift, 2}, {c.x() + 20 + shift, 2}, {c.x() + 20 + shift, 34}, {c.x() + 16, c.y()}}));
        p.setBrush(kInsert);
        p.drawPolygon(poly);
        // The edge that does the work.
        const double a = radians(180.0 - t.leadAngle - (h.endCutting ? t.tipAngle : 0.0));
        const QPointF nose(14 + (-b.zMin) * k, 88 - (-b.xMin) * k);
        p.setPen(QPen(cutColour(), 7, Qt::SolidLine, Qt::RoundCap));
        const QPointF out = h.endCutting ? QPointF(std::sin(a), std::cos(a)) : QPointF(-std::sin(a), -std::cos(a));
        const QPointF start = nose + out * t.noseRadius * k;
        p.drawLine(start, start + QPointF(std::cos(a), -std::sin(a)) * 28);
    });
}
QIcon threadIcon(ThreadForm f) {
    return draw([=](QPainter& p) {
    Tool t;
    t.kind = ToolKind::Thread;
    t.threadForm = f;
    t.fullProfile = true;
    t.pitchMin = t.pitchMax = 3;
    fitThreadInsert(t);
    ThreadCut c;
    c.low = {-100, 0};
    c.high = {100, 0};
    c.lead = 3;
    for (const Point q : t.shape()) c.tooth.push_back({q.z, q.x + t.noseRadius});
    const double depth = threadTooth(f, 3, false).depth;
    QPolygonF poly;
    poly << QPointF(0, 78);
    for (int x = 0; x <= 132; ++x) poly << QPointF(x, 62 - threadedRadius({c}, x / 14.0, 0, depth) * 14 * 1.3);
    poly << QPointF(132, 78);
    p.setPen(QPen(kDark, 3));
    p.setBrush(kInsert);
    p.drawPolygon(poly);
    }, {132, 78});
}
QIcon processIcon(Process process) {
    return draw([=](QPainter& p) {
        QPainterPath part;
        part.moveTo(4, 92); part.lineTo(4, 34); part.lineTo(38, 34); part.lineTo(38, 58); part.lineTo(86, 58); part.lineTo(86, 92); part.closeSubpath();
        if (process == Process::Groove || process == Process::CutOff) {
            part = {};
            part.moveTo(4, 92); part.lineTo(4, 40); part.lineTo(40, 40); part.lineTo(40, process == Process::CutOff ? 88 : 64);
            part.lineTo(56, process == Process::CutOff ? 88 : 64); part.lineTo(56, 40); part.lineTo(92, 40); part.lineTo(92, 92); part.closeSubpath();
        }
        if (process == Process::Code) {
            QFont f = p.font(); f.setPixelSize(34); f.setBold(true);
            p.setFont(f); p.setPen(kInsert); p.drawText(QRect(0, 0, 96, 96), Qt::AlignCenter, QStringLiteral("G M"));
            return;
        }
        p.setPen(QPen(kDark, 3)); p.setBrush(kMetal);
        if (process == Process::Transfer) { // two chucks with the part between them
            p.drawRect(4, 16, 16, 64); p.drawRect(76, 16, 16, 64);
            p.setBrush(kInsert); p.drawRect(20, 38, 34, 20);
            p.setPen(QPen(cutColour(), 5, Qt::SolidLine, Qt::RoundCap)); p.drawLine(30, 24, 66, 24); p.drawLine(66, 24, 57, 16); p.drawLine(66, 24, 57, 32);
            p.drawLine(66, 72, 30, 72); p.drawLine(30, 72, 39, 64); p.drawLine(30, 72, 39, 80);
            return;
        }
        if (process == Process::Holes) { // seen from the front, with one hole being made
            p.drawEllipse(QPointF(46, 50), 40, 40);
            p.setBrush(kDark);
            for (const double a : {90.0, 162.0, 234.0, 306.0}) p.drawEllipse(QPointF(46 + 25 * std::cos(radians(a)), 50 - 25 * std::sin(radians(a))), 6, 6);
            p.setBrush(kInsert);
            p.drawPolygon(QPolygonF({{70, 42}, {62, 34}, {62, 2}, {78, 2}, {78, 34}}));
            return;
        }
        if (process == Process::MillContour) { // the tool on its way around a part, seen from above
            p.drawRoundedRect(8, 30, 54, 56, 12, 12);
            p.setPen(QPen(cutColour(), 5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)); p.setBrush(Qt::NoBrush);
            QPainterPath go; go.moveTo(30, 16); go.lineTo(58, 16); go.arcTo(QRectF(46, 16, 32, 32), 90, -90); go.lineTo(78, 78); p.drawPath(go);
            p.setPen(QPen(kDark, 3)); p.setBrush(kInsert); p.drawEllipse(QPointF(22, 16), 13, 13);
            return;
        }
        if (process == Process::MillRough) { // a pocket with the way of the tool in it
            p.drawRoundedRect(4, 10, 88, 76, 10, 10);
            p.setBrush(kDark); p.drawRoundedRect(14, 20, 68, 56, 12, 12);
            p.setPen(QPen(cutColour(), 4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPolyline(QPolygonF({{38, 48}, {60, 48}, {60, 58}, {34, 58}, {34, 38}, {71, 38}, {71, 67}, {25, 67}, {25, 29}, {71, 29}}));
            p.setPen(QPen(kDark, 3)); p.setBrush(kInsert); p.drawEllipse(QPointF(38, 48), 10, 10);
            return;
        }
        if (process == Process::MillDynamic) { // the same pocket, with many thin cuts from one side
            p.drawRoundedRect(4, 10, 88, 76, 10, 10);
            p.setBrush(kDark); p.drawRoundedRect(14, 20, 68, 56, 12, 12);
            p.setPen(QPen(cutColour(), 4, Qt::SolidLine, Qt::RoundCap)); p.setBrush(Qt::NoBrush);
            for (int k = 0; k < 4; ++k) p.drawArc(QRectF(-14 + 11 * k, 25, 46, 46), -62 * 16, 124 * 16);
            p.setPen(QPen(kDark, 3)); p.setBrush(kInsert); p.drawEllipse(QPointF(68, 48), 10, 10);
            return;
        }
        if (process == Process::Mill3D) { // a ball nose on its way over a hill
            QPainterPath hill; hill.moveTo(2, 90); hill.lineTo(2, 74); hill.cubicTo(24, 74, 26, 44, 48, 44); hill.cubicTo(70, 44, 72, 74, 94, 74); hill.lineTo(94, 90); hill.closeSubpath();
            p.drawPath(hill);
            p.setPen(QPen(cutColour(), 4, Qt::SolidLine, Qt::RoundCap)); p.setBrush(Qt::NoBrush);
            for (int k = 1; k < 3; ++k) { QPainterPath go; const double y = 11.0 * k; go.moveTo(6 + 7 * k, 76 + 0.4 * y); go.cubicTo(30, 74 + 0.3 * y, 32, 48 + y, 48, 48 + y); go.cubicTo(64, 48 + y, 66, 74 + 0.3 * y, 90 - 7 * k, 76 + 0.4 * y); p.drawPath(go); }
            p.setPen(QPen(kDark, 3)); p.setBrush(kInsert);
            QPainterPath ball; ball.moveTo(35, 4); ball.lineTo(35, 29); ball.arcTo(QRectF(35, 16, 26, 26), 180, 180); ball.lineTo(61, 4); ball.closeSubpath(); p.drawPath(ball);
            return;
        }
        if (process == Process::MillThread) { // a cut through the hole, with the cutter in it
            p.drawRect(4, 14, 88, 74);
            QPolygonF hole{{26, 13}};
            for (int y = 18; y < 78; y += 12) hole << QPointF(26, y) << QPointF(18, y + 6);
            hole << QPointF(26, 82) << QPointF(70, 82);
            for (int y = 76; y > 16; y -= 12) hole << QPointF(70, y) << QPointF(78, y - 6);
            hole << QPointF(70, 13);
            p.setBrush(kDark); p.drawPolygon(hole);
            p.setBrush(kInsert); p.drawPolygon(QPolygonF({{34, 2}, {52, 2}, {52, 48}, {60, 48}, {66, 54}, {60, 60}, {26, 60}, {20, 54}, {26, 48}, {34, 48}}));
            p.setPen(QPen(cutColour(), 5, Qt::SolidLine, Qt::RoundCap)); p.drawArc(30, 64, 34, 14, 200 * 16, 260 * 16);
            return;
        }
        if (process == Process::Drill) { p.drawRect(4, 20, 80, 56); p.setBrush(kInsert); p.drawPolygon(QPolygonF({{26, 48}, {40, 36}, {94, 36}, {94, 60}, {40, 60}})); return; }
        p.drawPath(part);
        p.setBrush(Qt::NoBrush); p.setPen(QPen(cutColour(), 5, Qt::SolidLine, Qt::RoundCap));
        switch (process) {
        case Process::Rough: for (int y : {14, 28, 44}) p.drawLine(92, y, y > 30 ? 46 : 8, y > 30 ? y : y - 4); break;
        case Process::Contour: p.drawPolyline(QPolygonF({{93, 50}, {46, 50}, {46, 26}, {6, 26}})); break;
        case Process::Groove: case Process::CutOff: p.drawLine(48, 8, 48, process == Process::CutOff ? 80 : 56); break;
        case Process::Thread: for (int x = 44; x < 86; x += 10) p.drawPolyline(QPolygonF({{double(x), 58}, {double(x) + 5, 68}, {double(x) + 10, 58}})); break;
        default: break;
        }
    });
}

// Common commands have the pictures people know from other programs (Tabler Icons).
static QIcon iconFile(const QString& name, const QColor& usual, const QColor& lit) {
    static const QHash<QString, QString> files{
        {"document", "file-settings"}, {"workgroups", "stack-2"}, {"geometry", "geometry"}, {"dimensions", "ruler-measure"}, {"solids", "cube"}, {"bag", "briefcase"}, {"sim", "player-play"}, {"post", "code"}, {"report", "clipboard-list"},
        {"view", "eye"}, {"eye_off", "eye-off"}, {"balloon", "help-circle"}, {"save", "device-floppy"}, {"open", "folder-open"}, {"import", "file-import"}, {"new", "file-plus"}, {"undo", "arrow-back-up"}, {"redo", "arrow-forward-up"},
        {"trash", "trash"}, {"lock", "lock"}, {"off", "power"}, {"rewind", "player-skip-back"}, {"play", "player-play"}, {"pause", "player-pause"}, {"step", "arrow-bar-to-right"}, {"next_op", "player-track-next"}, {"prev_op", "player-track-prev"}, {"to_end", "player-skip-forward"},
        {"labels", "tag"}, {"model", "cube-plus"}, {"plus", "plus"}, {"fold", "minus"}, {"close", "x"}, {"alert", "alert-triangle"}, {"pick_auto", "wand"}, {"find", "list-search"}};
    const QString file = files.value(name);
    if (file.isEmpty()) return {};
    QFile f(":/icons/" + file + ".svg");
    const QByteArray svg = f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    const auto in = [&](const QColor& c) { QByteArray s = svg; return std::make_shared<QSvgRenderer>(s.replace("currentColor", c.name().toLatin1())); };
    return QIcon(new Picture([off = in(usual), on = in(lit)](QPainter& p, bool chosen) { (chosen ? on : off)->render(&p, QRectF(0, 0, 24, 24)); }, {24, 24}));
}
QIcon uiIcon(const QString& name, const QColor& colour) { return iconFile(name, colour, colour); }
QIcon markedIcon(const QString& name) {
    const QColor mark = theme().warn;
    return QIcon(new Picture([icon = uiIcon(name), mark](QPainter& p, bool chosen) {
        icon.paint(&p, QRect(0, 0, 24, 24), Qt::AlignCenter, QIcon::Normal, chosen ? QIcon::On : QIcon::Off);
        p.setPen(Qt::NoPen);
        p.setBrush(mark);
        p.drawEllipse(QPointF(20, 4), 3.6, 3.6);
    }, {24, 24}));
}

// A tiny drawing language on a 32 x 32 grid. Upper case is the feature that is made,
// lower case is what it is made from:
//   L x y x y   line      C x y r  circle     A x y r a0 sweep  arc     P x y  point
//   R x y w h   box       F x y w h  filled box   T x y text    Z closed polygon: n x y ...
QIcon uiIcon(const QString& name) {
    static const QHash<QString, QString> pictures{
        {"op_stop", "Z 8 11 4 21 4 28 11 28 21 21 28 11 28 4 21 4 11 T 16 21 M1"}, {"point", "P 16 16"}, {"line", "L 5 27 27 5 p 5 27 p 27 5"}, {"circle", "C 16 16 11"}, {"shape", "R 4 5 12 9 C 23 9 5 Z 3 10 28 16 17 22 28"},
        {"curve", "A 10 16 7 0 180 A 24 16 7 180 180"}, {"corner", "L 5 27 5 14 L 14 5 27 5 A 14 14 9 90 90"}, {"solidgeo", "r 5 12 14 14 l 5 12 12 5 l 19 12 26 5 l 12 5 26 5 l 26 5 26 19 l 26 19 19 26 L 5 26 19 26 L 19 12 19 26"},
        {"connect", "l 5 27 27 5 l 5 5 27 27 S 16 16"}, {"expert", "r 4 5 24 22 l 4 12 28 12 l 4 19 28 19 l 12 5 12 27 l 20 5 20 27 L 14 15 18 15"},
        {"p_explicit", "T 16 18 x,y P 16 26"}, {"p_polar", "l 5 26 27 26 l 5 26 23 9 a 5 26 13 0 42 P 23 9"}, {"p_bolt", "c 16 16 10 P 16 6 P 25 21 P 7 21"},
        {"p_matrix", "P 7 7 P 16 7 P 25 7 P 7 16 P 16 16 P 25 16 P 7 25 P 16 25 P 25 25"}, {"p_centre", "c 16 16 11 P 16 16"}, {"p_middle", "l 5 24 27 8 p 5 24 p 27 8 P 16 16"},
        {"p_arc", "c 16 16 10 l 16 16 24 10 P 24 10"}, {"mouse_point", "P 8 8 M 14 12"}, {"p_cross", "l 5 27 27 5 l 5 9 27 23 P 17 16"},
        {"l_two", "L 6 26 26 6 p 6 26 p 26 6"}, {"l_angle", "L 5 26 25 8 l 5 26 27 26 p 5 26"}, {"l_tangent", "c 12 20 8 L 6 5 29 22"}, {"l_parallel", "l 4 20 20 4 L 11 27 27 11"},
        {"l_normal", "l 4 26 28 26 L 16 26 16 5 p 16 5"}, {"l_axis", "L 8 26 8 5 L 8 26 28 26"}, {"mouse_line", "L 4 10 14 4 M 14 12"},
        {"c_centre", "C 16 16 11 p 16 16 l 16 16 24 8"}, {"c_edge", "C 16 16 11 p 16 16 p 27 16"}, {"c_two", "C 16 16 11 p 8 8 p 24 8"}, {"c_touch", "C 16 16 9 l 3 7 29 7 l 7 3 7 29"}, {"c_three", "C 16 16 9 l 3 7 29 7 l 7 3 7 29 l 27 10 14 29"},
        {"mouse_circle", "C 11 11 7 M 16 13"}, {"s_text", "T 16 23 Aa"}, {"s_offset", "r 9 9 14 14 R 4 4 24 24"}, {"s_rectangle", "R 4 8 24 16"}, {"s_polygon", "Z 6 16 4 27 10 27 22 16 28 5 22 5 10"},
        {"s_ellipse", "E 16 16 13 7"}, {"s_gear", "C 16 16 4 Z 16 14 3 18 3 19 8 24 8 24 13 29 14 29 18 24 19 24 24 19 24 18 29 14 29 13 24 8 24 8 19 3 18 8 13"}, {"s_cam", "A 16 16 8 90 180 A 14 16 12 -90 180 c 15 16 3"},
        {"s_combine", "C 12 16 8 C 20 16 8"}, {"mouse_shape", "R 3 4 14 10 M 14 12"}, {"b_line", "p 4 24 p 12 8 p 20 22 p 28 6 L 4 24 12 8 L 12 8 20 22 L 20 22 28 6"}, {"b_curve", "p 4 16 p 16 16 p 28 16 A 10 16 6 0 180 A 22 16 6 180 180"},
        {"b_control", "p 4 26 p 10 4 p 28 6 l 4 26 10 4 l 10 4 28 6 A 28 30 24 92 80"}, {"b_segment", "a 16 24 14 0 180 L 2 24 8 13 L 8 13 24 13 L 24 13 30 24"},
        {"f_fillet", "l 5 27 5 14 l 14 5 27 5 A 14 14 9 90 90"}, {"f_side", "l 5 27 5 14 l 14 5 27 5 L 5 14 14 5 T 22 20 a"}, {"f_depth", "l 5 27 5 14 l 14 5 27 5 L 5 14 14 5 l 5 5 10 10"}, {"f_length", "l 5 27 5 14 l 14 5 27 5 L 5 14 14 5 T 22 24 L"},
        {"g_extract", "r 5 9 18 18 L 5 9 23 9 L 23 9 23 27"}, {"g_holes", "r 4 6 24 20 C 11 16 4 C 22 16 4"}, {"g_section", "r 5 5 22 22 L 2 16 30 16"}, {"g_spun", "l 3 26 29 26 L 5 26 5 18 L 5 18 14 18 L 14 18 14 8 L 14 8 28 8"}, {"g_outline", "R 4 4 24 24 c 16 16 7"},
        {"cs", "L 7 25 7 5 L 7 25 27 25 l 7 25 19 13"},
        {"tools", "l 18 14 28 4 l 14 18 4 28 Z 4 12 10 22 10 22 20 12 22"}, {"cam", "r 3 16 22 12 L 28 10 14 10 L 14 10 14 14 T 22 9 T"},
       
        {"dim_text", "T 16 23 ABC"}, {"dim_aligned", "l 5 22 20 5 L 11 28 26 11 l 5 22 12 29 l 20 5 27 12"}, {"dim_h", "l 5 5 5 24 l 27 5 27 24 L 5 20 27 20"}, {"dim_v", "l 5 5 24 5 l 5 27 24 27 L 20 5 20 27"}, {"dim_oh", "l 5 5 5 27 l 24 12 24 24 L 5 20 24 20 T 12 14 0"}, {"dim_ov", "l 5 27 27 27 l 12 8 24 8 L 20 8 20 27 T 10 20 0"},
        {"dim_point", "p 7 25 L 7 25 18 12 T 22 11 x,y"}, {"dim_angle", "l 5 27 28 27 l 5 27 22 8 A 5 27 16 0 48"}, {"dim_radius", "c 14 18 10 L 14 18 24 8 T 26 9 R"}, {"dim_diameter", "c 16 16 11 L 8 24 24 8"}, {"dim_ah", "L 5 26 22 8 l 5 26 28 26 T 24 22 H"}, {"dim_av", "L 6 28 22 12 l 6 28 6 4 T 16 9 V"},
        {"sphere", "C 16 16 11 e 16 16 11 4"}, {"cuboid", "R 4 11 16 16 L 4 11 11 4 L 20 11 28 4 L 11 4 28 4 L 28 4 28 20 L 28 20 20 27"}, {"cylinder", "E 16 7 9 4 L 7 7 7 25 L 25 7 25 25 A 16 25 9 180 180"}, {"extrude", "r 4 16 12 12 L 16 16 28 4 L 4 16 16 4 L 16 28 28 16 L 16 4 28 4 L 28 4 28 16"},
        {"revolve", "l 16 3 16 29 e 16 20 12 5 L 16 8 24 8 L 24 8 28 20"}, {"loft", "r 11 3 10 6 r 4 22 24 7 L 11 9 4 22 L 21 9 28 22"}, {"sweep", "c 7 24 4 A 7 6 18 -90 80 L 3 24 3 20"}, {"solidify", "r 6 6 20 20 F 10 10 12 12"},
        {"offset3", "R 3 3 26 26 r 9 9 14 14"}, {"shell", "L 4 6 4 27 L 4 27 28 27 L 28 27 28 6 l 9 6 9 22 l 9 22 23 22 l 23 22 23 6"}, {"round", "L 5 27 5 14 L 14 5 27 5 A 14 14 9 90 90"}, {"chamfer3", "L 5 27 5 14 L 5 14 14 5 L 14 5 27 5"}, {"unstitch", "R 3 10 11 14 R 18 10 11 14"}, {"heal", "F 13 5 6 22 F 5 13 22 6"}, {"draft", "Z 4 9 5 23 5 28 27 4 27"},
        {"slice", "r 6 6 20 20 L 2 26 30 6"}, {"swap", "L 4 11 27 11 L 27 11 22 6 L 28 21 5 21 L 5 21 10 26"}, {"replace", "r 3 5 11 11 R 18 16 11 11 L 14 10 22 14"}, {"add", "C 12 16 8 C 20 16 8 T 27 9 +"}, {"subtract", "C 12 16 8 c 20 16 8 T 27 9 -"}, {"intersect", "c 12 16 8 c 20 16 8 F 14 12 4 8"}, {"separate", "R 3 10 10 12 C 23 16 6"},
        {"align", "l 3 16 29 16 R 8 9 16 14"}, {"move", "L 16 4 16 28 L 4 16 28 16 L 16 4 12 8 L 16 4 20 8 L 28 16 24 12 L 28 16 24 20"}, {"mirror", "l 16 3 16 29 Z 3 3 26 13 26 13 8 z 3 29 26 19 26 19 8"},
        {"sheet_plane", "Z 4 9 8 29 8 23 24 3 24"}, {"sheet_extrude", "l 4 26 14 26 L 4 26 12 6 L 14 26 24 6 L 12 6 24 6"}, {"sheet_revolve", "e 16 7 10 3 L 6 7 9 26 L 26 7 23 26 e 16 26 7 3"}, {"coons", "A 16 30 20 45 90 A 16 2 20 225 90 L 3 9 2 22 L 29 9 30 22"}, {"sheet_face", "l 4 11 11 4 l 11 4 28 4 l 28 4 28 20 F 4 11 16 16"}, {"stitch", "R 3 8 12 16 R 17 8 12 16 L 13 12 19 12 L 13 20 19 20"}, {"extend", "r 9 9 14 14 L 23 16 30 16 L 30 16 27 13 L 30 16 27 19"}, {"sheets", "Z 4 9 5 29 5 23 15 3 15 Z 4 9 17 29 17 23 27 3 27"}, {"advanced", "r 5 5 22 22 A 14 14 9 90 90 L 9 20 23 20"},
        {"cs_xz", "L 6 26 6 6 L 6 26 28 26 T 14 12 X T 24 22 Z"}, {"cs_xy", "L 6 26 6 6 L 6 26 28 26 T 14 12 Y T 24 22 X"}, {"cs_yz", "L 6 26 6 6 L 6 26 28 26 T 14 12 Y T 24 22 Z"}, {"cs_face", "F 5 12 15 15 L 12 19 26 6"}, {"cs_points", "P 6 26 P 26 26 P 6 6 l 6 26 26 26 l 6 26 6 6"}, {"cs_flip", "L 12 28 12 5 L 12 5 7 10 L 20 5 20 28 L 20 28 25 23"}, {"cs_origin", "C 16 16 5 l 16 3 16 29 l 3 16 29 16"}, {"cs_edit", "T 16 22 123"},
        {"view_fit", "L 4 10 4 4 L 4 4 10 4 L 22 4 28 4 L 28 4 28 10 L 28 22 28 28 L 28 28 22 28 L 10 28 4 28 L 4 28 4 22"}, {"view_plane", "R 6 6 20 20"}, {"one_spindle", "R 4 7 7 18 L 11 12 20 12 L 20 12 20 20 L 20 20 11 20 l 25 7 25 25"}, {"spindles_close", "R 3 8 6 16 R 23 8 6 16 l 11 16 21 16 l 14 13 11 16 l 11 16 14 19 l 18 13 21 16 l 21 16 18 19"}, {"view_face", "C 16 16 11 c 16 16 4"}, {"view_iso", "l 16 3 28 10 l 28 10 28 22 l 28 22 16 29 l 16 29 4 22 l 4 22 4 10 l 4 10 16 3 L 16 16 28 10 L 16 16 4 10 L 16 16 16 29"}, {"view_top", "Z 4 16 6 28 16 16 26 4 16"},
        {"pick_bodies", "F 6 6 20 20"}, {"pick_faces", "r 5 5 22 22 F 9 9 14 14"}, {"pick_edges", "l 5 27 5 5 L 5 5 27 5"}, {"pick_points", "l 5 27 5 5 l 5 5 27 5 P 5 5"}, {"pick_holes", "r 4 6 24 20 C 16 16 6"}, {"pick_outlines", "R 7 7 18 18 l 7 7 3 3 l 25 7 29 3 l 25 25 29 29 l 7 25 3 29"}, {"paths", "l 3 26 28 26 L 28 8 6 8 L 6 13 28 13 L 28 18 6 18"}, {"part", "R 4 12 11 14 R 15 7 13 24"}, {"stock", "F 4 8 24 16"},
        {"cut_open", "Z 6 16 3 27 9 16 16 16 29 5 23 5 9"}, {"compare", "L 4 26 4 14 L 4 14 14 14 L 14 14 14 8 L 14 8 28 8 l 4 20 18 20 l 18 20 18 13 l 18 13 28 13"}, {"glass", "r 6 6 20 20 c 16 16 6"},
        {"arc_ccw", "A 16 18 9 0 180 L 7 18 3 13 L 7 18 12 14"}, {"arc_cw", "A 16 18 9 0 180 L 25 18 20 14 L 25 18 29 13"}, {"return", "L 26 7 26 18 L 26 18 7 18 L 7 18 13 12 L 7 18 13 24"},
        {"library", "R 4 5 6 22 R 11 5 6 22 Z 4 19 8 24 6 29 25 24 27 l 7 9 7 13 l 14 9 14 13"}, {"operations", "L 5 8 27 8 L 5 16 27 16 L 5 24 27 24"}, {"one", "L 7 25 25 7"}, {"many", "L 3 25 15 7 L 10 25 22 7 L 17 25 29 7"},};
    if (const QIcon file = iconFile(name, theme().icon(), theme().accent); !file.isNull()) return file;
    const QStringList w = pictures.value(name, "T 16 22 ?").split(' ');
    return draw([w, dark = theme().icon()](QPainter& p) {
        p.scale(3, 3);
        qsizetype i = 0;
        const auto n = [&] { return i < w.size() ? w[i++].toDouble() : 0.0; };
        while (i < w.size()) {
            const char c = w[i++].at(0).toLatin1();
            const bool solid = c >= 'A' && c <= 'Z';
            const QColor ink = solid ? cutColour() : dark;
            p.setPen(QPen(ink, solid ? 2.4 : 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            switch (c | 32) {
            case 'l': { const double a = n(), b = n(), d = n(), e = n(); p.drawLine(QPointF(a, b), QPointF(d, e)); break; }
            case 'c': { const double a = n(), b = n(), r = n(); p.drawEllipse(QPointF(a, b), r, r); break; }
            case 'e': { const double a = n(), b = n(), r = n(), q = n(); p.drawEllipse(QPointF(a, b), r, q); break; }
            case 'a': { const double a = n(), b = n(), r = n(), s = n(), t = n(); p.drawArc(QRectF(a - r, b - r, 2 * r, 2 * r), qRound(s * 16), qRound(t * 16)); break; }
            case 'p': { const double a = n(), b = n(); p.setBrush(ink); p.setPen(Qt::NoPen); p.drawEllipse(QPointF(a, b), solid ? 3 : 2.2, solid ? 3 : 2.2); break; }
            case 's': { const double a = n(), b = n(); p.fillRect(QRectF(a - 3.5, b - 3.5, 7, 7), ink); break; }
            case 'r': { const double a = n(), b = n(), d = n(), e = n(); p.drawRect(QRectF(a, b, d, e)); break; }
            case 'f': { const double a = n(), b = n(), d = n(), e = n(); p.fillRect(QRectF(a, b, d, e), cutColour()); break; }
            case 'm': { const double a = n(), b = n(); p.setPen(QPen(dark, 1)); p.setBrush(Qt::white); p.drawPolygon(QPolygonF({{a, b}, {a, b + 14}, {a + 4, b + 11}, {a + 7, b + 17}, {a + 9, b + 16}, {a + 7, b + 10}, {a + 11, b + 10}})); break; }
            case 'z': { QPolygonF g; const int k = static_cast<int>(n()); for (int j = 0; j < k; ++j) { const double a = n(), b = n(); g << QPointF(a, b); } if (!solid) p.setBrush(dark); p.drawPolygon(g); break; }
            case 't': { const double a = n(), b = n(); QFont f = p.font(); f.setPixelSize(12); f.setBold(true); p.setFont(f); p.setPen(cutColour()); p.drawText(QRectF(a - 16, b - 14, 32, 16), Qt::AlignCenter, i < w.size() ? w[i++] : QString()); break; }
            default: break;
            }
        }
    });
}
