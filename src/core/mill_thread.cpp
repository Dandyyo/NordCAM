// Threads that a turning cutter mills in a hole or around a boss.
#include "core/milling.hpp"
#include <algorithm>

namespace nc {

namespace {
constexpr double kPi = std::numbers::pi;
bool sixty(ThreadForm f) { return f == ThreadForm::Metric || f == ThreadForm::Unified || f == ThreadForm::MetricJ; }
double flanksOf(ThreadForm f) { const ThreadShape& s = threadShape(f); return std::tan(radians(s.lead)) + std::tan(radians(s.trail)); }
// From the tip of the cutter to the middle of its lowest tooth.
double toothCentre(const Tool& t) { return t.toothHeight * std::tan(radians(threadShape(t.threadForm).lead)) + t.tipFlat / 2; }
} // namespace

// The way in starts a quarter of a turn below the first one.
double threadMillTip(const Tool& t, double pitch) { return toothCentre(t) + 0.25 * pitch; }
double millThreadDepth(ThreadForm form, double pitch, bool inside, const Tool& tool) {
    const ThreadTooth t = threadTooth(form, pitch, inside);
    const bool nut = inside && sixty(form);
    const double depth = nut ? 0.541266 * pitch : t.depth;
    if (!tool.threadMill()) return depth;
    const double a = radians((threadShape(form).lead + threadShape(form).trail) / 2);
    const double flat = nut ? pitch / 8 : t.flat > 0 ? t.flat : 2 * t.radius * (1 / std::sin(a) - 1) * std::tan(a);
    return std::max(0.01, depth + (flat - tool.tipFlat) / flanksOf(form));
}
bool threadRunsCcw(const Milling& m) { return m.threadUp != m.threadLeft; }
bool threadClimbs(const Milling& m, const Tool& tool) { return (threadRunsCcw(m) != m.threadOutside) == (tool.rotation == Rotation::Cw); }

double threadFlankError(const Operation& op, const Tool& tool) {
    const Milling& m = op.mill;
    const double r = tool.diameter / 2, e = m.threadOutside ? op.threadDiameter / 2 - op.threadDepth + r : op.threadDiameter / 2 + op.threadDepth - r;
    const double lead = op.pitch * std::max(1, op.threadStarts), flank = flanksOf(op.threadForm) / 2;
    if (e <= 0 || op.threadDepth <= 0) return 0;
    // A place on the tooth away from the line through both axes reaches the same radius of the thread at another height.
    double worst = 0;
    for (int i = 0; i <= 24; ++i) {
        const double own = r - op.threadDepth * i / 24;
        if (own <= 0) break;
        for (int k = 1; k <= 60; ++k) {
            const double t = 0.9 * kPi / 2 * k / 60, x = m.threadOutside ? e - own * std::cos(t) : e + own * std::cos(t), y = own * std::sin(t);
            const double at = std::hypot(x, y), deep = m.threadOutside ? e - at : at - e; // how far out the tooth would be here
            if (deep < r - op.threadDepth || x <= 0) continue;
            worst = std::max(worst, std::atan2(y, x) * lead / (2 * kPi) - (own - deep) * flank);
        }
    }
    return worst;
}

Solid stockSolid(const Job& job, const std::function<Solid(int rays)>& make) {
    Solid s = make(Solid::kRays);
    double pitch = 1e9;
    for (const Operation& o : job.operations) if (o.process == Process::MillThread && o.pitch > 0) pitch = std::min(pitch, o.pitch);
    const double finer = std::pow(s.step() / (pitch / 8), 2);
    return finer > 1.1 ? make(static_cast<int>(Solid::kRays * std::min(3.0, finer))) : s; // more would be slow to play
}

std::expected<Toolpath, std::string> makeMillThread(const Operation& op, const Tool& tool, const Reach& stock, const Machine& machine) {
    const Milling& m = op.mill;
    const bool inside = !m.threadOutside, comp = m.compensation;
    if (!tool.threadMill()) return std::unexpected("Choose a thread mill.");
    if (const std::string p = tool.problem(); !p.empty()) return std::unexpected(p);
    if (m.holes.empty()) return std::unexpected("Choose where the threads are.");
    if (op.depth <= 0) return std::unexpected("The depth must be positive.");
    if (op.clearance <= 0) return std::unexpected("The clearance must be positive.");
    if (m.count < 1) return std::unexpected("The number of places must be at least 1.");
    if (op.rpm <= 0) return std::unexpected("The spindle speed must be positive.");
    if (m.feed <= 0) return std::unexpected("The feed must be positive.");
    if (op.pitch <= 0 || op.threadDepth <= 0 || op.threadDiameter <= 0) return std::unexpected("The diameter, the pitch and the depth of the thread must be positive.");
    if (m.sideCuts < 1 || m.nullCuts < 0) return std::unexpected("The number of cuts is not valid.");
    if (const std::string p = millPlaneProblem(m, machine); !p.empty()) return std::unexpected(p);
    const bool rowed = tool.mill.form == MillForm::ThreadMulti;
    if (rowed && std::abs(tool.pitchMax - op.pitch) > 0.001) return std::unexpected("The pitch of the thread mill is not the pitch of the thread.");
    const double r = tool.diameter / 2, taper = threadShape(op.threadForm).taper, sign = inside ? 1 : -1;
    // The hole or the outside of the boss at a height; a taper gets narrower towards the tip of a tool, as a cone does inside,
    // and a boss gets wider.
    const auto crest = [&](double z) { return op.threadDiameter / 2 - sign * taper * (m.top - z); };

    const int starts = std::max(1, op.threadStarts), rows = rowed ? std::max(1, tool.mill.rows) : 1;
    const double lead = op.pitch * starts, tooth = toothCentre(tool);
    const bool ccw = threadRunsCcw(m), left = inside == ccw;
    const double way = ccw ? 1 : -1, rise = m.threadUp ? lead : -lead; // the angle and the height for each turn

    Toolpath path;
    if (tool.pitchMin > 0 && (op.pitch < tool.pitchMin - 0.001 || op.pitch > tool.pitchMax + 0.001)) path.warnings.emplace_back("The pitch is outside what the thread mill is made for.");
    if (std::abs(flanksOf(tool.threadForm) - flanksOf(op.threadForm)) > 0.01) path.warnings.emplace_back("The thread mill is made for another thread form.");
    if (op.threadDepth > tool.toothHeight + 0.01) path.warnings.emplace_back("The teeth are lower than the thread is deep.");
    if (rowed && taper > 0 && std::abs(threadShape(tool.threadForm).taper - taper) > 1e-6) path.warnings.emplace_back("A tapered thread needs a thread mill with the same taper, or one with a single tooth.");

    // The heights of the tip where a turn starts at the lowest place. More rows cut more of the length in the same turn.
    const double sweep = inside ? (comp ? 0.125 : 0.25) : 0.1; // of a turn, on the way in and on the way out
    double low = m.top - op.depth - tooth;
    if (m.toTip) low = m.top - op.depth + std::abs(rise) * sweep;
    const double end = m.top + tooth; // the lowest tooth is over the surface here
    std::vector<double> levels;
    int turns = 1;
    if (rowed) for (double z = low; levels.empty() || z + tooth < m.top - 1e-6; z += rows * op.pitch) levels.push_back(z);
    else { levels = {low}; turns = std::max(1, static_cast<int>(std::ceil((end - low) / lead - 1e-6))); }
    if (!m.threadUp) std::ranges::reverse(levels);

    std::vector<double> cuts;
    for (int k = 1; k <= m.sideCuts; ++k) { const double part = static_cast<double>(k) / m.sideCuts; cuts.push_back(op.threadDepth * (m.evenChip ? std::sqrt(part) : part)); }
    for (int k = 0; k < m.nullCuts; ++k) cuts.push_back(op.threadDepth);

    // From the middle of the thread to the middle of the tool, for the tooth at the tip.
    const auto ring = [&](double tip, double deep) { return crest(tip + tooth) + sign * (deep - r); };
    if (inside && (2 * r > 2 * crest(low + tooth) - 0.02 || ring(low, cuts.front()) < 0.01)) return std::unexpected("The thread mill does not fit in the hole.");
    path.stations = placesOf(m, machine);
    double over = m.top;
    for (const MillStation& s : path.stations) { // the rim of the hole, or the boss
        Region round;
        for (const Hole& h : s.holes) round = unite(round, grown({{{h.x - 1e-3, h.y - 1e-3}, {h.x + 1e-3, h.y - 1e-3}, {h.x + 1e-3, h.y + 1e-3}, {h.x - 1e-3, h.y + 1e-3}}}, op.threadDiameter / 2 + (inside ? std::max(op.threadDepth, stock.solid ? stock.solid->step() : 0) : 0)));
        over = startHeight(op, stock, machine, over, round, {s.angle});
    }
    if (over > m.top) path.notes.emplace_back("The stock stands higher than the surface here, and the thread is not cut in what stands over it.");
    path.retract = over + op.clearance;
    path.safe = std::max(highest(stock, m), over) + op.clearance;
    path.bottom = low - std::abs(rise) * sweep;
    path.tableRadius = comp ? r : 0;

    const double between = path.retract < path.safe - 1e-6 ? path.safe : path.retract;
    double reach = 0;
    for (MillStation& s : path.stations) {
        Point3 at{};
        const auto go = [&](MoveKind kind, Point3 p, double f) { if (s.moves.empty() || distance(at, p) > 1e-9) s.moves.push_back({kind, p, {}, false, f}); at = p; };
        for (std::size_t i = 0; i < s.holes.size(); ++i) {
            const Hole h = s.holes[i];
            const auto polar = [&](double from, double angle, double z) { return Point3{h.x + from * std::cos(angle), h.y + from * std::sin(angle), z}; };
            bool first = true;
            for (const double level : levels) for (const double deep : cuts) for (int start = 0; start < starts; ++start) {
                const double begin = m.threadUp ? level : level + turns * lead, a0 = 2 * kPi * start / starts;
                const double e0 = ring(begin, deep), e1 = ring(begin + turns * rise, deep);
                const double slow = inside && m.innerFeed ? std::max(0.05, e0 / (e0 + r)) : 1;
                // An arc from here, around a middle, with the edge of the cutter on the side of the wall. `out`: it curves away from the work.
                const auto arc = [&](Point3 to, Point3 middle, bool against, bool out) {
                    const double own = std::hypot(to.x - middle.x, to.y - middle.y);
                    MillMove k{MoveKind::Arc, to, middle, against, m.feed * slow};
                    if (comp) { const double grow = (own + (out || inside ? r : -r)) / own; k.edge = Point3{middle.x + (to.x - middle.x) * grow, middle.y + (to.y - middle.y) * grow, to.z}; k.edgeCentre = middle; }
                    s.moves.push_back(k);
                    at = to;
                };
                // The way in ends at the start of the first turn, and the way out begins at the end of the last one, at the same angle.
                Point3 in, out, inEdge;
                double inZ = 0, small = 0;
                if (inside) { in = Point3{h.x, h.y, begin - rise * sweep}; out = Point3{h.x, h.y, begin + turns * rise + rise * sweep}; }
                else {
                    // A quarter of a circle that touches the boss. It is large enough for the tool to stand free at its end.
                    const double room = deep + 1;
                    for (small = 1; std::hypot(e0 + small, small) - e0 < room; small += 0.5) {}
                    inZ = rise * std::atan2(small, e0 + small) / (2 * kPi);
                }
                const Point3 touch0 = polar(e0, a0, begin), touch1 = polar(e1, a0, begin + turns * rise);
                const auto side = [&](double e, double sgn, double z, double more) { // the end of that quarter, or of its line
                    const Point3 c = polar(e + small, a0, z);
                    return Point3{c.x - sgn * way * small * -std::sin(a0) + more * std::cos(a0), c.y - sgn * way * small * std::cos(a0) + more * std::sin(a0), z};
                };
                const double line = comp ? std::max(1.0, 0.3 * tool.diameter) : 0;
                if (!inside) { in = side(e0, 1, begin - inZ, line); out = side(e1, -1, begin + turns * rise + inZ, line); }
                // To the start: over everything the first time, and beside the work between the cuts.
                if (first) {
                    go(MoveKind::Rapid, {in.x, in.y, i == 0 ? path.safe : between}, 0);
                    go(MoveKind::Rapid, {in.x, in.y, path.retract}, 0);
                    first = false;
                } else if (inside) go(MoveKind::Rapid, {h.x, h.y, at.z}, 0);
                else {
                    // Another start of the thread may be on the other side of the boss.
                    const Point a{at.x, at.y}, b{in.x, in.y}, d = b - a;
                    const double l2 = d.z * d.z + d.x * d.x, t = l2 > 1e-12 ? std::clamp(((h.x - a.z) * d.z + (h.y - a.x) * d.x) / l2, 0.0, 1.0) : 0;
                    if (std::hypot(a.z + d.z * t - h.x, a.x + d.x * t - h.y) < crest(low) + r + 0.5) go(MoveKind::Rapid, {at.x, at.y, path.retract}, 0);
                    go(MoveKind::Rapid, {in.x, in.y, at.z}, 0);
                }
                go(MoveKind::Rapid, in, 0);
                const Point3 half = polar(e0 / 2, a0, begin);
                if (inside) {
                    // Half a circle from the middle of the hole. It follows the thread exactly, because the angle around the
                    // middle grows evenly with the height. With G41 and G42 a line replaces the first half of it.
                    const Point3 mid = polar(e0 / std::numbers::sqrt2, a0 - way * kPi / 4, begin - rise / 8);
                    if (comp) {
                        MillMove k{MoveKind::Feed, mid, {}, false, m.feed * slow};
                        const double grow = (e0 / 2 + r) / (e0 / 2);
                        k.edge = Point3{half.x + (mid.x - half.x) * grow, half.y + (mid.y - half.y) * grow, mid.z};
                        k.compensation = left ? 1 : 2;
                        s.moves.push_back(k);
                        at = mid;
                    } else arc(mid, half, ccw, false);
                    arc(touch0, half, ccw, false);
                } else {
                    if (comp) {
                        const Point3 p = side(e0, 1, begin - inZ, 0), c = polar(e0 + small, a0, begin);
                        MillMove k{MoveKind::Feed, p, {}, false, m.feed};
                        const double grow = (small + r) / small;
                        k.edge = Point3{c.x + (p.x - c.x) * grow, c.y + (p.y - c.y) * grow, p.z};
                        k.compensation = left ? 1 : 2;
                        s.moves.push_back(k);
                        at = p;
                    }
                    arc(touch0, polar(e0 + small, a0, begin), !ccw, true);
                }
                // Quarters of a turn, and shorter pieces for a taper, where the radius changes on the way.
                const int pieces = taper > 0 ? 16 : 4;
                for (int k = 1; k <= turns * pieces; ++k) {
                    const double done = static_cast<double>(k) / pieces, z = begin + rise * done;
                    const Point3 to = polar(ring(z, deep), a0 + way * 2 * kPi * done, z);
                    Point3 middle{h.x, h.y, z};
                    if (taper > 0) { // the middle that is as far from both ends, next to the one of the thread
                        const double dx = to.x - at.x, dy = to.y - at.y, l = std::hypot(dx, dy), off = ((at.x + to.x) / 2 - h.x) * dx / l + ((at.y + to.y) / 2 - h.y) * dy / l;
                        middle.x += dx / l * off;
                        middle.y += dy / l * off;
                    }
                    arc(to, middle, ccw, false);
                }
                if (inside) {
                    const double e = e1;
                    const Point3 centre = polar(e / 2, a0, touch1.z), mid = polar(e / std::numbers::sqrt2, a0 + way * kPi / 4, touch1.z + rise / 8);
                    arc(mid, centre, ccw, false);
                    if (comp) { MillMove k{MoveKind::Feed, out, {}, false, m.feed * slow}; k.edge = out; k.compensation = 3; s.moves.push_back(k); at = out; }
                    else arc(out, centre, ccw, false);
                } else {
                    arc(side(e1, -1, out.z, 0), polar(e1 + small, a0, out.z), !ccw, true);
                    if (comp) { MillMove k{MoveKind::Feed, out, {}, false, m.feed}; k.edge = out; k.compensation = 3; s.moves.push_back(k); at = out; }
                }
                reach = std::max({reach, std::abs(h.y) + (inside ? e0 : std::hypot(e0 + small, small) + line)});
            }
            if (inside) go(MoveKind::Rapid, {h.x, h.y, at.z}, 0);
            go(MoveKind::Rapid, {at.x, at.y, path.retract}, 0);
            go(MoveKind::Rapid, {at.x, at.y, i + 1 == s.holes.size() ? path.safe : between}, 0);
        }
        s.holes.clear(); // no cycle for this one
    }
    if (const double wrong = threadFlankError(op, tool); wrong > 0.03 * op.pitch) path.warnings.emplace_back("The cutter is large for this thread, and makes the groove wider than its own tooth. Use a smaller one, or check the thread with a gauge.");
    if (machine.turns() && machine.travel[1] > 0 && reach > machine.travel[1] / 2) path.warnings.emplace_back("Y is outside the travel of the machine.");
    return path;
}

} // namespace nc
