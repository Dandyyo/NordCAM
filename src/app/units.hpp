// Millimetres and inches. Every value in the program is in millimetres; only what is shown and typed is converted.
#pragma once
#include <QDoubleSpinBox>
#include <QString>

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

// A field for a length. value() is in millimetres whatever the field shows.
class LengthBox : public QDoubleSpinBox {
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
void showUnits(const QWidget* in, bool inch); // all length fields in a form
