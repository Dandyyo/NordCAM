// Clearing an area: pockets with islands, open sides, the material around a shape, and flats. The tool is moved by
// its centre inside the area where it fits, in rings or in rows, one depth at a time.
#include "core/mill_model.hpp"
#include "core/progress.hpp"

namespace nc {
using namespace clearing;

namespace {
constexpr const char* kNothingLeft = "There is nothing left here that the tool can reach. A few tenths of a millimetre on a wall are too little to be seen.";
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
    const bool model = m.area == RoughArea::Model;
    if (m.shapes.empty() && m.area != RoughArea::Face && !model) return std::unexpected("Select the shape to machine.");
    if (model) {
        if (!op.model) return std::unexpected("Select a model, or the faces on it that are to be milled.");
        if (!stock.model || stock.model->triangles.empty()) return std::unexpected("The model of this operation is gone. Select another one and press Redo.");
        if (!m.faces.empty() && m.faceCount != stock.model->faceCount) return std::unexpected("The model has changed since the faces were selected. Select them again and press Redo.");
        if (cutsTurning(op)) return std::unexpected("The C axis has to be locked to mill directly on a model.");
    }
    if (m.onlyLeft && cutsTurning(op)) return std::unexpected("The C axis has to be locked to mill only what is left.");
    if (m.stepUp < 0 || m.leftOver < 0) return std::unexpected("The height of the steps and the stock that counts as left cannot be negative.");
    const bool typed = !model || m.height == MillTop::Own; // on a model the heights come from the stock and the model
    if (op.clearance <= 0) return std::unexpected("The clearance must be positive.");
    if (m.count < 1) return std::unexpected("The number of places must be at least 1.");
    if (op.rpm <= 0) return std::unexpected("The spindle speed must be positive.");
    if (m.feed <= 0 || m.plungeFeed <= 0) return std::unexpected("The feed must be positive.");
    if (const std::string p = millPlaneProblem(m, machine); !p.empty()) return std::unexpected(p);
    if (typed && op.depth - m.floorStock <= 0) return std::unexpected("The depth must be positive.");
    if (m.depths.empty() && op.depthOfCut <= 0) return std::unexpected("The depth of cut must be positive.");
    if (op.finishStock < 0 || m.floorStock < 0) return std::unexpected("The stock that is left cannot be negative.");
    if (m.rampAngle <= 0 || m.rampAngle >= 45) return std::unexpected("The ramp angle must be between 0 and 45 degrees.");
    const double r = tool.largest() / 2;
    if (m.sideStep < 0.02 * r || m.sideStep > 2 * r) return std::unexpected("The stepover must be positive, and not wider than the tool.");
    const bool dynamic = op.process == Process::MillDynamic;
    if (dynamic && m.sideStep > r) return std::unexpected("A dynamic cut cannot be wider than half the tool.");
    if (dynamic && (m.minRadius < 0 || m.lift < 0 || m.linkFeed <= 0)) return std::unexpected("The smallest radius and the lift cannot be negative, and the feed on the way back must be positive.");
    if (m.backFeed < 0 || m.entryRpm < 0 || m.entryDwell < 0 || m.firstMore < 0 || m.stayDown < 0) return std::unexpected("The feeds, the speed, the wait and the distances cannot be negative.");
    if (!model && m.before > 0 && m.before <= 2 * r) return std::unexpected("The tool before this one must be larger.");
    const bool plunges = !dynamic && m.way == RoughWay::Plunge;
    if (plunges && model) return std::unexpected("Plunging needs a shape. On a model, choose another way of the tool.");
    if (m.slotFeed < 5 || m.cornerFeed < 5 || m.stepFeed < 5) return std::unexpected("A part of the feed must be at least 5 %.");
    if (m.ringRadius < 0 || m.leastStep < 0) return std::unexpected("The radius of the corners and the lowest step cannot be negative.");
    std::vector<double> levels = typed ? millLevels(op, tool) : std::vector<double>{};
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
    // On a model it is known what the tool can reach at every height. There, and in rest milling, it is known what stands of the stock.
    std::optional<Reachable> reachable;
    std::optional<Standing> standing;
    double least = 0; // what is thinner than this is not cut
    std::vector<double> flats;
    const double edges = tool.millProfile().back().z; // how high they reach
    double top = m.top;
    const double ready = model ? 0.05 : m.onlyLeft ? 0.1 : 0; // of the time, as it was measured
    if (model || m.onlyLeft) {
        const Telling first(0, ready);
        const double round = std::max(r, m.minRadius), past = 2 * r + std::max(0.2, m.overlap) + 2.5 * round + 2;
        const auto all = bounds(unite(stockOutline(stock, m, highest(stock, m) - 0.01, machine.turns()), stockOutline(stock, m, -1e4, machine.turns())));
        if (!all) return std::unexpected("There is no stock here.");
        const Box box{all->zMin - past, all->zMax + past, all->xMin - past, all->xMax + past};
        standing.emplace(op, tool, stock, machine, box);
        least = std::max({m.leftOver, standing->blur(), 0.02});
        if (model) {
            std::optional<Region> border;
            if (!drawn.empty()) {
                border = grown(drawn, m.border == BorderAt::Inside ? -r : m.border == BorderAt::Past ? r : 1e-3);
                if (border->empty()) return std::unexpected("There is no room for the tool inside the shape.");
            }
            reachable.emplace(op, tool, stock, machine, box, border);
            if (!reachable->found()) return std::unexpected("Select a model, or the faces on it that are to be milled.");
            for (const double f : reachable->flats()) flats.push_back(f + m.floorStock);
        }
        if (!typed) {
            const auto low = reachable->lowest(*standing, least);
            top = standing->highest(grown(reachable->at(highest(stock, m)), r));
            if (!low || top < *low + 1e-3) return std::unexpected(kNothingLeft);
            Operation deep = op;
            deep.depth = top - *low + m.floorStock;
            deep.mill.above = 0;
            deep.depthOfCut = std::min(op.depthOfCut, edges); // the shank would go into what stands there
            levels = millLevels(deep, tool);
            if (m.lastCut <= 0) { levels.clear(); for (const double z : deepCuts(top, *low, deep.depthOfCut, flats)) levels.push_back(top - z); }
        }
    }
    // The first cut starts at the surface or over it, and never down in the stock.
    const Region outline0 = stockOutline(stock, m, m.top, machine.turns());
    Region cleared = drawn.empty() ? outline0 : grown(drawn, -kBeside);
    if (m.area != RoughArea::Face) { // without the corners that this tool does not reach, where an earlier one may have left some too
        const Region free = m.area == RoughArea::Outside ? subtract(grown(outline0, 4 * r), drawn) : drawn;
        const Region reached = grown(grown(free, -r - op.finishStock), r - kBeside);
        if (!reached.empty()) cleared = m.area == RoughArea::Outside ? intersect(reached, outline0) : reached;
    }
    const double begin = [&] {
        const Telling first(0, ready); // what the tool reaches tells how far it has come, and that is not the whole toolpath
        if (!model) return startHeight(op, stock, machine, m.top + m.above, cleared, placeAngles(m));
        return !typed ? top : std::max(top + m.above, standing->highest(grown(reachable->at(top + m.above), r)));
    }();
    if (typed && begin > m.top + m.above + (model ? 0.02 : 0)) {
        Operation higher = op;
        higher.mill.above = begin - m.top;
        levels = millLevels(higher, tool);
        path.notes.emplace_back(kStartsHigher);
    }
    if (plunges) levels = {levels.back()}; // all the way down at once
    path.retract = begin + op.clearance;
    path.safe = std::max(highest(stock, m), begin) + op.clearance;
    path.bottom = top - levels.back();
    double deepest = 0;
    for (std::size_t i = 0; i < levels.size(); ++i) deepest = std::max(deepest, levels[i] - (i ? levels[i - 1] : top - begin));
    if (deepest > edges + 0.01 && !plunges) path.warnings.emplace_back("The cuts are deeper than the cutting edges of the tool are long.");
    else if (!typed && op.depthOfCut > edges + 0.01) path.notes.emplace_back("The depth of cut is limited to the length of the cutting edges.");
    const Nose nose = Nose::of(tool); // a lead angle or a taper makes the tool wider than its flat bottom
    const double flat = std::max(nose.flat, 0.4 * std::min(r, tool.diameter / 2));
    if (nose.flat > 0 && m.sideStep > 2 * nose.flat + 1e-9) path.warnings.emplace_back("The stepover is wider than the flat bottom of the tool, and leaves ridges.");

    std::vector<MillMove> moves;
    double pace = 1; // the part of the feed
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
            if (std::hypot(at.x - s.a.z, at.y - s.a.x) > 0.002) go(MoveKind::Feed, {s.a.z, s.a.x, at.z}, m.feed * pace); // an arc is only right from where it starts
            done += nc::lengthOf(s);
            const double z = from + (to - from) * done / std::max(1e-12, all);
            MillMove k{s.center ? MoveKind::Arc : MoveKind::Feed, {s.b.z, s.b.x, z}, {}, s.ccw, m.feed * pace};
            k.heavy = pace < 1;
            if (s.center) k.centre = Point3{s.center->z, s.center->x, z};
            if (distance(k.to, at) > 1e-6) moves.push_back(k);
            at = k.to;
        }
    };
    const double slope = std::tan(radians(m.rampAngle));
    std::vector<std::size_t> awake; // the first move after each spiral
    const bool slowDown = m.entryRpm > 0 && !cutsTurning(op);
    const auto spiralDown = [&](Point middle, double ring, double a, double start, double z) {
        const std::size_t first = moves.size();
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
        if (slowDown) { moves[std::max<std::size_t>(1, first)].rpm = m.entryRpm; awake.push_back(moves.size()); }
    };
    const double thin = dynamic && op.thinChips ? thinChipFactor(m.sideStep, 2 * r) : 1;
    Layers layers;
    std::vector<Step> steps;
    Region seen;
    double from = begin;
    std::vector<Point> holes;
    bool coreless = false, split = false, shifted = false;
    bool narrow = false, cut = false, small = false, noHole = false;
    std::vector<double> heights;
    for (const double depth : levels) heights.push_back(top - depth);
    // Where the centre cannot be because the holder would touch what stands there, which is known from what has been cut already.
    std::vector<std::pair<double, double>> wider; // from this far over the tip the tool is this wide
    if (m.holderClear) for (const Polyline& k : holderProfiles(tool)) for (std::size_t i = 1; i < k.size(); ++i) if (const double w = std::max(k[i - 1].x, k[i].x); w > r + 0.005) wider.emplace_back(std::min(k[i - 1].z, k[i].z), w);
    std::vector<std::pair<double, Region>> done0;
    const double tallest = highest(stock, m);
    const auto blocked = [&](double z) {
        Region out;
        for (const auto& [up, w] : wider) {
            const double h = z + up;
            if (h > tallest - 0.01) continue;
            Region stands = standing ? standing->at(h) : stockOutline(stock, m, h, machine.turns());
            if (!standing) for (const auto& [d, gone] : done0) if (d <= h + 1e-6) stands = subtract(stands, gone);
            if (area(stands) > 0.01) out = unite(out, grown(stands, w + 0.5));
        }
        return out;
    };
    const auto overShapes = [&](double z) {
        const Region outline = stockOutline(stock, m, z, machine.turns());
        if (!standing && wider.empty() && (!steps.empty() || !layers.list.empty()) && outline == seen) return;
        const Region part = m.area == RoughArea::Outside ? subtract(outline, drawn) : drawn.empty() ? outline : drawn;
        Planner p{op, tool, r, flat, m.sideStep, 0, part, outline, open, m.area == RoughArea::Face && drawn.empty()};
        if (m.area == RoughArea::Face && !drawn.empty()) { // a flat with all its sides open is cut from the outside, like a whole stock
            const auto sides = clipped(loops(drawn), unite(strip(open, 0.03), {}), false);
            double shut = 0;
            for (const Polyline& l : sides) shut += lengthOf(l);
            if (shut < 0.1) { p.whole = true; p.part = intersect(drawn, outline); }
        }
        p.prepare();
        if (!wider.empty()) {
            if (const Region away = blocked(z); !intersect(away, p.centres).empty()) {
                p.centres = subtract(p.centres, away);
                p.walls = joined(clipped(loops(p.centres), grown(p.allowed, -0.02)));
                p.reachable = grown(p.centres, 0.01);
                p.known = p.centres;
                p.behind.clear();
                p.whole = false;
                shifted = true;
            }
            done0.emplace_back(z, grown(p.centres, r));
        }
        if (standing) p.only(standing->at(z), least);
        if (dynamic && standing && !moves.empty()) p.at = Point{at.x, at.y};
        if (dynamic) layers = dynamicLayers(p); else p.plan();
        steps = std::move(p.steps);
        holes = std::move(p.plunges);
        coreless = coreless || (plunges && !holes.empty() && !p.air && !tool.mill.centre && m.entry != RoughEntry::Hole);
        split = split || p.split;
        small = small || p.smallLeads;
        seen = outline;
        // Places as wide as half the tool that were not reached.
        const Region left = grown(subtract(subtract(intersect(p.part, outline), strip(p.walls, op.finishStock + 0.05)), grown(p.centres, r)), -0.3 * r);
        narrow = narrow || (!p.rest && !shifted && area(left) > 0.01);
    };
    // Every height of a model has an area of its own: what still stands there, and that the tool can reach.
    Region footprint;
    if (model) for (const double z : {begin - 0.01, heights.back()}) for (const Polyline& l : stockOutline(stock, m, z, machine.turns())) if (area({l}) > 0) footprint = unite(footprint, {l}); // the holes in it are open, too
    struct Work { Region can, stands, todo; };
    const auto workAt = [&](double z) {
        const Telling first(0, 0.1); // of what there is to do at this height
        Work w{reachable->at(z), standing->at(z), {}};
        if (!wider.empty()) if (const Region away = blocked(z); !intersect(away, w.can).empty()) { w.can = subtract(w.can, away); shifted = true; }
        const Region under = grown(intersect(w.can, grown(footprint, r + std::max(0.2, m.overlap))), r);
        const Region left = intersect(w.stands, under);
        w.todo = thickerThan(least, reachable->asked() ? intersect(left, *reachable->asked()) : left);
        return w;
    };
    const auto overModel = [&](Work w) {
        const Telling rest(0.1, 1);
        layers = {};
        steps.clear();
        if (area(w.todo) < 0.05) return;
        Planner p{op, tool, r, flat, m.sideStep, 0, {}, footprint, {}};
        p.prepare(std::move(w.can), std::move(w.stands), std::move(w.todo));
        if (dynamic && !moves.empty()) p.at = Point{at.x, at.y};
        if (dynamic) layers = dynamicLayers(p); else p.plan();
        steps = std::move(p.steps);
        split = split || p.split;
        small = small || p.smallLeads;
    };
    const auto cutAt = [&](double z, double part) { // what is planned
        pace = part;
        // Down to here with rapid, and then with feed.
        const auto startOver = [&](Point p) {
            const double high = standing ? std::max(z, standing->over(p)) : from;
            return std::min(high + 0.5, high + op.clearance) + (z > heights.front() - 1e-9 ? m.firstMore : 0);
        };
        const auto startRound = [&](Point middle, double ring) { // what stands beside the hole counts, too
            double start = startOver(middle);
            if (standing) for (int i = 0; i < 24; ++i) start = std::max(start, startOver(middle + Point{ring * std::cos(kPi * i / 12), ring * std::sin(kPi * i / 12)}));
            return start;
        };
        path.engagement = std::max(path.engagement, layers.most);
        path.engagementLimit = layers.limit;
        narrow = narrow || layers.left;
        noHole = noHole || layers.noHole;
        const auto shape = [&](const Profile& p, double feed, bool heavy = false, double up = 0) {
            const std::size_t first = moves.size();
            along(p, z + up, z + up);
            for (std::size_t i = first; i < moves.size(); ++i) { moves[i].feed = feed; moves[i].heavy = heavy; }
        };
        const auto back = [&](const Polyline& route, double up) { // from where it is
            Polyline way{{at.x, at.y}};
            way.insert(way.end(), route.begin(), route.end());
            shape(withArcs(way), m.linkFeed, false, up);
        };
        for (const Layer& s : layers.list) {
            cut = true;
            const bool swings = s.way == Layer::Way::Swing, overIt = m.stayDown > 0 && (swings || s.way == Layer::Way::Route) && (swings ? nc::lengthOf(s.swing) : lengthOf(s.route) + distance({at.x, at.y}, s.route.front())) > m.stayDown;
            if (overIt) { // over the work, and down where it is open
                over(swings ? s.swing.back().b : s.route.back());
                go(MoveKind::Rapid, {at.x, at.y, std::min(at.z, z + std::min(0.5, op.clearance))}, 0);
                go(MoveKind::Feed, {at.x, at.y, z}, m.plungeFeed);
            } else if (s.way != Layer::Way::Down && s.way != Layer::Way::Spiral && at.z < z - 1e-9) go(MoveKind::Feed, {at.x, at.y, z}, m.linkFeed); // up from the cut below before it goes to the side
            if (!overIt) switch (s.way) {
            case Layer::Way::Stay: go(MoveKind::Feed, {at.x, at.y, z}, m.linkFeed); break;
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
                back(s.route, m.lift);
                go(MoveKind::Feed, {at.x, at.y, z}, m.linkFeed);
                break;
            case Layer::Way::Down:
                over(s.at);
                go(MoveKind::Rapid, {at.x, at.y, std::min(at.z, s.slow ? startOver(s.at) : z + op.clearance)}, 0);
                go(MoveKind::Feed, {at.x, at.y, z}, m.plungeFeed);
                back(s.route, 0);
                break;
            case Layer::Way::Spiral: spiralDown(s.at, s.ring, 0, startRound(s.at, s.ring), z); break;
            }
            shape(s.in, m.feed * thin * part);
            for (const auto& [p, factor] : s.cuts) shape(p, m.feed * thin * factor * part, factor < 1);
            shape(s.out, m.feed * thin * part);
        }
        for (std::size_t i = 0; i < holes.size(); ++i) { // and a little off the wall before it goes up
            cut = true;
            const Point q = holes[i];
            over(q);
            go(MoveKind::Rapid, {at.x, at.y, std::min(at.z, startOver(q))}, 0);
            go(MoveKind::Feed, {at.x, at.y, z}, m.plungeFeed);
            if (i) if (const double d = distance(holes[i - 1], q); d < 2 * r) { const Point o = lerp(q, holes[i - 1], std::min(1.0, 0.5 / d)); go(MoveKind::Feed, {o.z, o.x, z}, m.feed); }
        }
        for (const Step& s : steps) {
            cut = true;
            const Profile line = s.exact.empty() ? withArcs(s.line) : s.exact;
            const auto level = [&](double start) { // all of it, and a loop from here and round
                const double all = nc::lengthOf(line);
                if (s.feeds.empty()) { along(start > 0 ? stretch(line, start, start + all) : line, z, z); return; }
                for (double here = start; here < start + all - 1e-6;) {
                    const double f = std::fmod(here, all) / all;
                    const auto k = std::ranges::find_if(s.feeds, [&](const auto& q) { return q.first > f + 1e-7; });
                    const double to = k == s.feeds.end() ? start + all : std::min(start + all, here + (k->first - f) * all);
                    pace = part * (k == s.feeds.end() ? 1 : k->second);
                    along(stretch(line, here, to), z, z);
                    here = to;
                }
                pace = part;
            };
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
                go(MoveKind::Rapid, {at.x, at.y, std::min(at.z, startOver(s.at))}, 0);
                go(MoveKind::Feed, {at.x, at.y, z}, m.plungeFeed);
                break;
            case Enter::Spiral: {
                const Point d = first - s.at;
                spiralDown(s.at, s.ring, length(d) > 1e-6 ? std::atan2(d.x, d.z) : 0, startRound(s.at, s.ring), z);
                break;
            }
            case Enter::Ramp: {
                over(first);
                double start = startOver(first);
                if (standing) for (const Point p : samples(s.line, r / 2)) start = std::max(start, startOver(p));
                go(MoveKind::Rapid, {at.x, at.y, std::min(at.z, start)}, 0);
                const double all = nc::lengthOf(line), high = at.z;
                const double todo = (high - z) / slope;
                if (s.exact.empty() && closedLine(s.line)) {
                    along(stretch(line, 0, todo), high, z);
                    level(todo);
                    continue;
                }
                const double part = std::min(all, 4 * r);
                const int n = 2 * std::max(1, static_cast<int>(std::ceil(todo / (2 * part)))); // it ends where it started
                const Profile there = stretch(line, 0, part), again = reversed(there);
                for (int i = 0; i < n; ++i) along(i % 2 ? again : there, high + (z - high) * i / n, high + (z - high) * (i + 1) / n);
                break;
            }
            }
            go(MoveKind::Feed, {first.z, first.x, z}, m.feed * part);
            level(0);
        }
        if (standing) {
            std::vector<Polyline> lines;
            for (const Step& s : steps) { lines.push_back(s.line); if (s.enter != Enter::Link) lines.push_back({s.at, s.line.front()}); }
            standing->follow(lines, z);
            standing->cut(layers.reached, z);
        }
        from = z;
    };
    double last = begin;
    std::vector<std::vector<double>> ups; // from each cut, the level places and the steps on what leans
    for (const double z : heights) { ups.push_back(model ? heightsUp(z, last, flats, m.stepUp) : std::vector<double>{}); if (m.leastStep > 0) std::erase_if(ups.back(), [&](double h) { return last - h < m.leastStep; }); last = z; }
    // One height takes about as long as another, but to find what is left at them all takes a little too, and a deep dynamic cut takes more.
    const double deep = model && dynamic ? 4 : 1, look = 0.25;
    double all0 = 0, done = 0;
    for (const auto& up : ups) all0 += deep + (1 + look) * static_cast<double>(up.size());
    const auto next_ = [&](double units) { const double from_ = ready + (1 - ready) * done / all0; done += units; return std::pair{from_, ready + (1 - ready) * done / all0}; };
    for (std::size_t n = 0; n < heights.size(); ++n) {
        const double z = heights[n];
        {
            const auto [a, b] = next_(deep);
            const Telling one(a, b);
            if (!model) { overShapes(z); cutAt(z, 1); continue; }
            overModel(workAt(z));
            cutAt(z, 1);
        }
        // Then up again, all the way in one place before the next one.
        const std::vector<double>& up = ups[n];
        Region all;
        for (const double h : up) {
            const auto [a, b] = next_(look);
            const Telling one(a, b);
            all = unite(all, workAt(h).todo);
        }
        std::vector<Region> places = components(grown(all, 0.05));
        double whole = 1e-9;
        for (const Region& k : places) whole += area(k);
        const double after = done + static_cast<double>(up.size());
        while (!places.empty()) {
            const auto next = std::ranges::min_element(places, {}, [&](const Region& k) { double d = 1e18; for (const Point q : k[0]) d = std::min(d, distance(q, {at.x, at.y})); return d; });
            const Region here = std::move(*next);
            places.erase(next);
            for (const double h : up) {
                const auto [a, b] = next_(area(here) / whole);
                const Telling one(a, b);
                Work w = workAt(h);
                w.todo = intersect(w.todo, here);
                overModel(std::move(w));
                cutAt(h, m.stepFeed / 100);
            }
        }
        done = after;
    }
    if (!cut && shifted) return std::unexpected("The holder hits the work everywhere at this depth. The tool has to reach further out.");
    if (!cut) return std::unexpected(standing ? kNothingLeft : m.before > 0 ? "The tool before this one left nothing that this one can reach." : "There is no room for the tool in this area.");
    go(MoveKind::Rapid, {at.x, at.y, path.safe}, 0);
    for (const std::size_t i : awake) if (i < moves.size()) { moves[i].rpm = op.rpm; moves[i].dwell = m.entryDwell; }
    if (model) { path.bottom = path.safe; for (const MillMove& k : moves) path.bottom = std::min(path.bottom, k.to.z); }
    if (noHole) path.notes.emplace_back("The hole to go down in is not in every part of the area, so the tool goes down in a spiral in the others.");
    if (shifted) path.notes.emplace_back("The tool stays away from the walls where the holder would hit them, so something is left there.");
    if (split && !dynamic) path.notes.emplace_back("The area does not go in one spiral, because of an island, an open side or a narrow place. It is cut in rings there.");
    if (coreless) path.warnings.emplace_back("The tool does not cut over its centre, so it needs a hole or an open side to start from.");
    if (narrow) path.notes.emplace_back("The tool is too large for a part of the area. A smaller one can take the rest.");
    if (small) path.notes.emplace_back("There is no room for the whole entry or exit along a part of the wall, so it is smaller or left out there.");
    finishMillPath(path, op, std::move(moves), machine);
    return path;
}

} // namespace nc
