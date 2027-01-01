#include "core/simulate.hpp"
#include "core/finished.hpp"
#include "core/milling.hpp"
#include "core/progress.hpp"
#include "core/route.hpp"
#include "core/stickout.hpp"
#include "core/turning.hpp"
#include <algorithm>
#include <chrono>
#include <optional>
#include <tuple>
#include <utility>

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

ToolUse toolUse(const Job& job, const std::vector<OperationResult>& results, const Tool& tool) {
    ToolUse out;
    for (std::size_t i = 0; i < job.operations.size() && i < results.size(); ++i) {
        const Operation& o = job.operations[i];
        const Tool* t = usesTool(o.process) ? findTool(job, o) : nullptr;
        const auto same = [&](Tool a) { a.data = tool.data; return a == tool; }; // those are not in the job
        if (t && (t == &tool || same(*t))) out.cutting += results[i].cuttingTime - results[i].rapidTime;
    }
    return out;
}
double leftOver(const Region& part, Point p) {
    double best = 1e300;
    for (const Polyline& l : part) for (std::size_t i = 0; i < l.size(); ++i) {
        const Point a = l[i], b = l[(i + 1) % l.size()], d = b - a;
        if (a.x < 1e-6 && b.x < 1e-6) continue; // the centre line is not a surface
        const double n = d.z * d.z + d.x * d.x;
        const double t = n < 1e-18 ? 0 : std::clamp(((p.z - a.z) * d.z + (p.x - a.x) * d.x) / n, 0.0, 1.0);
        best = std::min(best, distance(p, a + d * t));
    }
    if (best > 1e299) return 0;
    return strictlyInside(part, {p.z, std::max(p.x, 1e-5)}) ? -best : best; // the centre line is inside
}
Comparison compare(const Region& stock, const Region& part, double step) {
    Comparison out;
    const auto box = bounds(part);
    if (!box) return out;
    for (const Polyline& l : stock) {
        std::vector<Comparison::At>& to = out.outline.emplace_back();
        for (std::size_t i = 0; i < l.size(); ++i) {
            const Point a = l[i], b = l[(i + 1) % l.size()];
            const bool centre = a.x < 1e-6 && b.x < 1e-6;
            const int n = centre ? 1 : std::max(1, static_cast<int>(std::ceil(distance(a, b) / step)));
            for (int k = 0; k < n; ++k) {
                const Point p = lerp(a, b, static_cast<double>(k) / n);
                Comparison::At at{p, leftOver(part, p), p.z < box->zMin - kSame};
                if (!at.behind && at.left > out.most) { out.most = at.left; out.mostAt = p; }
                if (!at.behind && at.left < out.least) { out.least = at.left; out.leastAt = p; }
                to.push_back(at);
            }
        }
    }
    return out;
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

double moveMinutes(const Operation& op, Point from, const Move& m, double rapid) {
    Polyline line{from};
    appendPoints(Segment{from, m.to, m.center, m.ccw}, 0.01, line);
    double len = 0;
    for (std::size_t i = 1; i < line.size(); ++i) len += distance(line[i - 1], line[i]);
    if (m.kind == MoveKind::Rapid) return len / (1000.0 * std::max(0.1, rapid));
    if (m.feed <= 0) return 0;
    if (m.rpm > 0 || !op.css) { const double rpm = m.rpm > 0 ? m.rpm : op.rpm; return rpm > 0 ? len / (m.feed * rpm) : 0; }
    if (op.maxRpm <= 0 || op.cuttingSpeed <= 0) return 0;
    // The speed follows the radius, and nearer the centre than `lowest` the spindle turns as fast as it may.
    const double k = op.cuttingSpeed * 1000.0 / (2.0 * std::numbers::pi), lowest = k / op.maxRpm;
    double minutes = 0;
    for (std::size_t i = 1; i < line.size(); ++i) {
        const auto [lo, hi] = std::minmax({std::abs(line[i - 1].x), std::abs(line[i].x)});
        const double mean = hi <= lowest ? lowest : lo >= lowest ? (lo + hi) / 2 : ((lowest - lo) * lowest + (hi * hi - lowest * lowest) / 2) / (hi - lo);
        minutes += distance(line[i - 1], line[i]) * mean / (k * m.feed);
    }
    return minutes;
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
std::vector<double> moveTimes(const Operation& op, const Toolpath& path, double rapid) {
    std::vector<double> out;
    double sum = 0;
    std::size_t n = 0;
    for (const MillStation& s : path.stations) {
        for (std::size_t i = 0; i < s.moves.size(); ++i) out.push_back(sum += millMinutes(path, n++, rapid));
        if (!out.empty()) out.back() = sum += op.mill.dwell / 60 * static_cast<double>(s.holes.size());
    }
    if (path.stations.empty()) for (std::size_t i = 0; i < path.moves.size(); ++i) out.push_back(sum += moveMinutes(op, path.moves[i ? i - 1 : 0].to, path.moves[i], rapid));
    return out;
}
Readout readout(const Operation& op, const Toolpath& path, double moves, bool turns, bool cutterCentre) {
    Readout out;
    const bool sub = op.side == Side::Sub;
    auto n = static_cast<std::size_t>(std::max(0.0, std::ceil(moves - 1e-9) - 1)); // between two moves it is the one that is done
    if (path.stations.empty()) {
        if (path.moves.empty()) return out;
        const Point p = positionAt(path, moves);
        const Move& m = path.moves[std::min(n, path.moves.size() - 1)];
        out.at = {2 * p.x, 0, sub ? -p.z : p.z};
        out.kind = m.kind;
        out.ccw = m.ccw != sub;
        out.feed = m.kind == MoveKind::Rapid ? 0 : m.feed;
        out.rpm = m.rpm > 0 ? m.rpm : !op.css ? op.rpm : std::abs(p.x) < 1e-6 ? op.maxRpm : std::min(op.maxRpm, op.cuttingSpeed * 1000 / (2 * std::numbers::pi * std::abs(p.x)));
        return out;
    }
    const MillPlaceNow now = millPosition(path, moves, !cutterCentre);
    const double side = sub && op.mill.plane == MillPlane::Around ? -1 : 1; // the second spindle holds the part the other way round
    out.milling = true;
    out.at = {side * now.at.x, side * now.at.y, now.at.z};
    if (turns) { const double c = sub ? -now.angle : now.angle; out.c = c - 360 * std::floor(c / 360 + 1e-9); }
    out.rpm = op.rpm;
    for (const MillStation& s : path.stations) {
        if (n >= s.moves.size() && &s != &path.stations.back()) { n -= s.moves.size(); continue; }
        if (s.moves.empty()) break;
        const std::size_t k = std::min(n, s.moves.size() - 1);
        const MillMove& m = s.moves[k];
        const bool quick = m.kind == MoveKind::Rapid && path.turning() && k > 0; // the program has a fast feed there
        out.kind = quick || m.kind == MoveKind::Arc ? (m.centre ? MoveKind::Arc : MoveKind::Feed) : m.kind;
        out.ccw = m.ccw != (sub && path.polar);
        out.feed = quick ? 1000 * kTurningRapid : m.kind == MoveKind::Rapid ? 0 : m.feed;
        break;
    }
    return out;
}

bool holderHits(const Tool& tool, Point tip, const Region& stock) {
    return solidHit(holderOverlap(tool.holderShape(), {tip - tool.tipOffset()}, stock));
}

Simulation simulate(const Operation& op, const Tool& tool, const Toolpath& path, const Region& part, const Region& stockIn,
                    const Threads& threadsIn, double from, double to, double rapid) {
    Simulation out;
    out.stock = stockIn;
    out.threads = threadsIn;
    if (path.moves.empty()) return out;
    const Polyline shape = tool.shape(), body = tool.body();
    const Region pieces = tool.pieces();
    const auto swept = [&](const Polyline& way) { Region all; for (const Polyline& p : pieces) for (Polyline& hull : sweepAlong(way, p)) all.push_back(std::move(hull)); return pieces.size() > 1 ? unite(all, {}) : all; };
    const Region holder = to > 1e11 ? tool.holderShape() : Region{}; // playback has no use for the check
    const Point toCentre = tool.tipOffset() * -1.0;
    // A hole may be drilled before the inside is drawn, or without drawing it at all.
    const Region safePart = part.empty() || tool.threading() || tool.kind == ToolKind::Drill ? Region{} : inflate(part, -0.004);
    const auto start = static_cast<std::size_t>(std::max(0.0, from));
    Point at = positionAt(path, from);
    Region gouge;
    bool rapidHit = false, bodyHit = false, holderHit = false, cutThread = false;
    Region pending;
    const auto solid = [&]() -> const Region& { return out.threads.cuts.empty() ? out.stock : out.threads.solid; };
    const auto flush = [&] {
        if (pending.empty()) return;
        const Region taken = unite(pending, {});
        if (!out.threads.cuts.empty() && !tool.threading()) out.threads.solid = subtract(out.threads.solid, taken);
        out.stock = subtract(out.stock, taken);
        if (!safePart.empty()) gouge = unite(gouge, intersect(safePart, taken));
        pending.clear();
    };
    double phase = 0;
    const Move* before = start > 0 && start <= path.moves.size() ? &path.moves[start - 1] : nullptr;
    if (before && before->kind == MoveKind::Thread) // go on in the thread that was begun
        for (std::size_t i = start; i-- > 0 && path.moves[i].kind == MoveKind::Thread;) if (i > 0) phase = path.moves[i - 1].to.z;
    for (std::size_t n = start; n < path.moves.size(); ++n) {
        const double part_ = to - static_cast<double>(n);
        if (part_ <= 1e-9) break;
        tell(static_cast<double>(n - start) / static_cast<double>(path.moves.size() - start));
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
                Region hit = intersect(solid(), swept(line));
                // Skin left by the discretisation is not a collision.
                if (area(inflate(hit, -0.01)) > 0.005) {
                    rapidHit = true;
                    out.problems.emplace_back("Rapid move through the stock.", static_cast<double>(n));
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
            for (auto& hull : swept(line)) pending.push_back(std::move(hull));
        }
        if (!body.empty() && moved && n > 0 && !bodyHit && area(inflate(intersect(solid(), sweepAlong(line, body)), -0.01)) > 0.005) {
            bodyHit = true;
            out.problems.emplace_back("The threading insert hits the workpiece beside the tooth.", static_cast<double>(n));
        }
        if (!holder.empty() && !holderHit) {
            Region hit = holderOverlap(holder, line, solid());
            // The holder comes after the insert, so what is cut in this move is gone.
            if (!hit.empty() && !pending.empty()) hit = subtract(unite(hit, {}), unite(pending, {}));
            if (solidHit(hit)) {
                holderHit = true;
                out.problems.emplace_back("The tool holder hits the workpiece.", static_cast<double>(n));
            }
        }
        const double time = moveMinutes(op, at, m, rapid);
        out.cuttingTime += time;
        if (m.kind == MoveKind::Rapid) out.rapidTime += time;
        at = m.to;
        before = &path.moves[n];
    }
    flush();
    if (!gouge.empty() && area(gouge) > 0.002) { // the first move that takes a good part of it
        double where = -1, most = 0;
        Point from_ = path.moves.front().to;
        for (std::size_t n = 0; n < path.moves.size() && most < 0.002; ++n) {
            const Move& m = path.moves[n];
            Polyline line{from_ + toCentre};
            appendPoints(Segment{from_ + toCentre, m.to + toCentre, m.center ? std::optional(*m.center + toCentre) : std::nullopt, m.ccw}, 0.002, line);
            from_ = m.to;
            if (m.kind == MoveKind::Feed || m.kind == MoveKind::Arc) if (const double a = area(intersect(gouge, unite(swept(line), {}))); a > most) { most = a; where = static_cast<double>(n); }
        }
        out.problems.emplace_back("The tool cuts into the finished part.", where);
    }
    out.removed = std::max(0.0, revolvedVolume(stockIn) - revolvedVolume(out.stock));
    if (cutThread && to > 1e11 && out.removed < 1e-6) out.problems.emplace_back("The thread does not touch the workpiece. Check the diameter.");
    return out;
}

ChuckHit chuckHit(const Tool& tool, const Toolpath& path, const Region& chuck) {
    ChuckHit out;
    const auto box = bounds(chuck);
    if (!box || path.moves.empty()) return out;
    const Polyline shape = tool.shape(), body = tool.body(); // the insert beside the tooth of a threading tool
    const Region holder = tool.holderShape();
    const Point toCentre = tool.tipOffset() * -1.0;
    double reach = 0, holderReach = 0; // towards the chuck
    for (const Polyline* l : {&shape, &body}) for (const Point p : *l) reach = std::min(reach, p.z);
    for (const Polyline& l : holder) for (const Point p : l) holderReach = std::min(holderReach, p.z);
    Point at = path.moves.front().to;
    double n = -1;
    for (const Move& m : path.moves) {
        n += 1;
        Polyline line{at + toCentre};
        appendPoints(Segment{at + toCentre, m.to + toCentre, m.center ? std::optional(*m.center + toCentre) : std::nullopt, m.ccw}, 0.01, line);
        at = m.to;
        double low = 1e9;
        for (const Point p : line) low = std::min(low, p.z);
        if (!out.insert && low + reach < box->zMax && (solidHit(intersect(chuck, sweepAlong(line, shape))) || (!body.empty() && solidHit(intersect(chuck, sweepAlong(line, body)))))) { out.insert = true; out.insertAt = n; }
        if (!out.holder && low + holderReach < box->zMax && solidHit(holderOverlap(holder, line, chuck))) { out.holder = true; out.holderAt = n; }
    }
    return out;
}
namespace {
// The holder can hit, and then it helps to know how far out the tool has to be.
void tellReach(std::vector<Problem>& all, const char* hits, double reach, double least) {
    const auto said = std::ranges::find(all, std::string(hits));
    if (const double more = std::ceil(least - reach - 1e-6); said != all.end() && more > 0) *said = Problem("The holder hits the workpiece. The tool has to reach at least %1 further out.", said->move, more);
}
// Far enough out that the tool is clear of everything on its way home.
Polyline homeward(Point p, const Region& stock, const Region& chuck) {
    double top = p.x;
    for (const Region* r : {&stock, &chuck}) if (const auto b = bounds(*r)) top = std::max(top, b->xMax);
    return {p, {p.z, top + 100}};
}
} // namespace
bool sameToolGoesOn(const Tool& tool, const OperationResult& before, const OperationResult& now, std::size_t side, bool thread) {
    const auto &last = before.path.moves, &next = now.path.moves;
    if (last.empty() || next.empty()) return true;
    const Region chuck = now.held[side].swept();
    const auto free = [&](double z) {
        const Point from = last.back().to, to{z, next.front().to.x};
        const Polyline way{from, {to.z, from.x}, to};
        if (wayHits(tool, way, now.before.stock)) return false;
        Toolpath path;
        for (const Point p : way) path.moves.push_back({MoveKind::Rapid, p, {}, false, 0});
        const ChuckHit hit = chuckHit(tool, path, chuck);
        return !hit.insert && !hit.holder;
    };
    return free(next.front().to.z) && (!thread || free(next.back().to.z));
}
bool chuckHits(const Tool& tool, Point tip, const Region& chuck) {
    const ChuckHit h = chuckHit(tool, {{{MoveKind::Rapid, tip, {}, false, 0}}, {}, {}}, chuck);
    return h.insert || h.holder;
}

Region seenFromOther(const Region& stock, double length) { return Workpiece{{}, {}, stock}.flipped(length).stock; }
namespace {
Held holdIn(const Job& job, int spindle, const Region& stock) {
    const Chucking& c = job.chucking[static_cast<std::size_t>(spindle)];
    return hold(c, job.machine.chuck(c.chuck), stock);
}
// Z of the spindle nose, also when the chuck is not chosen yet.
double noseBehind(const Job& job, int spindle, const Region& stock) {
    Chucking c = job.chucking[static_cast<std::size_t>(spindle)];
    const ChuckType* type = job.machine.chuck(c.chuck);
    if (!type) type = job.machine.standardChuck(spindle);
    c.on = true;
    return hold(c, type, stock).back();
}
bool chucksMeet(const Held& a, const Held& b, double length) { return a.on && b.on && -(b.front + length) < a.front; }
} // namespace
Held chuckOn(const Job& job, int spindle, const Region& stock) {
    Held h = holdIn(job, spindle, stock);
    if (h.on) return h;
    h.diameter = 200; // a plain disc; the real nose is not known
    h.height = 25;
    h.bore = 60;
    h.front = noseBehind(job, spindle, stock) + h.height;
    return h;
}
Region secondStock(const Job& job) {
    if (!job.second.stock.empty()) return job.second.stock;
    return seenFromOther(job.work.part.empty() ? job.work.stock : job.work.part, job.partLength);
}
double secondOrigin(const Job& job) { return noseBehind(job, 0, job.work.stock) + job.machine.spindleDistance + noseBehind(job, 1, secondStock(job)); }
std::expected<double, std::string> transferPosition(const Job& job, const Region& stock, Side giver, double length) {
    const int from = giver == Side::Main ? 0 : 1;
    for (const Chucking& c : job.chucking) if (!c.on || !job.machine.chuck(c.chuck)) return std::unexpected("Choose a chuck for both spindles in the document first.");
    const Held a = holdIn(job, from, stock), b = holdIn(job, 1 - from, seenFromOther(stock, length));
    if (!a.on || !b.on) return std::unexpected("There is no stock left to machine.");
    if (chucksMeet(a, b, length)) return std::unexpected("There is no room for both chucks on the workpiece.");
    // The two noses are this far apart when both hold the part.
    const double apart = -(b.back() + length) - a.back();
    return apart - job.machine.spindleDistance + kTransferClearance;
}

namespace {
// The smallest hole a bar has to be in while it cuts: the diameter it turns itself, or for a groove the hole that is there.
std::optional<double> holeFor(const Tool& tool, const Toolpath& path, const Region& stock) {
    const auto box = bounds(stock);
    if (!box || path.moves.empty()) return {};
    std::optional<double> x;
    double deepest = 1e300;
    Point at = path.moves.front().to;
    for (const Move& m : path.moves) {
        if (m.kind != MoveKind::Rapid && std::min(at.z, m.to.z) < box->zMax - 0.5) {
            deepest = std::min(deepest, m.to.z);
            // A cut towards the centre at the bottom says nothing about the hole.
            if (!tool.groove() && std::abs(m.to.z - at.z) > std::abs(m.to.x - at.x)) x = std::min(x.value_or(1e300), std::max(at.x, m.to.x));
        }
        at = m.to;
    }
    if (tool.groove() && deepest < box->zMax) {
        const double reach = box->xMax + 1;
        if (const auto wall = bounds(intersect(stock, Region{{{deepest, -reach}, {box->zMax + 1, -reach}, {box->zMax + 1, reach}, {deepest, reach}}}))) x = wall->xMin;
    } else if (x) { // the first cuts at the bottom of a blind hole take what the drill left at the centre, and the bar stands in the hole in front of it
        if (const auto left = bounds(intersect(stock, rectangle({deepest, box->zMax + 1, -1, 0.1})))) x = std::max(*x, holeInFront(stock, left->zMax + 0.01).value_or(0));
    }
    return x ? std::optional(2 * *x) : std::nullopt;
}
// Tells where the calculation is, and how long each operation took. The parts are by what was measured the last time.
class Course {
public:
    // `kept`: those that are likely to be there already.
    Course(const Job& job, Progress* progress, const std::vector<std::optional<std::size_t>>& kept) : to_(progress) {
        for (std::size_t i = 0; i < job.operations.size(); ++i) {
            Progress::Effort e = to_ && i < to_->expected.size() ? to_->expected[i] : Progress::Effort{};
            if (kept[i]) e = {1e-3, 0}; else if (e.all() <= 0) e = guess(job.operations[i]);
            effort_.push_back(e);
            all_ += e.all();
        }
        if (to_) to_->took.assign(effort_.size(), {});
    }
    // The next operation begins: finding its path is the first part of it.
    void next(std::size_t i) {
        at_ = i;
        if (to_) to_->begin(static_cast<int>(i));
        begun_ = std::chrono::steady_clock::now();
        part(before_, before_ + effort_[i].path);
        tell(0);
    }
    void tries() {
        path_ = seconds();
        if (to_) to_->beginTrying();
        part(before_ + effort_[at_].path, before_ + effort_[at_].all());
    }
    void skip() { before_ += effort_[at_].all(); } // it was there from before
    void done() {
        const double all = seconds();
        if (to_) to_->took[at_] = to_->trying() ? Progress::Effort{path_, all - path_} : Progress::Effort{all, 0};
        before_ += effort_[at_].all();
    }
private:
    // Seconds on an ordinary computer. Only how they compare matters.
    static Progress::Effort guess(const Operation& op) {
        if (op.off || !usesTool(op.process)) return {1e-3, 0};
        if (op.process == Process::Mill3D) return {3, 5};
        if (onModel(op)) return op.process == Process::MillDynamic ? Progress::Effort{6, 2} : Progress::Effort{10, 2};
        if (op.process == Process::MillDynamic) return {1, 1.5};
        if (op.process == Process::MillRough) return {0.2, 0.8};
        return mills(op.process) ? Progress::Effort{0.05, 0.3} : Progress::Effort{0.02, 0.05};
    }
    void part(double from, double to) { stage_.reset(); stage_.emplace(whole_.part(from / all_, to / all_)); }
    [[nodiscard]] double seconds() const { return std::chrono::duration<double>(std::chrono::steady_clock::now() - begun_).count(); }
    Progress* to_;
    Teller whole_{to_};
    std::vector<Progress::Effort> effort_;
    double all_{0}, before_{0}, path_{0};
    std::size_t at_{0};
    std::chrono::steady_clock::time_point begun_;
    std::optional<Telling> stage_;
};
// How deep a tool goes into the part where it breaks an edge that is not drawn broken, or makes a centre hole that is not drawn.
double edgeBreak(const Operation& op, const Tool& tool) {
    if (!tool.centre.empty()) return tool.centreProfile().back().z + 0.1;
    if (!tool.milling()) return 0;
    if (tool.mill.form == MillForm::CornerRound) return tool.mill.corner + 0.1;
    if (tool.mill.form == MillForm::Chamfer) return op.process == Process::Holes ? tool.largest() / 2 : op.mill.chamfer + 0.1;
    return 0;
}
constexpr double kFinishCut = 2.5; // mm straight out from the surface; more than this is roughing
void tellCut(OperationResult& r, const Operation& op, const Tool& tool, const std::optional<CutInto>& cut) {
    if (!cut) return;
    if (cut->depth > edgeBreak(op, tool)) r.problems.emplace_back("The tool cuts %1 into the finished part.", cut->move, cut->depth);
    else r.path.notes.emplace_back(!tool.centre.empty() ? "The centre hole is larger than on the finished part, or the finished part has none." : tool.mill.form == MillForm::CornerRound ? "The rounding is larger than on the finished part, or the finished part has none." : "The chamfer is larger than on the finished part, or the finished part has none.");
}
constexpr const char* kBothHold = "Both chucks hold the part after this transfer, so a cut-off has to come next.";
constexpr const char* kNoStop = "There is no program stop before the last cut, so it cannot be measured. Give this operation a stop in Operation data.";
constexpr const char* kNotHere = "The part is not in this spindle here.";
constexpr const char* kMixedUp = "Another tool in the program has the same number and suffix, and the machine cannot tell them apart.";
constexpr const char* kNoRoom = "The workpiece does not fit between the spindles.";
// Two operations that give the same path. What is left out here is only for the list and the program.
Operation pathOnly(Operation o) {
    o.comment.clear(); o.textBefore.clear(); o.textAfter.clear(); o.coolants.clear();
    o.id = o.tile = o.link = o.step = o.stop = o.toolId = 0;
    o.lockData = o.simulationStop = false;
    o.mill.from.clear();
    return o;
}
std::optional<Tool> shapeOnly(const Tool* t) {
    if (!t) return {};
    Tool k = *t;
    k.name.clear(); k.comment.clear(); k.holder.clear(); k.material.clear(); k.data.clear();
    k.number = k.suffix = k.tile = 0;
    k.life = 0;
    k.inch = false;
    return k;
}
// For each operation the one it was before, or nothing when it has to be calculated.
std::vector<std::optional<std::size_t>> sameAsBefore(const Job& job, const Earlier* earlier) {
    std::vector<std::optional<std::size_t>> out(job.operations.size());
    if (!earlier || earlier->results.size() != earlier->job.operations.size()) return out;
    struct What { Operation op; std::optional<Tool> tool; bool operator==(const What&) const = default; };
    const auto all = [](const Job& j) { std::vector<What> w; for (const Operation& o : j.operations) w.push_back({pathOnly(o), shapeOnly(findTool(j, o))}); return w; };
    const auto now = all(job), then = all(earlier->job);
    std::vector<char> used(then.size(), 0);
    const auto take = [&](std::size_t i, std::size_t k) {
        if (out[i] || used[k] || job.operations[i].off || earlier->job.operations[k].off || !earlier->results[k].from || !(now[i] == then[k])) return;
        out[i] = k;
        used[k] = 1;
    };
    // The one in the same place first, then the one with the same number, and then any: they can have changed places.
    for (std::size_t i = 0; i < std::min(now.size(), then.size()); ++i) take(i, i);
    for (std::size_t i = 0; i < now.size(); ++i) for (std::size_t k = 0; k < then.size(); ++k) if (job.operations[i].tile == earlier->job.operations[k].tile) take(i, k);
    for (std::size_t i = 0; i < now.size(); ++i) for (std::size_t k = 0; k < then.size(); ++k) take(i, k);
    return out;
}
} // namespace
// The job without what each operation is compared for on its own.
std::shared_ptr<const Job> setupOf(const Job& job) {
    Job s;
    s.partLength = job.partLength; s.machine = job.machine.forPaths(); s.chucking = job.chucking; s.work = job.work; s.second = job.second; s.secondLength = job.secondLength;
    s.blocks = job.blocks; s.models = job.models; s.finished = job.finished;
    return std::make_shared<const Job>(std::move(s));
}
static bool usesFinished(const Operation& o) { return mills(o.process) || o.process == Process::Drill; }
bool sameSetup(const Job& a, const Job& b, const Operation& op) {
    if (a.partLength != b.partLength || a.machine.forPaths() != b.machine.forPaths() || a.chucking != b.chucking || a.work != b.work || a.second != b.second || a.secondLength != b.secondLength || a.blocks != b.blocks) return false;
    const std::size_t side = op.side == Side::Sub ? 1 : 0;
    if (usesFinished(op) && a.finished[side] != b.finished[side]) return false;
    const auto model = [&](const Job& j) { const auto m = std::ranges::find_if(j.models, [&](const ModelAt& k) { return k.id == op.model && k.side == op.side; }); return m == j.models.end() ? nullptr : m->mesh; };
    return !mills(op.process) || model(a) == model(b);
}
bool Moment::same(const Moment& o, std::size_t s) const {
    return at[s] == o.at[s] && held[s] == o.held[s] && together == o.together && (solid[s] == o.solid[s] || (solid[s] && o.solid[s] && solid[s]->sameAs(*o.solid[s])));
}
static void calculateFrom(const Job& job, Progress* progress, const Earlier* earlier, const std::vector<std::optional<std::size_t>>& known, bool all, std::vector<OperationResult>& out) {
    const auto setup = setupOf(job);
    Course course(job, progress, all ? std::vector<std::optional<std::size_t>>(known.size()) : known);
    // What is on each spindle, seen from there.
    using Place = Moment::Place;
    std::array<Place, 2> at{Place{job.work, job.work.stock, {}, job.partLength}, Place{job.second, job.second.stock, {}, job.secondLength}};
    std::array<std::shared_ptr<const Solid>, 2> solid;
    for (const std::size_t s : {0u, 1u}) if (job.blocks[s] && !at[s].stock.empty()) solid[s] = std::make_shared<const Solid>(stockSolid(job, [&](int rays) { return Solid::block(*job.blocks[s], rays); }));
    // A thread mill asks for a finer picture of a rectangular stock. When it comes after other operations, the stock they have is used.
    if (earlier) for (const OperationResult& e : earlier->results) if (e.start && e.setup && e.setup->blocks == job.blocks) {
        for (const std::size_t s : {0u, 1u}) if (solid[s] && e.start->solid[s] && e.start->at[s] == at[s]) solid[s] = e.start->solid[s];
        break;
    }
    const auto start = std::make_shared<const Moment>(Moment{at, solid, {}, {}});
    std::array<std::optional<Solid>, 2> finished; // the part as it is to be, in the same rays
    std::array<std::optional<Held>, 2> held;
    std::array<Region, 2> chuck;
    const std::array<Region, 2> expected{job.work.stock, secondStock(job)};
    const auto grab = [&](std::size_t s) {
        const bool empty = at[s].stock.empty();
        held[s] = chuckOn(job, static_cast<int>(s), empty ? expected[s] : at[s].stock);
        if (empty) held[s]->front += noseBehind(job, static_cast<int>(s), expected[s]) - held[s]->back();
        chuck[s] = held[s]->swept();
    };
    // The whole part goes over, as it is at that moment.
    const auto move = [&](std::size_t from) {
        Place &a = at[from], &b = at[1 - from];
        b.stock = seenFromOther(a.stock, a.length);
        b.threads = a.threads.flipped(a.length);
        if (b.base.part.empty()) { const Workpiece w = a.base.flipped(a.length); b.base.part = w.part; b.base.arcs = w.arcs; }
        b.length = a.length;
        solid[1 - from] = solid[from] ? std::make_shared<const Solid>(solid[from]->flipped(a.length)) : nullptr;
        solid[from].reset();
        a.stock.clear();
        a.threads = {};
        held = {};
    };
    // Between a transfer that keeps both chucks closed and the cut-off: the operation number of the transfer.
    std::optional<std::size_t> together;
    std::vector<const Tool*> called;
    std::array<bool, 2> old{}; // what is on the spindle comes from an operation that is outdated
    const auto moment = [&] { Moment m{at, solid, held, {}}; if (together) m.together = job.operations[*together].side; return m; };
    // Without a transfer in the program, and without a stock of its own on the second spindle, the part is moved by hand.
    const bool transfers = std::ranges::any_of(job.operations, [](const Operation& o) { return o.process == Process::Transfer && !o.off; });
    const auto done = [&](OperationResult r) {
        if (r.kept) course.skip(); else course.done();
        for (const std::size_t s : {0u, 1u}) { r.stocks[s] = at[s].stock; r.threads[s] = at[s].threads; r.lengths[s] = at[s].length; r.solids[s] = solid[s]; }
        r.start = start;
        out.push_back(std::move(r));
    };
    bool first = true;
    for (const Operation& op : job.operations) {
        course.next(out.size());
        OperationResult r;
        const std::size_t side = op.side == Side::Sub ? 1 : 0, other = 1 - side;
        if (op.off) { // it has a place in the results, and the next one gets the stock as it was
            for (const std::size_t s : {side, other}) if (!held[s]) grab(s);
            r.held = {*held[0], *held[1]};
            r.before = at[side].base;
            r.before.stock = r.stockAfter = at[side].stock;
            r.threadsBefore = r.threadsAfter = at[side].threads;
            r.solidBefore = r.solidAfter = solid[side];
            done(std::move(r));
            continue;
        }
        const bool works = op.process != Process::Code, single = job.machine.spindles < 2;
        if (works && at[side].stock.empty() && !at[other].stock.empty()) {
            if (transfers) r.problems.emplace_back(kNotHere);
            move(other);
            old[side] = old[side] || old[other];
        }
        Place& here = at[side];
        Workpiece w = here.base;
        w.stock = here.stock;
        if (!op.shape.empty()) { w.part = op.shape; w.arcs = op.shapeArcs; }
        const Tool* tool = findTool(job, op);
        r.before = w;
        if (tool && usesTool(op.process)) {
            if (std::ranges::any_of(called, [&](const Tool* t) { return mixedUp(*t, *tool); })) r.problems.emplace_back(kMixedUp);
            if (std::ranges::find(called, tool) == called.end()) called.push_back(tool);
        }
        r.stockAfter = w.stock;
        r.threadsBefore = r.threadsAfter = here.threads;
        r.solidBefore = r.solidAfter = solid[side];
        for (const std::size_t s : {side, other}) if (!held[s]) grab(s);
        r.held = {*held[0], *held[1]};
        if (std::exchange(first, false) && !single) { // the ends that point at each other
            const auto reach = [&](std::size_t s) { const auto b = bounds(at[s].stock); return std::max(b ? b->zMax : -1e9, held[s]->front); };
            if (reach(0) + reach(1) > secondOrigin(job)) r.problems.emplace_back(kNoRoom);
        }
        // Only the spindle it works on counts, unless the part is on its way from one to the other.
        const auto from = std::make_shared<const Moment>(moment());
        const bool both = together || op.process == Process::Transfer;
        const bool tainted = old[side] || (both && old[other]);
        if (const auto was = known[out.size()]) {
            const OperationResult& e = earlier->results[*was];
            const bool holds = !tainted && e.setup && sameSetup(*e.setup, job, op) && e.from->same(*from, side) && (!both || e.from->same(*from, other));
            if (holds || !all) {
                OperationResult k = e;
                k.kept = true;
                k.outdated = !holds;
                if (holds) k.held = r.held;
                std::erase_if(k.problems, [](const Problem& p) { return p == kNotHere || p == kMixedUp || p == kNoRoom; });
                k.problems.insert(k.problems.begin(), r.problems.begin(), r.problems.end());
                std::erase(k.path.notes, kNoStop);
                if (k.error == kBothHold) k.error.clear();
                // What follows sees the workpiece as it was after this one, and then what is made of it is outdated too.
                for (const std::size_t s : {side, other}) if (s == side || both || e.to->together) {
                    at[s] = e.to->at[s]; solid[s] = e.to->solid[s]; held[s] = e.to->held[s];
                    chuck[s] = held[s] ? held[s]->swept() : Region{};
                    old[s] = k.outdated;
                }
                if (op.process == Process::Transfer) { if (e.to->together) together = out.size(); } else if (!e.to->together) together.reset();
                done(std::move(k));
                continue;
            }
        }
        if (!canRun(job.machine, op.process)) {
            r.error = mills(op.process) ? "This machine cannot mill." : "This machine cannot turn.";
        } else if (usesTool(op.process) && !mills(op.process) && op.toolId >= 0 && op.toolId < static_cast<int>(job.tools.size()) && job.tools[static_cast<std::size_t>(op.toolId)].milling()) {
            r.error = "A milling tool cannot be used for turning.";
        } else if (single && (op.side == Side::Sub || op.process == Process::Transfer)) {
            r.error = "The machine has only one spindle (MDD).";
        } else if (together && works && (op.process != Process::CutOff || op.side != job.operations[*together].side)) {
            r.error = "Both chucks hold the part here. Only a cut-off on the spindle that gives the part can come before anything else.";
            r.together = true;
        } else if (op.process == Process::Code) {
            r.together = together.has_value();
            // Free text; nothing to calculate.
        } else if (op.process == Process::Transfer) {
            if (!op.transferW) r.error = "Give the W position for the transfer.";
            else if (*op.transferW >= 0 || -*op.transferW > job.machine.spindleDistance) r.error = "The W position for the transfer must be negative, and not longer than the distance between the spindles (MDD).";
            else if (op.pressDistance <= 0 || op.pressFeed <= 0) r.error = "The pressing distance and feed must be positive.";
            if (!at[other].stock.empty()) r.error = "There is already a part in the spindle that receives. Turn off its own stock in the document.";
            if (chucksMeet(*held[side], holdIn(job, static_cast<int>(other), seenFromOther(here.stock, here.length)), here.length)) r.problems.emplace_back("There is no room for both chucks on the workpiece.");
            if (op.keepHold && r.error.empty()) {
                at[other].length = here.length;
                held[other] = holdIn(job, static_cast<int>(other), seenFromOther(here.stock, here.length));
                chuck[other] = held[other]->swept();
                together = out.size();
            } else move(side);
        } else if (!tool) {
            r.error = "Choose a tool.";
        } else if (mills(op.process)) {
            // The outline in the lathe plane does not change, so it stays outside what is left.
            const auto box = bounds(here.stock);
            const auto& block = job.blocks[side];
            if (!r.solidBefore) r.solidBefore = std::make_shared<const Solid>(stockSolid(job, [&](int rays) { return Solid::revolved(here.stock, rays); }));
            Reach reach{box ? box->zMax : 0, box ? box->xMax : 0, box ? box->zMin : 0, block, r.solidBefore.get()};
            if (block && !job.machine.turns()) { reach.front = block->z1; reach.radius = std::max({std::hypot(block->x0, block->y0), std::hypot(block->x1, block->y0), std::hypot(block->x0, block->y1), std::hypot(block->x1, block->y1)}); }
            const auto model = std::ranges::find_if(job.models, [&](const ModelAt& m) { return m.id == op.model && m.side == op.side; });
            if (model != job.models.end()) reach.model = model->mesh.get();
            if (auto path = makeMillPath(op, *tool, reach, job.machine)) {
                r.path = std::move(*path);
                std::ranges::copy(doubts(op, *tool), std::back_inserter(r.path.notes));
                for (const std::string& text : r.path.warnings) r.problems.emplace_back(text);
                if (job.machine.millRpm > 0 && op.rpm > job.machine.millRpm + 0.5) r.problems.emplace_back("The spindle speed is higher than the milling spindle can turn (MDD).");
                course.tries();
                MillRun run = mill(op, *tool, r.path, r.solidBefore, 0, 1e12, job.machine.rapid);
                r.solidAfter = solid[side] = run.stock;
                r.problems.insert(r.problems.end(), run.problems.begin(), run.problems.end());
                r.cuttingTime = run.cuttingTime;
                r.rapidTime = run.rapidTime;
                r.stickOut = stickOut(op, *tool, r.path, *r.solidBefore);
                if (r.stickOut > 0) tellReach(r.problems, "The tool holder hits the workpiece.", tool->edgeLength, r.stickOut);
                // A thread is not in a model as it is cut, and then the hole or the boss has another diameter.
                if (const auto& drawn = job.finished[side]; drawn && !op.mayCutPart && op.process != Process::MillThread && !(tool->milling() && tool->mill.form == MillForm::Tap)) if (const ModelMesh* mesh = drawn->mesh()) {
                    if (!finished[side] || !finished[side]->sameRays(*r.solidBefore)) finished[side] = r.solidBefore->through(*mesh);
                    tellCut(r, op, *tool, cutInto(op, *tool, r.path, *r.solidBefore, *r.solidAfter, *finished[side], *drawn));
                }
                const ChuckHit hit = millChuckHit(op, *tool, r.path, chuck[side]);
                if (hit.insert) r.problems.emplace_back("The tool hits the chuck or the jaws.", hit.insertAt);
                if (hit.holder) r.problems.emplace_back("The tool holder hits the chuck or the jaws.", hit.holderAt);
            } else r.error = path.error();
        } else if (auto path = makeToolpath(op, *tool, w, chuck[side])) {
            r.path = std::move(*path);
            std::ranges::copy(doubts(op, *tool), std::back_inserter(r.path.notes));
            for (const std::string& text : r.path.warnings) r.problems.emplace_back(text);
            course.tries();
            // Without an offset the nose is meant to cut into the shape.
            const double beside = op.past(tool->noseRadius);
            const bool on = op.onLine || beside > 0;
            const Region drawn = w.part;
            if (!r.path.broken.empty() && !w.part.empty()) w.part = r.before.part = subtract(w.part, r.path.broken); // the edge that is broken is meant to go
            const auto run = [&](const Toolpath& p) { return simulate(op, *tool, p, !on ? w.part : op.onLine && op.process == Process::Contour ? Region{} : inflate(w.part, -beside), w.stock, r.threadsBefore, 0, 1e12, job.machine.rapid); };
            // At a tool change Z is in place before X on the way in, and X goes home first on the way out.
            struct Ends { bool in, out; Toolpath way; };
            const auto home = [&](const Toolpath& p, const Region& after) {
                const Polyline in = homeward(p.moves.front().to, w.stock, chuck[side]), away = homeward(p.moves.back().to, w.stock, chuck[side]);
                Ends h{wayHits(*tool, in, w.stock), wayHits(*tool, away, after), {}};
                h.way.moves.push_back({MoveKind::Rapid, in.back(), {}, false, 0});
                h.way.moves.insert(h.way.moves.end(), p.moves.begin(), p.moves.end());
                h.way.moves.push_back({MoveKind::Rapid, away.back(), {}, false, 0});
                return h;
            };
            Simulation s = run(r.path);
            // Stock that the tool went around can be in the way of the holder later. Then it is better to cut it away on the way in.
            if (r.path.around && !s.problems.empty())
                if (auto plain = makeToolpath(op, *tool, {drawn, w.arcs, w.stock}, chuck[side], false); plain && plain->warnings == r.path.warnings && plain->broken.size() == r.path.broken.size()) {
                    Simulation t = run(*plain);
                    const Ends h = home(*plain, t.stock);
                    const ChuckHit hit = chuckHit(*tool, h.way, chuck[side]);
                    if (t.problems.empty() && !h.in && !h.out && !hit.insert && !hit.holder) {
                        r.path = std::move(*plain);
                        std::ranges::copy(doubts(op, *tool), std::back_inserter(r.path.notes));
                        s = std::move(t);
                    }
                }
            // What roughing did not reach, as behind a shoulder, would come off in one cut at the feed of a finishing cut.
            if (op.process == Process::Contour && !tool->groove()) {
                const Region taken = subtract(w.stock, s.stock);
                const double each = std::max(1, op.cuts), heavy = tool->edgeLength > 0 ? tool->edgeLength * 2 / 3 : 1e9;
                const auto thicker = [&](double than) { return area(inflate(taken, -than / 2)) > 0.2; };
                if (thicker(each * kFinishCut)) {
                    if (thicker(each * heavy)) r.problems.emplace_back("The cut is deeper than two thirds of the cutting edge in some places. Rough it first.");
                    else r.path.notes.emplace_back("Much more than a finishing cut comes off in one cut in some places, as where roughing did not reach behind a shoulder. Rough it first, or lower the feed.");
                }
            }
            r.threadsAfter = s.threads;
            r.problems.insert(r.problems.end(), s.problems.begin(), s.problems.end());
            // A hole may be drilled before the inside is drawn, so this is only for a part that comes from a model.
            if (job.finished[side] && op.process == Process::Drill && !op.mayCutPart) tellCut(r, op, *tool, drilledInto(op, *tool, r.path, w.stock, s.stock, w.part));
            if (job.chucking[side].on && !job.machine.chuck(job.chucking[side].chuck)) r.problems.emplace_back("The chuck is not in the machine definition (MDD).");
            const Ends ends = home(r.path, s.stock);
            if (ends.in || ends.out) r.problems.emplace_back("The rapid move between the cut and the tool change goes through the stock.", ends.in ? 0.0 : static_cast<double>(r.path.moves.size()));
            ChuckHit hit = chuckHit(*tool, ends.way, chuck[side]);
            r.together = together.has_value();
            if (r.together) { // the other chuck is on the part too
                const ChuckHit there = chuckHit(*tool, ends.way, seenFromOther(chuck[other], here.length));
                if (!hit.insert) { hit.insert = there.insert; hit.insertAt = there.insertAt; }
                if (!hit.holder) { hit.holder = there.holder; hit.holderAt = there.holderAt; }
            }
            const auto inPath = [&](double n) { return std::clamp(n - 1, 0.0, static_cast<double>(r.path.moves.size())); }; // the way starts with the one in
            if (hit.insert) r.problems.emplace_back("The tool hits the chuck or the jaws.", inPath(hit.insertAt));
            if (hit.holder) r.problems.emplace_back("The tool holder hits the chuck or the jaws.", inPath(hit.holderAt));
            // With both chucks closed the spindles turn together, so the lowest of them counts.
            RpmLimit limit = rpmLimit(job.machine, job.chucking, static_cast<int>(side));
            if (r.together) if (const RpmLimit there = rpmLimit(job.machine, job.chucking, static_cast<int>(other)); there.by != RpmLimit::By::Nothing && (limit.by == RpmLimit::By::Nothing || there.rpm < limit.rpm)) limit = there;
            if (limit.over(op.css ? op.maxRpm : op.rpm)) r.problems.emplace_back(limit.by == RpmLimit::By::Spindle ? "The spindle speed is higher than the spindle can turn (MDD)." : limit.by == RpmLimit::By::Chuck ? "The spindle speed is higher than the chuck is made for (MDD)." : "The spindle speed is higher than the largest one for this clamping.");
            if (const double needs = tool->smallestHole(); needs > 0)
                if (const auto hole = holeFor(*tool, r.path, w.stock); hole && *hole < needs - 0.01) r.problems.emplace_back("The hole is smaller than the smallest one this bar can work in.");
            r.cuttingTime = s.cuttingTime;
            r.rapidTime = s.rapidTime;
            if (op.process == Process::Drill) {
                r.stickOut = stickOut(*tool, r.path, w.stock);
                if (r.stickOut > 0) tellReach(r.problems, "The tool holder hits the workpiece.", tool->edgeLength, r.stickOut);
            }
            // A cut that goes past its shape may meet another part of the finished part. Only what lies at the extension counts:
            // the finished part can be older than the shape, and then differs from it at a corner somewhere else.
            if (const Region whole = subtract(here.base.part, r.path.broken); !on && (op.beyondA > 0 || op.beyondB > 0) && !whole.empty()) {
                Region extension;
                for (const auto& [mark, past] : {std::pair{op.markerA, op.beyondA}, std::pair{op.markerB, op.beyondB}})
                    if (past > 0) extension = unite(extension, rectangle({mark.z - past, mark.z + past, mark.x - past, mark.x + past}));
                if (area(inflate(intersect(intersect(subtract(w.stock, s.stock), extension), whole), -0.2)) > 0.01) r.problems.emplace_back("Past the end of the shape the tool cuts into the finished part.");
            }
            r.stockAfter = std::move(s.stock);
            if (r.together) { // the piece in front of the cut stays in the other chuck
                Place& there = at[1 - side];
                const double cut = *op.limits.zEnd - tool->width / 2;
                Region mine, theirs;
                bool whole = false;
                for (const Polyline& p : r.stockAfter) {
                    const auto [low, high] = std::ranges::minmax(p, {}, &Point::z);
                    whole = whole || (low.z < cut && high.z > cut);
                    (high.z > cut ? theirs : mine).push_back(p);
                }
                if (!whole && !theirs.empty() && r.solidBefore) {
                    Solid behind = *r.solidBefore;
                    behind.removeRevolved(subtract(w.stock, r.stockAfter), 2);
                    Solid front = behind;
                    front.removeRevolved(rectangle({-1e5, cut, 0, 1e5}), 2);
                    behind.removeRevolved(rectangle({cut, 1e5, 0, 1e5}), 2);
                    solid[1 - side] = std::make_shared<const Solid>(front.flipped(here.length));
                    r.solidAfter = solid[side] = std::make_shared<const Solid>(std::move(behind));
                }
                if (whole || theirs.empty()) r.error = "The cut-off does not go all the way through, and both chucks hold the part. Give a smaller end diameter.";
                else {
                    Threads own, over;
                    for (const ThreadCut& c : r.threadsAfter.cuts) (c.high.z > cut ? over : own).cuts.push_back(c);
                    const Region core = std::move(r.threadsAfter.solid);
                    for (Threads* t : {&own, &over}) if (!t->cuts.empty()) for (const Polyline& p : core) if ((bounds({p})->zMax > cut) == (t == &over)) t->solid.push_back(p);
                    there.stock = seenFromOther(theirs, here.length);
                    there.threads = over.flipped(here.length);
                    there.length = here.length;
                    if (there.base.part.empty()) { const Workpiece b = here.base.flipped(here.length); there.base.part = b.part; there.base.arcs = b.arcs; }
                    r.stockAfter = std::move(mine);
                    r.threadsAfter = std::move(own);
                    held = {};
                }
                together.reset();
            }
        } else {
            r.error = path.error();
        }
        // Turning takes the same rings off a workpiece that is not round any more.
        if (solid[side] && r.solidAfter == r.solidBefore && usesTool(op.process) && !mills(op.process) && r.error.empty()) {
            Solid s = *solid[side];
            s.removeRevolved(subtract(w.stock, r.stockAfter), 2);
            r.solidAfter = solid[side] = std::make_shared<const Solid>(std::move(s));
        }
        if (op.process != Process::Transfer) { here.stock = r.stockAfter; here.threads = r.threadsAfter; }
        if (both) old[0] = old[1] = tainted;
        r.from = from;
        r.to = std::make_shared<const Moment>(moment());
        r.setup = setup;
        r.outdated = tainted;
        done(std::move(r));
    }
    if (together) out[*together].error = kBothHold;
    // The stop to measure can be taken away, or go with an operation that is deleted or deactivated.
    std::vector<std::size_t> active;
    for (std::size_t i = 0; i < job.operations.size(); ++i) if (!job.operations[i].off) active.push_back(i);
    for (std::size_t k = 0; k + 1 < active.size(); ++k) {
        const Operation &a = job.operations[active[k]], &b = job.operations[active[k + 1]];
        if (a.part == 1 && b.part == 2 && a.stop == 0) out[active[k]].path.notes.emplace_back(kNoStop);
    }
}

std::vector<OperationResult> calculate(const Job& job, Progress* progress) {
    std::vector<OperationResult> out;
    calculateFrom(job, progress, nullptr, std::vector<std::optional<std::size_t>>(job.operations.size()), true, out);
    return out;
}
std::vector<OperationResult> calculate(const Job& job, Progress* progress, const Earlier& earlier, bool all) {
    std::vector<OperationResult> out;
    const auto known = sameAsBefore(job, &earlier);
    try { calculateFrom(job, progress, &earlier, known, all, out); }
    catch (const Progress::Stopped&) {
        while (out.size() < job.operations.size()) out.push_back(known[out.size()] ? earlier.results[*known[out.size()]] : OperationResult{});
    }
    return out;
}

} // namespace nc
