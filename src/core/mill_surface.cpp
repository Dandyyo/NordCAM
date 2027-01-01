// Milling over the surfaces of a model: a pattern of lines laid over it, and levels around what is steep. The tool rests on the
// whole model everywhere, so it never cuts into it, also when only some of the faces are milled.
#include "core/mill_area.hpp"
#include "core/relief.hpp"
#include <atomic>
#include <map>
#include <set>

namespace nc {
using namespace clearing;

namespace {
constexpr double kClose = 0.005;   // how far the path may lie from where it should be
constexpr double kUpright = 89.5;  // steeper than this is a wall
constexpr double kPush = 0.01;     // the tool is moved this much against a wall to see what it touches

enum class At : char { No, Slope, Edge, Yes }; // not here; only the slope is wrong; it rolls around an edge; on the surface
struct Sample { Point p; double z{kNothing}; At at{At::No}; Point touch{}; };
struct Piece {
    std::vector<Point3> line;
    int order{0};                  // pieces that follow each other are cut after each other
    bool closed{false}, level{false};
};

bool inside(const Region& r, Point p) {
    int turns = 0;
    for (const Polyline& l : r) for (std::size_t i = 0; i < l.size(); ++i) {
        const Point a = l[i], b = l[i + 1 < l.size() ? i + 1 : 0];
        if ((a.x <= p.x) != (b.x <= p.x) && a.z + (b.z - a.z) * (p.x - a.x) / (b.x - a.x) > p.z) turns += b.x > a.x ? 1 : -1;
    }
    return turns != 0;
}
double flatLength(Point3 a, Point3 b) { return std::hypot(b.x - a.x, b.y - a.y); }
Point flat(Point3 p) { return {p.x, p.y}; }
// Without the points that change the line less than this.
std::vector<Point3> thinned(const std::vector<Point3>& p, double tolerance) {
    if (p.size() < 3) return p;
    std::vector<char> keep(p.size(), 0);
    keep.front() = keep.back() = 1;
    std::vector<std::pair<std::size_t, std::size_t>> todo{{0, p.size() - 1}};
    while (!todo.empty()) {
        const auto [a, b] = todo.back();
        todo.pop_back();
        const Point3 d = p[b] - p[a];
        const double n = dot(d, d);
        double most = tolerance;
        std::size_t at = 0;
        for (std::size_t i = a + 1; i < b; ++i) {
            const double t = n < 1e-18 ? 0 : std::clamp(dot(p[i] - p[a], d) / n, 0.0, 1.0), off = distance(p[i], p[a] + d * t);
            if (off > most) { most = off; at = i; }
        }
        if (at) { keep[at] = 1; todo.push_back({a, at}); todo.push_back({at, b}); }
    }
    std::vector<Point3> out;
    for (std::size_t i = 0; i < p.size(); ++i) if (keep[i]) out.push_back(p[i]);
    return out;
}
// A closed line that starts at the place nearest to a point.
std::vector<Point3> startingAt(const std::vector<Point3>& loop, Point q) {
    std::size_t at = 1;
    double best = 1e18;
    Point3 start = loop.front();
    for (std::size_t i = 1; i < loop.size(); ++i) {
        const Point3 a = loop[i - 1], d = loop[i] - a;
        const double n = d.x * d.x + d.y * d.y, t = n < 1e-18 ? 0 : std::clamp(((q.z - a.x) * d.x + (q.x - a.y) * d.y) / n, 0.0, 1.0);
        const Point3 c = a + d * t;
        if (const double l = distance(flat(c), q); l < best) { best = l; at = i; start = c; }
    }
    std::vector<Point3> out{start};
    const auto add = [&](Point3 p) { if (distance(out.back(), p) > 1e-6) out.push_back(p); };
    for (std::size_t i = at; i < loop.size(); ++i) add(loop[i]);
    for (std::size_t i = 1; i < at; ++i) add(loop[i]);
    add(start);
    return out;
}

struct Surface {
    const Operation& op;
    const Nose nose;                // the tool itself
    const double left, r;           // the stock that is left everywhere, and the radius of the tool
    const Relief full;
    std::optional<Relief> only;     // the chosen faces
    std::optional<Region> border;   // where the centre may be
    double low{0}, high{0};         // of the tip
    // The stock, seen along the tool.
    bool known{false};
    Grid grid{};
    std::vector<double> stock{};
    double most{kNothing};
    // How high the tool has to be to pass over it with everything, on a coarse grid.
    Grid coarse{};
    std::vector<double> pass{};
    double over{0};                 // more than 0: only where the stock stands this much over the surface

    [[nodiscard]] const Relief& chosen() const { return only ? *only : full; }
    [[nodiscard]] double height(Point p) const { const double h = full.height(p); return h < -1e8 ? kNothing : h + left; }
    [[nodiscard]] bool free(Point p, double z) const { return height(p) <= z + 2e-3 && (!border || inside(*border, p)); }

    template <class F> void under(Point p, double radius, F&& f) const { // the stock under a tool
        const auto from = [&](double v, double o) { return std::max(0, static_cast<int>(std::ceil((v - radius - o) / grid.step))); };
        const auto to = [&](double v, double o, int n) { return std::min(n - 1, static_cast<int>(std::floor((v + radius - o) / grid.step))); };
        for (int j = from(p.x, grid.y0); j <= to(p.x, grid.y0, grid.ny); ++j) for (int i = from(p.z, grid.x0); i <= to(p.z, grid.x0, grid.nx); ++i)
            if (const double d = distance(grid.at(i, j), p); d <= radius) if (!f(stock[grid.index(i, j)], d)) return;
    }
    // Whether the stock reaches further than this into the tool.
    [[nodiscard]] bool sinks(Point p, double z, double by) const {
        if (!known || most <= z + by) return false;
        const Nose n = nose.thicker(-by);
        bool yes = false;
        under(p, n.radius, [&](double top, double d) { yes = top > z + by + n.rise(d); return !yes; });
        return yes;
    }
    [[nodiscard]] double onStock(Point p) const { // where the tip stands on it
        double z = kNothing;
        if (known) under(p, r, [&](double top, double d) { z = std::max(z, top - nose.rise(d)); return true; });
        return z;
    }
    [[nodiscard]] At by(double slope, double from, double to, bool edge) const { return slope < from - 0.01 || slope > to + 0.01 ? At::Slope : edge ? At::Edge : At::Yes; }

    // The tool standing on the model.
    [[nodiscard]] Sample look(Point p, double from, double to) const {
        Sample s{p};
        const Relief::Touch t = full.touch(p);
        if (t.height < -1e8) return s;
        s.z = t.height + left;
        s.touch = flat(t.at);
        if (s.z < low - 1e-3 || s.z > high + 1e-3 || (border && !inside(*border, p))) return s;
        bool edge = t.edge;
        if (only) {
            const Relief::Touch q = only->touch(p, t.height - 1e-4);
            if (q.face < 0) return s;
            edge = edge || q.border;
        }
        if (over > 0 && !sinks(p, s.z, over)) return s;
        s.at = by(degrees(std::acos(std::clamp(t.normal.z, -1.0, 1.0))), from, to, edge);
        return s;
    }
    // The tool beside a wall at one height. `out` points to the wall, and `band` is how far over the tip it can touch.
    [[nodiscard]] Sample beside(Point p, Point out, double z, double band, double from, double to) const {
        Sample s{p, z};
        const Point q = p + out * kPush;
        const Relief::Touch t = chosen().touch(q, z - left - 0.05, z - left + band);
        if (t.face < 0 || (border && !inside(*border, p))) return s;
        const double up = t.height - (z - left), slope = up > 0.1 ? 90 : degrees(std::acos(std::clamp(t.normal.z, -1.0, 1.0)));
        if (slope < 0.5) return s; // a floor that it only stands on
        if (over > 0 && !sinks(p, z, over)) return s;
        s.touch = flat(t.at);
        bool edge = t.edge || t.border;
        if (edge && up > 0.1) { // the top of a wall is an edge too, but there it touches the wall below it as well
            const Relief::Touch under = chosen().touch(q, z - left - 0.05, t.at.z - 0.05);
            edge = under.face < 0 || under.edge || under.border;
        }
        s.at = by(slope, from, to, edge);
        return s;
    }

    // A line laid on the model: the parts of it that are to be milled, and `more` past them where only the slope is wrong.
    struct Laid { std::vector<Point3> line; bool closed{false}; };
    template <class Look> [[nodiscard]] std::vector<Laid> lay(const Polyline& line, double wall, double more, bool still, Look&& at) const {
        std::vector<Laid> out;
        if (line.size() < 2) return out;
        const double step = std::clamp(r / 8, 0.1, 1.0);
        std::vector<Sample> all;
        for (std::size_t i = 1; i < line.size(); ++i) {
            const Point a = line[i - 1], b = line[i];
            const double l = distance(a, b);
            if (l < 1e-9) continue;
            const Point way = (b - a) * (1 / l);
            const auto between = [&](const auto& self, const Sample& x, const Sample& y) -> void {
                if ((x.at == At::No && y.at == At::No) || distance(x.p, y.p) < 0.004) return;
                const Sample m = at(lerp(x.p, y.p, 0.5), way);
                const auto fits = [&](const Sample& k, double t) { return k.at == x.at && std::abs(k.z - x.z - (y.z - x.z) * t) < 0.3 * kClose; };
                const bool same = x.at == y.at && fits(m, 0.5) && (distance(x.p, y.p) < 0.6 * step || fits(at(lerp(x.p, y.p, 0.27), way), 0.27));
                if (!same) self(self, x, m);
                all.push_back(m);
                if (!same) self(self, m, y);
            };
            const int n = std::max(1, static_cast<int>(std::ceil(l / step)));
            Sample last = at(a, way);
            if (all.empty()) all.push_back(last);
            for (int k = 1; k <= n; ++k) {
                const Sample next = at(k == n ? b : lerp(a, b, static_cast<double>(k) / n), way);
                between(between, last, next);
                all.push_back(next);
                last = next;
            }
        }
        // A step between two neighbours is a wall, and it ends the line when walls are not wanted.
        const auto step3 = [&](std::size_t i) { return Point3{all[i].p.z, all[i].p.x, all[i].z}; };
        const auto broken = [&](std::size_t i) { return wall < kUpright && std::abs(all[i].z - all[i - 1].z) > 0.05 && distance(all[i].p, all[i - 1].p) < 0.01; };
        const auto on = [&](std::size_t i) { return all[i].at == At::Yes || all[i].at == At::Edge; };
        struct Run { std::size_t a, b; std::vector<Point3> before{}, after{}; };
        std::vector<Run> runs;
        for (std::size_t i = 0; i < all.size(); ++i) {
            if (!on(i)) continue;
            std::size_t j = i;
            while (j + 1 < all.size() && on(j + 1) && !broken(j + 1)) ++j;
            // Around an edge only on the way to more of the surface.
            std::size_t a = i, b = j;
            const auto edge = [&](std::size_t k, std::size_t next) { return all[k].at == At::Edge || (still && distance(all[k].touch, all[next].touch) < 0.02 * distance(all[k].p, all[next].p)); };
            if (!(i == 0 && j + 1 == all.size() && closedLine(line))) {
                while (a < b && edge(a, a + 1)) ++a;
                while (b > a && edge(b, b - 1)) --b;
            }
            bool any = false;
            for (std::size_t k = a; k <= b && !any; ++k) any = all[k].at == At::Yes;
            if (any && b > a) runs.push_back({a, b});
            i = j;
        }
        if (more > 0) for (Run& run : runs) for (const bool back : {true, false}) {
            double todo = more;
            std::size_t k = back ? run.a : run.b;
            while (back ? k > 0 : k + 1 < all.size()) {
                const std::size_t n = back ? k - 1 : k + 1;
                if (all[n].at == At::No || broken(std::max(k, n))) break;
                const double l = distance(step3(k), step3(n));
                if (l > todo) { (back ? run.before : run.after).push_back(lerp(step3(k), step3(n), todo / l)); break; }
                todo -= l;
                k = n;
            }
            (back ? run.a : run.b) = k;
        }
        for (std::size_t i = 1; i < runs.size();) if (runs[i].a <= runs[i - 1].b) { runs[i - 1].b = runs[i].b; runs[i - 1].after = std::move(runs[i].after); runs.erase(runs.begin() + static_cast<std::ptrdiff_t>(i)); } else ++i;
        for (Run& run : runs) {
            std::vector<Point3> p = std::move(run.before);
            for (std::size_t i = run.a; i <= run.b; ++i) {
                // Straight up along a wall, on the side where the tool is free.
                if (i > run.a && std::abs(all[i].z - all[i - 1].z) > 0.05 && distance(all[i].p, all[i - 1].p) < 0.01) {
                    const std::size_t deep = all[i].z < all[i - 1].z ? i : i - 1;
                    p.push_back({all[deep].p.z, all[deep].p.x, std::max(all[i].z, all[i - 1].z)});
                }
                p.push_back(step3(i));
            }
            p.insert(p.end(), run.after.begin(), run.after.end());
            out.push_back({std::move(p), false});
        }
        if (closedLine(line) && !out.empty() && distance(flat(out.front().line.front()), line.front()) < 1e-6 && distance(flat(out.back().line.back()), line.front()) < 1e-6) {
            if (out.size() == 1) out[0].closed = true;
            else { // the loop started in the middle of a part
                std::vector<Point3>& p = out.back().line;
                p.insert(p.end(), out.front().line.begin() + 1, out.front().line.end());
                out.erase(out.begin());
            }
        }
        for (Laid& k : out) k.line = thinned(k.line, 0.7 * kClose);
        std::erase_if(out, [](const Laid& k) { double l = 0; for (std::size_t i = 1; i < k.line.size() && l < 0.05; ++i) l += distance(k.line[i - 1], k.line[i]); return l < 0.05; });
        return out;
    }

    // ---- The pattern on the flat parts
    [[nodiscard]] std::vector<Piece> rows(double from, double to, double more) const {
        const Milling& m = op.mill;
        const double a = radians(m.rowAngle);
        const Point u{std::cos(a), std::sin(a)}, v{-u.x, u.z};
        auto [v0, v1] = chosen().span(v);
        auto [u0, u1] = chosen().span(u);
        double first = v0 - r, last = v1 + r;
        u0 -= r; u1 += r;
        if (border) {
            double lo = 1e18, hi = -1e18, ul = 1e18, uh = -1e18;
            for (const Polyline& l : *border) for (const Point p : l) { const double s = p.z * v.z + p.x * v.x, t = p.z * u.z + p.x * u.x; lo = std::min(lo, s); hi = std::max(hi, s); ul = std::min(ul, t); uh = std::max(uh, t); }
            v0 = std::max(v0, lo); v1 = std::min(v1, hi);
            first = std::max(first, lo); last = std::min(last, hi);
            u0 = std::max(u0, ul - 1); u1 = std::min(u1, uh + 1);
        }
        if (last < first || u1 <= u0) return {};
        if (v1 < v0) v0 = v1 = std::clamp((v0 + v1) / 2, first, last);
        // From edge to edge, and on beside it where a surface leans outwards.
        const double hair = std::min(2e-3, (v1 - v0) / 4), width = v1 - v0 - 2 * hair;
        const int n = std::max(1, static_cast<int>(std::ceil(width / m.sideStep - 1e-9)));
        const double step = width > 1e-6 ? width / n : m.sideStep;
        const int before = static_cast<int>(std::floor((v0 + hair - first) / step)), after = static_cast<int>(std::floor((last - v1 + hair) / step)), count = before + n + after + 1;
        std::vector<std::vector<Laid>> found(static_cast<std::size_t>(count));
        inParallel(count, [&](int i) {
            const double t = v0 + hair + (i - before) * step;
            found[static_cast<std::size_t>(i)] = lay({u * u0 + v * t, u * u1 + v * t}, to, more, false, [&](Point p, Point) { return look(p, from, to); });
        });
        // Climb cuts one way have what is left on the right, so they begin at the far side.
        const bool turned = m.way == RoughWay::OneWay && m.climb == (tool().rotation == Rotation::Cw);
        std::vector<Piece> out;
        for (int i = 0; i < count; ++i) for (Laid& k : found[static_cast<std::size_t>(turned ? count - 1 - i : i)]) out.push_back({std::move(k.line), i, false, false});
        return out;
    }
    [[nodiscard]] std::vector<Piece> rings(double from, double to, double more) const {
        const Milling& m = op.mill;
        auto box = *chosen().bounds();
        box = {box.zMin - r, box.zMax + r, box.xMin - r, box.xMax + r};
        if (border) if (const auto b = nc::bounds(*border)) box = {std::max(box.zMin, b->zMin), std::min(box.zMax, b->zMax), std::max(box.xMin, b->xMin), std::min(box.xMax, b->xMax)};
        if (box.zMax <= box.zMin || box.xMax <= box.xMin) return {};
        const Grid g = Grid::over(box, std::clamp(r / 6, 0.15, 1.0));
        std::vector<char> in(g.size());
        const auto yes = [&](Point p) { return look(p, from, to).at == At::Yes; };
        { const Telling part(0, 0.3); inParallel(g.ny, [&](int j) { for (int i = 0; i < g.nx; ++i) in[g.index(i, j)] = yes(g.at(i, j)); }); }
        const Region all = [&] { const Telling part(0.3, 0.4); return outlineOf(g, in, yes, 0.01); }();
        const bool inwards = m.way == RoughWay::Inwards, right = m.climb == (tool().rotation == Rotation::Cw);
        std::vector<std::pair<int, Polyline>> loop;
        int deepest = 0;
        // Where a ring lies from side to side is not so exact, and it has fewer points then.
        for (Region now = simplified(grown(all, -0.03), 0.01); !now.empty();) {
            Region next;
            for (const Region& c : components(now)) {
                for (Polyline& p : loops(c)) loop.emplace_back(deepest, std::move(p));
                Region in1 = simplified(grown(c, -m.sideStep), 0.01);
                if (in1.empty()) { // what is left in the middle
                    for (Polyline& p : loops(simplified(grown(c, -m.sideStep / 2), 0.01))) loop.emplace_back(deepest + 1, std::move(p));
                    continue;
                }
                next.insert(next.end(), in1.begin(), in1.end());
            }
            now = std::move(next);
            ++deepest;
        }
        // What is left lies inside the ring on the way in, and outside it on the way out.
        std::vector<std::vector<Laid>> found(loop.size());
        const Telling rest(0.4, 1);
        inParallel(static_cast<int>(loop.size()), [&](int i) {
            Polyline& p = loop[static_cast<std::size_t>(i)].second;
            if (right == inwards) std::ranges::reverse(p);
            found[static_cast<std::size_t>(i)] = lay(p, to, more, false, [&](Point q, Point) { return look(q, from, to); });
        });
        std::vector<Piece> out;
        for (std::size_t i = 0; i < loop.size(); ++i) for (Laid& k : found[i]) out.push_back({std::move(k.line), inwards ? loop[i].first : deepest - loop[i].first, k.closed, false});
        std::ranges::stable_sort(out, {}, &Piece::order);
        return out;
    }

    // ---- Levels around the steep parts
    [[nodiscard]] std::vector<Piece> levels(double from, double to, double more) const {
        const double top = std::min(high, chosen().top() + left), dz = op.depthOfCut;
        std::vector<double> stops{top}, at;
        for (const double f : full.flats(0.5)) if (f + left < top - 0.01 && f + left > low + 0.01 && f + left < stops.back() - 0.01) stops.push_back(f + left); // all the way down to the floors
        if (low < stops.back() - 1e-6) stops.push_back(low);
        for (std::size_t i = 1; i < stops.size(); ++i) {
            const int n = std::max(1, static_cast<int>(std::ceil((stops[i - 1] - stops[i]) / dz - 1e-6)));
            for (int k = 1; k <= n; ++k) at.push_back(stops[i - 1] + (stops[i] - stops[i - 1]) * k / n);
        }
        Box box = *chosen().bounds();
        box = {box.zMin - r - 0.5, box.zMax + r + 0.5, box.xMin - r - 0.5, box.xMax + r + 0.5};
        const Grid g = Grid::over(box, std::clamp(r / 4, 0.15, 1.0));
        const std::vector<double> heights = [&] { const Telling part(0, 0.1); return full.heights(g); }();
        const bool right = op.mill.climb == (tool().rotation == Rotation::Cw);
        std::vector<std::vector<Piece>> found(at.size());
        const Telling rest(0.1, 1);
        inParallel(static_cast<int>(at.size()), [&](int i) {
            const std::size_t k = static_cast<std::size_t>(i);
            const double z = at[k], band = std::max(nose.corner, (k ? at[k - 1] : top) - z) + 0.1;
            for (const Polyline& l : loops(full.free(g, heights, z - left))) // the model is on the right of it
                for (Laid& p : lay(l, to, more, only.has_value(), [&](Point q, Point way) { return beside(q, {way.x, -way.z}, z, band, from, to); })) {
                    if (!right) std::ranges::reverse(p.line);
                    found[k].push_back({std::move(p.line), i, p.closed, true});
                }
        });
        std::vector<Piece> out;
        for (auto& f : found) for (Piece& p : f) out.push_back(std::move(p));
        return out;
    }
    [[nodiscard]] const Tool& tool() const { return tool_; }
    const Tool& tool_;
};

// Puts the pieces in order, and writes the moves.
struct Writer {
    const Surface& on;
    const Toolpath& path;
    std::vector<MillMove> moves{};
    Point3 at{};
    std::optional<Point3> way{};      // of the last cut, for the exit
    bool smallLeads{false};

    void go(MoveKind kind, Point3 p, double feed) { if (moves.empty() || distance(at, p) > 1e-9) moves.push_back({kind, p, {}, false, feed}); at = p; }
    // Down along something steep the tool is fed as it is straight down.
    void feed(Point3 p) { const double down = at.z - p.z; go(MoveKind::Feed, p, down > 1.8 * flatLength(at, p) + 1e-6 ? std::min(on.op.mill.feed, on.op.mill.plungeFeed) : on.op.mill.feed); }
    [[nodiscard]] double passes(Point a, Point b) const { // the height that is free all the way
        if (on.pass.empty()) return path.safe;
        double z = kNothing;
        const Grid& g = on.coarse;
        const int n = std::max(1, static_cast<int>(std::ceil(distance(a, b) / (0.5 * g.step))));
        for (int k = 0; k <= n; ++k) {
            const Point p = lerp(a, b, static_cast<double>(k) / n);
            const int i = static_cast<int>(std::lround((p.z - g.x0) / g.step)), j = static_cast<int>(std::lround((p.x - g.y0) / g.step));
            if (i < 0 || j < 0 || i >= g.nx || j >= g.ny) return path.safe;
            z = std::max(z, on.pass[g.index(i, j)]);
        }
        return std::min(path.safe, z + on.op.clearance);
    }
    // What this operation leaves on a wall stands beside the tool on the way up, so it is not done in a quick move.
    void out() { if (const double z = std::min(path.safe, on.onStock(flat(at)) + 0.1); z > at.z + 0.15) go(MoveKind::Feed, {at.x, at.y, z}, on.op.mill.feed); }
    void above(Point3 to) { // up, over, and down again
        const Point p = flat(to);
        if (moves.empty()) go(MoveKind::Rapid, {to.x, to.y, path.safe}, 0);
        else {
            const double z = std::max({passes(flat(at), p), at.z, to.z});
            out();
            go(MoveKind::Rapid, {at.x, at.y, z}, 0);
            if (z > path.safe - 1e-6) go(MoveKind::Rapid, {to.x, to.y, z}, 0); else go(MoveKind::Feed, {to.x, to.y, z}, on.op.mill.linkFeed);
        }
        go(MoveKind::Rapid, {at.x, at.y, std::min(at.z, std::max(on.onStock(p), to.z) + on.op.clearance)}, 0);
        go(MoveKind::Feed, to, on.op.mill.plungeFeed);
    }
    // Along the surface to the next piece, when it is near and there is no hill between. It never goes down in a hole on the way.
    [[nodiscard]] std::optional<std::vector<Point3>> across(Point3 a, Point3 b, double most) const {
        const double l = flatLength(a, b);
        if (distance(a, b) > most) return std::nullopt;
        std::vector<Point3> out{a};
        bool can = true;
        const auto place = [&](double t) {
            const Point3 c = lerp(a, b, t);
            if (on.border && !inside(*on.border, flat(c))) can = false;
            const double z = std::max(c.z, on.height(flat(c)));
            can = can && z < std::max(a.z, b.z) + 0.5 * on.r;
            return Point3{c.x, c.y, z};
        };
        const auto between = [&](const auto& self, Point3 x, Point3 y, double from, double to) -> void {
            if (!can || flatLength(x, y) < 0.004) return;
            const Point3 m = place((from + to) / 2);
            const bool same = std::abs(m.z - (x.z + y.z) / 2) < 0.3 * kClose;
            if (!same) self(self, x, m, from, (from + to) / 2);
            out.push_back(m);
            if (!same) self(self, m, y, (from + to) / 2, to);
        };
        const int n = std::max(1, static_cast<int>(std::ceil(l / 0.05))); // a hill cannot hide between two places
        for (int k = 1; k <= n && can; ++k) {
            const Point3 last = out.back(), next = k == n ? b : place(static_cast<double>(k) / n);
            between(between, last, next, static_cast<double>(k - 1) / n, static_cast<double>(k) / n);
            out.push_back(next);
        }
        if (!can) return std::nullopt;
        return thinned(out, 0.7 * kClose);
    }
    // Onto the surface on an arc that stands up, and off it.
    [[nodiscard]] std::vector<Point3> rise(const Lead& l, Point3 p, Point3 along, bool exit) const {
        const double n = std::hypot(along.x, along.y), all = length(along);
        if (!l.on || n < 0.1 * all) return {};
        const Point3 d = along * ((exit ? 1 : -1) / all), up = Point3{-d.x * d.z, -d.y * d.z, n * n / (all * all)} * (all / n);
        const double turn = std::clamp(radians(l.angle), 0.0, kPi / 2);
        for (const double k : {1.0, 0.7, 0.5, 0.35, 0.2}) {
            const double radius = l.radius * k;
            std::vector<Point3> out;
            const int steps = std::max(2, static_cast<int>(std::ceil(turn / (2 * std::acos(std::max(0.5, 1 - kClose / std::max(radius, kClose)))))));
            for (int i = 1; radius > 1e-6 && turn > 1e-6 && i <= steps; ++i) { const double a = turn * i / steps; out.push_back(p + d * (radius * std::sin(a)) + up * (radius * (1 - std::cos(a)))); }
            const auto clear = [&](Point3 q) { return on.free(flat(q), q.z); };
            bool can = std::ranges::all_of(out, clear);
            const Point3 end = out.empty() ? p : out.back(), line = (d * std::cos(turn) + up * std::sin(turn)) * (l.length * k);
            const int parts = l.length > 1e-6 ? std::max(1, static_cast<int>(std::ceil(l.length * k / std::max(0.1, on.r / 10)))) : 0;
            for (int i = 1; i <= parts && can; ++i) can = clear(end + line * (static_cast<double>(i) / parts)); // something thin can stand on the way
            if (!can) continue;
            if (parts) out.push_back(end + line);
            if (!exit) std::ranges::reverse(out);
            return out;
        }
        return {};
    }
    // The same beside a wall, at the height of the level.
    [[nodiscard]] std::optional<Profile> swing(const Lead& l, double k, Point3 p, Point3 along, bool exit) const {
        const bool wallRight = on.op.mill.climb == (on.tool().rotation == Rotation::Cw);
        Profile out = leadPath({true, l.radius * k, l.angle, l.length * k}, flat(p), flat(along), !wallRight, exit);
        const Polyline line = toPolyline(out, kFine);
        for (const Point q : samples(line, std::max(0.1, on.r / 10))) if (!on.free(q, p.z)) return std::nullopt;
        return out;
    }
    void along(const Profile& p, double z) {
        for (const Segment& s : p) {
            MillMove k{s.center ? MoveKind::Arc : MoveKind::Feed, {s.b.z, s.b.x, z}, {}, s.ccw, on.op.mill.feed};
            if (s.center) k.centre = Point3{s.center->z, s.center->x, z};
            if (distance(k.to, at) > 1e-6) moves.push_back(k);
            at = k.to;
        }
    }

    struct Ready { std::vector<Point3> line; Profile in, out; Point3 start{}; };
    // The piece from where it is best to begin, with the way in and out beside the wall.
    [[nodiscard]] Ready ready(const Piece& p, bool turned) {
        Ready k{p.line, {}, {}, {}};
        if (turned) std::ranges::reverse(k.line);
        const Lead &in = on.op.entry, &out = on.op.exit;
        const Point here = moves.empty() ? flat(k.line.front()) : flat(at);
        const auto ends = [](const std::vector<Point3>& l) { return std::pair{l[1] - l[0], l.back() - l[l.size() - 2]}; };
        if (p.closed) if (std::vector<Point3> l = startingAt(k.line, here); l.size() > 2) k.line = std::move(l);
        if (p.level && (in.on || out.on)) {
            const std::array sizes{1.0, 0.7, 0.5, 0.35, 0.2};
            bool found = false;
            if (p.closed) {
                Polyline flatLine;
                for (const Point3 q : k.line) flatLine.push_back(flat(q));
                std::vector<Point> places = samples(flatLine, std::max(0.3, on.r / 3));
                std::ranges::stable_sort(places, {}, [&](Point q) { return distance(q, here); });
                if (places.size() > 60) places.resize(60);
                for (std::size_t i = 0; i < sizes.size() && !found; ++i) for (const Point q : places) {
                    std::vector<Point3> l = startingAt(k.line, q);
                    if (l.size() < 3) continue;
                    const auto [a, b] = ends(l);
                    if (dot(a, b) < std::cos(radians(12)) * length(a) * length(b)) continue; // in a corner
                    const Point3 mean = a * (1 / length(a)) + b * (1 / length(b));
                    const auto x = in.on ? swing(in, sizes[i], l.front(), mean, false) : Profile{}, y = out.on ? swing(out, sizes[i], l.front(), mean, true) : Profile{};
                    if (!x || !y) continue;
                    k = {std::move(l), *x, *y, {}};
                    smallLeads = smallLeads || i > 0;
                    found = true;
                    break;
                }
                smallLeads = smallLeads || !found;
            } else {
                const auto [a, b] = ends(k.line);
                const auto one = [&](const Lead& l, Point3 q, Point3 d, bool exit) {
                    if (l.on) for (const double size : sizes) if (const auto x = swing(l, size, q, d, exit)) { smallLeads = smallLeads || size < 1; return *x; }
                    smallLeads = smallLeads || l.on;
                    return Profile{};
                };
                k.in = one(in, k.line.front(), a, false);
                k.out = one(out, k.line.back(), b, true);
            }
        }
        k.start = k.in.empty() ? k.line.front() : Point3{k.in.front().a.z, k.in.front().a.x, k.line.front().z};
        return k;
    }

    void write(const std::vector<Piece>& pieces) {
        if (pieces.empty()) return;
        const Milling& m = on.op.mill;
        const bool levels = pieces.front().level, flips = !levels && m.way == RoughWay::Rows;
        const double reach = levels ? std::max(2 * on.r, 4 * on.op.depthOfCut) : std::max(2.5 * m.sideStep, on.r);
        std::map<int, std::vector<std::size_t>> todo;
        for (std::size_t i = 0; i < pieces.size(); ++i) todo[pieces[i].order].push_back(i);
        // A level has to wait for the ones that are straight over it.
        std::vector<std::vector<std::size_t>> waits(pieces.size());
        std::vector<char> done(pieces.size(), 0);
        if (levels) {
            struct Marks { std::vector<Point> at; Box box; };
            std::vector<Marks> marks(pieces.size());
            const double gap = std::max(0.5, on.r / 2), close = std::max(on.r, 2 * on.op.depthOfCut) + gap;
            inParallel(static_cast<int>(pieces.size()), [&](int i) {
                Polyline l;
                for (const Point3 p : pieces[static_cast<std::size_t>(i)].line) l.push_back(flat(p));
                Marks& k = marks[static_cast<std::size_t>(i)];
                k.at = samples(l, gap);
                k.box = *nc::bounds({k.at});
            });
            inParallel(static_cast<int>(pieces.size()), [&](int n) {
                const std::size_t i = static_cast<std::size_t>(n);
                const auto up = todo.find(pieces[i].order - 1);
                if (up == todo.end()) return;
                const Box& a = marks[i].box;
                for (const std::size_t j : up->second) {
                    const Box& b = marks[j].box;
                    if (b.zMin > a.zMax + close || b.zMax < a.zMin - close || b.xMin > a.xMax + close || b.xMax < a.xMin - close) continue;
                    if (std::ranges::any_of(marks[i].at, [&](Point p) { return std::ranges::any_of(marks[j].at, [&](Point q) { return distance(p, q) < close; }); })) waits[i].push_back(j);
                }
            });
        }
        const auto away = [&](const Piece& p, bool back) { // to where it can begin
            if (moves.empty()) return 0.0;
            if (!p.closed) return flatLength(at, back ? p.line.back() : p.line.front());
            double d = 1e18;
            for (std::size_t i = 1; i < p.line.size(); ++i) {
                const Point a = flat(p.line[i - 1]), w = flat(p.line[i]) - a, q = flat(at) - a;
                const double n = w.z * w.z + w.x * w.x, t = n < 1e-18 ? 0 : std::clamp((q.z * w.z + q.x * w.x) / n, 0.0, 1.0);
                d = std::min(d, distance(q, w * t));
            }
            return d;
        };
        std::optional<int> order;
        for (std::size_t left = pieces.size(); left > 0; --left) {
            struct Try { double d; std::size_t i; bool back; };
            std::vector<Try> near0;
            if (order) for (const int k : {*order, *order + 1}) if (const auto f = todo.find(k); f != todo.end()) for (const std::size_t i : f->second) {
                if (done[i] || std::ranges::any_of(waits[i], [&](std::size_t j) { return !done[j]; })) continue;
                for (const bool back : {false, true}) if (!back || (flips && !pieces[i].closed)) if (const double d = away(pieces[i], back); d <= reach) near0.push_back({d + (k > *order ? 1e-3 : 0), i, back});
            }
            std::ranges::stable_sort(near0, {}, &Try::d);
            std::optional<std::size_t> next;
            Ready k;
            std::vector<Point3> link;
            for (const Try& t : near0) {
                Ready c = ready(pieces[t.i], t.back);
                if (auto l = across(at, c.start, 1.5 * reach)) { next = t.i; k = std::move(c); link = std::move(*l); break; }
            }
            if (!next) { // the first of the rest, where it is nearest
                while (std::ranges::all_of(todo.begin()->second, [&](std::size_t i) { return done[i]; })) todo.erase(todo.begin());
                Try best{1e18, 0, false};
                for (const std::size_t i : todo.begin()->second) if (!done[i]) for (const bool back : {false, true}) if (!back || (flips && !pieces[i].closed)) if (const double d = away(pieces[i], back); d < best.d) best = {d, i, back};
                next = best.i;
                k = ready(pieces[best.i], best.back);
                leave();
                std::vector<Point3> in;
                if (k.in.empty()) in = rise(on.op.entry, k.line.front(), k.line[1] - k.line[0], false);
                above(in.empty() ? k.start : in.front());
                for (const Point3 p : in) feed(p);
            } else for (const Point3 p : link) feed(p);
            if (pieces[*next].level) {
                const double z = k.line.front().z;
                along(k.in, z);
                feed(k.line.front());
                Polyline l;
                for (const Point3 p : k.line) l.push_back(flat(p));
                along(withArcs(l), z);
                along(k.out, z);
                way.reset();
            } else {
                for (const Point3 p : k.line) feed(p);
                way = k.line.back() - k.line[k.line.size() - 2];
            }
            done[*next] = 1;
            order = pieces[*next].order;
        }
        leave();
    }
    void leave() { // off the surface before the tool goes up
        if (way) for (const Point3 p : rise(on.op.exit, at, *way, true)) go(MoveKind::Feed, p, on.op.mill.feed);
        way.reset();
    }
};

// The largest value within a distance, in squares: a little more than the circle.
std::vector<double> spread(const Grid& g, const std::vector<double>& in, double radius) {
    const int k = static_cast<int>(std::ceil(radius / g.step));
    std::vector<double> half(in.size()), out(in.size());
    for (int j = 0; j < g.ny; ++j) for (int i = 0; i < g.nx; ++i) { double z = kNothing; for (int n = std::max(0, i - k); n <= std::min(g.nx - 1, i + k); ++n) z = std::max(z, in[g.index(n, j)]); half[g.index(i, j)] = z; }
    for (int j = 0; j < g.ny; ++j) for (int i = 0; i < g.nx; ++i) { double z = kNothing; for (int n = std::max(0, j - k); n <= std::min(g.ny - 1, j + k); ++n) z = std::max(z, half[g.index(i, n)]); out[g.index(i, j)] = z; }
    return out;
}
} // namespace

Aim aimAt(const ModelMesh& mesh, const std::vector<int>& faces, const Machine& machine) {
    if (!machine.turns() || faces.empty()) return {};
    struct Spot { Point3 at, out; double area; };
    std::vector<Spot> spots;
    const std::set<int> wanted(faces.begin(), faces.end());
    Point3 mean{};
    double all = 0;
    for (std::size_t i = 0; i < mesh.triangles.size(); ++i) {
        if (!wanted.contains(mesh.faces[i])) continue;
        const auto at = [&](std::size_t k) { return mesh.nodes[static_cast<std::size_t>(mesh.triangles[i][k])]; };
        const Point3 a = at(0), b = at(1), c = at(2), n = cross(b - a, c - a);
        const double twice = length(n);
        if (twice < 1e-9) continue;
        const Point3 out = n * (1 / twice);
        for (const auto& [u, v] : {std::pair{0.33, 0.33}, std::pair{0.1, 0.1}, std::pair{0.8, 0.1}, std::pair{0.1, 0.8}}) spots.push_back({a + (b - a) * u + (c - a) * v + out * 0.05, out, twice / 8});
        mean = mean + n * 0.5;
        all += twice / 2;
    }
    if (all <= 0) return {};
    struct Way { Aim aim; double best; };
    const auto looks = [&](const Aim& a, bool hidden) { // everything that faces the tool, and a wall for half as much
        const Frame f = millFrame(a.plane, a.angle, 0);
        const std::optional<Relief> model = hidden ? std::optional<Relief>(std::in_place, mesh, f, Nose{}) : std::nullopt;
        double sum = 0;
        for (const Spot& s : spots) {
            const double lean = dot(s.out, f.z);
            if (lean < -0.01) continue;
            if (model) { const Point3 p = f.local(s.at); if (model->height(flat(p)) > p.z + 0.02) continue; }
            sum += s.area * (1 + lean) / 2;
        }
        return sum / all;
    };
    std::vector<Way> ways{{{}, 0}};
    const double side = std::hypot(mean.x, mean.y), c = degrees(std::atan2(mean.y, mean.x));
    const bool even = length(mean) > 0.9999 * all; // one flat, which is looked straight at
    if (side > 1e-3 * all) ways.push_back({{MillPlane::Around, std::remainder(even ? c : std::round(c), 360.0)}, 0});
    if (!even || side <= 1e-3 * all) for (int a = 0; a < 360; a += 15) ways.push_back({{MillPlane::Around, std::remainder(static_cast<double>(a), 360.0)}, 0});
    for (Way& w : ways) w.best = looks(w.aim, false);
    std::ranges::stable_sort(ways, std::greater{}, &Way::best);
    // What stands in the way can only make it less, so the rest is not needed when it cannot be better.
    std::vector<Way> seen;
    double most = 0;
    for (Way& w : ways) { if (w.best < 0.99 * most) break; w.best = looks(w.aim, true); most = std::max(most, w.best); seen.push_back(w); }
    const auto round = [](const Aim& a) { return a.plane == MillPlane::Front ? 0 : std::abs(std::remainder(a.angle, 90)) < 1e-6 ? 1 : std::abs(std::remainder(a.angle, 15)) < 1e-6 ? 2 : 3; };
    const Way* out = nullptr;
    for (const Way& w : seen) if (w.best >= 0.99 * most && (!out || round(w.aim) < round(out->aim))) out = &w;
    return most > 0 && out ? out->aim : Aim{};
}

double cuspHeight(const Tool& tool, double step, bool wall) {
    const Nose n = Nose::of(tool);
    const double half = std::max(0.0, step / 2 - (wall ? 0 : n.flat));
    if (half <= 0) return 0;
    if (n.corner <= 0) return wall || n.slope >= 90 ? 0 : half * std::tan(radians(n.slope));
    return half >= n.corner ? n.corner : n.corner - std::sqrt(n.corner * n.corner - half * half);
}
double cuspStep(const Tool& tool, double cusp, bool wall) {
    const Nose n = Nose::of(tool);
    const double c = std::clamp(cusp, 0.0, n.corner);
    return 2 * ((wall ? 0 : n.flat) + std::sqrt(2 * n.corner * c - c * c));
}

std::expected<Toolpath, std::string> makeMillSurface(const Operation& op, const Tool& tool, const Reach& stock, const Machine& machine) {
    const Milling& m = op.mill;
    using enum MillForm;
    if (!tool.milling() || tool.threadMill() || tool.mill.form == Tap || tool.mill.form == Reamer || tool.mill.form == BoringHead || tool.mill.form == Chamfer || tool.mill.form == CornerRound || tool.mill.form == Dovetail) return std::unexpected("Choose a ball nose, or another milling tool that cuts with its end.");
    if (const std::string p = tool.problem(); !p.empty()) return std::unexpected(p);
    if (!op.model) return std::unexpected("Select a model, or the faces on it that are to be milled.");
    if (!stock.model || stock.model->triangles.empty()) return std::unexpected("The model of this operation is gone. Select another one and press Redo.");
    if (!m.faces.empty() && m.faceCount != stock.model->faceCount) return std::unexpected("The model has changed since the faces were selected. Select them again and press Redo.");
    if (op.clearance <= 0) return std::unexpected("The clearance must be positive.");
    if (m.count < 1) return std::unexpected("The number of places must be at least 1.");
    if (op.rpm <= 0) return std::unexpected("The spindle speed must be positive.");
    if (m.feed <= 0 || m.plungeFeed <= 0 || m.linkFeed <= 0) return std::unexpected("The feed must be positive.");
    if (const std::string p = millPlaneProblem(m, machine); !p.empty()) return std::unexpected(p);
    if (op.finishStock < 0) return std::unexpected("The stock that is left cannot be negative.");
    const bool pattern = m.surface != SurfaceWork::Levels, levels = m.surface != SurfaceWork::Pattern;
    const double r = tool.largest() / 2;
    if (pattern && (m.sideStep < 0.002 * r || m.sideStep < 0.01 || m.sideStep > 2 * r)) return std::unexpected("The stepover must be positive, and not wider than the tool.");
    if (levels && op.depthOfCut < 0.01) return std::unexpected("The height between the levels must be positive.");
    if (m.slopeFrom < 0 || m.slopeTo > 90 || m.slopeFrom >= m.slopeTo) return std::unexpected("The slopes must be between 0 and 90 degrees, and the first one less than the last.");
    if (m.surface == SurfaceWork::Both && (m.steep <= 0 || m.steep >= 90)) return std::unexpected("What counts as steep must be between 0 and 90 degrees.");
    if (m.overlap < 0) return std::unexpected("The overlap cannot be negative.");
    if (m.onlyLeft && m.leftOver < 0.01) return std::unexpected("The stock that counts as left must be at least 0.01 mm.");
    const bool typed = m.height == MillTop::Own;
    if (typed && op.depth <= 0) return std::unexpected("The depth must be positive.");

    const Nose nose = Nose::of(tool);
    const Frame f = placeFrame(m, placeAngles(m).front(), machine);
    Surface s{op, nose, op.finishStock, r, Relief(*stock.model, f, nose.thicker(op.finishStock)), std::nullopt, std::nullopt, 0, 0, false, {}, {}, kNothing, {}, {}, 0, tool};
    if (!m.faces.empty()) s.only.emplace(*stock.model, f, nose.thicker(op.finishStock), m.faces);
    if (!s.chosen().bounds()) return std::unexpected("Select a model, or the faces on it that are to be milled.");
    s.high = typed ? m.top : s.chosen().top() + op.finishStock;
    s.low = typed ? m.top - op.depth : s.chosen().bottom() - nose.corner;
    if (!m.shapes.empty()) {
        Region drawn;
        for (const Profile& p : m.shapes) {
            if (!isClosed(p, 1e-3)) return std::unexpected("The shape around the work has to be closed.");
            Polyline l = toPolyline(p, kFine);
            l.pop_back();
            drawn.push_back(std::move(l));
        }
        s.border = grown(normalized(drawn), m.border == BorderAt::Inside ? -r : m.border == BorderAt::Past ? r : 1e-3);
        if (s.border->empty()) return std::unexpected("There is no room for the tool inside the shape.");
    }

    Toolpath path;
    path.safe = std::max({highest(stock, m), s.full.top()}) + op.clearance;
    const double ready = levels ? 0.06 : 0.25, around = !levels ? ready : pattern ? 0.72 : 0.82; // of the time, as it was measured
    if (stock.solid && !stock.solid->empty()) {
        const Telling part(0, ready);
        // As far around as the holder reaches, so that it does not hit anything on the way over.
        double wide = r;
        struct Ring { double r, z; };
        std::vector<Ring> behind;
        for (const Polyline& p : holderProfiles(tool)) for (std::size_t i = 1; i < p.size(); ++i) if (const double w = std::max(p[i - 1].x, p[i].x); w > 1e-6) { behind.push_back({w, std::min(p[i - 1].z, p[i].z)}); wide = std::max(wide, w); }
        Box box = *s.chosen().bounds();
        const double more = r + wide + 4;
        box = {box.zMin - more, box.zMax + more, box.xMin - more, box.xMax + more};
        s.grid = Grid::over(box, std::clamp(stock.solid->step() / 2, 0.15, 1.0));
        s.stock = stockTop(*stock.solid, f, s.grid);
        const std::vector<double> places = placeAngles(m);
        for (std::size_t k = 1; k < places.size(); ++k) { // the same moves are made at every place, so the highest of them counts
            const std::vector<double> there = stockTop(*stock.solid, placeFrame(m, places[k], machine), s.grid);
            for (std::size_t i = 0; i < there.size(); ++i) s.stock[i] = std::max(s.stock[i], there[i]);
        }
        s.known = true;
        for (const double z : s.stock) s.most = std::max(s.most, z);
        s.over = m.onlyLeft ? m.leftOver : 0;
        s.coarse = Grid::over(box, 1.0, 40'000);
        std::vector<double> top(s.coarse.size(), kNothing);
        for (int j = 0; j < s.grid.ny; ++j) for (int i = 0; i < s.grid.nx; ++i) {
            const Point p = s.grid.at(i, j);
            const int a = static_cast<int>(std::lround((p.z - s.coarse.x0) / s.coarse.step)), b = static_cast<int>(std::lround((p.x - s.coarse.y0) / s.coarse.step));
            if (a >= 0 && b >= 0 && a < s.coarse.nx && b < s.coarse.ny) { double& z = top[s.coarse.index(a, b)]; z = std::max(z, s.stock[s.grid.index(i, j)]); }
        }
        s.pass = spread(s.coarse, top, r + s.coarse.step);
        for (const Ring& k : behind) { const auto near0 = spread(s.coarse, top, k.r + s.coarse.step); for (std::size_t i = 0; i < near0.size(); ++i) s.pass[i] = std::max(s.pass[i], near0[i] - k.z); }
    }

    const bool both = m.surface == SurfaceWork::Both;
    std::vector<Piece> steep, rest;
    if (levels && (!both || m.steep < m.slopeTo)) { const Telling part(ready, around); steep = s.levels(both ? std::max(m.steep, m.slopeFrom) : m.slopeFrom, m.slopeTo, both ? m.overlap : 0); }
    if (pattern && (!both || m.steep > m.slopeFrom)) {
        const double to = both ? std::min(m.steep, m.slopeTo) : m.slopeTo, more = both ? m.overlap : 0;
        const Telling part(around, 0.85);
        rest = m.way == RoughWay::Rings || m.way == RoughWay::Inwards ? s.rings(m.slopeFrom, to, more) : s.rows(m.slopeFrom, to, more);
    }
    if (steep.empty() && rest.empty()) return std::unexpected(m.onlyLeft ? "There is no stock left on these surfaces that this tool can reach." : "The tool cannot reach any of these surfaces. Check the faces, the slopes, the heights and the shape around them.");
    // Cuts that only go through air are left out, such as those along the outside of a bar that is turned. When all of them do, they are wanted.
    if (s.known && !m.onlyLeft) {
        const Telling part(0.85, 0.95);
        std::vector<char> meets(steep.size() + rest.size(), 0);
        const auto piece = [&](std::size_t i) -> const Piece& { return i < steep.size() ? steep[i] : rest[i - steep.size()]; };
        inParallel(static_cast<int>(meets.size()), [&](int i) {
            const std::vector<Point3>& l = piece(static_cast<std::size_t>(i)).line;
            for (std::size_t k = 1; k < l.size(); ++k) {
                const int n = std::max(1, static_cast<int>(std::ceil(distance(l[k - 1], l[k]) / (r / 3))));
                for (int j = 0; j <= n; ++j) { const Point3 p = lerp(l[k - 1], l[k], static_cast<double>(j) / n); if (s.sinks(flat(p), p.z, 0.02)) { meets[static_cast<std::size_t>(i)] = 1; return; } }
            }
        });
        if (std::ranges::find(meets, 1) != meets.end()) {
            std::size_t i = 0;
            std::erase_if(steep, [&](const Piece&) { return !meets[i++]; });
            std::erase_if(rest, [&](const Piece&) { return !meets[i++]; });
        }
    }
    const Telling last(0.95, 1);
    Writer w{s, path};
    w.write(steep);
    w.write(rest);
    w.out();
    w.go(MoveKind::Rapid, {w.at.x, w.at.y, path.safe}, 0);

    path.retract = path.safe;
    path.bottom = path.safe;
    for (const MillMove& k : w.moves) path.bottom = std::min(path.bottom, k.to.z);
    if (nose.corner <= 0 && nose.slope >= 90) path.notes.emplace_back("A tool with a sharp corner leaves steps where the surface leans. A ball nose or a corner radius makes it smoother.");
    if (w.smallLeads) path.notes.emplace_back("There is no room for the whole entry or exit along a part of the wall, so it is smaller or left out there.");
    // Much more stock than a finishing cut takes.
    std::vector<Point3> cuts;
    for (const auto* all : {&steep, &rest}) for (const Piece& p : *all) cuts.insert(cuts.end(), p.line.begin(), p.line.end());
    const std::size_t every = 1 + cuts.size() / 4000;
    std::atomic<int> deep{0}, wrong{0};
    inParallel(static_cast<int>(cuts.size() / every), [&](int i) { const Point3 p = cuts[static_cast<std::size_t>(i) * every]; if (s.sinks(flat(p), p.z, r / 2)) ++deep; });
    if (deep > 0) path.warnings.emplace_back("The stock stands more than half the radius of the tool over the surface in some places. Rough it first.");
    // The path is made for the first place, so the model has to be the same at the others.
    const std::vector<double> angles = placeAngles(m);
    for (std::size_t k = 1; k < angles.size() && !wrong; ++k) {
        const Relief there(*stock.model, placeFrame(m, angles[k], machine), nose.thicker(op.finishStock - 0.03));
        inParallel(static_cast<int>(cuts.size() / every), [&](int i) { const Point3 p = cuts[static_cast<std::size_t>(i) * every]; if (there.height(flat(p)) + op.finishStock - 0.03 > p.z) ++wrong; });
    }
    if (wrong > 0) path.warnings.emplace_back("The model is not the same at all the places, and the tool cuts into it at some of them.");
    finishMillPath(path, op, std::move(w.moves), machine);
    return path;
}

} // namespace nc
