#include "icons.hpp"
#include <QPainter>
#include <QPainterPath>

using namespace nc;
namespace {
template <class F> QIcon draw(F&& f) {
    QPixmap pm(96, 96);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    f(p);
    return QIcon(pm);
}
const QColor kMetal(150, 162, 175), kDark(48, 58, 68), kInsert(236, 184, 40), kCut(0, 100, 215);
} // namespace

QIcon toolIcon(const Tool& t) {
    return draw([&](QPainter& p) {
        Polyline s = t.shape();
        if (t.kind == ToolKind::Drill) for (Point& q : s) q.z = std::min(q.z, t.diameter * 3);
        const Box b = *bounds({s});
        const double k = 74.0 / std::max({b.zMax - b.zMin, b.xMax - b.xMin, 0.1});
        QPolygonF poly;
        for (Point q : s) poly << QPointF(48 + (q.z - (b.zMin + b.zMax) / 2) * k, 48 - (q.x - (b.xMin + b.xMax) / 2) * k);
        p.setPen(QPen(kDark, 3));
        p.setBrush(t.kind == ToolKind::Drill ? kMetal : kInsert);
        p.drawPolygon(poly);
        if (!t.groove() && t.kind != ToolKind::Drill) { p.setBrush(kDark); p.drawEllipse(poly.boundingRect().center(), 7, 7); }
    });
}
QIcon processIcon(Process process) {
    return draw([&](QPainter& p) {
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
        if (process == Process::Drill) { p.drawRect(4, 20, 80, 56); p.setBrush(kInsert); p.drawPolygon(QPolygonF({{26, 48}, {40, 36}, {94, 36}, {94, 60}, {40, 60}})); return; }
        p.drawPath(part);
        p.setBrush(Qt::NoBrush); p.setPen(QPen(kCut, 5, Qt::SolidLine, Qt::RoundCap));
        switch (process) {
        case Process::Rough: for (int y : {14, 28, 44}) p.drawLine(92, y, y > 30 ? 46 : 8, y > 30 ? y : y - 4); break;
        case Process::Contour: p.drawPolyline(QPolygonF({{93, 50}, {46, 50}, {46, 26}, {6, 26}})); break;
        case Process::Groove: case Process::CutOff: p.drawLine(48, 8, 48, process == Process::CutOff ? 80 : 56); break;
        case Process::Thread: for (int x = 44; x < 86; x += 10) p.drawPolyline(QPolygonF({{double(x), 58}, {double(x) + 5, 68}, {double(x) + 10, 58}})); break;
        default: break;
        }
    });
}
