#include "units.hpp"
#include "document.hpp"
#include <QLocale>
#include <cmath>

namespace { bool inch = false; }
bool inches() { return inch; }
void setInches(bool on) { inch = on; }
QString lengthUnit() { return inch ? QStringLiteral("in") : QStringLiteral("mm"); }
QString len(double mm, bool in) { return in ? num(mm / 25.4, 4) : num(mm); }
QString len(double mm) { return len(mm, inch); }
QString speedText(double metres) { return inch ? num(metres * 3.280839895, 0) + " ft/min" : num(metres) + " m/min"; }
double typedLength(double shown) { return inch ? shown * 25.4 : shown; }
QDoubleSpinBox* unitBox(const QString& unit, int decimals) {
    if (unit == " mm") return takes(new LengthBox(LengthBox::What::Length, {}, decimals), Takes::Length);
    if (unit.startsWith(" mm/")) return new LengthBox(LengthBox::What::Feed, unit.mid(3), decimals);
    if (unit.startsWith(" m/")) return new LengthBox(LengthBox::What::Speed, unit.mid(2), decimals);
    // A box that has a word for zero gets zero when it is emptied, not the number that was there.
    class Plain : public QDoubleSpinBox {
        void fixup(QString& s) const override {
            QString t = s;
            if (t.endsWith(suffix())) t.chop(suffix().size());
            if (!specialValueText().isEmpty() && t.trimmed().isEmpty()) s = textFromValue(minimum()) + suffix(); else QDoubleSpinBox::fixup(s);
        }
    };
    auto* b = new Plain;
    b->setDecimals(decimals);
    b->setSuffix(unit);
    if (unit == QStringLiteral("°")) takes(b, Takes::Angle);
    return b;
}
QString lenUnit(double mm) { return len(mm) + " " + lengthUnit(); }
double upwards(double mm, bool in) { return in ? std::ceil(mm / 25.4 * 20 - 1e-6) / 20 * 25.4 : std::ceil(mm - 1e-6); }
QString upTo(double mm, bool in) { return in ? num(upwards(mm, in) / 25.4, 2) + " in" : num(upwards(mm, in), 0) + " mm"; }

LengthBox::LengthBox(What what, const QString& per, int decimals) : what_(what), per_(per), decimals_(decimals), inch_(inches()) { look(); }
double LengthBox::scale() const { return !inch_ ? 1 : what_ == What::Speed ? 3.280839895 : 1 / 25.4; }
void LengthBox::look() {
    // The value itself needs more decimals than an inch shows, or it would be rounded on the way.
    setDecimals(inch_ ? 7 : decimals_);
    setSuffix((what_ == What::Speed ? (inch_ ? " ft" : " m") : inch_ ? " in" : " mm") + per_);
}
void LengthBox::setInch(bool on) {
    if (on == inch_) return;
    inch_ = on;
    const double v = value();
    const QSignalBlocker quiet(this);
    look();
    setValue(v);
}
QString LengthBox::textFromValue(double v) const {
    if (!inch_) return QDoubleSpinBox::textFromValue(v);
    return locale().toString(v * scale(), 'f', what_ == What::Speed ? 0 : what_ == What::Feed ? 5 : 4);
}
double LengthBox::valueFromText(const QString& text) const {
    if (!inch_) return QDoubleSpinBox::valueFromText(text);
    QString t = text;
    if (!specialValueText().isEmpty() && t == specialValueText()) return minimum();
    if (t.endsWith(suffix())) t.chop(suffix().size());
    t = t.trimmed();
    if (t == textFromValue(value())) return value(); // untouched, so nothing is rounded
    bool ok = false;
    const double v = locale().toDouble(t, &ok);
    return ok ? v / scale() : t.toDouble() / scale();
}
QValidator::State LengthBox::validate(QString& text, int& at) const {
    if (!inch_) return QDoubleSpinBox::validate(text, at);
    QString t = text;
    if (!specialValueText().isEmpty() && t == specialValueText()) return QValidator::Acceptable;
    if (t.endsWith(suffix())) t.chop(suffix().size());
    t = t.trimmed();
    if (t.isEmpty() || t == "-" || t == "." || t == "-." || t == ",") return QValidator::Intermediate;
    bool ok = false;
    double v = locale().toDouble(t, &ok);
    if (!ok) v = t.toDouble(&ok);
    if (!ok) return QValidator::Invalid;
    v /= scale();
    constexpr double slack = 1e-6;
    return v >= minimum() - slack && v <= maximum() + slack ? QValidator::Acceptable : QValidator::Intermediate;
}
void showUnits(const QWidget* in, bool on) {
    for (QDoubleSpinBox* b : in->findChildren<QDoubleSpinBox*>()) if (auto* l = dynamic_cast<LengthBox*>(b)) l->setInch(on);
}
