// A picture that explains the numbers of a form. Each measure stands with its value where it belongs on the tool or the work,
// and lights up while its field is in use. A click on a measure goes to the field.
#pragma once
#include <QPointer>
#include <QWidget>
#include <vector>

class MeasurePicture : public QWidget {
public:
    explicit MeasurePicture(QWidget* parent = nullptr);
    void explains(QWidget* field, const QString& key);  // several fields can share a measure
    void light(const QString& key);                     // as when its field is used; empty for none
    [[nodiscard]] const QString& lit() const { return lit_; }
    [[nodiscard]] QStringList shown() const;            // the measures in the picture now, with their texts, for tests: "key=text"
    [[nodiscard]] QPoint placeOf(const QString& key) const; // the middle of its text

protected:
    virtual void draw(QPainter& p) = 0;
    // A measure from a to b, moved `off` pixels sideways (to the left of the way from a to b, as it is seen), with lines out to it.
    void measure(QPainter& p, QPointF a, QPointF b, double off, const QString& text, const QString& key);
    // An angle around `middle` from one direction to another, in degrees against the clock from the right.
    void angle(QPainter& p, QPointF middle, double radius, double from, double to, const QString& text, const QString& key);
    // A line from a point to a text beside it.
    void pointTo(QPainter& p, QPointF at, QPointF label, const QString& text, const QString& key);
    // Only a text, for what has no arrow.
    void label(QPainter& p, QPointF middle, const QString& text, const QString& key);
    [[nodiscard]] QPen pen(const QString& key, double width = 1.0) const;
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void leaveEvent(QEvent*) override;
    bool eventFilter(QObject* o, QEvent* e) override;

private:
    struct Label { QRectF box; QString text, key; };
    struct Link { QPointer<QWidget> field; QString key; };
    void paintLabels(QPainter& p);
    [[nodiscard]] QWidget* fieldOf(const QString& key) const;
    std::vector<Label> labels_;
    std::vector<Link> links_;
    QString lit_, over_;
};
