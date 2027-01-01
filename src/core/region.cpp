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
// Clipper takes which way the rings go from the one that reaches the furthest in Y. A hole that touches the outline there
// turns the whole offset round, and the area is gone. A square of our own beyond it all keeps that from happening.
Region offset(const Region& r, double d, Clipper2Lib::JoinType join, double miter, double tolerance) {
    auto paths = toClipper(r);
    const Clipper2Lib::Path64* last = nullptr;
    Clipper2Lib::Point64 most;
    for (const auto& p : paths) for (const auto& q : p) if (!last || q.y > most.y || (q.y == most.y && q.x < most.x)) { most = q; last = &p; }
    const auto by = static_cast<std::int64_t>(std::ceil((2 * std::abs(d) + 1) * kScale));
    const std::int64_t limit = most.y + 2 * by;
    const bool turned = last && Clipper2Lib::Area(*last) <= 0 && Clipper2Lib::Area(paths) > 0;
    if (turned) paths.push_back({{most.x, limit + by}, {most.x + 2 * by, limit + by}, {most.x + 2 * by, limit + 3 * by}, {most.x, limit + 3 * by}});
    auto out = Clipper2Lib::InflatePaths(paths, d * kScale, join, Clipper2Lib::EndType::Polygon, miter, tolerance * kScale);
    if (turned) std::erase_if(out, [&](const auto& p) { return !p.empty() && p.front().y > limit; });
    return fromClipper(out);
}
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
    return offset(r, d, Clipper2Lib::JoinType::Miter, 2, 0);
}
Region grown(const Region& r, double d) {
    if (std::abs(d) < 1e-9) return r;
    return offset(r, d, Clipper2Lib::JoinType::Round, 2, 0.002);
}
Region simplified(const Region& r, double tolerance) { return fromClipper(Clipper2Lib::SimplifyPaths(toClipper(r), tolerance * kScale)); }
Region strip(const std::vector<Polyline>& lines, double radius) {
    return fromClipper(Clipper2Lib::InflatePaths(toClipper(lines), radius * kScale, Clipper2Lib::JoinType::Round, Clipper2Lib::EndType::Round, 2.0, 0.002 * kScale));
}
std::vector<Polyline> clipped(const std::vector<Polyline>& lines, const Region& r, bool inside) {
    Clipper2Lib::Clipper64 c;
    c.AddOpenSubject(toClipper(lines));
    c.AddClip(toClipper(r));
    Clipper2Lib::Paths64 closed, open;
    c.Execute(inside ? Clipper2Lib::ClipType::Intersection : Clipper2Lib::ClipType::Difference, kFill, closed, open);
    // It may turn a line round, and the direction means something here.
    std::vector<Polyline> out = fromClipper(open);
    for (Polyline& p : out) {
        if (p.size() < 2) continue;
        const Point m = lerp(p[0], p[1], 0.5), way = p[1] - p[0];
        double best = 1e18, along = 1;
        for (const Polyline& l : lines) for (std::size_t i = 1; i < l.size(); ++i) {
            const Point d = l[i] - l[i - 1];
            const double n = d.z * d.z + d.x * d.x;
            if (n < 1e-18) continue;
            const double t = std::clamp(((m.z - l[i - 1].z) * d.z + (m.x - l[i - 1].x) * d.x) / n, 0.0, 1.0), off = distance(m, lerp(l[i - 1], l[i], t));
            if (off < best) { best = off; along = d.z * way.z + d.x * way.x; }
        }
        if (along < 0) std::ranges::reverse(p);
    }
    std::erase_if(out, [](const Polyline& p) { return p.size() < 2; });
    return out;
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
std::optional<double> holeInFront(const Region& stock, double z) {
    constexpr double kFar = 1e5, kStep = 0.5;
    const auto wide = [&](double from) { const auto b = bounds(intersect(stock, rectangle({from, kFar, -kFar, kFar}))); return b ? std::min(std::abs(b->xMin), std::abs(b->xMax)) : kFar; };
    double x = wide(z);
    for (double next = wide(z += kStep); next < kFar && next > x + 1e-3; next = wide(z += kStep)) x = next;
    return x < kFar ? std::optional(x) : std::nullopt;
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
