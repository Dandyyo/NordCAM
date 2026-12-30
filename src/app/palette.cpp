#include "palette.hpp"
#include "icons.hpp"
#include "theme.hpp"
#include <QApplication>
#include <QCloseEvent>
#include <QDrag>
#include <QMainWindow>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QScreen>
#include <QScrollBar>
#include <QSettings>
#include <QSizeGrip>
#include <QTimer>
#include <algorithm>

namespace {
constexpr auto kMime = "application/x-nordcam-tiles";
void drag(QWidget* from, const QString& kind, const QList<int>& what, const QPixmap& picture) {
    QStringList l;
    for (const int i : what) l << QString::number(i);
    auto* data = new QMimeData;
    data->setData(kMime, (kind + ":" + l.join(',')).toUtf8());
    auto* d = new QDrag(from);
    d->setMimeData(data);
    d->setPixmap(picture);
    d->exec(Qt::MoveAction | Qt::CopyAction, Qt::MoveAction);
}
std::pair<QString, QList<int>> read(const QMimeData* d) {
    const QString t = QString::fromUtf8(d->data(kMime));
    QList<int> out;
    for (const QString& s : t.section(':', 1).split(',', Qt::SkipEmptyParts)) out << s.toInt();
    return {t.section(':', 0, 0), out};
}
} // namespace

Palette::Palette(const QString& title, QWidget* owner, bool resizable) : QWidget(owner, Qt::Tool | Qt::FramelessWindowHint), owner_(owner) {
    setAttribute(Qt::WA_ShowWithoutActivating);
    setObjectName("palette");
    key_ = "palettes/" + title;
    rounded_ = roundedWindows();
    if (rounded_) setAttribute(Qt::WA_TranslucentBackground);
    auto* all = new QVBoxLayout(this);
    all->setContentsMargins(1, 1, 1, 1);
    all->setSpacing(0);
    header_ = new QWidget;
    header_->setObjectName("paletteHeader");
    top_ = new QHBoxLayout(header_);
    top_->setContentsMargins(12, 5, 5, 5);
    top_->setSpacing(2);
    title_ = new QLabel(title);
    setLook(title_, "heading");
    top_->addWidget(title_, 1);
    const auto button = [&](const char* icon, const QString& tip, auto f) {
        auto* b = new QToolButton;
        b->setIcon(uiIcon(icon));
        b->setIconSize({14, 14});
        b->setAutoRaise(true);
        b->setFixedSize(24, 24);
        b->setToolTip(tip);
        b->setFocusPolicy(Qt::NoFocus);
        connect(b, &QToolButton::clicked, this, f);
        top_->addWidget(b);
    };
    button("fold", tr("Fold in or out"), [this] { content_->setVisible(!content_->isVisible()); QTimer::singleShot(0, this, [this] { adjustSize(); }); });
    button("close", tr("Close"), [this] { close(); });
    all->addWidget(header_);
    content_ = new QWidget;
    content_->setObjectName("paletteContent");
    body_ = new QVBoxLayout(content_);
    body_->setContentsMargins(10, 8, 10, 10);
    body_->setSpacing(6);
    all->addWidget(content_, 1);
    if (resizable) all->addWidget(new QSizeGrip(this), 0, Qt::AlignRight);
    else all->setSizeConstraint(QLayout::SetFixedSize);
    setWindowTitle(title);
}
void Palette::addHeader(QWidget* w) { top_->insertWidget(top_->count() - 2, w); }
void Palette::place(QPoint offset) { offset_ = QSettings().value(key_, offset).toPoint(); placed_ = false; }
void Palette::paintEvent(QPaintEvent*) {
    const Theme& t = theme();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    const double round = rounded_ ? 9 : 0;
    p.setPen(Qt::NoPen);
    p.setBrush(t.panel);
    p.drawRoundedRect(r, round, round);
    const double y = header_->geometry().bottom() + 0.5;
    p.save();
    p.setClipRect(QRectF(0, 0, width(), y));
    p.setBrush(t.raised);
    p.drawRoundedRect(r, round, round);
    p.restore();
    p.setPen(t.line);
    if (content_->isVisible()) p.drawLine(QPointF(1, y), QPointF(width() - 1, y));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(r, round, round);
}
void Palette::open() {
    if (!placed_) {
        adjustSize();
        QPoint from = offset_;
        if (!QSettings().contains(key_)) if (const auto* m = qobject_cast<QMainWindow*>(owner_); m && m->centralWidget()) from.setY(std::max(from.y(), m->centralWidget()->y() + 8)); // not over the buttons
        QPoint p = owner_->mapToGlobal(from);
        if (const QScreen* s = owner_->screen()) { const QRect r = s->availableGeometry(); p = {std::clamp(p.x(), r.left(), std::max(r.left(), r.right() - width())), std::clamp(p.y(), r.top(), std::max(r.top(), r.bottom() - height()))}; }
        move(p);
        placed_ = true;
    }
    show();
    raise();
}
void Palette::mousePressEvent(QMouseEvent* e) {
    if (e->button() == Qt::LeftButton && header_->geometry().contains(e->position().toPoint())) { moving_ = true; grab_ = e->globalPosition().toPoint() - pos(); }
}
void Palette::mouseMoveEvent(QMouseEvent* e) { if (moving_) move(e->globalPosition().toPoint() - grab_); }
void Palette::mouseReleaseEvent(QMouseEvent*) {
    if (moving_) QSettings().setValue(key_, pos() - owner_->mapToGlobal(QPoint())); // where the user wants it, next time too
    moving_ = false;
}
void Palette::keyPressEvent(QKeyEvent* e) { if (e->key() == Qt::Key_Escape) emit escaped(); else QWidget::keyPressEvent(e); }
void Palette::closeEvent(QCloseEvent* e) { if (onClose && !onClose()) { e->ignore(); return; } QWidget::closeEvent(e); emit closed(); }
void Palette::showEvent(QShowEvent* e) { QWidget::showEvent(e); emit visibilityChanged(true); }
void Palette::hideEvent(QHideEvent* e) { QWidget::hideEvent(e); emit visibilityChanged(false); }

void setBalloon(QWidget* w, const QString& text) { w->setWhatsThis(text); }
QToolButton* iconButton(const QIcon& icon, const QString& name, const QString& balloon, int size) {
    auto* b = new QToolButton;
    b->setIcon(icon);
    b->setIconSize({size, size});
    b->setAutoRaise(true);
    b->setToolTip(name);
    b->setAccessibleName(name);
    b->setFocusPolicy(Qt::NoFocus);
    setBalloon(b, "<b>" + name + "</b><br>" + balloon);
    return b;
}

// ---- Tiles ----------------------------------------------------------------
class TileCanvas : public QWidget {
public:
    explicit TileCanvas(TileList* l) : l_(l) { setAcceptDrops(true); setMouseTracking(true); }
    [[nodiscard]] int step() const { return l_->large_ ? 62 : 34; }
    [[nodiscard]] int at(QPoint p) const { return std::clamp(p.y() / step() + 1, 1, l_->limit_); }
    void paintEvent(QPaintEvent* e) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const int h = step();
        const Theme& c = theme();
        for (int n = e->rect().top() / h + 1; n <= std::min(l_->limit_, e->rect().bottom() / h + 1); ++n) {
            const QRectF r(5.5, (n - 1) * h + 2.5, width() - 11, h - 5);
            const Tile* t = l_->find(n);
            const bool on = l_->selected_.contains(n), target = over_ == n, under = hover_ == n;
            QFont f = font();
            f.setPixelSize(11);
            p.setFont(f);
            if (!t) { // an empty place is only a number, until the mouse is there
                if (target || under) { p.setPen(QPen(target ? c.warn : c.line, target ? 2 : 1, target ? Qt::SolidLine : Qt::DashLine)); p.setBrush(Qt::NoBrush); p.drawRoundedRect(r, 6, 6); }
                p.setPen(c.dim);
                p.drawText(r.adjusted(7, 4, -4, -2), Qt::AlignTop | Qt::AlignLeft, QString::number(n));
                if (n == 1 && l_->tiles_.empty() && !l_->hint_.isEmpty()) p.drawText(r.adjusted(22, 4, -6, -4), Qt::AlignTop | Qt::AlignLeft | Qt::TextWordWrap, l_->hint_);
                continue;
            }
            p.setPen(QPen(target ? c.warn : on ? c.accent : t->error ? c.error : c.line, target || on ? 2 : 1));
            p.setBrush(on ? c.soft : under ? c.hover : c.raised);
            p.drawRoundedRect(r, 6, 6);
            p.setPen(c.dim);
            p.drawText(r.adjusted(7, 4, -4, -2), Qt::AlignTop | Qt::AlignLeft, QString::number(n));
            const bool large = l_->large_;
            const int icon = large ? 34 : 22;
            const QRect box(qRound(r.right()) - icon - 6, qRound(r.top()) + (large ? 4 : 3), icon, icon);
            t->icon.paint(&p, box);
            p.setPen(t->error ? c.error : c.text);
            f.setPixelSize(12);
            f.setWeight(QFont::DemiBold);
            p.setFont(f);
            const QRectF text(r.left() + (large ? 7 : 24), r.top() + (large ? 17 : 0), box.left() - r.left() - (large ? 9 : 26), large ? 17 : r.height());
            p.drawText(text, Qt::AlignVCenter | Qt::AlignLeft, QFontMetrics(f).elidedText(t->title, Qt::ElideRight, static_cast<int>(text.width())));
            if (large) {
                f.setWeight(QFont::Normal);
                f.setPixelSize(11);
                p.setFont(f);
                if (!t->error) p.setPen(c.dim);
                const double left = t->error ? 16 : 0; // room for the warning sign
                if (t->error) uiIcon("alert").paint(&p, QRect(qRound(r.left()) + 6, qRound(r.bottom()) - 18, 14, 14), Qt::AlignCenter, QIcon::Normal, QIcon::Off);
                p.drawText(QRectF(r.left() + 7 + left, r.bottom() - 19, r.width() - 14 - left, 16), Qt::AlignVCenter | Qt::AlignLeft, QFontMetrics(f).elidedText(t->detail, Qt::ElideRight, static_cast<int>(r.width() - 14 - left)));
            }
            p.setPen(Qt::NoPen);
            if (t->markers) for (const auto& [x, colour] : {std::pair{31, QColor("#2fae52")}, {40, QColor("#e2493f")}}) { p.setBrush(colour); p.drawEllipse(QPointF(r.left() + x, r.top() + 10), 3, 3); }
            if (t->locked) uiIcon("lock").paint(&p, QRect(qRound(r.left()) + 47, qRound(r.top()) + 4, 12, 12));
            if (t->extra) uiIcon("plus").paint(&p, QRect(qRound(r.left()) + 60, qRound(r.top()) + 4, 12, 12));
        }
        if (const int at = l_->insertAt_) { // a line with an arrow at each end
            const double y = (at - 1) * h, w = width();
            p.fillRect(QRectF(2, y - 1.5, w - 4, 3), c.warn);
            p.setPen(Qt::NoPen);
            p.setBrush(c.warn);
            p.drawPolygon(QPolygonF({{0, y - 6}, {8, y}, {0, y + 6}}));
            p.drawPolygon(QPolygonF({{w, y - 6}, {w - 8, y}, {w, y + 6}}));
        }
        if (line_ && line_ != l_->insertAt_) p.fillRect(8, (line_ - 1) * h - 1, width() - 16, 2, c.dim);
        if (gap_) p.fillRect(2, (gap_ - 1) * h - 1, width() - 4, 3, c.warn);
    }
    void mousePressEvent(QMouseEvent* e) override {
        const int n = at(e->position().toPoint());
        from_ = e->position().toPoint();
        dragging_ = false;
        const bool there = l_->find(n) != nullptr;
        if (e->button() == Qt::RightButton) {
            if (there && !l_->selected_.contains(n)) { l_->selected_ = {n}; update(); emit l_->selectionChanged(); }
            emit l_->menuRequested(n, e->globalPosition().toPoint());
            return;
        }
        if (e->button() != Qt::LeftButton) return;
        single_ = 0;
        onLine_ = e->modifiers() == Qt::NoModifier ? lineAt(from_) : 0;
        if (onLine_) return l_->setInsertAt(onLine_ == l_->insertAt_ ? 0 : onLine_);
        auto& s = l_->selected_;
        if (e->modifiers() & Qt::ControlModifier) { if (there && !s.insert(n).second) s.erase(n); }
        else if (e->modifiers() & Qt::ShiftModifier) { s.clear(); for (const Tile& t : l_->tiles_) if (t.number >= std::min(n, l_->anchor_) && t.number <= std::max(n, l_->anchor_)) s.insert(t.number); }
        else if (there && s.contains(n)) single_ = n; // decided on release, so several can be dragged
        else { s.clear(); if (there) s.insert(n); }
        if (!(e->modifiers() & Qt::ShiftModifier)) l_->anchor_ = n;
        update();
        emit l_->selectionChanged();
    }
    void mouseMoveEvent(QMouseEvent* e) override {
        const Tile* under = l_->find(at(e->position().toPoint()));
        const int line = e->buttons() ? 0 : lineAt(e->position().toPoint());
        setToolTip(line ? l_->insertHint_ : under ? under->tip : QString());
        if (line != line_) { line_ = line; setCursor(line ? Qt::PointingHandCursor : Qt::ArrowCursor); update(); }
        if (onLine_) return;
        if (const int n = at(e->position().toPoint()); n != hover_) { hover_ = n; update(); }
        if (!(e->buttons() & Qt::LeftButton) || dragging_ || (e->position().toPoint() - from_).manhattanLength() < QApplication::startDragDistance()) return;
        const Tile* t = l_->find(at(from_));
        if (!t || !l_->selected_.contains(t->number)) return;
        dragging_ = true;
        drag(this, l_->kind_, QList<int>(l_->selected_.begin(), l_->selected_.end()), t->icon.pixmap(40, 40));
    }
    void leaveEvent(QEvent*) override { hover_ = line_ = 0; update(); }
    void mouseReleaseEvent(QMouseEvent* e) override {
        if (e->button() != Qt::LeftButton || dragging_) return;
        if (std::exchange(onLine_, 0)) return;
        if (single_ && l_->selected_.size() > 1) { l_->selected_ = {single_}; update(); emit l_->selectionChanged(); }
        emit l_->clicked(at(e->position().toPoint()), e->modifiers());
    }
    void mouseDoubleClickEvent(QMouseEvent* e) override {
        const int n = at(e->position().toPoint());
        const auto m = e->modifiers();
        if (lineAt(e->position().toPoint())) return;
        // The list may be rebuilt by the answer, so leave this handler first.
        if (e->button() == Qt::LeftButton) QMetaObject::invokeMethod(l_, [l = l_, n, m] { emit l->opened(n, m); }, Qt::QueuedConnection);
    }
    void dragEnterEvent(QDragEnterEvent* e) override { if (e->mimeData()->hasFormat(kMime)) e->acceptProposedAction(); }
    // A drop on the line between two tiles makes room there.
    [[nodiscard]] int gap(QPoint p) const {
        const int n = at(p), y = p.y() - (n - 1) * step(), edge = step() / 6;
        return y < edge && l_->find(n) ? n : y > step() - edge && l_->find(n + 1) ? n + 1 : 0;
    }
    // The same line for a click. It is narrower, so that the tiles are still easy to hit.
    [[nodiscard]] int lineAt(QPoint p) const {
        if (l_->insertHint_.isEmpty()) return 0;
        const int n = (p.y() + 4) / step() + 1;
        return (p.y() + 4) % step() < 8 && l_->find(n) ? n : 0;
    }
    void dragMoveEvent(QDragMoveEvent* e) override { gap_ = gap(e->position().toPoint()); over_ = gap_ ? 0 : at(e->position().toPoint()); update(); e->acceptProposedAction(); l_->ensureVisible(10, e->position().toPoint().y(), 0, 30); }
    void dragLeaveEvent(QDragLeaveEvent*) override { over_ = gap_ = 0; update(); }
    void dropEvent(QDropEvent* e) override {
        const auto [kind, what] = read(e->mimeData());
        const int before = gap(e->position().toPoint()), n = before ? before : at(e->position().toPoint());
        const auto m = e->modifiers();
        l_->between_ = before > 0;
        over_ = gap_ = 0;
        update();
        e->acceptProposedAction();
        QMetaObject::invokeMethod(l_, [l = l_, kind, what, n, m] { emit l->dropped(kind, what, n, m); }, Qt::QueuedConnection);
    }
private:
    TileList* l_;
    QPoint from_;
    int over_{0}, single_{0}, gap_{0}, hover_{0}, line_{0}, onLine_{0};
    bool dragging_{false};
};

TileList::TileList(const QString& kind, int limit, QWidget* parent) : QScrollArea(parent), kind_(kind), limit_(limit) {
    setWidget(new TileCanvas(this));
    setWidgetResizable(true);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setFrameShape(QFrame::NoFrame);
    layoutTiles();
}
void TileList::layoutTiles() {
    const int last = tiles_.empty() ? 0 : std::ranges::max(tiles_, {}, &Tile::number).number;
    widget()->setMinimumHeight(static_cast<TileCanvas*>(widget())->step() * std::clamp(last + 3, 3, limit_));
    widget()->update();
}
void TileList::setTiles(std::vector<Tile> t) {
    tiles_ = std::move(t);
    std::erase_if(selected_, [this](int n) { return !find(n); });
    if (!find(insertAt_)) insertAt_ = 0;
    layoutTiles();
}
void TileList::setInsertAt(int n) { insertAt_ = find(n) ? n : 0; widget()->update(); }
void TileList::select(const std::set<int>& t) { selected_ = t; std::erase_if(selected_, [this](int n) { return !find(n); }); widget()->update(); emit selectionChanged(); }
void TileList::setLarge(bool on) { large_ = on; layoutTiles(); }
void TileList::reveal(int n) { ensureVisible(10, centre(n).y(), 0, 40); }
QPoint TileList::centre(int n) const { const int h = static_cast<TileCanvas*>(widget())->step(); return {widget()->width() / 2, (n - 1) * h + h / 2}; }
const Tile* TileList::find(int n) const { const auto i = std::ranges::find(tiles_, n, &Tile::number); return i == tiles_.end() ? nullptr : &*i; }

Trash::Trash(QWidget* parent) : QLabel(parent) { setPixmap(uiIcon("trash").pixmap(20, 20)); setAcceptDrops(true); }
void Trash::dragEnterEvent(QDragEnterEvent* e) { if (e->mimeData()->hasFormat(kMime)) e->acceptProposedAction(); }
void Trash::dropEvent(QDropEvent* e) {
    const auto [kind, what] = read(e->mimeData());
    e->acceptProposedAction();
    QMetaObject::invokeMethod(this, [this, kind, what] { emit dropped(kind, what); }, Qt::QueuedConnection);
}
void DragButton::mousePressEvent(QMouseEvent* e) { from_ = e->position().toPoint(); QToolButton::mousePressEvent(e); }
void DragButton::mouseMoveEvent(QMouseEvent* e) {
    if (!(e->buttons() & Qt::LeftButton) || (e->position().toPoint() - from_).manhattanLength() < QApplication::startDragDistance()) return;
    setDown(false);
    drag(this, kind_, {value_}, icon().pixmap(40, 40));
}
void DragButton::mouseDoubleClickEvent(QMouseEvent* e) { emit doubleClicked(e->modifiers()); }

std::vector<std::pair<int, int>> rearrange(std::vector<int> tiles, std::vector<int> moved, int to) {
    std::ranges::sort(tiles);
    std::ranges::sort(moved);
    std::vector<std::pair<int, int>> out;
    for (std::size_t i = 0; i < moved.size(); ++i) out.emplace_back(moved[i], to + static_cast<int>(i));
    int next = to + static_cast<int>(moved.size());
    bool pushing = true;
    for (const int t : tiles) {
        if (std::ranges::find(moved, t) != moved.end()) continue;
        if (t < to) { out.emplace_back(t, t); continue; }
        const int n = pushing ? std::max(t, next) : t;
        pushing = n != t;
        out.emplace_back(t, n);
        next = n + 1;
        if (n == t) pushing = false;
    }
    return out;
}
