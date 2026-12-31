#include "core/groove_dynamic.hpp"
#include <algorithm>

namespace nc {
namespace {
constexpr double kFar = 10000.0;
constexpr double kBit = 0.02;    // nothing thinner is cut
constexpr double kSlack = 0.006; // round shapes are made of lines, so two of them are not exactly as far from each other as they should be
constexpr double kThin = 0.2;    // a layer ends where it is this much of its thickness,
constexpr double kSteep = 65;    // or before the tool goes steeper than this along the wall, degrees

// Everything above the lines, up to `roof`.
Region raised(const std::vector<Polyline>& lines, bool closed, double roof) {
    Region out;
    for (const Polyline& p : lines) for (std::size_t i = closed ? 0 : 1; i < p.size(); ++i) {
        Point a = p[i == 0 ? p.size() - 1 : i - 1], b = p[i];
        if (a.z > b.z) std::swap(a, b);
        if (b.z - a.z > 1e-7) out.push_back({a, b, {b.z, roof}, {a.z, roof}});
    }
    return unite(out, {});
}
Region moved(Region r, Point by) {
    for (Polyline& p : r) for (Point& q : p) q = q + by;
    return r;
}
Region flipped(Region r) { // upside down
    for (Polyline& p : r) { for (Point& q : p) q.x = -q.x; std::ranges::reverse(p); }
    return r;
}
Region narrowed(const Region& r, double by) { return by < 1e-6 ? r : intersect(moved(r, {by, 0}), moved(r, {-by, 0})); }
Region opened(const Region& r, double radius) { return radius < 0.01 ? r : grown(grown(r, -radius), radius); } // where a disc of that size can be
// The lower edge of an area that is open upwards, from the left to the right with both sides.
Polyline lowerEdge(const Region& r) {
    const Polyline* outer = nullptr;
    double most = 0;
    for (const Polyline& p : r) if (const double a = area({p}); a > most) { most = a; outer = &p; }
    if (!outer) return {};
    const Polyline& p = *outer;
    double high = -kFar;
    for (const Point q : p) high = std::max(high, q.x);
    std::size_t left = p.size(), right = p.size();
    for (std::size_t i = 0; i < p.size(); ++i) if (p[i].x > high - 1e-6) {
        if (left == p.size() || p[i].z < p[left].z) left = i;
        if (right == p.size() || p[i].z > p[right].z) right = i;
    }
    Polyline out;
    for (std::size_t i = left;; i = (i + 1) % p.size()) { out.push_back(p[i]); if (i == right) break; }
    return out;
}
double toLine(const Polyline& line, Point q) {
    double best = 1e18;
    for (std::size_t i = 1; i < line.size(); ++i) {
        const Point a = line[i - 1], d = line[i] - a;
        const double n = d.z * d.z + d.x * d.x, t = n < 1e-18 ? 0 : std::clamp(((q.z - a.z) * d.z + (q.x - a.x) * d.x) / n, 0.0, 1.0);
        best = std::min(best, distance(q, a + d * t));
    }
    return best;
}
double heightAt(const Polyline& line, double z) { // the highest, where it goes straight up
    double high = -kFar;
    for (std::size_t i = 1; i < line.size(); ++i) {
        const Point a = line[i - 1], b = line[i];
        if (z < std::min(a.z, b.z) - 1e-9 || z > std::max(a.z, b.z) + 1e-9) continue;
        high = std::max(high, std::abs(a.z - b.z) < 1e-9 ? std::max(a.x, b.x) : lerp(a, b, std::clamp((z - a.z) / (b.z - a.z), 0.0, 1.0)).x);
    }
    return high;
}

class Roller {
public:
    Roller(const Region& cut, const Region& room, const RollSettings& s) : s_(s), cut_(cut), room_(room) {}
    std::vector<RollStep> run() {
        const auto b = bounds(cut_), w = bounds(room_);
        if (!b || !w) return {};
        const double high = b->xMax;
        roof_ = high + 2 * s_.radius + s_.layer + 1;
        room_ = intersect(moved(raised(room_, true, roof_), {0, s_.lift}), rectangle({-kFar, kFar, -kFar, roof_}));
        all_ = narrowed(room_, s_.slim);
        // On an open side the arcs would be in the air, so the layers start straight from there.
        const double beside = 1.2 * s_.radius + 2 * s_.layer + 1;
        const auto widen = [&](double side, double way) {
            const double in = side - way * 0.01, out = side + way * beside;
            const auto e = bounds(intersect(room_, rectangle({side - 0.01, side + 0.01, -kFar, kFar})));
            if (e) for (Region* r : {&room_, &all_}) *r = unite(*r, rectangle({std::min(in, out), std::max(in, out), e->xMin, roof_}));
        };
        if (s_.openLeft) widen(w->zMin, -1);
        if (s_.openRight) widen(w->zMax, 1);
        free_ = subtract(all_, flipped(raised(flipped(cut_), true, kFar))); // not what is below the surface
        edge_ = lowerEdge(free_);
        const Box wide = *bounds(room_);
        layers(wide.zMin, wide.zMax, high, -kFar, 0);
        if (!rolled_.empty()) corners();
        return std::move(steps_);
    }

private:
    RollSettings s_;
    const Region& cut_;
    std::vector<RollStep> steps_;
    std::optional<Point> at_;
    double roof_{0};
    std::vector<std::pair<Box, double>> rolled_; // where there are layers, and the radius of the last one
    Region room_;       // where the nose centre can be; open upwards
    Region all_;        // the same, a little away from the walls
    Region free_;       // and without cutting now
    Polyline edge_;     // the lower edge of it

    // Everything between two walls and two heights, in layers that end short of the walls.
    void layers(double left, double right, double above, double below, int depth) {
        const Region here = intersect(room_, rectangle({left, right, -kFar, roof_})), work = intersect(cut_, rectangle({left, right, -kFar, above}));
        const auto b = bounds(here), w = bounds(work);
        if (!b || !w || area(work) < 0.001 * (w->xMax - w->xMin)) return; // no more than the skin of the walls
        const double low = std::max(b->xMin, below), high = w->xMax, need = 2 * (s_.layer + s_.slim);
        if (high - low < kBit) return;
        // Where another tool has opened the middle, one side is finished before the other, as far down as it is open.
        if (depth < 40) if (const auto air = openMiddle(work, high, low)) {
            const auto& [from, to, until] = *air;
            if (s_.right) { layers(left, to, high, until, depth + 1); layers(from, right, high, until, depth + 1); }
            else { layers(from, right, high, until, depth + 1); layers(left, to, high, until, depth + 1); }
            if (until > low + kBit) layers(left, right, until, below, depth + 1);
            return;
        }
        const auto across = [&](double v) { auto spans = scan(here, v + 1e-4); std::erase_if(spans, [](const auto& s) { return s.second - s.first < 1e-3; }); return spans; };
        const auto fits = [&](double v) { const auto spans = across(v); return spans.size() == 1 && spans[0].second - spans[0].first >= need; };
        // Down to where it divides, or becomes too narrow.
        double floor = high;
        for (int k = 1; floor > low + 1e-6; ++k) {
            const double next = std::max(low, high - k * s_.layer);
            if (fits(next)) { floor = next; continue; }
            double bad = next;
            while (floor - bad > 1e-4) { const double m = (floor + bad) / 2; (fits(m) ? floor : bad) = m; }
            break;
        }
        if (high - floor > kBit) roll(intersect(all_, rectangle({left, right, -kFar, roof_})), high, floor); else floor = high;
        if (floor < low + kBit) return;
        auto spans = across(floor - 2e-3);
        if (!s_.right) std::ranges::reverse(spans);
        for (const auto& [l, r] : spans) {
            if (depth < 40 && r - l >= need && (spans.size() > 1 || floor < high)) { layers(l, r, floor, below, depth + 1); continue; }
            const Region rest = intersect(cut_, rectangle({l - 1e-4, r + 1e-4, below, floor}));
            const auto e = bounds(rest);
            if (!e || e->xMax - low < kBit || area(rest) < 0.001 * (e->xMax - e->xMin)) continue;
            steps_.push_back({RollStep::Kind::Plunge, {}, {}, rest});
            at_.reset();
            free_ = unite(free_, intersect(all_, rectangle({l - 1e-4, r + 1e-4, below, floor + 1e-3})));
            edge_ = lowerEdge(free_);
        }
    }

    // The widest place with nothing to cut between two that have something, and how far down it goes.
    struct Air { double from, to, until; };
    [[nodiscard]] std::optional<Air> openMiddle(const Region& work, double high, double low) const {
        std::optional<Air> best;
        for (double v = high - 0.5 * s_.layer; v > low; v -= 0.5 * s_.layer) {
            auto spans = scan(work, v);
            std::erase_if(spans, [](const auto& s) { return s.second - s.first < kBit; }); // the skin of a wall
            if (!best) {
                for (std::size_t i = 1; i < spans.size(); ++i) if (const double w = spans[i].first - spans[i - 1].second; w > s_.radius && (!best || w > best->to - best->from)) best = Air{spans[i - 1].second, spans[i].first, v};
                if (!best) return best;
                continue;
            }
            Air next{best->from, best->to, v};
            const double middle = (best->from + best->to) / 2;
            for (const auto& [a, b] : spans) { if (a < middle && b > next.from) next.from = b; if (b > middle && a < next.to) next.to = a; }
            if (next.to - next.from < s_.radius) break;
            best = next;
        }
        if (best && best->until < low + 0.5 * s_.layer) best->until = low;
        return best;
    }

    void roll(const Region& here, double high, double floor) {
        const int layers = std::max(1, static_cast<int>(std::ceil((high - floor) / s_.layer - 1e-6)));
        const double step = (high - floor) / layers;
        const auto spanAt = [&](const Region& r, double v) { double w = 0; for (const auto& [a, b] : scan(r, v + 1e-4)) w = std::max(w, b - a); return w; };
        // A layer ends before it goes straight up. What that leaves on the wall, and a little more, is one cut downwards.
        const double most = std::min(s_.radius, 0.485 * spanAt(here, floor)), left = most * (1 - std::sin(radians(kSteep)));
        const Region inner = narrowed(here, std::clamp(0.97 * s_.layer - left, 0.0, spanAt(here, floor) / 5));
        bool right = s_.right;
        double radius = 0;
        for (int k = 1; k <= layers; ++k) {
            const double v = k == layers ? floor : high - step * k;
            const Region zone = intersect(inner, rectangle({-kFar, kFar, v, roof_}));
            radius = std::min(s_.radius, 0.485 * spanAt(zone, v));
            const Region reach = intersect(opened(zone, radius), grown(free_, step + kSlack));
            auto cuts = thickParts(lowerEdge(reach), kThin * step, std::max(s_.layer, 0.5 * s_.radius));
            std::erase_if(cuts, [&](const Polyline& p) { return bounds({p})->xMin > v + step * 1.01; }); // a corner further up waits
            if (!right) std::ranges::reverse(cuts);
            bool any = false;
            for (Polyline& p : cuts) {
                p = withoutSteepEnds(std::move(p));
                if (p.size() < 2) continue;
                if (!right) std::ranges::reverse(p);
                emit(p, RollStep::Kind::Layer);
                any = true;
            }
            if (any && s_.bothWays) right = !right;
        }
        const Box b = *bounds(here);
        rolled_.push_back({{b.zMin, b.zMax, floor, high}, radius});
    }
    [[nodiscard]] static Polyline withoutSteepEnds(Polyline p) {
        const auto slope = [&](std::size_t i) { return std::atan2(std::abs(p[i + 1].x - p[i].x), std::abs(p[i + 1].z - p[i].z)); }; // of the line after a point
        const double most = radians(kSteep);
        const auto cut = [&] { // from the front
            std::size_t i = 0;
            while (i + 2 < p.size() && slope(i) > most) ++i;
            if (i == 0) return;
            // On an arc the direction at a point is between those of the lines that meet there.
            const double before = i > 1 ? (slope(i - 2) + slope(i - 1)) / 2 : slope(0), at = (slope(i - 1) + slope(i)) / 2, after = i + 2 < p.size() ? (slope(i) + slope(i + 1)) / 2 : slope(i);
            const bool late = at > most;
            const double u = late ? at : before, v = late ? after : at;
            const Point start = u - v < 1e-9 ? p[i] : lerp(p[late ? i : i - 1], p[late ? i + 1 : i], std::clamp((u - most) / (u - v), 0.0, 1.0));
            p.erase(p.begin(), p.begin() + static_cast<std::ptrdiff_t>(late ? i + 1 : i));
            if (distance(p.front(), start) > 1e-4) p.insert(p.begin(), start);
        };
        cut();
        std::ranges::reverse(p);
        cut();
        std::ranges::reverse(p);
        if (p.size() == 2 && slope(0) > most) p.clear(); // nothing but wall
        return p;
    }

    void corners() {
        const Region rest = grown(grown(subtract(all_, free_), -0.005), 0.005);
        struct Place { Polyline loop; bool here; double high; };
        std::vector<Place> places;
        const Box b = *bounds(all_);
        const double middle = (b.zMin + b.zMax) / 2;
        const bool left = at_ ? at_->z < middle : !s_.right;
        for (const Polyline& p : rest) {
            if (area({p}) < 1e-3) continue;
            const Box o = *bounds({p});
            places.push_back({grown({p}, 0.01).front(), ((o.zMin + o.zMax) / 2 < middle) == left, o.xMax});
        }
        std::ranges::stable_sort(places, [](const Place& a, const Place& c) { return a.here != c.here ? a.here : a.high > c.high; });
        for (const Place& place : places) {
            const Region here{place.loop};
            const Box o = *bounds(here);
            double radius = s_.radius;
            for (const auto& [box, r] : rolled_) if (box.zMin < o.zMax && box.zMax > o.zMin && box.xMin < o.xMax && box.xMax > o.xMin + 0.02) radius = std::min(radius, r);
            // One cut, not thicker than `most`.
            const auto peel = [&](const Region& next, double most) {
                auto cuts = thickParts(lowerEdge(intersect(next, grown(free_, most))), kBit, s_.layer, here);
                std::erase_if(cuts, [&](const Polyline& p) { // crumbs are not worth the way there and back
                    double deepest = 0;
                    for (const Point q : p) deepest = std::max(deepest, thickness(q));
                    return deepest < 2.5 * kBit && area(subtract(raised({p}, false, roof_), free_)) < 0.05;
                });
                const double size = area(free_);
                std::vector<Polyline> down;
                for (Polyline& p : cuts) for (Polyline& q : downwards(std::move(p))) down.push_back(std::move(q));
                std::ranges::stable_sort(down, [](const Polyline& p, const Polyline& q) { return p.front().x > q.front().x + 1e-6; });
                for (const Polyline& p : down) emit(p, RollStep::Kind::Corner);
                return area(free_) - size > 1e-5;
            };
            // The wall first, with the corner as round as it is.
            const Region wall = opened(all_, radius);
            double thick = 0;
            for (const Point q : lowerEdge(wall)) if (strictlyInside(here, q)) thick = std::max(thick, thickness(q));
            const int times = std::max(1, static_cast<int>(std::ceil(thick / s_.layer - 0.03)));
            for (int i = 0; i < times; ++i) if (!peel(wall, thick / times + kSlack)) break;
            // Then as sharp as it can be without cutting more than a layer, until it is sharp.
            for (int guard = 0; radius > 0 && guard < 400; ++guard) {
                const Region reach = grown(free_, s_.layer + kSlack);
                const auto too = [&](const Region& next) { return area(subtract(intersect(next, here), reach)) > 1e-4; };
                double sharp = 0;
                if (too(all_)) {
                    sharp = radius;
                    double low = 0;
                    for (int k = 0; k < 7; ++k) { const double m = (low + sharp) / 2; (too(opened(all_, m)) ? low : sharp) = m; }
                    if (sharp > radius - 1e-3) sharp = 0.8 * radius < 0.05 ? 0 : 0.8 * radius;
                }
                radius = sharp;
                peel(opened(all_, radius), s_.layer + kSlack);
            }
            for (int guard = 0; guard < 400 && peel(all_, s_.layer + kSlack); ++guard) {} // what is still there
        }
    }
    // From the top and down, in two parts when it goes up again on the other side.
    [[nodiscard]] std::vector<Polyline> downwards(Polyline p) const {
        double low = kFar;
        for (const Point q : p) low = std::min(low, q.x);
        std::size_t first = p.size(), last = 0;
        for (std::size_t i = 0; i < p.size(); ++i) if (p[i].x < low + 1e-5) { first = std::min(first, i); last = i; }
        const double up = 0.3 * s_.layer;
        if (p.front().x > low + up && p.back().x > low + up) {
            const Point middle = lerp(p[first], p[last], 0.5);
            Polyline a(p.begin(), p.begin() + static_cast<std::ptrdiff_t>(first) + 1), b(p.rbegin(), p.rbegin() + static_cast<std::ptrdiff_t>(p.size() - last));
            if (last > first) { a.push_back(middle); b.push_back(middle); }
            return {a, b};
        }
        const bool turn = std::abs(p.front().x - p.back().x) > 1e-6 ? p.back().x > p.front().x : at_ && distance(*at_, p.back()) < distance(*at_, p.front());
        if (turn) std::ranges::reverse(p);
        return {p};
    }

    // Of a cut, where the centre of the nose is at this place.
    [[nodiscard]] double thickness(Point q) const { return q.x > heightAt(edge_, q.z) - 1e-7 ? 0.0 : toLine(edge_, q); }
    // The parts of the line that cut something thicker than `least`. They start and end in the air when it is not far.
    // Two of them are one cut when the way between them is not longer than `gap`. Only what is in `where`, if it is given.
    [[nodiscard]] std::vector<Polyline> thickParts(const Polyline& line, double least, double gap, const Region& where = {}) const {
        const auto measure = [&](Point q) { const double d = thickness(q); return d > 0 && !where.empty() && !strictlyInside(where, q) ? 0.0 : d; };
        struct Sample { Point p; double cut; bool corner; };
        std::vector<Sample> all;
        for (std::size_t i = 0; i < line.size(); ++i) {
            if (i > 0) {
                const int n = static_cast<int>(std::ceil(distance(line[i - 1], line[i]) / std::max(0.25 * s_.layer, 0.15)));
                for (int k = 1; k < n; ++k) { const Point q = lerp(line[i - 1], line[i], static_cast<double>(k) / n); all.push_back({q, measure(q), false}); }
            }
            all.push_back({line[i], measure(line[i]), true});
        }
        std::vector<std::pair<std::size_t, std::size_t>> runs;
        for (std::size_t i = 0; i < all.size(); ++i) if (all[i].cut > least) {
            double between = kFar;
            if (!runs.empty()) { between = 0; for (std::size_t k = runs.back().second; k < i; ++k) between += distance(all[k].p, all[k + 1].p); }
            if (!runs.empty() && (runs.back().second + 1 == i || between < gap)) runs.back().second = i; else runs.emplace_back(i, i);
        }
        // Where the cut is as thick as this between two samples.
        const auto place = [&](const Sample& thick, const Sample& thin, double limit) {
            double in = 0, out = 1;
            for (int k = 0; k < 20; ++k) { const double m = (in + out) / 2; (measure(lerp(thick.p, thin.p, m)) > limit ? in : out) = m; }
            return lerp(thick.p, thin.p, out);
        };
        std::vector<Polyline> out;
        for (const auto& [first, last] : runs) {
            const auto end = [&](std::size_t i, int way) { // and what comes between it and the run
                Polyline more;
                const auto has = [&](std::size_t k) { return way > 0 ? k + 1 < all.size() : k > 0; };
                const auto next = [&](std::size_t k) { return way > 0 ? k + 1 : k - 1; };
                if (!has(i)) return more;
                double gone = 0;
                for (std::size_t k = i; has(k) && gone < 1.5 * s_.layer; k = next(k)) {
                    const Sample& n = all[next(k)];
                    gone += distance(all[k].p, n.p);
                    if (n.cut < 1e-4) { more.push_back(place(all[k], n, 1e-4)); return more; }
                    if (n.corner) more.push_back(n.p);
                }
                return Polyline{place(all[i], all[next(i)], least)};
            };
            Polyline p = end(first, -1);
            std::ranges::reverse(p);
            for (std::size_t i = first; i <= last; ++i) if (all[i].corner || i == first || i == last) p.push_back(all[i].p);
            for (const Point q : end(last, 1)) p.push_back(q);
            // Without the places in the middle of a line.
            Polyline clean;
            for (const Point q : p) {
                if (!clean.empty() && distance(clean.back(), q) < 1e-5) continue;
                if (clean.size() > 1) { const Point a = clean[clean.size() - 2], u = clean.back() - a, v = q - a; if (std::abs(u.z * v.x - u.x * v.z) < 1e-7 * length(v) && u.z * v.z + u.x * v.x > 0) clean.pop_back(); }
                clean.push_back(q);
            }
            if (clean.size() > 1) out.push_back(std::move(clean));
        }
        return out;
    }

    void emit(const Polyline& p, RollStep::Kind kind) {
        link(p);
        steps_.push_back({kind, {}, withArcs(p), {}});
        at_ = p.back();
        free_ = simplified(unite(free_, raised({p}, false, roof_)), 5e-4); // the steps on the walls are one line
        edge_ = lowerEdge(free_);
    }
    void link(const Polyline& p) {
        const Point to = p.front();
        double way = 0; // into the cut
        for (const Point q : p) if (std::abs(q.z - to.z) > 0.01) { way = q.z > to.z ? 1 : -1; break; }
        const auto clear = [&](Point q) { return q.x > heightAt(edge_, q.z) - 1e-6; };
        // At the same wall: a little away from it, and into the next cut.
        if (at_ && distance(*at_, to) < 4 * s_.layer) {
            const Point off = *at_ + Point{way * s_.pull, s_.pull / 2};
            bool good = clear(off) && clipped({{*at_, off, to}}, grown(all_, 0.003), false).empty(); // never through a corner of the part
            for (int i = 1; good && i < 20; ++i) {
                const Point q = lerp(off, to, i / 20.0);
                good = clear(q) || (q.x > heightAt(p, q.z) - 1e-3 && toLine(edge_, q) < s_.layer);
            }
            if (good && to.x < at_->x + s_.layer) { steps_.push_back({RollStep::Kind::Ease, {off, to}, {}, {}}); return; }
        }
        // Otherwise over what is cut, and down beside the start.
        Point down{to.z, kFar};
        const Box b = *bounds({edge_});
        for (const double side : {way, 0.0, -way}) {
            const double z = std::clamp(to.z + side * s_.pull, b.zMin + 1e-4, b.zMax - 1e-4), x = std::max(to.x, heightAt(edge_, z)) + s_.pull;
            if (x < down.x - 1e-3) down = {z, x};
        }
        Polyline over;
        if (at_) {
            double high = std::max(at_->x, down.x);
            const double l = std::min(at_->z, down.z), r = std::max(at_->z, down.z);
            for (const Point q : edge_) if (q.z > l && q.z < r) high = std::max(high, q.x + s_.pull);
            over = {{at_->z, high}, {down.z, high}, down};
        } else over = {{down.z, std::max(s_.top, down.x)}, down};
        steps_.push_back({RollStep::Kind::Rapid, over, {}, {}});
        steps_.push_back({RollStep::Kind::Ease, {to}, {}, {}});
    }
};
} // namespace

std::vector<RollStep> rollGroove(const Region& cut, const Region& room, const RollSettings& settings) { return Roller(cut, room, settings).run(); }

} // namespace nc
