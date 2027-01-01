// What the numbers of a turning process mean: the work, the cuts and the measures between them. It is not to scale, but it
// follows the form: the number of cuts, the strategy, the side that is worked on and what is switched off.
#pragma once
#include "core/operation.hpp"
#include "core/tool.hpp"
#include "measure_picture.hpp"
#include <functional>

class TurnPicture : public MeasurePicture {
public:
    explicit TurnPicture(QWidget* parent = nullptr);
    void follow(std::function<nc::Operation()> op, std::function<nc::Tool()> tool) { op_ = std::move(op); tool_ = std::move(tool); update(); }
    static bool has(nc::Process p); // there is a picture for this one

protected:
    void draw(QPainter& p) override;

private:
    // The place in the picture by how far along the cut it is and how deep in the material, both from 0 to 1.
    struct View { QRectF to; nc::Approach way; [[nodiscard]] QPointF operator()(double along, double deep) const; [[nodiscard]] QPointF into() const; [[nodiscard]] QPointF on() const; };
    void rough(QPainter& p, const nc::Operation& o);
    void contour(QPainter& p, const nc::Operation& o);
    void groove(QPainter& p, const nc::Operation& o, const nc::Tool& t);
    void thread(QPainter& p, const nc::Operation& o, const nc::Tool& t);
    void drill(QPainter& p, const nc::Operation& o, const nc::Tool& t);
    void cutOff(QPainter& p, const nc::Operation& o, const nc::Tool& t);
    std::function<nc::Operation()> op_;
    std::function<nc::Tool()> tool_;
};
