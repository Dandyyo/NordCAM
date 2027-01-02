// Milling along a shape: outside, inside or on the line, in one or more depths and cuts sideways.
#include "core/milling.hpp"
#include "core/offset.hpp"
#include <algorithm>

namespace nc {
namespace {
constexpr double kPi = std::numbers::pi;
// One piece of a pass, for the centre of the tool, going down from one height to another.
struct Piece { Segment s; double from, to; bool lead{false}; int compensation{0}; };

void add(std::vector<Piece>& out, const Profile& p, double from, double to, bool lead = false) {
    const double all = lengthOf(p);
    double done = 0;
    for (const Segment& s : p) {
        const double l = lengthOf(s);
        // A control takes R for arcs up to half a circle.
        const int n = s.center ? std::max(1, static_cast<int>(std::ceil(std::abs(sweepAngle(s)) / radians(170)))) : 1;
        for (int i = 0; i < n; ++i) {
            const double a = done + l * i / n, b = done + l * (i + 1) / n;
            out.push_back({{pointAt(s, static_cast<double>(i) / n), pointAt(s, static_cast<double>(i + 1) / n), s.center, s.ccw}, from + (to - from) * a / std::max(all, 1e-12), from + (to - from) * b / std::max(all, 1e-12), lead});
        }
        done += l;
    }
}
// The edge of the cutter for a piece: the same line or arc, moved to the work. Nothing when it is only a corner.
std::optional<Segment> moved(const Segment& s, double left) {
    if (!s.center) { const Point d = directionAt(s, 0), n = Point{-d.x, d.z} * left; return Segment{s.a + n, s.b + n, {}, false}; }
    const double r = s.radius(), q = r + (s.ccw ? -left : left);
    if (q < 1e-6) return std::nullopt;
    return Segment{*s.center + (s.a - *s.center) * (q / r), *s.center + (s.b - *s.center) * (q / r), s.center, s.ccw};
}
// Where two pieces meet when both go on past their ends.
std::optional<Point> meeting(Segment a, Segment b, double reach) {
    const Point middle = lerp(a.b, b.a, 0.5);
    const auto more = [&](Segment& s) {
        if (!s.center) { const Point d = directionAt(s, 0); s.a = s.a - d * reach; s.b = s.b + d * reach; }
    };
    more(a);
    more(b);
    std::optional<Point> best;
    // An arc is tried as two halves of its circle.
    const auto halves = [](const Segment& s) { if (!s.center) return std::vector<Segment>{s}; const Point o = *s.center * 2.0 - s.a; return std::vector<Segment>{{s.a, o, s.center, true}, {o, s.a, s.center, true}}; };
    for (const Segment& p : halves(a)) for (const Segment& q : halves(b)) for (const Point c : meetings(p, q)) if (distance(c, middle) < reach && (!best || distance(c, middle) < distance(*best, middle))) best = c;
    return best;
}
struct Edge { std::optional<Segment> s; Point end; };
std::vector<Edge> edgesOf(const std::vector<Piece>& pieces, double left, double radius) {
    // The first and the last piece are the lines where the compensation comes on and goes off.
    std::vector<Edge> out(pieces.size());
    for (std::size_t i = 1; i + 1 < pieces.size(); ++i) out[i].s = moved(pieces[i].s, left);
    std::optional<std::size_t> before;
    for (std::size_t i = 1; i + 1 < pieces.size(); ++i) {
        if (!out[i].s) continue;
        if (before) {
            Segment &a = *out[*before].s, &b = *out[i].s;
            if (distance(a.b, b.a) > 1e-5) {
                if (const auto c = meeting(a, b, 4 * radius)) a.b = b.a = *c;
                else b.a = a.b; // a hair of a line instead of the exact corner
            }
        }
        before = i;
    }
    Point at = pieces.front().s.b;
    for (std::size_t i = 1; i + 1 < pieces.size(); ++i) if (out[i].s) { at = out[i].s->a; break; }
    out.front().end = at;
    for (std::size_t i = 1; i + 1 < pieces.size(); ++i) { if (out[i].s) at = out[i].s->b; out[i].end = at; }
    out.back().end = pieces.back().s.b;
    return out;
}
// An arc around a sharp corner becomes a loop in the air: on past the corner, round, and straight in along the next side.
// `drawn` is what the way was made from, `off` away, and it must stay `clear` of `shape`.
Profile looped(Profile p, bool closed, const Profile& drawn, double off, const Profile& shape, double clear, double radius) {
    Profile out;
    // One that starts in the middle of a corner starts after it instead.
    if (closed && p.size() > 2 && p.front().center && p.back().center && distance(*p.front().center, *p.back().center) < 1e-6 && p.front().ccw == p.back().ccw) { p.back().b = p.front().b; p.erase(p.begin()); }
    for (const Segment& s : p) {
        const double turn = s.center ? std::abs(sweepAngle(s)) : 0;
        const bool corner = s.center && std::abs(s.radius() - off) < 1e-4 && turn > radians(20) && turn < radians(160)
            && std::ranges::any_of(drawn, [&](const Segment& b) { return distance(b.a, *s.center) < 1e-4 || distance(b.b, *s.center) < 1e-4; });
        if (!corner) { out.push_back(s); continue; }
        const Point in = directionAt(s, 0), on = directionAt(s, 1);
        const double reach = (off + radius) * std::tan(turn / 2);
        const Point a = s.a + in * reach, b = s.b - on * reach;
        const Point side = Point{-in.x, in.z} * (s.ccw ? -1.0 : 1.0); // the loop turns the other way
        const Segment loop{a, b, a + side * radius, !s.ccw};
        bool room = true;
        for (const Segment& k : {Segment{s.a, a, {}, false}, loop, Segment{b, s.b, {}, false}})
            for (int n = 0; n <= 12 && room; ++n) room = distanceTo(shape, pointAt(k, n / 12.0)) > clear - 1e-3;
        if (!room) { out.push_back(s); continue; }
        out.push_back({s.a, a, {}, false});
        out.push_back(loop);
        out.push_back({b, s.b, {}, false});
    }
    return out;
}
// The parts of a way where a larger tool did not get to the wall. `wall` is from the way to the wall, on the side of it.
std::vector<Profile> leftBy(const Profile& way, bool closed, double side, double wall, const std::vector<Profile>& before, double radius, double more) {
    const double all = lengthOf(way), step = std::clamp(0.02 * wall, 0.05, 0.25);
    const auto left = [&](double l) {
        const Profile here = stretch(way, l, std::min(all, l + 1e-3));
        if (here.empty()) return false;
        const Point d = directionAt(here.front(), 0), at = here.front().a - Point{-d.x, d.z} * (side * wall);
        double most = 1e9;
        for (const Profile& p : before) most = std::min(most, distanceTo(p, at));
        return most > radius + 0.01;
    };
    const int n = std::max(2, static_cast<int>(std::ceil(all / step)));
    std::vector<std::pair<double, double>> parts;
    for (int i = 0; i < n; ++i) {
        const double a = all * i / n, b = all * (i + 1) / n;
        if (!left((a + b) / 2)) continue;
        if (!parts.empty() && a - parts.back().second < 2 * more) parts.back().second = b; else parts.emplace_back(a, b);
    }
    if (parts.empty()) return {};
    if (closed && parts.size() > 1 && parts.front().first + all - parts.back().second < 2 * more) { parts.back().second = parts.front().second + all; parts.erase(parts.begin()); }
    if (closed && parts.size() == 1 && parts[0].second - parts[0].first > all - 2 * more) return {way};
    std::vector<Profile> out;
    for (auto [a, b] : parts) {
        a -= more; b += more;
        if (!closed) { a = std::max(0.0, a); b = std::min(all, b); } else if (a < 0) { a += all; b += all; }
        out.push_back(stretch(way, a, b));
    }
    return out;
}
} // namespace

bool runsBackwards(const Operation& op, const Tool& tool) {
    if (op.onLine) return op.reverse;
    // The tool is on the right of the drawn shape, or on the left when it is inside. On the left of its way it climbs, when it turns with the clock.
    const bool wantLeft = op.mill.climb == (tool.rotation == Rotation::Cw);
    return wantLeft != op.within;
}
bool cutsOnLeft(const Operation& op, const Tool& tool) { return op.onLine ? op.mill.climb == (tool.rotation == Rotation::Cw) : op.within != runsBackwards(op, tool); }

double wallRadius(const Tool& tool, const Milling& m) {
    if (!tool.milling()) return tool.largest() / 2;
    switch (tool.mill.form) {
    case MillForm::Chamfer: return m.chamfer > 0 ? diameterAtDepth(tool, m.chamferBelow) / 2 : tool.largest() / 2;
    case MillForm::CornerRound: return tool.mill.tip / 2;
    default: return tool.diameter / 2;
    }
}
std::vector<double> millLevels(const Operation& op, const Tool& tool) {
    const Milling& m = op.mill;
    if (tool.milling() && tool.mill.form == MillForm::Chamfer && m.chamfer > 0) return {m.chamfer / std::tan(radians(tool.mill.angle / 2)) + m.chamferBelow};
    if (!m.depths.empty() && !m.spiral) return m.depths;
    const double all = op.depth - m.floorStock + m.above, last = m.lastCut > 0 && m.lastCut < all - 1e-9 && !m.spiral ? m.lastCut : 0;
    const int n = std::max(1, static_cast<int>(std::ceil((all - last) / std::max(0.001, op.depthOfCut) - 1e-9)));
    std::vector<double> out;
    for (int i = 1; i <= n; ++i) out.push_back((all - last) * i / n - m.above);
    if (last > 0) out.push_back(all - m.above);
    return out;
}

std::vector<MillStation> repeated(const Milling& m, const std::vector<MillMove>& moves, const Machine& machine) {
    std::vector<MillStation> out;
    for (int i = 0; i < m.count; ++i) {
        double angle = std::remainder(m.angle + m.shapeAngle + i * m.stepAngle(), 360.0);
        if (angle < -1e-6) angle += 360.0;
        if (std::abs(angle) < 1e-6) angle = 0;
        if (machine.turns()) { out.push_back({angle, moves, {}}); continue; }
        if (out.empty()) out.push_back({0, {}, {}});
        const double c = std::cos(radians(angle)), s = std::sin(radians(angle));
        const auto turned = [&](Point3 p) { const double x = p.x - m.centreX, y = p.y - m.centreY; return Point3{m.centreX + c * x - s * y, m.centreY + s * x + c * y, p.z}; };
        for (MillMove k : moves) {
            k.to = turned(k.to);
            for (auto* p : {&k.centre, &k.edge, &k.edgeCentre}) if (*p) *p = turned(**p);
            out[0].moves.push_back(k);
        }
    }
    return out;
}

constexpr const char* kStraightDown = "With G41 or G42 the tool goes straight down beside the shape at each depth after the first, because there is no room for another way.";

std::expected<Toolpath, std::string> makeMillContour(const Operation& op, const Tool& tool, const Reach& stock, const Machine& machine) {
    const Milling& m = op.mill;
    using enum MillForm;
    if (!tool.milling() || tool.mill.form == Tap || tool.mill.form == Reamer || tool.mill.form == BoringHead || tool.mill.form == ThreadSingle || tool.mill.form == ThreadMulti) return std::unexpected("Choose a milling tool that cuts with its side.");
    if (const std::string p = tool.problem(); !p.empty()) return std::unexpected(p);
    if (op.line.empty()) return std::unexpected("Select the shape to machine.");
    if (op.clearance <= 0) return std::unexpected("The clearance must be positive.");
    if (m.count < 1) return std::unexpected("The number of places must be at least 1.");
    if (op.rpm <= 0) return std::unexpected("The spindle speed must be positive.");
    if (m.feed <= 0 || m.plungeFeed <= 0) return std::unexpected("The feed must be positive.");
    const bool chamfer = tool.mill.form == Chamfer && m.chamfer > 0;
    if (const std::string p = millPlaneProblem(m, machine); !p.empty()) return std::unexpected(p);
    if (!chamfer && op.depth - m.floorStock <= 0) return std::unexpected("The depth must be positive.");
    if (!chamfer && m.depths.empty() && op.depthOfCut <= 0) return std::unexpected("The depth of cut must be positive.");
    std::vector<double> levels = millLevels(op, tool);
    if (m.above < 0) return std::unexpected("The start above the surface cannot be negative.");
    for (std::size_t i = 0; i < levels.size(); ++i) if (levels[i] <= (i ? levels[i - 1] : -m.above) + 1e-9) return std::unexpected("The depths must be positive, and each one deeper than the one before.");
    if (m.sideCuts < 1 || (m.sideCuts > 1 && m.sideStep <= 0)) return std::unexpected("The cuts sideways need a distance.");
    if (m.finishCut && (m.finishStep <= 0 || m.finishFeed < 0)) return std::unexpected("The finishing cut needs something to take.");
    if (m.entryFeed < 0 || m.exitFeed < 0) return std::unexpected("The feed must be positive.");
    if (m.startMore < 0 || m.endMore < 0 || m.thickness < 0) return std::unexpected("The lengths cannot be negative.");
    if (m.wallAngle < 0 || m.wallAngle > 75) return std::unexpected("The angle of the wall must be between 0 and 75 degrees.");
    if (m.nullCuts < 0 || m.overlap < 0) return std::unexpected("The overlap and the number of null cuts cannot be negative.");

    const bool closed = isClosed(op.line, 1e-3) || (op.line.size() == 1 && op.line[0].center && distance(op.line[0].a, op.line[0].b) < 1e-6);
    const bool spiral = m.spiral && !chamfer, comp = m.compensation && !op.onLine, ramp = m.ramp && !spiral && !chamfer;
    if (spiral && (!closed || m.before > 0)) return std::unexpected("A spiral needs a closed shape.");
    if (ramp && (m.rampAngle <= 0 || m.rampAngle >= 45)) return std::unexpected("The ramp angle must be between 0 and 45 degrees.");
    if (ramp && (!closed || m.before > 0) && comp) return std::unexpected("G41 and G42 cannot be used while the tool ramps back and forth on an open shape.");

    const bool leans = m.wallAngle > 0 && !chamfer && !op.onLine;
    if (leans && spiral) return std::unexpected("A spiral cannot follow a wall that leans. Use depths instead.");
    if (leans && tool.mill.form == MillForm::Dovetail) return std::unexpected("The wall leans out at the bottom, so it needs an end mill, a bull nose or a ball.");

    Toolpath path;
    const bool back = runsBackwards(op, tool), left = cutsOnLeft(op, tool);
    Profile longer = op.line;
    if (!closed) {
        if (m.startMore > 0) { const Point a = longer.front().a; longer.insert(longer.begin(), {a - directionAt(longer.front(), 0) * m.startMore, a, {}, false}); }
        if (m.endMore > 0) { const Point b = longer.back().b; longer.push_back({b, b + directionAt(longer.back(), 1) * m.endMore, {}, false}); }
    }
    const Profile base = back ? reversed(longer) : longer;
    const bool thin = m.thickness > 0 && !closed && !op.onLine && !chamfer, turns = m.bothWays && !closed && !comp && !thin;
    if (m.bothWays && !closed && comp) path.notes.emplace_back("With G41 or G42 every cut goes the same way.");
    const Point start = base.front().a;
    const double wall = wallRadius(tool, m), side = left ? 1.0 : -1.0;
    if (chamfer && diameterAtDepth(tool, levels[0]) / 2 < wall + m.chamfer - 1e-3) path.warnings.emplace_back("The chamfer is wider than the cutting edge.");
    if (!op.onLine) for (const Segment& s : op.line) if (s.center && s.ccw == op.within && s.radius() < wall + op.finishStock - 1e-4) { path.warnings.emplace_back("The tool is too large for a hollow radius in the shape, and leaves material there."); break; }

    // How much further from the shape the centre is at a depth, when the wall leans. The shape is measured where it was drawn, and
    // the edge that cuts is the corner of the tool.
    const double nose = tool.mill.form == Ball ? tool.diameter / 2 : tool.mill.form == Bull ? tool.mill.corner : 0;
    const double drawnAt = m.height == MillTop::Own ? 0 : m.top - m.shapeHeight;
    const auto lean = [&](double depth) { return leans ? (depth - drawnAt - nose) * std::tan(radians(m.wallAngle)) + nose / std::cos(radians(m.wallAngle)) - nose : 0.0; };
    // The way of the centre for each cut sideways, the last one at the measure.
    struct Rail { Profile p; bool finish; bool left; double feed; Profile shape; };
    const int cuts = op.onLine ? 1 : m.sideCuts;
    const bool finishes = m.finishCut && !op.onLine && !chamfer;
    bool inParts = false, reached = false;
    const double fast = m.feed, fine = m.finishFeed > 0 ? m.finishFeed : m.feed;
    const auto railsAt = [&](double depth) {
        std::vector<Rail> out;
        const double more = lean(depth);
        for (int k = cuts - (finishes ? 0 : 1); k >= 0; --k) for (int face = 0; face < (thin ? 2 : 1); ++face) {
            const bool last = k == 0;
            const double rest = finishes ? (last ? 0 : m.finishStep + (k - 1) * m.sideStep) : k * m.sideStep;
            const double off = op.onLine ? 0 : wall + op.finishStock + rest + more;
            const Profile from = face ? reversed(base) : base;
            const double apart = off + (face ? m.thickness : 0);
            auto lines = offsetProfile(from, side * apart, m.roundCorners);
            std::erase_if(lines, [&](const Profile& p) { return closed && (signedArea(p) > 0) != (signedArea(base) > 0) && apart > 0; });
            const auto shape = std::abs(more) > 1e-9 || face ? offsetProfile(from, side * (apart - wall), true) : std::vector<Profile>{};
            const Profile guard = shape.empty() ? base : shape.front();
            if (last) inParts = inParts || lines.size() > 1;
            reached = reached || (last && !lines.empty());
            std::vector<Profile> ways;
            for (Profile& p : lines) ways.push_back(closed ? startingAt(p, start) : std::move(p));
            if (m.before > 0 && !op.onLine) { // only what the larger tool left
                const double big = m.before / 2;
                const auto was = offsetProfile(from, side * (big + m.beforeStock + more + (face ? m.thickness : 0)), true);
                std::vector<Profile> parts;
                for (const Profile& p : ways) for (Profile& q : leftBy(p, closed, side, wall, was, big + std::max(0.0, m.beforeStock - op.finishStock - rest), 0.3 * wall)) parts.push_back(std::move(q));
                ways = std::move(parts);
            }
            for (Profile& p : ways) {
                if (m.loopCorners && m.roundCorners && apart > 0) p = looped(std::move(p), closed, from, apart, guard, shape.empty() ? off : wall, std::max(0.5, 0.5 * wall));
                out.push_back({std::move(p), last, left, last && finishes ? fine : fast, guard});
            }
        }
        return out;
    };
    std::vector<Rail> rails = railsAt(levels.back());
    if (!reached) return std::unexpected("There is no room for the tool along this shape.");
    if (rails.empty()) return std::unexpected("The tool before this one left nothing that this one can reach.");
    if (inParts) path.notes.emplace_back("The tool does not get all the way along the shape, so it is cut in parts.");

    // A narrow place can be gone from the way of the centre altogether.
    if (!op.onLine && closed && !chamfer && m.before <= 0 && path.notes.empty() && path.warnings.empty()) {
        Polyline line = toPolyline(op.line, 0.01);
        line.pop_back();
        if (area({line}) < 0) std::ranges::reverse(line);
        const double off = wall + op.finishStock;
        const Region shape{std::move(line)};
        const Region missed = op.within ? subtract(shape, grown(grown(shape, -off), off)) : subtract(grown(grown(shape, off), -off), shape);
        if (area(grown(missed, -0.3 * wall)) > 0.01) path.notes.emplace_back("The tool is too large for a part of the area. A smaller one can take the rest.");
    }

    // The way in and out. What is not given is made as large as there is room for.
    const Profile* guard = &rails.front().shape;
    bool onLeft = left; // of the cut that is made now
    const auto fits = [&](const Profile& lead, double off) {
        if (op.onLine) return true;
        for (const Segment& s : lead) for (int i = 0; i <= 8; ++i) if (distanceTo(*guard, pointAt(s, i / 8.0)) < off - 1e-3) return false;
        for (const Segment& s : lead) if (closed) for (const Segment& b : *guard) if (!meetings(s, b).empty()) return false;
        return true;
    };
    bool tight = false, noLine = false;
    const auto leadFor = [&](const Lead& given, Point at, Point along, bool exit) -> Profile {
        const double off = op.onLine ? 0 : std::min(wall, distanceTo(*guard, at));
        if (given.on) {
            const Profile p = leadPath(given, at, along, !onLeft, exit);
            tight = tight || !fits(p, off);
            noLine = noLine || given.length < 1e-6;
            return p;
        }
        if (op.onLine) return {};
        for (const double k : {0.6, 0.4, 0.25, 0.12}) {
            const double r = std::max(0.2, k * tool.largest());
            const Profile p = leadPath({true, r, 90, comp ? std::max(1.0, r) : 0}, at, along, !onLeft, exit);
            if (fits(p, off)) return p;
        }
        noLine = true;
        return {};
    };

    path.tableRadius = comp ? wall : 0;
    // The first cut starts at the surface or over it, and never down in the stock. Only what stands under the middle of the
    // tool counts, because a wall beside it can be higher.
    Region under;
    for (const Rail& k : rails) under = unite(under, strip({toPolyline(k.p, 0.05)}, std::max(0.25 * tool.largest(), stock.solid ? 0.8 * stock.solid->step() : 0)));
    for (const Rail& k : rails) { // and all of the tool where it goes down
        guard = &k.shape;
        const Profile in = leadFor(op.entry, k.p.front().a, directionAt(k.p.front(), 0), false);
        const Point p = in.empty() ? k.p.front().a : in.front().a;
        under = unite(under, strip({{p, p + Point{1e-3, 0}}}, tool.largest() / 2 - kBeside));
    }
    const double given = m.top + (chamfer ? 0 : m.above), begin = startHeight(op, stock, machine, given, under, placeAngles(m));
    if (begin > given) {
        if (!chamfer) { Operation higher = op; higher.mill.above = begin - m.top; levels = millLevels(higher, tool); }
        path.notes.emplace_back(kStartsHigher);
    }
    path.retract = begin + op.clearance;
    path.safe = std::max(highest(stock, m), begin) + op.clearance;
    path.bottom = m.top - levels.back();
    std::vector<MillMove> moves;
    Point3 at{};
    const auto go = [&](MoveKind kind, Point3 p, double feed) { if (moves.empty() || distance(at, p) > 1e-9) moves.push_back({kind, p, {}, false, feed}); at = p; };
    double cleared = 1e9; // how far down the tool has been where it stands
    // Where it has been fed straight down, and how far. The hole that it made there is open when it comes back, also in a wall.
    std::vector<std::pair<Point, double>> plunged;
    const auto opened = [&](Point p) {
        const auto k = std::ranges::find_if(plunged, [&](const auto& q) { return distance(q.first, p) < 1e-6; });
        return k == plunged.end() ? path.retract : std::min(path.retract, k->second + 0.5);
    };
    const auto opens = [&](Point p, double z) { if (const auto k = std::ranges::find_if(plunged, [&](const auto& q) { return distance(q.first, p) < 1e-6; }); k == plunged.end()) plunged.emplace_back(p, z); else k->second = std::min(k->second, z); };
    const auto rapidOver = [&](Point p) {
        const double over = path.retract < path.safe - 1e-6 ? path.safe : path.retract;
        if (moves.empty()) { go(MoveKind::Rapid, {p.z, p.x, path.safe}, 0); cleared = opened(p); }
        else if (std::hypot(at.x - p.z, at.y - p.x) > 1e-6) { go(MoveKind::Rapid, {at.x, at.y, over}, 0); go(MoveKind::Rapid, {p.z, p.x, over}, 0); cleared = opened(p); }
    };
    double feed = m.feed;
    const auto run = [&](std::vector<Piece> pieces) {
        std::vector<Edge> edges;
        if (comp) {
            pieces.front().compensation = left ? 1 : 2;
            pieces.back().compensation = 3;
            edges = edgesOf(pieces, -side * wall, wall);
        }
        const Point first = pieces.front().s.a;
        rapidOver(first);
        const double z = pieces.front().from;
        if (cleared < 1e8 && cleared > z) { go(MoveKind::Rapid, {at.x, at.y, std::max(z, std::min(cleared, at.z))}, 0); }
        go(MoveKind::Feed, {at.x, at.y, z}, m.plungeFeed);
        opens(first, z);
        for (std::size_t i = 0; i < pieces.size(); ++i) {
            const Piece& p = pieces[i];
            MillMove k{p.s.center ? MoveKind::Arc : MoveKind::Feed, {p.s.b.z, p.s.b.x, p.to}, {}, p.s.ccw, feed};
            if (p.lead) k.feed = i < pieces.size() / 2 ? (m.entryFeed > 0 ? m.entryFeed : feed) : (m.exitFeed > 0 ? m.exitFeed : feed);
            if (p.s.center) {
                k.centre = Point3{p.s.center->z, p.s.center->x, p.to};
                const double r = p.s.radius();
                if (m.innerFeed && !op.onLine && !p.lead && p.s.ccw == onLeft) k.feed = std::max(0.1, r / (r + wall)) * feed;
            }
            if (comp) {
                k.compensation = p.compensation;
                const Edge& e = edges[i];
                k.edge = Point3{e.end.z, e.end.x, p.to};
                if (e.s && e.s->center) k.edgeCentre = Point3{e.s->center->z, e.s->center->x, p.to};
            }
            moves.push_back(k);
            at = k.to;
        }
        cleared = at.z + 0.5;
    };

    // `from` is the height that is already cut.
    bool other = false;
    const auto pass = [&](const Rail& rail, double from, double to, bool whole = false) {
        const bool flip = turns && std::exchange(other, !other), ramp = m.ramp && !spiral && !chamfer && !whole;
        const bool closed = isClosed(rail.p, 1e-3) || (rail.p.size() == 1 && rail.p[0].center && distance(rail.p[0].a, rail.p[0].b) < 1e-6);
        const Profile p = flip ? reversed(rail.p) : rail.p;
        guard = &rail.shape;
        onLeft = rail.left != flip;
        feed = rail.feed;
        const double all = lengthOf(p);
        const int again = rail.finish ? m.nullCuts : 0;
        // Deeper down nothing is cut beside the shape yet, so the ramp goes on from the shape itself.
        const Profile in = ramp && !comp && from < begin - 1e-9 ? Profile{} : leadFor(op.entry, p.front().a, directionAt(p.front(), 0), false);
        const auto finish = [&](std::vector<Piece>& out, Point end, Point way) { add(out, leadFor(op.exit, end, way, true), to, to, true); };
        const double ramped = ramp ? (from - to) / std::tan(radians(m.rampAngle)) : 0;
        std::vector<Piece> out;
        const double high = ramp || spiral ? from : to;
        add(out, in, high, high, true);
        if (closed) {
            const double down = spiral ? all * std::ceil((from - to) / op.depthOfCut - 1e-9) : ramped;
            if (down > 0) add(out, stretch(p, 0, down), from, to);
            const double until = down + all * (1 + again) + std::min(m.overlap, all);
            add(out, stretch(p, down, until), to, to);
            finish(out, out.back().s.b, directionAt(out.back().s, 1));
            run(std::move(out));
            if (ramp && comp && !in.empty() && to > path.bottom + 1e-9) { // G41 and G42 need the entry at the next depth too, so what stands where it starts is taken now
                const Point next = in.front().a;
                if (fits({{{at.x, at.y}, next, {}, false}}, wall)) {
                    go(MoveKind::Feed, {next.z, next.x, to}, feed);
                    opens(next, to);
                } else if (!std::ranges::contains(path.notes, kStraightDown)) path.notes.emplace_back(kStraightDown);
            }
            return;
        }
        if (ramped > 0) { // forth and back until it is down, and from the start again
            double done = 0;
            bool forward = true;
            while (done < ramped - 1e-9) {
                const double l = std::min(all, ramped - done), a = from + (to - from) * done / ramped, b = from + (to - from) * (done + l) / ramped;
                add(out, forward ? stretch(p, 0, l) : stretch(reversed(p), 0, l), a, b);
                done += l;
                if (done >= ramped - 1e-9) { if (forward) add(out, reversed(stretch(p, 0, l)), to, to); else if (l < all) add(out, stretch(reversed(p), l, all), to, to); }
                forward = !forward;
            }
        }
        add(out, p, to, to);
        finish(out, p.back().b, directionAt(p.back(), 1));
        run(std::move(out));
        for (int i = 0; i < again; ++i) {
            std::vector<Piece> once;
            if (!ramp) add(once, in, to, to, true);
            add(once, p, to, to);
            finish(once, p.back().b, directionAt(p.back(), 1));
            run(std::move(once));
        }
    };
    const bool whole = finishes && m.finishWhole && !leans && !spiral && levels.size() > 1;
    if (spiral) {
        for (const Rail& r : rails) { pass(r, begin, m.top - levels.back()); }
    } else {
        std::vector<std::vector<Rail>> all;
        for (const double depth : levels) { if (leans) all.push_back(railsAt(depth)); else all.push_back(rails); }
        const auto cut = [&](std::size_t i, const Rail& r) { pass(r, i ? m.top - levels[i - 1] : begin, m.top - levels[i]); };
        // A wall that leans can have another number of cuts at another depth, and then the depths come one by one.
        const bool deep = m.depthFirst && std::ranges::all_of(all, [&](const auto& v) { return v.size() == all.front().size(); });
        if (deep) { for (std::size_t k = 0; k < all.front().size(); ++k) for (std::size_t i = 0; i < all.size(); ++i) if (!whole || !all[i][k].finish) cut(i, all[i][k]); }
        else for (std::size_t i = 0; i < all.size(); ++i) for (const Rail& r : all[i]) if (!whole || !r.finish) cut(i, r);
        if (whole) for (const Rail& r : rails) if (r.finish) pass(r, begin, m.top - levels.back(), true);
    }
    go(MoveKind::Rapid, {at.x, at.y, path.safe}, 0);
    if (comp && noLine) return std::unexpected("G41 and G42 need a straight line in the entry and in the exit, and there is no room for one here.");
    if (tight) path.warnings.emplace_back("The entry or the exit goes into the shape.");

    finishMillPath(path, op, std::move(moves), machine);
    return path;
}

} // namespace nc
