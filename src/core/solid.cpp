#include "core/solid.hpp"
#include "core/progress.hpp"
#include <algorithm>
#include <atomic>
#include <limits>
#include <thread>

namespace nc {

namespace {
constexpr double kInf = std::numeric_limits<double>::infinity();
constexpr double kThin = 2e-4; // thinner material than this is a rounding error
constexpr std::size_t idx(int i) { return static_cast<std::size_t>(i); }
double coord(Point3 p, int axis) { return axis == 0 ? p.x : axis == 1 ? p.y : p.z; }
Point3 along(int axis, double t, double b, double c) { return axis == 0 ? Point3{t, b, c} : axis == 1 ? Point3{c, t, b} : Point3{b, c, t}; }
Point3 unit(Point3 p) { const double l = length(p); return l > 1e-12 ? p * (1 / l) : Point3{0, 0, 1}; }
std::array<std::int8_t, 3> packed(Point3 n) {
    const auto one = [](double v) { return static_cast<std::int8_t>(std::lround(std::clamp(v, -1.0, 1.0) * 127)); };
    return {one(n.x), one(n.y), one(n.z)};
}
} // namespace

// Where a straight line through the lathe plane goes in and out of a region.
struct Slice { double from, to; Point nFrom, nTo; };

// ---- Convex pieces of a sweep ---------------------------------------------------------
// A cone between two radii, or the wedge-shaped body between two such cones that lie beside each other, or all that such
// a cone passes on a straight way up or down.
struct Solid::Piece {
    bool wedge{false};
    Point3 base, axis;                // the middle of the lower end, and the way up
    double height{0}, r0{0}, r1{0};
    Point3 way, across;               // wedge: the direction it is long in, and to the side
    double length{0};
    Box3 box;
    bool slant{false};
    Point3 move{};                    // slant: from the first place to the last

    void measure() {
        const auto reach = [](double w, double r) { return r * std::sqrt(std::max(0.0, 1 - w * w)); };
        const auto range = [&](int k) {
            const double w = coord(axis, k), a = coord(base, k), b = a + w * height, e0 = reach(w, r0), e1 = reach(w, r1);
            double lo = std::min(a - e0, b - e1), hi = std::max(a + e0, b + e1);
            if (wedge) { const double d = coord(way, k) * length; lo += std::min(0.0, d); hi += std::max(0.0, d); }
            if (slant) { const double d = coord(move, k); lo += std::min(0.0, d); hi += std::max(0.0, d); }
            return std::pair{lo, hi};
        };
        std::tie(box.x0, box.x1) = range(0);
        std::tie(box.y0, box.y1) = range(1);
        std::tie(box.z0, box.z1) = range(2);
    }
    // What the cone passes is convex, so the ray goes in at the first place that is found and out at the last: in the cone at
    // either end, in what the two rims pass, or where the side of it only touches.
    [[nodiscard]] bool hitSlant(Point3 from, int ray, Hit& h) const {
        Piece end = *this;
        end.slant = false;
        h = {kInf, -kInf, {}, {}};
        const auto add = [&](const Hit& k) { if (k.t0 < h.t0) { h.t0 = k.t0; h.n0 = k.n0; } if (k.t1 > h.t1) { h.t1 = k.t1; h.n1 = k.n1; } };
        Hit one;
        if (end.hit(from, ray, one)) add(one);
        end.base = base + move;
        if (end.hit(from, ray, one)) add(one);
        const Point3 d = along(ray, 1, 0, 0), p = from - base;
        const double h0 = dot(p, axis), hd = dot(d, axis), vz = dot(move, axis), k = (r1 - r0) / height;
        const Point3 l0 = p - axis * h0, ld = d - axis * hd, v = move - axis * vz;
        // Where a + s * b lies between two limits, and where the circle is wide enough.
        const auto between = [](double a, double b, double low, double high, double& lo, double& hi) {
            if (std::abs(b) < 1e-12) { if (a < low - 1e-9 || a > high + 1e-9) hi = -kInf; return; }
            const double x = (low - a) / b, y = (high - a) / b;
            lo = std::max(lo, std::min(x, y));
            hi = std::min(hi, std::max(x, y));
        };
        const auto round = [&](Point3 a, Point3 b, double r, double dr, double lo, double hi, auto&& normal) { // |a + s b| <= r + s dr
            const double qa = dot(b, b) - dr * dr, qb = dot(a, b) - r * dr, qc = dot(a, a) - r * r, root = qb * qb - qa * qc;
            if (lo >= hi) return;
            bool low = false, high = false;
            if (std::abs(qa) < 1e-12) {
                if (std::abs(qb) < 1e-14) { if (qc > 0) return; }
                else if (const double t = -qc / (2 * qb); qb > 0) { if (t < hi) { hi = t; high = true; } } else if (t > lo) { lo = t; low = true; }
            } else if (root <= 0) { if (qa > 0) return; }
            else {
                const double w = std::sqrt(root), x = (-qb - w) / qa, y = (-qb + w) / qa;
                if (qa > 0) { if (x > lo) { lo = x; low = true; } if (y < hi) { hi = y; high = true; } }
                else if (dr > 0) { if (x > lo) { lo = x; low = true; } } // steeper than the side
                else if (y < hi) { hi = y; high = true; }
            }
            if (lo >= hi || r + (lo + hi) / 2 * dr < 0) return;
            const auto side = [&](double t) { return normal(unit(a + b * t)); };
            const Point3 none = d * (vz > 0 ? 1 : -1);
            add({lo, hi, low ? side(lo) : none * -1, high ? side(hi) : none});
        };
        if (std::abs(vz) > 1e-12) for (const auto& [at, r] : {std::pair{0.0, r0}, std::pair{height, r1}}) if (r > 1e-9) {
            const double a = (h0 - at) / vz, b = hd / vz; // how far along the way the rim is at the height of the ray
            double lo = -kInf, hi = kInf;
            between(a, b, 0, 1, lo, hi);
            round(l0 - v * a, ld - v * b, r, 0, lo, hi, [&](Point3 n) { return unit(n - axis * (dot(n, v) / vz)); });
        }
        if (const double e = dot(v, v) - k * k * vz * vz; e > 1e-15) {
            const double a = (dot(l0, v) - (r0 + k * h0) * k * vz) / e, b = (dot(ld, v) - k * k * hd * vz) / e;
            double lo = -kInf, hi = kInf;
            between(a, b, 0, 1, lo, hi);
            between(h0 - a * vz, hd - b * vz, 0, height, lo, hi);
            round(l0 - v * a, ld - v * b, r0 + k * (h0 - a * vz), k * (hd - b * vz), lo, hi, [&](Point3 n) { return unit(n - axis * k); });
        }
        return h.t0 < h.t1;
    }
    [[nodiscard]] bool hit(Point3 from, int ray, Hit& h) const {
        if (slant) return hitSlant(from, ray, h);
        const Point3 d = along(ray, 1, 0, 0), p = from - base;
        h = {-kInf, kInf, {}, {}};
        const auto plane = [&](Point3 n, double limit) { // n . q <= limit
            const double a = dot(n, d), b = limit - dot(n, p);
            if (std::abs(a) < 1e-12) return b >= -1e-9;
            const double t = b / a;
            if (a > 0) { if (t < h.t1) { h.t1 = t; h.n1 = n; } }
            else if (t > h.t0) { h.t0 = t; h.n0 = n; }
            return h.t0 < h.t1;
        };
        if (!plane(axis * -1, 0) || !plane(axis, height)) return false;
        const double k = (r1 - r0) / height;
        if (wedge) {
            if (!plane(way * -1, 0) || !plane(way, length)) return false;
            const double s = 1 / std::sqrt(1 + k * k);
            return plane((across - axis * k) * s, r0 * s) && plane((across * -1 - axis * k) * s, r0 * s);
        }
        // |q across the axis| <= r0 + k * height at that place
        const double dz = dot(d, axis), pz = dot(p, axis), pr = r0 + k * pz, dr = k * dz;
        const Point3 dq = d - axis * dz, pq = p - axis * pz;
        const double a = dot(dq, dq) - dr * dr, b = dot(dq, pq) - dr * pr, c = dot(pq, pq) - pr * pr;
        const auto side = [&](double t) { const Point3 q = pq + dq * t; return unit(unit(q) - axis * k); };
        const auto radius = [&](double t) { return pr + dr * t; };
        if (std::abs(a) < 1e-12) {
            if (std::abs(b) < 1e-14) { if (c > 0) return false; return h.t0 < h.t1; }
            const double t = -c / (2 * b);
            if (b > 0) { if (t < h.t1) { h.t1 = t; h.n1 = side(t); } } else if (t > h.t0) { h.t0 = t; h.n0 = side(t); }
            return h.t0 < h.t1;
        }
        const double root = b * b - a * c;
        if (a > 0) {
            if (root <= 0) return false;
            const double s = std::sqrt(root), t0 = (-b - s) / a, t1 = (-b + s) / a;
            if (t0 > h.t0) { h.t0 = t0; h.n0 = side(t0); }
            if (t1 < h.t1) { h.t1 = t1; h.n1 = side(t1); }
            return h.t0 < h.t1;
        }
        // Steeper than the side of the cone: inside beyond one of the roots, the one where the radius is not negative.
        if (root <= 0) return radius((h.t0 + h.t1) / 2) >= 0;
        const double s = std::sqrt(root), low = (-b + s) / a, high = (-b - s) / a;
        if (dr > 0) { if (high > h.t0) { h.t0 = high; h.n0 = side(high); } } else if (low < h.t1) { h.t1 = low; h.n1 = side(low); }
        return h.t0 < h.t1;
    }
};

std::vector<Solid::Piece> Solid::sweep(const Polyline& half, const Frame& f, const std::vector<Point3>& path, double step) {
    std::vector<Piece> out;
    const auto cone = [&](Point3 at, double from, double to, double r0, double r1) {
        if (to - from < 1e-9 || (r0 <= 1e-9 && r1 <= 1e-9)) return;
        Piece p{false, f.at({at.x, at.y, at.z + from}), f.z, to - from, std::max(0.0, r0), std::max(0.0, r1), {}, {}, 0, {}, false, {}};
        p.measure();
        out.push_back(p);
    };
    const auto stand = [&](Point3 at) { for (std::size_t i = 1; i < half.size(); ++i) cone(at, half[i - 1].z, half[i].z, half[i - 1].x, half[i].x); };
    const auto level = [&](Point3 a, Point3 b) { // both at the height of a
        const Point3 d{b.x - a.x, b.y - a.y, 0};
        const double l = length(d);
        const Point3 way = f.x * (d.x / l) + f.y * (d.y / l);
        for (std::size_t i = 1; i < half.size(); ++i) {
            const Point p = half[i - 1], q = half[i];
            if (q.z - p.z < 1e-9 || (p.x <= 1e-9 && q.x <= 1e-9)) continue;
            Piece w{true, f.at({a.x, a.y, a.z + p.z}), f.z, q.z - p.z, p.x, q.x, way, cross(f.z, way), l, {}, false, {}};
            w.measure();
            out.push_back(w);
        }
    };
    const auto slope = [&](Point3 a, Point3 b) {
        const Point3 d = b - a;
        for (std::size_t i = 1; i < half.size(); ++i) {
            const Point p = half[i - 1], q = half[i];
            if (q.z - p.z < 1e-9 || (p.x <= 1e-9 && q.x <= 1e-9)) continue;
            Piece w{false, f.at({a.x, a.y, a.z + p.z}), f.z, q.z - p.z, p.x, q.x, {}, {}, 0, {}, true, f.x * d.x + f.y * d.y + f.z * d.z};
            w.measure();
            out.push_back(w);
        }
    };
    if (path.empty() || half.size() < 2) return out;
    double wide = 0;
    for (const Point p : half) wide = std::max(wide, p.x);
    if (path.size() == 1) stand(path[0]);
    bool first = true;
    for (std::size_t n = 1; n < path.size(); ++n) {
        const Point3 a = path[n - 1], b = path[n];
        const double across = std::hypot(b.x - a.x, b.y - a.y), down = b.z - a.z;
        if (across < 1e-9) {
            if (std::abs(down) < 1e-9) { if (first) stand(a); first = false; continue; }
            const double low = std::min(a.z, b.z), high = std::max(a.z, b.z);
            for (std::size_t i = 1; i < half.size(); ++i) {
                const Point p = half[i - 1], q = half[i];
                if (q.z - p.z < 1e-9) continue;
                if (q.x >= p.x) { cone({a.x, a.y, low}, p.z, q.z, p.x, q.x); cone({a.x, a.y, 0}, low + q.z, high + q.z, q.x, q.x); }
                else { cone({a.x, a.y, 0}, low + p.z, high + p.z, p.x, p.x); cone({a.x, a.y, high}, p.z, q.z, p.x, q.x); }
            }
            first = false;
            continue;
        }
        const bool sloping = std::abs(down) > step;
        if (first && !sloping) stand(a);
        first = false;
        // A long way becomes short ones, so that few rays are looked at in vain.
        const int steps = std::max(1, static_cast<int>(std::ceil(std::max(across, std::abs(down)) / std::max(4 * wide, 5.0))));
        for (int i = 0; i < steps; ++i) {
            Point3 p = lerp(a, b, static_cast<double>(i) / steps), q = lerp(a, b, static_cast<double>(i + 1) / steps);
            if (sloping) { slope(p, q); continue; }
            p.z = q.z = (p.z + q.z) / 2;
            level(p, q);
        }
        if (!sloping) stand(b);
    }
    return out;
}

// ---- The rays ---------------------------------------------------------------------------
void Solid::Ray::set(const End* from, std::size_t n) {
    if (n <= 2) { for (std::size_t i = 0; i < n; ++i) few[i] = from[i]; many.clear(); }
    else many.assign(from, from + n);
    count = static_cast<std::uint32_t>(n);
}
void Solid::own() { for (auto& r : rows_) if (r.use_count() > 1) r = std::make_shared<Rows>(*r); }
Solid::Ray& Solid::edit(int axis, int b, int c) {
    std::shared_ptr<Row>& row = (*rows_[idx(axis)])[idx(c)];
    if (row.use_count() > 1) row = std::make_shared<Row>(*row);
    return (*row)[idx(b)];
}
void Solid::touch(Changed& to, int axis, int b, int c, double at) const {
    // The corners of a cell are used from the nodes around it, so a block at the border is made again too.
    const std::array<int, 3> along{static_cast<int>(std::floor((at - o_[idx(axis)]) / h_)), b, c};
    std::array<std::pair<int, int>, 3> range;
    for (int i = 0; i < 3; ++i) {
        const int k = (axis + i) % 3, node = along[idx(i)];
        const int from = i == 0 ? (node + kBlock) / kBlock - 1 : (node + kBlock - 1) / kBlock - 1;
        range[idx(k)] = {std::max(0, from), std::min(m_[idx(k)] - 1, (node + 1) / kBlock)};
    }
    for (int z = range[2].first; z <= range[2].second; ++z) for (int y = range[1].first; y <= range[1].second; ++y) for (int x = range[0].first; x <= range[0].second; ++x)
        to[idx(x + m_[0] * (y + m_[1] * z))] = 1;
}
std::uint64_t Solid::freshStamp() { static std::atomic<std::uint64_t> last{0}; return ++last; }
void Solid::stampAll(const Changed& c) {
    const std::uint64_t now = freshStamp();
    for (std::size_t i = 0; i < c.size(); ++i) if (c[i]) stamps_[i] = now;
}
template <class F> bool Solid::remove(Ray& ray, const Hit& h, std::uint8_t tag, F&& changed) {
    const End *b = ray.begin(), *e = ray.end();
    if (b == e || b->at >= h.t1 || (e - 1)->at <= h.t0) return false;
    thread_local std::vector<End> next; // a ray along a long thread has many
    next.clear();
    bool any = false;
    const End from{static_cast<float>(h.t0), packed(h.n0 * -1), tag}, to{static_cast<float>(h.t1), packed(h.n1 * -1), tag};
    for (const End* p = b; p + 1 < e; p += 2) {
        const End &in = p[0], &out = p[1];
        if (out.at <= from.at || in.at >= to.at) { next.push_back(in); next.push_back(out); continue; }
        any = true;
        if (std::max(in.at, from.at) <= 0 && std::min(out.at, to.at) >= 0) changed(0.0); // the faces where it is cut open have no end of their own
        if (from.at - in.at > kThin) { next.push_back(in); next.push_back(from); changed(from.at); } else changed(in.at);
        if (out.at - to.at > kThin) { next.push_back(to); next.push_back(out); changed(to.at); } else changed(out.at);
    }
    if (any) ray.set(next.data(), next.size());
    return any;
}
template <class F> void Solid::eachRay(int axis, const Box3& box, F&& f) const {
    const std::array<double, 3> lo{box.x0, box.y0, box.z0}, hi{box.x1, box.y1, box.z1};
    const int ab = (axis + 1) % 3, ac = (axis + 2) % 3;
    const auto first = [&](int k) { return std::max(0, static_cast<int>(std::ceil((lo[idx(k)] - o_[idx(k)]) / h_ - 1e-9))); };
    const auto last = [&](int k) { return std::min(n_[idx(k)] - 1, static_cast<int>(std::floor((hi[idx(k)] - o_[idx(k)]) / h_ + 1e-9))); };
    const int b0 = first(ab), b1 = last(ab), c0 = first(ac), c1 = last(ac);
    for (int c = c0; c <= c1; ++c) for (int b = b0; b <= b1; ++b) f(b, c);
}
void Solid::grid(const Box3& b, int rays) {
    const double x = b.x1 - b.x0, y = b.y1 - b.y0, z = b.z1 - b.z0;
    h_ = std::max(0.02, std::sqrt((x * y + y * z + z * x) / rays));
    const std::array<double, 3> lo{b.x0, b.y0, b.z0}, size{x, y, z};
    for (std::size_t k = 0; k < 3; ++k) {
        n_[k] = static_cast<int>(std::ceil(size[k] / h_)) + 2;
        o_[k] = lo[k] - (n_[k] - 1) * h_ / 2 + size[k] / 2 + 0.0137 * h_; // no ray exactly in a flat face or in the centre
    }
    for (int a = 0; a < 3; ++a) {
        rows_[idx(a)] = std::make_shared<Rows>(idx(n_[idx((a + 2) % 3)]));
        for (auto& r : *rows_[idx(a)]) r = std::make_shared<Row>(idx(n_[idx((a + 1) % 3)]));
    }
    for (std::size_t k = 0; k < 3; ++k) m_[k] = (n_[k] + kBlock - 1) / kBlock;
    stamps_.resize(idx(m_[0] * m_[1] * m_[2]));
    stampAll(Changed(stamps_.size(), 1));
}

// ---- Turned shapes ----------------------------------------------------------------------
namespace {
// The region along one straight line: at a constant z when `acrossX`, otherwise at a constant radius.
std::vector<Slice> slice(const Region& r, double at, bool acrossX) {
    struct Cross { double at; Point n; };
    std::vector<Cross> all;
    for (const Polyline& p : r) for (std::size_t i = 0; i < p.size(); ++i) {
        const Point a = p[i], b = p[(i + 1) % p.size()];
        const double ka = acrossX ? a.z : a.x, kb = acrossX ? b.z : b.x;
        if ((ka <= at) == (kb <= at)) continue;
        const Point q = lerp(a, b, (at - ka) / (kb - ka)), d = b - a;
        const double l = length(d);
        all.push_back({acrossX ? q.x : q.z, {d.x / l, -d.z / l}});
    }
    std::ranges::sort(all, {}, &Cross::at);
    std::vector<Slice> out;
    for (std::size_t i = 0; i + 1 < all.size(); i += 2) {
        Slice s{all[i].at, all[i + 1].at, all[i].n, all[i + 1].n};
        if ((acrossX ? s.nFrom.x : s.nFrom.z) > 0) s.nFrom = s.nFrom * -1;
        if ((acrossX ? s.nTo.x : s.nTo.z) < 0) s.nTo = s.nTo * -1;
        out.push_back(s);
    }
    return out;
}
} // namespace

std::vector<std::vector<Slice>> Solid::slicesOf(const Region& r) const {
    std::vector<std::vector<Slice>> out(idx(n_[2]));
    for (int k = 0; k < n_[2]; ++k) out[idx(k)] = slice(r, place(2, k), true);
    return out;
}
void Solid::intervals(const Region& r, int axis, int b, int c, const std::vector<std::vector<Slice>>& slices, std::vector<Hit>& out) const {
    out.clear();
    if (axis == 2) {
        const double x = place(0, b), y = place(1, c), rho = std::hypot(x, y);
        const Point3 way{x / std::max(rho, 1e-9), y / std::max(rho, 1e-9), 0};
        for (const Slice& s : slice(r, rho, false)) out.push_back({s.from, s.to, way * s.nFrom.x + Point3{0, 0, s.nFrom.z}, way * s.nTo.x + Point3{0, 0, s.nTo.z}});
        return;
    }
    // Across the axis: the circles at this z. axis X has b = y and c = z, axis Y has b = z and c = x.
    const double off = axis == 0 ? place(1, b) : place(0, c);
    const auto normal = [&](double t, Point n) {
        const Point3 q = axis == 0 ? Point3{t, off, 0} : Point3{off, t, 0};
        return unit(q) * n.x + Point3{0, 0, n.z};
    };
    for (const Slice& s : slices[idx(axis == 0 ? c : b)]) {
        if (s.to <= std::abs(off)) continue;
        const double outer = std::sqrt(s.to * s.to - off * off);
        if (s.from <= std::abs(off)) { out.push_back({-outer, outer, normal(-outer, s.nTo), normal(outer, s.nTo)}); continue; }
        const double inner = std::sqrt(s.from * s.from - off * off);
        out.push_back({-outer, -inner, normal(-outer, s.nTo), normal(-inner, s.nFrom)});
        out.push_back({inner, outer, normal(inner, s.nFrom), normal(outer, s.nTo)});
    }
    std::ranges::sort(out, {}, &Hit::t0);
}
Solid Solid::revolved(const Region& r, int rays) {
    Solid s;
    const auto b = bounds(r);
    if (!b) return s;
    s.grid({-b->xMax, b->xMax, -b->xMax, b->xMax, b->zMin, b->zMax}, rays);
    const auto slices = s.slicesOf(r);
    std::vector<Hit> hits;
    std::vector<End> ends;
    for (int a = 0; a < 3; ++a)
        for (int c = 0; c < s.n_[idx((a + 2) % 3)]; ++c)
            for (int q = 0; q < s.n_[idx((a + 1) % 3)]; ++q) {
                s.intervals(r, a, q, c, slices, hits);
                ends.clear();
                for (const Hit& h : hits) { ends.push_back({static_cast<float>(h.t0), packed(h.n0), 0}); ends.push_back({static_cast<float>(h.t1), packed(h.n1), 0}); }
                s.edit(a, q, c).set(ends.data(), ends.size());
            }
    return s;
}
Solid Solid::block(const Box3& b, int rays) {
    Solid s;
    if (b.x1 <= b.x0 || b.y1 <= b.y0 || b.z1 <= b.z0) return s;
    s.grid(b, rays);
    const std::array<double, 3> lo{b.x0, b.y0, b.z0}, hi{b.x1, b.y1, b.z1};
    for (int a = 0; a < 3; ++a) {
        const std::array<End, 2> e{End{static_cast<float>(lo[idx(a)]), packed(along(a, -1, 0, 0)), 0}, End{static_cast<float>(hi[idx(a)]), packed(along(a, 1, 0, 0)), 0}};
        s.eachRay(a, b, [&](int q, int c) { s.edit(a, q, c).set(e.data(), 2); });
    }
    return s;
}
Solid Solid::through(const ModelMesh& m) const {
    Solid s;
    if (empty()) return s;
    s.o_ = o_; s.n_ = n_; s.h_ = h_; s.m_ = m_; s.stamps_ = stamps_;
    const Telling quiet(Teller{}); // it is only a moment
    inParallel(3, [&](int a) {
        const int u = (a + 1) % 3, v = (a + 2) % 3, nb = n_[idx(u)], nc = n_[idx(v)];
        struct Cross { int ray; float at; std::array<std::int8_t, 3> normal; };
        std::vector<Cross> all;
        // Beside the rays by less than can be seen, so that none of them runs along an edge or through a corner. Two triangles
        // that meet see a ray on the same side of their edge, because it is worked out from the same end for both.
        const double du = 1.7e-7, dv = 1.1e-7;
        for (const auto& t : m.triangles) {
            std::array<Point3, 3> p{};
            for (std::size_t k = 0; k < 3; ++k) p[k] = m.nodes[idx(t[k])];
            double u0 = kInf, u1 = -kInf, v0 = kInf, v1 = -kInf;
            for (const Point3& q : p) { u0 = std::min(u0, coord(q, u)); u1 = std::max(u1, coord(q, u)); v0 = std::min(v0, coord(q, v)); v1 = std::max(v1, coord(q, v)); }
            const int b0 = std::max(0, static_cast<int>(std::ceil((u0 - o_[idx(u)]) / h_ - 1e-3))), b1 = std::min(nb - 1, static_cast<int>(std::floor((u1 - o_[idx(u)]) / h_ + 1e-3)));
            const int c0 = std::max(0, static_cast<int>(std::ceil((v0 - o_[idx(v)]) / h_ - 1e-3))), c1 = std::min(nc - 1, static_cast<int>(std::floor((v1 - o_[idx(v)]) / h_ + 1e-3)));
            if (b0 > b1 || c0 > c1) continue;
            const std::array<std::int8_t, 3> normal = packed(unit(cross(p[1] - p[0], p[2] - p[0])));
            for (int c = c0; c <= c1; ++c) for (int b = b0; b <= b1; ++b) {
                const double x = place(u, b) + du, y = place(v, c) + dv;
                std::array<double, 3> e{};
                int over = 0;
                for (std::size_t k = 0; k < 3; ++k) { // the edge across from corner k
                    const std::size_t i = (k + 1) % 3, j = (k + 2) % 3;
                    const bool turned = t[i] > t[j];
                    const Point3 &from = p[turned ? j : i], &to = p[turned ? i : j];
                    const double fu = coord(from, u), fv = coord(from, v), w = (coord(to, u) - fu) * (y - fv) - (coord(to, v) - fv) * (x - fu);
                    e[k] = turned ? -w : w;
                    over += (w >= 0) != turned ? 1 : 0;
                }
                const double sum = e[0] + e[1] + e[2];
                if ((over != 0 && over != 3) || sum == 0) continue;
                all.push_back({c * nb + b, static_cast<float>((e[0] * coord(p[0], a) + e[1] * coord(p[1], a) + e[2] * coord(p[2], a)) / sum), normal});
            }
        }
        std::ranges::sort(all, [](const Cross& x, const Cross& y) { return std::pair{x.ray, x.at} < std::pair{y.ray, y.at}; });
        auto rows = std::make_shared<Rows>(idx(nc));
        for (auto& r : *rows) r = std::make_shared<Row>(idx(nb));
        std::vector<End> ends;
        for (std::size_t i = 0, next = 0; i < all.size(); i = next) {
            ends.clear();
            for (next = i; next < all.size() && all[next].ray == all[i].ray; ++next) ends.push_back({all[next].at, all[next].normal, 0});
            if (ends.size() % 2 == 0) (*(*rows)[idx(all[i].ray / nb)])[idx(all[i].ray % nb)].set(ends.data(), ends.size());
        }
        s.rows_[idx(a)] = std::move(rows);
    });
    return s;
}
void Solid::removeRevolved(const Region& r, std::uint8_t tag) {
    const auto b = bounds(r);
    if (!b || empty()) return;
    own();
    const auto slices = slicesOf(r);
    std::vector<Hit> hits;
    Changed changed(stamps_.size());
    for (int a = 0; a < 3; ++a) eachRay(a, {-b->xMax, b->xMax, -b->xMax, b->xMax, b->zMin, b->zMax}, [&](int q, int c) {
        if (!(*(*rows_[idx(a)])[idx(c)])[idx(q)].count) return;
        intervals(r, a, q, c, slices, hits);
        for (const Hit& h : hits) remove(edit(a, q, c), h, tag, [&](double at) { touch(changed, a, q, c, at); });
    });
    stampAll(changed);
}

// ---- Cutting ------------------------------------------------------------------------------
// Is there any material on the ray between two places? Most of what a tool passes is gone already, and this is quick.
template <class Ray> static bool anyBetween(const Ray& ray, std::pair<double, double> at) {
    for (auto e = ray.begin(); e + 1 < ray.end(); e += 2) if (e[1].at > at.first && e[0].at < at.second) return true;
    return false;
}
static std::pair<double, double> reach(const Box3& b, int axis) { return axis == 0 ? std::pair{b.x0, b.x1} : axis == 1 ? std::pair{b.y0, b.y1} : std::pair{b.z0, b.z1}; }
void Solid::cut(const Polyline& half, const Frame& f, const std::vector<Point3>& path, std::uint8_t tag) {
    if (empty()) return;
    own();
    const std::vector<Piece> pieces = sweep(half, f, path);
    std::array<Changed, 3> changed;
    changed.fill(Changed(stamps_.size()));
    const Teller teller = Teller::here();
    std::atomic<std::size_t> ready{0};
    const auto work = [&](int axis) {
        std::size_t n = 0;
        for (const Piece& p : pieces) {
            if (++n % 64 == 0) { if (teller.stopped()) return; teller.reach(static_cast<double>(ready += 64) / static_cast<double>(3 * pieces.size())); }
            eachRay(axis, p.box, [&](int b, int c) {
                const Ray& ray = (*(*rows_[idx(axis)])[idx(c)])[idx(b)];
                if (!ray.count || !anyBetween(ray, reach(p.box, axis))) return;
                Hit h;
                if (p.hit(along(axis, 0, place((axis + 1) % 3, b), place((axis + 2) % 3, c)), axis, h) && (ray.end() - 1)->at > h.t0 && ray.begin()->at < h.t1) remove(edit(axis, b, c), h, tag, [&](double at) { touch(changed[idx(axis)], axis, b, c, at); });
            });
        }
    };
    if (pieces.size() < 200) for (int a = 0; a < 3; ++a) work(a);
    else { // the three directions have nothing in common
        std::thread x(work, 0), y(work, 1);
        work(2);
        x.join();
        y.join();
    }
    tell(1);
    for (std::size_t a = 1; a < 3; ++a) for (std::size_t i = 0; i < stamps_.size(); ++i) changed[0][i] = static_cast<char>(changed[0][i] | changed[a][i]);
    stampAll(changed[0]);
}
double Solid::touched(const Polyline& half, const Frame& f, const std::vector<Point3>& path) const {
    if (empty()) return 0;
    const std::vector<Piece> pieces = sweep(half, f, path, 0.08);
    constexpr std::size_t kTogether = 64;
    std::vector<double> most((pieces.size() + kTogether - 1) / kTogether, 0);
    const auto look = [&](int k) {
        double& deepest = most[idx(k)];
        for (std::size_t i = idx(k) * kTogether; i < std::min(pieces.size(), (idx(k) + 1) * kTogether); ++i) for (int axis = 0; axis < 3; ++axis) eachRay(axis, pieces[i].box, [&](int b, int c) {
            const Piece& p = pieces[i];
            const Ray& ray = (*(*rows_[idx(axis)])[idx(c)])[idx(b)];
            Hit h;
            if (!ray.count || !anyBetween(ray, reach(p.box, axis)) || !p.hit(along(axis, 0, place((axis + 1) % 3, b), place((axis + 2) % 3, c)), axis, h)) return;
            for (const End* e = ray.begin(); e + 1 < ray.end(); e += 2) deepest = std::max(deepest, std::min<double>(h.t1, e[1].at) - std::max<double>(h.t0, e[0].at));
        });
    };
    if (most.size() < 4) for (std::size_t k = 0; k < most.size(); ++k) look(static_cast<int>(k));
    else inParallel(static_cast<int>(most.size()), look);
    return most.empty() ? 0 : *std::ranges::max_element(most);
}
Solid Solid::flipped(double length) const {
    if (empty()) return {};
    Solid s = *this;
    s.o_[1] = -(o_[1] + (n_[1] - 1) * h_);
    s.o_[2] = -(o_[2] + (n_[2] - 1) * h_) - length;
    for (int a = 0; a < 3; ++a) {
        const int nc = n_[idx((a + 2) % 3)];
        const bool turnB = (a + 1) % 3 != 0, turnC = (a + 2) % 3 != 0;
        auto rows = std::make_shared<Rows>(idx(nc));
        for (int c = 0; c < nc; ++c) {
            auto row = std::make_shared<Row>(*(*rows_[idx(a)])[idx(turnC ? nc - 1 - c : c)]);
            if (turnB) std::ranges::reverse(*row);
            for (Ray& r : *row) {
                std::vector<End> e(r.begin(), r.end());
                if (a != 0) { std::ranges::reverse(e); for (End& x : e) x.at = static_cast<float>(a == 1 ? -x.at : -x.at - length); }
                for (End& x : e) { x.normal[1] = static_cast<std::int8_t>(-x.normal[1]); x.normal[2] = static_cast<std::int8_t>(-x.normal[2]); }
                r.set(e.data(), e.size());
            }
            (*rows)[idx(c)] = std::move(row);
        }
        s.rows_[idx(a)] = std::move(rows);
    }
    // The blocks have other borders seen from the other end, and each covers up to two of the old ones in Y and Z.
    const auto old = [&](int k, int i) { const int hi = n_[idx(k)] - 1 - i * kBlock, lo = std::max(0, hi - kBlock + 1); return std::array{hi / kBlock, lo / kBlock}; };
    const auto at = [&](int x, int y, int z) { return idx(x + m_[0] * (y + m_[1] * z)); };
    for (int z = 0; z < m_[2]; ++z) for (int y = 0; y < m_[1]; ++y) for (int x = 0; x < m_[0]; ++x) {
        std::uint64_t& stamp = s.stamps_[at(x, y, z)] = 0;
        for (const int oz : old(2, z)) for (const int oy : old(1, y)) stamp = std::max(stamp, stamps_[at(x, oy, oz)]);
    }
    return s;
}
double Solid::volume() const {
    double sum = 0;
    if (empty()) return 0;
    for (const auto& row : *rows_[2]) for (const Ray& r : *row) for (const End* e = r.begin(); e + 1 < r.end(); e += 2) sum += static_cast<double>(e[1].at) - e[0].at;
    return sum * h_ * h_;
}
bool Solid::contains(Point3 p) const {
    if (empty()) return false;
    const int b = static_cast<int>(std::lround((p.x - o_[0]) / h_)), c = static_cast<int>(std::lround((p.y - o_[1]) / h_));
    if (b < 0 || c < 0 || b >= n_[0] || c >= n_[1]) return false;
    const Ray& r = (*(*rows_[2])[idx(c)])[idx(b)];
    for (const End* e = r.begin(); e + 1 < r.end(); e += 2) if (p.z > e[0].at && p.z < e[1].at) return true;
    return false;
}

// ---- The surface --------------------------------------------------------------------------
// One corner for every cell the surface goes through, put where the planes at its edges meet, so that sharp edges stay
// sharp; and one face for every place where a ray goes in or out.
Solid::Mesh Solid::mesh(int block, Open open) const {
    Mesh out;
    if (empty()) return out;
    for (int k = std::max(0, block); k < (block < 0 ? blocks() : block + 1); ++k) add(out, {k % m_[0], k / m_[0] % m_[1], k / m_[0] / m_[1]}, open);
    return out;
}
void Solid::add(Mesh& out, const std::array<int, 3>& block, Open open) const {
    struct Cross { std::array<int, 3> node; int axis; bool out; End end; };
    struct Cell { std::array<float, 3> sum{}; std::array<float, 6> m{}; std::array<float, 3> v{}; int count{0}; std::array<float, 3> corner{}; };
    // Kept from one block to the next; there are hundreds of them.
    thread_local std::vector<Cross> all;
    thread_local std::vector<Cell> cells;
    thread_local std::vector<int> number; // of the cell at each place, from 1
    all.clear();
    cells.clear();
    // The nodes that have their faces here. The corners at the border need the crossings on the other side of it too.
    std::array<int, 3> first{}, last{}, wide{};
    for (std::size_t k = 0; k < 3; ++k) { first[k] = block[k] * kBlock; last[k] = block[k] == m_[k] - 1 ? n_[k] + 1 : first[k] + kBlock; wide[k] = last[k] - first[k] + 1; }
    const double big = 1e6;
    std::size_t faces = 0;
    for (int a = 0; a < 3; ++a) {
        const int ab = (a + 1) % 3, ac = (a + 2) % 3;
        const double low = place(a, first[idx(a)] - 1), high = place(a, last[idx(a)]);
        for (int c = std::max(0, first[idx(ac)] - 1); c <= std::min(n_[idx(ac)] - 1, last[idx(ac)]); ++c) for (int b = std::max(0, first[idx(ab)] - 1); b <= std::min(n_[idx(ab)] - 1, last[idx(ab)]); ++b) {
            const Ray* r = &(*(*rows_[idx(a)])[idx(c)])[idx(b)];
            if (!r->count || (r->end() - 1)->at < low || r->begin()->at > high) continue;
            Ray opened;
            if (open != Open::No) {
                const double side = open == Open::Above ? 1 : -1, y = a == 0 ? place(1, b) : a == 2 ? place(1, c) : 0, x = a == 1 ? place(0, c) : a == 2 ? place(0, b) : 0;
                if (x >= 0 && y * side >= 0) {
                    const double from = a == 2 || (a == 1 && side < 0) ? -big : 0, to = a == 1 && side < 0 ? 0 : big;
                    opened = *r;
                    if (remove(opened, {from, to, along(a, -1, 0, 0), along(a, 1, 0, 0)}, 255, [](double) {})) r = &opened;
                    if (!r->count) continue;
                }
            }
            const End *e = r->begin(), *end = r->end();
            const auto cell = [&](const End& p) { return static_cast<int>(std::floor((p.at - o_[idx(a)]) / h_)); };
            for (std::size_t i = 0, n = static_cast<std::size_t>(end - e); i < n;) {
                const int at = cell(e[i]);
                std::size_t j = i + 1;
                while (j < n && cell(e[j]) == at) ++j;
                if ((j - i) % 2 == 1 && at >= first[idx(a)] - 1 && at < last[idx(a)]) { // an even number is thinner than the grid
                    std::array<int, 3> node{};
                    node[idx(a)] = at; node[idx(ab)] = b; node[idx(ac)] = c;
                    all.push_back({node, a, (j - 1) % 2 == 1, e[j - 1]});
                    faces += at >= first[idx(a)] && b >= first[idx(ab)] && b < last[idx(ab)] && c >= first[idx(ac)] && c < last[idx(ac)];
                }
                i = j;
            }
        }
    }
    if (!faces) return;
    number.assign(idx(wide[0]) * idx(wide[1]) * idx(wide[2]), 0);
    // Nothing for a cell that no face here has a corner in.
    const auto find = [&](const std::array<int, 3>& c) -> Cell* {
        std::array<int, 3> at{};
        for (std::size_t k = 0; k < 3; ++k) { at[k] = c[k] - first[k] + 1; if (at[k] < 0 || at[k] >= wide[k]) return nullptr; }
        int& n = number[idx(at[0]) + idx(wide[0]) * (idx(at[1]) + idx(wide[1]) * idx(at[2]))];
        if (!n) { cells.emplace_back(); n = static_cast<int>(cells.size()); }
        return &cells[idx(n - 1)];
    };
    static constexpr std::array<std::array<int, 2>, 4> kAround{{{-1, -1}, {0, -1}, {0, 0}, {-1, 0}}};
    const auto around = [&](const Cross& x, std::size_t i) {
        std::array<int, 3> c = x.node;
        c[idx((x.axis + 1) % 3)] += kAround[i][0];
        c[idx((x.axis + 2) % 3)] += kAround[i][1];
        return c;
    };
    const auto normalOf = [](const End& e) { return std::array<float, 3>{e.normal[0] / 127.f, e.normal[1] / 127.f, e.normal[2] / 127.f}; };
    const float h = static_cast<float>(h_);
    for (const Cross& x : all) {
        const auto n = normalOf(x.end);
        // In steps of the grid from the first node, so that small numbers are squared.
        std::array<float, 3> p{static_cast<float>(x.node[0]), static_cast<float>(x.node[1]), static_cast<float>(x.node[2])};
        p[idx(x.axis)] = static_cast<float>((x.end.at - o_[idx(x.axis)]) / h_);
        for (std::size_t i = 0; i < 4; ++i) {
            const std::array<int, 3> node = around(x, i);
            Cell* const found = find(node);
            if (!found) continue;
            Cell& c = *found;
            std::array<float, 3> q{};
            for (std::size_t k = 0; k < 3; ++k) { q[k] = p[k] - static_cast<float>(node[k]); c.sum[k] += q[k]; }
            const float d = n[0] * q[0] + n[1] * q[1] + n[2] * q[2];
            c.m[0] += n[0] * n[0]; c.m[1] += n[0] * n[1]; c.m[2] += n[0] * n[2]; c.m[3] += n[1] * n[1]; c.m[4] += n[1] * n[2]; c.m[5] += n[2] * n[2];
            for (std::size_t k = 0; k < 3; ++k) c.v[k] += n[k] * d;
            ++c.count;
        }
    }
    for (Cell& c : cells) {
        const float k = 1.0f / static_cast<float>(c.count), w = 0.02f * static_cast<float>(c.count);
        const std::array<float, 3> mean{c.sum[0] * k, c.sum[1] * k, c.sum[2] * k};
        const float a = c.m[0] + w, b = c.m[1], d = c.m[2], e = c.m[3] + w, f = c.m[4], g = c.m[5] + w;
        const float x = c.v[0] + w * mean[0], y = c.v[1] + w * mean[1], z = c.v[2] + w * mean[2];
        const float A = e * g - f * f, B = d * f - b * g, C = b * f - d * e, det = a * A + b * B + d * C;
        c.corner = mean;
        if (std::abs(det) > 1e-9f) {
            const std::array<float, 3> s{(A * x + B * y + C * z) / det, (B * x + (a * g - d * d) * y + (b * d - a * f) * z) / det, (C * x + (b * d - a * f) * y + (a * e - b * b) * z) / det};
            if (std::ranges::all_of(s, [](float v) { return v > -0.1f && v < 1.1f; })) c.corner = s;
        }
    }
    if (out.nodes.empty()) { out.nodes.reserve(faces * 4); out.normals.reserve(faces * 4); out.tags.reserve(faces); }
    for (const Cross& x : all) {
        if (x.node[0] < first[0] || x.node[1] < first[1] || x.node[2] < first[2] || x.node[0] >= last[0] || x.node[1] >= last[1] || x.node[2] >= last[2]) continue;
        const auto n = normalOf(x.end);
        for (std::size_t i = 0; i < 4; ++i) {
            const std::size_t j = x.out ? i : 3 - i;
            const std::array<int, 3> node = around(x, j);
            const Cell& c = *find(node);
            std::array<float, 3> p{};
            for (std::size_t k = 0; k < 3; ++k) p[k] = static_cast<float>(o_[k]) + h * (static_cast<float>(node[k]) + c.corner[k]);
            out.nodes.push_back(p);
            out.normals.push_back(n);
        }
        out.tags.push_back(x.end.tag);
    }
}

bool Solid::sameAs(const Solid& s) const {
    if (empty() || s.empty()) return empty() == s.empty();
    if (!sameRays(s)) return false;
    for (std::size_t a = 0; a < 3; ++a) {
        if (rows_[a] == s.rows_[a]) continue;
        for (std::size_t c = 0; c < rows_[a]->size(); ++c) {
            const auto &mine = (*rows_[a])[c], &other = (*s.rows_[a])[c];
            if (mine == other) continue;
            if (!std::ranges::equal(*mine, *other, [](const Ray& p, const Ray& q) {
                    return std::ranges::equal(p.begin(), p.end(), q.begin(), q.end(), [](const End& e, const End& o) { return e.at == o.at && e.normal == o.normal && e.tag == o.tag; });
                })) return false;
        }
    }
    return true;
}

} // namespace nc
