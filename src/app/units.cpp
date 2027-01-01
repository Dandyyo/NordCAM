#include "units.hpp"
#include "document.hpp"
#include <QLineEdit>
#include <QLocale>
#include <QRegularExpression>
#include <cmath>
#include <functional>
#include <type_traits>
#include <utility>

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
    class Plain : public SumBox {
        void fixup(QString& s) const override { if (!specialValueText().isEmpty() && bare(s).trimmed().isEmpty()) s = textFromValue(minimum()) + suffix(); else SumBox::fixup(s); }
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

// ---- Sums --------------------------------------------------------------------------------
std::optional<double> sumOf(const QString& text) {
    const QString t = QString(text).replace(',', '.').replace(QChar(0x2212), '-').replace(QChar(0xd7), '*').replace(QChar(0xf7), '/');
    qsizetype i = 0;
    const auto space = [&] { while (i < t.size() && t[i].isSpace()) ++i; };
    const auto next = [&](char c) { space(); if (i < t.size() && t[i] == QLatin1Char(c)) { ++i; return true; } return false; };
    const auto digits = [&] { const qsizetype from = i; while (i < t.size() && t[i] >= '0' && t[i] <= '9') ++i; return t.mid(from, i - from); };
    std::function<std::optional<double>()> sum;
    const auto value = [&]() -> std::optional<double> {
        const double sign = next('-') ? -1 : (next('+'), 1); // only one: with two of them a key was hit twice
        if (next('(')) { const auto v = sum(); return v && next(')') ? std::optional(sign * *v) : std::nullopt; }
        const QString whole = digits();
        if (i < t.size() && t[i] == '.') { ++i; const QString part = digits(); return whole.isEmpty() && part.isEmpty() ? std::nullopt : std::optional(sign * (whole + "." + part + "0").toDouble()); }
        if (whole.isEmpty()) return {};
        // A whole number with a fraction after it, as 1 3/8.
        const qsizetype after = i;
        if (space(); i > after) if (const QString over = digits(); !over.isEmpty()) {
            const double under = next('/') ? (space(), digits().toDouble()) : 0;
            return under > 0 ? std::optional(sign * (whole.toDouble() + over.toDouble() / under)) : std::nullopt;
        }
        i = after;
        return sign * whole.toDouble();
    };
    const auto product = [&]() -> std::optional<double> {
        auto v = value();
        while (v) {
            if (next('*')) { const auto by = value(); v = by ? std::optional(*v * *by) : by; }
            else if (next('/')) { const auto by = value(); v = by && *by != 0 ? std::optional(*v / *by) : std::nullopt; }
            else break;
        }
        return v;
    };
    sum = [&]() -> std::optional<double> {
        auto v = product();
        while (v) {
            if (next('+')) { const auto with = product(); v = with ? std::optional(*v + *with) : with; }
            else if (next('-')) { const auto with = product(); v = with ? std::optional(*v - *with) : with; }
            else break;
        }
        return v;
    };
    const auto v = sum();
    space();
    return v && i == t.size() && std::isfinite(*v) ? v : std::nullopt;
}
namespace {
bool onlySum(const QString& t) { static const QRegularExpression all(QStringLiteral("^[-+*/(). ,0-9\u2212\u00d7\u00f7]*$")); return all.match(t).hasMatch(); }
// Two signs in a row, or two points in one number.
bool nonsense(const QString& t) { static const QRegularExpression twice(QStringLiteral("^\\s*[-+\u2212]\\s*[-+\u2212]|[.,][0-9]*[.,]")); return twice.match(t).hasMatch(); }
} // namespace
template <class Box> Summing<Box>::Summing() {
    // This comes before value() follows what is typed.
    QObject::connect(this->lineEdit(), &QLineEdit::textEdited, this, [this] { if (!std::exchange(typing_, true)) before_ = this->value(); });
    QObject::connect(this, &Box::editingFinished, this, &Summing::finished);
}
template <class Box> QString Summing<Box>::bare(QString t) const {
    if (!this->prefix().isEmpty() && t.startsWith(this->prefix())) t.remove(0, this->prefix().size());
    if (!this->suffix().isEmpty() && t.endsWith(this->suffix())) t.chop(this->suffix().size());
    return t;
}
template <class Box> bool Summing<Box>::isSum(const QString& text) const {
    if (!this->specialValueText().isEmpty() && text == this->specialValueText()) return false;
    // A space after a number can be the first part of 1 3/8.
    static const QRegularExpression works(QStringLiteral("[(*/\u00d7\u00f7]|[^ ] *[-+\u2212]|[0-9.,] +"));
    const QString t = bare(text);
    return onlySum(t) && works.match(t).hasMatch();
}
template <class Box> QValidator::State Summing<Box>::validate(QString& text, int& at) const {
    if (!this->specialValueText().isEmpty() && text == this->specialValueText()) return Box::validate(text, at);
    const QString t = bare(text);
    if (!onlySum(t)) return Box::validate(text, at);
    text.replace(',', '.');
    if (nonsense(t)) return QValidator::Invalid;
    if (isSum(text)) return QValidator::Intermediate;
    // A number with too many decimals, or outside the limits, can be the start of a sum that is right.
    QString copy = text;
    int there = at;
    const QValidator::State state = Box::validate(copy, there);
    if (state == QValidator::Invalid) return QValidator::Intermediate;
    text = copy;
    at = there;
    return state;
}
template <class Box> void Summing<Box>::fixup(QString& text) const {
    QString t = bare(text).trimmed();
    if (!onlySum(t)) return Box::fixup(text);
    auto v = sumOf(t);
    if (!v && !t.isEmpty() && QStringLiteral("+-*/\u2212\u00d7\u00f7").contains(t.back())) v = sumOf(t.chopped(1));
    constexpr double slack = 1e-6;
    const double low = this->minimum() * perUnit() - slack, high = this->maximum() * perUnit() + slack;
    if constexpr (std::is_same_v<Box, QSpinBox>) { if (v && std::abs(*v - std::round(*v)) > slack) v.reset(); }
    if (v && *v > low && *v < high) {
        // All the decimals the field has: in inches it has more than it shows.
        if constexpr (std::is_same_v<Box, QSpinBox>) text = this->textFromValue(static_cast<int>(std::lround(*v)));
        else text = this->locale().toString(std::clamp(*v, this->minimum() * perUnit(), this->maximum() * perUnit()), 'f', this->decimals());
        text = this->prefix() + text + this->suffix();
    } else {
        const auto back = static_cast<decltype(this->value())>(typing_ ? before_ : this->value());
        const bool special = !this->specialValueText().isEmpty() && back == this->minimum();
        text = special ? this->specialValueText() : this->prefix() + this->textFromValue(back) + this->suffix();
    }
}
template class Summing<QDoubleSpinBox>;
template class Summing<QSpinBox>;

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
    if (!specialValueText().isEmpty() && text == specialValueText()) return minimum();
    const QString t = bare(text).trimmed();
    if (t == textFromValue(value())) return value(); // untouched, so nothing is rounded
    bool ok = false;
    const double v = locale().toDouble(t, &ok);
    return ok ? v / scale() : t.toDouble() / scale();
}
QValidator::State LengthBox::validate(QString& text, int& at) const {
    if (!inch_ || isSum(text)) return SumBox::validate(text, at);
    if (!specialValueText().isEmpty() && text == specialValueText()) return QValidator::Acceptable;
    text.replace(',', '.');
    const QString t = bare(text).trimmed();
    if (t.isEmpty() || t == "-" || t == "." || t == "-." || t == ",") return QValidator::Intermediate;
    bool ok = false;
    double v = locale().toDouble(t, &ok);
    if (!ok) v = t.toDouble(&ok);
    if (!ok) return QValidator::Invalid;
    v /= scale();
    constexpr double slack = 1e-6;
    return v >= minimum() - slack && v <= maximum() + slack ? QValidator::Acceptable : QValidator::Intermediate;
}
std::vector<double> typedDepths(const QString& text, bool in) {
    std::vector<double> out;
    const double unit = in ? 25.4 : 1;
    for (const QString& s : text.split(';', Qt::SkipEmptyParts)) {
        if (const auto v = sumOf(s)) { out.push_back(*v * unit); continue; }
        for (const QString& one : s.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts)) if (const auto v = sumOf(one)) out.push_back(*v * unit);
    }
    return out;
}
void showUnits(const QWidget* in, bool on) {
    for (QDoubleSpinBox* b : in->findChildren<QDoubleSpinBox*>()) if (auto* l = dynamic_cast<LengthBox*>(b)) l->setInch(on);
    for (QLineEdit* b : in->findChildren<QLineEdit*>()) if (auto* l = dynamic_cast<LengthsEdit*>(b)) l->setInch(on);
}
