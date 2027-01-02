#include "core/milling.hpp"
#include "core/progress.hpp"
#include <algorithm>
#include <utility>

namespace nc {

Frame millFrame(MillPlane plane, double angle, double tilt) {
    const double c = std::cos(radians(angle)), s = std::sin(radians(angle));
    if (plane == MillPlane::Tilted) { const double u = std::cos(radians(tilt)), v = std::sin(radians(tilt)); return {{u * c, u * s, -v}, {-s, c, 0}, {v * c, v * s, u}, {}}; }
    if (plane == MillPlane::Around) return {{0, 0, -1}, {-s, c, 0}, {c, s, 0}, {}};
    return {{c, s, 0}, {-s, c, 0}, {0, 0, 1}, {}};
}

std::string millPlaneProblem(const Milling& m, const Machine& machine) {
    if (m.plane == MillPlane::Around && !machine.turns()) return "This machine has no C axis, so it cannot mill around the part.";
    if (m.turning && !machine.turns()) return "This machine has no C axis that can turn in the cut.";
    if (m.turning && m.plane == MillPlane::Tilted) return "The C axis can turn in the cut from the front and from the side, but not with the head tilted.";
    if (m.turning && m.plane == MillPlane::Around && rolledRadius(m) <= 0) return "The surface must be outside the centre line.";
    if (m.plane == MillPlane::Tilted && !machine.turns()) return "This machine cannot tilt the tool.";
    if (m.plane == MillPlane::Tilted && (m.tilt < 0.001 || m.tilt > 89.999)) return "The tilt of the tool must be between 0 and 90 degrees.";
    return {};
}
double highest(const Reach& s, const Milling& m) {
    if (m.plane == MillPlane::Front) return s.front;
    if (m.plane == MillPlane::Around) return s.radius;
    return s.radius * std::sin(radians(m.tilt)) + s.front * std::cos(radians(m.tilt));
}
double highestOver(const Reach& s, const Milling& m, const Region& part, bool turns) {
    double lo = -1e4, hi = highest(s, m);
    const auto there = [&](double z) { return area(intersect(stockOutline(s, m, z, turns), part)) > 1e-4; };
    if (m.plane != MillPlane::Tilted || !there(lo)) return hi;
    while (hi - lo > 1e-4) { const double z = (lo + hi) / 2; (there(z) ? lo : hi) = z; }
    return hi;
}
std::vector<double> placeAngles(const Milling& m) {
    std::vector<double> out;
    for (int i = 0; i < m.count; ++i) out.push_back(m.angle + m.shapeAngle + i * m.stepAngle());
    return out;
}
double startHeight(const Operation& op, const Reach& stock, const Machine& machine, double surface, const Region& part, const std::vector<double>& angles) {
    const auto box = bounds(part);
    if (!stock.solid || !box) return surface;
    const Milling& m = op.mill;
    const bool rolled = cutsTurning(op) && m.plane == MillPlane::Around;
    const double round = 2 * std::numbers::pi * rolledRadius(m);
    double top = surface + 0.02; // the rays are not better than this
    const auto inside = [&](Point p) {
        if (p.z < box->zMin || p.z > box->zMax || p.x < box->xMin || p.x > box->xMax) return false;
        int turns = 0;
        for (const Polyline& l : part) for (std::size_t i = 0; i < l.size(); ++i) {
            const Point a = l[i], b = l[(i + 1) % l.size()];
            if ((a.x <= p.x) == (b.x <= p.x)) continue;
            if (a.z + (b.z - a.z) * (p.x - a.x) / (b.x - a.x) > p.z) turns += b.x > a.x ? 1 : -1;
        }
        return turns != 0;
    };
    for (const double angle : angles) {
        const Frame f = millFrame(m, machine.turns() ? angle : 0);
        const double c = std::cos(radians(angle)), s = std::sin(radians(angle));
        stock.solid->eachEnd([&](Point3 at) {
            Point3 p = f.local(at);
            if (rolled) {
                const double r = std::hypot(p.y, p.z);
                if (r <= top) return;
                for (double y = std::atan2(p.y, p.z) / (2 * std::numbers::pi) * round + std::ceil((box->xMin - round / 2) / round - 1) * round; y <= box->xMax; y += round) if (inside({p.x, y})) { top = r; return; }
                return;
            }
            if (p.z <= top) return;
            if (!machine.turns()) { const double x = p.x - m.centreX, y = p.y - m.centreY; p.x = m.centreX + c * x + s * y; p.y = m.centreY - s * x + c * y; }
            if (inside({p.x, p.y})) top = p.z;
        });
    }
    return top > surface + 0.021 ? top : surface;
}

// ---- The tool ------------------------------------------------------------------------------
Polyline cutterProfile(const Tool& t) {
    if (t.milling()) return t.millProfile();
    if (!t.centre.empty()) { Polyline p = t.centreProfile(); p.push_back({std::max(t.edgeLength, p.back().z + 0.1), p.back().x}); return p; }
    const double r = t.diameter / 2, tip = tipLength(t);
    return {{0, 0}, {tip, r}, {std::max(t.edgeLength, tip + 0.1), r}};
}
std::vector<Polyline> holderProfiles(const Tool& t) {
    std::vector<Polyline> out;
    if (t.milling()) if (Polyline p = t.millShank(); p.size() > 1) {
        // The shank of a solid tool is as wide as its edges, and then it follows in the hole they made.
        for (Point& q : p) q.x = std::max(0.0, q.x - 0.01);
        out.push_back(std::move(p));
    }
    for (const Polyline& piece : t.holderShape()) {
        double low = 1e9, high = -1e9, r = 0;
        for (const Point q : piece) { low = std::min(low, q.z); high = std::max(high, q.z); r = std::max(r, q.x); }
        out.push_back({{low, r}, {high, r}});
    }
    return out;
}
double tipLength(const Tool& t) {
    if (t.kind == ToolKind::Drill && t.centre.empty()) return t.diameter / 2 / std::tan(radians(t.pointAngle / 2));
    if (t.kind == ToolKind::Drill) return 0; // measured to the tip
    const Polyline p = t.millProfile();
    const double r = t.largest() / 2;
    for (const Point q : p) if (q.x >= r - 1e-6) return t.mill.form == MillForm::Tap || t.mill.form == MillForm::Reamer ? q.z : 0;
    return 0;
}
double depthForDiameter(const Tool& t, double diameter) {
    const Polyline p = cutterProfile(t);
    for (std::size_t i = 1; i < p.size(); ++i) if (p[i].x > p[i - 1].x && diameter / 2 <= p[i].x + 1e-9)
        return lerp(p[i - 1], p[i], std::clamp((diameter / 2 - p[i - 1].x) / (p[i].x - p[i - 1].x), 0.0, 1.0)).z;
    return p.back().z;
}
double diameterAtDepth(const Tool& t, double depth) {
    const Polyline p = cutterProfile(t);
    double r = 0;
    for (std::size_t i = 1; i < p.size() && p[i - 1].z <= depth; ++i) r = std::max(r, p[i].z > p[i - 1].z ? lerp(p[i - 1], p[i], std::min(1.0, (depth - p[i - 1].z) / (p[i].z - p[i - 1].z))).x : p[i].x);
    return 2 * r;
}

// ---- Paths ---------------------------------------------------------------------------------
namespace {
struct Pen {
    std::vector<MillMove>& out;
    Point3 at{};
    void rapid(Point3 p) { if (out.empty() || distance(at, p) > 1e-9) out.push_back({MoveKind::Rapid, p, {}, false, 0}); at = p; }
    void feed(Point3 p, double f) { if (distance(at, p) > 1e-9) out.push_back({MoveKind::Feed, p, {}, false, f}); at = p; }
    void arc(Point3 p, Point3 c, bool ccw, double f) { out.push_back({MoveKind::Arc, p, c, ccw, f}); at = p; }
};
// How deep the tip can go in every one of the places without touching anything, as a height; nothing when there is no hole.
std::optional<double> endOfHoles(const Operation& op, const Tool& tool, const Solid& solid, double blind, const Machine& machine, double surface, const Toolpath& path) {
    Polyline thin = cutterProfile(tool); // so that the wall of a hole with its own size is free
    for (Point& p : thin) p.x = std::max(0.0, p.x - 0.04);
    double deepest = path.bottom;
    const auto there = [&] { return deepest + blind < surface - 0.1; };
    for (const MillStation& s : path.stations) {
        const Frame f = millFrame(op.mill, machine.turns() ? s.angle : 0);
        for (const Hole& h : s.holes) {
            const auto free = [&](double z) { return solid.touched(thin, f, {{h.x, h.y, path.safe}, {h.x, h.y, z}}) < 0.05; };
            if (free(deepest)) continue;
            double low = deepest, high = path.safe;
            while (high - low > 0.01) { const double z = (low + high) / 2; (free(z) ? high : low) = z; }
            deepest = high;
            if (!there()) return {};
        }
    }
    return there() ? std::optional(deepest + blind) : std::nullopt;
}
// Where the tip of a drill comes to material, or where it was told to start; nothing when it starts over the surface.
std::expected<std::optional<double>, std::string> drillStart(const Operation& op, const Tool& tool, const Reach& stock, const Machine& machine, double surface, Toolpath& path) {
    const Milling& m = op.mill;
    if (op.drillStart == DrillStart::Surface || !startsInHole(m.work)) return std::nullopt;
    // Between the rays of the workpiece nothing is seen. The point goes so much deeper before it meets one of them, and a
    // drill that is thinner than this can go all the way down between them.
    const double gap = stock.solid ? stock.solid->step() * (m.plane == MillPlane::Tilted ? 1.25 : 1) : 0;
    const bool hidden = tool.largest() / 2 < gap + 0.05;
    if (op.drillStart == DrillStart::Depth) {
        if (m.top - op.startDepth <= path.bottom + 1e-6) return std::unexpected(kStartsTooDeep);
        if (op.startDepth <= 0) return std::nullopt;
        if (hidden) path.notes.emplace_back("The drill is so thin on this large workpiece that the simulation cannot see if the hole is there. Check the start depth yourself.");
        return m.top - op.startDepth;
    }
    if (hidden) {
        path.notes.emplace_back("The drill is so thin on this large workpiece that the simulation cannot see where the hole ends, so it starts at the surface. Type the start depth instead.");
        return std::nullopt;
    }
    const auto end = stock.solid ? endOfHoles(op, tool, *stock.solid, depthForDiameter(tool, 2 * gap) + 0.1, machine, surface, path) : std::nullopt;
    if (!end) path.notes.emplace_back(kNoHoleToStartIn);
    return end;
}
// Turns a place around a point, for a machine without a C axis.
Hole turned(Hole h, const Milling& m, double angle) {
    const double c = std::cos(radians(angle)), s = std::sin(radians(angle)), x = h.x - m.centreX, y = h.y - m.centreY;
    return {m.centreX + c * x - s * y, m.centreY + s * x + c * y, 0};
}
} // namespace

std::vector<MillStation> placesOf(const Milling& m, const Machine& machine) {
    std::vector<MillStation> out;
    // The holes with the same angle are done together.
    const auto place = [&](double angle, const Hole& h) {
        angle = std::remainder(angle, 360.0);
        if (angle < -1e-6) angle += 360.0;
        for (MillStation& s : out) if (std::abs(std::remainder(s.angle - angle, 360.0)) < 1e-6) { s.holes.push_back(h); return; }
        out.push_back({std::abs(angle) < 1e-6 ? 0.0 : angle, {}, {h}});
    };
    for (int i = 0; i < m.count; ++i) for (const Hole& h : m.holes) {
        const double angle = m.angle + i * m.stepAngle() + h.angle;
        if (machine.turns()) place(angle, h); else place(0, turned(h, m, angle));
    }
    return out;
}

std::optional<MillLock> lockOf(const Operation& op) {
    if (!mills(op.process) || !op.mill.ownAim) return {};
    return MillLock{millFrame(op.mill.aimPlane, op.mill.aimAngle, op.mill.aimTilt).z, onModel(op)};
}
bool liesIn(const MillLock& lock, MillPlane plane, double angle, double tilt) {
    const Point3 z = millFrame(plane, angle, tilt).z;
    const double along = z.x * lock.way.x + z.y * lock.way.y + z.z * lock.way.z;
    return along > 1 - 1.5e-8 || (!lock.exact && std::abs(lock.way.z) < 1e-4 && along < 1.5e-8 - 1);
}
std::string lockProblem(const Operation& op) {
    const auto lock = lockOf(op);
    if (!lock) return {};
    const Milling& m = op.mill;
    if (atPlaces(op.process)) return std::ranges::all_of(m.holes, [&](const Hole& h) { return liesIn(*lock, m.plane, h.angle, m.tilt); }) ? "" : "Some of the places lie in another plane than the one the operation is locked to.";
    if (m.onCylinder && m.aimPlane == MillPlane::Around) return {}; // C turns all the way round there
    return liesIn(*lock, m.plane, m.shapeAngle, m.tilt) ? "" : "The shape lies in another plane than the one the operation is locked to.";
}
std::expected<Toolpath, std::string> makeMillPath(const Operation& op, const Tool& tool, const Reach& stock, const Machine& machine) {
    const Milling& m = op.mill;
    if (const std::string e = lockProblem(op); !e.empty()) return std::unexpected(e);
    if (op.process == Process::MillContour) return makeMillContour(op, tool, stock, machine);
    if (clearsArea(op.process)) return makeMillRough(op, tool, stock, machine);
    if (op.process == Process::MillThread) return makeMillThread(op, tool, stock, machine);
    if (followsModel(op.process)) return makeMillSurface(op, tool, stock, machine);
    if (!tool.onAxis()) return std::unexpected("Choose a drill or a milling tool.");
    if (const std::string p = tool.problem(); !p.empty()) return std::unexpected(p);
    if (m.holes.empty()) return std::unexpected("Choose where the holes are.");
    if (op.depth <= 0) return std::unexpected("The depth must be positive.");
    if (op.clearance <= 0) return std::unexpected("The clearance must be positive.");
    if (m.count < 1) return std::unexpected("The number of places must be at least 1.");
    if (op.rpm <= 0) return std::unexpected("The spindle speed must be positive.");
    const bool tap = m.work == HoleWork::Tap, spiral = m.work == HoleWork::Spiral, around = m.plane == MillPlane::Around;
    if (!tap && m.feed <= 0) return std::unexpected("The feed must be positive.");
    if (const std::string p = millPlaneProblem(m, machine); !p.empty()) return std::unexpected(p);
    if (tap != (tool.milling() && tool.mill.form == MillForm::Tap)) return std::unexpected(tap ? "Choose a tap for tapping." : "A tap can only be used for tapping.");
    if ((m.work == HoleWork::ChipBreak || m.work == HoleWork::Peck) && op.peck <= 0) return std::unexpected("Give the depth of each peck.");
    const double d = tool.largest(), ring = (m.holeDiameter - d) / 2;
    if (spiral && (!tool.milling() || ring < 0.01)) return std::unexpected("The hole must be larger than the tool for a spiral.");
    if (spiral && op.depthOfCut <= 0) return std::unexpected("The depth of cut must be positive.");

    Toolpath path;
    path.stations = placesOf(m, machine);
    double begin = m.top;
    for (const MillStation& s : path.stations) {
        Region round;
        const double wide = std::max({(spiral ? ring : 0) + d / 2 - 0.1, 0.4 * d, stock.solid ? stock.solid->step() : 0});
        for (const Hole& h : s.holes) round = unite(round, grown({{{h.x - 1e-3, h.y - 1e-3}, {h.x + 1e-3, h.y - 1e-3}, {h.x + 1e-3, h.y + 1e-3}, {h.x - 1e-3, h.y + 1e-3}}}, wide));
        begin = startHeight(op, stock, machine, begin, round, {s.angle});
    }
    const double out = begin + op.clearance; // clear of the hole
    path.retract = out;
    path.safe = std::max(highest(stock, m), begin) + op.clearance;
    path.bottom = m.top - op.depth - (m.toTip || spiral ? 0 : tipLength(tool));
    if (const auto start = drillStart(op, tool, stock, machine, begin, path); !start) return std::unexpected(start.error()); else if (*start) path.retract = std::min(out, **start + op.clearance);
    const bool inside = path.retract < out - 1e-9; // it starts down in a hole
    if (begin > m.top && !inside) path.notes.emplace_back(kStartsHigher);
    if (inside && m.work == HoleWork::Peck && m.dwell > 0) path.notes.emplace_back("The drill does not wait at the bottom when it starts down in a hole and goes all the way out.");
    // Below the surface of the stock the way to the next hole goes over it.
    const double between = path.retract < path.safe - 1e-6 ? path.safe : path.retract;
    const double feed = tap ? op.rpm * tool.pitchMax : m.feed;
    if (spiral && !tool.mill.centre && 2 * ring < d - 2 * tool.mill.corner - 1 && tool.mill.form != MillForm::ThreadSingle) path.warnings.emplace_back("The tool does not cut over its centre, and leaves a core in the middle of the hole. Use a larger tool or a drilled hole.");
    if (!spiral && tool.milling() && !tool.mill.centre && m.work != HoleWork::Ream && tool.mill.form != MillForm::Chamfer && tool.mill.form != MillForm::CornerRound) path.warnings.emplace_back("The tool does not cut over its centre, and cannot go straight down into solid material.");
    if (around) for (const Hole& h : m.holes) if (std::abs(h.y) > stock.radius) { path.warnings.emplace_back("A hole lies beside the workpiece."); break; }

    const bool ccw = m.climb == (tool.rotation == Rotation::Cw);
    // In a hole wider than two tools something stands in the middle, unless there was a hole before.
    const double core = spiral ? ring - d / 2 : 0;
    const auto coreStands = [&](const MillStation& s, const Hole& h) {
        if (core < 0.1) return false;
        if (!stock.solid) return true;
        return stock.solid->touched({{0, 0}, {0, core}, {0.1, core}}, millFrame(m, machine.turns() ? s.angle : 0), {{h.x, h.y, begin + 0.1}, {h.x, h.y, path.bottom + 0.1}}) > 0.05;
    };
    bool leaves = false;
    for (MillStation& s : path.stations) {
        Pen pen{s.moves};
        for (std::size_t i = 0; i < s.holes.size(); ++i) {
            const Hole h = s.holes[i];
            const auto at = [&](double z) { return Point3{h.x, h.y, z}; };
            pen.rapid(at(i == 0 ? path.safe : between));
            pen.rapid(at(path.retract));
            if (spiral) {
                const double turns = std::ceil((path.retract - path.bottom) / op.depthOfCut - 1e-9), down = (path.retract - path.bottom) / turns;
                const Point3 c = at(0);
                const auto third = [&](int k, double z) { const double a = (ccw ? 1 : -1) * 2 * std::numbers::pi * k / 3; return Point3{h.x + ring * std::cos(a), h.y + ring * std::sin(a), z}; };
                pen.rapid(third(0, path.retract));
                double z = path.retract;
                for (int k = 1; k <= static_cast<int>(turns) * 3 + 3; ++k) {
                    z = std::max(path.bottom, path.retract - down * k / 3);
                    pen.arc(third(k % 3, z), c, ccw, m.feed);
                }
                if (coreStands(s, h)) { leaves = true; pen.rapid({pen.at.x, pen.at.y, between}); } // straight up along the wall, not through the core
                else pen.feed(at(path.bottom), m.feed);
            } else if (m.work == HoleWork::ChipBreak || m.work == HoleWork::Peck) {
                double z = path.retract;
                while (z > path.bottom + 1e-9) {
                    const double next = std::max(path.bottom, z - op.peck);
                    if (z < path.retract) pen.rapid(at(std::min(z + 1, path.retract)));
                    pen.feed(at(next), feed);
                    z = next;
                    if (z > path.bottom + 1e-9) pen.rapid(at(m.work == HoleWork::Peck ? out : std::min(z + 1, path.retract)));
                }
            } else {
                pen.feed(at(path.bottom), feed);
                if (tap || m.work == HoleWork::Ream) pen.feed(at(path.retract), feed);
            }
            pen.rapid(at(between)); // up first, and then to the next one
        }
        pen.rapid({pen.at.x, pen.at.y, path.safe});
        // No cycle for these: the one for deep holes goes back to where it started, and not out of the hole.
        if (spiral || (inside && m.work == HoleWork::Peck)) s.holes.clear();
    }
    if (leaves) path.warnings.emplace_back("The hole is more than twice as wide as the tool, so a core is left in the middle. Use a larger tool, or Rough (mill).");
    // Half of the travel to each side of the centre line, or the whole one from the zero point of a milling machine.
    if (machine.turns() && machine.travel[1] > 0) for (const Hole& h : m.holes) if (std::abs(h.y) + (spiral ? ring : 0) > machine.travel[1] / 2) { path.warnings.emplace_back("Y is outside the travel of the machine."); break; }
    return path;
}

std::vector<Point3> millPoints(Point3 from, const MillMove& m, double tolerance) {
    if (!m.centre) return {m.to};
    const Point3 a = from - *m.centre, b = m.to - *m.centre;
    const double r = std::hypot(a.x, a.y), start = std::atan2(a.y, a.x);
    double sweep = std::atan2(b.y, b.x) - start;
    if (m.ccw && sweep <= 1e-9) sweep += 2 * std::numbers::pi;
    if (!m.ccw && sweep >= -1e-9) sweep -= 2 * std::numbers::pi;
    const int n = std::max(1, static_cast<int>(std::ceil(std::abs(sweep) / (2 * std::acos(std::max(0.5, 1 - tolerance / std::max(r, tolerance)))))));
    std::vector<Point3> out;
    for (int i = 1; i < n; ++i) { const double t = static_cast<double>(i) / n, w = start + sweep * t; out.push_back({m.centre->x + r * std::cos(w), m.centre->y + r * std::sin(w), from.z + (m.to.z - from.z) * t}); }
    out.push_back(m.to);
    return out;
}

// ---- With a turning C axis --------------------------------------------------------------------
std::vector<Point3> roundPoints(const Toolpath& path, Point3 from, const std::vector<Point3>& line) {
    if (path.rolled <= 0) return line;
    std::vector<Point3> out;
    for (const Point3 p : line) {
        const int n = std::max(1, static_cast<int>(std::ceil(std::abs(p.y - from.y) / path.rolled / radians(2))));
        for (int i = 1; i <= n; ++i) out.push_back(lerp(from, p, static_cast<double>(i) / n));
        from = p;
    }
    return out;
}
MillPlaceNow millPlace(const Toolpath& path, double angle, Point3 p) {
    if (path.rolled > 0) return {{p.x, 0, p.z}, angle + degrees(p.y / path.rolled)};
    const double r = std::hypot(p.x, p.y);
    if (path.polar && r > 1e-9) return {{r, 0, p.z}, angle + degrees(std::atan2(p.y, p.x))};
    return {p, angle};
}
namespace {
constexpr double kPi = std::numbers::pi;
double nearestToCentre(Point3 a, Point3 b) {
    const double x = b.x - a.x, y = b.y - a.y, n = x * x + y * y, t = n < 1e-18 ? 0 : std::clamp(-(a.x * x + a.y * y) / n, 0.0, 1.0);
    return std::hypot(a.x + x * t, a.y + y * t);
}
// X stays on its own side of the centre, so a quick move across it goes around instead: half a turn of the C axis takes time.
std::vector<MillMove> aroundTheCentre(const std::vector<MillMove>& moves) {
    std::vector<MillMove> out;
    Point3 at{};
    const auto rapid = [&](Point3 p) { if (distance(at, p) > 1e-9) out.push_back({MoveKind::Rapid, p, {}, false, 0}); at = p; };
    const auto turn = [&](double from, double to, double r, double z) {
        const int n = std::max(1, static_cast<int>(std::ceil(std::abs(to - from) / radians(120))));
        for (int i = 1; i <= n; ++i) { const double a = from + (to - from) * i / n; at = {r * std::cos(a), r * std::sin(a), z}; out.push_back({MoveKind::Rapid, at, Point3{0, 0, z}, to > from, 0}); }
    };
    // G12.1 counts C from where it is turned on, so the tool starts at C0 of the place and turns from there.
    const Point3 first = moves.front().to;
    const double r0 = std::hypot(first.x, first.y), a0 = r0 > 1e-6 ? std::atan2(first.y, first.x) : 0;
    at = {r0, 0, first.z};
    out.push_back({MoveKind::Rapid, at, {}, false, 0});
    if (std::abs(a0) > 1e-9) turn(0, a0, r0, first.z);
    at = first;
    for (std::size_t i = 1; i < moves.size(); ++i) {
        const MillMove& m = moves[i];
        const double a = std::hypot(at.x, at.y), b = std::hypot(m.to.x, m.to.y), r = std::max(a, b);
        if (m.kind == MoveKind::Rapid && !m.centre && std::min(a, b) > 1e-3 && nearestToCentre(at, m.to) < 0.5 * std::min(a, b)) {
            const double from = std::atan2(at.y, at.x), way = std::remainder(std::atan2(m.to.y, m.to.x) - from, 2 * kPi);
            rapid({at.x * r / a, at.y * r / a, at.z});
            if (std::abs(way) > 1e-9) turn(from, from + way, r, at.z);
            rapid(m.to);
            continue;
        }
        out.push_back(m);
        at = m.to;
    }
    return out;
}
// On the way to an angle the control takes the shortest way round, so no block may turn half a turn or more.
std::vector<MillMove> inShortTurns(const std::vector<MillMove>& moves, double most) {
    std::vector<MillMove> out;
    Point3 at = moves.front().to, edge = at;
    for (const MillMove& m : moves) {
        double low = at.y, high = at.y;
        for (const Point3 p : millPoints(at, m, 0.05)) low = std::min(low, p.y), high = std::max(high, p.y);
        const int n = std::max(1, static_cast<int>(std::ceil((high - low) / most - 1e-9)));
        const auto part = [&](Point3 from, Point3 to, const std::optional<Point3>& centre, double t) {
            if (!centre) return lerp(from, to, t);
            const double r = std::hypot(from.x - centre->x, from.y - centre->y), a = std::atan2(from.y - centre->y, from.x - centre->x);
            double sweep = std::atan2(to.y - centre->y, to.x - centre->x) - a;
            if (m.ccw && sweep <= 1e-9) sweep += 2 * kPi;
            if (!m.ccw && sweep >= -1e-9) sweep -= 2 * kPi;
            return Point3{centre->x + r * std::cos(a + sweep * t), centre->y + r * std::sin(a + sweep * t), from.z + (to.z - from.z) * t};
        };
        for (int i = 1; i <= n; ++i) {
            MillMove k = m;
            const double t = static_cast<double>(i) / n;
            if (i < n) k.to = part(at, m.to, m.centre, t);
            if (i < n && m.edge) k.edge = part(edge, *m.edge, m.edgeCentre, t);
            if (m.compensation && i != (m.compensation == 3 ? n : 1)) k.compensation = 0;
            if (k.centre) k.centre->z = k.to.z;
            out.push_back(k);
        }
        at = m.to;
        edge = m.edge.value_or(m.to);
    }
    return out;
}
// The fastest the C axis has to turn, in the front.
double turnSpeed(const std::vector<MillMove>& moves) {
    double most = 0;
    Point3 at = moves.front().to;
    for (const MillMove& m : moves) {
        if (m.kind != MoveKind::Rapid && m.feed > 0) {
            Point3 a = at;
            for (const Point3 b : millPoints(at, m, 0.02)) {
                // The part of the feed that goes around: the distance from the centre to the line, over the distance to the place.
                const double l = std::hypot(b.x - a.x, b.y - a.y), beside = l < 1e-9 ? 0 : std::abs(a.x * b.y - a.y * b.x) / l, r = nearestToCentre(a, b);
                if (l > 1e-9 && (beside > 1e-6 || r < 1e-6) && !(beside < 1e-6 && std::min(std::hypot(a.x, a.y), std::hypot(b.x, b.y)) < 1e-6)) most = std::max(most, m.feed * std::max(beside, 1e-6) / std::max(1e-9, r * r) / (2 * kPi));
                a = b;
            }
        }
        at = m.to;
    }
    return most;
}
constexpr double kFastTurn = 20; // rpm
} // namespace
void finishMillPath(Toolpath& path, const Operation& op, std::vector<MillMove> moves, const Machine& machine) {
    const Milling& m = op.mill;
    if (!cutsTurning(op)) {
        path.stations = repeated(m, moves, machine);
        // Half of the travel to each side of the centre line.
        if (machine.turns() && machine.travel[1] > 0) {
            Point3 at{};
            for (const MillMove& k : moves) {
                const std::vector<Point3> line = millPoints(at, k, 0.05); // an arc goes further out than its ends
                at = k.to;
                if (std::ranges::any_of(line, [&](Point3 p) { return std::abs(p.y) > machine.travel[1] / 2 + 1e-6; })) { path.warnings.emplace_back("Y is outside the travel of the machine."); break; }
            }
        }
        return;
    }
    if (m.plane == MillPlane::Front) {
        path.polar = true;
        path.turnSpeed = turnSpeed(moves);
        if (path.turnSpeed > kFastTurn) path.warnings.emplace_back("The cut goes so close to the centre that the C axis has to turn very fast there. Mill it with the C axis locked, or with a lower feed.");
        moves = aroundTheCentre(moves);
    } else {
        path.rolled = rolledRadius(m);
        moves = inShortTurns(moves, path.rolled * kPi / 2);
        for (const MillMove& k : moves) if (k.kind != MoveKind::Rapid && k.feed > 0) path.turnSpeed = std::max(path.turnSpeed, k.feed / path.rolled / (2 * kPi));
    }
    path.stations = repeated(m, moves, machine);
}
double millMoves(const Toolpath& path) { double n = 0; for (const MillStation& s : path.stations) n += static_cast<double>(s.moves.size()); return n; }
namespace {
double lengthOf(Point3 from, const std::vector<Point3>& line) { double l = 0; for (const Point3 p : line) { l += distance(from, p); from = p; } return l; }
// The first part of a line, by length.
std::vector<Point3> firstPart(Point3 from, const std::vector<Point3>& line, double part) {
    double left = lengthOf(from, line) * part;
    std::vector<Point3> out;
    for (const Point3 p : line) {
        const double l = distance(from, p);
        if (l >= left) { out.push_back(l > 1e-12 ? lerp(from, p, left / l) : p); break; }
        left -= l;
        out.push_back(from = p);
    }
    return out;
}
} // namespace
double millMinutes(const Toolpath& path, std::size_t move, double rapid) {
    for (const MillStation& s : path.stations) {
        if (move >= s.moves.size()) { move -= s.moves.size(); continue; }
        const Point3 from = move ? s.moves[move - 1].to : s.moves[0].to;
        const MillMove& m = s.moves[move];
        const double l = lengthOf(from, millPoints(from, m));
        return m.kind == MoveKind::Rapid ? l / (1000 * std::max(0.1, path.turning() ? std::min(rapid, kTurningRapid) : rapid)) : m.feed > 0 ? l / m.feed + m.dwell / 60 : 0;
    }
    return 0;
}
MillPlaceNow millPosition(const Toolpath& path, double moves, bool onEdge) {
    MillPlaceNow out;
    double n = std::clamp(moves, 0.0, millMoves(path));
    for (const MillStation& s : path.stations) {
        Point3 at = s.moves.front().to;
        for (const MillMove& m : s.moves) {
            if (n <= 1e-9) return millPlace(path, s.angle, at);
            const bool edge = onEdge && m.edge;
            const MillMove now = edge ? MillMove{m.kind, {m.edge->x, m.edge->y, m.to.z}, m.edgeCentre, m.ccw, m.feed} : m;
            if (n < 1) return millPlace(path, s.angle, firstPart(at, millPoints(at, now), n).back());
            n -= 1;
            at = now.to;
        }
        out = millPlace(path, s.angle, at);
        if (n <= 1e-9) return out;
    }
    return out;
}

// ---- On the workpiece ------------------------------------------------------------------------
namespace {
// The way of the tool as straight pieces, each in a frame that stands still. With the C axis turning they are short, so that
// the tool leans less than the tolerance at the surface. It tells how far along the line it is.
template <class F> void eachPiece(const Toolpath& path, const Milling& m, double angle, const std::vector<Point3>& line, F&& f) {
    if (path.rolled <= 0) { f(millFrame(m, angle), line); return; }
    const double step = std::clamp(0.03 / std::max(0.5, m.top - path.bottom), radians(0.1), radians(2));
    for (std::size_t i = 1; i < line.size(); ++i) {
        const Point3 a = line[i - 1], b = line[i];
        const int n = std::max(1, static_cast<int>(std::ceil(std::abs(b.y - a.y) / path.rolled / step)));
        for (int k = 0; k < n; ++k) {
            const Point3 p = lerp(a, b, static_cast<double>(k) / n), q = lerp(a, b, static_cast<double>(k + 1) / n);
            const double middle = (p.y + q.y) / 2 / path.rolled;
            const auto place = [&](Point3 v) { const double t = v.y / path.rolled - middle; return Point3{v.x, v.z * std::sin(t), v.z * std::cos(t)}; };
            const double before = static_cast<double>(i - 1), all = static_cast<double>(line.size() - 1);
            const Telling piece((before + static_cast<double>(k) / n) / all, (before + static_cast<double>(k + 1) / n) / all);
            f(millFrame(m, angle + degrees(middle)), std::vector<Point3>{place(p), place(q)});
        }
    }
}
} // namespace
double movesUntil(const Operation& op, const Tool& tool, const Toolpath& path, Point3 place) {
    const Polyline half = cutterProfile(tool);
    double wide = 0;
    for (const Point p : half) wide = std::max(wide, p.x);
    const double give = path.rolled > 0 ? 0.06 : 0.02;
    const auto inside = [&](Point3 tip, Point3 p) {
        const double z = p.z - tip.z, r = std::hypot(p.x - tip.x, p.y - tip.y) - give;
        for (std::size_t i = 1; i < half.size(); ++i) {
            const Point a = half[i - 1], b = half[i];
            if (z < a.z - give || z > b.z + give) continue;
            if (r <= std::max(a.x, b.x) && r <= (b.z - a.z < 1e-9 ? std::max(a.x, b.x) : lerp(a, b, std::clamp((z + give - a.z) / (b.z - a.z), 0.0, 1.0)).x)) return true;
        }
        return false;
    };
    double n = 0;
    for (const MillStation& s : path.stations) {
        Point3 at = s.moves.front().to;
        for (const MillMove& m : s.moves) {
            const Point3 begin = at;
            at = m.to;
            if (m.kind == MoveKind::Rapid) { n += 1; continue; }
            std::vector<Point3> line = millPoints(begin, m);
            line.insert(line.begin(), begin);
            const double all = std::max(1e-9, lengthOf(begin, line));
            double done = 0;
            std::optional<double> found;
            eachPiece(path, op.mill, s.angle, line, [&](const Frame& f, const std::vector<Point3>& way) {
                const Point3 p = f.local(place);
                for (std::size_t i = 1; i < way.size() && !found; ++i) {
                    const Point3 a = way[i - 1], d = way[i] - a;
                    const double l = length(d), across = d.x * d.x + d.y * d.y;
                    const double nearest = across > 1e-12 ? std::clamp(((p.x - a.x) * d.x + (p.y - a.y) * d.y) / across, 0.0, 1.0) : 0;
                    if (const Point3 q = a + d * nearest; std::hypot(p.x - q.x, p.y - q.y) <= wide + give) {
                        const int steps = std::max(1, static_cast<int>(std::ceil(l / 0.1)));
                        for (int k = 0; k <= steps && !found; ++k) if (const double t = static_cast<double>(k) / steps; inside(a + d * t, p)) found = done + t * l;
                    }
                    done += l;
                }
            });
            if (found) return n + std::min(1.0, *found / all);
            n += 1;
        }
    }
    return 0;
}
MillRun mill(const Operation& op, const Tool& tool, const Toolpath& path, const std::shared_ptr<const Solid>& stock, double from, double to, double rapid, bool check) {
    MillRun out;
    out.stock = stock;
    if (!stock || stock->empty() || path.stations.empty()) return out;
    Solid work = *stock;
    const Polyline cutter = cutterProfile(tool);
    const std::vector<Polyline> behind = check ? holderProfiles(tool) : std::vector<Polyline>{};
    // The first of them is the shank, and a longer reach does not help when that is what hits.
    const bool shank = check && tool.milling() && behind.size() > tool.holderShape().size();
    std::vector<char> hit(behind.size(), 0);
    const auto tell = [&](std::size_t i, double move) { // all the pieces of the holder are one
        const bool first = shank && i == 0;
        std::fill(hit.begin() + (shank && !first ? 1 : 0), first ? hit.begin() + 1 : hit.end(), 1);
        out.problems.emplace_back(first ? "The shank of the tool hits the workpiece. The edges or the neck are too short for this depth." : "The tool holder hits the workpiece.", move);
    };
    const auto allHit = [&] { return std::ranges::find(hit, 0) == hit.end(); };
    bool rapidHit = false, coreHit = false, tapHit = false;
    double n = 0, told = 0;
    const double moves = std::max(1.0, std::min(to, millMoves(path)) - from);
    if (path.turning()) rapid = std::min(rapid, kTurningRapid);
    for (const MillStation& s : path.stations) {
        const auto touched = [&](Polyline half, const std::vector<Point3>& line) {
            double most = 0;
            if (path.rolled > 0) for (Point& p : half) p = {p.z + 0.03, std::max(0.0, p.x - 0.04)}; // the walls are made of short pieces
            eachPiece(path, op.mill, s.angle, line, [&](const Frame& f, const std::vector<Point3>& way) { if (most <= 0.05) most = std::max(most, work.touched(half, f, way)); });
            return most > 0.05;
        };
        Point3 at = s.moves.front().to;
        std::vector<Point3> cutting; // moves with feed that follow each other are cut in one go
        std::vector<double> cutBy;   // the move that each of them belongs to
        bool low = path.rolled > 0; // the shank or the holder comes down to where something stands
        const auto flush = [&] {
            const Telling all((std::exchange(told, n) - from) / moves, (n - from) / moves);
            const double cut = !low || allHit() ? 1 : 0.6, each = behind.empty() ? 0 : (1 - cut) / static_cast<double>(behind.size()); // of the time
            if (cutting.size() > 1) { const Telling part(0, cut); eachPiece(path, op.mill, s.angle, cutting, [&](const Frame& f, const std::vector<Point3>& way) { work.cut(cutter, f, way, 1); }); }
            if (cutting.size() > 1 && low) for (std::size_t i = 0; i < behind.size(); ++i) {
                if (hit[i]) continue;
                const Telling part(cut + each * static_cast<double>(i), cut + each * static_cast<double>(i + 1));
                if (!touched(behind[i], cutting)) continue;
                std::size_t k = 1; // the first of them that does
                while (k + 1 < cutting.size() && !touched(behind[i], {cutting[k - 1], cutting[k]})) ++k;
                tell(i, cutBy[k]);
            }
            cutting.clear();
            cutBy.clear();
        };
        // They do not have to be followed when nothing stands that high.
        for (const Polyline& p : low ? std::vector<Polyline>{} : behind) {
            double z = 1e18;
            for (const Point q : p) z = std::min(z, q.z);
            const double least = z + std::ranges::min_element(s.moves, {}, [](const MillMove& k) { return k.to.z; })->to.z;
            low = low || touched({{0, 0}, {0, 1e4}, {1e4, 1e4}, {1e4, 0}}, {{0, 0, least}, {0.01, 0, least}});
        }
        for (const MillMove& m : s.moves) {
            const double first = std::clamp(from - n, 0.0, 1.0), last = std::clamp(to - n, 0.0, 1.0);
            n += 1;
            const Point3 begin = at;
            at = m.to;
            if (last <= first) continue;
            std::vector<Point3> line = millPoints(begin, m);
            const double all = lengthOf(begin, line);
            if (last < 1) line = firstPart(begin, line, last);
            Point3 start = begin;
            if (first > 0) { // go on inside the move
                const std::vector<Point3> done = firstPart(begin, millPoints(begin, m), first);
                start = done.back();
                line.erase(line.begin(), line.begin() + static_cast<std::ptrdiff_t>(std::min(done.size(), line.size()) - 1));
            }
            const double time = m.kind == MoveKind::Rapid ? all / (1000 * std::max(0.1, rapid)) : m.feed > 0 ? all / m.feed : 0;
            out.cuttingTime += time * (last - first);
            if (m.kind == MoveKind::Rapid) {
                out.rapidTime += time * (last - first);
                flush();
                if (!check || all < 1e-9) continue;
                line.insert(line.begin(), start);
                const Telling quiet(Teller{}); // it is only a moment
                if (!rapidHit && touched(cutter, line)) { rapidHit = true; out.problems.emplace_back(op.process == Process::MillThread && !op.mill.threadOutside ? "Rapid move through the stock. The hole for the thread is missing, or it is too small or too short." : "Rapid move through the stock.", n - 1); }
                if (low) for (std::size_t i = 0; i < behind.size(); ++i) if (!hit[i] && touched(behind[i], line)) tell(i, n - 1);
                continue;
            }
            // Only the edges cut, so what is under the middle of the tool has to be gone already.
            if (check && !coreHit && op.process != Process::Holes && tool.milling() && !tool.mill.centre && !m.centre && std::hypot(m.to.x - begin.x, m.to.y - begin.y) < 1e-9 && m.to.z < begin.z - 1e-9) {
                flush();
                const Telling quiet(Teller{});
                const double r = 0.4 * tool.diameter / 2;
                if (touched({{0, 0}, {0, r}, {0.1, r}}, {start, line.back()})) { coreHit = true; out.problems.emplace_back("The tool does not cut over its centre, and cannot go straight down into solid material.", n - 1); }
            }
            // A tap only makes the thread, so the hole has to be there, all the way down.
            if (check && !tapHit && op.process == Process::Holes && op.mill.work == HoleWork::Tap && m.to.z < begin.z - 1e-9) {
                flush();
                const Telling quiet(Teller{});
                const double r = std::max(0.3 * tool.largest(), tool.largest() / 2 - 0.75 * tool.pitchMax);
                if (touched({{0, 0}, {0, r}, {0.1, r}}, {start, line.back()})) { tapHit = true; out.problems.emplace_back("The hole for the thread is missing, too narrow or not deep enough for the tap.", n - 1); }
            }
            if (cutting.empty()) { cutting.push_back(start); cutBy.push_back(n - 1); }
            cutting.insert(cutting.end(), line.begin(), line.end());
            cutBy.insert(cutBy.end(), line.size(), n - 1);
        }
        flush();
    }
    if (check) {
        const double dwell = op.mill.dwell / 60;
        for (const MillStation& s : path.stations) out.cuttingTime += dwell * static_cast<double>(s.holes.size());
        out.removed = std::max(0.0, stock->volume() - work.volume());
        if (out.removed < 1e-3) out.problems.emplace_back(clearsArea(op.process) || followsShape(op.process) || followsModel(op.process) ? "There is nothing left to mill here. An earlier operation has taken the material, or the tool goes beside or over the workpiece." : "The tool does not touch the workpiece.");
    }
    out.stock = std::make_shared<const Solid>(std::move(work));
    return out;
}

ChuckHit millChuckHit(const Operation& op, const Tool& tool, const Toolpath& path, const Region& chuck) {
    ChuckHit out;
    const auto box = bounds(chuck);
    if (!box) return out;
    const auto hits = [&](const Polyline& half, Point3 at) {
        for (std::size_t i = 1; i < half.size(); ++i) {
            const Point a = half[i - 1], b = half[i];
            const double r = std::max(a.x, b.x);
            if (r < 1e-6 || b.z - a.z < 1e-9) continue;
            Box piece{};
            if (op.mill.plane == MillPlane::Tilted) { // seen from the side, piece by piece
                const Frame f = millFrame(op.mill.plane, 0, op.mill.tilt);
                const double beside = std::max(0.0, std::abs(at.y) - r);
                const auto place = [&](double x, double z) { const Point3 q = f.at({at.x + x, 0, at.z + z}); return Point{q.z, std::hypot(q.x, beside)}; };
                const int n = std::max(1, static_cast<int>(std::ceil((b.z - a.z) / 5)));
                for (int k = 0; k < n; ++k) {
                    const double z0 = a.z + (b.z - a.z) * k / n, z1 = a.z + (b.z - a.z) * (k + 1) / n;
                    for (int j = -4; j < 4; ++j) {
                        Polyline p{place(r * j / 4, z0), place(r * (j + 1) / 4, z0), place(r * (j + 1) / 4, z1), place(r * j / 4, z1)};
                        if (area({p}) < 0) std::ranges::reverse(p);
                        const Box c = *bounds({p});
                        if (c.zMin < box->zMax && c.xMin < box->xMax && area(intersect(chuck, {p})) > 0.05) return true;
                    }
                }
                continue;
            }
            if (op.mill.plane == MillPlane::Front) {
                const double off = std::hypot(at.x, at.y);
                piece = {at.z + a.z, at.z + b.z, std::max(0.0, off - r), off + r};
            } else {
                const double low = std::max(0.0, at.z + a.z), beside = std::max(0.0, std::abs(at.y) - r);
                piece = {-at.x - r, -at.x + r, std::hypot(low, beside), std::hypot(at.z + b.z, std::abs(at.y) + r)};
            }
            if (piece.zMin >= box->zMax || piece.xMin >= box->xMax) continue;
            if (area(intersect(chuck, rectangle(piece))) > 0.05) return true;
        }
        return false;
    };
    const Polyline cutter = cutterProfile(tool);
    const std::vector<Polyline> behind = holderProfiles(tool);
    double before = -1; // the moves
    for (const MillStation& s : path.stations) {
        Point3 at = s.moves.front().to;
        for (const MillMove& m : s.moves) {
            before += 1;
            for (const Point3 p : millPoints(at, m, 0.05)) {
                const int n = std::max(1, static_cast<int>(std::ceil(distance(at, p) / 2)));
                for (int i = 1; i <= n && !(out.insert && out.holder); ++i) {
                    Point3 q = lerp(at, p, static_cast<double>(i) / n);
                    if (path.rolled > 0) q.y = 0;
                    if (!out.insert && hits(cutter, q)) { out.insert = true; out.insertAt = before; }
                    for (const Polyline& h : behind) if (!out.holder && hits(h, q)) { out.holder = true; out.holderAt = before; }
                }
                at = p;
            }
        }
    }
    return out;
}

} // namespace nc
