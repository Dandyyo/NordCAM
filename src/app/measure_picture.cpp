#include "measure_picture.hpp"
#include "theme.hpp"
#include <QAbstractSpinBox>
#include <QEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace {
const QColor kQuiet(214, 222, 230); // on the dark background that the pictures have in both themes
void arrow(QPainter& p, QPointF tip, QPointF from) {
    const QLineF l(tip, from);
    if (l.length() < 1e-6) return;
    const QPointF d = (from - tip) / l.length(), n(-d.y(), d.x());
    QPainterPath a(tip);
    a.lineTo(tip + d * 7 + n * 2.6);
    a.lineTo(tip + d * 7 - n * 2.6);
    a.closeSubpath();
    p.fillPath(a, p.pen().color());
}
} // namespace

MeasurePicture::MeasurePicture(QWidget* parent) : QWidget(parent) { setMouseTracking(true); }
void MeasurePicture::explains(QWidget* field, const QString& key) {
    if (!field) return;
    links_.push_back({field, key});
    field->installEventFilter(this);
}
void MeasurePicture::light(const QString& key) {
    if (lit_ == key) return;
    lit_ = key;
    update();
}
bool MeasurePicture::eventFilter(QObject* o, QEvent* e) {
    if (e->type() == QEvent::FocusIn || e->type() == QEvent::FocusOut)
        if (const auto at = std::ranges::find_if(links_, [&](const Link& l) { return l.field == o; }); at != links_.end()) {
            if (e->type() == QEvent::FocusIn) light(at->key); else if (lit_ == at->key) light({});
        }
    return QWidget::eventFilter(o, e);
}
QWidget* MeasurePicture::fieldOf(const QString& key) const {
    for (const Link& l : links_) if (l.key == key && l.field && l.field->isVisible() && l.field->isEnabled()) return l.field;
    return nullptr;
}
QPen MeasurePicture::pen(const QString& key, double width) const {
    const bool on = !key.isEmpty() && (key == lit_ || key == over_);
    return QPen(on ? theme().accent.lighter(theme().dark ? 115 : 150) : kQuiet, on ? width + 1 : width);
}
void MeasurePicture::measure(QPainter& p, QPointF a, QPointF b, double off, const QString& text, const QString& key) {
    const double l = std::max(1e-6, QLineF(a, b).length());
    const QPointF d = (b - a) / l, n(d.y(), -d.x()), side = n * off, out = n * (off < 0 ? -4 : 4);
    p.save();
    p.setPen(pen(key));
    if (std::abs(off) > 3) for (const QPointF q : {a, b}) p.drawLine(q + n * (off < 0 ? -2 : 2), q + side + out);
    if (l > 24) {
        p.drawLine(a + side, b + side);
        arrow(p, a + side, b + side);
        arrow(p, b + side, a + side);
    } else { // no room between them: the arrows point in from outside
        p.drawLine(a + side - d * 14, a + side);
        p.drawLine(b + side, b + side + d * 14);
        arrow(p, a + side, a + side - d * 14);
        arrow(p, b + side, b + side + d * 14);
    }
    p.restore();
    const double wide = QFontMetricsF(p.font()).horizontalAdvance(text) + 8, high = QFontMetricsF(p.font()).height() + 2, along = std::abs(d.x()) * wide + std::abs(d.y()) * high;
    // Beside the line when it is too short for the text.
    const QPointF middle = along + 20 <= l ? (a + b) / 2 + side : l > 24 ? (a + b) / 2 + side + n * (off < 0 ? -1 : 1) * (std::abs(n.x()) * wide / 2 + std::abs(n.y()) * high / 2 + 2) : b + side + d * (14 + along / 2);
    label(p, middle, text, key);
}
void MeasurePicture::angle(QPainter& p, QPointF middle, double radius, double from, double to, const QString& text, const QString& key) {
    p.save();
    p.setPen(pen(key));
    p.setBrush(Qt::NoBrush);
    const auto at = [&](double deg, double r) { const double a = deg * std::numbers::pi / 180; return middle + QPointF(std::cos(a), -std::sin(a)) * r; };
    p.drawArc(QRectF(middle - QPointF(radius, radius), middle + QPointF(radius, radius)), static_cast<int>(std::lround(from * 16)), static_cast<int>(std::lround((to - from) * 16)));
    for (const double deg : {from, to}) p.drawLine(at(deg, std::min(6.0, radius / 3)), at(deg, radius + 8));
    p.restore();
    label(p, at((from + to) / 2, radius + 16), text, key);
}
void MeasurePicture::pointTo(QPainter& p, QPointF at, QPointF to, const QString& text, const QString& key) {
    p.save();
    p.setPen(pen(key));
    p.drawLine(at, to);
    arrow(p, at, to);
    p.restore();
    label(p, to, text, key);
}
void MeasurePicture::label(QPainter& p, QPointF middle, const QString& text, const QString& key) {
    const QFontMetricsF m(p.font());
    QRectF box(0, 0, m.horizontalAdvance(text) + 8, m.height() + 2);
    box.moveCenter(middle);
    const QRectF room = QRectF(rect()).adjusted(3, 3, -3, -3);
    box.moveLeft(std::clamp(box.left(), room.left(), std::max(room.left(), room.right() - box.width())));
    box.moveTop(std::clamp(box.top(), room.top(), std::max(room.top(), room.bottom() - box.height())));
    // Two texts are never on top of each other: the second one moves down, or up when there is no room.
    for (int i = 0; i < 12; ++i) {
        const auto hit = std::ranges::find_if(labels_, [&](const Label& l) { return l.box.adjusted(1, 1, -1, -1).intersects(box); });
        if (hit == labels_.end()) break;
        if (const double below = hit->box.bottom() + 1; below + box.height() <= room.bottom() && i < 6) box.moveTop(below); else box.moveBottom(hit->box.top() - 1);
    }
    labels_.push_back({box, text, key});
}
void MeasurePicture::paintLabels(QPainter& p) {
    for (const bool on : {false, true}) for (const Label& l : labels_) {
        const bool used = !l.key.isEmpty() && (l.key == lit_ || l.key == over_);
        if (used != on) continue;
        p.setPen(used ? QPen(Qt::NoPen) : QPen(QColor(255, 255, 255, 40), 1));
        p.setBrush(used ? theme().accent : QColor(24, 31, 39, 215));
        p.drawRoundedRect(l.box, 4, 4);
        p.setPen(used ? QColor(Qt::white) : kQuiet);
        p.drawText(l.box, Qt::AlignCenter, l.text);
    }
}
void MeasurePicture::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(theme().sky);
    p.drawRoundedRect(rect(), 8, 8);
    QFont f = p.font();
    f.setPointSizeF(f.pointSizeF() * 0.9);
    p.setFont(f);
    labels_.clear();
    draw(p);
    paintLabels(p);
}
void MeasurePicture::mouseMoveEvent(QMouseEvent* e) {
    QString now;
    for (const Label& l : labels_) if (l.box.contains(e->position()) && fieldOf(l.key)) now = l.key;
    setCursor(now.isEmpty() ? Qt::ArrowCursor : Qt::PointingHandCursor);
    if (now != over_) { over_ = now; update(); }
}
void MeasurePicture::leaveEvent(QEvent* e) { over_.clear(); update(); QWidget::leaveEvent(e); }
void MeasurePicture::mousePressEvent(QMouseEvent* e) {
    for (const Label& l : labels_) if (l.box.contains(e->position())) if (QWidget* field = fieldOf(l.key)) {
        field->setFocus(Qt::MouseFocusReason);
        if (auto* box = qobject_cast<QAbstractSpinBox*>(field)) box->selectAll();
        return;
    }
    QWidget::mousePressEvent(e);
}
QStringList MeasurePicture::shown() const { QStringList out; for (const Label& l : labels_) out << l.key + "=" + l.text; return out; }
QPoint MeasurePicture::placeOf(const QString& key) const { for (const Label& l : labels_) if (l.key == key) return l.box.center().toPoint(); return {}; }
