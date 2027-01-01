#include "core/tool.hpp"
#include <algorithm>
#include <string_view>

namespace nc {

std::string millProblem(const Tool& t); // mill.cpp

Polyline circle(double r, double tolerance) {
    if (r <= 1e-6) return {{0, 0}};
    const double step = 2.0 * std::acos(std::max(0.5, 1.0 - tolerance / r));
    // A multiple of four keeps the exact quadrant points that turning relies on.
    const int n = 4 * static_cast<int>(std::ceil(2.0 * std::numbers::pi / step / 4.0));
    Polyline out;
    for (int i = 0; i < n; ++i) {
        const double a = 2.0 * std::numbers::pi * i / n;
        out.push_back({r * std::cos(a), r * std::sin(a)});
    }
    return out;
}

Point Tool::tipOffset() const {
    if (onAxis()) return {0, 0};
    if (threading()) return {0, inside() ? noseRadius : -noseRadius}; // the middle of the tooth
    if (crossing && !groove()) { const Box b = *bounds({shape()}); return {b.zMin, inside() ? b.xMax : b.xMin}; }
    const double corner = groove() && otherCorner ? width - noseRadius : -noseRadius;
    if (facing()) return {-noseRadius, corner};
    return {corner, inside() ? noseRadius : -noseRadius};
}

namespace {
// Corner angles of the standard shapes that have an inscribed circle, from the cutting corner on.
std::vector<double> corners(char letter) {
    switch (letter) {
    case 'C': return {80, 100, 80, 100};
    case 'D': return {55, 125, 55, 125};
    case 'V': return {35, 145, 35, 145};
    case 'E': return {75, 105, 75, 105};
    case 'M': return {86, 94, 86, 94};
    case 'W': return {80, 160, 80, 160, 80, 160};
    case 'T': return {60, 60, 60};
    case 'S': return {90, 90, 90, 90};
    case 'P': return {108, 108, 108, 108, 108};
    case 'H': return std::vector<double>(6, 120);
    case 'O': return std::vector<double>(8, 135);
    default: return {};
    }
}
double tangent(double angle) { return 1.0 / std::tan(radians(angle / 2.0)); }
} // namespace

double Tool::cornerLength() const {
    const InsertShape* s = insertShape(insert);
    if (!s) return edgeLength;
    if (s->letter == 'R') return inscribed;
    if (s->longSided) return inscribed * 1.7321; // 16 mm on 9.525 mm
    const auto a = corners(s->letter);
    return inscribed / 2.0 * (tangent(a[0]) + tangent(a[1]));
}

Polyline Tool::body() const {
    if (!threading() || toothHeight <= 0) return {};
    // A triangle that lies along the side of the insert, less the tooth. The nose centre is `noseRadius` above the tip.
    const double side = inside() ? -1.0 : 1.0, h = toothHeight - noseRadius;
    return convexHull({{-edgeOffset, side * h}, {edgeOffset, side * h}, {-edgeOffset, side * edgeLength}, {edgeLength * 0.866 - edgeOffset, side * edgeLength / 2.0}});
}

Region Tool::holderShape() const {
    if (holderWidth <= 0 || holderLength <= 0) return {};
    constexpr double kMount = 200.0, kInset = 1.0; // length of the mount; how far the seat lies inside the cutting edges
    const double half = holderWidth / 2.0, side = inside() ? -1.0 : 1.0;
    const bool drill = onAxis();
    // B0 points along the spindle, B90 across it. A drill is always on the centre line.
    const double b = drill ? 0.0 : radians(bAxis);
    const Point axis{std::cos(b), std::sin(b)};
    const double flip = !inside() && bAxis < 45.0 ? -1.0 : 1.0; // sideways is away from the work
    const Point across = Point{axis.x, -axis.z} * flip;
    Tool standard = *this; // the holder does not move when another corner is measured
    standard.otherCorner = standard.crossing = false;
    const Point middle = standard.tipOffset() + across * (drill ? 0.0 : holderOffset);
    const auto box = [&](double from, double to, double h) {
        return convexHull({middle + axis * from + across * h, middle + axis * from - across * h, middle + axis * to + across * h, middle + axis * to - across * h});
    };
    Region out;
    const auto clipped = [&](const Polyline& piece, const Polyline& window) {
        for (Polyline& p : intersect({piece}, {window})) if (p.size() > 2) out.push_back(convexHull(std::move(p)));
    };
    double start = drill ? edgeLength : 0.0, length = holderLength;
    if (drill) length += edgeLength;
    if (groove()) {
        // Outside, the blade is free as far as it reaches. A bar is behind the insert, and as thick as it is.
        if (inside()) out.push_back(box(0.5, length, half));
        else if (facing()) clipped(box(0.0, length, half), rectangle({edgeLength, 1e4, -1e4, 1e4})[0]);
        else clipped(box(0.0, length, half), rectangle({-1e4, 1e4, edgeLength, 1e4})[0]);
    } else if (drill) {
        out.push_back(box(start, length, half));
    } else {
        // Next to the insert the holder stays between the two edges; behind it, it has its full width.
        double first = 180.0 - leadAngle, second = first - tipAngle;
        Point corner{};
        if (threading()) {
            first = 90.0;
            second = 30.0;
            corner = {-edgeOffset, side * std::max(0.0, toothHeight - noseRadius)};
        } else if (insert == "R") {
            const double towards = side * bAxis;
            first = towards + 30.0;
            second = towards - 30.0;
        }
        const Point u{std::cos(radians(first)), side * std::sin(radians(first))}, v{std::cos(radians(second)), side * std::sin(radians(second))};
        const double open = std::sin(radians((first - second) / 2.0));
        const Point bisector = (u + v) * (1.0 / nc::length(u + v));
        const double back = threading() ? kInset : insert == "R" ? 0.0 : kInset - noseRadius;
        const Point apex = corner + bisector * (back / open);
        for (const Region& r : {Region{shape()}, Region{body()}})
            for (const Polyline& p : r) for (const Point q : p) { const Point d = q - standard.tipOffset(); start = std::max(start, d.z * axis.z + d.x * axis.x); }
        // A slanted shank narrows towards the insert, so that its corners stay above the work.
        if (const double slant = std::min(std::abs(std::remainder(bAxis, 180.0)), std::abs(std::remainder(bAxis - 90.0, 180.0))); slant > 20.0) start = std::max(start, half / std::tan(radians(slant - 5.0)));
        start = std::min(start, length);
        clipped(box(0.0, start, half), convexHull({apex, apex + u * 1000.0, apex + v * 1000.0}));
        if (length > start) out.push_back(box(start, length, half));
    }
    if (mountDiameter > 0) out.push_back(box(length, length + kMount, mountDiameter / 2.0));
    return out;
}

const CutData* Tool::dataFor(int of, int process) const {
    const CutData* best = nullptr;
    int most = -1;
    for (const CutData& d : data) {
        if (d.speed <= 0 || (d.material >= 0 && d.material != of) || (d.process >= 0 && d.process != process)) continue;
        if (const int says = 2 * (d.material >= 0) + (d.process >= 0); says > most) { best = &d; most = says; }
    }
    return best;
}
bool mixedUp(const Tool& a, const Tool& b) {
    const auto edge = [](const Tool& t) {
        const Mill m = t.milling() ? t.mill : Mill{};
        const bool pitch = t.threading() || t.threadMill() || (t.milling() && m.form == MillForm::Tap);
        return std::tuple(t.kind, t.noseRadius, t.onAxis() ? 0 : t.tipAngle, t.groove() ? t.width : 0, t.onAxis() ? t.diameter : 0, t.centre, t.kind == ToolKind::Drill && t.centre.empty() ? t.pointAngle : 0,
            m.form, m.corner, m.angle, m.tip, m.form == MillForm::Slot ? m.cut : 0, m.drawn, pitch ? t.threadForm : ThreadForm::Metric, pitch ? t.pitchMin : 0, pitch ? t.pitchMax : 0);
    };
    return a.number == b.number && a.suffix == b.suffix && edge(a) != edge(b);
}
double Tool::smallestHole() const {
    if (!inside()) return 0;
    if (minHole > 0) return minHole;
    // The tip is at the wall, and the back of the bar goes as far to the other side.
    return holderWidth > 0 ? std::max(holderWidth, holderOffset + holderWidth / 2) : 0;
}
void Tool::fitHolder() {
    struct Size { double width, f, length; }; // f: from the tip to the far side of a shank, or to the middle of a bar
    mountDiameter = 0;
    if (kind == ToolKind::Drill) {
        holderWidth = diameter <= 20.0 ? 50.0 : diameter + 30.0;
        holderOffset = 0;
        holderLength = 60;
        return;
    }
    if (milling()) { // a collet chuck, or an arbor for the larger ones
        holderWidth = mill.shank <= 12 ? 40 : mill.shank <= 20 ? 50 : mill.shank <= 32 ? 63 : 80;
        holderOffset = 0;
        holderLength = 60;
        return;
    }
    const double size = groove() ? 9.525 : inscribed;
    if (inside()) {
        const Size s = size < 7.0 ? Size{16, 11, 64} : size < 12.0 ? Size{25, 17, 100} : size < 15.0 ? Size{32, 22, 128} : Size{40, 27, 160};
        holderWidth = s.width;
        holderOffset = s.f;
        holderLength = s.length;
        return;
    }
    const Size s = size < 9.0 ? Size{20, 25, 125} : size < 15.0 ? Size{25, 32, 150} : Size{32, 40, 170};
    holderWidth = s.width;
    holderLength = s.length;
    const bool neutral = bAxis >= 45.0 && !threading() && !groove() && (insert == "R" || (!style.empty() && std::string_view("DEMNV").contains(style[0])));
    if (std::abs(bAxis - 45.0) <= 20.0 || neutral) holderOffset = 0;
    else if (groove()) holderOffset = s.width / 2.0 + ((bAxis < 45.0) != facing() ? edgeLength : 0.0); // a shank across the blade
    else holderOffset = s.f - s.width / 2.0;
}

Polyline Tool::centreProfile() const {
    if (centre.empty()) return {};
    const double r = diameter / 2, body = std::max(r, bodyDiameter / 2), tip = r / std::tan(radians(60));
    Polyline p{{0, 0}, {tip, r}};
    if (centre == "R") {
        // Tangent to the pilot, and out at the body.
        const double rise = std::min(body - r, flareRadius), run = std::sqrt(std::max(0.0, flareRadius * flareRadius - (flareRadius - rise) * (flareRadius - rise)));
        const double start = std::max(tip, pilotLength - run);
        constexpr int n = 16;
        for (int i = 0; i <= n; ++i) { const double z = run * i / n; p.push_back({start + z, r + flareRadius - std::sqrt(std::max(0.0, flareRadius * flareRadius - z * z))}); }
        if (rise < body - r - 1e-6) p.push_back({start + run + 1e-3, body});
    } else {
        const double end = centre == "B" ? std::clamp(chamferDiameter / 2, r, body) : body, start = std::max(tip, pilotLength);
        p.push_back({start, r});
        p.push_back({start + (end - r) / std::tan(radians(30)), end});
        if (end < body) p.push_back({p.back().z + (body - end) / std::tan(radians(60)), body});
    }
    return p;
}
double Tool::centreDepth(double mouth) const {
    const Polyline p = centreProfile();
    for (std::size_t i = 1; i < p.size(); ++i) if (p[i].x > p[i - 1].x && mouth / 2 <= p[i].x + 1e-9) return lerp(p[i - 1], p[i], std::clamp((mouth / 2 - p[i - 1].x) / (p[i].x - p[i - 1].x), 0.0, 1.0)).z;
    return p.empty() ? 0 : p.back().z;
}
double Tool::centreMouth(double depth) const {
    const Polyline p = centreProfile();
    for (std::size_t i = 1; i < p.size(); ++i) if (depth <= p[i].z) return 2 * lerp(p[i - 1], p[i], std::clamp((depth - p[i - 1].z) / std::max(1e-9, p[i].z - p[i - 1].z), 0.0, 1.0)).x;
    return p.empty() ? 0 : 2 * p.back().x;
}
Region Tool::pieces() const {
    if (milling()) {
        Region out;
        for (const Polyline& half : {millProfile(), millShank()})
            for (std::size_t i = 1; i < half.size(); ++i) { const Point a = half[i - 1], b = half[i]; if (b.z - a.z > 1e-9) out.push_back(convexHull({a, b, {b.z, -b.x}, {a.z, -a.x}})); }
        return out;
    }
    if (centre.empty() || kind != ToolKind::Drill) return {shape()};
    Region out;
    Polyline p = centreProfile();
    p.push_back({p.back().z + 1000, p.back().x});
    for (std::size_t i = 1; i < p.size(); ++i) if (p[i].z - p[i - 1].z > 1e-9) out.push_back(convexHull({p[i - 1], p[i], {p[i].z, -p[i].x}, {p[i - 1].z, -p[i - 1].x}}));
    return out;
}

Region Tool::outline() const {
    if (milling()) {
        Region out;
        for (Polyline half : {millProfile(), millShank()}) {
            if (half.size() < 2) continue;
            const std::size_t n = half.size();
            for (std::size_t i = n; i-- > 0;) half.push_back({half[i].z, -half[i].x});
            out.push_back(std::move(half));
        }
        return out;
    }
    Region out = pieces();
    if (!centre.empty() && kind == ToolKind::Drill) { for (Point& q : out.back()) q.z = std::min(q.z, std::max(edgeLength, centreProfile().back().z + 0.1)); return out; }
    if (kind == ToolKind::Drill) for (Point& p : out[0]) p.z = std::min(p.z, edgeLength + 40);
    if (Polyline b = body(); !b.empty()) out.push_back(std::move(b));
    return out;
}

Polyline Tool::shape(double extra) const {
    const double side = inside() ? -1.0 : 1.0; // the body points away from the material
    if (milling()) { Polyline all; for (const Polyline& p : pieces()) all.insert(all.end(), p.begin(), p.end()); return convexHull(std::move(all)); }
    if (kind == ToolKind::Drill) {
        if (!centre.empty()) { Polyline all; for (const Polyline& p : pieces()) all.insert(all.end(), p.begin(), p.end()); return convexHull(std::move(all)); }
        const double r = diameter / 2.0;
        const double tip = r / std::tan(radians(pointAngle / 2.0));
        return convexHull({{0, 0}, {tip, r}, {tip, -r}, {tip + 1000.0, r}, {tip + 1000.0, -r}});
    }
    Polyline pts = circle(noseRadius + extra);
    const Polyline nose = pts;
    const auto addNose = [&](Point at) { for (Point p : nose) pts.push_back(p + at); };
    if (groove()) {
        const double span = width - 2.0 * noseRadius;
        const Point across = facing() ? Point{0, span} : Point{span, 0}, back = facing() ? Point{edgeLength, 0} : Point{0, side * edgeLength};
        addNose(across);
        addNose(back);
        addNose(across + back);
    } else if (threading()) {
        const ThreadShape& f = threadShape(threadForm);
        const double height = std::max(0.1, toothHeight > 0 ? toothHeight - noseRadius : edgeLength);
        addNose({-tipFlat / 2.0, 0});
        addNose({tipFlat / 2.0, 0});
        addNose({-tipFlat / 2.0 - height * std::tan(radians(f.lead)), side * height});
        addNose({tipFlat / 2.0 + height * std::tan(radians(f.trail)), side * height});
    } else if (insert == "R") {
        return convexHull(std::move(pts));
    } else if (const InsertShape* s = insertShape(insert)) {
        // The path of the nose centres: the same shape, one nose radius smaller all round.
        const double half = std::max(0.01, inscribed / 2.0 - noseRadius);
        std::vector<double> angles = corners(s->letter), lengths;
        // The other corner of a rhombic insert, as in a 75 degree holder for C inserts.
        if (angles.size() == 4 && std::abs(tipAngle - angles[1]) < 0.5) std::swap(angles[0], angles[1]), std::swap(angles[2], angles[3]);
        if (s->longSided) {
            angles = {tipAngle, 180.0 - tipAngle, tipAngle, 180.0 - tipAngle};
            const double across = 2.0 * half / std::sin(radians(tipAngle));
            const double along = std::max(0.01, cornerLength() - noseRadius * (tangent(angles[0]) + tangent(angles[1])));
            lengths = {along, across, along, across};
        } else {
            for (std::size_t i = 0; i < angles.size(); ++i) lengths.push_back(half * (tangent(angles[i]) + tangent(angles[(i + 1) % angles.size()])));
        }
        double heading = 180.0 - leadAngle;
        Point at{};
        for (std::size_t i = 0; i + 1 < angles.size(); ++i) {
            at = at + Point{lengths[i] * std::cos(radians(heading)), side * lengths[i] * std::sin(radians(heading))};
            addNose(at);
            heading -= 180.0 - angles[i + 1];
        }
    } else {
        for (const double deg : {180.0 - leadAngle, 180.0 - leadAngle - tipAngle}) {
            const double a = radians(deg);
            addNose({edgeLength * std::cos(a), side * edgeLength * std::sin(a)});
        }
    }
    return convexHull(std::move(pts));
}

std::string Tool::problem() const {
    if (number < 1 || number > 999) return "Tool number must be between 1 and 999.";
    if (holderWidth < 0 || holderLength < 0 || mountDiameter < 0) return "The holder measures cannot be negative.";
    if (milling()) return millProblem(*this);
    if (kind == ToolKind::Drill && !centre.empty()) return diameter > 0 && bodyDiameter > diameter && pilotLength > 0 && (centre != "R" || flareRadius > 0) && (centre != "B" || (chamferDiameter > diameter && chamferDiameter <= bodyDiameter)) ? "" : "The measures of the centre drill are not valid.";
    if (kind == ToolKind::Drill) return diameter > 0 && pointAngle > 10 && pointAngle <= 179 ? "" : "The drill diameter or point angle is not valid.";
    if (noseRadius < 0) return "The nose radius cannot be negative.";
    if (groove() && width < 2.0 * noseRadius - 1e-9) return "The nose radius cannot be more than half the groove width.";
    if (facing() && (faceMin < 0 || faceMax < 0 || (faceMax > 0 && faceMax < faceMin))) return "The diameter range of the first cut is not valid.";
    if (threading()) return edgeLength > 0 ? "" : "The cutting edge length must be positive.";
    if (insert == "R") return inscribed > 0 ? "" : "The insert size must be positive.";
    if (insertShape(insert) && inscribed <= 2.0 * noseRadius) return "The nose radius is too large for this insert.";
    // With a holder for end cutting the front edge may lean below the axis; it is then only for facing.
    if (!groove() && (leadAngle + tipAngle > 215.0 || leadAngle <= 0 || leadAngle >= 180 || tipAngle <= 0)) return "The insert does not fit this lead angle.";
    if (edgeLength <= 0) return "The cutting edge length must be positive.";
    return "";
}

} // namespace nc
