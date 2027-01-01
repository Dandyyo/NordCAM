#include "core/offset.hpp"
#include <algorithm>

namespace nc {
namespace {
constexpr double kTurn = 2 * std::numbers::pi;
double turnOf(Point a, Point b) { return a.z * b.x - a.x * b.z; }
Point leftOf(Point d) { return {-d.x, d.z}; }
Point on(const Segment& s, Point q) { // the nearest point of it
    if (!s.center) {
        const Point d = s.b - s.a;
        const double l = d.z * d.z + d.x * d.x;
        return l < 1e-18 ? s.a : lerp(s.a, s.b, std::clamp(((q.z - s.a.z) * d.z + (q.x - s.a.x) * d.x) / l, 0.0, 1.0));
    }
    const Point v = q - *s.center;
    const double r = s.radius(), l = length(v);
    if (l < 1e-12) return s.a;
    const Point c = *s.center + v * (r / l);
    double w = std::atan2(v.x, v.z) - std::atan2(s.a.x - s.center->x, s.a.z - s.center->z);
    const double all = sweepAngle(s);
    if (all > 0) while (w < 0) w += kTurn; else while (w > 0) w -= kTurn;
    if (std::abs(w) <= std::abs(all)) return c;
    return distance(q, s.a) < distance(q, s.b) ? s.a : s.b;
}
double part(const Segment& s, Point q) { // how far along a point on it is, 0 to 1
    if (!s.center) { const double l = distance(s.a, s.b); return l < 1e-12 ? 0 : std::clamp(distance(s.a, q) / l, 0.0, 1.0); }
    const double all = sweepAngle(s);
    double w = std::atan2(q.x - s.center->x, q.z - s.center->z) - std::atan2(s.a.x - s.center->x, s.a.z - s.center->z);
    const double slack = 1e-7;
    if (all > 0) { while (w < -slack) w += kTurn; while (w >= kTurn - slack) w -= kTurn; } else { while (w > slack) w -= kTurn; while (w <= -kTurn + slack) w += kTurn; }
    return std::clamp(w / all, 0.0, 1.0);
}
Segment piece(const Segment& s, double from, double to) { return {pointAt(s, from), pointAt(s, to), s.center, s.ccw}; }
struct Reach4 { double z0, z1, x0, x1; };
Reach4 reach(const Segment& s) {
    Reach4 r{std::min(s.a.z, s.b.z), std::max(s.a.z, s.b.z), std::min(s.a.x, s.b.x), std::max(s.a.x, s.b.x)};
    if (s.center) { const double q = s.radius(); r = {s.center->z - q, s.center->z + q, s.center->x - q, s.center->x + q}; }
    return r;
}
bool apart(const Reach4& a, const Reach4& b) { return a.z0 > b.z1 + 1e-6 || b.z0 > a.z1 + 1e-6 || a.x0 > b.x1 + 1e-6 || b.x0 > a.x1 + 1e-6; }
} // namespace

double sweepAngle(const Segment& s) {
    if (!s.center) return 0;
    double w = std::atan2(s.b.x - s.center->x, s.b.z - s.center->z) - std::atan2(s.a.x - s.center->x, s.a.z - s.center->z);
    if (s.ccw) while (w <= 1e-9) w += kTurn; else while (w >= -1e-9) w -= kTurn;
    return w;
}
double lengthOf(const Segment& s) { return s.center ? std::abs(sweepAngle(s)) * s.radius() : distance(s.a, s.b); }
double lengthOf(const Profile& p) { double l = 0; for (const Segment& s : p) l += lengthOf(s); return l; }
Point pointAt(const Segment& s, double t) {
    if (t <= 0) return s.a;
    if (t >= 1) return s.b;
    if (!s.center) return lerp(s.a, s.b, t);
    const double w = std::atan2(s.a.x - s.center->x, s.a.z - s.center->z) + sweepAngle(s) * t, r = s.radius();
    return {s.center->z + r * std::cos(w), s.center->x + r * std::sin(w)};
}
Point directionAt(const Segment& s, double t) {
    Point d = s.b - s.a;
    if (s.center) { d = leftOf(pointAt(s, t) - *s.center); if (!s.ccw) d = d * -1.0; }
    const double l = length(d);
    return l < 1e-12 ? Point{1, 0} : d * (1 / l);
}
Profile reversed(const Profile& p) { Profile out; for (auto i = p.rbegin(); i != p.rend(); ++i) out.push_back(i->reversed()); return out; }
double distanceTo(const Profile& p, Point q) { double d = 1e300; for (const Segment& s : p) d = std::min(d, distance(on(s, q), q)); return d; }
double signedArea(const Profile& p) {
    double a = 0;
    const Polyline l = toPolyline(p, 0.01);
    for (std::size_t i = 1; i < l.size(); ++i) a += turnOf(l[i - 1], l[i]) / 2;
    return a;
}
double placeOf(const Profile& p, Point q) {
    double best = 1e300, at = 0, done = 0;
    for (const Segment& s : p) {
        const Point c = on(s, q);
        if (const double d = distance(c, q); d < best - 1e-9) { best = d; at = done + part(s, c) * lengthOf(s); }
        done += lengthOf(s);
    }
    return at;
}
Profile stretch(const Profile& p, double from, double to) {
    Profile out;
    const double all = lengthOf(p);
    if (all < 1e-9) return out;
    double done = std::floor(from / all + 1e-12) * all;
    for (int guard = 0; done < to - 1e-9 && guard < 1000; ++guard) for (const Segment& s : p) {
        const double l = lengthOf(s), lo = std::max(from, done), hi = std::min(to, done + l);
        if (l > 1e-12 && hi - lo > 1e-7) out.push_back(piece(s, (lo - done) / l, (hi - done) / l));
        done += l;
    }
    return out;
}
Profile startingAt(const Profile& p, Point q) { const double at = placeOf(p, q), all = lengthOf(p); return at < 1e-6 || at > all - 1e-6 ? p : stretch(p, at, at + all); }

std::vector<Point> meetings(const Segment& a, const Segment& b) {
    std::vector<Point> all, out;
    if (!a.center && !b.center) {
        const Point da = a.b - a.a, db = b.b - b.a, o = b.a - a.a;
        const double k = turnOf(da, db);
        if (std::abs(k) > 1e-12 * std::max(1e-9, length(da) * length(db))) all.push_back(a.a + da * (turnOf(o, db) / k));
    } else if (a.center && b.center) {
        const Point d = *b.center - *a.center;
        const double l = length(d), ra = a.radius(), rb = b.radius();
        if (l > 1e-9 && l <= ra + rb + 1e-7 && l >= std::abs(ra - rb) - 1e-7) {
            const double u = (l * l + ra * ra - rb * rb) / (2 * l), h = std::sqrt(std::max(0.0, ra * ra - u * u));
            const Point m = *a.center + d * (u / l), n = leftOf(d) * (h / l);
            all = {m + n, m - n};
        }
    } else {
        const Segment &line = a.center ? b : a, &arc = a.center ? a : b;
        const Point d = line.b - line.a;
        const double l = length(d), r = arc.radius();
        if (l > 1e-12) {
            const Point u = d * (1 / l), f = *arc.center - line.a;
            const double t = f.z * u.z + f.x * u.x, h = std::abs(turnOf(u, f));
            if (h <= r + 1e-7) { const double k = std::sqrt(std::max(0.0, r * r - h * h)); all = {line.a + u * (t - k), line.a + u * (t + k)}; }
        }
    }
    for (const Point p : all) if (distance(on(a, p), p) < 1e-6 && distance(on(b, p), p) < 1e-6 && (out.empty() || distance(out.back(), p) > 1e-9)) out.push_back(p);
    return out;
}

std::vector<Profile> offsetProfile(const Profile& given, double left, bool round) {
    Profile p;
    for (const Segment& s : given) if (lengthOf(s) > 1e-7) p.push_back(s);
    if (p.empty()) return {};
    if (std::abs(left) < 1e-9) return {p};
    const bool closed = isClosed(p, 1e-3) || (p.size() == 1 && p[0].center && distance(p[0].a, p[0].b) < 1e-6);
    const double r = std::abs(left);
    // Every piece on its own, and what fills the corners that open.
    std::vector<Segment> raw;
    const auto moved = [&](const Segment& s) -> std::optional<Segment> {
        if (!s.center) { const Point n = leftOf(directionAt(s, 0)) * left; return Segment{s.a + n, s.b + n, {}, false}; }
        const double q = s.radius() + (s.ccw ? -left : left);
        if (q < 1e-7) return std::nullopt; // a hollow arc that the tool has no room in
        const double k = q / s.radius();
        return Segment{*s.center + (s.a - *s.center) * k, *s.center + (s.b - *s.center) * k, s.center, s.ccw};
    };
    for (std::size_t i = 0; i < p.size(); ++i) {
        if (const auto m = moved(p[i])) raw.push_back(*m);
        if (i + 1 == p.size() && !closed) break;
        const Segment& next = p[(i + 1) % p.size()];
        const Point corner = p[i].b, da = directionAt(p[i], 1), db = directionAt(next, 0);
        const double turn = std::atan2(turnOf(da, db), da.z * db.z + da.x * db.x);
        if (std::abs(turn) < 1e-7 || (turn > 0) == (left > 0)) continue; // it closes, and the pieces cross
        const Point from = corner + leftOf(da) * left, to = corner + leftOf(db) * left;
        if (!round && !p[i].center && !next.center && std::abs(turn) < radians(120)) {
            const Point tip = from + da * (r * std::tan(std::abs(turn) / 2));
            raw.push_back({from, tip, {}, false});
            raw.push_back({tip, to, {}, false});
        } else raw.push_back({from, to, corner, left < 0});
    }
    // Around the ends of an open shape the distance is to a point, and those circles cut too.
    std::vector<Segment> cutters = raw;
    if (!closed) for (const auto& [end, way] : {std::pair{p.front().a, directionAt(p.front(), 0)}, {p.back().b, directionAt(p.back(), 1)}}) {
        const Point n = leftOf(way) * r;
        cutters.push_back({end + n, end - n, end, true});
        cutters.push_back({end - n, end + n, end, true});
    }
    std::vector<Reach4> reaches;
    for (const Segment& s : cutters) reaches.push_back(reach(s));
    Profile kept;
    for (std::size_t i = 0; i < raw.size(); ++i) {
        std::vector<double> at{0, 1};
        for (std::size_t k = 0; k < cutters.size(); ++k) if (k != i && !apart(reaches[i], reaches[k])) for (const Point q : meetings(raw[i], cutters[k])) at.push_back(part(raw[i], q));
        std::ranges::sort(at);
        const double l = lengthOf(raw[i]);
        std::size_t from = 0;
        for (std::size_t k = 1; k < at.size(); ++k) {
            if ((at[k] - at[from]) * l < 1e-6) continue;
            const Segment s = piece(raw[i], at[from], at[k]);
            from = k;
            if (distanceTo(p, pointAt(s, 0.5)) > r - 1e-5) kept.push_back(s);
        }
    }
    // The pieces already run the right way, so they only have to be put after each other.
    std::vector<Profile> out;
    while (!kept.empty()) {
        Profile one{kept.front()};
        kept.erase(kept.begin());
        const auto grow = [&](bool forward) {
            for (;;) {
                if (one.size() > 1 && distance(one.front().a, one.back().b) < 1e-4) return;
                const Point end = forward ? one.back().b : one.front().a;
                auto best = kept.end();
                double d = 1e-3;
                for (auto k = kept.begin(); k != kept.end(); ++k) if (const double e = distance(forward ? k->a : k->b, end); e < d) { d = e; best = k; }
                if (best == kept.end()) return;
                if (forward) one.push_back(*best); else one.insert(one.begin(), *best);
                kept.erase(best);
            }
        };
        grow(true);
        grow(false);
        const bool loop = distance(one.front().a, one.back().b) < 1e-3;
        if (lengthOf(one) < 1e-4 || (closed && !loop)) continue; // crumbs
        // Lines that were cut only to look at them are one line again.
        Profile whole;
        const auto same = [](const Segment& a, const Segment& b) {
            if (a.center.has_value() != b.center.has_value() || distance(a.b, b.a) > 1e-5) return false;
            if (a.center) return a.ccw == b.ccw && distance(*a.center, *b.center) < 1e-6 && std::abs(sweepAngle(a) + sweepAngle(b)) < kTurn - 1e-6;
            return std::abs(turnOf(directionAt(a, 1), directionAt(b, 0))) < 1e-9 && distance(a.a, b.b) > distance(a.a, a.b);
        };
        for (const Segment& s : one) if (!whole.empty() && same(whole.back(), s)) whole.back().b = s.b; else whole.push_back(s);
        for (std::size_t i = 1; i < whole.size(); ++i) whole[i].a = whole[i - 1].b;
        if (loop) whole.front().a = whole.back().b;
        out.push_back(std::move(whole));
    }
    return out;
}

Profile withArcs(const Polyline& line, double tolerance) {
    Polyline p;
    for (const Point q : line) if (p.empty() || distance(p.back(), q) > 1e-5) p.push_back(q);
    Profile out;
    const auto cross = [](Point a, Point b) { return a.z * b.x - a.x * b.z; };
    // The circle through three places, when all the pieces between them lie on it and turn the same way.
    const auto fit = [&](std::size_t from, std::size_t to) -> std::optional<Segment> {
        const Point a = p[from], b = p[(from + to) / 2], c = p[to], u = b - a, v = c - a;
        const double d = 2 * cross(u, v);
        if (std::abs(d) < 1e-9) return std::nullopt;
        const double uu = u.z * u.z + u.x * u.x, vv = v.z * v.z + v.x * v.x;
        const Point m = a + Point{(v.x * uu - u.x * vv) / d, (u.z * vv - v.z * uu) / d};
        const double r = distance(a, m);
        if (r > 5000) return std::nullopt;
        double turned = 0;
        for (std::size_t i = from; i < to; ++i) {
            if (std::abs(distance(p[i + 1], m) - r) > tolerance || std::abs(distance(lerp(p[i], p[i + 1], 0.5), m) - r) > tolerance) return std::nullopt;
            const double t = cross(p[i] - m, p[i + 1] - m);
            if ((t > 0) != (d > 0)) return std::nullopt;
            turned += std::asin(std::clamp(std::abs(t) / (r * r), 0.0, 1.0));
        }
        if (turned > radians(130)) return std::nullopt; // it is written with R, and near half a circle the rounding of R moves the centre
        return Segment{a, c, m, d > 0};
    };
    for (std::size_t i = 0; i + 1 < p.size();) {
        std::optional<Segment> best;
        std::size_t end = i + 1;
        for (std::size_t j = i + 3; j < p.size(); ++j) { const auto s = fit(i, j); if (!s) break; best = s; end = j; }
        out.push_back(best ? *best : Segment{p[i], p[end], {}, false});
        i = end;
    }
    return out;
}

} // namespace nc
