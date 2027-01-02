// Dynamic milling: thin cuts at the full depth. First everything is opened up: from the way down the tool stays in the cut
// in one long spiral that goes over from a circle to the shape of the room, and then on through the rest of it with one
// thin layer at a time, in soft curves. After that the corners are taken one by one, each of them all the way.
// What is kept here is the place where the centre of the tool can be without cutting. It grows with every cut.
#include "core/mill_area.hpp"
#include "core/progress.hpp"

namespace nc::clearing {

bool within(const Region& r, Point p) { // much faster than strictlyInside, and near enough for a sum
    bool in = false;
    for (const Polyline& l : r) for (std::size_t i = 0, j = l.size() - 1; i < l.size(); j = i++)
        if ((l[i].x > p.x) != (l[j].x > p.x) && p.z < (l[j].z - l[i].z) * (p.x - l[i].x) / (l[j].x - l[i].x) + l[i].z) in = !in;
    return in;
}
// How much of the circle around the tool is in the material, degrees. Only the half in front counts: what lies behind
// has just been cut, on the same way.
double engaged(const Region& solid, Point c, Point way, double r) {
    const double ahead = std::atan2(way.x, way.z);
    std::vector<double> at;
    for (const Polyline& l : solid) for (std::size_t i = 0, j = l.size() - 1; i < l.size(); j = i++) {
        const Point a = l[j] - c, d = l[i] - l[j];
        if (std::min(a.z, a.z + d.z) > r || std::max(a.z, a.z + d.z) < -r || std::min(a.x, a.x + d.x) > r || std::max(a.x, a.x + d.x) < -r) continue;
        const double q = d.z * d.z + d.x * d.x, b = a.z * d.z + a.x * d.x, k = a.z * a.z + a.x * a.x - r * r, root = b * b - q * k;
        if (q < 1e-18 || root <= 0) continue;
        for (const double s : {-1.0, 1.0}) if (const double t = (-b + s * std::sqrt(root)) / q; t >= 0 && t < 1) at.push_back(std::atan2(a.x + d.x * t, a.z + d.z * t));
    }
    const auto in = [&](double w) { return within(solid, c + Point{r * std::cos(w), r * std::sin(w)}); };
    if (at.empty()) return in(0.1) && in(2.2) && in(4.3) ? 180 : 0; // a wall can touch the circle at one place
    std::ranges::sort(at);
    double sum = 0;
    std::optional<bool> inside; // it changes at every crossing
    for (std::size_t i = 0; i < at.size(); ++i) {
        const double a = at[i], b = i + 1 < at.size() ? at[i + 1] : at[0] + 2 * kPi;
        if (b - a < 1e-6) { inside.reset(); continue; }
        inside = inside ? !*inside : in((a + b) / 2);
        if (!*inside) continue;
        const double from = std::remainder(a - ahead, 2 * kPi), to = from + b - a; // from straight ahead
        for (const double turn : {0.0, 2 * kPi}) sum += std::max(0.0, std::min(to, turn + kPi / 2) - std::max(from, turn - kPi / 2));
    }
    return sum * 180 / kPi;
}
namespace {
Polyline thinned(const Polyline& l, double by) { // fewer points, and still within a distance of the line
    Polyline out{l.front()};
    for (std::size_t i = 1, from = 0; i < l.size(); ++i) {
        if (i + 1 < l.size() && i - from < 40) {
            bool straight = true;
            const Point d = l[i + 1] - l[from];
            const double n = std::hypot(d.z, d.x);
            for (std::size_t k = from + 1; straight && k <= i; ++k) straight = n > 1e-9 && std::abs((l[k].z - l[from].z) * d.x - (l[k].x - l[from].x) * d.z) / n < by;
            if (straight) continue;
        }
        out.push_back(l[i]);
        from = i;
    }
    return out;
}
} // namespace
// The most at one of the places on a line, for the way there and the way on.
double engaged(const Region& solid, const std::vector<Point>& line, std::size_t i, double r) {
    double most = 0;
    std::size_t a = i, b = i; // a very short piece says nothing about the way
    while (a > 0 && distance(line[a], line[i]) < 0.05 * r) --a;
    while (b + 1 < line.size() && distance(line[b], line[i]) < 0.05 * r) ++b;
    if (distance(line[a], line[i]) > 1e-9) most = engaged(solid, line[i], line[i] - line[a], r);
    if (distance(line[b], line[i]) > 1e-9) most = std::max(most, engaged(solid, line[i], line[b] - line[i], r));
    return most;
}
namespace {
double inradius(const Region& r) { // of the largest circle that has room
    double lo = 0, hi = 1;
    while (hi < 1e5 && !grown(r, -hi).empty()) { lo = hi; hi *= 2; }
    while (hi - lo > 0.01 * hi + 1e-3) { const double mid = (lo + hi) / 2; (grown(r, -mid).empty() ? hi : lo) = mid; }
    return lo;
}
Point middle(const Polyline& p) {
    const auto b = *bounds({p});
    return {(b.zMin + b.zMax) / 2, (b.xMin + b.xMax) / 2};
}
bool crosses(const Region& free, Point a, Point b) { // is any of the line from a to b outside?
    const Point d = b - a;
    const double l0 = std::hypot(d.z, d.x), end = l0 > 0 ? 1e-3 / l0 : 1; // it can start and stop on the border
    if (l0 < 2e-3) return false;
    const auto side = [&](Point q) { return d.z * (q.x - a.x) - d.x * (q.z - a.z); };
    for (const Polyline& l : free) {
        double before = side(l.back());
        for (std::size_t i = 0, j = l.size() - 1; i < l.size(); j = i++) {
            const double was = std::exchange(before, side(l[i]));
            if ((was > 0 && before > 0) || (was < 0 && before < 0)) continue; // most of them, and quickly
            const Point e = l[i] - l[j], g = l[j] - a;
            const double k = d.z * e.x - d.x * e.z;
            if (std::abs(k) < 1e-15) continue;
            const double t = (g.z * e.x - g.x * e.z) / k;
            if (t > end && t < 1 - end) return true;
        }
    }
    return !within(free, lerp(a, b, 0.5));
}
// Through the open from one place to another: straight, or along its border with the corners cut.
std::optional<Polyline> route(const Region& free, Point a, Point b) {
    if (!crosses(free, a, b)) return Polyline{b};
    const auto nearest = [](const Polyline& loop, Point q) { double d = 1e18; for (std::size_t i = 1; i < loop.size(); ++i) { const Point w = loop[i] - loop[i - 1]; const double n = w.z * w.z + w.x * w.x, t = n < 1e-18 ? 0 : std::clamp(((q.z - loop[i - 1].z) * w.z + (q.x - loop[i - 1].x) * w.x) / n, 0.0, 1.0); d = std::min(d, distance(q, lerp(loop[i - 1], loop[i], t))); } return d; };
    std::optional<Polyline> best;
    double shortest = 1e18;
    for (const Polyline& loop : loops(free)) {
        if (nearest(loop, a) > 0.5 && crosses(free, a, from(loop, a).front())) continue;
        const Polyline round = from(loop, a);
        Polyline there{round.front()}, back;
        // Up to the place that is nearest to b, both ways.
        std::size_t at = 1;
        double d = 1e18;
        Point end{};
        for (std::size_t i = 1; i < round.size(); ++i) {
            const Point w = round[i] - round[i - 1];
            const double n = w.z * w.z + w.x * w.x, t = n < 1e-18 ? 0 : std::clamp(((b.z - round[i - 1].z) * w.z + (b.x - round[i - 1].x) * w.x) / n, 0.0, 1.0);
            const Point c = lerp(round[i - 1], round[i], t);
            if (distance(c, b) < d) { d = distance(c, b); at = i; end = c; }
        }
        if (d > 0.5 && crosses(free, end, b)) continue;
        there.assign(round.begin(), round.begin() + static_cast<std::ptrdiff_t>(at));
        there.push_back(end);
        back.assign(round.rbegin(), round.rend() - static_cast<std::ptrdiff_t>(at));
        back.push_back(end);
        const double one = lengthOf(there), two = lengthOf(back);
        for (Polyline* p : {&there, &back}) {
            if ((p == &there ? one : two) > 1.6 * (p == &there ? two : one)) continue; // the long way round
            p->push_back(b);
            // As straight as it can be.
            Polyline out;
            Point here = a;
            for (std::size_t i = 0; i < p->size();) {
                std::size_t step = 1, far_ = i;
                while (i + step < p->size() && !crosses(free, here, (*p)[i + step])) { far_ = i + step; step *= 2; }
                for (std::size_t bad = std::min(p->size(), i + step); bad - far_ > 1;) { const std::size_t k = (far_ + bad) / 2; (crosses(free, here, (*p)[k]) ? bad : far_) = k; }
                here = (*p)[far_];
                out.push_back(here);
                i = far_ + 1;
            }
            Polyline whole{a};
            whole.insert(whole.end(), out.begin(), out.end());
            if (const double l = lengthOf(whole); l < shortest) { shortest = l; best = std::move(out); }
        }
    }
    return best;
}

// ---- The spiral that opens up --------------------------------------------------------------------
// A room seen from its middle, as the way to its border in every direction.
struct Rays {
    std::vector<double> r;
    [[nodiscard]] int size() const { return static_cast<int>(r.size()); }
    [[nodiscard]] double at(int i) const { const int n = size(); return r[static_cast<std::size_t>(((i % n) + n) % n)]; }
};
Rays raysTo(const Region& room, Point c, int n) {
    Rays out{std::vector<double>(static_cast<std::size_t>(n), 1e9)};
    const double turn = 2 * kPi / n;
    for (const Polyline& l : room) for (std::size_t i = 0, j = l.size() - 1; i < l.size(); j = i++) {
        const Point a = l[j] - c, d = l[i] - l[j], b = a + d;
        const double from = std::atan2(a.x, a.z), sweep = std::remainder(std::atan2(b.x, b.z) - from, 2 * kPi), lo = std::min(from, from + sweep), hi = std::max(from, from + sweep);
        for (int k = static_cast<int>(std::ceil(lo / turn - 1e-9)); k * turn <= hi + 1e-9; ++k) {
            const double co = std::cos(k * turn), si = std::sin(k * turn), q = co * d.x - si * d.z;
            if (std::abs(q) < 1e-15) continue;
            const double t = (a.z * d.x - a.x * d.z) / q;
            double& r = out.r[static_cast<std::size_t>(((k % n) + n) % n)];
            if (t > 0) r = std::min(r, t);
        }
    }
    return out;
}
void soften(Rays& r, double steepest) { // no direction reaches much further than the ones beside it
    const double k = std::exp(steepest * 2 * kPi / r.size());
    const int n = r.size();
    for (int i = 1; i < 2 * n; ++i) { double& v = r.r[static_cast<std::size_t>(i % n)]; v = std::min(v, r.at(i - 1) * k); }
    for (int i = 2 * n; i > 0; --i) { double& v = r.r[static_cast<std::size_t>(i % n)]; v = std::min(v, r.at(i + 1) * k); }
}
Polyline loopOf(const Rays& r, Point c) { // against the clock
    Polyline out;
    for (int i = 0; i < r.size(); ++i) { const double a = 2 * kPi * i / r.size(); out.push_back(c + Point{r.at(i) * std::cos(a), r.at(i) * std::sin(a)}); }
    return out;
}
// How much of the tool is in a cut of this width when it goes round a hollow with this radius, degrees.
double engagedInHollow(double way, double wide, double r) {
    const double wall = way - wide + r;
    return std::acos(std::clamp((wall * wall - way * way - r * r) / (2 * way * r), -1.0, 1.0)) * 180 / kPi;
}
// The loops from the circle of the way down to the last one. The fine parts of the shape come in last, so that the way is soft.
struct Morph {
    double ring, mean{0};
    Rays end;
    std::vector<std::pair<std::vector<double>, double>> waves; // each with the power that it grows with
    Morph(double ring0, Rays to) : ring(ring0), end(std::move(to)) {
        const int n = end.size();
        std::vector<double> left = end.r;
        for (const double v : left) mean += v / n;
        for (double& v : left) v -= mean;
        for (int k = 1; k <= 24; ++k) {
            double c = 0, s = 0;
            for (int i = 0; i < n; ++i) { const double a = 2 * kPi * k * i / n; c += end.at(i) * std::cos(a) * 2 / n; s += end.at(i) * std::sin(a) * 2 / n; }
            std::vector<double> w(static_cast<std::size_t>(n));
            for (int i = 0; i < n; ++i) { const double a = 2 * kPi * k * i / n; w[static_cast<std::size_t>(i)] = c * std::cos(a) + s * std::sin(a); left[static_cast<std::size_t>(i)] -= w[static_cast<std::size_t>(i)]; }
            waves.emplace_back(std::move(w), 1 + 0.5 * std::log2(k));
        }
        waves.emplace_back(std::move(left), 4);
    }
    [[nodiscard]] Rays at(double t, const Rays& before) const {
        if (t >= 1) return end;
        Rays out{std::vector<double>(end.r.size(), ring + (mean - ring) * t)};
        for (const auto& [w, power] : waves) { const double k = std::pow(t, power); for (std::size_t i = 0; i < w.size(); ++i) out.r[i] += w[i] * k; }
        for (std::size_t i = 0; i < out.r.size(); ++i) out.r[i] = std::clamp(out.r[i], before.r[i], std::max(before.r[i], end.r[i]));
        return out;
    }
};
bool gentle(const Rays& before, const Rays& now, double step, double most, double r) {
    const int n = now.size();
    const double turn = 2 * kPi / n;
    for (int i = 0; i < n; ++i) {
        const double v = now.at(i), thick = v - before.at(i);
        if (thick < 0.05 * step) continue;
        const int k = std::clamp(static_cast<int>(std::lround(0.35 * r / (v * turn))), 1, n / 24);
        const double d1 = (now.at(i + k) - now.at(i - k)) / (2 * k * turn), d2 = (now.at(i + k) - 2 * v + now.at(i - k)) / (k * turn * k * turn), q = v * v + d1 * d1;
        const double wide = thick * v / std::sqrt(q), bend = (v * v + 2 * d1 * d1 - v * d2) / (q * std::sqrt(q));
        if (wide > step || (bend > 1e-4 && engagedInHollow(1 / bend, wide, r) > most)) return false;
    }
    return true;
}
struct Opening { std::vector<Polyline> loops; Region room; double way{0}; }; // the loops are closed, the first one is where it starts
// `reach` is how far from the middle it goes, and `round` is the smallest radius of the last loop.
Opening openedUp(const Region& room, Point c, double ring, double reach, double round, double step, double most, double r) {
    const int n = std::clamp(static_cast<int>(std::ceil(2 * kPi * reach / 0.5)), 360, 1440);
    const auto shape = [&](const Region& in) { Rays s = raysTo(in, c, n); for (double& v : s.r) v = std::min(v, reach); soften(s, 1.2); return s; };
    Rays end = shape(room);
    for (const Region& k : components(opened({loopOf(end, c)}, round))) if (within(k, c)) { end = shape(k); break; }
    for (double& v : end.r) v = std::max(v, ring);
    const Morph all(ring, end);
    Opening out;
    Rays now{std::vector<double>(static_cast<std::size_t>(n), ring)};
    const auto add = [&](const Rays& k) { Polyline l = loopOf(k, c); l.push_back(l.front()); out.way += lengthOf(l); out.loops.push_back(std::move(l)); };
    add(now);
    for (double t = 0; t < 1 && out.loops.size() < 5000;) {
        double lo = t, hi = 1;
        Rays next = all.at(1, now);
        if (!gentle(now, next, step, most, r)) {
            for (int i = 0; i < 12; ++i) { const double mid = (lo + hi) / 2; (gentle(now, all.at(mid, now), step, most, r) ? lo : hi) = mid; }
            next = all.at(lo = std::max(lo, t + 5e-4), now);
        } else lo = 1;
        t = lo;
        now = std::move(next);
        add(now);
    }
    out.room = {loopOf(end, c)};
    return out;
}
Point nearestOn(const Polyline& line, Point q) {
    double best = 1e18;
    Point out = line.front();
    for (std::size_t i = 1; i < line.size(); ++i) {
        const Point d = line[i] - line[i - 1];
        const double n = d.z * d.z + d.x * d.x, t = n < 1e-18 ? 0 : std::clamp(((q.z - line[i - 1].z) * d.z + (q.x - line[i - 1].x) * d.x) / n, 0.0, 1.0);
        if (const Point c = lerp(line[i - 1], line[i], t); distance(c, q) < best) { best = distance(c, q); out = c; }
    }
    return out;
}
} // namespace
// Once around, from one loop over to the next one. It starts at `at`, which is on the first of them.
Polyline lap(const Polyline& loop, const Polyline& to, Point at, double step) {
    // The way over is seen from the loop that lies outside, because the nearest place on the other one then moves without a jump.
    std::optional<Polyline> best;
    double least = 1e18;
    for (const bool ahead : {true, false}) {
        const std::vector<Point> dots = samples(from(ahead ? to : loop, at), step);
        const double all = lengthOf(dots);
        Polyline out{at};
        double done = 0, jump = 0;
        for (std::size_t i = 0; i < dots.size(); ++i) {
            if (i) done += distance(dots[i - 1], dots[i]);
            const double t = all > 0 ? done / all : 1;
            const Point other = nearestOn(ahead ? loop : to, dots[i]), q = ahead ? lerp(other, dots[i], t) : lerp(dots[i], other, t);
            if (const double l = distance(out.back(), q); l > 1e-6) { jump = std::max(jump, l); out.push_back(q); }
        }
        if (jump < least) { least = jump; best = std::move(out); }
    }
    return std::move(*best);
}

namespace {
// ---- The cuts ------------------------------------------------------------------------------------
Point unit(Point d) { const double l = length(d); return l > 1e-12 ? d * (1 / l) : Point{1, 0}; }
struct Turn { Point touch, way, centre; double radius; bool ccw; }; // a circle that touches the cut, on the open side

class Dynamic {
public:
    explicit Dynamic(Planner& planner) : p(planner), m(planner.op.mill), r(planner.r), d(2 * planner.r), step(planner.stepover), forward(planner.forward()) { all.limit = std::acos(std::clamp(1 - step / r, -1.0, 1.0)) * 180 / kPi; }
    Layers run() {
        at = p.at;
        std::vector<Region> places;
        for (const Region& k : components(p.centres)) for (Region& c : apart(k)) places.push_back(std::move(c));
        double whole = 1e-9, done = 0;
        for (const Region& k : places) whole += area(k);
        while (!places.empty()) {
            const std::size_t next = nearest(places);
            const Region k = std::move(places[next]);
            places.erase(places.begin() + static_cast<std::ptrdiff_t>(next));
            const Telling one(done / whole, (done + area(k)) / whole);
            done += area(k);
            clear(k);
        }
        return std::move(all);
    }

private:
    Planner& p;
    const Milling& m;
    const double r, d, step;
    bool forward; // the way round a loop, with the open on its left
    double pace{1};               // of the feed, in a cut the other way
    double quick{0};              // and where nothing is cut in a circle; 0 = not asked for
    Layers all{};
    std::optional<Point> at{};
    std::optional<Turn> leaves{}; // the circle that the last cut ended on
    Region room{}, allowed{}, free{};
    Region beyond{};              // clear of the stock, where the room does not go: a front that ends there has no corner
    double part{1};               // of the stepover, for the layer that comes

    [[nodiscard]] double most() const { return 1.45 * all.limit; }
    [[nodiscard]] double away(const Region& c) const { double best = 1e18; if (!at) return 0; for (const Point q : c[0]) best = std::min(best, distance(q, *at)); return best; }
    [[nodiscard]] std::size_t nearest(const std::vector<Region>& of) const {
        std::size_t best = 0;
        double least = 1e18;
        for (std::size_t i = 0; i < of.size(); ++i) if (const double a = away(of[i]); a < least) { least = a; best = i; }
        return best;
    }
    [[nodiscard]] bool worth(const Region& centres, double least) const { return area(intersect(intersect(grown(centres, r), p.solid), p.part)) > least; }

    // The rooms on each side of a place that is too narrow to go through with anything but the full width of the tool.
    [[nodiscard]] std::vector<Region> apart(const Region& k) {
        const std::vector<Region> wide = components(opened(k, 0.05 * d));
        if (wide.size() < 2) return {k};
        Region all0, necks;
        for (const Region& c : wide) all0 = unite(all0, c);
        for (const Region& c : components(subtract(k, all0))) {
            const Region near_ = grown(c, 0.01);
            if (std::ranges::count_if(wide, [&](const Region& w) { return !intersect(near_, w).empty(); }) > 1 && worth(c, 0.05)) necks = unite(necks, near_);
        }
        if (necks.empty()) return {k};
        all.left = true;
        return components(subtract(k, necks));
    }

    // A part of a circle that touches the cut: the first quarter after it, or the last one before it.
    [[nodiscard]] Segment arc(const Turn& t, double angle, bool exit) const {
        const double a = std::atan2(t.touch.x - t.centre.x, t.touch.z - t.centre.z) + (exit == t.ccw ? angle : -angle);
        const Point end = t.centre + Point{t.radius * std::cos(a), t.radius * std::sin(a)};
        return exit ? Segment{t.touch, end, t.centre, t.ccw} : Segment{end, t.touch, t.centre, t.ccw};
    }
    [[nodiscard]] std::optional<Turn> turnAt(const Region& open, Point q, Point way, bool exit) const {
        const Point n = forward ? Point{-way.x, way.z} : Point{way.x, -way.z}; // towards the open
        for (const double k : {0.35, 0.2, 0.12, 0.07}) {
            const Turn t{q, way, q + n * (k * r), k * r, forward};
            if (clipped({toPolyline({arc(t, kPi / 2, exit)}, kFine)}, open, false).empty()) return t;
        }
        return std::nullopt;
    }
    // Back to the next cut without a corner anywhere: round a circle, straight over, and round another one. The circles are
    // the ones that the tool leaves and comes in on, or ones that turn the other way right after and before them.
    // `near_` is the same as `ways` with what the cut has already begun to take, for the end of it.
    struct Bend { Profile first{}; Point touch{}, way{}, centre{}; double radius{0}, side{1}; };
    [[nodiscard]] std::array<Bend, 2> bends(const Turn& t, bool exit) const {
        const double side = t.ccw ? 1 : -1;
        const Segment quarter = arc(t, kPi / 2, exit);
        const Point way = exit ? directionAt(quarter, 1) : directionAt(quarter, 0), end = exit ? quarter.b : quarter.a;
        return {Bend{{}, t.touch, t.way, t.centre, t.radius, side}, Bend{{quarter}, end, way, end + (end - t.centre), t.radius, -side}};
    }
    [[nodiscard]] bool swing(Layer& s, const Turn& from, const Turn& to, const Region& ways, const Region& near_) {
        const auto smaller = [](const Turn& t, double by) { return Turn{t.touch, t.way, lerp(t.touch, t.centre, by), t.radius * by, t.ccw}; };
        for (const double by : {1.0, 0.6, 0.35, 0.2}) if (std::min(from.radius, to.radius) * by > 0.04 * r && swingOf(s, smaller(from, by), smaller(to, by), ways, near_)) return true;
        return false;
    }
    [[nodiscard]] bool swingOf(Layer& s, const Turn& from, const Turn& to, const Region& ways, const Region& near_) {
        // The feed of the cut only until the tool is clear of what the layer took.
        const auto clear_ = [&](const Turn& t, double angle) { return std::min(angle, std::clamp(std::acos(std::clamp(1 - 1.3 * step / t.radius, 0.0, 1.0)), 0.5, kPi / 2)) * t.radius; };
        std::optional<std::array<Profile, 3>> best;
        double least = 1e18;
        for (const Bend& u : bends(from, true)) for (const Bend& v : bends(to, false)) {
            const Point c = v.centre - u.centre;
            const double way = length(c), k = u.side * u.radius - v.side * v.radius;
            if (way < 1e-3 || std::abs(k) >= way) continue;
            const double h = std::atan2(c.x, c.z) + std::asin(k / way);
            const auto sweep = [&](Point a, Point b, double side) { const double t = std::fmod(side * (std::atan2(b.x, b.z) - std::atan2(a.x, a.z)), 2 * kPi), w = t < 0 ? t + 2 * kPi : t; return w > 2 * kPi - 0.01 ? 0 : w; };
            const Point over{std::cos(h), std::sin(h)};
            const double one = sweep(u.way, over, u.side), two = sweep(over, v.way, v.side);
            if ((u.first.empty() && one < 0.35) || (v.first.empty() && two < 0.35)) continue; // it has to come away from the wall
            const auto at_ = [&](const Bend& b) { return b.centre + Point{b.side * over.x, -b.side * over.z} * b.radius; };
            Profile whole = u.first;
            const Point a0 = one > 0.01 ? at_(u) : u.touch, b0 = two > 0.01 ? at_(v) : v.touch;
            if (one > 0.01) whole.push_back({u.touch, a0, u.centre, u.side > 0});
            if (distance(a0, b0) > 1e-6) whole.push_back({a0, b0, {}, false});
            if (two > 0.01) whole.push_back({b0, v.touch, v.centre, v.side > 0});
            whole.insert(whole.end(), v.first.begin(), v.first.end());
            const double a = clear_(from, u.first.empty() ? one : kPi / 2), b = clear_(to, v.first.empty() ? two : kPi / 2), l = nc::lengthOf(whole);
            if (l >= least || l - a - b < 0.1) continue;
            std::array<Profile, 3> parts{stretch(whole, 0, a), stretch(whole, a, l - b), stretch(whole, l - b, l)};
            if (!clipped({toPolyline(parts[0], kFine), toPolyline(parts[1], kFine)}, ways, false).empty() || !clipped({toPolyline(parts[2], kFine)}, near_, false).empty()) continue;
            least = l;
            best = std::move(parts);
        }
        if (!best) return false;
        all.list.back().out = std::move((*best)[0]);
        s.way = Layer::Way::Swing;
        s.swing = std::move((*best)[1]);
        s.in = std::move((*best)[2]);
        return true;
    }
    // To the start of a cut. `ways` is where the tool can go without cutting.
    void reach(Layer& s, Point begin, const std::optional<Turn>& in, const Region& ways, const Region& near_) {
        if (at && leaves && in && swing(s, *leaves, *in, ways, near_)) return;
        if (in) begin = s.in.emplace_back(arc(*in, kPi / 2, false)).a;
        if (at && distance(*at, begin) < 1e-6) { s.way = Layer::Way::Stay; return; }
        if (!within(ways, begin)) { // the last bit is in what the cut takes
            Point q = begin;
            double least = 1e18;
            for (const Polyline& l : loops(ways)) if (const Point c = nearestOn(l, begin); distance(c, begin) < least) { least = distance(c, begin); q = c; }
            if (least > 1e-6 && least < 1e17) { s.in.insert(s.in.begin(), {q, begin, {}, false}); begin = q; }
        }
        if (auto go = at ? route(ways, *at, begin) : std::nullopt) { s.way = Layer::Way::Route; s.route = std::move(*go); return; }
        // Down where it stands clear of everything, and from there to the cut.
        s.way = Layer::Way::Down;
        s.at = begin;
        s.slow = true;
        double least = 1e18;
        for (const Region& c : components(subtract(ways, grown(p.solid, r + 0.1)))) for (const Point q : c[0]) if (distance(q, begin) < least) if (auto w = route(ways, q, begin)) { least = distance(q, begin); s.at = q; s.route = std::move(*w); s.slow = false; }
    }
    // Slower where more of the tool is in the cut than on a straight wall, so that the chip stays as thick.
    void feed(Layer& s, const Polyline& line) {
        const std::vector<Point> dots = samples(line, 0.12 * r);
        std::vector<double> parts;
        std::optional<Point> asked;
        for (std::size_t i = 0; i < dots.size(); ++i) {
            const Point q = dots[i];
            if (asked && distance(*asked, q) < 0.08 * r) { parts.push_back(parts.back()); continue; } // short lines in a curve
            asked = q;
            const double w = engaged(p.solid, dots, i, r);
            all.most = std::max(all.most, w);
            const double f = w <= 1.12 * all.limit ? 1 : std::sin(radians(std::min(90.0, all.limit))) / std::sin(radians(std::min(90.0, w)));
            parts.push_back(quick > 0 && w <= 0 ? quick : m.evenFeed ? (f > 0.97 ? 1 : std::max(0.3, std::round(20 * f) / 20)) : f > 0.9 ? 1 : f > 0.7 ? 0.8 : f > 0.5 ? 0.6 : 0.4);
        }
        // A little more in one place alone is over before the feed has changed.
        for (std::size_t i = 1; i + 1 < parts.size(); ++i) if (parts[i] == 0.8 && parts[i - 1] == 1) {
            std::size_t k = i;
            while (k < parts.size() && parts[k] == 0.8) ++k;
            if (k < parts.size() && parts[k] == 1 && distance(dots[i], dots[k]) < 0.3 * r) std::fill(parts.begin() + static_cast<std::ptrdiff_t>(i), parts.begin() + static_cast<std::ptrdiff_t>(k), 1);
            i = k;
        }
        std::size_t start = 0;
        for (std::size_t i = 1; i < dots.size(); ++i) {
            if (i + 1 < dots.size() && (std::max(parts[i], parts[i + 1]) == parts[start] || i - start < 3)) { parts[start] = std::min(parts[start], std::max(parts[i - 1], parts[i])); continue; }
            Polyline piece(dots.begin() + static_cast<std::ptrdiff_t>(start), dots.begin() + static_cast<std::ptrdiff_t>(i) + 1);
            s.cuts.emplace_back(withArcs(piece), parts[start] * pace);
            start = i;
        }
        p.solid = simplified(subtract(p.solid, strip({thinned(line, 0.001)}, r)), 0.001);
    }
    [[nodiscard]] Region inside(const Region& k, double more = 0.01) const { return intersect(grown(k, more), allowed); }
    void leave(Layer& s, const Polyline& line, const Region& after) {
        leaves = turnAt(inside(after), line.back(), unit(line.back() - line[line.size() - 2]), true);
        if (leaves) s.out = {arc(*leaves, kPi / 2, true)};
        at = s.out.empty() ? line.back() : s.out.back().b;
    }
    // One cut from open space to open space, or all the way round.
    void cut(Polyline line, const Region& before, const Region& after) {
        if (m.bothWays && at && !closedLine(line) && distance(*at, forward ? line.back() : line.front()) < distance(*at, forward ? line.front() : line.back())) { // from the end where it is
            forward = !forward;
            pace = m.backFeed > 0 ? m.backFeed / (m.feed * (p.op.thinChips ? thinChipFactor(step, d) : 1)) : 1;
            one(std::move(line), before, after);
            pace = 1;
            forward = !forward;
        } else one(std::move(line), before, after);
    }
    void one(Polyline line, const Region& before, const Region& after) {
        if (!forward) std::ranges::reverse(line);
        const bool whole = closedLine(line); // then the arc goes in through the layer
        if (whole && at) line = from(line, *at);
        Layer s;
        const double begun = 0.01 + 0.05 * step; // the line starts where the layer is this thick
        std::optional<Turn> in = turnAt(whole ? inside(after) : inside(before, begun), line.front(), unit(line[1] - line[0]), false);
        if (whole && in && !within(inside(before), arc(*in, kPi / 2, false).a)) in.reset();
        reach(s, line.front(), in, inside(before), inside(before, 0.02 + begun));
        feed(s, line);
        leave(s, line, after);
        all.list.push_back(std::move(s));
    }
    // Loops outside or inside each other in one go. The first one is where nothing is left, and the last one goes all the way round.
    void spiral(Layer s, std::vector<Polyline> loops, const Region& before, const Region& after) {
        if (!forward) for (Polyline& l : loops) std::ranges::reverse(l);
        if (s.way != Layer::Way::Spiral && s.way != Layer::Way::Down) {
            const Point start = at ? from(loops.front(), *at).front() : loops.front().front();
            reach(s, start, std::nullopt, inside(before), inside(before, 0.03));
            at = start;
        }
        for (std::size_t i = 1; i < loops.size(); ++i) {
            const Polyline line = lap(loops[i - 1], loops[i], *at, 0.12 * r);
            feed(s, line);
            at = line.back();
        }
        const Polyline last = from(loops.back(), *at);
        feed(s, last);
        leave(s, last, after);
        all.list.push_back(std::move(s));
    }

    struct Front {
        Region after, piece;
        std::vector<Polyline> lines;
        Polyline was{};           // the border of the open where it is a whole loop too
        double most{0};
        [[nodiscard]] bool edge(const Box& b) const { return std::ranges::any_of(piece[0], [&](Point q) { return q.z < b.zMin + 1e-3 || q.z > b.zMax - 1e-3 || q.x < b.xMin + 1e-3 || q.x > b.xMax - 1e-3; }); }
    };
    // `free0` is the open near the place that is worked on, which is enough to know and much faster.
    [[nodiscard]] std::optional<Front> advance(const Region& free0, const Region& goal, double by, double round) const {
        const Region ahead = intersect(subtract(opened(unite(intersect(grown(free0, by), goal), beyond), round), free0), goal);
        std::vector<Region> pieces = components(ahead);
        std::erase_if(pieces, [&](const Region& c) { return area(c) < 1e-4 || grown(c, -0.1 * by).empty(); });
        if (pieces.empty()) return std::nullopt;
        Front f;
        const Region& piece = f.piece = std::move(pieces[nearest(pieces)]);
        f.after = unite(free0, piece);
        // The outside corners of the material are kept round too, so that the tool never has to turn sharply there.
        const Region here = rectangle(around(piece, 2 * r + 3 * by)), open0 = intersect(unite(f.after, beyond), here); // what is further away means nothing
        const Region softer = intersect(intersect(grown(grown(open0, r), -r), grown(intersect(free0, here), 2.2 * by)), goal);
        for (const Region& k : components(subtract(softer, free0))) if (area(intersect(k, piece)) > 1e-4) f.after = unite(f.after, k);
        const Region close = grown(free0, 0.04 * by);
        f.lines = joined(clipped(loops(f.after), close, false));
        std::erase_if(f.lines, [&](const Polyline& l) { return lengthOf(l) < 0.05 * r; });
        if (f.lines.size() == 1 && closedLine(f.lines[0])) for (const Region& k : components(subtract(f.after, free0))) if (k.size() == 2 && area(intersect(k, piece)) > 1e-4) { // a ring: what it goes on from is its other border
            const double a = std::abs(area({f.lines[0]}));
            f.was = std::abs(std::abs(area({k[0]})) - a) < std::abs(std::abs(area({k[1]})) - a) ? k[1] : k[0];
            std::ranges::reverse(f.was);
            f.was.push_back(f.was.front());
        }
        for (const Polyline& l : f.lines) {
            std::optional<Point> asked;
            const std::vector<Point> dots = samples(l, 0.3 * r);
            for (std::size_t i = 0; i < dots.size(); ++i) if (!asked || distance(*asked, dots[i]) > 0.2 * r) { asked = dots[i]; f.most = std::max(f.most, engaged(p.solid, dots, i, r)); }
        }
        return f;
    }
    // The front goes on as far as it can without a sharper turn than this.
    void open(const Region& goal, double round, const std::optional<Box>& place = {}) {
        bool take = false; // there is only this layer, thick or not
        std::vector<Polyline> loops; // whole ones that follow each other are cut in one go
        Region before, solid;
        const auto flush = [&] {
            if (loops.empty()) return;
            p.solid = std::move(solid);
            spiral({}, std::exchange(loops, {}), before, free);
        };
        // Only the open near the last layer, which is much faster. Without a front there it looks everywhere.
        std::optional<Box> window = place;
        Region part0 = window ? intersect(goal, rectangle(*window)) : goal;
        const double begun = area(free), more = std::max(1e-9, area(goal) - (place ? area(intersect(free, goal)) : begun));
        for (int guard = 0; guard < 20000; ++guard) {
            tell(std::clamp((area(free) - begun) / more, 0.0, 1.0));
            auto f = advance(window ? intersect(free, rectangle(*window)) : free, part0, step * part, round);
            if (window && window != place && (!f || f->edge(*window))) { window = place; part0 = window ? intersect(goal, rectangle(*window)) : goal; continue; }
            if (!f) {
                if (part < 0.99) { part = 1; take = true; continue; }
                flush();
                return;
            }
            if (f->most > most() && part > 0.3 && !take) { part *= 0.7; continue; }
            if (window) f->after = unite(free, f->after);
            if (f->was.empty()) { flush(); for (Polyline& l : f->lines) cut(std::move(l), free, f->after); }
            else {
                if (loops.empty()) { loops.push_back(f->was); before = free; solid = p.solid; }
                p.solid = simplified(subtract(p.solid, strip(f->lines, r)), 0.001);
                loops.push_back(std::move(f->lines[0]));
            }
            free = simplified(f->after, 0.001);
            part = std::min(1.0, part * 1.2);
            take = false;
            if (!place) { window = around(f->piece, 2.5 * round + r); part0 = intersect(goal, rectangle(*window)); }
        }
    }
    [[nodiscard]] static Box around(const Region& k, double by) { const Box b = *bounds(k); return {b.zMin - by, b.zMax + by, b.xMin - by, b.xMax + by}; }
    [[nodiscard]] std::vector<Region> left(const Region& goal) const {
        std::vector<Region> out = components(opened(subtract(goal, free), 0.004));
        if (out.empty()) return out;
        const Region stands = intersect(p.solid, p.part);
        const std::vector<Region> each = components(stands);
        std::vector<Box> boxes;
        for (const Region& k : each) boxes.push_back(around(k, 0));
        std::erase_if(out, [&](const Region& c) {
            const Region reached = grown(simplified(c, 0.003), r);
            const Box b = around(reached, 0);
            double sum = 0;
            for (std::size_t i = 0; i < each.size() && sum <= 0.02; ++i) if (const Box& k = boxes[i]; k.zMin < b.zMax && k.zMax > b.zMin && k.xMin < b.xMax && k.xMax > b.xMin) sum += area(intersect(each[i], reached));
            return sum <= 0.02;
        });
        return out;
    }
    // One place at a time, and all of it before the next one.
    void finish(const Region& place, double round) {
        if (round < 0.02 * r) return;
        part = 1;
        { const Telling most_(0, 0.6); open(intersect(unite(free, grown(place, 0.002)), room), round, around(place, 2.5 * round + r)); } // without a slit between them
        double done = 0.6;
        for (std::vector<Region> places = left(place); !places.empty();) {
            const std::size_t next = nearest(places);
            const Region k = std::move(places[next]);
            const Telling one(done, done + (1 - done) / static_cast<double>(places.size()));
            done += (1 - done) / static_cast<double>(places.size());
            places.erase(places.begin() + static_cast<std::ptrdiff_t>(next));
            finish(k, 0.55 * round);
        }
    }

    void clear(const Region& here) {
        room = here;
        allowed = grown(room, 0.002);
        if (!worth(room, 0.05)) return;
        const double wide = inradius(room);
        if (wide < 0.05 * d) { all.left = true; return; } // it would cut with its full width
        double round = m.minRadius > 0 ? m.minRadius : 0.5 * d;
        beyond.clear();
        if (p.air) {
            beyond = subtract(grown(p.stock, r + p.margin + 2.5 * round), grown(p.stock, r + p.margin - 0.02));
            beyond = p.known ? intersect(beyond, *p.known) : subtract(beyond, strip(p.walls, r + p.op.finishStock));
        }
        free = opened(subtract(room, grown(p.solid, r - 0.005)), 0.02);
        part = 1;
        const bool closed = area(free) < 1e-3; // then to find the best way to begin takes half of the time
        if (m.circles && wide < 0.5 * d && circled(wide, closed)) {
            round = std::min(round, 0.85 * wide);
        } else if (closed) {
            round = std::min(round, 0.85 * wide);
            const Telling first(0, 0.5);
            if (!start(wide, round)) { all.left = true; return; } // it would leave a core
        } else { leaves.reset(); if (at && !within(free, *at)) at.reset(); } // the tool can be somewhere else
        // Everything that is wider than a corner first.
        Region goal = free;
        for (const Region& c : components(intersect(subtract(opened(unite(room, beyond), round), free), room))) if (!grown(c, -0.15 * d).empty()) goal = unite(goal, c);
        double done = closed ? 0.85 : 0.5;
        { const Telling most_(closed ? 0.5 : 0, done); open(goal, round); }
        // Then the corners. The walls come last, all the way round where the layers left small ridges on them, or else only at each corner.
        const std::vector<Polyline> walls = p.around(room, false);
        std::vector<Region> places = left(room);
        Region corners;
        for (const Region& k : places) corners = unite(corners, grown(k, 0.2 * r));
        const bool ridges = !places.empty() && area(intersect(intersect(strip(clipped(walls, corners, false), r), p.solid), subtract(p.part, grown(corners, r)))) > 0.02;
        while (!places.empty()) {
            const std::size_t next = nearest(places);
            const Region k = std::move(places[next]);
            const Telling one(done, done + (0.95 - done) / static_cast<double>(places.size()));
            done += (0.95 - done) / static_cast<double>(places.size());
            places.erase(places.begin() + static_cast<std::ptrdiff_t>(next));
            finish(k, round);
            if (!ridges) for (const Polyline& l : joined(clipped(walls, grown(k, 0.2 * r)))) wall(l);
        }
        for (const Polyline& l : walls) wall(l);
        all.left = all.left || std::ranges::any_of(left(room), [&](const Region& c) { return worth(c, 0.3); });
        all.reached = unite(all.reached, free);
    }
    void wall(const Polyline& line) { // but not into what no layer came to
        for (Polyline& l : joined(clipped({line}, grown(free, 0.1 * r)))) lastCut(std::move(l));
    }
    void lastCut(Polyline line) {
        if (line.size() < 2 || area(intersect(intersect(strip({line}, r), p.solid), p.part)) < 0.02) return;
        const Region band = strip({line}, 0.05 * r), stands = subtract(intersect(p.solid, rectangle(around(band, 1.1 * r))), strip({line}, r));
        const Region after = unite(free, intersect(subtract(band, grown(stands, r - 0.005)), room));
        cut(std::move(line), free, after);
        free = simplified(after, 0.001);
    }
    // A slot that is not much wider than the tool: round and round in it, a little further for each time.
    bool circled(double wide, bool closed) {
        const double normal = m.spiralDiameter > 0 ? std::min(m.spiralDiameter / 2, 0.48 * d) : p.tool.mill.centre ? 0.3 * d : 0.48 * d, ring = std::min(normal, 0.9 * wide);
        const bool hole = m.entry == RoughEntry::Hole;
        if (closed && (hole || (!p.tool.mill.centre && ring < 0.4 * d))) return false;
        const Region thin = grown(room, -0.9 * wide);
        if (thin.size() != 1) return false;
        // Folded together at the right place, the border of what is left is the middle of the slot.
        constexpr int n = 240;
        const Polyline loop = loops(thin)[0];
        std::vector<Point> even;
        const double all0 = lengthOf(loop);
        for (std::size_t i = 1; i < loop.size(); ++i) { const double a = lengthOf(Polyline(loop.begin(), loop.begin() + static_cast<std::ptrdiff_t>(i))), b = a + distance(loop[i - 1], loop[i]); while (static_cast<int>(even.size()) < n && all0 * static_cast<double>(even.size()) / n <= b) even.push_back(lerp(loop[i - 1], loop[i], b > a ? std::clamp((all0 * static_cast<double>(even.size()) / n - a) / (b - a), 0.0, 1.0) : 0)); }
        while (static_cast<int>(even.size()) < n) even.push_back(loop.front());
        const auto dot = [&](int i) { return even[static_cast<std::size_t>(((i % n) + n) % n)]; };
        int fold = 0;
        double least = 1e18;
        for (int a = 0; a < n / 2; ++a) { double sum = 0; for (int t = 1; t < n / 2; ++t) sum += distance(dot(a + t), dot(a - t)); if (sum < least) { least = sum; fold = a; } }
        if (least / (n / 2) > 0.8 * wide) return false; // it is not long and narrow
        Polyline way;
        for (int t = 0; t <= n / 2; ++t) way.push_back(lerp(dot(fold + t), dot(fold - t), 0.5));
        if (lengthOf(way) < wide) return false;
        if (!closed) {
            const auto away = [&](Point q) { double best = 1e18; for (const Polyline& l : loops(free)) best = std::min(best, distance(nearestOn(l, q), q)); return within(free, q) ? 0.0 : best; };
            if (away(way.back()) < away(way.front())) std::ranges::reverse(way);
        }
        const auto space = [&](Point q) { double best = 1e18; for (const Polyline& l : loops(room)) best = std::min(best, distance(nearestOn(l, q), q)); return std::clamp(best - 1e-3, 0.02 * r, 1.2 * wide); };
        const auto pitch = [&](double radius) { double lo = 0.02 * step, hi = step; if (engagedInHollow(radius, hi, r) <= 1.15 * all.limit) return hi; for (int i = 0; i < 20; ++i) { const double mid = (lo + hi) / 2; (engagedInHollow(radius, mid, r) <= 1.15 * all.limit ? lo : hi) = mid; } return lo; };
        Layer s;
        const double turn = forward ? 1 : -1, far_ = lengthOf(way);
        const auto on = [&](double l) { for (std::size_t i = 1; i < way.size(); ++i) { const double k = distance(way[i - 1], way[i]); if (l <= k && k > 1e-12) return lerp(way[i - 1], way[i], std::max(0.0, l / k)); l -= k; } return way.back(); };
        const auto place = [&](double l, double radius, double angle) { return on(l) + Point{radius * std::cos(angle), radius * std::sin(angle)}; };
        double radius = space(way.front()), here = 0;
        const Region before = closed ? Region{} : free;
        Region reached = free;
        std::vector<Polyline> rounds;
        if (closed) { // down, and then out to the walls
            s.way = Layer::Way::Spiral; s.at = way.front(); s.ring = std::min(ring, radius);
            rounds.push_back(Planner::circle(s.at, s.ring));
            p.solid = subtract(p.solid, grown({Planner::circle(s.at, s.ring)}, r));
            radius = s.ring;
        } else {
            reach(s, place(0, radius, 0), std::nullopt, inside(free), inside(free, 0.03));
        }
        at = place(0, radius, 0);
        quick = std::max(1.0, m.linkFeed / (m.feed * (p.op.thinChips ? thinChipFactor(step, d) : 1)));
        Polyline last;
        for (int guard = 0; guard < 20000; ++guard) {
            const double most_ = space(on(here));
            const bool grows = radius < most_ - 1e-3 && closed && here == 0, done = here >= far_ - 1e-6 && !grows;
            const double to = grows ? std::min(most_, radius + pitch(radius)) : most_, next = grows || done ? here : std::min(far_, here + pitch(radius));
            last = {*at};
            constexpr int k = 72;
            for (int i = 1; i <= k; ++i) { const double f = static_cast<double>(i) / k, l = here + (next - here) * f; last.push_back(place(l, grows ? radius + (to - radius) * f : std::min(space(on(l)), to + (space(on(next)) - to) * f), turn * 2 * kPi * f)); }
            feed(s, last);
            at = last.back();
            rounds.push_back(Planner::circle(on(next), grows ? to : space(on(next))));
            radius = grows ? to : space(on(next));
            here = next;
            if (done) break;
        }
        quick = 0;
        free = simplified(intersect(unite(rounds, reached), room), 0.001);
        leave(s, last, free);
        all.list.push_back(std::move(s));
        return true;
    }
    bool start(double wide, double round) {
        Layer s;
        double ring = 0.05 * r;
        const Point hole{m.holeX, m.holeY};
        const bool down = m.entry == RoughEntry::Hole && within(grown(room, -0.02), hole); // the operation can have rooms that the hole is not in
        all.noHole = all.noHole || (m.entry == RoughEntry::Hole && !down);
        if (down) { s.way = Layer::Way::Down; s.slow = true; s.at = hole; }
        else {
            s.way = Layer::Way::Spiral;
            const double normal = m.spiralDiameter > 0 ? std::min(m.spiralDiameter / 2, 0.48 * d) : p.tool.mill.centre ? 0.3 * d : 0.48 * d; // a wider one leaves a core
            s.ring = ring = std::min(normal, 0.9 * wide);
            if (!p.tool.mill.centre && ring < 0.4 * d) return false;
            const Region deep = grown(room, -0.98 * wide);
            s.at = middle(deep.front());
            if (!within(deep, s.at)) s.at = nearestOn(loops({deep.front()})[0], s.at); // a room that bends has its middle outside itself
        }
        // As far as it pays to go all the way round. What is outside takes more time for each square millimetre.
        std::optional<Opening> best;
        double least = 1e18;
        int tried = 0;
        const double all0 = area(room), here = grown(room, -1e-3).empty() ? 0 : wide;
        for (const double reach_ : {1.0, 1.3, 1.6, 2.0, 2.5}) for (const double soft : {0.35, 0.6, 0.9}) {
            tell(0.8 * tried++ / 15);
            Opening o = openedUp(room, s.at, ring, reach_ * here, std::max(round, soft * wide), step, most(), r);
            if (const double cost = o.way + 1.5 * (all0 - area(o.room)) / step; cost < least) { least = cost; best = std::move(o); }
        }
        at = s.at + Point{ring, 0};
        leaves.reset();
        const Region ringed = {Planner::circle(s.at, ring)};
        p.solid = subtract(p.solid, grown(ringed, r));
        const Region after = intersect(best->room, room);
        spiral(std::move(s), std::move(best->loops), ringed, after);
        free = after;
        return true;
    }
};
} // namespace

Layers dynamicLayers(Planner& p) {
    if (p.centres.empty() || (p.rest && p.rest->empty())) return {{}, 0, std::acos(std::clamp(1 - p.stepover / p.r, -1.0, 1.0)) * 180 / kPi, false};
    return Dynamic(p).run();
}

} // namespace nc::clearing
