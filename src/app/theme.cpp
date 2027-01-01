#include "theme.hpp"
#include <QApplication>
#include <QFile>
#include <QFontDatabase>
#include <QPainter>
#include <QPalette>
#include <QProxyStyle>
#include <QSettings>
#include <QStyle>
#include <QStyleHints>
#include <QStyleOptionSpinBox>
#include <QWidget>
#include <algorithm>
#include <tuple>
#include <utility>
#if defined(__linux__)
#include <X11/Xlib.h> // last: it defines common words as macros
#endif

namespace {
const Theme kDark{true, "#1a1e23", "#21262c", "#2a3037", "#15191d", "#38414b", "#e3e8ed", "#93a0ad",
                  "#3b96f5", "#1f3d5e", "#323a43", "#27894a", "#e29a3a", "#f06a5e", "#36424f", "#161b20"};
const Theme kLight{false, "#e9edf1", "#f7f9fa", "#ffffff", "#ffffff", "#c9d1d9", "#1b232b", "#5f6c79",
                   "#1668c7", "#d5e6f9", "#e3e9ef", "#1f8043", "#a86200", "#c22f22", "#4a5a6b", "#26303a"};
const Theme* now = &kDark;

bool systemDark(const QApplication& app) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    if (const auto s = app.styleHints()->colorScheme(); s != Qt::ColorScheme::Unknown) return s == Qt::ColorScheme::Dark;
#endif
    static const bool first = app.palette().color(QPalette::Window).lightness() < 128; // before it is changed here
    return first;
}
// The boxes with numbers. Style sheets cannot do them; see resources/theme.qss.
class NumberBoxes : public QProxyStyle {
public:
    NumberBoxes() : QProxyStyle("Fusion") {}
    // No pictures from the desktop on OK and Cancel. They are different on each computer.
    int styleHint(StyleHint hint, const QStyleOption* o, const QWidget* w, QStyleHintReturn* r) const override { return hint == SH_DialogButtonBox_ButtonsHaveIcons ? 0 : QProxyStyle::styleHint(hint, o, w, r); }
    void drawComplexControl(ComplexControl what, const QStyleOptionComplex* o, QPainter* p, const QWidget* w) const override {
        const auto* s = qstyleoption_cast<const QStyleOptionSpinBox*>(o);
        if (what != CC_SpinBox || !s) return QProxyStyle::drawComplexControl(what, o, p, w);
        const bool on = s->state & State_Enabled;
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->setPen(on && (s->state & State_HasFocus) ? now->accent : on && (s->state & State_MouseOver) ? now->dim : now->line);
        p->setBrush(on ? QBrush(now->field) : QBrush(Qt::NoBrush));
        p->drawRoundedRect(QRectF(s->rect).adjusted(0.5, 0.5, -0.5, -0.5), 5, 5);
        if (s->buttonSymbols != QAbstractSpinBox::NoButtons) for (const auto& [part, step, up] : {std::tuple{SC_SpinBoxUp, QAbstractSpinBox::StepUpEnabled, 1.0}, {SC_SpinBoxDown, QAbstractSpinBox::StepDownEnabled, -1.0}}) {
            const QPointF c = QRectF(subControlRect(CC_SpinBox, s, part, w)).center();
            const bool can = on && s->stepEnabled.testFlag(step), over = s->activeSubControls == part && (s->state & State_MouseOver);
            p->setPen(QPen(!can ? now->line : over ? now->accent : now->icon(), 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p->setBrush(Qt::NoBrush);
            p->drawPolyline(QPolygonF({c + QPointF(-3, up * 1.5), c + QPointF(0, -up * 1.5), c + QPointF(3, up * 1.5)}));
        }
        p->restore();
    }
};
QPalette paletteOf(const Theme& t) {
    QPalette p;
    using enum QPalette::ColorRole;
    for (const auto& [role, colour] : {std::pair{Window, t.panel}, {WindowText, t.text}, {Base, t.field}, {AlternateBase, t.raised}, {Text, t.text}, {Button, t.raised}, {ButtonText, t.text},
                                       {BrightText, t.error}, {ToolTipBase, t.raised}, {ToolTipText, t.text}, {PlaceholderText, t.dim}, {Highlight, t.accent}, {HighlightedText, QColor(Qt::white)},
                                       {Link, t.accent}, {LinkVisited, t.accent}, {Light, t.raised.lighter(115)}, {Midlight, t.raised}, {Mid, t.line}, {Dark, t.line.darker(130)}, {Shadow, QColor(0, 0, 0)}}) p.setColor(role, colour);
    QColor off = t.dim;
    off.setAlpha(130);
    for (const auto role : {WindowText, Text, ButtonText, HighlightedText}) p.setColor(QPalette::Disabled, role, off);
    p.setColor(QPalette::Disabled, Highlight, t.line);
    return p;
}
} // namespace

const Theme& theme() { return *now; }
QString themeChoice() { return QSettings().value("theme", "dark").toString(); }

void applyTheme(QApplication& app, const QString& name) {
    static const int size = [] { // the size the desktop asks for, within what the dialogs have room for
        for (const char* f : {"Inter-Regular", "Inter-SemiBold", "Inter-Bold", "JetBrainsMono-Regular", "JetBrainsMono-Bold"}) QFontDatabase::addApplicationFont(QStringLiteral(":/fonts/%1.ttf").arg(f));
        return std::clamp(QApplication::font().pointSize(), 9, 10);
    }();
    const bool dark = name == "system" ? systemDark(app) : name != "light";
    now = dark ? &kDark : &kLight;
    const Theme& t = *now;
    QApplication::setStyle(new NumberBoxes);
    QFont f("Inter", size);
    f.setStyleHint(QFont::SansSerif);
    QApplication::setFont(f);
    QApplication::setPalette(paletteOf(t));
    QFile file(":/theme.qss");
    if (!file.open(QIODevice::ReadOnly)) return;
    QString css = QString::fromUtf8(file.readAll());
    for (const auto& [key, colour] : {std::pair{"@window", t.window}, {"@panel", t.panel}, {"@raised", t.raised}, {"@field", t.field}, {"@line", t.line}, {"@text", t.text}, {"@dim", t.dim},
                                      {"@accent", t.accent}, {"@soft", t.soft}, {"@hover", t.hover}, {"@go", t.go}, {"@warn", t.warn}, {"@error", t.error}}) css.replace(key, colour.name());
    app.setStyleSheet(css.replace("@theme", dark ? "dark" : "light"));
}
QFont codeFont() {
    QFont f("JetBrains Mono", QApplication::font().pointSize());
    f.setStyleHint(QFont::Monospace);
    f.setFixedPitch(true);
    return f;
}
void setLook(QWidget* w, const char* look) {
    w->setProperty("look", QString::fromLatin1(look));
    w->style()->unpolish(w);
    w->style()->polish(w);
}
bool roundedWindows() {
#if defined(__linux__)
    if (const auto* x = qApp->nativeInterface<QNativeInterface::QX11Application>(); x && x->display())
        return XGetSelectionOwner(x->display(), XInternAtom(x->display(), "_NET_WM_CM_S0", False)) != 0;
    return false;
#else
    return true;
#endif
}
