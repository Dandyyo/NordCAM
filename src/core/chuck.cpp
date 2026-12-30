#include "core/chuck.hpp"
#include <algorithm>
#include <array>

namespace nc {

void Chucking::fitJaws(double d) {
    // Length, width and height of soft and hard jaws, height of high jaws and of segments. The segments are estimated.
    struct Row { double upTo; std::array<double, 3> soft, hard; double high, segment; };
    static constexpr std::array<Row, 4> rows{{
        {230, {95, 35, 37}, {94, 35, 40}, 80, 50}, {280, {110, 40, 42}, {110, 40, 40}, 80, 50},
        {340, {130, 50, 50}, {130, 50, 50}, 80, 50}, {1e9, {165, 60, 72}, {165, 60, 80}, 120, 75}}};
    if (jaws == JawKind::Own) return;
    const Row& r = *std::ranges::find_if(rows, [d](const Row& x) { return d < x.upTo; });
    if (jaws == JawKind::Segment) { segmentDiameter = d; segmentGap = 3; jawHeight = r.segment; return; }
    const auto& m = jaws == JawKind::Hard ? r.hard : r.soft;
    jawLength = m[0];
    jawWidth = m[1];
    jawHeight = jaws == JawKind::SoftHigh ? r.high : m[2];
}

Region Held::body() const {
    if (diameter <= 0 || height <= 0) return {};
    return rectangle({back(), front - jawHeight, std::min(bore, diameter - 1) / 2, diameter / 2});
}
Region Held::jaw(const HeldJaw& j, bool spinning) const {
    const auto edge = [&](double depth) {
        const double in = depth >= j.top ? 0.0 : j.top - std::sqrt(std::max(0.0, j.top * j.top - (j.top - depth) * (j.top - depth)));
        return spinning && !segments ? std::hypot(j.outer - in, jawWidth / 2 - in) : j.outer - in;
    };
    Region out;
    const auto piece = [&](double from, double to, double inner) {
        if (to - from < 1e-6) return;
        Polyline p{{front - to, inner}, {front - from, inner}, {front - from, edge(from)}};
        for (int k = 1; k <= 8 && j.top > 0; ++k) if (const double d = j.top * (1 - std::cos(k * std::numbers::pi / 16)); d > from + 1e-6 && d < to - 1e-6) p.push_back({front - d, edge(d)});
        p.push_back({front - to, edge(to)});
        out.push_back(convexHull(std::move(p)));
    };
    piece(0, step, j.grip);
    piece(step, jawHeight, j.inner);
    return out;
}
Region Held::swept() const {
    if (!on) return {};
    Region all = body();
    for (const HeldJaw& j : jaws) for (Polyline& p : jaw(j, true)) all.push_back(std::move(p));
    return unite(all, {});
}

Held hold(const Chucking& c, const ChuckType* type, const Region& stock) {
    Held h;
    const auto box = bounds(stock);
    if (!c.on || !box) return h;
    h.on = true;
    h.segments = c.jaws == JawKind::Segment;
    if (type) { h.diameter = type->diameter; h.height = type->height; h.bore = type->bore; }
    h.jawWidth = c.jawWidth;
    h.jawHeight = std::max(1.0, c.jawHeight);
    h.gap = c.segmentGap;
    h.step = std::clamp(c.grip, 0.5, h.jawHeight);
    h.front = c.front.value_or(box->zMin + h.step);
    if (const auto b = bounds(intersect(stock, rectangle({h.front - h.step, h.front, 0, 1e5})))) h.workRadius = b->xMax;
    const double grip = c.diameter ? *c.diameter / 2 : h.workRadius > 0 ? h.workRadius : box->xMax;
    const double inner = c.inner.value_or(std::max(0.0, grip - std::min(15.0, 0.25 * c.jawLength)));
    const int n = std::clamp(c.count, 1, kMaxJaws);
    const auto place = [&](int i) { return c.each && i < static_cast<int>(c.places.size()) ? c.places[static_cast<std::size_t>(i)] : JawPlace{}; };
    const auto angle = [&](int i) { return place(i).angle.value_or(c.angle + 360.0 * i / n); };
    for (int i = 0; i < n; ++i) {
        HeldJaw j;
        j.angle = angle(i);
        j.inner = place(i).radius.value_or(inner);
        j.grip = std::max(grip, j.inner); // a jaw that stands further out than the work has no step
        j.outer = h.segments ? std::max(c.segmentDiameter / 2, j.grip + 2) : std::max(j.inner + c.jawLength, j.grip + 2);
        j.top = std::max(0.0, std::min({c.topRadius, h.jawHeight, j.outer - j.grip, h.segments ? 1e9 : h.jawWidth / 2}));
        // A segment goes halfway to its neighbour, but never further than its share of the circle.
        if (h.segments) {
            j.left = j.right = 360.0 / std::max(2, n) / 2;
            for (int k = 0; k < n; ++k) if (k != i) {
                const double to = std::remainder(angle(k) - j.angle, 360.0);
                if (to >= 0) j.right = std::min(j.right, to / 2);
                if (to <= 0) j.left = std::min(j.left, -to / 2);
            }
        }
        h.jaws.push_back(j);
    }
    return h;
}

} // namespace nc
