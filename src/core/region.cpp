#include "core/region.hpp"
#include <algorithm>
#include <clipper2/clipper.h>

namespace nc {
namespace {
constexpr double kScale = 1e6;

Clipper2Lib::Path64 toClipper(const Polyline& p) {
    Clipper2Lib::Path64 out;
    out.reserve(p.size());
    for (Point q : p) out.emplace_back(std::llround(q.z * kScale), std::llround(q.x * kScale));
    return out;
}
Clipper2Lib::Paths64 toClipper(const Region& r) {
    Clipper2Lib::Paths64 out;
    out.reserve(r.size());
    for (const Polyline& p : r) out.push_back(toClipper(p));
    return out;
}
Region fromClipper(const Clipper2Lib::Paths64& r) {
    Region out;
    out.reserve(r.size());
    for (const auto& p : r) {
        Polyline q;
        q.reserve(p.size());
        for (const auto& v : p) q.push_back({static_cast<double>(v.x) / kScale, static_cast<double>(v.y) / kScale});
        out.push_back(std::move(q));
    }
    return out;
}
constexpr auto kFill = Clipper2Lib::FillRule::NonZero;
double cross(Point o, Point a, Point b) { return (a.z - o.z) * (b.x - o.x) - (a.x - o.x) * (b.z - o.z); }
} // namespace

Region normalized(const Region& r) {
    // Orientation of user input is unknown, so make every loop positive first.
    auto paths = toClipper(r);
    return fromClipper(Clipper2Lib::Union(paths, Clipper2Lib::FillRule::EvenOdd));
}
Region unite(const Region& a, const Region& b) { return fromClipper(Clipper2Lib::Union(toClipper(a), toClipper(b), kFill)); }
Region subtract(const Region& a, const Region& b) { return fromClipper(Clipper2Lib::Difference(toClipper(a), toClipper(b), kFill)); }
Region intersect(const Region& a, const Region& b) { return fromClipper(Clipper2Lib::Intersect(toClipper(a), toClipper(b), kFill)); }
Region inflate(const Region& r, double d) {
    return fromClipper(Clipper2Lib::InflatePaths(toClipper(r), d * kScale, Clipper2Lib::JoinType::Miter, Clipper2Lib::EndType::Polygon));
}
Region rectangle(const Box& b) {
    return {{{b.zMin, b.xMin}, {b.zMax, b.xMin}, {b.zMax, b.xMax}, {b.zMin, b.xMax}}};
}

std::optional<Box> bounds(const Region& r) {
    std::optional<Box> out;
    for (const auto& path : r)
        for (Point p : path) {
            if (!out) out = Box{p.z, p.z, p.x, p.x};
            out->zMin = std::min(out->zMin, p.z);
            out->zMax = std::max(out->zMax, p.z);
            out->xMin = std::min(out->xMin, p.x);
            out->xMax = std::max(out->xMax, p.x);
        }
    return out;
}

double area(const Region& r) { return Clipper2Lib::Area(toClipper(r)) / (kScale * kScale); }

bool strictlyInside(const Region& r, Point p) {
    const Clipper2Lib::Point64 q(std::llround(p.z * kScale), std::llround(p.x * kScale));
    int winding = 0;
    for (const auto& path : r) {
        const auto cp = toClipper(path);
        const auto res = Clipper2Lib::PointInPolygon(q, cp);
        if (res == Clipper2Lib::PointInPolygonResult::IsOn) return false;
        if (res == Clipper2Lib::PointInPolygonResult::IsInside) winding += Clipper2Lib::Area(cp) > 0 ? 1 : -1;
    }
    return winding != 0;
}

Polyline convexHull(Polyline pts) {
    std::ranges::sort(pts, [](Point a, Point b) { return a.z < b.z || (a.z == b.z && a.x < b.x); });
    if (pts.size() < 3) return pts;
    Polyline h;
    const auto add = [&h](Point p, std::size_t floor) {
        while (h.size() >= floor + 2 && cross(h[h.size() - 2], h.back(), p) <= 0) h.pop_back();
        h.push_back(p);
    };
    for (Point p : pts) add(p, 0);
    const std::size_t lower = h.size() - 1;
    for (std::size_t i = pts.size() - 1; i-- > 0;) add(pts[i], lower);
    h.pop_back();
    return h;
}

namespace {
void appendHulls(const Polyline& path, bool closed, const Polyline& shape, Region& out) {
    const std::size_t n = path.size();
    if (n == 0) return;
    const std::size_t edges = closed ? n : std::max<std::size_t>(1, n - 1);
    for (std::size_t i = 0; i < edges; ++i) {
        const Point a = path[i];
        const Point b = path[(i + 1) % n];
        Polyline pts;
        pts.reserve(shape.size() * 2);
        for (Point s : shape) { pts.push_back(a + s); pts.push_back(b + s); }
        out.push_back(convexHull(std::move(pts)));
    }
}
} // namespace

Region sweep(const Region& r, const Polyline& shape) {
    Region hulls;
    for (const auto& path : r) appendHulls(path, true, shape, hulls);
    return unite(r, hulls);
}
Region sweepAlong(const Polyline& path, const Polyline& shape) {
    Region hulls;
    appendHulls(path, false, shape, hulls);
    return unite(hulls, {});
}

std::vector<std::pair<double, double>> scan(const Region& r, double x) {
    std::vector<double> hits;
    for (const auto& path : r)
        for (std::size_t i = 0; i < path.size(); ++i) {
            const Point a = path[i];
            const Point b = path[(i + 1) % path.size()];
            if ((a.x <= x) != (b.x <= x)) hits.push_back(a.z + (x - a.x) / (b.x - a.x) * (b.z - a.z));
        }
    std::ranges::sort(hits);
    std::vector<std::pair<double, double>> out;
    for (std::size_t i = 0; i + 1 < hits.size(); i += 2) out.emplace_back(hits[i], hits[i + 1]);
    return out;
}

} // namespace nc
