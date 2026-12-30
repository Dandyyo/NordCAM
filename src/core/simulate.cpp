#include "core/simulate.hpp"
#include "core/turning.hpp"
#include <algorithm>

namespace nc {

double revolvedVolume(const Region& r) {
    // Pappus via the signed integral of x^2 dz.
    double v = 0;
    for (const auto& path : r)
        for (std::size_t i = 0; i < path.size(); ++i) {
            const Point a = path[i];
            const Point b = path[(i + 1) % path.size()];
            v -= (b.z - a.z) * (a.x * a.x + a.x * b.x + b.x * b.x) / 3.0;
        }
    return std::abs(v) * std::numbers::pi;
}

const Tool* findTool(const Job& job, const Operation& op) {
    if (op.toolId < 0 || static_cast<std::size_t>(op.toolId) >= job.tools.size()) return nullptr;
    return &job.tools[static_cast<std::size_t>(op.toolId)];
}

ThreadCut ThreadCut::flipped(double length) const {
    ThreadCut c = *this;
    const auto turn = [length](Point p) { return Point{-(p.z + length), p.x}; };
    c.low = turn(high);
    c.high = turn(low);
    c.phase = -(phase + length);
    for (Point& p : c.tooth) p.z = -p.z;
    std::ranges::reverse(c.tooth);
    return c;
}
Threads Threads::flipped(double length) const {
    Threads t;
    t.solid = Workpiece{{}, {}, solid}.flipped(length).stock;
    for (const ThreadCut& c : cuts) t.cuts.push_back(c.flipped(length));
    return t;
}
namespace {
Point along(const ThreadCut& c, double z) {
    const double span = c.high.z - c.low.z;
    return span < 1e-9 ? c.low : lerp(c.low, c.high, (z - c.low.z) / span);
}
// Height of the tooth at a distance from its middle, or nothing beside it.
std::optional<double> height(const Polyline& tooth, double dz) {
    std::optional<double> low;
    for (std::size_t i = 0; i < tooth.size(); ++i) {
        const Point a = tooth[i], b = tooth[(i + 1) % tooth.size()];
        if (dz < std::min(a.z, b.z) || dz > std::max(a.z, b.z)) continue;
        const double span = b.z - a.z;
        const double h = std::abs(span) < 1e-12 ? std::min(a.x, b.x) : a.x + (b.x - a.x) * (dz - a.z) / span;
        if (!low || h < *low) low = h;
    }
    return low;
}
} // namespace
double threadedRadius(const std::vector<ThreadCut>& cuts, double z, double turn, double radius) {
    for (const ThreadCut& c : cuts) {
        double reach = 0;
        for (const Point p : c.tooth) reach = std::max(reach, std::abs(p.z));
        const double base = c.phase + c.lead * turn;
        const double s = c.inside ? -1.0 : 1.0;
        for (double n = std::ceil((z - reach - base) / c.lead); base + n * c.lead <= z + reach; ++n) {
            const double middle = base + n * c.lead;
            if (middle < c.low.z - 1e-9 || middle > c.high.z + 1e-9) continue;
            const auto h = height(c.tooth, z - middle);
            if (!h) continue;
            const double r = along(c, middle).x + s * *h;
            radius = c.inside ? std::max(radius, r) : std::min(radius, r);
        }
    }
    return radius;
}

Region threadSection(const Region& solid, const std::vector<ThreadCut>& cuts, double turn) {
    Region teeth;
    for (const ThreadCut& c : cuts)
        for (double n = std::ceil((c.low.z - c.phase) / c.lead - turn - 1e-9); c.phase + c.lead * (turn + n) <= c.high.z + 1e-9; ++n) {
            const Point middle = along(c, c.phase + c.lead * (turn + n));
            Polyline tooth;
            for (const Point p : c.tooth) tooth.push_back(middle + Point{p.z, c.inside ? -p.x : p.x});
            if (c.inside) std::ranges::reverse(tooth);
            teeth.push_back(std::move(tooth));
        }
    return teeth.empty() ? solid : subtract(solid, unite(teeth, {}));
}

double moveMinutes(const Operation& op, Point from, const Move& m) {
    Polyline line{from};
    appendPoints(Segment{from, m.to, m.center, m.ccw}, 0.01, line);
    double len = 0;
    for (std::size_t i = 1; i < line.size(); ++i) len += distance(line[i - 1], line[i]);
    if (m.kind == MoveKind::Rapid) return len / 20000.0;
    const double x = std::max(0.5, (from.x + m.to.x) / 2.0);
    const double rpm = op.css ? std::min(op.maxRpm, op.cuttingSpeed * 1000.0 / (2.0 * std::numbers::pi * x)) : op.rpm;
    return m.feed > 0 && rpm > 0 ? len / (m.feed * rpm) : 0.0;
}
namespace {
// The first part of a move, by length.
Move shortened(Point from, const Move& m, double part) {
    Move out = m;
    if (!m.center) { out.to = lerp(from, m.to, part); return out; }
    const Point c = *m.center, a = from - c, b = m.to - c;
    double sweep = std::atan2(b.x, b.z) - std::atan2(a.x, a.z);
    if (m.ccw && sweep <= 0) sweep += 2 * std::numbers::pi;
    if (!m.ccw && sweep >= 0) sweep -= 2 * std::numbers::pi;
    const double angle = std::atan2(a.x, a.z) + sweep * part;
    out.to = c + Point{std::cos(angle), std::sin(angle)} * length(a);
    return out;
}
} // namespace
Point positionAt(const Toolpath& path, double moves) {
    if (path.moves.empty()) return {};
    const double whole = std::floor(std::clamp(moves, 0.0, static_cast<double>(path.moves.size())));
    const auto n = static_cast<std::size_t>(whole);
    const Point at = n == 0 ? path.moves.front().to : path.moves[n - 1].to;
    if (n >= path.moves.size() || moves - whole < 1e-9) return at;
    return shortened(at, path.moves[n], moves - whole).to;
}

namespace {
// Where the pieces of a holder pass through the stock. The stock is one half; the other is reached across the centre line.
Region holderOverlap(const Region& pieces, const Polyline& line, const Region& stock) {
    Region out;
    for (const Polyline& piece : pieces)
        for (const double side : {1.0, -1.0}) {
            Polyline shape = piece, path = line;
            for (Point& p : shape) p.x *= side;
            for (Point& p : path) p.x *= side;
            shape = convexHull(std::move(shape));
            if (side < 0) {
                double top = -1e9, reach = -1e9;
                for (const Point p : path) top = std::max(top, p.x);
                for (const Point p : shape) reach = std::max(reach, p.x);
                if (top + reach <= 0) continue;
            }
            for (Polyline& p : intersect(stock, sweepAlong(path, shape))) out.push_back(std::move(p));
        }
    return out;
}
// Skin left by the discretisation is not a collision.
bool solidHit(const Region& hit) { return !hit.empty() && area(inflate(unite(hit, {}), -0.01)) > 0.005; }
} // namespace
bool holderHits(const Tool& tool, Point tip, const Region& stock) {
    return solidHit(holderOverlap(tool.holderShape(), {tip - tool.tipOffset()}, stock));
}

Simulation simulate(const Operation& op, const Tool& tool, const Toolpath& path, const Region& part, const Region& stockIn,
                    const Threads& threadsIn, double from, double to) {
    Simulation out;
    out.stock = stockIn;
    out.threads = threadsIn;
    if (path.moves.empty()) return out;
    const Polyline shape = tool.shape(), body = tool.body();
    const Region holder = to > 1e11 ? tool.holderShape() : Region{}; // playback has no use for the check
    const Point toCentre = tool.tipOffset() * -1.0;
    const Region safePart = part.empty() || tool.threading() ? Region{} : inflate(part, -0.004);
    const auto start = static_cast<std::size_t>(std::max(0.0, from));
    Point at = positionAt(path, from);
    Region gouge;
    bool rapidHit = false, bodyHit = false, holderHit = false, cutThread = false;
    Region pending;
    const auto solid = [&]() -> const Region& { return out.threads.cuts.empty() ? out.stock : out.threads.solid; };
    const auto flush = [&] {
        if (pending.empty()) return;
        const Region swept = unite(pending, {});
        if (!out.threads.cuts.empty() && !tool.threading()) out.threads.solid = subtract(out.threads.solid, swept);
        out.stock = subtract(out.stock, swept);
        if (!safePart.empty()) gouge = unite(gouge, intersect(safePart, swept));
        pending.clear();
    };
    double phase = 0;
    const Move* before = start > 0 && start <= path.moves.size() ? &path.moves[start - 1] : nullptr;
    if (before && before->kind == MoveKind::Thread) // go on in the thread that was begun
        for (std::size_t i = start; i-- > 0 && path.moves[i].kind == MoveKind::Thread;) if (i > 0) phase = path.moves[i - 1].to.z;
    for (std::size_t n = start; n < path.moves.size(); ++n) {
        const double part_ = to - static_cast<double>(n);
        if (part_ <= 1e-9) break;
        const Point begin = n == start ? positionAt(path, static_cast<double>(n)) : at;
        const Move m = part_ < 1.0 ? shortened(begin, path.moves[n], part_) : path.moves[n];
        if (n == start && from <= static_cast<double>(start)) at = begin;
        Polyline line{at + toCentre};
        appendPoints(Segment{at + toCentre, m.to + toCentre, m.center ? std::optional(*m.center + toCentre) : std::nullopt, m.ccw},
                     0.002, line);
        const bool moved = distance(at, m.to) > 1e-9 || m.center;
        if (m.kind == MoveKind::Rapid) {
            flush();
            // Straight out of a thread the tooth goes through the groove it has just cut.
            const bool leaving = before && before->kind == MoveKind::Thread;
            if (n > 0 && moved && !leaving && !rapidHit) {
                Region hit = intersect(solid(), sweepAlong(line, shape));
                // Skin left by the discretisation is not a collision.
                if (area(inflate(hit, -0.01)) > 0.005) {
                    rapidHit = true;
                    out.problems.emplace_back("Rapid move through the stock.");
                }
            }
        } else if (m.kind == MoveKind::Thread) {
            if (!before || before->kind != MoveKind::Thread) phase = begin.z;
            if (moved && std::abs(m.to.z - begin.z) > 1e-6) {
                if (out.threads.cuts.empty()) out.threads.solid = out.stock;
                ThreadCut c;
                c.low = m.to.z < begin.z ? m.to : begin;
                c.high = m.to.z < begin.z ? begin : m.to;
                c.phase = phase;
                c.lead = m.feed;
                c.inside = tool.inside();
                for (const Point p : shape) c.tooth.push_back({p.z, c.inside ? tool.noseRadius - p.x : p.x + tool.noseRadius});
                for (double k = std::ceil((c.low.z - phase) / c.lead - 1e-9); phase + k * c.lead <= c.high.z + 1e-9; ++k) {
                    const Point middle = along(c, phase + k * c.lead) + toCentre;
                    Polyline tooth = shape;
                    for (Point& p : tooth) p = p + middle;
                    pending.push_back(std::move(tooth));
                }
                // A deeper cut in the same groove takes everything the earlier ones left.
                std::erase_if(out.threads.cuts, [&](const ThreadCut& e) {
                    const double apart = std::remainder(e.phase - c.phase, c.lead), side = c.inside ? -1.0 : 1.0;
                    return e.inside == c.inside && std::abs(e.lead - c.lead) < 1e-9 && std::abs(apart) < c.lead / (2.0 * std::max(1, op.threadStarts)) - 1e-6 && e.low.z >= c.low.z - 1e-6 && e.high.z <= c.high.z + op.pitch
                        && e.tooth.size() == c.tooth.size() && side * (along(e, e.low.z).x - along(c, e.low.z).x) > -1e-6 && side * (e.high.x - along(c, std::min(e.high.z, c.high.z)).x) > -1e-6;
                });
                out.threads.cuts.push_back(std::move(c));
                cutThread = true;
            }
        } else {
            for (auto& hull : sweepAlong(line, shape)) pending.push_back(std::move(hull));
        }
        if (!body.empty() && moved && n > 0 && !bodyHit && area(inflate(intersect(solid(), sweepAlong(line, body)), -0.01)) > 0.005) {
            bodyHit = true;
            out.problems.emplace_back("The threading insert hits the workpiece beside the tooth.");
        }
        if (!holder.empty() && !holderHit) {
            Region hit = holderOverlap(holder, line, solid());
            // The holder comes after the insert, so what is cut in this move is gone.
            if (!hit.empty() && !pending.empty()) hit = subtract(unite(hit, {}), unite(pending, {}));
            if (solidHit(hit)) {
                holderHit = true;
                out.problems.emplace_back("The tool holder hits the workpiece.");
            }
        }
        out.cuttingTime += moveMinutes(op, at, m);
        at = m.to;
        before = &path.moves[n];
    }
    flush();
    if (!gouge.empty() && area(gouge) > 0.002) out.problems.emplace_back("The tool cuts into the finished part.");
    out.removed = std::max(0.0, revolvedVolume(stockIn) - revolvedVolume(out.stock));
    if (cutThread && to > 1e11 && out.removed < 1e-6) out.problems.emplace_back("The thread does not touch the workpiece. Check the diameter.");
    return out;
}

std::vector<OperationResult> calculate(const Job& job) {
    std::vector<OperationResult> out;
    Region stock = job.work.stock; // main spindle frame
    Threads threads;
    const Workpiece subBase = job.work.flipped(job.partLength);
    for (const Operation& op : job.operations) {
        OperationResult r;
        Workpiece w = op.side == Side::Sub ? subBase : job.work;
        w.stock = stock;
        if (op.side == Side::Sub) w.stock = Workpiece{{}, {}, stock}.flipped(job.partLength).stock;
        if (!op.shape.empty()) { w.part = op.shape; w.arcs = op.shapeArcs; }
        const Tool* tool = findTool(job, op);
        r.before = w;
        r.stockAfter = w.stock;
        r.threadsBefore = r.threadsAfter = op.side == Side::Sub ? threads.flipped(job.partLength) : threads;
        if (op.process == Process::Code) {
            // Free text; nothing to calculate.
        } else if (!tool) {
            r.error = "Choose a tool.";
        } else if (auto path = makeToolpath(op, *tool, w)) {
            r.path = std::move(*path);
            r.problems = r.path.warnings;
            // Without an offset the nose is meant to cut into the shape.
            const bool on = op.onLine && op.process == Process::Contour;
            Simulation s = simulate(op, *tool, r.path, on ? Region{} : w.part, w.stock, r.threadsBefore);
            r.threadsAfter = s.threads;
            r.problems.insert(r.problems.end(), s.problems.begin(), s.problems.end());
            r.cuttingTime = s.cuttingTime;
            // A cut that goes past its shape may meet another part of the finished part.
            if (const Region& whole = op.side == Side::Sub ? subBase.part : job.work.part; !on && (op.beyondA > 0 || op.beyondB > 0) && !whole.empty())
                if (area(intersect(subtract(w.stock, s.stock), inflate(whole, -0.02))) > 0.02) r.problems.emplace_back("Past the end of the shape the tool cuts into the finished part.");
            // Parting off leaves only the piece on the spindle side.
            r.stockAfter = std::move(s.stock);
        } else {
            r.error = path.error();
        }
        stock = op.side == Side::Sub ? Workpiece{{}, {}, r.stockAfter}.flipped(job.partLength).stock : r.stockAfter;
        threads = op.side == Side::Sub ? r.threadsAfter.flipped(job.partLength) : r.threadsAfter;
        out.push_back(std::move(r));
    }
    return out;
}

} // namespace nc
