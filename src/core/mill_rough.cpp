// Clearing an area: pockets with islands, open sides, the material around a shape, and flats. The tool is moved by
// its centre inside the area where it fits, in rings or in rows, one depth at a time.
#include "core/milling.hpp"
#include "core/offset.hpp"
#include <algorithm>
#include <functional>

namespace nc {
namespace {
constexpr double kPi = std::numbers::pi;
constexpr double kFine = 0.002; // for arcs that become short lines on the way

double lengthOf(const Polyline& p) { double l = 0; for (std::size_t i = 1; i < p.size(); ++i) l += distance(p[i - 1], p[i]); return l; }
bool closedLine(const Polyline& p) { return p.size() > 3 && distance(p.front(), p.back()) < 1e-4; }
std::vector<Polyline> loops(const Region& r) { std::vector<Polyline> out = r; for (Polyline& p : out) if (!p.empty()) p.push_back(p.front()); return out; }
// Cutting a loop apart leaves a joint where the loop happened to start.
std::vector<Polyline> joined(std::vector<Polyline> in) {
    for (bool again = true; again;) {
        again = false;
        for (std::size_t i = 0; i < in.size() && !again; ++i) for (std::size_t j = 0; j < in.size() && !again; ++j) if (i != j && distance(in[i].back(), in[j].front()) < 1e-4) {
            in[i].insert(in[i].end(), in[j].begin() + 1, in[j].end());
            in.erase(in.begin() + static_cast<std::ptrdiff_t>(j));
            again = true;
        }
    }
    return in;
}
// The area just outside an open side, where the tool may go.
Region outward(const std::vector<Polyline>& sides, double d) {
    Region parts;
    for (const Polyline& p : sides) {
        std::vector<Point> n;
        for (std::size_t i = 1; i < p.size(); ++i) { const Point w = p[i] - p[i - 1]; n.push_back(Point{w.x, -w.z} * (d / std::max(1e-12, length(w)))); }
        for (std::size_t i = 1; i < p.size(); ++i) parts.push_back({p[i - 1], p[i - 1] + n[i - 1], p[i] + n[i - 1], p[i]});
        const auto corner = [&](Point at, Point a, Point b) { // the wedge between two of them
            const double turn = std::atan2(a.z * b.x - a.x * b.z, a.z * b.z + a.x * b.x);
            if (turn < 1e-6) return;
            Polyline w{at};
            const int k = std::max(1, static_cast<int>(std::ceil(turn / radians(5))));
            for (int i = 0; i <= k; ++i) { const double t = turn * i / k; w.push_back(at + Point{a.z * std::cos(t) - a.x * std::sin(t), a.z * std::sin(t) + a.x * std::cos(t)}); }
            parts.push_back(std::move(w));
        };
        for (std::size_t i = 1; i < n.size(); ++i) corner(p[i], n[i - 1], n[i]);
        if (closedLine(p)) corner(p.front(), n.back(), n.front());
    }
    for (Polyline& p : parts) if (area({p}) < 0) std::ranges::reverse(p);
    return unite(parts, {});
}
std::vector<Region> components(const Region& r) {
    std::vector<Region> out;
    for (const Polyline& p : r) if (area({p}) > 0) out.push_back({p});
    for (const Polyline& p : r) if (area({p}) <= 0) {
        Region* best = nullptr;
        for (Region& o : out) if (std::ranges::any_of(p, [&](Point q) { return strictlyInside({o[0]}, q); }) && (!best || area({o[0]}) < area({(*best)[0]}))) best = &o;
        if (best) best->push_back(p);
    }
    return out;
}
std::vector<Point> samples(const Polyline& p, double step) {
    std::vector<Point> out;
    for (std::size_t i = 1; i < p.size(); ++i) {
        const int n = std::max(1, static_cast<int>(std::ceil(distance(p[i - 1], p[i]) / step)));
        for (int k = 0; k < n; ++k) out.push_back(lerp(p[i - 1], p[i], static_cast<double>(k) / n));
    }
    if (!p.empty()) out.push_back(p.back());
    return out;
}
// A loop that starts at the place nearest to a point.
Polyline from(const Polyline& loop, Point q) {
    std::size_t at = 1;
    double best = 1e18;
    Point start = loop.front();
    for (std::size_t i = 1; i < loop.size(); ++i) {
        const Point d = loop[i] - loop[i - 1];
        const double n = d.z * d.z + d.x * d.x, t = n < 1e-18 ? 0 : std::clamp(((q.z - loop[i - 1].z) * d.z + (q.x - loop[i - 1].x) * d.x) / n, 0.0, 1.0);
        const Point c = lerp(loop[i - 1], loop[i], t);
        if (distance(c, q) < best) { best = distance(c, q); at = i; start = c; }
    }
    Polyline out{start};
    out.insert(out.end(), loop.begin() + static_cast<std::ptrdiff_t>(at), loop.end());
    out.insert(out.end(), loop.begin() + 1, loop.begin() + static_cast<std::ptrdiff_t>(at));
    out.push_back(start);
    return out;
}

enum class Enter { Link, Free, Spiral, Ramp, Straight };
struct Step { Polyline line; Enter enter{Enter::Link}; Point at{}; double ring{0}; }; // `at` is where it goes down, or the centre of the spiral

struct Planner {
    const Operation& op;
    const Tool& tool;
    double r, flat, stepover, margin; // the radius of the wall and of the flat bottom
    Region part, stock;               // what is to be cleared, and the stock at this height
    std::vector<Polyline> openSides;
    bool whole{false};                // every side is open

    std::vector<Polyline> walls{};
    Region allowed{}, centres{};      // where the centre may be, without and with the walls
    bool air{false};
    Region solid{}, dirty{};          // what is left for the full radius, and for the flat of the bottom
    std::optional<Region> rest{};
    std::vector<Step> steps{};
    std::optional<Point> at{};

    struct Room { std::vector<Polyline> walls; Region allowed; bool air; };
    [[nodiscard]] Room room(double radius) const {
        Room out{{}, part, false};
        std::vector<Polyline> sides = loops(part), open;
        if (whole) open = sides, sides.clear();
        else {
            const auto split = [&](const Region& by, bool openInside) {
                const auto more = clipped(sides, by, openInside);
                open.insert(open.end(), more.begin(), more.end());
                sides = clipped(sides, by, !openInside);
            };
            if (op.mill.openEdges || op.mill.area == RoughArea::Outside) split(grown(stock, -0.1), false);
            if (!openSides.empty()) split(strip(openSides, 0.03), true);
        }
        std::erase_if(open, [](const Polyline& p) { return lengthOf(p) < 0.1; });
        open = joined(std::move(open));
        out.walls = joined(std::move(sides));
        out.air = !open.empty();
        // The stock may go on a little past an open side, and the tool has to stand clear of it.
        double far_ = radius + margin;
        if (out.air && !whole) for (const Region clear = grown(stock, radius + 0.15); far_ < 4 * radius + margin; far_ += 0.25 * radius) if (area(subtract(outward(open, far_), clear)) > 0.1 * radius) break;
        if (far_ >= 4 * radius + margin) far_ = radius + margin;
        // Past the end of a wall the stock stands on behind it, so the tool goes straight out and not around the corner.
        if (out.air) for (Polyline& w : out.walls) if (!closedLine(w) && w.size() > 1) {
            const double more = far_ + radius + 1;
            const auto past = [&](Point end, Point before) { const Point d = (end - before) * (1 / std::max(1e-12, distance(end, before))); return strictlyInside(part, end + d * 0.3) ? end : end + d * more; };
            const Point a = past(w.front(), w[1]), b = past(w.back(), w[w.size() - 2]);
            w.insert(w.begin(), a);
            w.push_back(b);
        }
        if (out.air) out.allowed = intersect(unite(part, outward(open, far_)), grown(stock, radius + margin));
        return out;
    }
    [[nodiscard]] Region centresFor(const Room& k, double d) const { return k.walls.empty() ? k.allowed : subtract(k.allowed, strip(k.walls, d)); }
    [[nodiscard]] bool straight(Point a, Point b) const { return distance(a, b) < 1e-6 || clipped({{a, b}}, reachable, false).empty(); }
    Region reachable{};               // the centres, and a hair more

    [[nodiscard]] bool forward() const { return op.mill.climb == (tool.rotation == Rotation::Cw); } // with what is left on the right

    void go(Polyline line, bool canTurn) {
        if (line.size() < 2 || lengthOf(line) < 0.02) return;
        const Region mine = strip({line}, r);
        if (area(intersect(intersect(mine, solid), part)) < 0.02) return; // only air
        const bool closed = closedLine(line);
        const Region blocked = grown(solid, r + 0.1);
        const auto open = [&](Point p) { return !strictlyInside(blocked, p); };
        const Milling& m = op.mill;
        Step s;
        if (canTurn && at && distance(*at, line.back()) < distance(*at, line.front())) std::ranges::reverse(line);
        if (closed && at) line = from(line, *at);
        if (at && distance(*at, line.front()) < 3 * 2 * r && straight(*at, line.front())) { s.enter = Enter::Link; }
        else if (!enterAt(s, line, closed, open, blocked, m)) s.enter = Enter::Straight, s.at = line.front();
        s.line = std::move(line);
        at = s.line.back();
        if (s.enter == Enter::Spiral) solid = subtract(solid, grown({circle(s.at, s.ring + r)}, 0));
        if (s.enter != Enter::Link) { const Region way = strip({{s.at, s.line.front()}}, r); solid = subtract(solid, way); }
        solid = subtract(solid, mine);
        dirty = subtract(dirty, strip({s.line}, flat));
        steps.push_back(std::move(s));
    }
    static Polyline circle(Point c, double radius) { Polyline p; for (int i = 0; i < 90; ++i) { const double a = 2 * kPi * i / 90; p.push_back(c + Point{radius * std::cos(a), radius * std::sin(a)}); } return p; }

    bool enterAt(Step& s, Polyline& line, bool closed, const std::function<bool(Point)>& open, const Region& blocked, const Milling& m) const {
        const Point near0 = at.value_or(line.front());
        if (m.entry == RoughEntry::Hole) {
            const Point h{m.holeX, m.holeY};
            if (closed) line = from(line, h);
            if (straight(h, line.front())) { s.enter = Enter::Straight; s.at = h; return true; }
        }
        // Where the tool can stand in the open.
        if (open(line.front())) { s.enter = Enter::Free; s.at = line.front(); return true; }
        const auto nearest = [&](std::vector<Point> from, Point to, const auto& good) -> std::optional<Point> {
            std::ranges::sort(from, {}, [&](Point p) { return distance(p, to); });
            for (const Point p : from) if (good(p)) return p;
            return std::nullopt;
        };
        if (closed) if (const auto p = nearest(samples(line, r / 2), near0, open)) { line = from(line, *p); s.enter = Enter::Free; s.at = line.front(); return true; }
        if (m.entry != RoughEntry::Hole) { // or go to it from the open
            std::vector<Point> free;
            const auto near = [&](Point q, Point p) { return (air || distance(q, p) < 8 * r) && straight(q, p); };
            for (const Region& g : {centres, grown(centres, -0.3)}) for (const Polyline& l : clipped(loops(g), blocked, false)) { const auto more = samples(l, r / 2); free.insert(free.end(), more.begin(), more.end()); }
            if (closed) if (const auto p = nearest(free, near0, [&](Point q) { return near(q, from(line, q).front()); })) { line = from(line, *p); s.enter = Enter::Free; s.at = *p; return true; }
            if (const auto p = nearest(free, line.front(), [&](Point q) { return near(q, line.front()); })) { s.enter = Enter::Free; s.at = *p; return true; }
        }
        if (m.entry == RoughEntry::Straight) return false;
        if (m.entry != RoughEntry::Ramp) {
            const double d = 2 * r, normal = m.spiralDiameter > 0 ? m.spiralDiameter / 2 : tool.mill.centre ? 0.3 * d : 0.48 * d;
            for (const double k : {1.0, 0.8, 0.6, 0.4}) {
                if (k < 0.7 && !tool.mill.centre) break; // it would leave a core
                const double ring = normal * k;
                const Region places = grown(centres, -ring);
                if (places.empty()) continue;
                std::vector<Point> all;
                if (strictlyInside(places, line.front())) all.push_back(line.front());
                for (const Polyline& l : loops(places)) { const auto more = samples(l, r); all.insert(all.end(), more.begin(), more.end()); }
                const auto p = nearest(all, line.front(), [&](Point q) { return straight(q, closed ? from(line, q).front() : line.front()); });
                if (!p) continue;
                if (closed) line = from(line, *p);
                s.enter = Enter::Spiral; s.at = *p; s.ring = ring;
                return true;
            }
        }
        if (lengthOf(line) > r / 2) { s.enter = Enter::Ramp; s.at = line.front(); return true; }
        return false;
    }

    // The lines around a piece of the area, without the parts that only follow an open side.
    [[nodiscard]] std::vector<Polyline> around(const Region& piece, bool turned) const {
        std::vector<Polyline> out = loops(piece);
        if (air && !whole) out = joined(clipped(out, grown(allowed, -0.02)));
        if (rest) out = joined(clipped(out, grown(*rest, r - 0.05)));
        if (turned) for (Polyline& p : out) std::ranges::reverse(p);
        return out;
    }
    void tidy(const Region& piece) { // ridges and corners between rings that are far apart
        const Region left = grown(grown(intersect(piece, rest ? intersect(dirty, *rest) : dirty), -0.02), 0.02);
        if (area(left) < 0.02) return;
        for (const Region& k : components(left)) for (Polyline& p : loops({k[0]})) for (Polyline& q : clipped({p}, reachable)) go(std::move(q), true);
    }
    void rings(bool inwards) {
        struct Node { Region piece; std::vector<std::size_t> inner; };
        std::vector<std::vector<Node>> level;
        for (int k = 0; k < 5000; ++k) {
            const Region now = whole ? grown(part, flat - stepover * (k + 1)) : centresFor({walls, allowed, air}, r + op.finishStock + stepover * k);
            std::vector<Node> nodes;
            for (Region& c : components(now)) if (area(c) > 1e-4) nodes.push_back({std::move(c), {}});
            if (nodes.empty() && k == 0 && whole) nodes.push_back({part, {}}); // narrower than the tool
            if (nodes.empty()) break;
            if (k) for (std::size_t i = 0; i < nodes.size(); ++i) for (Node& up : level.back()) if (area(intersect(nodes[i].piece, up.piece)) > 0.5 * area(nodes[i].piece)) { up.inner.push_back(i); break; }
            level.push_back(std::move(nodes));
        }
        const std::function<void(std::size_t, std::size_t)> run = [&](std::size_t k, std::size_t i) {
            const Node& n = level[k][i];
            // What is left lies outside the ring on the way out, and inside it on the way in.
            const auto cut = [&] { for (Polyline& p : around(n.piece, forward() == (inwards && (k > 0 || whole)))) go(std::move(p), false); };
            if (inwards) cut();
            std::vector<std::size_t> todo = n.inner;
            while (!todo.empty()) { // the nearest one first
                const auto next = std::ranges::min_element(todo, {}, [&](std::size_t j) { double d = 0; if (at) { d = 1e18; for (const Point p : level[k + 1][j].piece[0]) d = std::min(d, distance(p, *at)); } return d; });
                const std::size_t j = *next;
                todo.erase(next);
                run(k + 1, j);
            }
            if (!inwards) cut();
            tidy(n.piece);
        };
        if (!level.empty()) for (std::size_t i = 0; i < level[0].size(); ++i) run(0, i);
    }
    void rows(bool oneWay) {
        const double a = radians(op.mill.rowAngle);
        const Point u{std::cos(a), std::sin(a)}, v{-u.x, u.z};
        const auto span = [&](const Region& g, Point way) { double lo = 1e18, hi = -1e18; for (const Polyline& l : g) for (const Point p : l) { const double t = p.z * way.z + p.x * way.x; lo = std::min(lo, t); hi = std::max(hi, t); } return std::pair{lo, hi}; };
        const Region work = rest ? *rest : intersect(part, stock);
        if (work.empty()) return;
        const auto [c0, c1] = span(centres, v);
        const auto [m0, m1] = span(work, v);
        const auto [u0, u1] = span(centres, u);
        const bool down = oneWay && forward(); // the material is on the right of the way it goes
        double lo = std::max(c0 + 2e-3, down ? m0 + 0.98 * flat : m0 - flat + stepover), hi = std::min(c1 - 2e-3, down ? m1 + flat - stepover : m1 - 0.98 * flat);
        if (hi < lo) lo = hi = std::clamp((m0 + m1) / 2, c0 + 2e-3, std::max(c0 + 2e-3, c1 - 2e-3));
        const int n = static_cast<int>(std::ceil((hi - lo) / stepover - 1e-9));
        std::vector<std::vector<Polyline>> all;
        for (int i = 0; i <= n; ++i) {
            const double t = n ? (down ? hi - (hi - lo) * i / n : lo + (hi - lo) * i / n) : lo;
            auto pieces = clipped({{u * (u0 - 1) + v * t, u * (u1 + 1) + v * t}}, centres);
            if (rest) pieces = clipped(pieces, grown(*rest, r - 0.05));
            std::ranges::sort(pieces, {}, [&](const Polyline& p) { return p[0].z * u.z + p[0].x * u.x; });
            all.push_back(std::move(pieces));
        }
        if (oneWay) { for (auto& row : all) for (Polyline& p : row) { at.reset(); go(std::move(p), false); } }
        else for (std::size_t i = 0; i < all.size(); ++i) while (!all[i].empty()) {
            // On through the rows that follow, for as long as they can be reached.
            Polyline p = std::move(all[i].front());
            all[i].erase(all[i].begin());
            if (i % 2) std::ranges::reverse(p);
            go(std::move(p), false);
            for (std::size_t j = i + 1; j < all.size() && at; ++j) {
                const auto k = std::ranges::find_if(all[j], [&](const Polyline& q) { return straight(*at, q.front()) || straight(*at, q.back()); });
                if (k == all[j].end()) break;
                Polyline q = std::move(*k);
                all[j].erase(k);
                go(std::move(q), true);
            }
        }
        if (oneWay) at.reset();
        if (!walls.empty()) for (Polyline& p : around(centres, !forward())) go(std::move(p), false);
        tidy(centres);
    }
    void plan() {
        margin = std::max(0.2, op.mill.overlap);
        Room k = room(r);
        if (op.mill.before > 0) {
            Planner big = *this;
            big.r = op.mill.before / 2;
            const Region was = big.centresFor(big.room(big.r), big.r + op.mill.beforeStock);
            const Region left = subtract(intersect(part, stock), grown(was, big.r));
            // Without the slivers that only come from the short lines of the arcs, and without the wall stock of this one.
            Region here = grown(grown(left, -0.03), 0.03);
            if (op.finishStock > 0 && !k.walls.empty()) here = subtract(here, strip(k.walls, op.finishStock));
            rest = std::move(here);
        }
        walls = std::move(k.walls);
        allowed = std::move(k.allowed);
        air = k.air;
        centres = centresFor({walls, allowed, air}, r + op.finishStock);
        reachable = grown(centres, 0.01);
        solid = dirty = stock;
        if (rest) solid = dirty = unite(subtract(stock, part), unite(*rest, op.finishStock > 0 && !walls.empty() ? intersect(strip(walls, op.finishStock), part) : Region{}));
        if (centres.empty() || (rest && rest->empty())) return;
        using enum RoughWay;
        const RoughWay w = op.mill.way;
        if (w == Rows || w == OneWay) rows(w == OneWay); else rings(whole || (w == Inwards && !air));
    }
};
} // namespace

Region stockOutline(const Reach& s, const Milling& m, double height, bool turns) {
    Polyline seen;
    if (s.block) seen = {{s.block->x0, s.block->y0}, {s.block->x1, s.block->y0}, {s.block->x1, s.block->y1}, {s.block->x0, s.block->y1}};
    else seen = grown({{{-1e-3, -1e-3}, {1e-3, -1e-3}, {1e-3, 1e-3}, {-1e-3, 1e-3}}}, s.radius)[0];
    Region out;
    double side = 0;
    for (int i = 0; i < (s.block || !turns ? m.count : 1); ++i) {
        const double a = radians(m.angle + m.shapeAngle + i * m.stepAngle()), c = std::cos(a), d = std::sin(a);
        const Point o = turns ? Point{} : Point{m.centreX, m.centreY};
        Polyline p;
        for (const Point q : seen) p.push_back(Point{c * (q.z - o.z) + d * (q.x - o.x), -d * (q.z - o.z) + c * (q.x - o.x)} + o);
        if (m.plane == MillPlane::Front) { out = unite(out, {p}); continue; }
        if (const auto b = bounds(intersect({p}, rectangle({std::max(height, 0.0), 1e5, -1e5, 1e5})))) side = std::max({side, -b->xMin, b->xMax});
    }
    if (m.plane == MillPlane::Around && side > 0) out = rectangle({-s.front, -s.back, -side, side});
    return out;
}

std::expected<Toolpath, std::string> makeMillRough(const Operation& op, const Tool& tool, const Reach& stock, const Machine& machine) {
    const Milling& m = op.mill;
    using enum MillForm;
    if (!tool.milling() || tool.threadMill() || tool.mill.form == Tap || tool.mill.form == Reamer || tool.mill.form == BoringHead || tool.mill.form == Chamfer || tool.mill.form == CornerRound || tool.mill.form == Dovetail) return std::unexpected("Choose a milling tool that cuts with its side and its end.");
    if (const std::string p = tool.problem(); !p.empty()) return std::unexpected(p);
    if (m.shapes.empty() && m.area != RoughArea::Face) return std::unexpected("Select the shape to machine.");
    if (op.clearance <= 0) return std::unexpected("The clearance must be positive.");
    if (m.count < 1) return std::unexpected("The number of places must be at least 1.");
    if (op.rpm <= 0) return std::unexpected("The spindle speed must be positive.");
    if (m.feed <= 0 || m.plungeFeed <= 0) return std::unexpected("The feed must be positive.");
    if (m.plane == MillPlane::Around && !machine.turns()) return std::unexpected("This machine has no C axis, so it cannot mill around the part.");
    if (op.depth - m.floorStock <= 0) return std::unexpected("The depth must be positive.");
    if (m.depths.empty() && op.depthOfCut <= 0) return std::unexpected("The depth of cut must be positive.");
    if (op.finishStock < 0 || m.floorStock < 0) return std::unexpected("The stock that is left cannot be negative.");
    if (m.rampAngle <= 0 || m.rampAngle >= 45) return std::unexpected("The ramp angle must be between 0 and 45 degrees.");
    const double r = tool.largest() / 2;
    if (m.sideStep < 0.02 * r || m.sideStep > 2 * r) return std::unexpected("The stepover must be positive, and not wider than the tool.");
    if (m.before > 0 && m.before <= 2 * r) return std::unexpected("The tool before this one must be larger.");
    const std::vector<double> levels = millLevels(op, tool);
    for (std::size_t i = 0; i < levels.size(); ++i) if (levels[i] <= (i ? levels[i - 1] : 0) + 1e-9) return std::unexpected("The depths must be positive, and each one deeper than the one before.");

    Region drawn;
    for (const Profile& p : m.shapes) {
        if (!isClosed(p, 1e-3)) return std::unexpected("The shape has to be closed to clear an area.");
        Polyline l = toPolyline(p, kFine);
        l.pop_back();
        drawn.push_back(std::move(l));
    }
    drawn = normalized(drawn);
    std::vector<Polyline> open;
    for (const Segment& s : m.open) open.push_back(toPolyline({s}, kFine));

    Toolpath path;
    const bool around = m.plane == MillPlane::Around;
    path.retract = m.top + op.clearance;
    path.safe = std::max(around ? stock.radius : stock.front, m.top) + op.clearance;
    path.bottom = m.top - levels.back();
    const double round = tool.mill.form == Ball || tool.mill.form == Lollipop ? r : std::min(r, tool.mill.corner), flat = std::max(r - round, 0.4 * r);
    if (m.sideStep > 2 * (r - round) && round < r) path.warnings.emplace_back("The stepover is wider than the flat bottom of the tool, and leaves ridges.");

    std::vector<MillMove> moves;
    Point3 at{};
    const auto go = [&](MoveKind kind, Point3 p, double feed) { if (moves.empty() || distance(at, p) > 1e-9) moves.push_back({kind, p, {}, false, feed}); at = p; };
    const auto over = [&](Point p) {
        const double up = path.retract < path.safe - 1e-6 ? path.safe : path.retract;
        if (moves.empty()) { go(MoveKind::Rapid, {p.z, p.x, path.safe}, 0); return; }
        if (std::hypot(at.x - p.z, at.y - p.x) < 1e-6) return;
        go(MoveKind::Rapid, {at.x, at.y, up}, 0);
        go(MoveKind::Rapid, {p.z, p.x, up}, 0);
    };
    // Along a line, from one height to another. Arcs become arcs again.
    const auto along = [&](const Profile& p, double from, double to) {
        const double all = nc::lengthOf(p);
        double done = 0;
        for (const Segment& s : p) {
            done += nc::lengthOf(s);
            const double z = from + (to - from) * done / std::max(1e-12, all);
            MillMove k{s.center ? MoveKind::Arc : MoveKind::Feed, {s.b.z, s.b.x, z}, {}, s.ccw, m.feed};
            if (s.center) k.centre = Point3{s.center->z, s.center->x, z};
            if (distance(k.to, at) > 1e-6) moves.push_back(k);
            at = k.to;
        }
    };
    const double slope = std::tan(radians(m.rampAngle));
    std::vector<Step> steps;
    Region seen;
    double from = m.top;
    bool narrow = false, cut = false;
    for (const double depth : levels) {
        const double z = m.top - depth;
        const Region outline = stockOutline(stock, m, z, machine.turns());
        if (steps.empty() || outline != seen) {
            const Region part = m.area == RoughArea::Outside ? subtract(outline, drawn) : drawn.empty() ? outline : drawn;
            Planner p{op, tool, r, flat, m.sideStep, 0, part, outline, open, m.area == RoughArea::Face && drawn.empty()};
            if (m.area == RoughArea::Face && !drawn.empty()) { // a flat with all its sides open is cut from the outside, like a whole stock
                const auto sides = clipped(loops(drawn), unite(strip(open, 0.03), {}), false);
                double shut = 0;
                for (const Polyline& l : sides) shut += lengthOf(l);
                if (shut < 0.1) { p.whole = true; p.part = intersect(drawn, outline); }
            }
            p.plan();
            steps = std::move(p.steps);
            seen = outline;
            // Places as wide as half the tool that were not reached.
            const Region left = grown(subtract(subtract(intersect(p.part, outline), strip(p.walls, op.finishStock + 0.05)), grown(p.centres, r)), -0.3 * r);
            narrow = narrow || (!p.rest && area(left) > 0.01);
        }
        const double start = std::min(from + 0.5, from + op.clearance);
        for (const Step& s : steps) {
            cut = true;
            const Profile line = withArcs(s.line);
            const Point first = s.line.front();
            switch (s.enter) {
            case Enter::Link: break;
            case Enter::Free:
                over(s.at);
                go(MoveKind::Rapid, {at.x, at.y, std::min(at.z, z + op.clearance)}, 0);
                go(MoveKind::Feed, {at.x, at.y, z}, m.plungeFeed);
                break;
            case Enter::Straight:
                over(s.at);
                go(MoveKind::Rapid, {at.x, at.y, std::min(at.z, start)}, 0);
                go(MoveKind::Feed, {at.x, at.y, z}, m.plungeFeed);
                break;
            case Enter::Spiral: {
                const Point d = first - s.at;
                const double a = length(d) > 1e-6 ? std::atan2(d.x, d.z) : 0, way = m.climb == (tool.rotation == Rotation::Cw) ? 1 : -1;
                const auto place = [&](int i) { const double t = a + way * 2 * kPi * i / 3; return s.at + Point{s.ring * std::cos(t), s.ring * std::sin(t)}; };
                over(place(0));
                go(MoveKind::Rapid, {at.x, at.y, std::min(at.z, start)}, 0);
                const int n = 3 * std::max(1, static_cast<int>(std::ceil((at.z - z) / (2 * kPi * s.ring * slope) - 1e-9)));
                const double high = at.z;
                for (int i = 1; i <= n + 3; ++i) {
                    const Point p = place(i);
                    at = {p.z, p.x, i >= n ? z : high + (z - high) * i / n};
                    moves.push_back({MoveKind::Arc, at, Point3{s.at.z, s.at.x, at.z}, way > 0, m.feed});
                }
                break;
            }
            case Enter::Ramp: {
                over(first);
                go(MoveKind::Rapid, {at.x, at.y, std::min(at.z, start)}, 0);
                const double all = nc::lengthOf(line), high = at.z;
                const double todo = (high - z) / slope;
                if (closedLine(s.line)) {
                    along(stretch(line, 0, todo), high, z);
                    along(stretch(line, todo, todo + all), z, z);
                    continue;
                }
                const double part = std::min(all, 4 * r);
                const int n = 2 * std::max(1, static_cast<int>(std::ceil(todo / (2 * part)))); // it ends where it started
                const Profile there = stretch(line, 0, part), back = reversed(there);
                for (int i = 0; i < n; ++i) along(i % 2 ? back : there, high + (z - high) * i / n, high + (z - high) * (i + 1) / n);
                break;
            }
            }
            go(MoveKind::Feed, {first.z, first.x, z}, m.feed);
            along(line, z, z);
        }
        from = z;
    }
    if (!cut) return std::unexpected(m.before > 0 ? "The tool before this one left nothing that this one can reach." : "There is no room for the tool in this area.");
    go(MoveKind::Rapid, {at.x, at.y, path.safe}, 0);
    if (narrow) path.notes.emplace_back("The tool is too large for a part of the area. A smaller one can take the rest.");
    path.stations = repeated(m, moves, machine);
    if (machine.turns() && machine.travel[1] > 0) for (const MillMove& k : moves) if (std::abs(k.to.y) > machine.travel[1] / 2) { path.warnings.emplace_back("Y is outside the travel of the machine."); break; }
    return path;
}

} // namespace nc
