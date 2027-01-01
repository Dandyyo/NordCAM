// Millimetres and inches. Every value in the program is in millimetres; only what is shown and typed is converted.
#pragma once
#include <QDoubleSpinBox>
#include <QLineEdit>
#include <QString>
#include <optional>
#include <utility>
#include <vector>

[[nodiscard]] bool inches();              // what the document asks for
void setInches(bool on);
[[nodiscard]] inline double unitScale() { return inches() ? 1 / 25.4 : 1; } // shown length per millimetre
[[nodiscard]] QString lengthUnit();       // "mm" or "in"
[[nodiscard]] QString len(double mm);     // only the number
[[nodiscard]] QString len(double mm, bool inch);
[[nodiscard]] QString speedText(double metres);  // per minute, with the unit
[[nodiscard]] double typedLength(double shown);  // back to millimetres
[[nodiscard]] QString lenUnit(double mm); // with the unit
[[nodiscard]] double upwards(double mm, bool inch);  // to a whole millimetre, or a twentieth of an inch
[[nodiscard]] QString upTo(double mm, bool inch);    // the same with the unit

// What a sum such as 30-2.5, 12/3, 2*(4+1) or 1 3/8 comes to. Nothing when it is not finished, or is something else.
[[nodiscard]] std::optional<double> sumOf(const QString& text);

// A number field that can work out a sum. The number comes when the field is left or Enter is pressed, and then the sum is gone.
// A sign at the end is left out. Something else that cannot be worked out, or is outside the limits, gives back the number that
// was there before the typing began. A comma is the same as a point, also when it is pasted.
template <class Box> class Summing : public Box {
public:
    Summing();
    [[nodiscard]] QValidator::State validate(QString& text, int& at) const override;
    void fixup(QString& text) const override;
    void finished() { typing_ = false; } // what is typed after this is a new number
protected:
    [[nodiscard]] virtual double perUnit() const { return 1; } // what the field shows when value() is 1
    [[nodiscard]] QString bare(QString text) const;             // without what stands before and after the number
    [[nodiscard]] bool isSum(const QString& text) const;
private:
    bool typing_{false};
    double before_{0};
};
extern template class Summing<QDoubleSpinBox>;
extern template class Summing<QSpinBox>;
using SumBox = Summing<QDoubleSpinBox>;
using WholeBox = Summing<QSpinBox>; // only whole numbers
// A field for a length. value() is in millimetres whatever the field shows.
class LengthBox : public SumBox {
public:
    enum class What { Length, Feed, Speed }; // Feed also has a length in it: mm/rev or mm/min; Speed is m/min or ft/min
    explicit LengthBox(What what = What::Length, const QString& per = {}, int decimals = 3);
    void setInch(bool on);
    void setPer(const QString& per) { per_ = per; look(); } // what a feed is for, such as "/tooth"
    [[nodiscard]] bool inch() const { return inch_; }
    [[nodiscard]] QLineEdit* lineEditForTests() const { return lineEdit(); }
    [[nodiscard]] QString textFromValue(double v) const override;
    [[nodiscard]] double valueFromText(const QString& text) const override;
    [[nodiscard]] QValidator::State validate(QString& text, int& at) const override;
private:
    void look();
    [[nodiscard]] double scale() const;
    [[nodiscard]] double perUnit() const override { return scale(); }
    What what_;
    QString per_; // what comes after the unit, as "/rev"
    int decimals_;
    bool inch_;
};
// The right kind of field for a unit: " mm", " mm/…" and " m/…" follow the document, and others are plain numbers.
// What a number field gets from a click on the model with Alt held down. H and V are the axes of the plane that is worked in.
enum class Takes { Nothing, Length, Diameter, Radius, Z, H, V, Angle };
template <class Box> Box* takes(Box* b, Takes t) { b->setProperty("takes", static_cast<int>(t)); return b; }
[[nodiscard]] inline Takes whatItTakes(const QWidget* b) { return static_cast<Takes>(b->property("takes").toInt()); }
QDoubleSpinBox* unitBox(const QString& unit, int decimals);
[[nodiscard]] std::vector<double> typedDepths(const QString& text, bool in = inches()); // with a semicolon or a space between them, in millimetres
// Lengths in one line. They keep their size when the unit is changed.
class LengthsEdit : public QLineEdit {
public:
    explicit LengthsEdit(std::vector<double> mm) : mm_(std::move(mm)), inch_(inches()) { look(); }
    [[nodiscard]] std::vector<double> lengths() const { return text() == shown_ ? mm_ : typedDepths(text(), inch_); } // nothing is rounded when they are not touched
    void setInch(bool on) { if (on == inch_) return; mm_ = lengths(); inch_ = on; look(); }
private:
    void look() { QStringList l; for (const double d : mm_) l << len(d, inch_); shown_ = l.join(QStringLiteral("; ")); setText(shown_); }
    std::vector<double> mm_;
    QString shown_;
    bool inch_;
};
void showUnits(const QWidget* in, bool inch); // all length fields in a form
