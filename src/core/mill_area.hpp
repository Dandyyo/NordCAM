// What the ways of clearing an area have in common: where the tool may go, what is left, and the way down.
#pragma once
#include "core/milling.hpp"
#include "core/offset.hpp"
#include <algorithm>
#include <array>
#include <functional>

namespace nc::clearing {

inline constexpr double kPi = std::numbers::pi;
inline constexpr double kFine = 0.002; // for arcs that become short lines on the way

inline double lengthOf(const Polyline& p) { double l = 0; for (std::size_t i = 1; i < p.size(); ++i) l += distance(p[i - 1], p[i]); return l; }
inline bool closedLine(const Polyline& p) { return p.size() > 3 && distance(p.front(), p.back()) < 1e-4; }
inline std::vector<Polyline> loops(const Region& r) { std::vector<Polyline> out = r; for (Polyline& p : out) if (!p.empty()) p.push_back(p.front()); return out; }
// Cutting a loop apart leaves a joint where the loop happened to start.
inline std::vector<Polyline> joined(std::vector<Polyline> in) {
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
inline Region opened(const Region& r, double by) { return by > 1e-6 ? grown(grown(r, -by), by) : r; } // without what is thinner than twice this
// What is worth cutting of what stands: neither thin strips nor specks, which come from how fine the stock is known.
inline Region thickerThan(double least, const Region& r) {
    Region out = simplified(opened(r, least / 2), 0.003);
    std::erase_if(out, [&](const Polyline& l) { return std::abs(area({l})) < 4 * least * least; });
    return out;
}
// The area just outside an open side, where the tool may go.
inline Region outward(const std::vector<Polyline>& sides, double d) {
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
inline std::vector<Region> components(const Region& r) {
    std::vector<Region> out;
    for (const Polyline& p : r) if (area({p}) > 0) out.push_back({p});
    for (const Polyline& p : r) if (area({p}) <= 0) {
        Region* best = nullptr;
        for (Region& o : out) if (std::ranges::any_of(p, [&](Point q) { return strictlyInside({o[0]}, q); }) && (!best || area({o[0]}) < area({(*best)[0]}))) best = &o;
        if (best) best->push_back(p);
    }
    return out;
}
inline std::vector<Point> samples(const Polyline& p, double step) {
    std::vector<Point> out;
    for (std::size_t i = 1; i < p.size(); ++i) {
        const int n = std::max(1, static_cast<int>(std::ceil(distance(p[i - 1], p[i]) / step)));
        for (int k = 0; k < n; ++k) out.push_back(lerp(p[i - 1], p[i], static_cast<double>(k) / n));
    }
    if (!p.empty()) out.push_back(p.back());
    return out;
}
// A loop that starts at the place nearest to a point.
inline Polyline from(const Polyline& loop, Point q) {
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

// How much of the circle around the tool is in the material, degrees, at a place on the way or at the most in both ways from a place on a line.
double engaged(const Region& solid, Point c, Point way, double r);
double engaged(const Region& solid, const std::vector<Point>& line, std::size_t i, double r);
bool within(const Region& r, Point p);
Polyline lap(const Polyline& loop, const Polyline& to, Point at, double step); // once around, from one loop over to the next one
// Corners in a line become arcs of this radius, or a smaller one where the lines are short.
inline Polyline softened(const Polyline& l, double radius) {
    if (l.size() < 3) return l;
    Polyline out{l.front()};
    for (std::size_t i = 1; i + 1 < l.size(); ++i) {
        const Point a = l[i] - l[i - 1], b = l[i + 1] - l[i];
        const double la = length(a), lb = length(b);
        if (la < 1e-9 || lb < 1e-9) continue;
        const double turn = std::atan2(a.z * b.x - a.x * b.z, a.z * b.z + a.x * b.x), half = std::tan(std::abs(turn) / 2);
        if (std::abs(turn) < radians(5)) { out.push_back(l[i]); continue; }
        const double back = std::min({radius * half, 0.5 * la, 0.5 * lb}), r = back / std::max(1e-9, half);
        if (r < 0.01) { out.push_back(l[i]); continue; }
        const Point u = a * (1 / la), n = turn > 0 ? Point{-u.x, u.z} : Point{u.x, -u.z}, c = l[i] - u * back + n * r, first = l[i] - u * back - c;
        const int k = std::max(2, static_cast<int>(std::ceil(std::abs(turn) / (2 * std::acos(1 - std::min(0.5, kFine / r))))));
        for (int j = 0; j <= k; ++j) { const double t = turn * j / k; out.push_back(c + Point{first.z * std::cos(t) - first.x * std::sin(t), first.z * std::sin(t) + first.x * std::cos(t)}); }
    }
    out.push_back(l.back());
    return out;
}

enum class Enter { Link, Free, Spiral, Ramp, Straight };
// `at` is where it goes down, or the centre of the spiral. `exact` is the same line with an arc onto the wall and off it.
struct Step {
    Polyline line;
    Enter enter{Enter::Link};
    Point at{};
    double ring{0};
    Profile exact{};
    std::vector<std::pair<double, double>> feeds{}; // how far along it each goes, from 0 to 1, and its part of the feed; empty = all of it
};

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
    Region behind{};                  // the material that stands beside an open side
    Region solid{}, dirty{};          // what is left for the full radius, and for the flat of the bottom
    std::optional<Region> rest{};
    std::vector<Step> steps{};
    std::optional<Point> at{};
    bool smallLeads{false};           // an entry or exit was made smaller, or left out
    std::optional<Region> known{};    // on a model: everywhere the centre can be, also outside the stock
    bool ready{false};
    bool split{false};                // the area does not go in one spiral
    std::vector<Point> plunges{};     // instead of steps

    static constexpr double kBehind = 0.02; // the walls themselves decide where they are
    struct Room { std::vector<Polyline> walls; Region allowed; bool air; Region behind{}; };
    [[nodiscard]] Room room(double radius) const {
        Room out{{}, part, false};
        const auto tidied = [](std::vector<Polyline> l) { std::erase_if(l, [](const Polyline& p) { return lengthOf(p) < 0.1; }); return joined(std::move(l)); };
        std::vector<Polyline> sides = loops(part), open;
        // The open sides that are given can be drawn either way. Along the area they have what is to be cleared on the left.
        const std::vector<Polyline> given = whole || openSides.empty() ? std::vector<Polyline>{} : tidied(clipped(sides, strip(openSides, 0.03)));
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
        open = tidied(std::move(open));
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
        // Out there it must not come at a wall from behind. Only what stands on past a side that is marked as open may be cut.
        if (out.air && !whole) out.behind = grown(subtract(subtract(stock, part), outward(given, far_ + radius + 1)), -kBehind);
        return out;
    }
    [[nodiscard]] Region centresFor(const Room& k, double d) const {
        const Region out = k.walls.empty() ? k.allowed : subtract(k.allowed, strip(k.walls, d));
        return k.behind.empty() ? out : subtract(out, grown(k.behind, d));
    }
    [[nodiscard]] bool straight(Point a, Point b) const { return distance(a, b) < 1e-6 || clipped({{a, b}}, reachable, false).empty(); }
    Region reachable{};               // the centres, and a hair more

    [[nodiscard]] bool forward() const { return op.mill.climb == (tool.rotation == Rotation::Cw); } // with what is left on the right

    // Slower where the whole width is in the cut, and where a corner gives it more than a straight line does.
    [[nodiscard]] std::vector<std::pair<double, double>> feedsOn(const Polyline& line) const {
        const Milling& m = op.mill;
        if (m.slotFeed == 100 && m.cornerFeed == 100) return {};
        const double usual = degrees(std::acos(std::clamp(1 - stepover / r, -1.0, 1.0))), all = lengthOf(line);
        const std::vector<Point> dots = samples(line, 0.15 * r);
        std::vector<std::pair<double, double>> out;
        double done = 0;
        for (std::size_t i = 1; i < dots.size(); ++i) {
            done += distance(dots[i - 1], dots[i]);
            const double w = std::max(engaged(solid, dots, i - 1, r), engaged(solid, dots, i, r)), f = (w > 155 ? m.slotFeed : w > 1.1 * usual + 5 ? m.cornerFeed : 100) / 100;
            if (!out.empty() && out.back().second == f) out.back().first = done / all; else out.emplace_back(done / all, f);
        }
        // A short piece between two slower ones is over before the feed has come up.
        for (std::size_t i = 0; i < out.size(); ++i) {
            const double from = i ? out[i - 1].first : 0, beside = std::max(i ? out[i - 1].second : 0.0, i + 1 < out.size() ? out[i + 1].second : 0.0);
            if (beside > 0 && (out[i].first - from) * all < 0.5 * r && beside < out[i].second) out[i].second = beside;
        }
        for (std::size_t i = 0; i + 1 < out.size();) if (out[i].second == out[i + 1].second) out.erase(out.begin() + static_cast<std::ptrdiff_t>(i)); else ++i;
        if (!out.empty()) out.back().first = 1;
        if (std::ranges::all_of(out, [](const auto& p) { return p.second == 1; })) out.clear();
        return out;
    }
    void go(Polyline line, bool canTurn, Profile exact = {}, bool ridge = false) { // `ridge`: what the corner radius left on the floor
        if (line.size() < 2 || lengthOf(line) < 0.02) return;
        const Region mine = strip({line}, r);
        const Region& stands = ridge ? dirty : solid;
        if (area(intersect(intersect(ridge ? strip({line}, flat) : mine, stands), part)) < 0.02) return; // only air
        const bool closed = exact.empty() && closedLine(line);
        const Region blocked = grown(stands, r + 0.1);
        const auto open = [&](Point p) { return !strictlyInside(blocked, p); };
        const Milling& m = op.mill;
        Step s;
        if (canTurn && at && distance(*at, line.back()) < distance(*at, line.front())) std::ranges::reverse(line);
        if (closed && at) line = from(line, *at);
        if (at && distance(*at, line.front()) < 3 * 2 * r && straight(*at, line.front())) {
            s.enter = Enter::Link;
            // From one row round to the next one. The corner at the end of the last one is cut off it.
            if (canTurn && m.ringRadius > 0 && !steps.empty() && steps.back().exact.empty() && steps.back().line.size() > 1 && distance(*at, line.front()) > 0.02) {
                Polyline& last = steps.back().line;
                const Polyline soft = softened({last[last.size() - 2], last.back(), line.front(), line[1]}, m.ringRadius);
                if (clipped({Polyline(soft.begin() + 1, soft.end() - 1)}, reachable, false).empty()) {
                    last.back() = soft[1];
                    line.erase(line.begin());
                    line.insert(line.begin(), soft.begin() + 1, soft.end() - 1);
                    at = last.back();
                }
            }
        }
        else if (!enterAt(s, line, closed, open, blocked, m)) s.enter = Enter::Straight, s.at = line.front();
        if (s.enter == Enter::Free && canRoll && exact.empty() && !closed && walls.empty()) rollIn(s, line, blocked);
        s.feeds = feedsOn(line);
        s.line = std::move(line);
        s.exact = std::move(exact);
        at = s.line.back();
        if (s.enter == Enter::Spiral) solid = subtract(solid, grown({circle(s.at, s.ring + r)}, 0));
        if (s.enter != Enter::Link) { const Region way = strip({{s.at, s.line.front()}}, r); solid = subtract(solid, way); }
        solid = subtract(solid, mine);
        dirty = subtract(dirty, strip({s.line}, flat));
        steps.push_back(std::move(s));
    }
    bool canRoll{false};
    // A row from the open: the tool comes round a quarter of a circle while it meets the work, so that its edges leave it with a thin chip.
    void rollIn(Step& s, Polyline& line, const Region& blocked) const {
        const Region meets = grown(solid, 1e-3);
        const auto cut = clipped({line}, meets);
        if (cut.empty()) return;
        const Point p = cut.front().front(), w = (line.back() - line.front()) * (1 / std::max(1e-9, distance(line.back(), line.front())));
        const double side = tool.rotation == Rotation::Cw ? 1 : -1, big = r + std::max(1.0, op.clearance); // the middle of the arc is on the right when the tool turns clockwise
        const Point c = p + Point{w.x, -w.z} * (side * big);
        Polyline arc;
        const int n = static_cast<int>(std::ceil(kPi / 2 / (2 * std::acos(1 - kFine / big))));
        for (int i = n; i >= 0; --i) { const double t = side * kPi / 2 * i / n; const Point d = p - c; arc.push_back(c + Point{d.z * std::cos(t) - d.x * std::sin(t), d.z * std::sin(t) + d.x * std::cos(t)}); }
        if (strictlyInside(blocked, arc.front())) return;
        arc.push_back(line.back());
        line = std::move(arc);
        s.at = line.front();
    }
    // The last cut along a wall, with the entry and the exit of the operation. The wall is on the left or the right of it.
    void goWall(Polyline line, bool wallLeft) {
        const Lead &in = op.entry, &out = op.exit;
        if (op.process != Process::MillRough || whole || walls.empty() || (!in.on && !out.on) || line.size() < 2) { go(std::move(line), false); return; }
        const auto lead = [&](const Lead& l, double k, Point p, Point way, bool exit) { return l.on ? leadPath({true, l.radius * k, l.angle, l.length * k}, p, way, wallLeft, exit) : Profile{}; };
        const auto fits = [&](const Profile& p) { return p.empty() || clipped({toPolyline(p, kFine)}, reachable, false).empty(); };
        const auto run = [&](Polyline cut, const Profile& a, const Profile& b, double k) {
            smallLeads = smallLeads || k < 1;
            Profile exact = a;
            for (const Segment& s : withArcs(cut)) exact.push_back(s);
            exact.insert(exact.end(), b.begin(), b.end());
            Polyline all = toPolyline(exact, kFine);
            go(std::move(all), false, std::move(exact));
        };
        const std::array sizes{1.0, 0.7, 0.5, 0.35, 0.2};
        if (closedLine(line)) { // it starts at the nearest place that has room for both
            std::vector<Point> places = samples(line, r / 2);
            const Point q = at.value_or(line.front());
            std::ranges::stable_sort(places, {}, [&](Point p) { return distance(p, q); });
            for (const double k : sizes) for (const Point p : places) {
                Polyline c = from(line, p);
                c.erase(std::unique(c.begin(), c.end(), [](Point x, Point y) { return distance(x, y) < 1e-6; }), c.end());
                if (c.size() < 3) continue;
                const auto unit = [](Point d) { return d * (1 / std::max(1e-12, length(d))); };
                const Point a = unit(c[1] - c[0]), b = unit(c.back() - c[c.size() - 2]);
                if (a.z * b.z + a.x * b.x < std::cos(radians(10))) continue; // in a corner
                const Profile x = lead(in, k, p, a + b, false), y = lead(out, k, p, a + b, true);
                if (fits(x) && fits(y)) { run(std::move(c), x, y, k); return; }
            }
            smallLeads = true;
            go(std::move(line), false);
            return;
        }
        // An end that lies past the stock is in the open already.
        const auto end = [&](const Lead& l, Point p, Point way, bool exit) {
            if (!l.on || !strictlyInside(stock, p)) return Profile{};
            for (const double k : sizes) if (Profile x = lead(l, k, p, way, exit); fits(x)) { smallLeads = smallLeads || k < 1; return x; }
            smallLeads = true;
            return Profile{};
        };
        const Profile a = end(in, line.front(), line[1] - line[0], false), b = end(out, line.back(), line.back() - line[line.size() - 2], true);
        if (a.empty() && b.empty()) go(std::move(line), false); else run(std::move(line), a, b, 1);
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
            const auto inReach = [&](Point q, Point p) { return (air || distance(q, p) < 8 * r) && straight(q, p); };
            for (const Region& g : {centres, grown(centres, -0.3)}) for (const Polyline& l : clipped(loops(g), blocked, false)) { const auto more = samples(l, r / 2); free.insert(free.end(), more.begin(), more.end()); }
            if (closed) if (const auto p = nearest(free, near0, [&](Point q) { return inReach(q, from(line, q).front()); })) { line = from(line, *p); s.enter = Enter::Free; s.at = *p; return true; }
            if (const auto p = nearest(free, line.front(), [&](Point q) { return inReach(q, line.front()); })) { s.enter = Enter::Free; s.at = *p; return true; }
        }
        if (m.entry == RoughEntry::Straight) return false;
        if (m.entry != RoughEntry::Ramp) {
            const double d = 2 * r, normal = m.spiralDiameter > 0 ? std::min(m.spiralDiameter / 2, 0.48 * d) : tool.mill.centre ? 0.3 * d : 0.48 * d; // a wider one leaves a core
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
    [[nodiscard]] std::vector<Polyline> around(const Region& piece, bool turned, double inside = 0) const { // `inside` is how far it is from the last ring at the walls
        std::vector<Polyline> out = loops(piece);
        if (air && !whole) out = joined(clipped(out, grown(allowed, -0.02)));
        if (!behind.empty()) out = joined(clipped(out, grown(behind, r + op.finishStock + inside + kBehind / 2), false));
        if (rest) out = joined(clipped(out, grown(*rest, r - 0.05)));
        if (turned) for (Polyline& p : out) std::ranges::reverse(p);
        return out;
    }
    void tidy(const Region& piece) { // ridges and corners between rings that are far apart
        const bool ridge = flat < r - 1e-6 && stepover <= 2 * flat + 1e-6; // with a wider stepover they stand everywhere, and that has been said
        const double thin = ridge ? 0.05 : 0.02;
        const Region left = grown(grown(intersect(piece, rest ? intersect(dirty, *rest) : dirty), -thin), thin);
        if (area(left) < 0.02) return;
        for (const Region& k : components(left)) for (Polyline& p : loops({k[0]})) for (Polyline& q : clipped({p}, reachable)) go(std::move(q), true, {}, ridge);
    }
    // With soft corners, but not where that takes a place away.
    [[nodiscard]] Region rounded(const Region& piece) const {
        for (const double by : {op.mill.ringRadius, 0.5 * op.mill.ringRadius, 0.25 * op.mill.ringRadius}) {
            if (by < 0.02) break;
            const Region out = intersect(grown(grown(opened(piece, by), by), -by), piece);
            if (components(out).size() == components(piece).size() && out.size() == piece.size()) return out;
        }
        return piece;
    }
    void rings(bool inwards) {
        struct Node { Region piece; std::vector<std::size_t> inner; };
        std::vector<std::vector<Node>> level;
        for (int k = 0; k < 5000; ++k) {
            const Region now = whole ? grown(part, flat - stepover * (k + 1)) : known ? (k ? subtract(centres, strip(walls, stepover * k)) : centres) : centresFor({walls, allowed, air, behind}, r + op.finishStock + stepover * k);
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
            const bool turned = forward() == (inwards && (k > 0 || whole));
            const auto cut = [&] { for (Polyline& p : around(k && op.mill.ringRadius > 0 ? rounded(n.piece) : n.piece, turned, stepover * static_cast<double>(k))) if (k) go(std::move(p), false); else goWall(std::move(p), turned); };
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
        // All the rings in one line, when they lie inside each other without anything between them.
        const auto line = [&] {
            std::vector<Polyline> all;
            for (std::size_t k = 0; k < level.size(); ++k) {
                if (level[k].size() != 1) { split = true; return false; }
                std::vector<Polyline> one = around(k && op.mill.ringRadius > 0 ? rounded(level[k][0].piece) : level[k][0].piece, forward() == (inwards && (k > 0 || whole)), stepover * static_cast<double>(k));
                if (one.size() != 1 || !closedLine(one[0])) { split = true; return false; }
                all.push_back(std::move(one[0]));
            }
            const std::size_t outer = whole ? 0 : 1; // the last one along a wall is a cut of its own
            if (all.size() < outer + 2) return false; // too few rings for it to matter
            std::vector<Polyline> order(all.begin() + static_cast<std::ptrdiff_t>(outer), all.end());
            if (!inwards) std::ranges::reverse(order);
            if (!whole && inwards) goWall(std::move(all[0]), true);
            Polyline out = at ? from(order[0], *at) : order[0];
            for (std::size_t i = 1; i < order.size(); ++i) { const Polyline next = lap(order[i - 1], order[i], out.back(), 0.12 * r); out.insert(out.end(), next.begin() + 1, next.end()); }
            const Polyline last = from(order.back(), out.back());
            out.insert(out.end(), last.begin() + 1, last.end());
            go(std::move(out), false);
            if (!whole && !inwards) goWall(std::move(all[0]), false);
            tidy(level[0][0].piece);
            return true;
        };
        if (op.mill.way == RoughWay::Spiral && !level.empty() && line()) return;
        if (!level.empty()) for (std::size_t i = 0; i < level[0].size(); ++i) run(0, i);
        if (whole) tidy(part); // a place of its own that is too narrow for a ring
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
        canRoll = op.mill.rollIn;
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
        canRoll = false;
        if (oneWay) at.reset();
        if (!walls.empty()) for (Polyline& p : around(centres, !forward())) goWall(std::move(p), !forward());
        tidy(centres);
    }
    // Without a wall the rings have nothing to follow, so they follow the edge of the area, as on a flat with all its sides open.
    void alongTheEdge() {
        if (whole || !walls.empty() || area(subtract(intersect(grown(part, flat), allowed), centres)) > 0.01) return;
        whole = true;
        part = intersect(part, stock);
    }
    // On a model it is known where the centre can be, what stands there, and what of it that is to be cut.
    void prepare(Region everywhere, Region stands, Region todo) {
        margin = std::max(0.2, op.mill.overlap);
        allowed = grown(stock, r + margin);
        centres = intersect(everywhere, allowed);
        known = std::move(everywhere);
        const std::vector<Polyline> edges = loops(centres);
        const Region well = grown(allowed, -0.02);
        air = !clipped(edges, well, false).empty();
        walls = joined(clipped(edges, well));
        reachable = grown(centres, 0.01);
        solid = dirty = std::move(stands);
        part = todo;
        rest = std::move(todo);
        alongTheEdge();
        ready = true;
    }
    // Only what is left of the stock at this height, where it is thicker than this and the tool reaches it.
    void only(const Region& stands, double least) {
        const Region here = intersect(rest ? *rest : intersect(part, stock), stands);
        rest = thickerThan(least, intersect(here, grown(centres, r)));
        solid = dirty = intersect(stock, stands);
    }
    void prepare() {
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
        behind = std::move(k.behind);
        centres = centresFor({walls, allowed, air, behind}, r + op.finishStock);
        reachable = grown(centres, 0.01);
        solid = dirty = stock;
        if (rest) solid = dirty = unite(subtract(stock, part), unite(*rest, op.finishStock > 0 && !walls.empty() ? intersect(strip(walls, op.finishStock), part) : Region{}));
        alongTheEdge();
        ready = true;
    }
    void plan() {
        if (!ready) prepare();
        if (centres.empty() || (rest && rest->empty())) return;
        using enum RoughWay;
        const RoughWay w = op.mill.way;
        if (w == Rows || w == OneWay) rows(w == OneWay); else rings(whole || (w == Inwards && !air) || (w == Plunge && air));
        if (w == Plunge) plunge();
    }
    // The rings as places to go straight down, as far apart along them as they are from each other.
    void plunge() {
        std::vector<Point> all;
        for (const Step& s : steps) {
            const double l = lengthOf(s.line);
            const Profile line = withArcs(s.line);
            const int n = std::max(1, static_cast<int>(std::ceil(l / stepover - 1e-6)));
            for (int i = 0; i < n + !closedLine(s.line); ++i) { const Profile to = stretch(line, 0, std::max(1e-6, nc::lengthOf(line) * i / n)); all.push_back(i && !to.empty() ? to.back().b : s.line.front()); }
        }
        steps.clear();
        if (op.mill.entry == RoughEntry::Hole) std::ranges::stable_sort(all, {}, [&](Point p) { return distance(p, {op.mill.holeX, op.mill.holeY}); }); // out from the hole
        const Region stands = intersect(part, stock);
        for (const Point p : all) if (std::ranges::none_of(plunges, [&](Point q) { return distance(p, q) < 0.2 * stepover; }) && !intersect(stands, grown({circle(p, r)}, 0)).empty()) plunges.push_back(p);
    }
};

// Dynamic milling: one long cut that opens up, or one thin layer.
struct Layer {
    enum class Way { Stay, Swing, Route, Down, Spiral }; // to its start: there already, through the open, or down from above
    Way way{Way::Route};
    Profile swing;                   // from the last place with the tool lifted, in one soft curve
    Polyline route;                  // the same where there is no room for that, or from where it went down
    Point at{};                      // where it goes down, or the centre of the spiral
    bool slow{false};                // down with feed all the way
    double ring{0};
    Profile in, out;                 // arcs that touch the cut
    std::vector<std::pair<Profile, double>> cuts; // each with a part of the feed
};
// The largest angle in the cut, whether narrow places are left, and where the centre can be afterwards without cutting.
struct Layers { std::vector<Layer> list; double most{0}, limit{0}; bool left{false}; Region reached{}; bool noHole{false}; };
Layers dynamicLayers(Planner& p);

} // namespace nc::clearing
