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
    if (jaws == JawKind::Own || jaws == JawKind::Drawn) return;
    const Row& r = *std::ranges::find_if(rows, [d](const Row& x) { return d < x.upTo; });
    if (jaws == JawKind::Segment) { segmentDiameter = d; segmentGap = 3; jawHeight = r.segment; return; }
    const auto& m = jaws == JawKind::Hard ? r.hard : r.soft;
    jawLength = m[0];
    jawWidth = m[1];
    jawHeight = jaws == JawKind::SoftHigh ? r.high : m[2];
}

void Chucking::useJaw(const JawShape& j, int step) {
    jaws = JawKind::Drawn;
    drawn = j;
    holdStep = std::clamp(step, 0, std::max(0, static_cast<int>(j.steps.size()) - 1));
    jawLength = j.length; jawWidth = j.width; jawHeight = j.height; endRadius = j.endRadius;
    if (!j.steps.empty()) grip = j.steps[static_cast<std::size_t>(holdStep)].depth;
}

std::string JawShape::problem() const {
    if (length <= 0 || width <= 0 || height <= 0 || inner < 0) return "The length, width and height of the jaw must be positive.";
    if (steps.empty() || steps.size() > kMaxJawSteps) return "A jaw has from one to eight steps.";
    if (noseWidth < 0 || noseWidth > width || noseAngle < 1 || noseAngle > 90) return "The inner end cannot be wider than the jaw, and its angle is from 1 to 90 degrees.";
    if (chamfer < 0 || chamfer >= std::min(length, height)) return "The chamfer is too large for the jaw.";
    double depth = 0, before = inner + 2 * length;
    for (const JawStep& s : steps) {
        if (s.depth <= depth || s.depth > height) return "Every step must be deeper than the one in front of it, and not deeper than the jaw is high.";
        if (std::abs(s.angle) > 60 || s.radius < 0 || s.radius > s.depth - depth) return "The angle or the corner radius of a step is not valid.";
        const double front = s.diameter + 2 * std::tan(radians(s.angle)) * (s.depth - depth);
        if (s.diameter < inner || s.diameter > before || front > before || front < inner) return "Every step must be smaller than the one in front of it, and not smaller than the inner end.";
        if (s.radius > (s.diameter - inner) / 2 + 1e-9) return "The angle or the corner radius of a step is not valid.";
        depth = s.depth;
        before = s.diameter;
    }
    const double front = steps[0].diameter / 2 + std::tan(radians(steps[0].angle)) * steps[0].depth;
    if (inner / 2 + length - chamfer < front + 0.5) return "The first step goes past the outer end of the jaw.";
    return {};
}
std::vector<JawShape::Slice> JawShape::slices() const {
    std::vector<double> at{0, height};
    if (chamfer > 0) for (int i = 1; i <= 4; ++i) at.push_back(chamfer * i / 4);
    double top = 0;
    for (const JawStep& s : steps) {
        at.push_back(s.depth);
        if (s.angle != 0) for (int i = 1; i < 6; ++i) at.push_back(top + (s.depth - top) * i / 6);
        if (s.radius > 0) for (int i = 1; i <= 6; ++i) at.push_back(s.depth - s.radius * (1 - std::cos(radians(15.0 * i))));
        top = s.depth;
    }
    std::ranges::sort(at);
    at.erase(std::unique(at.begin(), at.end(), [](double a, double b) { return b - a < 1e-6; }), at.end());
    const auto wall = [&](std::size_t step, double depth) {
        if (step >= steps.size()) return inner / 2;
        const JawStep& s = steps[step];
        const double up = std::max(0.0, s.depth - depth), straight = s.diameter / 2 + std::tan(radians(s.angle)) * up;
        return up < s.radius ? straight - (s.radius - std::sqrt(std::max(0.0, s.radius * s.radius - (s.radius - up) * (s.radius - up)))) : straight;
    };
    std::vector<Slice> out;
    std::size_t step = 0;
    for (std::size_t i = 1; i < at.size(); ++i) {
        while (step < steps.size() && at[i - 1] >= steps[step].depth - 1e-6) ++step;
        out.push_back({at[i - 1], at[i], wall(step, at[i - 1]), wall(step, at[i]), std::max(0.0, chamfer - at[i - 1]), std::max(0.0, chamfer - at[i])});
    }
    return out;
}

Region Held::body() const {
    if (diameter <= 0 || height <= 0) return {};
    return rectangle({back(), front - jawHeight, std::min(bore, diameter - 1) / 2, diameter / 2});
}
Polyline Held::across(const HeldJaw& j, double inner) const {
    const double half = jawWidth / 2, sector = jaws.size() > 2 ? std::tan(std::numbers::pi / static_cast<double>(jaws.size())) : 1e9;
    const auto bored = [&](double t) { // drawn jaws keep the round they were bored with, and may be pointed
        const double r = inner - j.shift, tip = j.inner, free = drawn->noseWidth > 0 ? std::abs(t) - drawn->noseWidth / 2 : 0.0;
        double x = j.shift + std::sqrt(std::max(0.0, r * r - t * t));
        if (free > 0 && drawn->noseAngle < 89.9) x = std::max(x, tip + free / std::tan(radians(drawn->noseAngle)));
        return std::min(std::max(x, std::abs(t) / sector), j.outer - 0.5);
    };
    const auto in = [&](double t) { return drawn ? bored(t) : std::min(std::max(std::sqrt(std::max(0.0, inner * inner - t * t)), std::abs(t) / sector), j.outer - 0.5); }; // jaws side by side do not cross
    const auto out = [&](double t) { return j.end > 0 ? j.outer - j.end + std::sqrt(std::max(0.0, j.end * j.end - t * t)) : j.outer; };
    Polyline p;
    constexpr int n = 24;
    for (int k = 0; k <= n; ++k) { const double t = half * (2.0 * k / n - 1); p.push_back({t, in(t)}); }
    for (int k = n; k >= 0; --k) { const double t = half * (2.0 * k / n - 1); p.push_back({t, std::max(out(t), in(t) + 0.1)}); }
    return p;
}
Region Held::jaw(const HeldJaw& j, bool spinning) const {
    double reach = j.outer;
    if (spinning && !segments) for (const Point p : across(j, j.inner)) reach = std::max(reach, length(p));
    Region out;
    const auto piece = [&](double from, double to, double inner) { if (to - from > 1e-6) out.push_back({{front - to, inner}, {front - from, inner}, {front - from, reach}, {front - to, reach}}); };
    if (drawn) {
        for (const JawShape::Slice& s : drawn->slices())
            out.push_back(convexHull({{front - s.to, s.wallTo + j.shift}, {front - s.from, s.wallFrom + j.shift}, {front - s.from, reach - s.offFrom}, {front - s.to, reach - s.offTo}}));
        return out;
    }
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
    const JawShape* own = c.shape();
    if (own) h.drawn = *own;
    const double bored = own ? own->steps[static_cast<std::size_t>(std::clamp(c.holdStep, 0, static_cast<int>(own->steps.size()) - 1))].diameter / 2 : 0.0;
    const double inner = c.inner.value_or(own ? std::max(0.0, grip - bored + own->inner / 2) : std::max(0.0, grip - std::min(15.0, 0.25 * c.jawLength)));
    const int n = std::clamp(c.count, 1, kMaxJaws);
    const auto place = [&](int i) { return c.each && i < static_cast<int>(c.places.size()) ? c.places[static_cast<std::size_t>(i)] : JawPlace{}; };
    const auto angle = [&](int i) { return place(i).angle.value_or(c.angle + 360.0 * i / n); };
    for (int i = 0; i < n; ++i) {
        HeldJaw j;
        j.angle = angle(i);
        j.inner = place(i).radius.value_or(inner);
        if (own) j.shift = j.inner - own->inner / 2;
        j.grip = own ? bored + j.shift : std::max(grip, j.inner); // a jaw that stands further out than the work has no step
        j.outer = h.segments ? std::max(c.segmentDiameter / 2, j.grip + 2) : std::max(j.inner + c.jawLength, j.grip + 2);
        j.end = h.segments || c.endRadius <= 0 ? 0.0 : std::max(c.endRadius, h.jawWidth / 2); // it cannot be rounder than half round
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

RpmLimit rpmLimit(const Machine& machine, const std::array<Chucking, 2>& chucking, int spindle) {
    RpmLimit low;
    const auto take = [&](RpmLimit::By by, double rpm) { if (rpm > 0 && (low.by == RpmLimit::By::Nothing || rpm < low.rpm)) low = {by, rpm}; };
    const Chucking& c = chucking[static_cast<std::size_t>(spindle)];
    take(RpmLimit::By::Spindle, machine.turnRpm[static_cast<std::size_t>(spindle)]);
    if (const ChuckType* t = c.on ? machine.chuck(c.chuck) : nullptr) take(RpmLimit::By::Chuck, t->maxRpm);
    take(RpmLimit::By::Clamping, c.maxRpm);
    return low;
}

} // namespace nc
