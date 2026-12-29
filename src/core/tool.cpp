#include "core/tool.hpp"

namespace nc {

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
    if (kind == ToolKind::Drill) return {0, 0};
    if (threading()) return {0, inside() ? noseRadius : -noseRadius}; // the middle of the tooth
    return {-noseRadius, inside() ? noseRadius : -noseRadius};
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

Region Tool::outline() const {
    Region out{shape()};
    if (kind == ToolKind::Drill) for (Point& p : out[0]) p.z = std::min(p.z, edgeLength + 40);
    if (Polyline b = body(); !b.empty()) out.push_back(std::move(b));
    return out;
}

Polyline Tool::shape(double extra) const {
    const double side = inside() ? -1.0 : 1.0; // the body points away from the material
    if (kind == ToolKind::Drill) {
        const double r = diameter / 2.0;
        const double tip = r / std::tan(radians(pointAngle / 2.0));
        return convexHull({{0, 0}, {tip, r}, {tip, -r}, {tip + 1000.0, r}, {tip + 1000.0, -r}});
    }
    Polyline pts = circle(noseRadius + extra);
    const Polyline nose = pts;
    const auto addNose = [&](Point at) { for (Point p : nose) pts.push_back(p + at); };
    if (groove()) {
        const double span = width - 2.0 * noseRadius;
        addNose({span, 0});
        addNose({0, side * edgeLength});
        addNose({span, side * edgeLength});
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
    if (kind == ToolKind::Drill) return diameter > 0 && pointAngle > 10 && pointAngle <= 179 ? "" : "The drill diameter or point angle is not valid.";
    if (noseRadius < 0) return "The nose radius cannot be negative.";
    if (groove() && width < 2.0 * noseRadius - 1e-9) return "The nose radius cannot be more than half the groove width.";
    if (threading()) return edgeLength > 0 ? "" : "The cutting edge length must be positive.";
    if (insert == "R") return inscribed > 0 ? "" : "The insert size must be positive.";
    if (insertShape(insert) && inscribed <= 2.0 * noseRadius) return "The nose radius is too large for this insert.";
    // With a holder for end cutting the front edge may lean below the axis; it is then only for facing.
    if (!groove() && (leadAngle + tipAngle > 215.0 || leadAngle <= 0 || leadAngle >= 180 || tipAngle <= 0)) return "The insert does not fit this lead angle.";
    if (edgeLength <= 0) return "The cutting edge length must be positive.";
    return "";
}

} // namespace nc
