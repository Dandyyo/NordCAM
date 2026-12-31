// Clearing an area: pockets with islands, open sides, the material around a shape, and flats. The tool is moved by
// its centre inside the area where it fits, in rings or in rows, one depth at a time.
#include "core/mill_area.hpp"

namespace nc {
using namespace clearing;

namespace {
Polyline hullOf(std::vector<Point> p) { // against the clock
    std::ranges::sort(p, {}, [](Point q) { return std::pair{q.z, q.x}; });
    Polyline out;
    for (int turn = 0; turn < 2; ++turn, std::ranges::reverse(p)) {
        const std::size_t first = out.size();
        for (const Point q : p) {
            while (out.size() >= first + 2) { const Point a = out[out.size() - 1] - out[out.size() - 2], b = q - out.back(); if (a.z * b.x - a.x * b.z > 0) break; out.pop_back(); }
            out.push_back(q);
        }
        out.pop_back();
    }
    return out;
}
// What stands above a height in a tilted plane, seen along the tool. The workpiece is a prism along the spindle.
Polyline above(const Polyline& across, const Reach& s, double tilt, double height) {
    const double u = std::cos(radians(tilt)), v = std::sin(radians(tilt));
    std::vector<Point3> low, all;
    for (const Point q : across) for (const double z : {s.front, s.back}) low.push_back({u * q.z - v * z, q.x, v * q.z + u * z});
    const std::size_t n = low.size();
    const auto edge = [&](Point3 a, Point3 b) { if ((a.z - height) * (b.z - height) < 0) all.push_back(lerp(a, b, (height - a.z) / (b.z - a.z))); };
    for (std::size_t i = 0; i < n; ++i) {
        if (low[i].z >= height) all.push_back(low[i]);
        edge(low[i], low[(i + 2) % n]);
        if (i % 2 == 0) edge(low[i], low[i + 1]);
    }
    std::vector<Point> flat;
    for (const Point3 q : all) flat.push_back({q.x, q.y});
    return flat.size() < 3 ? Polyline{} : hullOf(std::move(flat));
}
} // namespace
Region stockOutline(const Reach& s, const Milling& m, double height, bool turns) {
    if (m.turning && m.plane == MillPlane::Around) { // rolled out: all the way round, with the shapes in the middle
        std::optional<Box> b;
        Region all;
        for (const Profile& p : m.shapes) all.push_back(toPolyline(p, 0.05));
        b = bounds(all);
        const double middle = b ? (b->xMin + b->xMax) / 2 : 0, half = std::numbers::pi * rolledRadius(m);
        return rectangle({-s.front, -s.back, middle - half, middle + half});
    }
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
        if (m.plane == MillPlane::Tilted) { if (Polyline q = above(p, s, m.tilt, height); q.size() > 2) out = unite(out, {std::move(q)}); continue; }
        if (m.plane == MillPlane::Front) { out = unite(out, {p}); continue; }
        if (const auto b = bounds(intersect({p}, rectangle({std::max(height, 0.0), 1e5, -1e5, 1e5})))) side = std::max({side, -b->xMin, b->xMax});
    }
    if (m.plane == MillPlane::Around && side > 0) out = rectangle({-s.front, -s.back, -side, side});
    return out;
}

double thinChipFactor(double sideStep, double diameter) {
    const double part = std::clamp(sideStep / diameter, 1e-3, 0.5);
    return 1 / (2 * std::sqrt(part * (1 - part)));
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
    if (const std::string p = millPlaneProblem(m, machine); !p.empty()) return std::unexpected(p);
    if (op.depth - m.floorStock <= 0) return std::unexpected("The depth must be positive.");
    if (m.depths.empty() && op.depthOfCut <= 0) return std::unexpected("The depth of cut must be positive.");
    if (op.finishStock < 0 || m.floorStock < 0) return std::unexpected("The stock that is left cannot be negative.");
    if (m.rampAngle <= 0 || m.rampAngle >= 45) return std::unexpected("The ramp angle must be between 0 and 45 degrees.");
    const double r = tool.largest() / 2;
    if (m.sideStep < 0.02 * r || m.sideStep > 2 * r) return std::unexpected("The stepover must be positive, and not wider than the tool.");
    const bool dynamic = op.process == Process::MillDynamic;
    if (dynamic && m.sideStep > r) return std::unexpected("A dynamic cut cannot be wider than half the tool.");
    if (dynamic && (m.minRadius < 0 || m.lift < 0 || m.linkFeed <= 0)) return std::unexpected("The smallest radius and the lift cannot be negative, and the feed on the way back must be positive.");
    if (m.before > 0 && m.before <= 2 * r) return std::unexpected("The tool before this one must be larger.");
    std::vector<double> levels = millLevels(op, tool);
    if (m.above < 0) return std::unexpected("The start above the surface cannot be negative.");
    for (std::size_t i = 0; i < levels.size(); ++i) if (levels[i] <= (i ? levels[i - 1] : -m.above) + 1e-9) return std::unexpected("The depths must be positive, and each one deeper than the one before.");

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
    // The first cut starts at the surface or over it, and never down in the stock.
    const Region outline0 = stockOutline(stock, m, m.top, machine.turns());
    Region cleared = drawn.empty() ? outline0 : grown(drawn, -kBeside);
    if (m.area != RoughArea::Face) { // without the corners that this tool does not reach, where an earlier one may have left some too
        const Region free = m.area == RoughArea::Outside ? subtract(grown(outline0, 4 * r), drawn) : drawn;
        const Region reached = grown(grown(free, -r - op.finishStock), r - kBeside);
        if (!reached.empty()) cleared = m.area == RoughArea::Outside ? intersect(reached, outline0) : reached;
    }
    const double begin = startHeight(op, stock, machine, m.top + m.above, cleared, placeAngles(m));
    if (begin > m.top + m.above) {
        Operation higher = op;
        higher.mill.above = begin - m.top;
        levels = millLevels(higher, tool);
        path.notes.emplace_back(kStartsHigher);
    }
    path.retract = begin + op.clearance;
    path.safe = std::max(highest(stock, m), begin) + op.clearance;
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
            if (std::hypot(at.x - s.a.z, at.y - s.a.x) > 0.002) go(MoveKind::Feed, {s.a.z, s.a.x, at.z}, m.feed); // an arc is only right from where it starts
            done += nc::lengthOf(s);
            const double z = from + (to - from) * done / std::max(1e-12, all);
            MillMove k{s.center ? MoveKind::Arc : MoveKind::Feed, {s.b.z, s.b.x, z}, {}, s.ccw, m.feed};
            if (s.center) k.centre = Point3{s.center->z, s.center->x, z};
            if (distance(k.to, at) > 1e-6) moves.push_back(k);
            at = k.to;
        }
    };
    const double slope = std::tan(radians(m.rampAngle));
    const auto spiralDown = [&](Point middle, double ring, double a, double start, double z) {
        const double way = m.climb == (tool.rotation == Rotation::Cw) ? 1 : -1;
        const auto place = [&](int i) { const double t = a + way * 2 * kPi * i / 3; return middle + Point{ring * std::cos(t), ring * std::sin(t)}; };
        over(place(0));
        go(MoveKind::Rapid, {at.x, at.y, std::min(at.z, start)}, 0);
        const int n = 3 * std::max(1, static_cast<int>(std::ceil((at.z - z) / (2 * kPi * ring * slope) - 1e-9)));
        const double high = at.z;
        for (int i = 1; i <= n + 3; ++i) {
            const Point p = place(i);
            at = {p.z, p.x, i >= n ? z : high + (z - high) * i / n};
            moves.push_back({MoveKind::Arc, at, Point3{middle.z, middle.x, at.z}, way > 0, m.feed});
        }
    };
    const double thin = dynamic && op.thinChips ? thinChipFactor(m.sideStep, 2 * r) : 1;
    Layers layers;
    std::vector<Step> steps;
    Region seen;
    double from = begin;
    bool narrow = false, cut = false, small = false;
    for (const double depth : levels) {
        const double z = m.top - depth;
        const Region outline = stockOutline(stock, m, z, machine.turns());
        if ((steps.empty() && layers.list.empty()) || outline != seen) {
            const Region part = m.area == RoughArea::Outside ? subtract(outline, drawn) : drawn.empty() ? outline : drawn;
            Planner p{op, tool, r, flat, m.sideStep, 0, part, outline, open, m.area == RoughArea::Face && drawn.empty()};
            if (m.area == RoughArea::Face && !drawn.empty()) { // a flat with all its sides open is cut from the outside, like a whole stock
                const auto sides = clipped(loops(drawn), unite(strip(open, 0.03), {}), false);
                double shut = 0;
                for (const Polyline& l : sides) shut += lengthOf(l);
                if (shut < 0.1) { p.whole = true; p.part = intersect(drawn, outline); }
            }
            if (dynamic) { p.prepare(); layers = dynamicLayers(p); } else p.plan();
            steps = std::move(p.steps);
            small = small || p.smallLeads;
            seen = outline;
            // Places as wide as half the tool that were not reached.
            const Region left = grown(subtract(subtract(intersect(p.part, outline), strip(p.walls, op.finishStock + 0.05)), grown(p.centres, r)), -0.3 * r);
            narrow = narrow || (!p.rest && area(left) > 0.01);
        }
        const double start = std::min(from + 0.5, from + op.clearance);
        path.engagement = std::max(path.engagement, layers.most);
        path.engagementLimit = layers.limit;
        narrow = narrow || layers.left;
        const auto shape = [&](const Profile& p, double feed, bool heavy = false) {
            const std::size_t first = moves.size();
            along(p, z, z);
            for (std::size_t i = first; i < moves.size(); ++i) { moves[i].feed = feed; moves[i].heavy = heavy; }
        };
        for (const Layer& s : layers.list) {
            cut = true;
            switch (s.way) {
            case Layer::Way::Stay: break;
            case Layer::Way::Swing: { // up and down on the way
                const std::size_t first = moves.size();
                const double all = nc::lengthOf(s.swing), rise = std::min(all / 3, 6 * m.lift);
                along(stretch(s.swing, 0, rise), z, z + m.lift);
                along(stretch(s.swing, rise, all - rise), z + m.lift, z + m.lift);
                along(stretch(s.swing, all - rise, all), z + m.lift, z);
                for (std::size_t i = first; i < moves.size(); ++i) moves[i].feed = m.linkFeed;
                break;
            }
            case Layer::Way::Route:
                go(MoveKind::Feed, {at.x, at.y, z + m.lift}, m.linkFeed);
                for (const Point p : s.route) go(MoveKind::Feed, {p.z, p.x, z + m.lift}, m.linkFeed);
                go(MoveKind::Feed, {at.x, at.y, z}, m.linkFeed);
                break;
            case Layer::Way::Down:
                over(s.at);
                go(MoveKind::Rapid, {at.x, at.y, std::min(at.z, s.slow ? start : z + op.clearance)}, 0);
                go(MoveKind::Feed, {at.x, at.y, z}, m.plungeFeed);
                for (const Point p : s.route) go(MoveKind::Feed, {p.z, p.x, z}, m.linkFeed);
                break;
            case Layer::Way::Spiral: spiralDown(s.at, s.ring, 0, start, z); break;
            }
            shape(s.in, m.feed * thin);
            for (const auto& [p, factor] : s.cuts) shape(p, m.feed * thin * factor, factor < 1);
            shape(s.out, m.feed * thin);
        }
        for (const Step& s : steps) {
            cut = true;
            const Profile line = s.exact.empty() ? withArcs(s.line) : s.exact;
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
                spiralDown(s.at, s.ring, length(d) > 1e-6 ? std::atan2(d.x, d.z) : 0, start, z);
                break;
            }
            case Enter::Ramp: {
                over(first);
                go(MoveKind::Rapid, {at.x, at.y, std::min(at.z, start)}, 0);
                const double all = nc::lengthOf(line), high = at.z;
                const double todo = (high - z) / slope;
                if (s.exact.empty() && closedLine(s.line)) {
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
    if (small) path.notes.emplace_back("There is no room for the whole entry or exit along a part of the wall, so it is smaller or left out there.");
    finishMillPath(path, op, std::move(moves), machine);
    return path;
}

} // namespace nc
