// Milling tools: every one is a profile that turns, so that the picture, the paths and the simulation use the same shape.
#include "core/tool.hpp"
#include <algorithm>
#include <array>

namespace nc {

namespace {
// A quarter of a circle or less, with the angle measured from the tip and outwards.
void arc(Polyline& p, Point centre, double radius, double from, double to) {
    if (radius < 1e-9) { p.push_back(centre); return; }
    const double step = 2 * std::acos(std::max(0.5, 1 - 0.002 / radius));
    const int n = std::max(2, static_cast<int>(std::ceil(std::abs(to - from) / step)));
    for (int i = 0; i <= n; ++i) { const double a = from + (to - from) * i / n; p.push_back({centre.z - radius * std::cos(a), centre.x + radius * std::sin(a)}); }
}
constexpr double kQuarter = std::numbers::pi / 2;
struct Tooth { double root, before, after, flat; }; // radius at the bottom of the tooth, and the flanks along the axis
Tooth tooth(const Tool& t) {
    const ThreadShape& f = threadShape(t.threadForm);
    return {t.diameter / 2 - t.toothHeight, t.toothHeight * std::tan(radians(f.lead)), t.toothHeight * std::tan(radians(f.trail)), t.tipFlat};
}
} // namespace

Polyline Tool::millProfile() const {
    const double r = diameter / 2, c = std::min(mill.corner, r), cut = std::max(mill.cut, 0.01);
    Polyline p{{0, 0}};
    switch (mill.form) {
    case MillForm::End: case MillForm::Tap: case MillForm::Reamer:
        if (mill.form == MillForm::End) { p.push_back({0, r}); break; }
        { const double lead = mill.form == MillForm::Tap ? std::min(cut / 2, 2 * pitchMax) : std::min(cut / 2, 0.05 * diameter), step = mill.form == MillForm::Tap ? 0.6 * pitchMax : lead; // a cut start
          p.push_back({0, std::max(0.0, r - step)}); p.push_back({lead, r}); }
        break;
    case MillForm::Bull: case MillForm::Shoulder: case MillForm::HighFeed: arc(p, {c, r - c}, c, 0, kQuarter); break;
    case MillForm::Ball: arc(p, {r, 0}, r, 0, kQuarter); break;
    case MillForm::Lollipop: { // to where the neck starts
        const double neck = std::min(mill.neck / 2, r);
        arc(p, {r, 0}, r, 0, std::numbers::pi - std::asin(r > 0 ? neck / r : 0));
        return p;
    }
    case MillForm::Face: {
        const double out = cut / std::tan(radians(std::clamp(mill.angle, 1.0, 90.0)));
        p.push_back({0, r});
        p.push_back({cut, r + (mill.angle >= 90 ? 0 : out)});
        return p;
    }
    case MillForm::Chamfer: {
        const double tip = std::min(mill.tip / 2, r);
        p.push_back({0, tip});
        p.push_back({(r - tip) / std::tan(radians(std::clamp(mill.angle, 1.0, 179.0) / 2)), r});
        break;
    }
    case MillForm::CornerRound: { // hollow: the middle of the radius is on the work
        const double tip = mill.tip / 2;
        p.push_back({0, tip});
        const int n = 24;
        for (int i = 1; i <= n; ++i) { const double a = kQuarter * i / n; p.push_back({c * std::sin(a), tip + c * (1 - std::cos(a))}); }
        p.push_back({c, r});
        break;
    }
    case MillForm::Taper: { // `diameter` is the one at the tip, before the radius
        const double a = radians(std::clamp(mill.angle, 0.0, 80.0));
        // The radius touches the bottom and the slanted side, so the side meets the bottom at the tip diameter unless it is a ball.
        const double back = c * std::tan((kQuarter - a) / 2);
        arc(p, {c, std::max(0.0, r - (c >= r - 1e-9 ? c : back))}, c, 0, kQuarter - a);
        const Point at = p.back();
        if (cut > at.z) p.push_back({cut, at.x + (cut - at.z) * std::tan(a)});
        return p;
    }
    case MillForm::Dovetail:
        p.push_back({0, r});
        p.push_back({cut, std::max(0.0, r - cut / std::tan(radians(std::clamp(mill.angle, 10.0, 90.0))))});
        return p;
    case MillForm::Slot: case MillForm::BoringHead: {
        const double k = std::min(c, cut / 2);
        arc(p, {k, r - k}, k, 0, kQuarter);
        if (k > 0 && mill.form == MillForm::Slot) arc(p, {cut - k, r - k}, k, kQuarter, 2 * kQuarter); else p.push_back({cut, r});
        return p;
    }
    case MillForm::ThreadSingle: case MillForm::ThreadMulti: {
        const Tooth o = tooth(*this);
        const int n = mill.form == MillForm::ThreadMulti ? std::max(1, mill.rows) : 1;
        for (int i = 0; i < n; ++i) {
            const double z = i * pitchMax, up = threadShape(threadForm).taper * z; // the diameter is the one at the tip
            p.push_back({z, o.root + up});
            p.push_back({z + o.before, r + up});
            if (o.flat > 0) p.push_back({z + o.before + o.flat, r + up});
            p.push_back({z + o.before + o.flat + o.after, o.root + up});
        }
        return p;
    }
    case MillForm::Own: p.insert(p.end(), mill.drawn.begin(), mill.drawn.end()); return p;
    }
    if (p.back().z < cut) p.push_back({cut, r});
    return p;
}

Polyline Tool::millShank() const {
    const Polyline cutting = millProfile();
    double z = cutting.back().z;
    const double neck = mill.neck > 0 ? mill.neck / 2 : 0, shank = mill.shank / 2;
    Polyline p;
    if (neck > 0 && mill.neckLength > 0) {
        p.push_back({z, neck});
        z = std::min(std::max(z, edgeLength), z + mill.neckLength);
        p.push_back({z, neck});
    }
    if (shank > 0 && edgeLength > z + 1e-9) { p.push_back({z, shank}); p.push_back({edgeLength, shank}); }
    return p;
}

double Tool::largest() const {
    if (!milling()) return diameter;
    double r = 0;
    for (const Point q : millProfile()) r = std::max(r, q.x);
    return 2 * r;
}

void Tool::fitThreadMill() {
    const double coarse = std::max(0.05, pitchMax), fine = mill.form == MillForm::ThreadSingle && pitchMin > 0 ? std::min(pitchMin, coarse) : coarse;
    const ThreadShape& f = threadShape(threadForm);
    const auto flatOf = [&](double pitch) { // a radius is drawn as the flat that leaves the same depth
        // A nut has a flat of an eighth of the pitch at the major diameter, and the cutter is programmed to that diameter.
        if (!mill.outside && (threadForm == ThreadForm::Metric || threadForm == ThreadForm::Unified || threadForm == ThreadForm::MetricJ)) return pitch / 8;
        const ThreadTooth t = threadTooth(threadForm, pitch, !mill.outside);
        const double a = radians((f.lead + f.trail) / 2);
        return t.flat > 0 ? t.flat : 2 * t.radius * (1 / std::sin(a) - 1) * std::tan(a);
    };
    tipFlat = flatOf(fine);
    // A narrow tip for the finest pitch has to go deeper in the coarsest one.
    const double flanks = std::tan(radians(f.lead)) + std::tan(radians(f.trail));
    toothHeight = threadTooth(threadForm, coarse, !mill.outside).depth + std::max(0.0, flatOf(coarse) - tipFlat) / flanks;
    if (mill.form == MillForm::ThreadMulti) toothHeight = std::min(toothHeight, (coarse - tipFlat) / flanks);
    if (mill.form == MillForm::ThreadMulti) pitchMin = pitchMax;
}

void Tool::setMillForm(MillForm f) {
    mill.form = f;
    const double d = diameter;
    const auto tenth = [](double v) { return std::round(v * 10) / 10; };
    mill.corner = f == MillForm::Bull ? std::clamp(std::round(d) / 10, 0.2, 5.0) : f == MillForm::Shoulder ? std::min(0.8, d / 4) : f == MillForm::HighFeed ? std::max(0.3, tenth(d / 12))
                : f == MillForm::CornerRound ? 2 : f == MillForm::Taper ? d / 2 : f == MillForm::BoringHead ? 0.2 : f == MillForm::Slot ? 0 : 0;
    mill.angle = f == MillForm::Chamfer ? 90 : f == MillForm::Face ? 45 : f == MillForm::Dovetail ? 60 : f == MillForm::Taper ? 3 : 90;
    mill.tip = f == MillForm::Chamfer ? tenth(d / 5) : f == MillForm::CornerRound ? std::max(0.1, d - 4) : 0;
    if (threadMill() || f == MillForm::Tap) {
        threadForm = ThreadForm::Metric;
        pitchMax = d < 3.5 ? 0.7 : d < 6 ? 1 : d < 9 ? 1.25 : 1.5;
        pitchMin = f == MillForm::ThreadSingle ? 0.5 * pitchMax : pitchMax;
        mill.rows = f == MillForm::ThreadMulti ? std::max(2, static_cast<int>(std::ceil(1.5 * d / pitchMax))) : 1;
        if (threadMill()) fitThreadMill();
    }
    if (f == MillForm::Own && mill.drawn.empty()) mill.drawn = {{0, d / 2}, {2 * d, d / 2}};
    noseRadius = 0;
    fitMill();
}

void Tool::fitMill() {
    const double d = std::max(0.1, diameter);
    const auto up = [&](double v) { // the shank of a solid tool
        for (const double s : {3., 4., 6., 8., 10., 12., 16., 20., 25., 32.}) if (s >= v - 1e-9) return s;
        return 32.;
    };
    const auto whole = [](double v) { return v >= 5 ? std::round(v) : std::round(v * 10) / 10; };
    const bool inserts = mill.form == MillForm::Shoulder || mill.form == MillForm::Face || mill.form == MillForm::HighFeed;
    mill.neck = mill.neckLength = 0;
    mill.centre = !inserts;
    mill.ramp = inserts ? 2 : 3;
    mill.shank = up(d);
    mill.teeth = d < 16 ? 4 : d < 25 ? 5 : 6;
    mill.cut = whole(2.2 * d);
    edgeLength = whole(3.2 * d);
    switch (mill.form) {
    case MillForm::End: case MillForm::Bull: case MillForm::Own: break;
    case MillForm::Ball: mill.teeth = 2; break;
    case MillForm::Shoulder: case MillForm::Face: case MillForm::HighFeed:
        mill.cut = mill.form == MillForm::Shoulder ? (d < 20 ? 8 : 10) : mill.form == MillForm::Face ? 5 : std::max(0.5, mill.corner);
        mill.shank = d <= 32 ? up(d) : d <= 63 ? 0.8 * d : 0.6 * d;
        mill.teeth = std::max(2, static_cast<int>(std::round(d / (mill.form == MillForm::Face ? 12 : 10))));
        edgeLength = d <= 32 ? whole(2 * d) : 50;
        break;
    case MillForm::Chamfer: mill.teeth = d < 6 ? 2 : 4; mill.cut = whole((d - mill.tip) / 2 / std::tan(radians(mill.angle / 2)) + 0.05); mill.centre = mill.tip < 0.3; break;
    case MillForm::Lollipop: mill.neck = whole(0.6 * d); mill.neckLength = whole(2 * d); mill.centre = true; break;
    case MillForm::ThreadSingle: case MillForm::ThreadMulti:
        mill.teeth = d < 5 ? 3 : d < 12 ? 4 : 5;
        mill.centre = false;
        if (mill.form == MillForm::ThreadSingle) { mill.neck = whole(std::max(0.2 * d, (d - 2 * toothHeight) * 0.95)); mill.neckLength = whole(2.2 * d); }
        break;
    case MillForm::Slot: mill.cut = whole(std::max(0.5, 0.2 * d)); mill.neck = whole(0.5 * d); mill.neckLength = whole(d); mill.centre = false; mill.teeth = 6; break;
    case MillForm::Dovetail: mill.cut = whole(0.35 * d); mill.neck = whole(0.9 * std::max(0.2 * d, d - 2 * mill.cut / std::tan(radians(mill.angle)))); mill.neckLength = whole(0.7 * d); mill.centre = false; break;
    case MillForm::CornerRound: mill.cut = whole(mill.corner + 0.3 * d); mill.centre = false; break;
    case MillForm::Taper: mill.teeth = 2; mill.cut = whole(4 * d); edgeLength = whole(6 * d); mill.shank = up(largest()); break;
    case MillForm::Tap: mill.teeth = d < 14 ? 3 : 4; mill.cut = whole(1.5 * d); mill.shank = up(0.8 * d); edgeLength = whole(4 * d); break;
    case MillForm::Reamer: mill.teeth = 6; mill.cut = whole(3 * d); edgeLength = whole(5 * d); mill.centre = false; break;
    case MillForm::BoringHead: mill.teeth = 1; mill.cut = 2; mill.neck = whole(0.8 * d); mill.neckLength = whole(2.5 * d); edgeLength = whole(4 * d); mill.shank = up(d); mill.centre = false; break;
    }
    const double cutting = millProfile().back().z;
    edgeLength = std::max(edgeLength, whole(cutting + mill.neckLength + 0.5 * d));
}

double Tool::millRpm(double limit) const {
    const double d = largest();
    if (!milling() || mill.speed <= 0 || d <= 0) return 0;
    const double n = mill.speed * 1000 / (std::numbers::pi * d);
    return std::round(limit > 0 ? std::min(n, limit) : n);
}
double Tool::millFeed(double limit) const {
    // A tap follows its pitch, whatever is typed.
    if (mill.form == MillForm::Tap) return millRpm(limit) * pitchMax;
    return millRpm(limit) * mill.feed * std::max(1, mill.teeth);
}

std::string millProblem(const Tool& t) {
    const Mill& m = t.mill;
    if (m.form != MillForm::Own && t.diameter <= 0) return "The diameter must be positive.";
    if (m.teeth < 1) return "The tool must have at least one tooth.";
    if (m.cut <= 0 || m.neck < 0 || m.neckLength < 0 || m.shank < 0 || m.corner < 0 || m.tip < 0) return "The measures of the milling tool cannot be negative.";
    if (m.form != MillForm::CornerRound && m.corner > t.diameter / 2 + 1e-9) return "The corner radius cannot be more than half the diameter.";
    if (m.form == MillForm::Chamfer && (m.angle < 10 || m.angle > 170 || m.tip >= t.diameter)) return "The tip angle or the tip diameter is not valid.";
    if (m.form == MillForm::Face && (m.angle < 5 || m.angle > 90)) return "The approach angle is not valid.";
    if (m.form == MillForm::Dovetail && (m.angle < 20 || m.angle >= 90 || m.cut / std::tan(radians(m.angle)) >= t.diameter / 2)) return "The angle does not fit the diameter and the height.";
    if (m.form == MillForm::Taper && (m.angle < 0 || m.angle > 60)) return "The angle of the taper is not valid.";
    if (m.form == MillForm::CornerRound && (m.corner <= 0 || t.diameter < m.tip + 2 * m.corner - 1e-6)) return "The diameter must be at least the tip diameter and twice the radius.";
    if ((t.threadMill() || m.form == MillForm::Tap) && t.pitchMax <= 0) return "The thread needs a pitch.";
    if (t.threadMill() && (t.toothHeight <= 0 || t.toothHeight >= t.diameter / 2)) return "The teeth are too high for this diameter.";
    if (m.form == MillForm::Own) {
        if (m.drawn.size() < 2) return "The profile needs at least two points.";
        double z = 0;
        for (const Point p : m.drawn) { if (p.z < z - 1e-9 || p.x < 0) return "The profile must go from the tip and back, without going forwards again."; z = p.z; }
        if (z <= 0 || t.largest() <= 0) return "The profile has no length or no width.";
    }
    const Polyline p = t.millProfile();
    if (m.neckLength > 0 && (t.threadMill() || m.form == MillForm::Slot || m.form == MillForm::Lollipop) && m.neck >= t.diameter - 2 * (t.threadMill() ? t.toothHeight : 0) + 1e-6)
        return "The neck must be thinner than the bottom of the cutting edges.";
    if (t.edgeLength < p.back().z - 1e-6) return "The cutting part is longer than the tool reaches out of the holder.";
    return "";
}

} // namespace nc
