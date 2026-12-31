// Dynamic milling: thin cuts at the full depth. The place where the centre of the tool can be without cutting grows by
// one layer at a time, and every layer is cut in one sweep from open space to open space. The corners of that place
// are kept round, so the tool turns before a corner and takes it in small bites.
#include "core/mill_area.hpp"

namespace nc::clearing {

namespace {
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
Region opened(const Region& r, double by) { return by > 1e-6 ? grown(grown(r, -by), by) : r; }
// The most at one of the places on a line, for the way there and the way on.
double engaged(const Region& solid, const std::vector<Point>& line, std::size_t i, double r) {
    double most = 0;
    if (i > 0) most = engaged(solid, line[i], line[i] - line[i - 1], r);
    if (i + 1 < line.size()) most = std::max(most, engaged(solid, line[i], line[i + 1] - line[i], r));
    return most;
}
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
    for (const Polyline& l : free) for (std::size_t i = 0, j = l.size() - 1; i < l.size(); j = i++) {
        const Point e = l[i] - l[j], g = l[j] - a;
        const double k = d.z * e.x - d.x * e.z;
        if (std::abs(k) < 1e-15) continue;
        const double t = (g.z * e.x - g.x * e.z) / k, u = (g.z * d.x - g.x * d.z) / k;
        if (t > end && t < 1 - end && u >= 0 && u <= 1) return true;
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
        for (Polyline* p : {&there, &back}) {
            p->push_back(b);
            // As straight as it can be.
            Polyline out;
            Point here = a;
            for (std::size_t i = 0; i < p->size();) {
                std::size_t step = 1, far_ = i;
                while (i + step < p->size() && !crosses(free, here, (*p)[i + step])) { far_ = i + step; step *= 2; }
                for (std::size_t k = std::min(p->size() - 1, i + step); k > far_; --k) if (!crosses(free, here, (*p)[k])) { far_ = k; break; }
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
} // namespace

Layers dynamicLayers(Planner& p) {
    const Milling& m = p.op.mill;
    const double r = p.r, d = 2 * r, step = p.stepover;
    const bool forward = p.forward(); // the way round a loop, with the open on its left
    Layers all;
    all.limit = std::acos(std::clamp(1 - step / r, -1.0, 1.0)) * 180 / kPi;
    if (p.centres.empty() || (p.rest && p.rest->empty())) return all;
    std::optional<Point> at;

    const auto arcAt = [&](const Region& free, Point q, Point way, bool exit) -> Profile { // a quarter that touches the cut
        const Point n = forward ? Point{-way.x, way.z} : Point{way.x, -way.z}; // towards the open
        for (const double k : {0.5, 0.3, 0.15, 0.07}) {
            const double a = k * r;
            const Point c = q + n * a, end = c + way * (exit ? a : -a);
            const Segment s = exit ? Segment{q, end, c, forward} : Segment{end, q, c, forward};
            if (clipped({toPolyline({s}, kFine)}, free, false).empty()) return {s};
        }
        return {};
    };
    Region allowed; // where the centre can be
    const auto cut = [&](Polyline line, const Region& before, const Region& after) {
        if (!forward) std::ranges::reverse(line);
        const Region freeBefore = intersect(grown(before, 0.01), allowed), freeAfter = intersect(grown(after, 0.01), allowed);
        if (closedLine(line) && at) line = from(line, *at);
        const std::vector<Point> dots = samples(line, 0.12 * r);
        Layer s;
        const auto way = [](Point a, Point b) { const double l = distance(a, b); return l > 1e-12 ? (b - a) * (1 / l) : Point{1, 0}; };
        const bool whole = closedLine(line); // then the arc goes in through the layer
        s.in = arcAt(whole ? freeAfter : freeBefore, line.front(), way(line[0], line[1]), false);
        if (whole && !s.in.empty() && !within(freeBefore, s.in.front().a)) s.in.clear();
        s.out = arcAt(freeAfter, line.back(), way(line[line.size() - 2], line.back()), true);
        const Point begin = s.in.empty() ? line.front() : s.in.front().a;
        const Region ways = intersect(grown(before, 0.03), allowed);
        const auto go = at ? route(ways, *at, begin) : std::nullopt;
        if (at && distance(*at, begin) < 1e-6) s.way = Layer::Way::Stay;
        else if (go) { s.way = Layer::Way::Route; s.route = *go; }
        else { // down where it stands clear of everything, and from there to the cut
            s.way = Layer::Way::Down;
            s.at = begin;
            s.slow = true;
            double nearest = 1e18;
            for (const Region& c : components(subtract(ways, grown(p.solid, r + 0.1)))) for (const Point q : c[0]) if (distance(q, begin) < nearest) if (auto w = route(ways, q, begin)) { nearest = distance(q, begin); s.at = q; s.route = std::move(*w); s.slow = false; }
        }
        // Slower where more of the tool is in the cut than on a straight wall, so that the chip stays as thick.
        std::vector<double> part;
        std::optional<Point> asked;
        for (std::size_t i = 0; i < dots.size(); ++i) {
            const Point q = dots[i];
            if (asked && distance(*asked, q) < 0.08 * r) { part.push_back(part.back()); continue; } // short lines in a curve
            asked = q;
            const double w = engaged(p.solid, dots, i, r);
            all.most = std::max(all.most, w);
            const double f = w <= 1.12 * all.limit ? 1 : std::sin(radians(std::min(90.0, all.limit))) / std::sin(radians(std::min(90.0, w)));
            part.push_back(f > 0.9 ? 1 : f > 0.7 ? 0.8 : f > 0.5 ? 0.6 : 0.4);
        }
        std::size_t start = 0;
        for (std::size_t i = 1; i < dots.size(); ++i) {
            if (i + 1 < dots.size() && (std::max(part[i], part[i + 1]) == part[start] || i - start < 3)) { part[start] = std::min(part[start], std::max(part[i - 1], part[i])); continue; }
            Polyline piece(dots.begin() + static_cast<std::ptrdiff_t>(start), dots.begin() + static_cast<std::ptrdiff_t>(i) + 1);
            s.cuts.emplace_back(withArcs(piece), part[start]);
            start = i;
        }
        at = s.out.empty() ? line.back() : s.out.back().b;
        all.list.push_back(std::move(s));
        p.solid = simplified(subtract(p.solid, strip({thinned(line, 0.001)}, r)), 0.001);
    };

    std::vector<Region> places = components(p.centres);
    while (!places.empty()) {
        const auto next = std::ranges::min_element(places, {}, [&](const Region& c) { double best = at ? 1e18 : 0; if (at) for (const Point q : c[0]) best = std::min(best, distance(q, *at)); return best; });
        const Region room = std::move(*next);
        places.erase(next);
        allowed = grown(room, 0.002);
        if (area(intersect(intersect(grown(room, r), p.solid), p.part)) < 0.05) continue;
        const double wide = inradius(room);
        double round = std::min(m.minRadius > 0 ? m.minRadius : 0.15 * d, 0.85 * wide);
        const auto blocked = grown(p.solid, r - 0.005);
        Region free = opened(subtract(room, blocked), 0.02);
        bool fresh = true; // the tool is somewhere else
        if (wide < 0.05 * d) { all.left = true; continue; } // it would cut with its full width
        if (area(free) < 1e-3) {
            Layer s;
            if (m.entry == RoughEntry::Hole) { s.way = Layer::Way::Down; s.slow = true; s.at = {m.holeX, m.holeY}; free = grown({Planner::circle(s.at, 0.05 * r)}, 0); }
            else {
                s.way = Layer::Way::Spiral;
                const double normal = m.spiralDiameter > 0 ? m.spiralDiameter / 2 : p.tool.mill.centre ? 0.3 * d : 0.48 * d;
                s.ring = std::min(normal, 0.9 * wide);
                if (!p.tool.mill.centre && s.ring < 0.4 * d) { all.left = true; continue; } // it would leave a core
                s.at = middle(grown(room, -0.98 * wide).front());
                free = {Planner::circle(s.at, s.ring)};
            }
            p.solid = subtract(p.solid, grown(free, r));
            at = s.at + (s.way == Layer::Way::Spiral ? Point{s.ring, 0} : Point{});
            all.list.push_back(std::move(s));
            fresh = false;
        }
        if (fresh) at.reset();
        double part = 1;
        bool take = false; // there is only this layer, thick or not
        for (int guard = 0; guard < 20000; ++guard) {
            const auto advance = [&](double by) -> std::optional<Region> {
                const Region ahead = subtract(opened(intersect(grown(free, by), room), round), free);
                std::optional<Region> best;
                double nearest = 1e18;
                for (Region& c : components(ahead)) {
                    if (area(c) < 1e-4 || grown(c, -0.1 * by).empty()) continue;
                    double far_ = 1e18;
                    if (at) for (const Point q : c[0]) far_ = std::min(far_, distance(q, *at)); else far_ = 0;
                    if (far_ < nearest) { nearest = far_; best = std::move(c); }
                }
                return best;
            };
            auto piece = advance(step * part);
            if (!piece) {
                if (part < 0.99) { part = 1; take = true; continue; }
                take = false;
                round *= 0.5;
                if (round < 0.02 * r) break;
                continue;
            }
            const Region nearFree = grown(free, 0.04 * step * part);
            Region after = unite(free, *piece);
            auto lines = joined(clipped(loops(after), nearFree, false));
            std::erase_if(lines, [&](const Polyline& l) { return lengthOf(l) < 0.05 * r; });
            // A thinner layer where the front is hollow and more of the tool gets into the cut.
            double most = 0;
            for (const Polyline& l : lines) {
                std::optional<Point> asked;
                const std::vector<Point> dots = samples(l, 0.3 * r);
                for (std::size_t i = 0; i < dots.size(); ++i) if (!asked || distance(*asked, dots[i]) > 0.2 * r) { asked = dots[i]; most = std::max(most, engaged(p.solid, dots, i, r)); }
            }
            if (most > 1.35 * all.limit && part > 0.3 && !take) { part *= 0.7; continue; }
            for (Polyline& l : lines) cut(std::move(l), free, after);
            free = simplified(after, 0.001);
            part = std::min(1.0, part * 1.2);
            take = false;
        }
        // The walls themselves, where the layers left small ridges.
        for (Polyline& l : p.around(room, false)) {
            if (area(intersect(intersect(strip({l}, r), p.solid), p.part)) < 0.02) continue;
            cut(std::move(l), free, room);
        }
    }
    return all;
}

} // namespace nc::clearing
