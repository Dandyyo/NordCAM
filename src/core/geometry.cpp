#include "core/geometry.hpp"
#include <algorithm>

namespace nc {

bool isClosed(const Profile& p, double tol) { return p.size() > 1 && distance(p.front().a, p.back().b) < tol; }

std::vector<Profile> chain(std::vector<Segment> parts, double tol) {
    std::vector<Profile> out;
    while (!parts.empty()) {
        Profile p{parts.front()};
        parts.erase(parts.begin());
        for (bool grew = true; grew && !isClosed(p, tol);) {
            grew = false;
            for (auto it = parts.begin(); it != parts.end(); ++it) {
                const Segment s = *it;
                if (distance(p.back().b, s.a) < tol) p.push_back(s);
                else if (distance(p.back().b, s.b) < tol) p.push_back(s.reversed());
                else if (distance(p.front().a, s.b) < tol) p.insert(p.begin(), s);
                else if (distance(p.front().a, s.a) < tol) p.insert(p.begin(), s.reversed());
                else continue;
                parts.erase(it);
                grew = true;
                break;
            }
        }
        out.push_back(std::move(p));
    }
    return out;
}

namespace {
std::optional<Point> meeting(const Segment& a, const Segment& b) {
    if (a.center || b.center) return {};
    const Point u = a.b - a.a, v = b.b - b.a, w = b.a - a.a;
    const double d = u.z * v.x - u.x * v.z;
    if (std::abs(d) < 1e-9 * (1.0 + length(u) * length(v))) return {};
    return a.a + u * ((w.z * v.x - w.x * v.z) / d);
}
void moveNearest(Segment& s, Point corner) { (distance(s.a, corner) < distance(s.b, corner) ? s.a : s.b) = corner; }
struct Corner { Point at, u, v; double la, lb; };
std::optional<Corner> corner(const Segment& a, const Segment& b) {
    const auto c = meeting(a, b);
    if (!c) return {};
    const Point pa = distance(a.a, *c) > distance(a.b, *c) ? a.a : a.b;
    const Point pb = distance(b.a, *c) > distance(b.b, *c) ? b.a : b.b;
    const double la = distance(pa, *c), lb = distance(pb, *c);
    if (la < 1e-6 || lb < 1e-6) return {};
    return Corner{*c, (pa - *c) * (1 / la), (pb - *c) * (1 / lb), la, lb};
}
} // namespace

bool joinCorner(Segment& a, Segment& b) {
    const auto c = meeting(a, b);
    if (!c) return false;
    moveNearest(a, *c);
    moveNearest(b, *c);
    return true;
}
bool filletCorner(Segment& a, Segment& b, double r, Segment& arc) {
    const auto c = corner(a, b);
    if (!c || r <= 0) return false;
    const double half = std::acos(std::clamp(c->u.z * c->v.z + c->u.x * c->v.x, -1.0, 1.0)) / 2;
    const double t = r / std::tan(half);
    if (t >= c->la || t >= c->lb) return false;
    const Point bis = c->u + c->v;
    const Point centre = c->at + bis * (r / std::sin(half) / length(bis));
    const Point p = c->at + c->u * t, q = c->at + c->v * t;
    moveNearest(a, c->at); moveNearest(b, c->at);
    moveNearest(a, p); moveNearest(b, q);
    const Point e = p - centre, f = q - centre;
    arc = {p, q, centre, e.z * f.x - e.x * f.z > 0};
    return true;
}
bool chamferCorner(Segment& a, Segment& b, double size, Segment& edge) {
    const auto c = corner(a, b);
    if (!c || size <= 0 || size >= c->la || size >= c->lb) return false;
    const Point p = c->at + c->u * size, q = c->at + c->v * size;
    moveNearest(a, c->at); moveNearest(b, c->at);
    moveNearest(a, p); moveNearest(b, q);
    edge = {p, q, {}, false};
    return true;
}

Profile leadPath(const Lead& lead, Point at, Point along, bool fromRight, bool exit) {
    const Point d = along * (1 / std::max(1e-12, length(along))), n = (fromRight ? Point{d.x, -d.z} : Point{-d.x, d.z});
    const double turn = radians(lead.angle), r = std::max(0.0, lead.radius), way = exit ? 1.0 : -1.0;
    // Worked out from the cut and outwards.
    Point corner = at;
    Profile out;
    if (r > 1e-6 && turn > 1e-6) {
        const Point c = at + n * r;
        corner = c - n * (r * std::cos(turn)) + d * (way * r * std::sin(turn));
        const bool ccw = !fromRight;
        out.push_back(exit ? Segment{at, corner, c, ccw} : Segment{corner, at, c, ccw});
    }
    if (lead.length > 1e-6) {
        const Point far = corner + (d * (way * std::cos(turn)) + n * std::sin(turn)) * lead.length;
        if (exit) out.push_back({corner, far, {}, false}); else out.insert(out.begin(), {far, corner, {}, false});
    }
    return out;
}

} // namespace nc
