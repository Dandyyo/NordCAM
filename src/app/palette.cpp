#include "palette.hpp"
#include "icons.hpp"
#include "theme.hpp"
#include "units.hpp"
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
#include <QTableView>
#include <QTimer>
#include <QAbstractItemView>
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QRadioButton>
#include <QRegularExpression>
#include <QSlider>
#include <QTabBar>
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
// In two or three short lines, so that the buttons stay narrow.
QString caption(QString name) {
    name = name.section(" (", 0, 0);
    QStringList lines{QString()};
    for (const QString& word : name.split(' ')) {
        if (!lines.last().isEmpty() && lines.last().size() + word.size() > 10) lines << QString();
        lines.last() += (lines.last().isEmpty() ? "" : " ") + word;
    }
    return lines.join('\n');
}
void setCaption(QToolButton* b, bool on) {
    b->setText(on ? b->property("caption").toString() : QString());
    b->setToolButtonStyle(on ? Qt::ToolButtonTextUnderIcon : Qt::ToolButtonIconOnly);
}
// As high as what is in it, and with a bar when the screen is too low for that. The bar is decided here: QScrollArea
// would do it before the palette has got its new height, and then a bar that nobody needs could stay.
class Tall : public QScrollArea {
public:
    explicit Tall(QWidget* content) {
        setFrameShape(QFrame::NoFrame);
        setFocusPolicy(Qt::NoFocus);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setWidgetResizable(true);
        setWidget(content);
        viewport()->setAutoFillBackground(false);
        content->setAutoFillBackground(false);
    }
    int most{10000};
    // At once, so that the palette is never seen with its old height round a new form.
    void fit() {
        if (fitting_) return;
        fitting_ = true;
        widget()->layout()->activate();
        setVerticalScrollBarPolicy(needed().height() > most ? Qt::ScrollBarAlwaysOn : Qt::ScrollBarAlwaysOff);
        updateGeometry();
        if (QLayout* l = window()->layout()) l->activate();
        fitting_ = false;
    }
    [[nodiscard]] QSize sizeHint() const override {
        const QSize all = needed();
        return all.height() <= most ? all : QSize(all.width() + verticalScrollBar()->sizeHint().width(), most);
    }
    [[nodiscard]] QSize minimumSizeHint() const override { return sizeHint(); }
protected:
    bool event(QEvent* e) override {
        if (e->type() == QEvent::LayoutRequest) fit();
        return QScrollArea::event(e);
    }
private:
    // With the lines that a text is broken into at this width.
    [[nodiscard]] QSize needed() const { const QLayout* l = widget()->layout(); return l->totalSizeHint().expandedTo(l->totalMinimumSize()); }
    bool fitting_{false};
};
} // namespace

Palette::Palette(const QString& title, QWidget* owner, bool resizable) : QWidget(owner, Qt::Tool | Qt::FramelessWindowHint), owner_(owner), resizable_(resizable) {
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_AlwaysShowToolTips); // it is never the active window, and Qt gives no names in the others
    setObjectName("palette");
    key_ = "palettes/" + title;
    sizeKey_ = "paletteSizes/" + title;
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
    const auto button = [&](const char* icon, const QString& tip, const QString& balloon, auto f) {
        auto* b = new QToolButton;
        b->setIcon(uiIcon(icon));
        b->setIconSize({14, 14});
        b->setAutoRaise(true);
        b->setFixedSize(24, 24);
        b->setToolTip(tip);
        b->setAccessibleName(tip);
        setBalloon(b, "<b>" + tip + "</b><br>" + balloon);
        b->setFocusPolicy(Qt::NoFocus);
        connect(b, &QToolButton::clicked, this, f);
        top_->addWidget(b);
    };
    button("fold", tr("Fold in or out"), tr("Leaves only the title, so that more of the workspace is seen. Press again to get it back. Drag the title to move the palette."), [this] { fold(); });
    button("close", tr("Close"), tr("Closes the palette. It opens again in the same place."), [this] { close(); });
    all->addWidget(header_);
    content_ = new QWidget;
    content_->setObjectName("paletteContent");
    body_ = new QVBoxLayout(content_);
    body_->setContentsMargins(10, 8, 10, 10);
    body_->setSpacing(6);
    if (resizable) {
        all->addWidget(content_, 1);
        auto* grip = new QSizeGrip(this);
        grip->installEventFilter(this);
        all->addWidget(grip, 0, Qt::AlignRight);
    } else {
        all->addWidget(tall_ = new Tall(content_), 1);
        all->setSizeConstraint(QLayout::SetFixedSize);
    }
    setWindowTitle(title);
}
void Palette::addHeader(QWidget* w) { top_->insertWidget(top_->count() - 2, w); }
void Palette::place(QPoint offset) { first_ = offset; offset_ = QSettings().value(key_, offset).toPoint(); placed_ = false; }
void Palette::putBack() {
    QSettings().remove(key_);
    QSettings().remove(sizeKey_);
    offset_ = first_;
    placed_ = sized_ = false;
    if (isVisible()) open();
}
void Palette::fold() {
    QWidget* inner = tall_ ? tall_ : content_;
    const bool folds = inner->isVisible();
    if (folds) unfolded_ = size();
    inner->setVisible(!folds);
    QTimer::singleShot(0, this, [this, folds] { if (resizable_ && !folds && unfolded_.isValid()) resize(unfolded_); else adjustSize(); });
}
void Palette::keep() {
    if (sized_ && resizable_) QSettings().setValue(sizeKey_, content_->isHidden() ? unfolded_ : size());
}
// A palette can stand on another screen than the main window.
QRect Palette::room() const {
    const QScreen* s = QGuiApplication::screenAt(wanted_ + QPoint(width() / 2, 12));
    if (!s) s = owner_->screen();
    if (!s) return {0, 0, 100000, 100000};
    const QRect r = s->availableGeometry(), w = owner_->frameGeometry();
    // With more than one screen, X11 does not say where the panels of the desktop are. A maximized window shows it.
    return owner_->isMaximized() && owner_->screen() == s && w.width() > 0.8 * r.width() && w.height() > 0.8 * r.height() ? r & w : r;
}
// As high as the screen it stands on has room for.
void Palette::fit() {
    if (!tall_) return;
    auto* t = static_cast<Tall*>(tall_);
    t->most = room().height() - header_->sizeHint().height() - 2;
    t->fit();
}
void Palette::stay() {
    const QRect r = room();
    put_ = QPoint(std::clamp(wanted_.x(), r.left(), std::max(r.left(), r.right() + 1 - width())), std::clamp(wanted_.y(), r.top(), std::max(r.top(), r.bottom() + 1 - height())));
    move(put_);
}
void Palette::follow() {
    if (!placed_) return;
    wanted_ = owner_->mapToGlobal(offset_);
    if (!isVisible()) return;
    fit();
    stay();
}
void Palette::toTop() { if (tall_) static_cast<Tall*>(tall_)->verticalScrollBar()->setValue(0); }
void Palette::under(Palette* p) {
    above_ = p;
    p->installEventFilter(this);
}
// Only while nobody has dragged it: a place that the user has chosen is kept in the settings.
bool Palette::clear() {
    if (!above_ || !above_->isVisible() || moving_ || QSettings().contains(key_)) return false;
    const QRect there(above_->pos(), above_->size()), here(wanted_, size());
    if (!there.intersects(here)) return false;
    offset_ = owner_->mapFromGlobal(there.topLeft() + QPoint(0, there.height() + 4));
    wanted_ = owner_->mapToGlobal(offset_);
    return true;
}
bool Palette::eventFilter(QObject* o, QEvent* e) {
    if (o == above_) { // it was opened after this one, or has become higher
        if ((e->type() == QEvent::Show || e->type() == QEvent::Resize) && isVisible()) QTimer::singleShot(0, this, [this] { if (isVisible() && clear()) stay(); });
        return QWidget::eventFilter(o, e);
    }
    if (e->type() == QEvent::MouseButtonPress) sized_ = true; // on the grip
    return QWidget::eventFilter(o, e);
}
void Palette::moveEvent(QMoveEvent* e) {
    QWidget::moveEvent(e);
    if (!placed_ || (!moving_ && pos() == put_)) return; // what it does itself is told later too, when it is opened
    wanted_ = pos();
    offset_ = owner_->mapFromGlobal(wanted_);
}
// What does not go on the screen moves up, and down again when there is room.
void Palette::resizeEvent(QResizeEvent* e) {
    QWidget::resizeEvent(e);
    if (isVisible()) keep();
    if (!tall_ || !placed_ || moving_ || !isVisible()) return;
    const QRect r = room();
    const QPoint to(wanted_.x(), std::min(wanted_.y(), std::max(r.top(), r.bottom() + 1 - height())));
    if (to == pos() || (to.y() < pos().y() && e->size().height() <= e->oldSize().height())) return;
    put_ = to;
    move(to);
}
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
    if ((tall_ ? tall_ : content_)->isVisible()) p.drawLine(QPointF(1, y), QPointF(width() - 1, y));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(r, round, round);
}
void Palette::grow() {
    QTimer::singleShot(0, this, [this] { if (const int need = layout()->totalMinimumHeightForWidth(width()); isVisible() && height() < need) resize(width(), need); });
}
void Palette::open() {
    if (!placed_) {
        if (!QSettings().contains(key_)) {
            if (const auto* m = qobject_cast<QMainWindow*>(owner_); m && m->centralWidget()) offset_.setY(std::max(offset_.y(), m->centralWidget()->y() + 8)); // not over the buttons
            if (above_ && above_->isVisible()) offset_ = owner_->mapFromGlobal(above_->pos() + QPoint(0, above_->height() + 4));
        }
        wanted_ = owner_->mapToGlobal(offset_);
    }
    fit();
    if (!placed_) {
        adjustSize();
        if (const QSize own = resizable_ ? QSettings().value(sizeKey_).toSize() : QSize(); own.isValid()) resize(own.expandedTo(minimumSizeHint()).boundedTo(room().size()));
        placed_ = true;
    }
    clear();
    stay();
    show();
    raise();
}
void Palette::mousePressEvent(QMouseEvent* e) {
    if (e->button() == Qt::LeftButton && header_->geometry().contains(e->position().toPoint())) { moving_ = true; grab_ = e->globalPosition().toPoint() - pos(); }
}
void Palette::mouseMoveEvent(QMouseEvent* e) { if (moving_) move(e->globalPosition().toPoint() - grab_); }
void Palette::mouseReleaseEvent(QMouseEvent*) {
    if (!moving_) return;
    moving_ = false;
    QSettings().setValue(key_, offset_); // where the user wants it, next time too
    fit(); // it can stand on another screen now
}
void Palette::keyPressEvent(QKeyEvent* e) { if (e->key() == Qt::Key_Escape) emit escaped(); else QWidget::keyPressEvent(e); }
void Palette::closeEvent(QCloseEvent* e) { if (onClose && !onClose()) { e->ignore(); return; } QWidget::closeEvent(e); emit closed(); }
void Palette::showEvent(QShowEvent* e) { QWidget::showEvent(e); emit visibilityChanged(true); }
void Palette::hideEvent(QHideEvent* e) { QWidget::hideEvent(e); keep(); emit visibilityChanged(false); }

bool scrollsInstead(QObject* under, QEvent* wheel) {
    static QPoint last;             // where the mouse was when the form was scrolled
    static const QWidget* form = nullptr;
    auto* w = qobject_cast<QWidget*>(under);
    if (!w || qobject_cast<QAbstractSpinBox*>(w->parentWidget())) return false; // the text in a number field comes before the field itself
    const QScrollArea* a = nullptr;
    for (const QWidget* p = w->parentWidget(); p && !p->isWindow() && !a; p = p->parentWidget()) a = qobject_cast<const QScrollArea*>(p);
    if (!a || !a->verticalScrollBar()->isVisible()) return false;
    const bool number = qobject_cast<QAbstractSpinBox*>(w), choice = qobject_cast<QComboBox*>(w) || qobject_cast<QTabBar*>(w) || qobject_cast<QSlider*>(w);
    const QPoint at = static_cast<QWheelEvent*>(wheel)->globalPosition().toPoint();
    const bool underWay = form == a && at == last;
    if (number && w->hasFocus() && !underWay) return false; // the field that is being used, and not one that passes under the mouse
    form = a;
    last = at;
    if (!number && !choice) return false; // it scrolls by itself
    QCoreApplication::sendEvent(a->verticalScrollBar(), wheel);
    wheel->accept(); // also at the end of it
    return true;
}
void setBalloon(QWidget* w, const QString& text) { w->setWhatsThis(text); }
void withKey(QWidget* w, const QString& key) {
    const auto with = [&](QString t) { return t.contains("</b>") ? t.replace(t.indexOf("</b>"), 4, " (" + key + ")</b>") : t; };
    w->setToolTip(with(w->toolTip()));
    w->setWhatsThis(with(w->whatsThis()));
}
QToolButton* iconButton(const QIcon& icon, const QString& name, const QString& balloon, int size) {
    auto* b = new QToolButton;
    b->setIcon(icon);
    b->setIconSize({size, size});
    b->setAutoRaise(true);
    b->setAccessibleName(name);
    b->setFocusPolicy(Qt::NoFocus);
    setBalloon(b, "<b>" + name + "</b><br>" + balloon);
    // On hover: the name with its shortcut, and the first sentence.
    const auto end = balloon.indexOf(". ");
    b->setToolTip("<b>" + name + "</b><br>" + (end < 0 ? balloon : balloon.left(end + 1)));
    if (size > 20) { // the small ones are in title bars
        b->setProperty("caption", caption(name));
        setLook(b, "caption");
        if (namesShown()) setCaption(b, true);
    }
    return b;
}
bool namesShown() { return QSettings().value("names", false).toBool(); }
void showNames(bool on) {
    QSettings().setValue("names", on);
    const auto all = QApplication::allWidgets();
    for (QWidget* w : all) if (auto* b = qobject_cast<QToolButton*>(w); b && b->property("caption").isValid()) setCaption(b, on);
}
QLayout* sections(const std::vector<Section>& all, int columns, int inARow) {
    auto* g = new QGridLayout;
    g->setHorizontalSpacing(16);
    g->setVerticalSpacing(8);
    for (int i = 0; i < static_cast<int>(all.size()); ++i) {
        const Section& s = all[static_cast<std::size_t>(i)];
        auto* box = new QGridLayout;
        box->setSpacing(2);
        auto* t = new QLabel(s.heading);
        setLook(t, "section");
        box->addWidget(t, 0, 0, 1, std::max(1, std::min(columns, static_cast<int>(s.buttons.size()))));
        for (int k = 0; k < static_cast<int>(s.buttons.size()); ++k) box->addWidget(s.buttons[static_cast<std::size_t>(k)], 1 + k / columns, k % columns);
        box->setColumnStretch(columns, 1);
        g->addLayout(box, i / inARow, i % inARow, Qt::AlignTop | Qt::AlignLeft);
    }
    return g;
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
                if (l_->empty_ == n && !target) { p.setPen(QPen(c.accent, 2)); p.setBrush(c.soft); p.drawRoundedRect(r, 6, 6); }
                else if (target || under) { p.setPen(QPen(target ? c.warn : c.line, target ? 2 : 1, target ? Qt::SolidLine : Qt::DashLine)); p.setBrush(Qt::NoBrush); p.drawRoundedRect(r, 6, 6); }
                p.setPen(l_->empty_ == n ? c.text : c.dim);
                p.drawText(r.adjusted(7, 4, -4, -2), Qt::AlignTop | Qt::AlignLeft, QString::number(n));
                if (n == 1 && l_->tiles_.empty() && !l_->hint_.isEmpty()) p.drawText(r.adjusted(22, 4, -6, -4), Qt::AlignTop | Qt::AlignLeft | Qt::TextWordWrap, l_->hint_);
                continue;
            }
            p.setPen(QPen(target ? c.warn : on ? c.accent : t->error ? c.error : c.line, target || on ? 2 : 1, t->off && !target && !on ? Qt::DashLine : Qt::SolidLine));
            p.setBrush(on ? c.soft : under ? c.hover : t->off ? c.panel : c.raised);
            p.drawRoundedRect(r, 6, 6);
            p.setPen(c.dim);
            p.drawText(r.adjusted(7, 4, -4, -2), Qt::AlignTop | Qt::AlignLeft, QString::number(n));
            const bool large = l_->large_;
            const int icon = large ? 34 : 22;
            const QRect box(qRound(r.right()) - icon - 6, qRound(r.top()) + (large ? 4 : 3), icon, icon);
            t->icon.paint(&p, box, Qt::AlignCenter, t->off ? QIcon::Disabled : QIcon::Normal);
            if (t->off) uiIcon("off").paint(&p, box.adjusted(icon / 4, icon / 4, -icon / 4, -icon / 4));
            const bool sign = t->error || t->note;
            if (sign && !large) uiIcon("alert", t->error ? c.error : c.warn).paint(&p, QRect(box.left() - 17, qRound(r.center().y()) - 7, 14, 14));
            p.setPen(t->error ? c.error : t->off ? c.dim : c.text);
            f.setPixelSize(12);
            f.setWeight(QFont::DemiBold);
            f.setStrikeOut(t->off);
            p.setFont(f);
            const QRectF text(r.left() + (large ? 7 : 24), r.top() + (large ? 17 : 0), box.left() - r.left() - (large ? 9 : sign ? 43 : 26), large ? 17 : r.height());
            p.drawText(text, Qt::AlignVCenter | Qt::AlignLeft, QFontMetrics(f).elidedText(t->title, Qt::ElideRight, static_cast<int>(text.width())));
            f.setStrikeOut(false);
            if (!large && !t->mark.isEmpty()) { // a small tile has only the one line
                const QRectF rest = text.adjusted(QFontMetrics(f).horizontalAdvance(t->title) + 7, 0, 0, 0);
                f.setWeight(QFont::Normal);
                f.setPixelSize(11);
                p.setFont(f);
                p.setPen(t->off ? c.dim : c.accent);
                if (rest.width() > 14) p.drawText(rest, Qt::AlignVCenter | Qt::AlignLeft, QFontMetrics(f).elidedText(t->mark, Qt::ElideRight, static_cast<int>(rest.width())));
            }
            if (large) {
                f.setWeight(QFont::Normal);
                f.setPixelSize(11);
                p.setFont(f);
                double left = sign ? 16 : 0; // room for the warning sign
                if (left > 0) uiIcon("alert", t->error ? c.error : c.warn).paint(&p, QRect(qRound(r.left()) + 6, qRound(r.bottom()) - 18, 14, 14), Qt::AlignCenter, QIcon::Normal, QIcon::Off);
                if (!t->mark.isEmpty()) {
                    p.setPen(t->off ? c.dim : c.accent);
                    p.drawText(QRectF(r.left() + 7 + left, r.bottom() - 19, r.width() - 14 - left, 16), Qt::AlignVCenter | Qt::AlignLeft, t->mark);
                    left += QFontMetrics(f).horizontalAdvance(t->mark) + 7;
                }
                p.setPen(t->error ? c.error : c.dim);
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
        l_->empty_ = there ? 0 : n;
        update();
        if (e->button() == Qt::RightButton) {
            if (!there && !l_->selected_.empty()) { l_->selected_.clear(); emit l_->selectionChanged(); }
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
    void dragEnterEvent(QDragEnterEvent* e) override { if (e->source() && e->mimeData()->hasFormat(kMime)) e->acceptProposedAction(); } // the numbers mean nothing in another program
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
    if (find(empty_)) empty_ = 0;
    layoutTiles();
}
void TileList::setInsertAt(int n) { insertAt_ = find(n) ? n : 0; widget()->update(); }
void TileList::select(const std::set<int>& t) { selected_ = t; empty_ = 0; std::erase_if(selected_, [this](int n) { return !find(n); }); widget()->update(); emit selectionChanged(); }
void TileList::setLarge(bool on) { large_ = on; layoutTiles(); }
void TileList::reveal(int n) { ensureVisible(10, centre(n).y(), 0, 40); }
QPoint TileList::centre(int n) const { const int h = static_cast<TileCanvas*>(widget())->step(); return {widget()->width() / 2, (n - 1) * h + h / 2}; }
const Tile* TileList::find(int n) const { const auto i = std::ranges::find(tiles_, n, &Tile::number); return i == tiles_.end() ? nullptr : &*i; }

ScrolledText::ScrolledText(int most, QWidget* parent) : QScrollArea(parent), label_(new QLabel), most_(most) {
    label_->setWordWrap(true);
    label_->setTextFormat(Qt::RichText);
    label_->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    setLook(label_, "note");
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setWidgetResizable(true);
    setWidget(label_);
}
void ScrolledText::setText(const QString& html) { label_->setText(html); fit(); }
void ScrolledText::resizeEvent(QResizeEvent* e) { QScrollArea::resizeEvent(e); fit(); }
void ScrolledText::fit() { setFixedHeight(std::clamp(label_->heightForWidth(viewport()->width()), 24, most_)); }

Trash::Trash(QWidget* parent) : QLabel(parent) { setPixmap(uiIcon("trash").pixmap(20, 20)); setAcceptDrops(true); }
void Trash::dragEnterEvent(QDragEnterEvent* e) { if (e->source() && e->mimeData()->hasFormat(kMime)) e->acceptProposedAction(); }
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

// ---- Help ------------------------------------------------------------------
namespace {
// The label of a field: the one just before it, or else the one of its row, or of the row it is a part of.
bool holds(QLayoutItem* i, const QWidget* w) {
    if (const QWidget* k = i->widget()) return k == w || k->isAncestorOf(w);
    if (const QLayout* l = i->layout()) for (int n = 0; n < l->count(); ++n) if (holds(l->itemAt(n), w)) return true;
    return false;
}
QString labelIn(const QLayout* l, const QWidget* w) {
    const auto text = [](const QLayoutItem* i) { if (const auto* b = i ? qobject_cast<const QAbstractButton*>(i->widget()) : nullptr) return b->text(); const auto* t = i ? qobject_cast<const QLabel*>(i->widget()) : nullptr; return t && t->text().size() > 1 ? t->text() : QString(); }; // single letters are units and axes
    for (int i = 0; l && i < l->count(); ++i) {
        if (!holds(l->itemAt(i), w)) continue;
        if (l->itemAt(i)->layout()) if (const QString in = labelIn(l->itemAt(i)->layout(), w); !in.isEmpty()) return in;
        if (const auto* f = qobject_cast<const QFormLayout*>(l)) {
            int row = 0;
            QFormLayout::ItemRole role{};
            f->getItemPosition(i, &row, &role);
            return text(f->itemAt(row, QFormLayout::LabelRole));
        }
        if (const auto* g = qobject_cast<const QGridLayout*>(l)) {
            int row = 0, column = 0, rows = 0, columns = 0;
            g->getItemPosition(i, &row, &column, &rows, &columns);
            for (int c = column - 1; c >= 0; --c) if (const QString t = text(g->itemAtPosition(row, c)); !t.isEmpty()) return t;
            for (int r = row - 1; r >= 0; --r) if (const QString t = text(g->itemAtPosition(r, column)); !t.isEmpty()) return t;
            return {};
        }
        for (int k = i - 1; k >= 0; --k) if (const QString t = text(l->itemAt(k)); !t.isEmpty()) return t;
        return {};
    }
    return {};
}
QString labelOf(const QWidget* w) {
    if (const auto* c = qobject_cast<const QAbstractButton*>(w); c && !c->text().isEmpty()) return c->text();
    if (!w->accessibleName().isEmpty()) return w->accessibleName();
    for (const QWidget* p = w->parentWidget(); p; p = p->isWindow() ? nullptr : p->parentWidget()) if (const QString t = labelIn(p->layout(), w); !t.isEmpty()) return t;
    return {};
}
QString titled(const QString& name, const QString& text) { return name.isEmpty() ? text : text.isEmpty() ? "<b>" + name + "</b>" : "<b>" + name + "</b><br>" + text; }
QString plainName(QString t) { return t.remove(QRegularExpression("&(?!&)")).remove("…").remove(QRegularExpression("<[^>]*>")).trimmed(); }
} // namespace
QString helpFor(QWidget* w, QPoint at, bool full) {
    QString row;
    for (; w; w = w->isWindow() ? nullptr : w->parentWidget()) {
        if (auto* m = qobject_cast<QMenu*>(w)) {
            const QAction* a = m->actionAt(at);
            if (!a || a->isSeparator()) return {};
            const QString tip = !a->whatsThis().isEmpty() ? a->whatsThis() : a->toolTip() != plainName(a->text()) && plainName(a->toolTip()) != plainName(a->text()) ? a->toolTip() : QString();
            return tip.isEmpty() && !full ? QString() : tip.startsWith("<b>") ? tip : titled(plainName(a->text()), tip);
        }
        if (auto* m = qobject_cast<QMenuBar*>(w)) { const QAction* a = m->actionAt(at); return a && full ? a->whatsThis() : QString(); }
        if (const auto* h = qobject_cast<QHeaderView*>(w); h && h->model()) // the heading of a column can have its own
            if (const int i = h->logicalIndexAt(at); i >= 0) if (const QString tip = h->model()->headerData(i, h->orientation(), Qt::ToolTipRole).toString(); !tip.isEmpty()) return titled(h->model()->headerData(i, h->orientation()).toString(), tip);
        if (auto* v = qobject_cast<QAbstractItemView*>(w)) row = v->indexAt(at).data(Qt::ToolTipRole).toString();
        // A cell that is being typed in: the name of its column, and what the table is for.
        if (const auto* cell = qobject_cast<QLineEdit*>(w); cell && cell->parentWidget())
            if (const auto* t = qobject_cast<QTableView*>(cell->parentWidget()->parentWidget())) {
                const QString name = t->model()->headerData(t->columnAt(cell->geometry().center().x()), Qt::Horizontal).toString();
                for (const QWidget* p = t; p; p = p->parentWidget()) if (!p->whatsThis().isEmpty()) return titled(name, p->whatsThis());
                return titled(name, {});
            }
        if (auto* t = qobject_cast<QTabBar*>(w)) { const int i = t->tabAt(at); return i < 0 ? QString() : titled(plainName(t->tabText(i)), t->tabToolTip(i)); }
        if (auto* b = qobject_cast<QToolButton*>(w); b && b->defaultAction()) {
            const QAction* a = b->defaultAction();
            const QString keys = a->shortcut().toString(QKeySequence::NativeText);
            QString t = a->whatsThis().startsWith("<b>") ? a->whatsThis() : titled(plainName(a->text()), a->whatsThis());
            if (!keys.isEmpty()) t.replace(t.indexOf("</b>"), 4, " (" + keys + ")</b>");
            return t;
        }
        const QString tip = w->toolTip(), balloon = w->whatsThis();
        if (dynamic_cast<TileCanvas*>(w) || !row.isEmpty()) { // the row first, and then what the list is for
            if (row.isEmpty()) row = tip;
            if (!full) return row;
            for (const QWidget* p = w; p; p = p->parentWidget()) if (!p->whatsThis().isEmpty()) return row.isEmpty() ? p->whatsThis() : row + "<hr>" + p->whatsThis();
            return row;
        }
        if (!full && !tip.isEmpty()) return tip;
        if (const auto* b = qobject_cast<QAbstractButton*>(w); !full && b && b->text().isEmpty()) return labelOf(w);
        if (full && !balloon.isEmpty()) return balloon;
        const bool field = qobject_cast<QAbstractSpinBox*>(w) || qobject_cast<QComboBox*>(w) || qobject_cast<QAbstractButton*>(w) || qobject_cast<QAbstractSlider*>(w) || (qobject_cast<QLineEdit*>(w) && !qobject_cast<QAbstractSpinBox*>(w->parentWidget()) && !qobject_cast<QComboBox*>(w->parentWidget()));
        if (full && field && !qobject_cast<QScrollBar*>(w)) {
            QString how;
            if (!w->isEnabled()) how = Palette::tr("Not in use with the choices that are made now.");
            else if (qobject_cast<QDoubleSpinBox*>(w) || dynamic_cast<WholeBox*>(w)) how = Palette::tr("Type a number or a sum, such as 30-2.5 or 12/3, or change it with the arrow keys or the mouse wheel.");
            else if (qobject_cast<QAbstractSpinBox*>(w)) how = Palette::tr("Type a number, or change it with the arrow keys or the mouse wheel.");
            else if (qobject_cast<QComboBox*>(w)) how = Palette::tr("Click to choose from the list.");
            else if (qobject_cast<QLineEdit*>(w)) how = Palette::tr("Type a text.");
            else if (qobject_cast<QCheckBox*>(w)) how = Palette::tr("Click to turn it on or off.");
            else if (qobject_cast<QRadioButton*>(w)) how = Palette::tr("Click to choose this one instead of the others.");
            else if (qobject_cast<QAbstractSlider*>(w)) how = Palette::tr("Drag it, or use the arrow keys.");
            return titled(plainName(labelOf(w)), !tip.isEmpty() ? tip : how);
        }
        if (full && !tip.isEmpty()) return tip;
        if (full) if (const auto* l = qobject_cast<QLabel*>(w)) { // the label of a field tells about the field
            const QWidget* p = l->parentWidget();
            for (const auto* f : p ? p->findChildren<QFormLayout*>() : QList<QFormLayout*>{}) for (int r = 0; r < f->rowCount(); ++r) {
                const auto *a = f->itemAt(r, QFormLayout::LabelRole), *b = f->itemAt(r, QFormLayout::FieldRole);
                if (a && a->widget() == l && b && b->widget()) return helpFor(b->widget(), {}, true);
            }
        }
    }
    return {};
}
