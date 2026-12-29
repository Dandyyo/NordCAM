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
    if (kind == ToolKind::Drill || kind == ToolKind::Thread || kind == ToolKind::ThreadInside) return {0, 0};
    return {-noseRadius, inside() ? noseRadius : -noseRadius};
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
    if (groove() && width <= 2.0 * noseRadius) return "The groove width must be larger than two nose radii.";
    if (!groove() && (leadAngle + tipAngle >= 180.0 || leadAngle <= 0 || tipAngle <= 0)) return "Lead angle plus tip angle must be below 180 degrees.";
    if (edgeLength <= 0) return "The cutting edge length must be positive.";
    return "";
}

} // namespace nc
