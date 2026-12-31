#include "core/relief.hpp"
#include <algorithm>
#include <atomic>
#include <map>
#include <thread>
#include <unordered_map>

namespace nc {

namespace {
constexpr double kPi = std::numbers::pi;
constexpr double kEdge = 0.25; // radians: a corner sharper than this is an edge that the tool rolls around
constexpr std::size_t idx(int i) { return static_cast<std::size_t>(i); }
double across(Point3 a, Point3 b, Point p) { return (b.x - a.x) * (p.x - a.y) - (b.y - a.y) * (p.z - a.x); } // positive on the left of a to b
} // namespace
void inParallel(int count, const std::function<void(int)>& f) {
    static thread_local bool busy = false; // what is shared already is not shared again
    const int n = busy ? 1 : std::min(count, static_cast<int>(std::max(1u, std::thread::hardware_concurrency())));
    if (n < 2) { for (int i = 0; i < count; ++i) f(i); return; }
    std::atomic<int> next{0};
    std::vector<std::thread> all;
    for (int k = 0; k < n; ++k) all.emplace_back([&] { busy = true; for (int i = next++; i < count; i = next++) f(i); });
    for (std::thread& t : all) t.join();
}

// ---- The model ------------------------------------------------------------------------------
ModelMesh ModelMesh::joined(const std::vector<std::array<Point3, 3>>& loose, const std::vector<int>& faces, double close) {
    ModelMesh m;
    struct Key { std::int64_t x, y, z; bool operator==(const Key&) const = default; };
    struct Hash { std::size_t operator()(const Key& k) const { std::uint64_t h = 0; for (const std::int64_t v : {k.x, k.y, k.z}) h = (h ^ static_cast<std::uint64_t>(v)) * 0x9E3779B97F4A7C15ull, h ^= h >> 29; return static_cast<std::size_t>(h); } };
    std::unordered_map<Key, int, Hash> known;
    const double cell = 4 * close;
    const auto node = [&](Point3 p) {
        const Key at{std::llround(p.x / cell), std::llround(p.y / cell), std::llround(p.z / cell)};
        for (int i = 0; i < 27; ++i) if (const auto f = known.find({at.x + i % 3 - 1, at.y + i / 3 % 3 - 1, at.z + i / 9 - 1}); f != known.end() && distance(m.nodes[idx(f->second)], p) <= close) return f->second;
        m.nodes.push_back(p);
        return known[at] = static_cast<int>(m.nodes.size()) - 1;
    };
    for (std::size_t i = 0; i < loose.size(); ++i) {
        const std::array<int, 3> t{node(loose[i][0]), node(loose[i][1]), node(loose[i][2])};
        if (t[0] == t[1] || t[1] == t[2] || t[2] == t[0]) continue;
        m.triangles.push_back(t);
        m.faces.push_back(i < faces.size() ? faces[i] : 0);
        m.faceCount = std::max(m.faceCount, m.faces.back() + 1);
    }
    return m;
}

// ---- The tool -------------------------------------------------------------------------------
Nose Nose::of(const Tool& t) {
    const double r = t.diameter / 2, wide = t.largest() / 2, c = std::min(t.mill.corner, r);
    switch (t.mill.form) {
    case MillForm::Ball: case MillForm::Lollipop: return {0, r, 90, r};
    case MillForm::Bull: case MillForm::Shoulder: case MillForm::HighFeed: return {r - c, c, 90, r};
    case MillForm::Slot: { const double k = std::min(c, t.mill.cut / 2); return {r - k, k, 90, r}; }
    case MillForm::Face: return {r, 0, std::clamp(t.mill.angle, 1.0, 90.0), wide};
    case MillForm::Taper: {
        const double a = std::clamp(t.mill.angle, 0.0, 80.0);
        return {std::max(0.0, r - (c >= r - 1e-9 ? c : c * std::tan((kPi / 2 - radians(a)) / 2))), c, 90 - a, wide};
    }
    default: return {wide, 0, 90, wide};
    }
}
double Nose::rise(double d) const {
    if (d <= flat) return 0;
    const double a = radians(slope), end = flat + corner * std::sin(a), k = std::min(d, end) - flat;
    const double up = corner - std::sqrt(std::max(0.0, corner * corner - k * k));
    return d <= end || slope >= 90 ? up : up + (d - end) * std::tan(a);
}
double Nose::reach(double tilt) const { return tilt <= radians(slope) + 1e-9 ? flat + corner * std::sin(tilt) : radius; }

Frame placeFrame(const Milling& m, double angle, const Machine& machine) {
    if (machine.turns()) return millFrame(m, angle);
    const double c = std::cos(radians(angle)), s = std::sin(radians(angle));
    return {{c, s, 0}, {-s, c, 0}, {0, 0, 1}, {m.centreX - c * m.centreX + s * m.centreY, m.centreY - s * m.centreX - c * m.centreY, 0}};
}
Grid Grid::over(const Box& b, double step, std::size_t most) {
    const double w = b.zMax - b.zMin, h = b.xMax - b.xMin;
    step = std::max({step, std::sqrt(w * h / static_cast<double>(most)), 1e-3});
    Grid g;
    g.step = step;
    g.nx = static_cast<int>(std::ceil(w / step)) + 5;
    g.ny = static_cast<int>(std::ceil(h / step)) + 5;
    g.x0 = (b.zMin + b.zMax - (g.nx - 1) * step) / 2 + 0.0137 * step; // no node exactly on a line that is drawn
    g.y0 = (b.xMin + b.xMax - (g.ny - 1) * step) / 2 + 0.0173 * step;
    return g;
}

// ---- The tool on the model ------------------------------------------------------------------
Relief::Relief(const ModelMesh& mesh, const Frame& f, const Nose& n, const std::vector<int>& only) : nose_(n) {
    std::vector<Point3> nodes;
    nodes.reserve(mesh.nodes.size());
    for (const Point3 p : mesh.nodes) nodes.push_back(f.local(p));
    std::vector<char> on(idx(std::max(1, mesh.faceCount)), only.empty() ? 1 : 0);
    for (const int k : only) if (k >= 0 && k < mesh.faceCount) on[idx(k)] = 1;
    struct Edge { int first{-1}, second{-1}; int a{0}, b{0}; bool sharp{true}; }; // the triangles, and the way the first one runs along it
    std::unordered_map<std::uint64_t, Edge> edges;
    std::vector<char> tried(nodes.size(), 0);
    std::vector<std::array<int, 3>> used;
    std::vector<Point3> out; // the way out of the model
    for (std::size_t i = 0; i < mesh.triangles.size(); ++i) {
        const std::array<int, 3>& t = mesh.triangles[i];
        if (!on[idx(mesh.faces[i])]) continue;
        const std::array<Point3, 3> p{nodes[idx(t[0])], nodes[idx(t[1])], nodes[idx(t[2])]};
        Point3 k = cross(p[1] - p[0], p[2] - p[0]);
        const double size = length(k);
        if (size < 1e-14) continue;
        k = k * (1 / size);
        Face one{p, k.z < 0 ? k * -1 : k, std::max({p[0].z, p[1].z, p[2].z}), mesh.faces[i], {}, {}, {}, {}, {}, {}};
        const int me = static_cast<int>(faces_.size());
        for (int e = 0; e < 3; ++e) {
            const int a = t[idx(e)], b = t[idx((e + 1) % 3)];
            const std::uint64_t key = (static_cast<std::uint64_t>(std::min(a, b)) << 32) | static_cast<std::uint32_t>(std::max(a, b));
            Edge& x = edges[key];
            if (x.first < 0) { x = {me, -1, a, b}; one.edge[idx(e)] = one.sharp[idx(e)] = one.border[idx(e)] = true; }
            else if (x.second < 0) {
                x.second = me;
                // What lies between the two faces decides if the tool can touch the edge at all, and if it is sharp.
                Face& other = faces_[idx(x.first)];
                const bool sameWay = x.a != a; // both see the outside on the same side
                const double turn = std::acos(std::clamp(dot(out[idx(x.first)], k) * (sameWay ? 1 : -1), -1.0, 1.0));
                x.sharp = one.sharp[idx(e)] = turn > kEdge;
                const Point3 far3 = p[idx((e + 2) % 3)] - p[idx(e)];
                for (std::size_t j = 0; j < 3; ++j) if (used[idx(x.first)][j] == x.a) {
                    if (sameWay && (turn < 1e-6 || dot(out[idx(x.first)], far3) > 1e-9 * length(far3))) other.edge[j] = false; // in a plane, or hollow
                    other.sharp[j] = x.sharp;
                    other.border[j] = false;
                }
            }
            if (!tried[idx(a)]) { tried[idx(a)] = 1; one.corner[idx(e)] = true; }
        }
        faces_.push_back(one);
        used.push_back(t);
        out.push_back(k);
        top_ = std::max(top_, one.top);
        for (const Point3 q : p) {
            bottom_ = bounds_ ? std::min(bottom_, q.z) : q.z;
            if (!bounds_) bounds_ = Box{q.x, q.x, q.y, q.y};
            bounds_ = Box{std::min(bounds_->zMin, q.x), std::max(bounds_->zMax, q.x), std::min(bounds_->xMin, q.y), std::max(bounds_->xMax, q.y)};
        }
    }
    if (!bounds_) return;
    std::vector<char> kind(nodes.size(), 0);
    for (const auto& [key, x] : edges) for (const int n0 : {x.a, x.b}) kind[idx(n0)] |= static_cast<char>((x.sharp ? 1 : 0) | (x.second < 0 ? 2 : 0));
    for (std::size_t i = 0; i < faces_.size(); ++i) for (std::size_t k = 0; k < 3; ++k) { faces_[i].sharpCorner[k] = kind[idx(used[i][k])] & 1; faces_[i].borderCorner[k] = kind[idx(used[i][k])] & 2; }
    // The cells that the tool can touch each face from.
    const double r = nose_.radius, w = bounds_->zMax - bounds_->zMin + 2 * r, h = bounds_->xMax - bounds_->xMin + 2 * r;
    cell_ = std::max({0.5 * r, std::sqrt(w * h / 40'000), 0.05});
    x0_ = bounds_->zMin - r - 0.01 * cell_;
    y0_ = bounds_->xMin - r - 0.01 * cell_;
    nx_ = static_cast<int>(w / cell_) + 2;
    ny_ = static_cast<int>(h / cell_) + 2;
    const auto each = [&](const Face& t, const auto& take) {
        double lx = 1e18, hx = -1e18, ly = 1e18, hy = -1e18;
        for (const Point3 q : t.p) { lx = std::min(lx, q.x); hx = std::max(hx, q.x); ly = std::min(ly, q.y); hy = std::max(hy, q.y); }
        const auto at = [&](double v, double from, int most) { return std::clamp(static_cast<int>(std::floor((v - from) / cell_)), 0, most - 1); };
        const double turn = across(t.p[0], t.p[1], {t.p[2].x, t.p[2].y}), keep = r + 0.7072 * cell_;
        for (int j = at(ly - r, y0_, ny_); j <= at(hy + r, y0_, ny_); ++j) for (int i = at(lx - r, x0_, nx_); i <= at(hx + r, x0_, nx_); ++i) {
            const Point c{x0_ + (i + 0.5) * cell_, y0_ + (j + 0.5) * cell_};
            bool near0 = true;
            for (int e = 0; near0 && e < 3; ++e) { const Point3 a = t.p[idx(e)], b = t.p[idx((e + 1) % 3)]; const double l = std::hypot(b.x - a.x, b.y - a.y); near0 = l < 1e-9 || std::abs(turn) < 1e-12 || across(a, b, c) * (turn > 0 ? 1 : -1) / l > -keep; }
            if (near0) take(idx(j * nx_ + i));
        }
    };
    // The highest first, so that a place can stop looking when the rest is lower than what it has.
    std::vector<std::uint32_t> order(faces_.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = static_cast<std::uint32_t>(i);
    std::ranges::stable_sort(order, std::greater{}, [&](std::uint32_t i) { return faces_[i].top; });
    from_.assign(idx(nx_ * ny_) + 1, 0);
    for (const Face& t : faces_) each(t, [&](std::size_t c) { ++from_[c + 1]; });
    for (std::size_t i = 1; i < from_.size(); ++i) from_[i] += from_[i - 1];
    list_.resize(from_.back());
    std::vector<std::uint32_t> next(from_.begin(), from_.end() - 1);
    for (const std::uint32_t i : order) each(faces_[i], [&](std::size_t c) { list_[next[c]++] = i; });
}

Relief::Touch Relief::touch(Point p, double over, double under) const {
    Touch best;
    best.height = over;
    const int ci = static_cast<int>(std::floor((p.z - x0_) / cell_)), cj = static_cast<int>(std::floor((p.x - y0_) / cell_));
    if (!bounds_ || ci < 0 || cj < 0 || ci >= nx_ || cj >= ny_) return best;
    const double r = nose_.radius, wall = radians(nose_.slope);
    const bool straight = nose_.corner <= 0 && nose_.slope >= 90, ball = nose_.flat <= 0 && nose_.slope >= 90;
    // How steep the end of the tool is at a distance from the axis.
    const auto steep = [&](double d) {
        const double k = d - nose_.flat;
        if (k <= 0) return 0.0;
        if (k >= nose_.corner * std::sin(wall)) return nose_.slope >= 90 ? 1e12 : std::tan(wall);
        return k / std::sqrt(std::max(1e-18, nose_.corner * nose_.corner - k * k));
    };
    const auto take = [&](Point3 at, double d, int face, bool edge, bool border) {
        const double z = at.z - nose_.rise(d);
        if (z <= best.height) return;
        const double t = std::atan(steep(d));
        best = {z, at, d > 1e-9 ? Point3{(p.z - at.x) / d * std::sin(t), (p.x - at.y) / d * std::sin(t), std::cos(t)} : Point3{0, 0, 1}, face, edge, border};
    };
    const std::size_t c = idx(cj * nx_ + ci);
    for (std::uint32_t q = from_[c]; q < from_[c + 1]; ++q) {
        const Face& t = faces_[list_[q]];
        if (t.top <= best.height) break;
        if (t.top > under) { // where the face is cut off
            std::array<Point, 3> cut;
            std::array<std::size_t, 3> side{};
            std::size_t n = 0;
            for (std::size_t k = 0; k < 3; ++k) if (const Point3 a = t.p[k], b = t.p[(k + 1) % 3]; (a.z > under) != (b.z > under)) { const Point3 c1 = lerp(a, b, (under - a.z) / (b.z - a.z)); side[n] = k; cut[n++] = {c1.x, c1.y}; }
            if (n < 2) continue; // all of it is higher
            const Point w = cut[1] - cut[0], v = p - cut[0];
            const double l = w.z * w.z + w.x * w.x;
            const double along = l < 1e-18 ? 0 : std::clamp((v.z * w.z + v.x * w.x) / l, 0.0, 1.0);
            const Point at = cut[0] + w * along;
            const bool end = along < 1e-9 || along > 1 - 1e-9; // on an edge of the face
            const std::size_t k = side[along > 0.5 ? 1 : 0];
            if (const double d = distance(p, at); d <= r) take({at.z, at.x, under}, d, t.face, end && t.sharp[k], end && t.border[k]);
        }
        if (t.n.z > 1e-9) { // on the face itself
            const double lean = std::hypot(t.n.x, t.n.y), d = lean > 1e-9 ? nose_.reach(std::atan2(lean, t.n.z)) : 0;
            const Point at = lean > 1e-9 ? Point{p.z - t.n.x / lean * d, p.x - t.n.y / lean * d} : p;
            const double turn = across(t.p[0], t.p[1], {t.p[2].x, t.p[2].y}), s = turn > 0 ? 1 : -1, slack = -1e-12;
            if (across(t.p[0], t.p[1], at) * s >= slack && across(t.p[1], t.p[2], at) * s >= slack && across(t.p[2], t.p[0], at) * s >= slack) {
                const double z = t.p[0].z - (t.n.x * (at.z - t.p[0].x) + t.n.y * (at.x - t.p[0].y)) / t.n.z, up = z - nose_.rise(d);
                if (up > best.height && z <= under) best = {up, {at.z, at.x, z}, t.n, t.face, false, false};
            }
        }
        for (std::size_t k = 0; k < 3; ++k) {
            const Point3 a = t.p[k];
            if (t.corner[k] && a.z > best.height && a.z <= under) if (const double d = std::hypot(a.x - p.z, a.y - p.x); d <= r) take(a, d, t.face, t.sharpCorner[k], t.borderCorner[k]);
            if (!t.edge[k]) continue;
            const Point3 b = t.p[(k + 1) % 3];
            if (std::max(a.z, b.z) <= best.height) continue;
            const double lx = b.x - a.x, ly = b.y - a.y, l = std::hypot(lx, ly);
            if (l < 1e-9) continue;
            const double foot = ((p.z - a.x) * lx + (p.x - a.y) * ly) / l, off = std::abs(across(a, b, p)) / l;
            if (off > r) continue;
            const double half = std::sqrt(std::max(0.0, r * r - off * off)), slope = (b.z - a.z) / l;
            double lo = std::max(-half, -foot), hi = std::min(half, l - foot); // from the place on the line that is nearest to the axis
            if (std::max(a.z, b.z) > under) { // only the part that is left of it
                if (std::min(a.z, b.z) > under) continue;
                if (slope > 0) hi = std::min(hi, (under - a.z) / slope - foot); else lo = std::max(lo, (under - a.z) / slope - foot);
            }
            if (lo > hi) continue;
            if (a.z + slope * (foot + (slope > 0 ? hi : lo)) <= best.height) continue;
            double s = 0;
            if (straight) s = slope > 0 ? hi : slope < 0 ? lo : std::clamp(0.0, lo, hi);
            else if (ball) s = std::clamp(slope * half / std::sqrt(1 + slope * slope), lo, hi);
            else { // the height is highest where the edge of the tool is as steep as the line
                const auto more = [&](double v) { const double d = std::hypot(v, off); return slope - (d > 1e-12 ? steep(d) * v / d : 0); };
                double x = lo, y = hi;
                if (more(y) >= 0) x = y; else if (more(x) <= 0) y = x;
                for (int i = 0; i < 48 && y - x > 1e-9; ++i) { const double mid = (x + y) / 2; (more(mid) > 0 ? x : y) = mid; }
                s = (x + y) / 2;
            }
            const double w = (foot + s) / l;
            const std::size_t end = w < 1e-9 ? k : (k + 1) % 3; // at an end it is what the corner is
            const bool inner = w > 1e-9 && w < 1 - 1e-9;
            take(lerp(a, b, w), std::min(r, std::hypot(s, off)), t.face, inner ? t.sharp[k] : t.sharpCorner[end], inner ? t.border[k] : t.borderCorner[end]);
        }
    }
    return best;
}
std::pair<double, double> Relief::span(Point way) const {
    std::pair out{1e18, -1e18};
    for (const Face& t : faces_) for (const Point3 q : t.p) { const double v = q.x * way.z + q.y * way.x; out = {std::min(out.first, v), std::max(out.second, v)}; }
    return out;
}
std::vector<double> Relief::heights(const Grid& g) const {
    std::vector<double> out(g.size());
    inParallel(g.ny, [&](int j) { for (int i = 0; i < g.nx; ++i) out[g.index(i, j)] = height(g.at(i, j)); });
    return out;
}
Region Relief::free(const Grid& g, const std::vector<double>& at, double z) const {
    std::vector<char> in(g.size());
    const double limit = z + 1e-4; // a level place is as high as itself
    for (std::size_t i = 0; i < in.size(); ++i) in[i] = at[i] <= limit;
    return outlineOf(g, in, [&](Point p) { return height(p) <= limit; });
}
Region Relief::above(const Grid& g, const std::vector<double>& at, double z) const {
    std::vector<char> in(g.size());
    const double limit = z + 1e-4;
    for (std::size_t i = 0; i < in.size(); ++i) in[i] = at[i] > limit;
    return outlineOf(g, in, [&](Point p) { return height(p) > limit; });
}
Region Relief::shadow() const {
    Region all;
    for (const Face& t : faces_) {
        const double turn = across(t.p[0], t.p[1], {t.p[2].x, t.p[2].y});
        if (std::abs(turn) < 1e-9) continue;
        Polyline p{{t.p[0].x, t.p[0].y}, {t.p[1].x, t.p[1].y}, {t.p[2].x, t.p[2].y}};
        if (turn < 0) std::swap(p[1], p[2]);
        all.push_back(std::move(p));
    }
    return simplified(grown(grown(unite(all, {}), 1e-3), -1e-3), 1e-3); // without the cracks between them
}
std::vector<double> Relief::flats(double least) const {
    std::map<long, std::pair<double, double>> by; // area and height, in steps of a hundredth
    for (const Face& t : faces_) if (t.n.z > 0.999999) {
        auto& [size, z] = by[std::lround(t.p[0].z * 100)];
        size += std::abs(across(t.p[0], t.p[1], {t.p[2].x, t.p[2].y})) / 2;
        z = t.p[0].z;
    }
    std::vector<double> out;
    for (auto i = by.rbegin(); i != by.rend(); ++i) if (i->second.first > least) out.push_back(i->second.second);
    return out;
}

// ---- Areas out of a grid ----------------------------------------------------------------------
Region outlineOf(const Grid& g, const std::vector<char>& given, const std::function<bool(Point)>& in, double fine) {
    std::vector<char> on = given;
    for (int i = 0; i < g.nx; ++i) on[g.index(i, 0)] = on[g.index(i, g.ny - 1)] = 0;
    for (int j = 0; j < g.ny; ++j) on[g.index(0, j)] = on[g.index(g.nx - 1, j)] = 0;
    // From a place inside towards one outside, to the last one that is inside.
    const auto last = [&](Point a, Point b) {
        if (!in) return lerp(a, b, 0.5);
        for (int i = 0; i < 40 && distance(a, b) > fine / 2; ++i) { const Point m = lerp(a, b, 0.5); (in(m) ? a : b) = m; }
        return a;
    };
    // Every border between two nodes has a number: those along X first, and then those along Y.
    const std::size_t half = g.size();
    std::unordered_map<std::size_t, std::size_t> next;
    std::vector<std::size_t> order;
    for (int j = 0; j + 1 < g.ny; ++j) for (int i = 0; i + 1 < g.nx; ++i) {
        const std::array<bool, 4> c{on[g.index(i, j)] != 0, on[g.index(i + 1, j)] != 0, on[g.index(i + 1, j + 1)] != 0, on[g.index(i, j + 1)] != 0};
        const int count = c[0] + c[1] + c[2] + c[3];
        if (count == 0 || count == 4) continue;
        const std::array<std::size_t, 4> side{g.index(i, j), half + g.index(i + 1, j), g.index(i, j + 1), half + g.index(i, j)};
        const bool two = count == 2 && c[0] == c[2], joined = two && in && in(g.at(i, j) + Point{g.step / 2, g.step / 2});
        for (std::size_t e = 0; e < 4; ++e) if (c[e] && !c[(e + 1) % 4]) { // out here, and in again at the next one, or at the one before when only a corner is inside
            std::size_t to = e;
            for (std::size_t k = 1; k < 4; ++k) { const std::size_t t = two && !joined ? (e + 4 - k) % 4 : (e + k) % 4; if (!c[t] && c[(t + 1) % 4]) { to = t; break; } }
            next[side[e]] = side[to];
            order.push_back(side[e]);
        }
    }
    const auto place = [&](std::size_t e) {
        const bool up = e >= half;
        const std::size_t k = up ? e - half : e;
        const int i = static_cast<int>(k % idx(g.nx)), j = static_cast<int>(k / idx(g.nx));
        const Point a = g.at(i, j), b = up ? g.at(i, j + 1) : g.at(i + 1, j);
        return on[k] ? last(a, b) : last(b, a);
    };
    std::vector<Polyline> rings;
    for (const std::size_t start : order) {
        Polyline p;
        for (std::size_t e = start;;) {
            const auto n = next.find(e);
            if (n == next.end()) break;
            p.push_back(place(e));
            const std::size_t to = n->second;
            next.erase(n);
            e = to;
        }
        if (p.size() > 2) rings.push_back(std::move(p));
    }
    if (in) inParallel(static_cast<int>(rings.size()), [&](int r) {
        Polyline& p = rings[idx(r)];
        const std::size_t n = p.size();
        const auto unit = [](Point d) { const double l = length(d); return l > 1e-12 ? d * (1 / l) : Point{}; };
        Polyline out;
        for (std::size_t i = 0; i < n; ++i) {
            const Point a = p[(i + n - 1) % n], b = p[i], c = p[(i + 1) % n], d = p[(i + 2) % n];
            out.push_back(b);
            const double gap = distance(b, c);
            if (gap < 2 * fine) continue;
            // A sharp corner lies where the lines on both sides of it meet.
            const Point u = unit(b - a), v = unit(d - c);
            const double k = u.z * v.x - u.x * v.z;
            if (std::abs(k) > 0.2 && distance(a, b) > 0.2 * g.step && distance(c, d) > 0.2 * g.step) {
                const double s = ((c.z - b.z) * v.x - (c.x - b.x) * v.z) / k, t = ((c.z - b.z) * u.x - (c.x - b.x) * u.z) / k;
                const Point m = b + u * s;
                const Point middle = lerp(b, c, 0.5), corner = lerp(m, middle, std::min(0.5, 2 * fine / g.step));
                // An arc that bulges inwards has no such place: past it is still inside.
                if (s > fine && t < -fine && s < 2 * g.step && t > -2 * g.step && in(corner) && !in(m + unit(m - middle) * (3 * fine))) { out.push_back(corner); continue; }
            }
            // Otherwise the line is bent until it lies on the border.
            const std::function<void(Point, Point, int)> bend = [&](Point x, Point y, int depth) {
                const Point m = lerp(x, y, 0.5), w = unit(y - x), away{w.x, -w.z}; // the outside is on the right
                const double most = 0.6 * distance(x, y);
                Point q = m;
                if (!in(m)) {
                    double by = fine;
                    while (by < most && !in(m - away * by)) by *= 2;
                    if (by >= most) return;
                    q = last(m - away * by, m);
                } else {
                    if (!in(m + away * fine)) return;
                    double by = fine;
                    while (by < most && in(m + away * by)) by *= 2;
                    if (by >= most) return;
                    q = last(m + away * (by / 2), m + away * by);
                }
                if (depth > 0) bend(x, q, depth - 1);
                out.push_back(q);
                if (depth > 0) bend(q, y, depth - 1);
            };
            bend(b, c, 3);
        }
        p = std::move(out);
    });
    return simplified(unite(rings, {}), fine / 4);
}
std::vector<char> nodesIn(const Region& r, const Grid& g) {
    std::vector<char> out(g.size(), 0);
    std::vector<std::vector<double>> at(idx(g.ny));
    for (const Polyline& l : r) for (std::size_t i = 0; i < l.size(); ++i) {
        const Point a = l[i], b = l[(i + 1) % l.size()];
        const auto row = [&](double x) { return static_cast<int>(std::floor((x - g.y0) / g.step)); };
        for (int j = std::max(0, row(std::min(a.x, b.x)) - 1); j <= std::min(g.ny - 1, row(std::max(a.x, b.x)) + 1); ++j) if (const double y = g.at(0, j).x; (a.x <= y) != (b.x <= y)) at[idx(j)].push_back(a.z + (y - a.x) / (b.x - a.x) * (b.z - a.z));
    }
    for (int j = 0; j < g.ny; ++j) {
        auto& x = at[idx(j)];
        std::ranges::sort(x);
        for (std::size_t k = 0; k + 1 < x.size(); k += 2) for (int i = std::max(0, static_cast<int>(std::ceil((x[k] - g.x0) / g.step))); i < g.nx && g.x0 + i * g.step <= x[k + 1]; ++i) out[g.index(i, j)] = 1;
    }
    return out;
}

// ---- The stock --------------------------------------------------------------------------------
std::vector<double> stockTop(const Solid& s, const Frame& f, const Grid& g) {
    std::vector<double> out(g.size(), kNothing);
    const Solid::Mesh m = s.mesh();
    const auto lay = [&](Point3 a, Point3 b, Point3 c) {
        const double turn = across(a, b, {c.x, c.y});
        if (std::abs(turn) < 1e-9) return;
        const double tolerance = -1e-6 * std::abs(turn);
        const auto from = [&](double v, double o) { return static_cast<int>(std::ceil((v - o) / g.step - 1e-6)); };
        const auto to = [&](double v, double o) { return static_cast<int>(std::floor((v - o) / g.step + 1e-6)); };
        const double s0 = turn > 0 ? 1 : -1;
        for (int j = std::max(0, from(std::min({a.y, b.y, c.y}), g.y0)); j <= std::min(g.ny - 1, to(std::max({a.y, b.y, c.y}), g.y0)); ++j)
            for (int i = std::max(0, from(std::min({a.x, b.x, c.x}), g.x0)); i <= std::min(g.nx - 1, to(std::max({a.x, b.x, c.x}), g.x0)); ++i) {
                const Point p = g.at(i, j);
                const double u = across(b, c, p) * s0, v = across(c, a, p) * s0, w = across(a, b, p) * s0;
                if (u < tolerance || v < tolerance || w < tolerance) continue;
                double& z = out[g.index(i, j)];
                z = std::max(z, (u * a.z + v * b.z + w * c.z) / std::abs(turn));
            }
    };
    for (std::size_t i = 0; i < m.faces(); ++i) {
        std::array<Point3, 4> q;
        for (std::size_t k = 0; k < 4; ++k) q[k] = f.local({m.nodes[4 * i + k][0], m.nodes[4 * i + k][1], m.nodes[4 * i + k][2]});
        lay(q[0], q[1], q[2]);
        lay(q[0], q[2], q[3]);
    }
    return out;
}
Region standing(const Grid& g, const std::vector<double>& top, double z, double more) {
    std::vector<char> in(g.size());
    for (std::size_t i = 0; i < in.size(); ++i) in[i] = top[i] > z;
    // Nothing is known between the nodes, so the border is halfway.
    const Region r = outlineOf(g, in, {}, g.step);
    return more > 0 ? simplified(grown(r, more), 0.25 * more) : r;
}
void cutTop(std::vector<double>& top, const Grid& g, const Nose& n, Point3 a, Point3 b) {
    const double r = n.radius, l = std::hypot(b.x - a.x, b.y - a.y), slope = l > 1e-9 ? (b.z - a.z) / l : 0;
    if (l < 1e-9) a.z = b.z = std::min(a.z, b.z);
    const auto range = [&](double lo, double hi, double o, int most) { return std::pair{std::max(0, static_cast<int>(std::ceil((lo - r - o) / g.step))), std::min(most - 1, static_cast<int>(std::floor((hi + r - o) / g.step)))}; };
    const auto [i0, i1] = range(std::min(a.x, b.x), std::max(a.x, b.x), g.x0, g.nx);
    const auto [j0, j1] = range(std::min(a.y, b.y), std::max(a.y, b.y), g.y0, g.ny);
    for (int j = j0; j <= j1; ++j) for (int i = i0; i <= i1; ++i) {
        double& z = top[g.index(i, j)];
        const Point p = g.at(i, j);
        double foot = 0, off = std::hypot(p.z - a.x, p.x - a.y);
        if (l > 1e-9) { foot = ((p.z - a.x) * (b.x - a.x) + (p.x - a.y) * (b.y - a.y)) / l; off = std::abs(across(a, b, p)) / l; }
        if (off > r) continue;
        const double half = std::sqrt(r * r - off * off), lo = l > 1e-9 ? std::max(-half, -foot) : 0, hi = l > 1e-9 ? std::min(half, l - foot) : 0;
        if (lo > hi || std::min(a.z, b.z) >= z) continue;
        const auto at = [&](double s) { return a.z + slope * (foot + s) + n.rise(std::min(r, std::hypot(s, off))); };
        double x = lo, y = hi; // the lowest that the end of the tool gets there
        if (std::abs(slope) < 1e-9) x = y = std::clamp(0.0, lo, hi);
        for (int k = 0; k < 24 && y - x > 1e-4; ++k) { const double u = x + (y - x) * 0.382, v = x + (y - x) * 0.618; if (at(u) < at(v)) y = v; else x = u; }
        z = std::min(z, at((x + y) / 2));
    }
}

} // namespace nc
