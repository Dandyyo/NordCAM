#include "core/milling.hpp"
#include <algorithm>

namespace nc {

Frame millFrame(MillPlane plane, double angle, double tilt) {
    const double c = std::cos(radians(angle)), s = std::sin(radians(angle));
    if (plane == MillPlane::Tilted) { const double u = std::cos(radians(tilt)), v = std::sin(radians(tilt)); return {{u * c, u * s, -v}, {-s, c, 0}, {v * c, v * s, u}, {}}; }
    if (plane == MillPlane::Around) return {{0, 0, -1}, {-s, c, 0}, {c, s, 0}, {}};
    return {{c, s, 0}, {-s, c, 0}, {0, 0, 1}, {}};
}

std::string millPlaneProblem(const Milling& m, const Machine& machine) {
    if (m.plane == MillPlane::Around && !machine.turns()) return "This machine has no C axis, so it cannot mill around the part.";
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

std::expected<Toolpath, std::string> makeMillPath(const Operation& op, const Tool& tool, const Reach& stock, const Machine& machine) {
    const Milling& m = op.mill;
    if (op.process == Process::MillContour) return makeMillContour(op, tool, stock, machine);
    if (clearsArea(op.process)) return makeMillRough(op, tool, stock, machine);
    if (op.process == Process::MillThread) return makeMillThread(op, tool, stock, machine);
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
    path.retract = m.top + op.clearance;
    path.safe = std::max(highest(stock, m), m.top) + op.clearance;
    path.bottom = m.top - op.depth - (m.toTip || spiral ? 0 : tipLength(tool));
    // Below the surface of the stock the way to the next hole goes over it.
    const double between = path.retract < path.safe - 1e-6 ? path.safe : path.retract;
    const double feed = tap ? op.rpm * tool.pitchMax : m.feed;
    if (spiral && !tool.mill.centre && 2 * ring < d - 2 * tool.mill.corner - 1 && tool.mill.form != MillForm::ThreadSingle) path.warnings.emplace_back("The tool does not cut over its centre, and leaves a core in the middle of the hole. Use a larger tool or a drilled hole.");
    if (!spiral && tool.milling() && !tool.mill.centre && m.work != HoleWork::Ream && tool.mill.form != MillForm::Chamfer && tool.mill.form != MillForm::CornerRound) path.warnings.emplace_back("The tool does not cut over its centre, and cannot go straight down into solid material.");
    if (around) for (const Hole& h : m.holes) if (std::abs(h.y) > stock.radius) { path.warnings.emplace_back("A hole lies beside the workpiece."); break; }

    path.stations = placesOf(m, machine);
    const bool ccw = m.climb == (tool.rotation == Rotation::Cw);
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
                pen.feed(at(path.bottom), m.feed);
            } else if (m.work == HoleWork::ChipBreak || m.work == HoleWork::Peck) {
                double z = path.retract;
                while (z > path.bottom + 1e-9) {
                    const double next = std::max(path.bottom, z - op.peck);
                    if (z < path.retract) pen.rapid(at(std::min(z + 1, path.retract)));
                    pen.feed(at(next), feed);
                    z = next;
                    if (z > path.bottom + 1e-9) pen.rapid(at(m.work == HoleWork::Peck ? path.retract : std::min(z + 1, path.retract)));
                }
            } else {
                pen.feed(at(path.bottom), feed);
                if (tap || m.work == HoleWork::Ream) pen.feed(at(path.retract), feed);
            }
            pen.rapid(at(path.retract));
        }
        pen.rapid({pen.at.x, pen.at.y, path.safe});
        if (spiral) s.holes.clear(); // no cycle for this one
    }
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
        return m.kind == MoveKind::Rapid ? l / (1000 * std::max(0.1, rapid)) : m.feed > 0 ? l / m.feed : 0;
    }
    return 0;
}
MillPlaceNow millPosition(const Toolpath& path, double moves) {
    MillPlaceNow out;
    double n = std::clamp(moves, 0.0, millMoves(path));
    for (const MillStation& s : path.stations) {
        out.angle = s.angle;
        Point3 at = s.moves.front().to;
        for (const MillMove& m : s.moves) {
            if (n <= 1e-9) { out.at = at; return out; }
            const std::vector<Point3> line = millPoints(at, m);
            if (n < 1) { out.at = firstPart(at, line, n).back(); return out; }
            n -= 1;
            at = m.to;
        }
        out.at = at;
        if (n <= 1e-9) return out;
    }
    return out;
}

// ---- On the workpiece ------------------------------------------------------------------------
MillRun mill(const Operation& op, const Tool& tool, const Toolpath& path, const std::shared_ptr<const Solid>& stock, double from, double to, double rapid, bool check) {
    MillRun out;
    out.stock = stock;
    if (!stock || stock->empty() || path.stations.empty()) return out;
    Solid work = *stock;
    const Polyline cutter = cutterProfile(tool);
    const std::vector<Polyline> behind = check ? holderProfiles(tool) : std::vector<Polyline>{};
    bool rapidHit = false, holderHit = false, coreHit = false;
    double n = 0;
    for (const MillStation& s : path.stations) {
        const Frame frame = millFrame(op.mill, s.angle);
        Point3 at = s.moves.front().to;
        std::vector<Point3> cutting; // moves with feed that follow each other are cut in one go
        const auto flush = [&] {
            if (cutting.size() > 1) work.cut(cutter, frame, cutting, 1);
            if (cutting.size() > 1 && !holderHit) for (const Polyline& p : behind) if (work.touched(p, frame, cutting) > 0.05) { holderHit = true; out.problems.emplace_back("The shank or the holder hits the workpiece."); break; }
            cutting.clear();
        };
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
                if (!rapidHit && work.touched(cutter, frame, line) > 0.05) { rapidHit = true; out.problems.emplace_back("Rapid move through the stock."); }
                if (!holderHit) for (const Polyline& p : behind) if (work.touched(p, frame, line) > 0.05) { holderHit = true; out.problems.emplace_back("The shank or the holder hits the workpiece."); break; }
                continue;
            }
            // Only the edges cut, so what is under the middle of the tool has to be gone already.
            if (check && !coreHit && op.process != Process::Holes && tool.milling() && !tool.mill.centre && !m.centre && std::hypot(m.to.x - begin.x, m.to.y - begin.y) < 1e-9 && m.to.z < begin.z - 1e-9) {
                flush();
                const double r = 0.4 * tool.diameter / 2;
                if (work.touched({{0, 0}, {0, r}, {0.1, r}}, frame, {start, line.back()}) > 0.05) { coreHit = true; out.problems.emplace_back("The tool does not cut over its centre, and cannot go straight down into solid material."); }
            }
            if (cutting.empty()) cutting.push_back(start);
            cutting.insert(cutting.end(), line.begin(), line.end());
        }
        flush();
    }
    if (check) {
        const double dwell = op.mill.dwell / 60;
        for (const MillStation& s : path.stations) out.cuttingTime += dwell * static_cast<double>(s.holes.size());
        out.removed = std::max(0.0, stock->volume() - work.volume());
        if (out.removed < 1e-3) out.problems.emplace_back("The tool does not touch the workpiece.");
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
    for (const MillStation& s : path.stations) {
        Point3 at = s.moves.front().to;
        for (const MillMove& m : s.moves) for (const Point3 p : millPoints(at, m, 0.05)) {
            const int n = std::max(1, static_cast<int>(std::ceil(distance(at, p) / 2)));
            for (int i = 1; i <= n && !(out.insert && out.holder); ++i) {
                const Point3 q = lerp(at, p, static_cast<double>(i) / n);
                out.insert = out.insert || hits(cutter, q);
                for (const Polyline& h : behind) out.holder = out.holder || hits(h, q);
            }
            at = p;
        }
    }
    return out;
}

} // namespace nc
