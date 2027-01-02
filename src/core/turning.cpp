#include "core/turning.hpp"
#include "core/simulate.hpp"
#include "core/groove_dynamic.hpp"
#include "core/milling.hpp"
#include "core/offset.hpp"
#include "core/route.hpp"
#include <algorithm>
#include <array>
#include <limits>

namespace nc {
namespace {

constexpr double kFar = 10000.0;

// Every strategy is written once, for a tool that feeds towards -z and digs
// towards -x. A frame maps that to outside, inside and face turning.
struct Frame {
    Approach approach;
    [[nodiscard]] Point map(Point p) const { // is its own inverse
        switch (approach) {
        case Approach::Inside: return {p.z, -p.x};
        case Approach::Face: return {p.x, p.z};
        case Approach::Outside: break;
        }
        return p;
    }
    [[nodiscard]] bool mirrors() const { return approach != Approach::Outside; }
    [[nodiscard]] Region map(const Region& r) const {
        Region out = r;
        for (auto& path : out) {
            for (Point& p : path) p = map(p);
            if (mirrors()) std::ranges::reverse(path);
        }
        return out;
    }
    [[nodiscard]] Polyline map(Polyline p) const {
        for (Point& q : p) q = map(q);
        return p;
    }
};

double cross(Point a, Point b) { return a.z * b.x - a.x * b.z; }
double dot(Point a, Point b) { return a.z * b.z + a.x * b.x; }
Point unit(Point p) { const double l = length(p); return l > 0 ? p * (1 / l) : Point{1, 0}; }
double toLine(Point p, Point a, Point b) { return distance(p, lerp(a, b, std::clamp(dot(p - a, b - a) / std::max(1e-12, dot(b - a, b - a)), 0.0, 1.0))); }

struct Window { double uEnd{-kFar}, uStart{kFar}, vMin{-kFar}, vMax{kFar}; };

Polyline negated(Polyline p) {
    for (Point& q : p) q = q * -1.0;
    return p;
}


// Keep the longest run of the polyline inside the window, or the one with the most between two places along it.
Polyline clip(const Polyline& line, const Window& w, double from = 0, double to = 0) {
    Polyline best, run;
    double bestLen = -1, runLen = 0;
    const auto flush = [&] {
        if (run.size() > 1 && runLen > bestLen) { best = run; bestLen = runLen; }
        run.clear();
        runLen = 0;
    };
    for (std::size_t i = 0; i + 1 < line.size(); ++i) {
        const Point a = line[i];
        const Point b = line[i + 1];
        double t0 = 0, t1 = 1;
        const auto cut = [&](double pa, double pb) { // keep where p >= 0
            if (pa < 0 && pb < 0) { t0 = 1; t1 = 0; }
            else if (pa < 0) t0 = std::max(t0, pa / (pa - pb));
            else if (pb < 0) t1 = std::min(t1, pa / (pa - pb));
        };
        cut(w.uStart - a.z, w.uStart - b.z);
        cut(a.z - w.uEnd, b.z - w.uEnd);
        cut(a.x - w.vMin, b.x - w.vMin);
        cut(w.vMax - a.x, w.vMax - b.x);
        if (t0 > t1) { flush(); continue; }
        if (t0 > 0) flush();
        const Point p = lerp(a, b, t0);
        const Point q = lerp(a, b, t1);
        if (run.empty()) run.push_back(p);
        if (distance(run.back(), q) > 1e-7) {
            const double within = std::min(std::max(p.z, q.z), to) - std::max(std::min(p.z, q.z), from);
            runLen += distance(run.back(), q) + 1e3 * std::max(0.0, within);
            run.push_back(q);
        }
        if (t1 < 1) flush();
    }
    flush();
    return best;
}

class Planner {
public:
    Planner(const Operation& op, const Tool& tool, const Workpiece& work, const Region& chuck, bool around) : op_(op), tool_(tool), chuck_(chuck), around_(around), frame_{op.approach} {
        const bool follows = op.onLine && op.process == Process::Contour; // the shape itself, with nothing to keep clear of
        Region part = follows ? Region{} : work.part;
        Region stock = work.stock;
        if (op.approach == Approach::Face) { // a face continues across the centre line
            const auto mirrored = [](Region r) {
                for (auto& path : r) { for (Point& p : path) p.x = -p.x; std::ranges::reverse(path); }
                return r;
            };
            part = unite(part, mirrored(part));
            stock = unite(stock, mirrored(stock));
        }
        part_ = frame_.map(part);
        // On the shape or behind it the tool keeps clear of a part that is that much smaller.
        if (!follows) past_ = op.past(tool.noseRadius);
        if (past_ > 0 && !part_.empty()) part_ = inflate(part_, -past_);
        stock_ = frame_.map(stock);
        for (Segment s : work.arcs) {
            s.a = frame_.map(s.a); s.b = frame_.map(s.b); s.center = frame_.map(*s.center);
            arcs_.push_back(s);
        }
        if (tool.groove() && op.process != Process::Contour && op.endByMarker && !part_.empty()) wallAtMarker();
        const Point tipWorld = tool.tipOffset();
        tip_ = frame_.map(tipWorld);
        r_ = tool.noseRadius;
        towards_ = op.reverse;
        const Limits& l = op.limits;
        switch (op.approach) {
        case Approach::Outside: window_ = {l.zEnd.value_or(-kFar), l.zStart.value_or(kFar), l.xMin.value_or(-kFar), l.xMax.value_or(kFar)}; break;
        case Approach::Inside: window_ = {l.zEnd.value_or(-kFar), l.zStart.value_or(kFar), -l.xMax.value_or(kFar), -l.xMin.value_or(-kFar)}; break;
        case Approach::Face: window_ = {l.xMin.value_or(0.0), l.xMax.value_or(kFar), l.zEnd.value_or(-kFar), l.zStart.value_or(kFar)}; break;
        }
    }

    std::expected<Toolpath, Error> run() {
        if (stock_.empty() || !bounds(stock_)) return std::unexpected("There is no stock left to machine.");
        if (op_.corners != Corners::Sharp && !tool_.groove() && (op_.process == Process::Contour || (op_.process == Process::Rough && op_.finishPass))) {
            if (part_.empty() || past_ > 0) path_.notes.emplace_back("The corners stay sharp, because they are only broken when the tool goes beside the shape.");
            else { breakCorners(); breaks_ = true; }
        }
        if (!part_.empty()) {
            // Material hides everything below it for a tool that comes from above.
            const Box pb = *bounds(part_);
            Region down = sweep(part_, {{0, 0}, {0, -kFar}});
            down_ = intersect(down, rectangle({-kFar, kFar, pb.xMin - 50.0, kFar}));
            floor_ = pb.xMin - 40.0;
        }
        const Window typed = window_;
        bool missing = false;
        for (std::size_t k = 0; k < stages_.size(); ++k) {
            more_ = stages_[k];
            window_ = typed;
            standOff_ = 0;
            if (!part_.empty()) forbidden_ = blocked(tool_, extra());
            limitTip();
            const std::size_t before = path_.moves.size();
            const Quick waiting = quick_;
            const Point was = at_;
            if (const auto done = cut(path_.moves.empty()); !done) {
                // With so much left on both sides there may be no room for the insert. The finished size is another matter.
                if (k + 1 == stages_.size() || std::any_of(path_.moves.begin() + static_cast<std::ptrdiff_t>(before), path_.moves.end(), [](const Move& m) { return m.kind != MoveKind::Rapid; })) return std::unexpected(done.error());
                missing = true;
                path_.moves.resize(before);
                quick_ = waiting;
                at_ = was;
                cutting_ = before > 0 || !waiting.to.empty();
                if (counted_ > before) { counted_ = before; last_ = waiting.to.empty() ? at_ : waiting.from; }
            } else from_ = before;
        }
        quickly(true);
        if (missing) path_.notes.emplace_back("There is no room for all the cuts, so there are fewer of them.");
        if (op_.part == 1) measure();
        if (breaks_) cornersTaken();
        for (auto* texts : {&path_.warnings, &path_.notes}) {
            std::vector<std::string> once;
            for (std::string& t : *texts) if (std::ranges::find(once, t) == once.end()) once.push_back(std::move(t));
            *texts = std::move(once);
        }
        touched();
        return std::move(path_);
    }
    // The sharp corners of the part get a chamfer or a radius, where the insert comes to them from the front and there is room.
    // Those with a slope of 45 or 60 degrees on one side are already broken, and an arc needs more than a line of its own.
    void breakCorners() {
        const double size = op_.cornerSize;
        bool small = false, early = false, hidden = false;
        part_ = unite(part_, {});
        const std::vector<Segment> drawn = arcs_;
        const auto round = [&](Point a, Point b) {
            return std::ranges::any_of(drawn, [&](const Segment& s) { return std::ranges::all_of(std::array{a, lerp(a, b, 0.5), b}, [&](Point q) { return std::abs(distance(q, *s.center) - s.radius()) < 3e-3; }); });
        };
        const Point start = frame_.map(op_.markerA), end = frame_.map(op_.markerB);
        const Region whole = part_;
        // Facing without an end Z stops at the front, and does not go down beside it.
        const double lowest = op_.approach == Approach::Face && !op_.limits.zEnd ? bounds(part_)->xMax : window_.vMin;
        for (Polyline& p : part_) {
            // A point in the middle of a line is no corner, and the line is as long as it looks.
            const auto straight = [](Point a, Point b, Point c) { return std::abs(cross(b - a, c - b)) < 1e-7 * std::max(1.0, distance(a, b) * distance(b, c)) && dot(b - a, c - b) > 0; };
            for (std::size_t i = 0; p.size() > 3 && i < p.size();) {
                if (straight(p[(i + p.size() - 1) % p.size()], p[i], p[(i + 1) % p.size()])) p.erase(p.begin() + static_cast<std::ptrdiff_t>(i)); else ++i;
            }
            const std::size_t n = p.size();
            if (n < 3) continue;
            std::vector<double> back(n, 0.0); // how far from the corner it begins, on both lines
            for (std::size_t i = 0; i < n; ++i) {
                const Point a = p[(i + n - 1) % n], b = p[i], c = p[(i + 1) % n], in = unit(b - a), out = unit(c - b);
                const double turn = std::atan2(cross(in, out), dot(in, out)); // the material is on the left side
                if (turn < radians(70)) continue;
                // Lines that face the front or the outside. The insert does not get to the others.
                if (in.x < -1e-3 || out.x < -1e-3 || -in.z < -1e-3 || -out.z < -1e-3) continue;
                if (round(a, b) || round(b, c)) continue;
                // Where the shape was made longer for a marker past its end there is no corner.
                if (op_.beyondA > 0 && std::abs(distance(b, start) - op_.beyondA) < 1e-3 && toLine(start, b, c) < 1e-3) continue;
                if (op_.beyondB > 0 && std::abs(distance(b, end) - op_.beyondB) < 1e-3 && toLine(end, a, b) < 1e-3) continue;
                const double need = op_.corners == Corners::Round ? size * std::tan(turn / 2) : size;
                // All of it has to be inside the limits, and the nose too when it cuts there.
                const Point from = b - in * need, to = b + out * need, nose = unit(Point{to.x - from.x, from.z - to.z}) * r_;
                if (std::min(from.z, to.z) < window_.uEnd - 1e-3 || from.x + nose.x < lowest - 1e-3 || to.x + nose.x > window_.vMax + 1e-3) continue;
                if (from.z + nose.z > window_.uStart + 1e-3) { early = early || (b.z < window_.uStart + 1e-3 && distance(b, start) > 1e-3); continue; }
                // The finish cut of roughing goes straight over what lies behind something higher.
                if (op_.process == Process::Rough && std::ranges::any_of(whole, [&](const Polyline& q) { return std::ranges::any_of(q, [&](Point v) { return v.z > b.z + 1e-3 && v.x > from.x + 1e-3; }); })) { hidden = true; continue; }
                back[i] = need;
            }
            const auto length = [&](std::size_t i) { return distance(p[i], p[(i + 1) % n]); };
            for (std::size_t i = 0; i < n; ++i) { // no room for it, or for two of them on one line
                const std::size_t next = (i + 1) % n;
                if (back[i] + back[next] <= length(i) + 1e-6) continue;
                small = true;
                back[i] = back[next] = 0;
            }
            Polyline shape;
            for (std::size_t i = 0; i < n; ++i) {
                if (back[i] <= 0) { shape.push_back(p[i]); continue; }
                const Point b = p[i], in = unit(b - p[(i + n - 1) % n]), out = unit(p[(i + 1) % n] - b), from = b - in * back[i], to = b + out * back[i];
                Polyline edge{from, to};
                if (op_.corners == Corners::Round) {
                    const Segment arc{from, to, from + Point{-in.x, in.z} * size, true};
                    edge.clear();
                    appendPoints(arc, kTolerance, edge);
                    if (edge.empty() || distance(edge.front(), from) > 1e-9) edge.insert(edge.begin(), from);
                    arcs_.push_back(arc);
                }
                shape.insert(shape.end(), edge.begin(), edge.end());
                Polyline piece{b};
                piece.insert(piece.end(), edge.rbegin(), edge.rend());
                taken_.push_back({piece, lerp(from, to, 0.5)});
                if (op_.corners == Corners::Round) taken_.back().middle = *arcs_.back().center + unit(b - *arcs_.back().center) * size;
            }
            p = std::move(shape);
        }
        if (small) path_.notes.emplace_back("A corner has no room for the chamfer or the radius, so it stays sharp.");
        if (early) path_.notes.emplace_back("A corner is too close to where the cut starts, so it stays sharp. The nose needs room in front of it.");
        if (hidden) path_.notes.emplace_back("Corners behind a higher part of the shape stay sharp in roughing. A contour can break them.");
    }
    // Only the corners that the cuts came to are a part of what the operation makes.
    void cornersTaken() {
        const double stock = extra() + std::max(axisStock().first, axisStock().second), reach = r_ + stock + 0.02;
        settle();
        Point from = frame_.map(path_.moves.front().to) - tip_;
        std::vector<char> done(taken_.size(), 0);
        for (const Move& m : path_.moves) {
            const Point to = frame_.map(m.to) - tip_;
            if (m.kind != MoveKind::Rapid) {
                Polyline line{from};
                appendPoints(Segment{from, to, m.center ? std::optional(frame_.map(*m.center) - tip_) : std::nullopt, frame_.mirrors() ? !m.ccw : m.ccw}, 0.005, line);
                for (std::size_t k = 0; k < taken_.size(); ++k) if (!done[k])
                    for (std::size_t i = 1; i < line.size() && !done[k]; ++i) done[k] = toLine(taken_[k].middle, line[i - 1], line[i]) < reach;
            }
            from = to;
        }
        bool partly = false;
        for (std::size_t k = 0; k < taken_.size(); ++k) {
            const Region piece{normalized({taken_[k].piece})};
            const double left = area(intersect(piece, left_));
            if (!done[k] && area(intersect(piece, stock_)) - left < 1e-3) continue;
            partly = partly || (op_.part != 1 && stock < 1e-6 && left > 0.1 * area(piece));
            for (Polyline& q : frame_.map(piece)) path_.broken.push_back(std::move(q));
        }
        if (partly) path_.notes.emplace_back("The insert does not come to all of a corner, so the chamfer or the radius there is not whole.");
        if (path_.broken.empty() && std::ranges::none_of(path_.notes, [](const std::string& n) { return n.contains("stay sharp") || n.contains("stays sharp"); })) path_.notes.emplace_back("There is no sharp corner that this operation comes to, so nothing is broken.");
    }
    // From the outermost cut to the finished size. The stop to measure divides them between two operations.
    void inStages(const Operation& o) {
        const int cuts = std::max(o.part ? 2 : 1, o.cuts);
        stages_.clear();
        if (o.part != 2) for (int k = cuts - 1; k > 0; --k) stages_.push_back(k * o.cutStep);
        if (o.part != 1) stages_.resize(stages_.size() + 1 + static_cast<std::size_t>(std::max(0, o.springCuts)), 0.0);
    }

    [[nodiscard]] bool twoWalls() const { return twoWalls_; } // a groove with a wall on both sides was finished

private:
    // At the bottom of a blind hole the part itself stands at the centre, with a little on it that the drill left. The hole is what
    // is open in front of that.
    [[nodiscard]] std::optional<double> wallOfBlindHole(double end) const {
        constexpr double kLeft = 3.0; // what the insert can take at the centre
        const Region middle = rectangle({end, kFar, -tool_.noseRadius, kFar});
        const auto solid = bounds(intersect(stock_, middle)), bottom = part_.empty() ? std::nullopt : bounds(intersect(part_, middle));
        if (!solid || !bottom || solid->zMax > bottom->zMax + kLeft) return std::nullopt;
        const auto hole = holeInFront(stock_, solid->zMax + 0.01);
        return hole && *hole >= tool_.noseRadius ? std::optional(-*hole) : std::nullopt;
    }
    std::expected<void, Error> cut(bool first) {
        // Also what the insert reaches in front of its nose at the end of the cut: a shoulder there is higher than the rest.
        double ahead = r_, below = r_;
        for (const Point p : frame_.map(tool_.shape())) { ahead = std::max(ahead, -p.z); below = std::max(below, -p.x); }
        const Region window = rectangle({window_.uEnd - ahead, kFar, -kFar, kFar});
        auto sb = bounds(intersect(stock_, window));
        if (!sb) return std::unexpected("The stock is outside the machining limits.");
        if (op_.approach == Approach::Inside && sb->xMax > -tool_.noseRadius) {
            const auto wall = wallOfBlindHole(window_.uEnd - ahead);
            if (!wall) return std::unexpected("Inside turning needs a hole. Drill the stock first.");
            sb->xMax = *wall;
        }
        safe_ = {sb->zMax + op_.clearance + ahead, sb->xMax + op_.clearance + below};
        // A tool change puts Z in place before X on the way in, and takes X home first on the way out. A tool that works
        // inside a hole therefore begins and ends in front of the workpiece, also when the cut starts further in.
        const double front = op_.approach == Approach::Inside ? safe_.z : -kFar;
        front_ = op_.approach == Approach::Face ? world(safe_).z : world({bounds(stock_)->zMax + op_.clearance + ahead, 0}).z;
        if (op_.limits.zStart && op_.approach != Approach::Face && tool_.groove()) safe_.z = std::min(safe_.z, *op_.limits.zStart);
        if (first && front > safe_.z + 1e-6) rapid({front, safe_.x});
        const std::size_t none = path_.moves.size();

        std::expected<void, Error> done;
        switch (op_.process) {
        case Process::Rough: done = tool_.groove() ? groove() : rough(); break;
        case Process::Contour: done = op_.onLine ? along() : contour(); break;
        case Process::Groove: done = groove(); break;
        default: done = std::unexpected("This process does not use a contour."); break;
        }
        if (!done) return std::unexpected(done.error());
        if (path_.moves.size() <= none) return std::unexpected("Nothing to cut with these settings.");
        if (front > at_.z + 1e-6) rapid({front, at_.x});
        return {};
    }
    // The diameters that the last of the cuts here has made, for the one who measures them. Where the stock was smaller than
    // that, nothing is cut, and the size there says nothing about the tool.
    void measure() {
        path_.lastCut = op_.cutStep;
        if (forbidden_.empty()) return;
        bool air = false, face = false;
        Point from = frame_.map(path_.moves[from_].to) - tip_;
        for (std::size_t i = from_ + 1; i < path_.moves.size(); ++i) {
            const Move& m = path_.moves[i];
            const Point to = frame_.map(m.to) - tip_, middle = lerp(from, to, 0.5);
            const double low = std::min(from.z, to.z), high = std::max(from.z, to.z) + (tool_.groove() ? span() : 0); // the whole edge of a grooving insert
            if (m.kind == MoveKind::Feed && std::abs(to.x - from.x) < 1e-5 && std::abs(to.z - from.z) > 0.01 && high - low > 1 && strictlyInside(forbidden_, middle + Point{0, -0.02})) {
                const double ends = std::min(r_, (high - low) / 4), skin = to.x - r_ + 0.005, radius = std::abs(to.x - r_);
                const Region over = rectangle({low + ends, high - ends, skin, skin + 0.005});
                if (area(intersect(stock_, over)) < 0.9 * area(over)) air = true;
                else if (op_.approach == Approach::Face) face = true;
                else if (std::ranges::none_of(path_.measure, [&](double r) { return std::abs(r - radius) < 1e-3; })) path_.measure.push_back(radius);
            }
            from = to;
        }
        settle();
        const bool nothing = area(stock_) - area(left_) < 0.05;
        if (nothing) path_.measure.clear();
        if (nothing || (air && !face && path_.measure.empty())) path_.lastCut = 0;
        if (nothing) path_.notes.emplace_back("The cuts before the stop take nothing, so there is nothing to measure. Leave more in the operation before this one, or less between the cuts.");
        else if (air) path_.notes.emplace_back("Some of the surfaces have less stock than the last cut takes, so nothing is cut there before the stop. They are not among the sizes to measure.");
    }

    struct Taken { Polyline piece; Point middle; }; // of a corner, and where the insert touches what is left
    std::vector<Taken> taken_;
    bool breaks_{false};
    bool twoWalls_{false};
    std::vector<double> stages_{0.0}; // what is left on the shape by each cut of a contour
    double more_{0};                  // by the one that is made now
    std::size_t from_{0};             // where its moves begin
    const Operation& op_;
    const Tool& tool_;
    const Region& chuck_;
    const bool around_;
    Frame frame_;
    Region part_, stock_, down_, forbidden_;
    std::vector<Segment> arcs_;
    Point tip_{}, safe_{}, at_{};
    Window window_{};
    double r_{}, floor_{-kFar};
    double past_{0};    // how far past the shape the nose goes
    double standOff_{0}; // how far a leaning edge stays from a shoulder
    bool cutting_{false};
    struct Quick { bool first{false}; Point from{}; std::vector<Point> to{}; }; // `first`: nothing is done before it
    Quick quick_;           // quick moves that are not written yet; `at_` is already at the end of them
    double front_{0};       // the Z of a place in front of the whole workpiece
    int lost_{0};           // how many times there was no free way; then it is not looked for between every two cuts
    Region left_;           // the stock after the moves that are counted
    Region work_;           // the same, as it lies in the machine
    std::optional<Router> router_; // for the work as it is now ..
    mutable std::optional<Region> whole_; // .. and that with its other half
    Polyline insert_;
    std::size_t counted_{0};
    double faster_{1};      // the feed is this many times the one of the operation
    bool towards_{false};   // the cut that is made now goes towards +z
    double worn_{0};        // metres or minutes since the insert was changed ..
    std::size_t seen_{0};   // .. by the moves until this one
    bool told_{false};      // about stock outside the limit
    double chip_{0}, way_{0}; // how long the chip is now, and how far the insert has gone for it, in millimetres
    std::vector<std::size_t> back_; // the moves where it comes back to the work after a chip is broken
    struct Run { std::size_t first, last; bool reverse; };
    std::vector<Run> finished_; // the moves of every cut that finishes a groove; `reverse` is towards +z
    Point last_{};
    Toolpath path_;

    // The end Z is where the tip of the insert stops; the window is for the nose centre, one radius above it.
    void limitTip() {
        if (tool_.groove() && op_.process != Process::Contour) return limitGroove();
        const auto& end = op_.limits.zEnd;
        if (op_.approach != Approach::Face) {
            // A marker is the last point of the shape that is cut; the nose has to reach over it.
            if (end && !op_.endByMarker) window_.uEnd = *end + r_;
            return;
        }
        if (!end && part_.empty()) return;
        // Facing without an end Z stops at the front face of the part.
        const double lowest = (end ? *end - (op_.endByMarker ? past_ : 0.0) : part_.empty() ? 0.0 : bounds(part_)->xMax) + r_;
        // A face at the limit keeps its finish stock, and the cut does not step down beside it.
        const double stock = extra() + axisStock().second;
        std::optional<double> flat;
        if (!forbidden_.empty()) {
            const Polyline line = chain(forbidden_);
            for (std::size_t i = 1; i < line.size(); ++i)
                if (std::abs(line[i].x - line[i - 1].x) < 1e-5 && std::abs(line[i].z - line[i - 1].z) > 0.01 && line[i].x > lowest - 1e-3 && line[i].x < lowest + stock + 1e-3) flat = line[i].x;
        }
        if (flat) window_.vMin = *flat;
        else if (!end || !op_.endByMarker || op_.process != Process::Contour) window_.vMin = lowest;
    }

    // A shape that is only the groove ends at its first wall. What is behind that wall is left alone.
    void wallAtMarker() {
        const auto& start = op_.approach == Approach::Face ? op_.limits.xMax : op_.limits.zStart;
        const Point a = frame_.map(op_.markerA), b = frame_.map(op_.markerB), at = a.z > b.z ? a : b;
        if (!start || std::abs(at.z - *start) > 1e-3 || at.x <= bounds(part_)->xMin) return;
        part_ = unite(part_, rectangle({*start + past_, *start + past_ + 2 * tool_.width + 10, bounds(part_)->xMin, at.x - past_}));
    }
    // A marker is the last point of the shape that is cut, and the nose reaches over it. A limit that was typed is for the edge of the insert.
    [[nodiscard]] bool atMarker(double limit, bool end) const {
        if (!op_.endByMarker) return false;
        const Point a = frame_.map(op_.markerA), b = frame_.map(op_.markerB);
        if (distance(a, b) < 1e-9 || (end ? op_.beyondB : op_.beyondA) > 0) return true; // there is nothing to compare with
        return std::abs((end ? std::min(a.z, b.z) : std::max(a.z, b.z)) - limit) < 1e-3;
    }
    // The same for a grooving insert, where typed limits are for its edges.
    void limitGroove() {
        const Limits& l = op_.limits;
        if (op_.approach == Approach::Face) {
            if (!l.xMin || !atMarker(*l.xMin, true)) window_.uEnd += r_;
            if (l.zEnd) window_.vMin = *l.zEnd + r_ - (op_.endByMarker ? past_ : 0.0) - (part_.empty() ? 0.0 : 1e-3); // the shape itself is the bottom
            return;
        }
        if (l.zEnd && !op_.endByMarker) window_.uEnd = *l.zEnd + r_;
        if (op_.approach == Approach::Inside ? l.xMax.has_value() : l.xMin.has_value()) window_.vMin += r_ - (op_.endByMarker ? past_ : 0.0);
    }

    [[nodiscard]] double extra() const { return op_.finishStock + more_; }
    [[nodiscard]] std::pair<double, double> axisStock() const { // canonical u, v
        return op_.approach == Approach::Face ? std::pair{op_.xStock, op_.zStock} : std::pair{op_.zStock, op_.xStock};
    }
    // Positions of the nose centre that would touch the part: part + (-insert).
    [[nodiscard]] Region blocked(const Tool& tool, double stock) const {
        if (part_.empty()) return {};
        return intersect(sweep(down_, forbiddenShape(tool, stock)), rectangle({-kFar, kFar, floor_, kFar}));
    }
    // The cutting edge that leans over the material in front of the tool, away from the nose; there is none at 90 degrees and more.
    [[nodiscard]] std::optional<Point> leaning(const Tool& tool) const {
        if (tool.groove() || tool.threading() || tool.kind == ToolKind::Drill || tool.insert == "R") return {};
        const double side = tool.inside() ? -1.0 : 1.0;
        for (const double deg : {180.0 - tool.leadAngle, 180.0 - tool.leadAngle - tool.tipAngle}) {
            const Point d = frame_.map(Point{std::cos(radians(deg)), side * std::sin(radians(deg))});
            if (d.z < -1e-3 && d.x > 1e-3) return d;
        }
        return {};
    }
    [[nodiscard]] Polyline forbiddenShape(const Tool& tool, double stock) const {
        Polyline shape = frame_.map(tool.shape(stock));
        // Such an edge counts as endless, like the holder behind it. Otherwise the tool goes further in at the foot of a
        // shoulder higher than the edge is long, and then the whole edge cuts at once.
        if (const auto d = leaning(tool)) for (const Point p : circle(tool.noseRadius + stock)) {
            shape.push_back(p + *d * 2000.0);
            if (standOff_ > 0) for (const double far : {tool.noseRadius + 1.0, 2000.0}) shape.push_back(p + *d * far + Point{-standOff_, 0});
        }
        shape = convexHull(negated(std::move(shape)));
        const auto [us, vs] = axisStock();
        const Polyline base = shape;
        for (Point p : base) {
            if (us > 0) { shape.push_back(p + Point{us, 0}); shape.push_back(p + Point{-us, 0}); }
            if (vs > 0) shape.push_back(p + Point{0, vs});
        }
        return convexHull(std::move(shape));
    }
    [[nodiscard]] double exitFeed() const { // 5000 mm/min expressed per revolution
        return 5000.0 / std::max(1.0, op_.css ? op_.maxRpm : op_.rpm);
    }

    // Motion, in canonical nose-centre coordinates.
    void add(MoveKind kind, Point to, double feed, std::optional<Point> center = {}, bool ccw = false) {
        if (cutting_ && distance(at_, to) < 5e-5) return;
        quickly();
        write(kind, to, feed, center, ccw);
    }
    void write(MoveKind kind, Point to, double feed, std::optional<Point> center = {}, bool ccw = false) {
        if (cutting_ && distance(at_, to) < 5e-5) return;
        Move m{kind, frame_.map(to + tip_), {}, frame_.mirrors() ? !ccw : ccw, feed};
        if (center) m.center = frame_.map(*center + tip_);
        path_.moves.push_back(m);
        at_ = to;
        cutting_ = true;
    }
    // The quick moves wait until the next cut, because the whole way there is looked at together.
    void rapid(Point p) {
        if (cutting_ && distance(at_, p) < 5e-5) return;
        if (quick_.to.empty()) { quick_.from = at_; quick_.first = !cutting_; }
        quick_.to.push_back(p);
        at_ = p;
        cutting_ = true;
    }
    [[nodiscard]] Point world(Point p) const { return frame_.map(p + tip_); } // the programmed tip
    // Writes the quick moves that wait: as they are when nothing is in the way, and otherwise another way that is free.
    // `last`: after this the tool goes home.
    void quickly(bool last = false) {
        if (quick_.to.empty() && !(last && cutting_)) return;
        Quick now = std::exchange(quick_, {});
        if (now.to.empty()) now.from = at_;
        at_ = now.from;
        cutting_ = !now.first;
        settle();
        if (const Way& own = now.first ? op_.wayIn : op_.wayOut; (now.first || last) && own.kind != WayKind::Auto) return ownWay(own, now);
        if (around_ && (last || lost_ < 3) && blocked(now, last)) {
            if (const auto way = around(now, last)) {
                path_.around = true;
                for (const Point p : *way) write(MoveKind::Rapid, frame_.map(p) - tip_, 0);
                return;
            }
            ++lost_;
        }
        for (const Point p : now.to) straight(p);
    }
    // Something is in the way of the insert or the holder, also on the way from a tool change or to one.
    [[nodiscard]] bool blocked(const Quick& q, bool last) const {
        Polyline tips;
        if (!q.first) tips.push_back(q.from);
        tips.insert(tips.end(), q.to.begin(), q.to.end());
        bool hit = false;
        for (std::size_t i = 1; i < tips.size() && !hit; ++i) hit = meets(tips[i - 1], tips[i]);
        for (Point& p : tips) p = world(p);
        return hit || inTheWay(std::move(tips), q.first, last);
    }
    // The same for a way of the programmed tip, with the way from a tool change before it, or to one after it.
    [[nodiscard]] bool inTheWay(Polyline tips, bool first, bool last) const {
        // At a tool change Z is in place before X comes in, and X goes home first.
        double top = 0;
        for (const Region* r : {&work_, &chuck_}) if (const auto b = bounds(*r)) top = std::max(top, b->xMax);
        if (first) tips.insert(tips.begin(), {tips.front().z, std::max(tips.front().x, top + 100)});
        if (last) tips.push_back({tips.back().z, std::max(tips.back().x, top + 100)});
        if (const Point end = first ? tips[1] : tips[tips.size() - 2]; (first || last) && fromFront() && (!openInFront(end, work_) || !openInFront(end, chuck_))) return true;
        return wayHits(tool_, tips, whole()) || (!chuck_.empty() && wayHits(tool_, tips, chuck_));
    }
    // In a hole the insert can reach across the centre line, to the wall on the other side.
    [[nodiscard]] const Region& whole() const {
        if (op_.approach != Approach::Inside) return work_;
        if (!whole_) {
            Region other = work_;
            for (Polyline& l : other) { for (Point& p : l) p.x = -p.x; std::ranges::reverse(l); }
            whole_ = unite(work_, other);
        }
        return *whole_;
    }
    // The holder is in front of the tip and not outside it.
    [[nodiscard]] bool fromFront() const { return tool_.facing() || op_.approach == Approach::Inside || (op_.approach == Approach::Face && tool_.inside()); }
    [[nodiscard]] std::optional<Polyline> around(const Quick& q, bool last) {
        const Point from = world(q.from), to = world(q.to.empty() ? q.from : q.to.back());
        const auto stands = [&](Point p) { return wayHits(tool_, {p}, whole()) || (!chuck_.empty() && wayHits(tool_, {p}, chuck_)); };
        if ((!q.first && stands(from)) || (!last && stands(to))) return {}; // no way helps
        if (!router_) router_.emplace(tool_, work_, chuck_, op_.clearance, fromFront());
        if (last) return router_->out(from);
        return q.first ? router_->in(to) : router_->between(from, to);
    }
    // A tool from the front that goes sideways behind the work takes its holder through all of it, also when the holder has
    // no measures.
    [[nodiscard]] bool aroundTheBack(const Polyline& tips) const {
        const auto all = bounds(work_);
        if (!fromFront() || !all) return false;
        const auto end = bounds(intersect(work_, rectangle({all->zMin, all->zMin + 0.05, 0, 1e4})));
        return end && wayHits(tool_, tips, rectangle({all->zMin - 1e4, all->zMin, end->xMin + 0.02, 1e4}));
    }
    // A way that was chosen is gone as it is. What is in the way is told, and not cut.
    void ownWay(const Way& own, const Quick& q) {
        const Point outside{front_, op_.approach == Approach::Inside ? world(safe_).x : std::max(world(safe_).x, bounds(frame_.map(stock_))->xMax + op_.clearance)};
        const Point cut = q.first ? world(q.to.back()) : world(q.from);
        Polyline way; // from outside and in
        switch (own.kind) {
        case WayKind::XFirst: way = {outside, q.first ? Point{outside.z, cut.x} : Point{cut.z, outside.x}}; break;
        case WayKind::ZFirst: way = {outside, q.first ? Point{cut.z, outside.x} : Point{outside.z, cut.x}}; break;
        case WayKind::Points: way = own.points; if (!q.first) std::ranges::reverse(way); break;
        default: way = {outside}; break;
        }
        // X comes in from the tool change and goes back there by itself, so there is no corner on that line.
        if (way.size() > 1 && own.kind != WayKind::Points && op_.approach != Approach::Inside) way.erase(way.begin());
        way.push_back(cut);
        if (!q.first) std::ranges::reverse(way);
        if (inTheWay(way, q.first, !q.first) || aroundTheBack(way)) path_.warnings.emplace_back(q.first ? "The way in that is chosen goes through the workpiece or the chuck. Choose Automatic, or another way." : "The way out that is chosen goes through the workpiece or the chuck. Choose Automatic, or another way.");
        if (!q.first) way.erase(way.begin());
        for (const Point p : way) write(MoveKind::Rapid, frame_.map(p) - tip_, 0);
    }
    // A rapid move stops before anything that is still there, also what only the side of the insert would meet, and the
    // rest of the way is cut at the feed.
    void straight(Point p) {
        if (!cutting_ || distance(at_, p) < 5e-5) return write(MoveKind::Rapid, p, 0);
        if (!meets(at_, p)) return write(MoveKind::Rapid, p, 0);
        double clear = 0, hit = 1;
        while ((hit - clear) * distance(at_, p) > 0.05) { const double t = (clear + hit) / 2; (meets(at_, lerp(at_, p, t)) ? hit : clear) = t; }
        const double stop = clear - op_.clearance / distance(at_, p);
        if (stop > 0) write(MoveKind::Rapid, lerp(at_, p, stop), 0);
        // Free again before the end, it goes on as a rapid move.
        const Point from = at_;
        double last = clear, free = 1;
        if (!meets(p, p)) {
            while ((free - last) * distance(from, p) > 0.05) { const double t = (last + free) / 2; (meets(lerp(from, p, t), p) ? last : free) = t; }
            free += op_.clearance / distance(from, p);
        }
        if (free < 1) write(MoveKind::Feed, lerp(from, p, free), op_.feed);
        write(free < 1 ? MoveKind::Rapid : MoveKind::Feed, p, free < 1 ? 0 : op_.feed);
        settle();
        const std::string text = "A part of the way in or out goes through stock, so it is cut at the feed.";
        if (std::ranges::find(path_.notes, text) == path_.notes.end()) path_.notes.push_back(text);
    }
    // Takes away what the moves until now have cut. Those that still wait are quick, and cut nothing.
    void settle() {
        if (counted_ == 0) { left_ = stock_; work_ = frame_.map(stock_); router_.reset(); whole_.reset(); insert_ = convexHull(frame_.map(tool_.shape())); }
        Region cut;
        for (; counted_ < path_.moves.size(); ++counted_) {
            const Move& m = path_.moves[counted_];
            const Point to = frame_.map(m.to) - tip_;
            if (counted_ > 0 && m.kind != MoveKind::Rapid) {
                Polyline line{last_};
                appendPoints(Segment{last_, to, m.center ? std::optional(frame_.map(*m.center) - tip_) : std::nullopt, frame_.mirrors() ? !m.ccw : m.ccw}, 0.005, line);
                for (Polyline& piece : sweepAlong(line, insert_)) cut.push_back(std::move(piece));
            }
            last_ = to;
        }
        if (cut.empty()) return;
        if (op_.approach == Approach::Face) for (std::size_t i = 0, n = cut.size(); i < n; ++i) { // the stock is there on both sides of the centre line
            Polyline other = cut[i];
            for (Point& p : other) p.z = -p.z;
            std::ranges::reverse(other);
            cut.push_back(std::move(other));
        }
        left_ = subtract(left_, unite(cut, {}));
        work_ = frame_.map(left_);
        router_.reset();
        whole_.reset();
    }
    [[nodiscard]] bool meets(Point a, Point b) const { // the skin of a cut that was just made does not count
        const Region hit = intersect(left_, sweepAlong({a, b}, insert_));
        return !hit.empty() && area(inflate(hit, -0.01)) > 0.004;
    }
    void feed(Point p) { add(MoveKind::Feed, p, op_.feed * faster_); }
    // How long the chip gets on the way, in millimetres. Each turn makes as much as the circumference.
    [[nodiscard]] double chip(Point a, Point b) const {
        const auto radius = [&](Point p) { return std::abs(op_.approach == Approach::Face ? p.z : p.x); };
        return std::numbers::pi * (radius(a) + radius(b)) * distance(a, b) / (op_.feed * faster_);
    }
    // How long the chip already is: what has been cut since the insert came to the work. There can be a wall behind it,
    // so the way it has gone is counted from here.
    void startChip() {
        quickly();
        chip_ = way_ = 0;
        for (std::size_t i = path_.moves.size(); i-- > 1 && path_.moves[i].kind != MoveKind::Rapid;) {
            const Point a = path_.moves[i - 1].to, b = path_.moves[i].to;
            chip_ += std::numbers::pi * (std::abs(a.x) + std::abs(b.x)) * distance(a, b) / path_.moves[i].feed;
        }
    }
    // The way from a place in the cut where the insert can let go: back and straight out from the surface, or else back over
    // what it has just cut. `cut` is the way to there from where the insert is now, and `way` its direction at the end.
    [[nodiscard]] std::optional<Point> wayOff(const Segment& cut, Point way, const Region& solid) {
        const Point out = towards_ ? Point{-way.x, way.z} : Point{way.x, -way.z};
        settle();
        Polyline line{cut.a};
        appendPoints(cut, 0.01, line);
        const Region gone = sweepAlong(line, insert_);
        for (const Point off : {out - way, Point{} - way}) {
            const Point to = cut.b + off * op_.chipRetract;
            if (!free(cut.b, to, solid)) continue;
            const Region hit = subtract(intersect(left_, sweepAlong({cut.b, to}, insert_)), gone);
            if (hit.empty() || area(inflate(hit, -0.01)) < 0.004) return off;
        }
        return {};
    }
    // A cut with the chip broken on the way: the insert lets go of the work each time the chip is as long as it may be, a little
    // back and out, and comes back to the same place. Where there is no room for that, it tries again a little further on.
    void inPieces(const Segment& s, const Region& solid) {
        const double length = lengthOf(s), least = std::max(1.0, 2 * op_.chipRetract), most = op_.chipLength * 1000;
        const auto piece = [&](double from, double to) { return from <= 0 && to >= 1 ? s : Segment{pointAt(s, from), pointAt(s, to), s.center, s.ccw}; };
        const auto chipOn = [&](double from, double to) { // on an arc the radius changes all the way
            double all = 0;
            const int n = s.center ? std::max(1, static_cast<int>(std::ceil((to - from) * std::abs(sweepAngle(s)) / 0.1))) : 1;
            for (int i = 0; i < n; ++i) all += chip(pointAt(s, from + (to - from) * i / n), pointAt(s, from + (to - from) * (i + 1) / n));
            return all;
        };
        double at = 0, done = 0; // how far the chip is counted, and how far the moves have come
        while (length > 1e-6 && chip_ + chipOn(at, 1) > most) {
            double low = at, high = 1;
            while ((high - low) * length > 0.01) { const double t = (low + high) / 2; (chip_ + chipOn(at, t) > most ? high : low) = t; }
            const double next = std::max(low, at + (least - way_) / length);
            if ((1 - next) * length < 0.2) break; // it ends by itself there
            chip_ += chipOn(at, next);
            at = next;
            const bool moves = (at - done) * length > 1e-3; // it can be right at the start of this piece
            const Segment cut = moves ? piece(done, at) : Segment{at_, at_, {}, false};
            const auto off = wayOff(cut, directionAt(s, at), solid);
            if (!off) { way_ = least - 0.5; continue; }
            if (moves) follow({cut});
            add(MoveKind::Rapid, cut.b + *off * op_.chipRetract, 0);
            add(MoveKind::Rapid, cut.b + *off * std::min(0.2, op_.chipRetract / 2), 0);
            back_.push_back(path_.moves.size());
            feed(cut.b);
            if (moves) done = at;
            chip_ = way_ = 0;
        }
        chip_ += chipOn(at, 1);
        way_ += (1 - at) * length;
        follow({piece(done, 1)});
    }
    // Grooving inserts break the chip in their own way.
    [[nodiscard]] bool breaksChips() const { return op_.chipBreak && !tool_.groove(); }
    // The same as feed(), with the chip broken on the way.
    void feedInPieces(Point to) {
        if (!breaksChips()) return feed(to);
        startChip();
        inPieces({at_, to, {}, false}, forbidden_);
    }
    void follow(const Profile& profile) {
        for (const Segment& s : profile) {
            // Half a circle and more cannot be written with a radius, so it is divided.
            if (s.center) if (const Polyline line = toPolyline({s}, 0.01); line.size() > 4) {
                double turn = 0;
                for (std::size_t i = 1; i < line.size(); ++i) turn += 2 * std::asin(std::min(1.0, distance(line[i - 1], line[i]) / (2 * s.radius())));
                if (turn > radians(170)) for (const std::size_t i : {line.size() / 3, line.size() * 2 / 3}) add(MoveKind::Arc, *s.center + (line[i] - *s.center) * (s.radius() / distance(line[i], *s.center)), op_.feed, s.center, s.ccw);
            }
            add(s.center ? MoveKind::Arc : MoveKind::Feed, s.b, op_.feed, s.center, s.ccw);
        }
    }
    // The same as follow(), with the chip broken on the way.
    void followInPieces(const Profile& profile, const Region& solid) {
        if (!breaksChips()) return follow(profile);
        startChip();
        for (const Segment& s : profile) inPieces(s, solid);
    }
    void retreat() {
        rapid({at_.z, std::max(at_.x, safe_.x)});
        rapid({std::max(at_.z, safe_.z), at_.x});
    }

    [[nodiscard]] bool free(Point a, Point b, const Region& solid) const {
        for (int i = 1; i <= 20; ++i)
            if (strictlyInside(solid, lerp(a, b, i / 20.0) + Point{0, 2e-4})) return false;
        return true;
    }

    // Upper edge of a region that reaches down to floor_, from +z to -z.
    [[nodiscard]] Polyline chain(const Region& r) const {
        const Polyline* outer = nullptr;
        double best = 0;
        for (const auto& p : r) {
            // With a hole in the part, its mirror image across the centre line is a region of its own.
            if (const auto b = bounds({p}); op_.approach == Approach::Face && b && b->zMax <= 0) continue;
            if (const double a = area({p}); a > best) { best = a; outer = &p; }
        }
        if (!outer) return {};
        const std::size_t n = outer->size();
        std::size_t right = n, left = n;
        for (std::size_t i = 0; i < n; ++i) {
            const Point p = (*outer)[i];
            if (std::abs(p.x - floor_) > 1e-5) continue;
            if (right == n || p.z > (*outer)[right].z) right = i;
            if (left == n || p.z < (*outer)[left].z) left = i;
        }
        Polyline out;
        if (right == n) return out;
        for (std::size_t i = right;; i = (i + 1) % n) {
            out.push_back((*outer)[i]);
            if (i == left) break;
        }
        return out;
    }
    [[nodiscard]] Profile fit(const Polyline& line, double off = 0) const {
        std::vector<Segment> arcs = arcs_;
        std::vector<Point> corners;
        for (const auto& p : part_) corners.insert(corners.end(), p.begin(), p.end());
        const auto [us, vs] = axisStock();
        if (us > 0 || vs > 0) {
            const std::size_t na = arcs.size();
            for (std::size_t i = 0; i < na; ++i)
                for (const Point d : {Point{us, vs}, Point{us, 0}, Point{-us, vs}, Point{0, vs}}) {
                    Segment s = arcs[i];
                    s.a = s.a + d; s.b = s.b + d; s.center = *s.center + d;
                    arcs.push_back(s);
                }
            const std::size_t nc = corners.size();
            for (std::size_t i = 0; i < nc; ++i)
                for (const Point d : {Point{us, vs}, Point{us, 0}, Point{-us, vs}, Point{0, vs}}) corners.push_back(corners[i] + d);
        }
        return fitArcs(line, arcs, corners, {r_ + extra() + off}, 0.0025);
    }
    [[nodiscard]] Window centreWindow() const { return {window_.uEnd, window_.uStart, window_.vMin, window_.vMax}; }

    // ---- What is drawn. The programmed point is beside the nose: inside the shape on arcs and slopes, and far away when
    // it is the crossing point. So the cuts are drawn where the nose touches the work, which is on the shape itself.
    void touched() {
        const bool blade = tool_.groove(), turning = op_.process == Process::Contour || !blade;
        const auto& moves = path_.moves;
        std::vector<Segment> ways; // of the nose centre
        Point from = frame_.map(moves.front().to) - tip_;
        for (const Move& m : moves) {
            Segment s{from, frame_.map(m.to) - tip_, {}, frame_.mirrors() ? !m.ccw : m.ccw};
            if (m.center) s.center = frame_.map(*m.center) - tip_;
            from = s.b;
            ways.push_back(s);
        }
        const bool centred = op_.onLine && op_.process == Process::Contour;
        const Point idle = centred ? Point{} : blade ? tip_ : Point{0, -r_};
        std::vector<Polyline> lines(moves.size());
        const auto cut = [&](Run run) {
            Profile way(ways.begin() + static_cast<std::ptrdiff_t>(run.first), ways.begin() + static_cast<std::ptrdiff_t>(run.last));
            if (run.reverse) way = turned(std::move(way));
            // Around a broken chip it is known what is the way in, and that there is no way out.
            const auto comesBack = [&](std::size_t i) { return std::ranges::find(back_, i) != back_.end(); };
            std::vector<Polyline> out = touching(way, run.reverse, comesBack(run.first), comesBack(run.last + 2));
            if (run.reverse) { std::ranges::reverse(out); for (Polyline& p : out) std::ranges::reverse(p); }
            std::ranges::move(out, lines.begin() + static_cast<std::ptrdiff_t>(run.first));
        };
        if (!centred && turning) {
            for (std::size_t i = 0; i < moves.size();) {
                std::size_t end = i;
                while (end < moves.size() && moves[end].kind != MoveKind::Rapid) ++end;
                if (end > i) cut({i, end, op_.process == Process::Rough && !blade && (op_.bothWays || op_.roughStyle != RoughStyle::Layers) ? frame_.map(path_.moves[end].to).z > frame_.map(path_.moves[i].to).z : op_.reverse});
                i = std::max(end, i + 1);
            }
        } else for (const Run& run : finished_) cut(run);
        for (std::size_t i = 0; i < lines.size(); ++i) if (lines[i].empty()) {
            lines[i].push_back(ways[i].a + idle);
            appendPoints({ways[i].a + idle, ways[i].b + idle, ways[i].center ? std::optional(*ways[i].center + idle) : std::nullopt, ways[i].ccw}, 0.01, lines[i]);
        } else { // the moves beside it meet it
            if (i > 0 && moves[i - 1].kind == MoveKind::Rapid) lines[i - 1].back() = lines[i].front();
            if (i + 1 < lines.size() && lines[i + 1].empty()) { lines[i + 1] = {lines[i].back(), ways[i + 1].b + idle}; ++i; }
        }
        for (Polyline& p : lines) p = frame_.map(std::move(p));
        path_.shown = std::move(lines);
    }
    // The same for one cut, in the order from +z to -z, so that the work is to the left. One line for each segment.
    [[nodiscard]] std::vector<Polyline> touching(const Profile& way, bool reverse, bool back, bool broken) const {
        struct Piece { Segment s; Point in, out; double from{0}, to{0}; }; // directions at both ends, and which nose of a grooving insert
        const auto left = [&](Point d) { return Point{-d.x, d.z} * r_; };
        const auto dot = [](Point a, Point b) { return a.z * b.z + a.x * b.x; };
        const auto direction = [](const Segment& s, Point p) {
            const Point d = !s.center ? s.b - s.a : s.ccw ? Point{s.center->x - p.x, p.z - s.center->z} : Point{p.x - s.center->x, s.center->z - p.z};
            return length(d) > 1e-9 ? d * (1.0 / length(d)) : Point{};
        };
        std::vector<Piece> p;
        for (const Segment& s : way) p.push_back({s, direction(s, s.a), direction(s, s.b)});
        const std::size_t n = p.size();
        const auto abrupt = [&](std::size_t i) { return dot(p[i - 1].out, p[i].in) < 0.9998; }; // before piece i
        // The way in and out does not follow the shape; it is drawn beside the cut that it belongs to.
        const bool groove = op_.process == Process::Groove, rough = op_.process == Process::Rough;
        bool wayOut = n > 1 && !p[n - 1].s.center && abrupt(n - 1) && (groove ? reverse : p[n - 1].in.z > 1e-6 || (!rough && (!reverse || p[n - 1].in.x > 1e-6)));
        bool wayIn = n > 1 && !p[0].s.center && abrupt(1) && (groove ? !reverse : p[0].in.x < -1e-6 || (!rough && !reverse));
        if (back) (reverse ? wayOut : wayIn) = n > 1;
        if (broken) (reverse ? wayIn : wayOut) = false;
        const std::size_t end = wayOut ? n - 1 : n, begin = wayIn && end > 1 ? 1 : 0;
        // A grooving insert touches a wall with the nose on that side, and goes from one to the other on the bottom.
        if (tool_.groove()) {
            const auto wall = [&](const Piece& q) { const double z = left(q.in).z + left(q.out).z; return std::abs(z) < 1e-6 ? 0 : z > 0 ? 1 : -1; };
            for (std::size_t i = begin; i < end; ++i) {
                std::size_t next = i;
                while (next < end && wall(p[next]) == 0) ++next;
                const double after = next < end ? (wall(p[next]) > 0 ? span() : 0.0) : i > begin ? p[i - 1].to : 0.0;
                p[i].from = next == i || i == begin ? after : p[i - 1].to;
                p[i].to = after;
            }
        }
        std::vector<Polyline> out(n);
        for (std::size_t i = begin; i < end; ++i) {
            const Segment& s = p[i].s;
            Polyline& line = out[i];
            line = {s.a + left(p[i].in) + Point{p[i].from, 0}};
            if (s.center) {
                Polyline arc;
                appendPoints(s, 0.005, arc);
                for (const Point q : arc) line.push_back(q + left(direction(s, q)) + Point{p[i].to, 0});
            } else line.push_back(s.b + left(p[i].out) + Point{p[i].to, 0});
            if (i == begin) continue;
            // In a corner of the shape the nose touches both lines; they are drawn until they meet. When it only turns in front
            // of a slope or an arc, there is no such corner.
            const Point a = p[i - 1].out, b = p[i].in;
            bool corner = abrupt(i) && !s.center && !p[i - 1].s.center && dot(a, b) > -0.9 && dot(b, left(a)) < 0 && p[i - 1].to == p[i].from;
            Point meet{};
            if (corner) {
                const Point both = (left(a) + left(b)) * (1.0 / (1.0 + dot(a, b)));
                meet = s.a + both + Point{p[i].from, 0};
                corner = !strictlyInside(part_, meet - both * 0.01);
            }
            if (corner) out[i - 1].back() = line.front() = meet;
            else if (distance(out[i - 1].back(), line.front()) > 1e-9) out[i - 1].push_back(line.front());
        }
        // A roughing cut goes as far as the front of the nose, but not into the part when that is met by its side.
        if (Piece& last = p[end - 1]; rough && end < n && std::abs(last.out.x) < 1e-6 && last.out.z < 0) {
            Point& q = out[end - 1].back();
            double ahead = r_;
            while (ahead > 0 && !free(q, q + Point{-ahead, 0}, part_)) ahead -= r_ / 16;
            q.z -= std::max(0.0, ahead);
        }
        if (begin > 0) { const Point off = out[begin].front() - p[0].s.b; out[0] = {p[0].s.a + off, p[0].s.b + off}; }
        if (end < n) { const Point off = out[end - 1].back() - p[end].s.a; out[end] = {p[end].s.a + off, p[end].s.b + off}; }
        return out;
    }

    // Where the nose touches stock, without touching the part.
    [[nodiscard]] Region removable() const {
        Region m = subtract(sweep(stock_, circle(r_)), forbidden_);
        const Window w = centreWindow();
        return intersect(m, rectangle({w.uEnd, w.uStart, w.vMin, w.vMax}));
    }

    // Nothing but the end Z stops the cuts there, over more than one depth of cut.
    [[nodiscard]] bool endsAtLimit(const Region& cut) const {
        const auto b = bounds(intersect(cut, rectangle({window_.uEnd, window_.uEnd + 0.01, -kFar, kFar})));
        return b && b->xMax - b->xMin > op_.depthOfCut + 1e-3;
    }
    std::expected<void, Error> rough() {
        if (op_.depthOfCut <= 0) return std::unexpected("The depth of cut must be positive.");
        const Region open = removable();
        const Region shadowed = forbidden_.empty() ? Region{} : sweep(forbidden_, {{0, 0}, {-2 * kFar, 0}});
        const Region direct = subtract(open, shadowed);
        rapid(safe_);
        // The other ways go behind a shoulder by themselves.
        const bool layers = op_.roughStyle == RoughStyle::Layers, all = !layers && op_.undercuts;
        const Region& solid = all ? forbidden_ : shadowed;
        if (const auto b = bounds(all ? open : direct); b && b->xMax - b->xMin > 1e-3) {
            if (layers) levels(direct, *b, false);
            else if (op_.roughStyle == RoughStyle::Dynamic) rolled(all ? open : direct, *b, solid);
            else offsets(all ? open : direct, *b, solid);
            outsideLimit(*b);
            // Nothing but the limit stops the cuts, so all of them end at the same Z.
            if (layers && leaning(tool_) && b->zMin < window_.uEnd + 1e-3 && b->xMax - b->xMin > op_.depthOfCut + 1e-6 && endsAtLimit(direct))
                path_.notes.emplace_back("The front edge leans forward, so more and more of it cuts at the end of each pass. Use an insert with a larger lead angle, or a smaller depth of cut.");
            if (op_.finishPass) cleanup(solid, *b);
        }
        if (op_.undercuts && !all && !shadowed.empty()) {
            for (const auto& pocket : intersect(open, shadowed)) {
                const Region one{pocket};
                const auto b = bounds(one);
                if (area(one) < 0.05 || !b) continue;
                retreat();
                levels(one, *b, true);
                outsideLimit(*b);
            }
        } else if (!all && path_.moves.size() > 1) { // a small neck is for the finishing tool, but what is deeper has to be told
            for (const auto& pocket : intersect(open, shadowed)) if (const auto b = bounds(Region{pocket}); b && b->xMax - b->xMin > 1.0 && area(Region{pocket}) > 2.0) {
                path_.notes.emplace_back("There is material left behind a shoulder, where the cuts do not reach straight in from the front. Tick Rough undercuts, or rough it with another tool before the finishing cut.");
                break;
            }
        }
        if (path_.moves.size() < 2) return std::unexpected("There is no material to rough here.");
        retreat();
        return {};
    }

    // The cuts are laid out from the limit, so what stands outside it comes off together with the first of them.
    void outsideLimit(const Box& b) {
        const Window w = centreWindow();
        if (told_ || w.vMax > kFar / 2 || b.xMax < w.vMax - 1e-3) return;
        // A cut before this one leaves a little at its ends, and that does not count.
        const double from = std::max(w.uEnd, b.zMin), to = std::min(w.uStart, b.zMax), ends = std::min((to - from) / 4, 2 * r_ + 1);
        const auto outside = bounds(intersect(subtract(stock_, forbidden_), rectangle({from + ends, to - ends, w.vMax + 0.05, kFar})));
        const double deep = b.xMax - b.xMin, first = deep / std::max(1.0, std::ceil(deep / op_.depthOfCut - 1e-9));
        if (!outside || outside->xMax - w.vMax + first + r_ < 1.5 * op_.depthOfCut) return;
        told_ = true;
        path_.warnings.emplace_back("There is stock outside the limit where the cuts start, so the first cut is deeper than the depth of cut. Turn it off first, or move the limit.");
    }
    // One cut the other way: down to its end, along the wall when there is one, and out at the front.
    template <class Cut> void backwards(Point start, Point end, double from, double top, const Cut& thin) {
        Polyline wall = clip(chain(forbidden_), {-kFar, end.z + 1e-6, end.x, from}); // it runs from the front
        const Polyline entry = downWall(std::move(wall), end, from);
        rapid({at_.z, std::max(at_.x, top)});
        if (op_.bothWays) { // past the corner that the layer before this one left
            settle();
            const Point over{entry.front().z, at_.x};
            if (meets(at_, over)) feed(over); else rapid(over);
        } else rapid({entry.front().z, at_.x});
        rapid(entry.front());
        const Polyline up(entry.rbegin(), entry.rend());
        follow(turned(fit(up)));
        thin(start, false);
    }
    // The way down to a point at the foot of a wall. `wall` starts there and goes away from it.
    static Polyline downWall(Polyline wall, Point foot, double from) {
        if (wall.size() < 2 || distance(wall.front(), foot) > 0.01) wall = {foot};
        // Only as far as it goes up; what comes after its top is another surface.
        for (std::size_t i = 1; i < wall.size(); ++i) if (wall[i].x < wall[i - 1].x + 1e-6) { wall.resize(i); break; }
        if (wall.back().x < from - 1e-6) wall.push_back({wall.back().z, from});
        std::ranges::reverse(wall);
        return wall;
    }
    static Profile turned(Profile p) {
        std::ranges::reverse(p);
        for (Segment& s : p) s = s.reversed();
        return p;
    }
    // How much faster a round nose can go in a cut of this depth before the chip is as thick as the feed.
    [[nodiscard]] double thinFeed(double depth) const {
        const double x = std::clamp(depth / r_, 0.0, 1.0);
        return std::clamp(std::floor(1 / std::sqrt(std::max(2 * x - x * x, 0.01)) * 20 + 1e-6) / 20, 1.0, 3.0);
    }
    // ---- A new insert on the way. What is counted is metres along the work, or minutes in the cut.
    [[nodiscard]] double wear(Point a, Point b) const {
        if (op_.insertChange == InsertChange::Length) return chip(a, b) / 1000;
        return moveMinutes(op_, world(a), Move{MoveKind::Feed, world(b), {}, false, op_.feed * faster_}, 1);
    }
    [[nodiscard]] double wornOut() const { return op_.insertChange == InsertChange::Length ? op_.insertLength : op_.insertChange == InsertChange::Time ? op_.insertTime : kFar * kFar; }
    // The tool goes out to where the program can stop, and comes back to the same place.
    void changeInsert() {
        const Point here = at_;
        const bool inCut = quick_.to.empty() && cutting_;
        Point off = here;
        if (inCut) {
            const double d = std::max(op_.pullOff, 0.2);
            for (const Point way : {Point{towards_ ? -d : d, d}, Point{0, d}}) { off = here + way; if (free(here, off, forbidden_)) break; }
            feed(off);
        }
        retreat();
        quickly();
        if (path_.moves.empty()) return;
        path_.moves.back().newInsert = true;
        rapid({off.z, at_.x});
        rapid(off);
        if (inCut) feed(here);
    }
    // All that has been cut with this insert.
    [[nodiscard]] double worn() {
        for (; seen_ < path_.moves.size(); ++seen_) {
            const Move& m = path_.moves[seen_];
            if (m.newInsert) worn_ = 0;
            if (m.kind == MoveKind::Rapid || seen_ == 0) continue;
            const Point from = path_.moves[seen_ - 1].to;
            worn_ += op_.insertChange == InsertChange::Time ? moveMinutes(op_, from, m, 1)
                   : std::numbers::pi * (std::abs(from.x) + std::abs(m.to.x)) * lengthOf(Segment{from, m.to, m.center, m.ccw}) / m.feed / 1000;
        }
        return worn_;
    }
    // Before a cut that is made in one: the insert is changed first when it would not last.
    void beforeCut(const Profile& cut) {
        if (op_.process != Process::Rough || op_.insertChange == InsertChange::Never || tool_.groove()) return;
        double all = 0;
        const Polyline line = toPolyline(cut, 0.02);
        for (std::size_t i = 1; i < line.size(); ++i) all += wear(line[i - 1], line[i]);
        if (const double now = worn(); now > 0.02 * wornOut() && now + all > wornOut()) changeInsert();
        if (all > wornOut()) note("One cut is longer than an insert is to last, and it is not divided. Use a longer limit or more feed.");
    }
    // A cut along a shape, in parts that one insert each can make.
    [[nodiscard]] std::vector<Profile> lasting(const Profile& cut) const {
        if (op_.insertChange == InsertChange::Never) return {cut};
        const double length = lengthOf(cut);
        double all = 0;
        const Polyline line = toPolyline(cut, 0.02);
        for (std::size_t i = 1; i < line.size(); ++i) all += wear(line[i - 1], line[i]);
        const int n = std::max(1, static_cast<int>(std::ceil(all / (0.9 * wornOut()))));
        if (n == 1) return {cut};
        std::vector<Profile> out;
        double from = 0, part = 0, gone = 0;
        for (std::size_t i = 1; i < line.size(); ++i) {
            const double step = distance(line[i - 1], line[i]), w = wear(line[i - 1], line[i]);
            for (double rest = 1; rest > 1e-9;) { // it can be several parts long
                const double take = w > 0 ? std::min(rest, (all / n - part) / w) : rest;
                part += take * w; gone += take * step; rest -= take;
                if (part < all / n - 1e-9 || static_cast<int>(out.size()) == n - 1) continue;
                out.push_back(stretch(cut, from, std::min(gone, length)));
                from = gone; part = 0;
            }
        }
        if (length - from > 1e-3) out.push_back(stretch(cut, from, length));
        return out;
    }
    // A straight cut, which can be divided where the insert is worn out. Each piece makes an edge of its own.
    void cutTo(Point to) {
        if (op_.insertChange != InsertChange::Never) {
            const double most = wornOut();
            quickly();
            if (const double all = wear(at_, to); worn() > 0.02 * most && worn() + all > most && all <= most) changeInsert();
            while (distance(at_, to) > 1 && worn() + wear(at_, to) > most) {
                double low = 0, high = 1;
                while ((high - low) * distance(at_, to) > 0.05) { const double t = (low + high) / 2; (worn() + wear(at_, lerp(at_, to, t)) > most ? high : low) = t; }
                const Point stop = lerp(at_, to, low);
                if (distance(stop, to) < 1) break;
                if (distance(at_, stop) < 0.5) { if (worn() <= 0.02 * most) break; changeInsert(); continue; }
                feedInPieces(stop);
                changeInsert();
            }
        }
        feedInPieces(to);
    }
    void levels(const Region& cut, const Box& b, bool pocket) {
        const double depth = b.xMax - b.xMin;
        struct Layer { double front, back; };
        std::vector<Layer> layers;
        double thickest = 0;
        if (op_.rampLayers && !pocket) {
            // Two and two: one that slopes from half the depth to all of it, and a level one that takes what is left.
            const int pairs = std::max(1, static_cast<int>(std::ceil(depth / (1.5 * op_.depthOfCut) - 1e-9)));
            thickest = depth / (1.5 * pairs);
            for (int k = 0; k < pairs; ++k) {
                const double from = b.xMax - 1.5 * thickest * k, low = b.xMax - depth * (k + 1) / pairs;
                layers.push_back({from - thickest / 2, from - thickest});
                layers.push_back({low, low});
            }
        } else { // Nose contact starts one radius above the stock surface.
            const int n = std::max(1, static_cast<int>(std::ceil(depth / op_.depthOfCut - 1e-9)));
            thickest = depth / n;
            for (int k = 1; k <= n; ++k) layers.push_back({b.xMax - depth * k / n, b.xMax - depth * k / n});
        }
        const double quicker = op_.roundFeed && tool_.insert == "R" ? thinFeed(thickest) : 1.0;
        const auto thin = [&](Point to, bool wall) { // at the wall the nose meets the corner that the last layer left
            if (quicker > 1 && distance(at_, to) > 1.5 * r_) {
                faster_ = quicker;
                cutTo(wall ? to + unit(at_ - to) * r_ : to);
                faster_ = 1;
            }
            if (distance(at_, to) > 5e-5) cutTo(to);
        };
        double previous = b.xMax;
        const auto lean = leaning(tool_);
        double reach = 0;
        for (const Point p : frame_.map(tool_.shape())) reach = std::max(reach, -p.z - r_);
        bool other = false;
        for (const Layer& layer : layers) {
            const double v = layer.back;
            const auto spans = scan(cut, v + 1e-4);
            if (spans.empty()) continue;
            const bool back = op_.reverse != other;
            towards_ = back;
            if (op_.bothWays) other = !other;
            if (!pocket) {
                const double first = layer.front == v ? spans.back().second : [&] { const auto s = scan(cut, layer.front + 1e-4); return s.empty() ? spans.back().second : s.back().second; }();
                // An edge that leans forward is in front of the nose higher up, so it starts further out.
                const double ahead = lean ? std::min(reach, (b.xMax - v) * std::abs(lean->z) / lean->x) : 0.0;
                const Point start{first + op_.clearance + ahead, layer.front};
                const Point end{spans.front().first, v};
                if (back) {
                    backwards({first + op_.pullOff, layer.front}, end, previous + op_.pullOff, op_.bothWays ? at_.x : b.xMax + op_.clearance, thin);
                    if (!op_.bothWays) rapid({at_.z, b.xMax + op_.clearance});
                    previous = v;
                    continue;
                }
                rapid({std::max(start.z, at_.z), at_.x});
                rapid({at_.z, layer.front});
                rapid(start);
                thin(end, true);
                add(MoveKind::Feed, end + Point{op_.pullOff, op_.pullOff}, op_.feed);
                if (!op_.bothWays) rapid({start.z, at_.x});
            } else if (back) {
                for (const auto& [low, high] : spans) {
                    if (high - low < 1e-3) continue;
                    backwards({high, v}, {low, v}, previous + op_.pullOff, b.xMax + op_.clearance, thin);
                    const Point off = at_ + Point{-op_.pullOff, op_.pullOff};
                    feed(free(at_, off, forbidden_) ? off : at_ + Point{0, op_.pullOff});
                    rapid({at_.z, b.xMax + op_.clearance});
                }
            } else {
                for (auto it = spans.rbegin(); it != spans.rend(); ++it) {
                    const Point start{it->second, v};
                    const Point end{it->first, v};
                    if (start.z - end.z < 1e-3) continue;
                    // Enter along the wall so the insert never cuts below it.
                    Polyline wall = clip(chain(forbidden_), {start.z - 1e-6, kFar, v, previous + op_.pullOff});
                    std::ranges::reverse(wall);
                    const Polyline entry = downWall(std::move(wall), start, previous + op_.pullOff);
                    rapid({at_.z, std::max(at_.x, b.xMax + op_.clearance)});
                    rapid({entry.front().z, at_.x});
                    rapid(entry.front());
                    follow(fit(entry));
                    thin(end, true);
                    const Point off{op_.pullOff, op_.pullOff};
                    feed(free(end, end + off, forbidden_) ? end + off : end + Point{0, op_.pullOff});
                    rapid({at_.z, b.xMax + op_.clearance});
                }
            }
            previous = v;
        }
        towards_ = op_.reverse;
    }
    // Thin layers that roll in and out of the work, and the corners by themselves afterwards.
    void rolled(const Region& cut, const Box& b, const Region& solid) {
        const Window w = centreWindow();
        const Box sb = *bounds(stock_);
        const double left = std::max(w.uEnd, sb.zMin - r_), right = std::min(w.uStart, sb.zMax + r_), top = b.xMax + op_.clearance;
        const double room = b.xMax + 1;
        RollSettings s;
        s.layer = op_.depthOfCut; s.radius = std::max(op_.rollRadius > 0 ? op_.rollRadius : 2.5 * r_, 0.1);
        s.pull = std::max(op_.pullOff, 0.1); s.top = top; s.slim = kSlim; s.right = op_.reverse; s.bothWays = op_.bothWays;
        Region free = subtract(rectangle({left - kSlim, right + kSlim, b.xMin, room}), solid);
        const auto air = [&](double from, double to) { return solid.empty() || intersect(solid, rectangle({from, to, b.xMin + 0.05, kFar})).empty(); };
        // Where the stock ends there is only air, and the tool goes straight out.
        s.openLeft = w.uEnd < sb.zMin - r_ + 0.01 && air(left - 1, left);
        s.openRight = w.uStart > sb.zMax + r_ - 0.01 && air(right, right + 1);
        const auto level = [&](double at, double from, double to) { if (const auto e = bounds(intersect(free, rectangle({at - 0.01, at + 0.01, -kFar, kFar})))) free = subtract(free, rectangle({from, to, -kFar, e->xMin})); };
        if (s.openLeft) level(sb.zMin, -kFar, sb.zMin);
        if (s.openRight) level(sb.zMax, sb.zMax, kFar);
        if (s.layer > 0.5 * r_ + 1e-6) note("The layers are deep for dynamic roughing. It is made for round inserts and layers of 5 to 15 % of their diameter.");
        for (const RollStep& step : rollGroove(intersect(cut, free), free, s)) {
            switch (step.kind) {
            case RollStep::Kind::Rapid: for (const Point p : step.points) rapid(p); break;
            case RollStep::Kind::Ease:
                if (step.points.size() > 1) add(MoveKind::Feed, step.points.front(), op_.feed * 3);
                roll({{at_, step.points.back(), {}, false}}, false, op_.thinChips);
                break;
            case RollStep::Kind::Layer: case RollStep::Kind::Corner:
                towards_ = step.way.back().b.z > step.way.front().a.z;
                beforeCut(step.way);
                roll(step.way, step.kind == RollStep::Kind::Layer, op_.thinChips);
                break;
            case RollStep::Kind::Plunge: // too narrow for a layer
                rapid({at_.z, std::max(at_.x, top)});
                if (const auto rest = bounds(step.rest); rest && rest->xMax - rest->xMin > 1e-3) levels(step.rest, *rest, true);
                break;
            }
        }
        towards_ = op_.reverse;
        rapid({at_.z, std::max(at_.x, top)});
    }
    // The quickest way to where a cut starts: from above, from the front, or from above and the last of it at the feed.
    void reach(Point p, double top) {
        settle();
        rapid({at_.z, std::max(at_.x, top)});
        const Point above{p.z, at_.x}, before{std::max(safe_.z, p.z), p.x};
        if (!meets(above, p)) { rapid(above); return rapid(p); }
        if (!meets(before, p)) { rapid({before.z, at_.x}); rapid(before); return rapid(p); }
        rapid(above);
        double clear = 0, hit = 1;
        while ((hit - clear) * distance(above, p) > 0.05) { const double t = (clear + hit) / 2; (meets(above, lerp(above, p, t)) ? hit : clear) = t; }
        rapid(lerp(above, p, std::max(0.0, clear - op_.clearance / distance(above, p))));
        feed(p);
    }
    // Every layer follows the shape, a little further out than the one after it. The finish pass is the last of them.
    void offsets(const Region& cut, const Box& b, const Region& solid) {
        if (solid.empty()) return levels(cut, b, false); // there is no shape to follow
        const auto around = [&](double off) { return off > 0 ? intersect(grown(solid, off), rectangle({-2 * kFar, kFar, floor_, kFar})) : solid; };
        double low = 0, high = 1;
        const auto covers = [&](double off) { return area(subtract(cut, around(off))) < 1e-3; };
        while (!covers(high) && high < 1000) { low = high; high *= 2; }
        while (high - low > 0.005) { const double m = (low + high) / 2; (covers(m) ? high : low) = m; }
        const int n = std::max(1, static_cast<int>(std::ceil(high / op_.depthOfCut - 1e-3)));
        Window w = centreWindow();
        w.uEnd = std::max(w.uEnd, b.zMin); w.vMin = std::max(w.vMin, b.xMin); w.uStart = std::min(w.uStart, b.zMax + op_.clearance);
        w.vMax = std::min(w.vMax, b.xMax + op_.clearance);
        if (op_.approach == Approach::Inside) w.vMax = std::min(w.vMax, 0.0);
        if (op_.approach == Approach::Outside) w.vMin = std::max(w.vMin, 0.0); // not past the centre on the front face
        const double top = b.xMax + op_.clearance;
        bool other = false;
        // A flat face has no finish pass.
        const auto level = bounds({clip(chain(solid), w)});
        const bool finish = op_.finishPass && level && level->xMax - level->xMin > 1e-3;
        for (int k = n - 1; k >= (finish ? 1 : 0); --k) {
            const double off = high * k / n;
            const Polyline line = clip(chain(around(off)), w);
            if (line.size() < 2) continue;
            settle();
            // Only where there is something to cut, from a little before it to a little after it.
            std::vector<Polyline> pieces;
            for (Polyline& p : clipped({line}, grown(left_, r_ + std::min(op_.clearance, 1.0))))
                if (p.size() > 1 && area(intersect(left_, sweepAlong(p, insert_))) > 0.05) pieces.push_back(std::move(p));
            const bool back = op_.reverse != other;
            if (op_.bothWays) other = !other;
            std::ranges::sort(pieces, [&](const Polyline& p, const Polyline& q) { return back ? p.front().z < q.front().z : p.front().z > q.front().z; });
            towards_ = back;
            for (const Polyline& piece : pieces) {
                Profile way = fit(piece, off);
                if (way.empty()) continue;
                if (way.front().a.z < way.back().b.z - 1e-6 != back && std::abs(way.front().a.z - way.back().b.z) > 1e-6) way = turned(std::move(way));
                if (lasting(way).size() == 1) beforeCut(way); else if (worn() > 0.3 * wornOut()) changeInsert();
                reach(way.front().a, top);
                bool begun = false;
                for (const Profile& part : lasting(way)) {
                    if (std::exchange(begun, true)) changeInsert();
                    if (op_.roundFeed && tool_.insert == "R") roll(part, false, true); else followInPieces(part, forbidden_);
                }
                settle();
                const double d = std::max(op_.pullOff, 0.1), side = back ? -d : d;
                Point away{0, d};
                for (const Point p : {Point{side, d}, Point{0, d}, Point{-side, d}, Point{-side, 0}, Point{side, 0}}) if (!meets(at_, at_ + p) && free(at_, at_ + p, forbidden_)) { away = p; break; }
                feed(at_ + away);
            }
        }
        towards_ = op_.reverse;
        rapid({at_.z, std::max(at_.x, top)});
    }

    void cleanup(const Region& shadowed, const Box& b) {
        Window w = centreWindow();
        w.uEnd = std::max(w.uEnd, b.zMin);
        w.vMin = std::max(w.vMin, b.xMin);
        w.vMax = std::min(w.vMax, b.xMax);
        if (op_.approach == Approach::Inside) w.vMax = std::min(w.vMax, 0.0);
        const Polyline line = clip(chain(shadowed), w);
        if (line.size() < 2) return;
        double lo = kFar, hi = -kFar;
        for (Point p : line) { lo = std::min(lo, p.x); hi = std::max(hi, p.x); }
        if (hi - lo < 1e-3) return;
        cutAlong(fit(line), shadowed, shadowed);
    }

    // Rapid close to the first point from a direction that is free, then feed in.
    void lead(Point start, const Region& solid) {
        const double c = op_.clearance;
        // A cut that runs backwards starts far in, and then the way from the front would already cut along the shape.
        const std::array<Point, 3> ways = op_.reverse ? std::array{Point{0, c}, Point{c, c}, Point{c, 0}} : std::array{Point{c, 0}, Point{c, c}, Point{0, c}};
        for (const Point d : ways)
            if (free(start, start + d, solid)) {
                const Point p = start + d;
                if (d.x == 0.0 || !free(p, {safe_.z, p.x}, solid)) {
                    rapid({at_.z, safe_.x});
                    rapid({p.z, safe_.x});
                } else {
                    rapid({std::max(at_.z, safe_.z), at_.x});
                }
                rapid({at_.z, p.x});
                rapid(p);
                feed(start);
                return;
            }
        path_.warnings.emplace_back("No free lead-in was found; the tool enters straight.");
        rapid({at_.z, safe_.x});
        rapid({start.z, safe_.x});
        feed(start);
    }
    void leave(const Region& solid) {
        const double d = std::max(op_.pullOff, 0.2) * 2.0;
        const Point diagonal = at_ + Point{d, d};
        add(MoveKind::Feed, free(at_, diagonal, solid) ? diagonal : at_ + Point{0, d}, exitFeed());
    }

    // A contour goes from the front corner to the back corner, and not down to the centre line. Between them the shape can be lower than both.
    static Polyline fromCorner(Polyline line, const Region& part, bool front) {
        const Box b = *bounds(part);
        const auto past = [&](double z) { return front ? z - b.zMax : b.zMin - z; }; // 0 at the end face, and less inside the part
        double corner = -kFar;
        for (const auto& path : part) for (const Point p : path) if (past(p.z) > -1e-6) corner = std::max(corner, p.x);
        for (std::size_t i = 1; i < line.size(); ++i) {
            const Point from = line[i - 1], to = line[i];
            if (from.x >= corner || to.x < corner) continue;
            const Point at = lerp(from, to, (corner - from.x) / (to.x - from.x));
            if (past(at.z) < -1e-6) continue; // the wall of a hole in the end face
            line.erase(line.begin(), line.begin() + static_cast<std::ptrdiff_t>(i) - 1);
            line.front() = at;
            break;
        }
        return line;
    }
    [[nodiscard]] Polyline betweenCorners(Polyline line) const {
        line = fromCorner(std::move(line), part_, true);
        std::ranges::reverse(line);
        line = fromCorner(std::move(line), part_, false);
        std::ranges::reverse(line);
        return line;
    }

    // An end marker at the foot of a shoulder ends the cut there; the shoulder is not cut as well.
    void stopAtMarker(Polyline& line) const {
        if (op_.beyondB > 0) return; // the shape itself stops there
        const Point end = frame_.map(op_.markerB);
        const auto [us, vs] = axisStock();
        const double top = end.x + r_ + extra() + vs + 1e-3, near = end.z + r_ + extra() + us + 0.01;
        std::size_t last = line.size();
        while (last > 0 && line[last - 1].x > top && line[last - 1].z < near) --last;
        if (last == 0 || last == line.size()) return;
        const Point a = line[last - 1], b = line[last];
        // A shoulder rises steeper than 45 degrees. A taper, a crown or a neck in front of it is on the way to the marker.
        std::size_t wall = last;
        while (wall < line.size() && line[wall].x - line[wall - 1].x < std::max(1e-6, line[wall - 1].z - line[wall].z)) ++wall;
        // The nose never came down to the marker, or it goes past a taper and over a chamfer that is smaller than itself.
        if (a.x > top || (wall == line.size() && line.back().x < line[line.size() - 2].x - 1e-6)) { line.resize(wall); return; }
        line.resize(last);
        if (const Point q = lerp(a, b, std::clamp((top - 1e-3 - a.x) / (b.x - a.x), 0.0, 1.0)); a.x < top - 1e-3 && distance(a, q) > 1e-3) line.push_back(q);
    }
    // How far up the insert cuts at most along a line, in the stock as it is before the cut.
    [[nodiscard]] double engaged(const Polyline& line) const {
        const Polyline insert = frame_.map(tool_.shape());
        double most = 0;
        const auto look = [&](Point at) {
            Polyline here = insert;
            for (Point& p : here) p = p + at;
            for (const auto& piece : intersect(inflate(normalized({here}), -0.02), stock_)) { const Box b = *bounds({piece}); most = std::max(most, b.xMax - b.xMin); }
        };
        for (std::size_t i = 0; i < line.size(); ++i) {
            look(line[i]);
            if (i > 0) if (const int n = static_cast<int>(distance(line[i - 1], line[i]) / 2.0); n > 0 && n < 500) for (int k = 1; k <= n; ++k) look(lerp(line[i - 1], line[i], static_cast<double>(k) / (n + 1)));
        }
        return most;
    }
    std::expected<void, Error> contour() {
        if (forbidden_.empty()) return std::unexpected("Contour needs a part profile.");
        if (leaning(tool_)) {
            // What such an edge left at a shoulder when it roughed is still there. Closer than that, the whole edge would cut.
            const Region close = forbidden_;
            const auto deepest = [&](double off) {
                standOff_ = off;
                forbidden_ = off > 0 ? blocked(tool_, extra()) : close;
                const auto line = contourLine();
                return line.size() < 2 ? kFar : engaged(line);
            };
            const double now = deepest(0), best = std::min(now, deepest(3.0));
            if (now > best + 0.5) for (const double off : {0.1, 0.2, 0.3, 0.5, 0.75, 1.0, 1.5, 2.0, 3.0}) if (deepest(off) <= best + 0.5) break;
            if (now <= best + 0.5) deepest(0); else path_.notes.emplace_back("The cut stops before the shoulder, because the whole edge of this insert would cut there.");
        }
        const Polyline line = contourLine();
        if (line.size() < 2) return std::unexpected("The machining limits leave no contour to cut.");
        runAlong(fit(line), forbidden_, forbidden_);
        return {};
    }
    [[nodiscard]] Polyline contourLine() const {
        Window w = centreWindow();
        const Box pb = *bounds(part_);
        if (op_.approach == Approach::Face && !op_.limits.xMax) w.uStart = pb.zMax + r_;
        if (op_.limits.zEnd == std::nullopt && op_.approach != Approach::Face) w.uEnd = pb.zMin;
        if (op_.approach == Approach::Inside) w.vMax = std::min(w.vMax, 0.0); // the bottom of a blind hole is done when the nose is at the centre
        if (op_.approach != Approach::Face) {
            Polyline line = clip(w.vMin <= -kFar ? betweenCorners(chain(forbidden_)) : chain(forbidden_), w);
            if (op_.endByMarker) stopAtMarker(line);
            return line;
        }
        // A groove splits the face, and then the part with the markers is the one that is cut.
        const auto [inner, outer] = std::minmax({std::abs(op_.markerA.x), std::abs(op_.markerB.x)});
        const Polyline line = op_.endByMarker && outer > inner + 1e-6 ? clip(chain(forbidden_), w, inner, outer) : clip(chain(forbidden_), w);
        // The cut stops at the hole in the stock, and does not go on through the air to the centre. One that comes from there needs the room.
        if (op_.reverse || op_.limits.xMin) return line;
        if (const auto s = bounds(intersect(stock_, rectangle({0, kFar, -kFar, kFar}))); s && s->zMin > r_) {
            w.uEnd = std::max(w.uEnd, s->zMin);
            if (Polyline shorter = clip(line, w); shorter.size() > 1) return shorter;
        }
        return line;
    }

    // Feeds down to a point that lies in the stock, the shortest way from outside it.
    void sink(Point start, const Region& solid) {
        for (double k = 0; k < 500; k += 0.5)
            for (const Point d : {Point{1, 0}, Point{0, 1}}) {
                const Point p = start + d * k;
                if (strictlyInside(solid, p) || !free(p, p + d * op_.clearance, solid)) continue;
                const Point from = p + d * op_.clearance;
                rapid(d.x > 0 ? Point{from.z, safe_.x} : Point{safe_.z, safe_.x});
                rapid(d.x > 0 ? from : Point{safe_.z, from.x});
                if (d.x > 0 || free({safe_.z, from.x}, from, solid)) { rapid(from); feed(start); return; }
            }
        lead(start, solid);
    }
    void runAlong(const Profile& cut, const Region& solid, const Region& part) {
        rapid(safe_);
        cutAlong(cut, solid, part);
        retreat();
    }
    // An entry or an exit that was asked for. `right`: the tool is to the right of the cut.
    [[nodiscard]] static Profile ownLead(const Lead& lead, const Profile& cut, bool right, bool exit) {
        if (!lead.on) return {};
        const Segment& s = exit ? cut.back() : cut.front();
        const Point at = exit ? s.b : s.a;
        Point along = s.b - s.a;
        if (s.center) { const Point o = at - *s.center; along = s.ccw ? Point{-o.x, o.z} : Point{o.x, -o.z}; }
        return leadPath(lead, at, along, right, exit);
    }
    void checkLead(const Profile& lead, const Region& part, const char* text) { // a little outwards, because it touches the cut
        const Region inner = part.empty() || lead.empty() ? Region{} : inflate(part, -0.005);
        if (std::ranges::any_of(toPolyline(lead, 0.005), [&](Point q) { return strictlyInside(inner, q); })) path_.warnings.emplace_back(text);
    }
    static constexpr const char* kEntryCuts = "The entry cuts into the shape. Change its radius, angle or line.";
    static constexpr const char* kExitCuts = "The exit cuts into the shape. Change its radius, angle or line.";
    // Entry, cut and exit. `solid` is what an entry of its own has to stay clear of, `part` what must not be cut.
    void cutAlong(Profile cut, const Region& solid, const Region& part) {
        // With an entry of its own the cut starts on its first line, not on the way around the corner before it.
        if (op_.reverse) cut = turned(std::move(cut));
        const auto corner = [&](const Segment& s) { return !part.empty() && s.center && s.ccw != op_.reverse && std::abs(s.radius() - r_ - extra()) < 0.005; };
        if (op_.entry.on && cut.size() > 1 && corner(cut.front())) cut.erase(cut.begin());
        if (op_.exit.on && cut.size() > 1 && corner(cut.back())) cut.pop_back();
        // The tool is to the right of the cut here, and to the left when it runs the other way.
        beforeCut(cut);
        const Profile in = ownLead(op_.entry, cut, !op_.reverse, false), out = ownLead(op_.exit, cut, !op_.reverse, true);
        if (in.empty() && part.empty()) sink(cut.front().a, solid);
        else if (in.empty()) lead(cut.front().a, solid);
        else {
            settle();
            const Region all = unite(part, sweep(left_, circle(r_)));
            const Point p = in.front().a;
            if (free({p.z, safe_.x}, p, all)) { rapid({at_.z, std::max(at_.x, safe_.x)}); rapid({p.z, safe_.x}); rapid(p); }
            else if (free({safe_.z, p.x}, p, all)) { rapid({std::max(at_.z, safe_.z), at_.x}); rapid({safe_.z, p.x}); rapid(p); }
            else lead(p, all);
            checkLead(in, part, kEntryCuts);
            follow(in);
        }
        followInPieces(cut, part);
        if (out.empty()) leave(part);
        else {
            checkLead(out, part, kExitCuts);
            follow(out);
        }
    }
    // The nose centre on the shape itself; there is no side to keep clear of.
    std::expected<void, Error> along() {
        Profile way;
        for (Segment s : op_.line) {
            s.a = frame_.map(s.a); s.b = frame_.map(s.b);
            if (s.center) { s.center = frame_.map(*s.center); s.ccw = frame_.mirrors() ? !s.ccw : s.ccw; }
            way.push_back(s);
        }
        if (way.empty()) return std::unexpected("Select the shape to machine.");
        const Window& w = window_;
        const Polyline all = toPolyline(way, kTolerance);
        // Limits that were typed shorten the line; those from the markers are at its ends.
        if (const Box b = *bounds({all}); b.zMin < w.uEnd - 0.02 || b.zMax > w.uStart + 0.02 || b.xMin < w.vMin - 0.02 || b.xMax > w.vMax + 0.02) {
            std::vector<Segment> arcs;
            for (const Segment& s : way) if (s.center) arcs.push_back(s);
            way = fitArcs(clip(all, w), arcs, {}, {}, 0.0025);
            if (way.empty()) return std::unexpected("The machining limits leave no contour to cut.");
        }
        runAlong(way, sweep(stock_, circle(r_)), {});
        path_.notes.emplace_back("The nose centre follows the shape, so the tool cuts its nose radius past it.");
        return {};
    }

    // ---- Grooving. The position is the left nose centre; the insert reaches `span` further to the right.
    [[nodiscard]] double span() const { return tool_.groove() ? tool_.width - 2.0 * r_ : 0.0; }
    struct Column { double low, high; }; // where the insert ends, and where it meets the stock
    struct Section { double left, right; }; // between two walls
    // Rough positions come from an insert that is this much slimmer on each side, so that a groove
    // of the same width as the insert has room for it.
    static constexpr double kSlim = 0.002;

    [[nodiscard]] Window grooveWindow(bool finish) const {
        Window w = window_;
        const auto& start = op_.approach == Approach::Face ? op_.limits.xMax : op_.limits.zStart;
        // A marker is the last point of the shape that is cut; the nose has to reach over it when it finishes.
        const bool over = finish && start && atMarker(*start, false);
        if (start) w.uStart = *start - span() - (over ? 0.0 : r_);
        if (past_ > 0 && op_.endByMarker) { // the walls at the markers are further away
            if (start) w.uStart += past_ - (over ? r_ : 0.0);
            w.uEnd -= past_ - r_;
        }
        const Box sb = *bounds(stock_); // no cuts beside the stock
        w.uEnd = std::max(w.uEnd, sb.zMin - r_);
        w.uStart = std::min(w.uStart, std::max(w.uEnd, sb.zMax + r_ - span()));
        return w;
    }

    std::expected<void, Error> groove() {
        const bool roughing = op_.grooveRough != GrooveRough::None, finishing = !roughing || op_.finishPass;
        if (!roughing && forbidden_.empty()) return std::unexpected("Contour needs a part profile.");
        if ((op_.grooveRough == GrooveRough::Layers || op_.grooveRough == GrooveRough::Turn || op_.grooveRough == GrooveRough::Dynamic) && op_.depthOfCut <= 0) return std::unexpected("The depth of cut must be positive.");
        const Window rough = grooveWindow(false), fine = grooveWindow(true);
        if (rough.uStart < rough.uEnd - kSlim) return std::unexpected("The insert is wider than the groove between the limits. Untick the limits in the process to follow the markers.");
        // Everywhere the end of the insert touches the stock.
        Polyline edge = circle(r_);
        for (const Point p : circle(r_)) edge.push_back(p + Point{span(), 0});
        const Region touch = sweep(stock_, negated(convexHull(std::move(edge))));
        const auto reach = bounds(intersect(touch, rectangle({std::min(rough.uEnd, fine.uEnd) - kSlim, std::max(rough.uStart, fine.uStart) + kSlim, -kFar, kFar})));
        if (!reach) return std::unexpected("There is no material to groove here.");
        const double top = reach->xMax + op_.clearance;
        rapid({safe_.z, std::max(safe_.x, top)});
        const std::size_t none = path_.moves.size();
        const bool nose = r_ > kSlim; // a smaller nose makes the insert slimmer, and a little shorter
        const auto slimmer = [&](double stock) {
            Tool slim = tool_;
            slim.width -= 2.0 * kSlim;
            if (nose) slim.noseRadius -= kSlim;
            Region hard = forbidden_.empty() ? Region{} : blocked(slim, stock);
            if (!nose) for (auto& path : hard) for (Point& p : path) p.z -= kSlim;
            return hard;
        };
        bool sized = op_.grooveStock <= 0; // the roughing has been in grooves of the same width as the insert
        if (roughing) {
            const auto cutWith = [&](double stock) {
                const Region hard = slimmer(stock);
                const Region cut = intersect(subtract(touch, hard), rectangle({rough.uEnd - kSlim, rough.uStart + kSlim, rough.vMin, rough.vMax}));
                const double lift = nose && !hard.empty() ? kSlim : 0.0;
                if (op_.grooveRough == GrooveRough::Dynamic) dynamicGroove(cut, hard, rough, lift, top); else roughGroove(cut, lift, top);
            };
            cutWith(extra() + op_.grooveStock);
            // A groove with no room for the insert and what is left for the finish pass is cut without leaving anything.
            if (op_.grooveStock > 0 && path_.moves.size() <= none) { cutWith(extra()); sized = true; }
        }
        if (finishing && !forbidden_.empty()) {
            const Region skin = intersect(subtract(touch, forbidden_), rectangle({fine.uEnd, std::max(fine.uEnd, fine.uStart), fine.vMin - 1.0, fine.vMax}));
            // Alone it follows the shape between the limits, also where an earlier operation has taken everything.
            const auto b = roughing ? bounds(skin) : reach;
            if (b && (!roughing || area(skin) > 1e-3)) finish(fine, *b, skin, roughing && sized ? Region{} : slimmer(extra()), nose ? kSlim : 0.0, top);
        }
        if (path_.moves.size() <= none) return std::unexpected("There is no material to groove here. Is the insert wider than the groove?");
        rapid({at_.z, std::max(at_.x, top)});
        retreat();
        return {};
    }

    // ---- Roughing. `lift` is how much too low the bottom of `cut` is.
    void roughGroove(const Region& cut, double lift, double top) {
        Region columns; // swapped axes, so scan() gives depth at a position
        for (auto path : cut) {
            for (Point& p : path) p = {p.x, p.z};
            columns.push_back(std::move(path));
        }
        const auto column = [&](double u) -> std::optional<Column> {
            const auto spans = scan(columns, u);
            if (spans.empty() || spans.back().second - spans.front().first - lift < 0.02) return {};
            return Column{spans.front().first + lift, spans.back().second};
        };
        std::vector<double> walls;
        for (const Polyline& p : cut)
            for (std::size_t i = 0; i < p.size(); ++i) {
                const Point a = p[i], b = p[(i + 1) % p.size()];
                if (std::abs(a.z - b.z) < 1e-5 && std::abs(a.x - b.x) > 0.02) walls.push_back(a.z);
            }
        if (const auto b = bounds(cut)) { walls.push_back(b->zMin); walls.push_back(b->zMax); }
        std::ranges::sort(walls);
        std::vector<Section> sections;
        for (std::size_t i = 1; i < walls.size(); ++i)
        {
            const double width = walls[i] - walls[i - 1];
            const auto c = width > 1e-3 ? column((walls[i] + walls[i - 1]) / 2) : std::nullopt;
            // On its way over the corner of a wall the nose dips a little; that is no groove.
            if (c && (width > r_ + 0.005 || c->high - c->low > r_ + 0.02)) sections.push_back({walls[i - 1], walls[i]});
        }
        if (!op_.grooveReverse) std::ranges::reverse(sections);
        for (const Section& raw : sections) {
            Section s{raw.left + kSlim, raw.right - kSlim};
            if (s.right < s.left + 1e-3) s.left = s.right = (raw.left + raw.right) / 2;
            if (op_.grooveRough == GrooveRough::Layers) plungeLayers(s, column, top);
            else if (op_.grooveRough == GrooveRough::Turn) turnLayers(intersect(cut, rectangle({raw.left, raw.right, -kFar, kFar})), lift, top);
            else plunges(s, column, top);
        }
    }
    [[nodiscard]] double grooveStep() const {
        if (op_.stepover > 0) return std::min(op_.stepover, tool_.width);
        return std::max(0.1, std::min(tool_.width * 0.8, std::max(span(), tool_.width * 0.5)));
    }
    static int parts(double length, double step) { return std::max(0, static_cast<int>(std::ceil(length / step - 1e-6))); }

    template <class C> void plunges(const Section& s, const C& column, double top) {
        const double width = s.right - s.left, step = grooveStep();
        const double from = op_.grooveReverse ? s.left : s.right, way = op_.grooveReverse ? 1.0 : -1.0;
        std::vector<std::pair<double, bool>> order; // position, and into solid material
        if (op_.grooveRough == GrooveRough::Centre) {
            const double half = width / 2;
            const int n = parts(half, step);
            order.emplace_back(s.left + half, true);
            for (const double side : {-way, way}) for (int i = 1; i <= n; ++i) order.emplace_back(s.left + half + side * half * i / n, false);
        } else if (op_.grooveRough == GrooveRough::Alternate) {
            const int n = parts(width, 2 * step);
            for (int i = 0; i <= n; ++i) order.emplace_back(n ? from + way * width * i / n : (s.left + s.right) / 2, true);
            for (int i = 0; i < n; ++i) order.emplace_back(from + way * width * (i + 0.5) / n, false);
        } else {
            const int n = parts(width, step);
            for (int i = 0; i <= n; ++i) order.emplace_back(n ? from + way * width * i / n : (s.left + s.right) / 2, i == 0);
        }
        for (const auto& [u, solid] : order) {
            const auto c = column(u);
            if (!c) continue;
            if (solid) checkRange(u, *c);
            rapid({at_.z, std::max(at_.x, top)});
            rapid({u, at_.x});
            rapid({u, c->high + std::min(op_.clearance, 1.0)});
            plunge(*c, solid, top);
            rapid({u, top});
        }
    }
    void plunge(const Column& c, bool solid, double top) {
        const double f = op_.feed * (solid ? op_.firstFeed / 100.0 : 1.0);
        double v = c.high;
        if (op_.peck > 0 && (solid || !op_.peckFirst))
            while (v - op_.peck > c.low + 1e-6) {
                v -= op_.peck;
                add(MoveKind::Feed, {at_.z, v}, f);
                if (op_.peckFull) rapid({at_.z, top});
                rapid({at_.z, v + (op_.peckFull ? std::min(0.5, op_.peck / 2) : op_.peckRetract)});
            }
        add(MoveKind::Feed, {at_.z, c.low}, f);
    }
    // A blade for face grooves is curved: in solid material it only has room within a range of diameters.
    void checkRange(double u, const Column& c) {
        if (op_.approach != Approach::Face || (tool_.faceMin <= 0 && tool_.faceMax <= 0)) return;
        const double outer = u + span() + r_, diameter = 2.0 * outer;
        if (!strictlyInside(stock_, {outer + 0.05, (c.low + c.high) / 2 - r_})) return; // open on the outside
        if (diameter > tool_.faceMin - 0.01 && (tool_.faceMax <= 0 || diameter < tool_.faceMax + 0.01)) return;
        const std::string text = "The first cut is outside the diameter range of the face grooving tool.";
        if (std::ranges::find(path_.warnings, text) == path_.warnings.end()) path_.warnings.push_back(text);
    }

    // The full width is plunged down to one level before the next one.
    template <class C> void plungeLayers(const Section& s, const C& column, double top) {
        const double step = grooveStep(), width = s.right - s.left;
        const int n = parts(width, step);
        struct At { double u; Column c; };
        std::vector<At> all;
        double low = kFar, high = -kFar;
        for (int i = 0; i <= n; ++i) {
            const double u = n ? s.right - width * i / n : (s.left + s.right) / 2;
            if (const auto c = column(u)) { all.push_back({u, *c}); low = std::min(low, c->low); high = std::max(high, c->high); }
        }
        if (all.empty()) return;
        if (op_.grooveReverse) std::ranges::reverse(all);
        checkRange(all.front().u, all.front().c);
        // Round corners leave a ridge between two plunges.
        const double gap = n ? std::max(0.0, width / n - span()) / 2.0 : 0.0;
        const double ridge = r_ - std::sqrt(std::max(0.0, r_ * r_ - gap * gap));
        const int layers = std::max(1, parts(high - low, op_.depthOfCut));
        double before = high;
        std::size_t last = all.size(); // none yet
        for (int k = 1; k <= layers; ++k) {
            const double v = high - (high - low) * k / layers;
            bool first = true;
            for (std::size_t m = 0; m < all.size(); ++m) {
                const std::size_t i = op_.zigzag && k % 2 == 0 ? all.size() - 1 - m : m;
                const Column& c = all[i].c;
                const double end = std::max(v, c.low);
                if (std::min(before, c.high) - end < 1e-6) continue;
                double over = before;
                if (last < all.size()) for (std::size_t j = std::min(i, last); j <= std::max(i, last); ++j) over = std::max(over, all[j].c.low);
                const double clear = last < all.size() ? std::min(top, over + ridge + std::max(op_.pullOff, 0.1)) : top;
                rapid({at_.z, std::max(at_.x, clear)});
                rapid({all[i].u, at_.x});
                rapid({all[i].u, std::min(top, std::max(before, c.low) + ridge + std::max(op_.pullOff, 0.1))});
                add(MoveKind::Feed, {all[i].u, end}, op_.feed * (first ? op_.firstFeed / 100.0 : 1.0));
                first = false;
                last = i;
            }
            before = v;
        }
        rapid({at_.z, top});
    }

    // A plunge at the end of every layer, and then a cut sideways.
    void turnLayers(const Region& cut, double lift, double top) {
        const auto b = bounds(cut);
        if (!b) return;
        const double low = b->xMin + lift, high = b->xMax, pull = std::max(op_.pullOff, 0.1);
        const int layers = std::max(1, parts(high - low, op_.depthOfCut));
        double before = high;
        bool open = false; // the layer above was cut in one piece, so the way across is free
        for (int k = 1; k <= layers; ++k) {
            const double v = high - (high - low) * k / layers;
            auto spans = scan(cut, v - lift + 1e-4);
            const bool right = op_.grooveReverse != (op_.zigzag && k % 2 == 0); // the way of the cut
            if (!right) std::ranges::reverse(spans);
            for (const auto& [a, c] : spans) {
                double from = a + kSlim, to = c - kSlim;
                if (to < from + 1e-3) from = to = (a + c) / 2;
                if (!right) std::swap(from, to);
                if (k == 1) checkRange(from, {low, high});
                rapid({at_.z, open && spans.size() == 1 ? std::max(at_.x, before + pull) : std::max(at_.x, top)});
                rapid({from, at_.x});
                rapid({from, before + (k == 1 ? std::min(op_.clearance, 1.0) : pull)});
                add(MoveKind::Feed, {from, v}, op_.feed * (k == 1 ? op_.firstFeed / 100.0 : 1.0));
                if (std::abs(to - from) > 1e-3) {
                    feed({to, v});
                    // Away from the wall, so that the blade is straight again before it goes down.
                    if (std::abs(to - from) > pull) feed({to + (right ? -pull : pull), v + pull});
                }
            }
            open = spans.size() == 1;
            before = v;
        }
        rapid({at_.z, top});
    }

    // Thin layers first, and then the walls and the corners.
    void dynamicGroove(const Region& cut, const Region& hard, const Window& w, double lift, double top) {
        const auto b = bounds(cut);
        if (!b || b->xMax - b->xMin - lift < 0.02) return;
        const Box sb = *bounds(stock_);
        const Limits& l = op_.limits;
        const bool face = op_.approach == Approach::Face;
        Region room = subtract(rectangle({w.uEnd - kSlim, w.uStart + kSlim, std::max(w.vMin, b->xMin), b->xMax + 1}), hard);
        // Open where the stock ends, without a limit or the part there.
        const auto air = [&](double from, double to) { return hard.empty() || intersect(hard, rectangle({from, to, b->xMin + 0.05, kFar})).empty(); };
        RollSettings s;
        s.layer = op_.depthOfCut; s.radius = std::max(op_.rollRadius > 0 ? op_.rollRadius : 1.25 * tool_.width, 0.1);
        s.pull = std::max(op_.pullOff, 0.1); s.top = top; s.lift = lift; s.slim = kSlim; s.right = op_.grooveReverse; s.bothWays = op_.zigzag;
        s.openLeft = !(face ? l.xMin : l.zEnd) && w.uEnd < sb.zMin - r_ + 0.01 && air(w.uEnd - 1, w.uEnd);
        s.openRight = !(face ? l.xMax : l.zStart) && w.uStart > sb.zMax + r_ - span() - 0.01 && air(w.uStart, w.uStart + 1);
        // The tool goes straight out there, and not down over the edge.
        const auto level = [&](double at, double from, double to) { if (const auto e = bounds(intersect(room, rectangle({at - 0.01, at + 0.01, -kFar, kFar})))) room = subtract(room, rectangle({from, to, -kFar, e->xMin})); };
        if (s.openLeft) level(sb.zMin, -kFar, sb.zMin);
        if (s.openRight) level(sb.zMax - span(), sb.zMax - span(), kFar);
        if (s.layer > r_ + 1e-6) note("The layers are deeper than the nose radius. Dynamic grooving works best with a full radius insert and layers of 10 to 20 % of its width.");
        bool begun = false;
        for (const RollStep& step : rollGroove(intersect(cut, room), room, s)) {
            switch (step.kind) {
            case RollStep::Kind::Rapid:
                if (!begun) { // in front of the work until it is over the groove
                    checkRange(s.right ? b->zMin : b->zMax, {b->xMin, b->xMax});
                    rapid({at_.z, std::max(at_.x, s.top)});
                    rapid({step.points.front().z, at_.x});
                }
                for (const Point p : step.points) rapid(p);
                break;
            case RollStep::Kind::Ease: // through the air first, when there are two
                if (step.points.size() > 1) add(MoveKind::Feed, step.points.front(), op_.feed * 3);
                roll({{at_, step.points.back(), {}, false}}, false, op_.thinChips);
                break;
            case RollStep::Kind::Layer: case RollStep::Kind::Corner: roll(step.way, step.kind == RollStep::Kind::Layer, op_.thinChips); break;
            case RollStep::Kind::Plunge: // too narrow for a layer
                rapid({at_.z, std::max(at_.x, s.top)});
                turnLayers(step.rest, s.lift, s.top);
                break;
            }
            begun = true;
        }
        if (begun) rapid({at_.z, std::max(at_.x, s.top)});
    }
    // One cut, with a feed for every line and arc that keeps the chip as thick as it was asked for.
    void roll(const Profile& way, bool layer, bool thin) {
        settle();
        const Box b = *bounds({toPolyline(way, 0.05)});
        const double reach = r_ + span() + 1;
        const Region around = intersect(left_, rectangle({b.zMin - reach, b.zMax + reach, b.xMin - reach, b.xMax + reach}));
        for (std::size_t i = 0; i < way.size(); ++i) {
            const Segment& s = way[i];
            double most = 0;
            if (thin) for (const double t : {0.03, 0.25, 0.5, 0.75, 0.97}) most = std::max(most, bite(around, pointAt(s, t), directionAt(s, t)));
            const double faster = !thin ? 1 : std::max(1.0, std::floor(std::min(3.0, 1 / std::max(most, 0.1)) * 20 + 1e-6) / 20);
            const bool in = layer && i == 0 && way.size() > 1 && s.center; // the arc into the cut
            add(s.center ? MoveKind::Arc : MoveKind::Feed, s.b, op_.feed * faster * (in ? op_.firstFeed / 100.0 : 1.0), s.center, s.ccw);
        }
    }
    // How thick the chip is where it is thickest, as a part of the feed: 1 when the edge meets the work square on.
    [[nodiscard]] double bite(const Region& work, Point centre, Point way) const {
        const auto inside = [&](Point q) {
            bool in = false;
            for (const Polyline& p : work) for (std::size_t i = 0, k = p.size() - 1; i < p.size(); k = i++)
                if ((p[i].x <= q.x) != (p[k].x <= q.x) && q.z < p[i].z + (q.x - p[i].x) / (p[k].x - p[i].x) * (p[k].z - p[i].z)) in = !in;
            return in;
        };
        double most = 0;
        for (int deg = 180; deg <= 360; deg += 3) {
            const Point out{std::cos(radians(deg)), std::sin(radians(deg))};
            const double k = out.z * way.z + out.x * way.x;
            if (k <= most) continue;
            // A little in front of the edge, which has cut up to where it is.
            for (const double nose : {deg <= 270 ? 0.0 : span(), deg == 270 ? span() / 2 : deg < 270 ? 0.0 : span()}) if (inside(centre + Point{nose, 0} + out * (r_ + 0.03))) { most = k; break; }
        }
        // The straight sides above the noses.
        if (std::abs(way.z) > most) for (const double up : {0.25, 0.5, 1.0}) if (inside(centre + Point{way.z > 0 ? span() + r_ + 0.03 : -r_ - 0.03, up * op_.depthOfCut})) most = std::abs(way.z);
        return most;
    }
    void note(const std::string& text) { if (std::ranges::find(path_.notes, text) == path_.notes.end()) path_.notes.push_back(text); }

    // ---- Finishing
    [[nodiscard]] Polyline finishLine(const Region& hard, Window w) const {
        Polyline line = clip(chain(hard), w);
        // A marker on the bottom itself: a wall may start there, so the edge stops at it.
        if (op_.endByMarker && line.size() > 1) {
            const double bottom = bounds({line})->xMin + 1e-3;
            const auto& start = op_.approach == Approach::Face ? op_.limits.xMax : op_.limits.zStart;
            const auto& end = op_.approach == Approach::Face ? op_.limits.xMin : op_.limits.zEnd;
            if (start && line.front().x < bottom && line.front().z > *start - span() - 1e-3) w.uStart -= r_;
            if (end && line.back().x < bottom && line.back().z < *end + 1e-3) w.uEnd += r_;
            if (w.uStart < w.uEnd) line.clear(); else line = clip(line, w);
        }
        return line;
    }
    // `slim` finds the grooves of the same width as the insert, and `lift` is how much too low that one is.
    void finish(Window w, const Box& around, const Region& skin, const Region& slim, double lift, double top) {
        w.uEnd = std::max(w.uEnd, around.zMin);
        w.uStart = std::min(w.uStart, around.zMax);
        w.vMax = std::min(w.vMax, around.xMax);
        std::vector<Polyline> all;
        if (w.uStart >= w.uEnd) all = valleys(finishLine(forbidden_, w), skin);
        // A surface without a groove has to have something on it.
        std::erase_if(all, [&](const Polyline& p) { const Box b = *bounds({p}); return b.xMax - b.xMin < 0.02 && area(intersect(skin, rectangle({b.zMin, b.zMax, b.xMin, kFar}))) < 1e-3; });
        if (!slim.empty()) {
            w.uStart += kSlim; w.uEnd -= kSlim;
            for (Polyline p : valleys(finishLine(slim, w), skin)) {
                if (!closeUp(p, lift)) continue;
                const Box b = *bounds({p});
                const auto same = [&](const Polyline& q) { const Box o = *bounds({q}); return o.zMin < b.zMax + 0.01 && o.zMax > b.zMin - 0.01; };
                if (b.xMax - b.xMin < 0.02 || std::ranges::any_of(all, [&](const Polyline& q) { return same(q) && bounds({q})->xMin < b.xMin + 0.01; })) continue;
                std::erase_if(all, same); // it only reaches the corners at the top
                all.push_back(std::move(p));
            }
            std::ranges::sort(all, [&](const Polyline& p, const Polyline& q) { return op_.grooveReverse ? p.front().z < q.front().z : p.front().z > q.front().z; });
        }
        for (const Polyline& p : all) finishGroove(p, top);
    }
    // Both walls of a groove as wide as the insert are cut from the same position.
    static bool closeUp(Polyline& p, double lift) {
        const double low = bounds({p})->xMin;
        double left = kFar, right = -kFar;
        for (const Point q : p) if (q.x < low + 1e-5) { left = std::min(left, q.z); right = std::max(right, q.z); }
        if (right - left > 4 * kSlim) return false;
        const double half = (right - left) / 2, middle = left + half;
        Polyline out;
        for (Point q : p) {
            q.z = q.z > middle ? std::max(middle, q.z - half) : std::min(middle, q.z + half);
            q.x += lift;
            if (out.empty() || distance(out.back(), q) > 1e-6) out.push_back(q);
        }
        p = std::move(out);
        return p.size() > 1;
    }
    // One line for every groove, without the surface between them when there is nothing to cut on it.
    [[nodiscard]] std::vector<Polyline> valleys(const Polyline& line, const Region& skin) const {
        std::vector<Polyline> out;
        if (line.size() < 2) return out;
        std::vector<std::size_t> tops{0};
        bool rising = false;
        double low = line[0].x, high = line[0].x;
        std::size_t at = 0;
        for (std::size_t i = 0; i < line.size(); ++i) {
            const double x = line[i].x;
            if (!rising) {
                low = std::min(low, x);
                if (x > low + 0.01) { rising = true; high = x; at = i; }
            } else if (x >= high - 1e-6) {
                high = std::max(high, x);
                at = i;
            } else if (x < high - 0.01) {
                tops.push_back(at);
                rising = false;
                low = x;
            }
        }
        tops.push_back(line.size() - 1);
        const auto idle = [&](Point a, Point b) { return std::abs(a.x - b.x) < 1e-5 && !strictlyInside(skin, lerp(a, b, 0.5) + Point{0, 0.01}); };
        for (std::size_t i = 1; i < tops.size(); ++i) {
            Polyline p(line.begin() + static_cast<std::ptrdiff_t>(tops[i - 1]), line.begin() + static_cast<std::ptrdiff_t>(tops[i]) + 1);
            const Box b = *bounds({p});
            const double bottom = b.xMin;
            // The nose only rolls over the corners of a groove that has no room for the insert.
            if (b.xMax - b.xMin < r_ + 0.01 && b.zMax - b.zMin < 2 * r_ + 0.01 && std::ranges::count_if(p, [&](Point q) { return q.x < bottom + 1e-5; }) < 2) continue;
            while (p.size() > 1 && p[0].x > bottom + 0.01 && idle(p[0], p[1])) p.erase(p.begin());
            while (p.size() > 1 && p.back().x > bottom + 0.01 && idle(p.back(), p[p.size() - 2])) p.pop_back();
            if (p.size() > 1) out.push_back(std::move(p));
        }
        if (op_.grooveReverse) std::ranges::reverse(out);
        return out;
    }
    // The walls are cut downwards, except when all of it is one cut.
    void finishGroove(const Polyline& line, double top) {
        double low = kFar;
        for (Point p : line) low = std::min(low, p.x);
        std::size_t first = line.size(), last = 0;
        for (std::size_t i = 0; i < line.size(); ++i)
            if (line[i].x < low + 1e-5) { first = std::min(first, i); last = i; }
        // `right`: the wall is on the front side, and the tool to the right of the cut. The plunge that makes both walls has no side.
        const auto cut = [&](const Polyline& way, std::optional<bool> right) {
            if (way.size() < 2) return;
            const Profile along = fit(way);
            const Profile in = right ? ownLead(op_.entry, along, *right, false) : Profile{}, out = right ? ownLead(op_.exit, along, *right, true) : Profile{};
            const Point begin = in.empty() ? way.front() : in.front().a;
            rapid({at_.z, std::max(at_.x, top)});
            rapid({begin.z, at_.x});
            rapid({at_.z, std::max(top, begin.x)});
            quickly();
            const std::size_t start = path_.moves.size();
            feed(begin);
            checkLead(in, forbidden_, kEntryCuts);
            checkLead(out, forbidden_, kExitCuts);
            follow(in);
            follow(along);
            follow(out);
            finished_.push_back({start, path_.moves.size(), way.front().z < way.back().z - 1e-9});
            rapid({at_.z, std::max(at_.x, top)});
        };
        if (first > 0 && last + 1 < line.size()) twoWalls_ = true;
        // Open on one side there is only one wall to cut down along.
        const bool oneCut = op_.grooveFinish == GrooveFinish::OneCut;
        if (oneCut || first == 0 || last + 1 == line.size()) {
            const bool back = first == 0 && last + 1 == line.size() ? op_.grooveReverse : oneCut && first > 0 && last + 1 < line.size() ? op_.grooveReverse : first == 0;
            cut(back ? Polyline(line.rbegin(), line.rend()) : line, !back);
            return;
        }
        const Point a = line[first], b = line[last];
        const double flat = a.z - b.z, overlap = std::min(0.3, flat / 4);
        const bool corner = op_.grooveFinish == GrooveFinish::CornerFirst;
        Polyline near(line.begin(), line.begin() + static_cast<std::ptrdiff_t>(first) + 1);
        Polyline far(line.rbegin(), line.rbegin() + static_cast<std::ptrdiff_t>(line.size() - last));
        const bool swapped = corner && op_.grooveReverse;
        if (swapped) std::swap(near, far);
        // The two cuts meet in the middle of the bottom, or just past the corner that is cut first.
        const double left = near.back().z > far.back().z ? 1.0 : -1.0; // from the far wall towards the near one
        const double meet = corner ? far.back().z + left * std::min(flat / 2, std::max(r_, 0.5)) : (a.z + b.z) / 2;
        if (flat > 1e-4) {
            near.push_back({meet - (corner ? left * overlap : 0.0), low});
            far.push_back({meet + (corner ? 0.0 : left * overlap), low});
        }
        const bool same = flat < 1e-6 && near.size() == 2 && far.size() == 2 && std::abs(near[0].z - far[0].z) < 1e-6; // one plunge does both
        if (same) cut(near, {});
        else if (corner) { cut(far, swapped); cut(near, !swapped); } else { cut(near, true); cut(far, false); }
    }
};

std::expected<Toolpath, Error> drill(const Operation& op, const Tool& tool, const Workpiece& work) {
    if (tool.kind != ToolKind::Drill) return std::unexpected("Drilling needs a drill.");
    if (op.depth <= 0) return std::unexpected("The drilling depth must be positive.");
    if (op.peck > 0 && op.peckShort && (op.peckRetract <= 0 || op.peckRetract >= op.peck)) return std::unexpected("The retract between the pecks must be shorter than the peck.");
    const auto sb = bounds(work.stock);
    if (!sb) return std::unexpected("There is no stock left to machine.");
    const double r = tool.diameter / 2.0;
    const double top = op.limits.zStart.value_or(sb->zMax);
    // A centre drill is measured to its tip, another drill to its full diameter.
    const double bottom = top - op.depth - (tool.centre.empty() ? r / std::tan(radians(tool.pointAngle / 2.0)) : 0.0);
    Toolpath t;
    if (!tool.centre.empty() && op.depth > tool.centreProfile().back().z + 1e-6) t.warnings.emplace_back("The centre drill goes deeper than its cone, so the body goes into the work.");
    const auto go = [&t](MoveKind k, double z, double f = 0) { t.moves.push_back({k, {z, 0}, {}, false, f}); };
    go(MoveKind::Rapid, sb->zMax + op.clearance);
    double z = top;
    bool inside = false; // it starts down in a hole
    if (op.drillStart == DrillStart::Depth) {
        if (top - op.startDepth <= bottom + 1e-6) return std::unexpected(kStartsTooDeep);
        z = top - op.startDepth;
        inside = z < std::min(top, sb->zMax);
    } else if (op.drillStart == DrillStart::Hole) {
        // The deepest place the drill can go to without touching anything. It is a little thinner here, so the wall of a hole with its own size is free.
        const Polyline half = cutterProfile(tool);
        const auto free = [&](double at) {
            Polyline p;
            for (const Point q : half) p.push_back({at + q.z, std::max(0.0, q.x - 0.02)});
            const double back = std::max(sb->zMax, p.back().z) + 1;
            p.push_back({back, p.back().x});
            p.push_back({back, 0});
            return area(intersect(work.stock, unite(Region{p}, {}))) < 1e-3;
        };
        double deep = bottom, high = sb->zMax;
        if (free(bottom)) high = bottom;
        while (high - deep > 1e-3) { const double at = (high + deep) / 2; (free(at) ? high : deep) = at; }
        inside = high < sb->zMax - 0.1;
        if (inside) z = high; else t.notes.emplace_back(kNoHoleToStartIn);
    }
    if (inside) go(MoveKind::Rapid, z + op.clearance);
    while (op.peck > 0 && z - op.peck > bottom + 1e-6) {
        z -= op.peck;
        go(MoveKind::Feed, z, op.feed);
        if (op.peckShort) { go(MoveKind::Rapid, z + op.peckRetract); continue; }
        go(MoveKind::Rapid, sb->zMax + op.clearance);
        go(MoveKind::Rapid, z + std::min(0.5, op.peck / 2));
    }
    go(MoveKind::Feed, bottom, op.feed);
    go(MoveKind::Rapid, sb->zMax + op.clearance);
    return t;
}

} // namespace
std::vector<double> threadCuts(const Operation& op) {
    std::vector<double> out;
    const double rough = std::max(op.firstCut, op.threadDepth - op.threadAllowance), full = std::min(rough, op.threadDepth);
    const double least = op.threadCycle ? 0.0 : std::min(op.smallestCut, op.firstCut); // the machine decides in its cycle
    double last = 0;
    for (int n = 1;; ++n) {
        if (n == 500) { if (op.threadCycle) break; return {}; } // it would never get there; in the cycle the machine decides
        double d = op.firstCut * std::sqrt(n);
        if (n > 1) d = std::max(d, last + least);
        if (d >= full - 1e-4) break;
        // What is left after this one would be too thin, so the rest is taken in one cut, or in two halves.
        if (least > 0 && d + least > full + 1e-9) {
            if (full - last > op.firstCut + 1e-9) out.push_back((last + full) / 2);
            break;
        }
        out.push_back(last = d);
    }
    if (op.threadAllowance > 0 && rough < op.threadDepth) out.push_back(rough);
    for (int i = 0; i < std::max(1, op.springPasses); ++i) out.push_back(op.threadDepth);
    return out;
}
double threadRunIn(const Operation& op) {
    return op.threadRunIn > 0 ? op.threadRunIn : std::max(op.clearance, 2.0 * op.pitch * std::max(1, op.threadStarts));
}
namespace {
std::expected<Toolpath, Error> thread(const Operation& op, const Tool& tool, const Workpiece& work) {
    if (!tool.threading()) return std::unexpected("Threading needs a threading tool.");
    if (op.pitch <= 0 || op.threadDepth <= 0 || op.firstCut <= 0) return std::unexpected("Pitch, thread depth and first cut must be positive.");
    if (!op.limits.zStart || !op.limits.zEnd || *op.limits.zStart <= *op.limits.zEnd) return std::unexpected("The thread needs a start Z above its end Z.");
    const bool in = tool.kind == ToolKind::ThreadInside;
    const double s = in ? -1.0 : 1.0;
    const ThreadShape& form = threadShape(op.threadForm);
    const double lead = op.pitch * std::max(1, op.threadStarts);
    const double first = *op.limits.zStart;
    double z1 = *op.limits.zEnd;
    Toolpath t;
    // The crest: the major diameter outside, the hole inside. A taper grows towards the chuck outside.
    const auto crest = [&](double z) { return op.threadDiameter / 2.0 + s * form.taper * (first - z); };
    // An end that follows the shape stops before a shoulder, so the side of the insert goes clear of it.
    if (op.endByMarker && tool.edgeOffset > 0 && !work.part.empty()) {
        const double c = crest(z1) + s * 0.05, far = c + s * tool.edgeLength;
        if (const auto wall = bounds(intersect(work.part, rectangle({z1 - tool.edgeOffset - 0.1, z1 + tool.edgeOffset, std::max(0.0, std::min(c, far)), std::max(c, far)}))); wall && wall->xMax - wall->xMin > 0.01) {
            z1 = wall->zMax + tool.edgeOffset + 0.1;
            if (z1 >= first) return std::unexpected("There is no room for the threading insert before the shoulder.");
            t.notes.emplace_back("The thread ends before the shoulder, so that the insert goes clear.");
        }
    }
    if (std::abs(tool.tipAngle - form.lead - form.trail) > 0.6 || (tool.fullProfile && tool.threadForm != op.threadForm))
        t.warnings.emplace_back("The insert is made for another thread form.");
    if (tool.pitchMax > 0 && (op.pitch < tool.pitchMin - 0.01 || op.pitch > tool.pitchMax + 0.01)) t.warnings.emplace_back("The insert is not made for this pitch.");
    if (tool.toothHeight > 0 && op.threadDepth > tool.toothHeight) t.warnings.emplace_back("The thread is deeper than the tooth of the insert.");

    const double z0 = first + threadRunIn(op);
    if (op.threadRunIn > 0 && op.threadRunIn < lead) t.warnings.emplace_back("The run-in is shorter than one turn, so the pitch can be wrong at the start of the thread.");
    const double clear = in ? std::min(crest(z0), crest(z1)) - op.clearance : std::max(crest(z0), crest(z1)) + op.clearance;
    if (clear <= 0) return std::unexpected("The threading tool does not fit in the hole.");
    const std::vector<double> depths = threadCuts(op);
    if (depths.empty()) return std::unexpected("The first cut is too small for the depth of this thread.");
    const double out = std::clamp(op.threadRunOut * lead, 0.0, (first - z1) * 0.9);
    const double lean = op.flankInfeed ? std::tan(radians(std::max(0.0, form.trail - (op.threadCycle ? 0.0 : op.flankFree)))) : 0.0;
    for (int k = 0; k < std::max(1, op.threadStarts); ++k) {
        for (const double d : depths) {
            // Earlier cuts start further out, so that they follow the back flank of the finished thread.
            const double z = z0 + k * op.pitch + (op.threadDepth - d) * lean;
            const auto at = [&](double q) { return Point{q, crest(q) - s * d}; };
            t.moves.push_back({MoveKind::Rapid, {z, clear}, {}, false, 0});
            t.moves.push_back({MoveKind::Rapid, at(z), {}, false, 0});
            t.moves.push_back({MoveKind::Thread, at(z1 + out), {}, false, lead});
            // The run-out leaves the material at 45 degrees while the thread is still turning.
            if (out > 0) t.moves.push_back({MoveKind::Thread, {z1, at(z1 + out).x + s * out}, {}, false, lead});
            t.moves.push_back({MoveKind::Rapid, {z1, clear}, {}, false, 0});
        }
    }
    t.moves.push_back({MoveKind::Rapid, {z0, clear}, {}, false, 0});
    // Inside a hole the tool has to begin and end in front of the workpiece: a tool change moves Z before X in, and X before Z out.
    if (const auto sb = bounds(work.stock); in && sb) {
        double ahead = 0;
        for (const Polyline& edge : {tool.shape(), tool.body()}) for (const Point p : edge) ahead = std::max(ahead, -p.z);
        const double touching = sb->zMax + ahead + tool.tipOffset().z;
        if (z0 < touching + std::min(op.clearance, 1.0)) {
            const Move front{MoveKind::Rapid, {touching + op.clearance, clear}, {}, false, 0};
            t.moves.insert(t.moves.begin(), front);
            t.moves.push_back(front);
        }
    }
    return t;
}

std::expected<Toolpath, Error> cutOff(const Operation& op, const Tool& tool, const Workpiece& work) {
    if (tool.kind != ToolKind::Groove) return std::unexpected("Cut-off needs an outside grooving tool.");
    if (!op.limits.zEnd) return std::unexpected("Cut-off needs an end Z.");
    const auto sb = bounds(work.stock);
    if (!sb) return std::unexpected("There is no stock left to machine.");
    // The right corner of the insert cuts the finished face at zEnd.
    const double z = *op.limits.zEnd - (tool.otherCorner ? 0.0 : tool.width);
    const double top = sb->xMax + op.clearance;
    if (op.cutOffX >= top) return std::unexpected("The cut-off end diameter is larger than the stock.");
    // The part comes loose at the end, or at the hole: when the blade is through at one place, nothing holds it any more.
    const double face = *op.limits.zEnd;
    double loose = op.cutOffX, past = -kFar;
    for (int k = 0; k < 10; ++k) {
        const double slice = face - tool.width * (k + 1) / 10;
        if (const auto b = bounds(intersect(work.stock, rectangle({slice, slice + tool.width / 10, 0, kFar}))); b && b->xMin > loose + 0.01) { loose = b->xMin; past = loose - 1; }
    }
    // Where the slow part begins, or further in when the spindle does not turn that fast there yet. In the hole there is nothing more to cut.
    const double slow = std::min(sb->xMax, loose + op.slowLast);
    double braked = -kFar;
    if (op.slowLast > 0 && op.slowRpm > 0 && op.slowRpm < (op.css ? op.maxRpm : op.rpm)) braked = op.css ? std::min(slow, op.cuttingSpeed * 1000.0 / (2.0 * std::numbers::pi * op.slowRpm)) : slow;
    Toolpath t;
    double x = top, at = z, rpm = 0;
    const auto go = [&](MoveKind kind, Point to, double feed) {
        if (x <= braked + 1e-9) rpm = op.slowRpm; // and it stays there
        t.moves.push_back({kind, to, {}, false, feed, rpm});
    };
    const auto cutTo = [&](double to) {
        while (x > to) {
            double next = to;
            for (const double stop : {slow, braked, past}) if (stop < x - 1e-9 && stop > next) next = stop;
            go(MoveKind::Feed, {at, next}, x <= slow + 1e-9 && x > past + 1e-9 ? op.feed * op.slowFeed / 100.0 : op.feed);
            x = next;
        }
    };
    const auto cutIn = [&](double to) {
        while (op.peck > 0 && x - op.peck > to) {
            cutTo(x - op.peck);
            go(MoveKind::Rapid, {at, x + 0.2}, 0);
        }
        cutTo(to);
    };
    go(MoveKind::Rapid, {at, top}, 0);
    if (op.edgeBreak > 0) {
        // The edge is broken with the corner of the insert that cuts the face, while the part still is held by the rest of the bar.
        const double c = op.edgeBreak, r = tool.noseRadius;
        const auto edge = bounds(intersect(work.part.empty() ? work.stock : work.part, rectangle({face, face + c, 0, kFar})));
        const auto metal = bounds(intersect(work.stock, rectangle({face - tool.width, face + c, 0, kFar})));
        if (!edge || !metal) return std::unexpected("There is no edge to break at the finished face. Check its Z.");
        const double low = edge->xMax - c - r * (2.0 - std::numbers::sqrt2); // X where the nose goes from the chamfer to the face
        if (low - 0.3 < std::max(op.cutOffX, metal->xMin) + 0.5) return std::unexpected("The chamfer is too large for what holds the part at the cut-off.");
        cutIn(low - 0.3);
        // More than the front edge can take is cut in several passes, so the side of the blade never goes into metal.
        const double high = std::max(0.0, metal->xMax - low), room = std::min(op.clearance, 1.0);
        const int passes = std::max(1, static_cast<int>(std::ceil(high / (0.8 * tool.width) - 1e-9)));
        for (int k = passes - 1; k >= 0; --k) {
            const double end = low + high * k / passes, up = metal->xMax - end + room; // along the chamfer until it is free
            go(MoveKind::Rapid, {at, top}, 0);
            go(MoveKind::Rapid, {at + up, top}, 0);
            go(MoveKind::Rapid, {at + up, end + up}, 0);
            go(MoveKind::Feed, {at, end}, op.feed);
        }
        t.broken = {{{face, edge->xMax - c}, {face + c, edge->xMax}, {face, edge->xMax}}};
        x = low;
    }
    cutIn(op.cutOffX);
    go(MoveKind::Rapid, {z, top}, 0);
    return t;
}

} // namespace

Workpiece makeWorkpiece(const std::vector<Profile>& loops, const Region& stock) {
    Workpiece w;
    for (const Profile& p : loops) {
        Polyline line = toPolyline(p, kTolerance);
        if (line.size() > 1 && distance(line.front(), line.back()) < 1e-6) line.pop_back();
        if (line.size() > 2) w.part.push_back(std::move(line));
        for (const Segment& s : p) if (s.center) w.arcs.push_back(s);
    }
    w.part = normalized(w.part);
    w.stock = stock;
    return w;
}

Region cylinderStock(double len, double dia, double bore, double face, double back) {
    return rectangle({-len - back, face, bore / 2.0, dia / 2.0});
}

Workpiece Workpiece::flipped(double length) const {
    const auto turn = [length](Point p) { return Point{-(p.z + length), p.x}; };
    const auto region = [&](Region r) {
        for (auto& path : r) { for (Point& p : path) p = turn(p); std::ranges::reverse(path); }
        return r;
    };
    Workpiece w{region(part), arcs, region(stock)};
    for (Segment& s : w.arcs) { s.a = turn(s.a); s.b = turn(s.b); s.center = turn(*s.center); s.ccw = !s.ccw; }
    return w;
}

TurnLines turnLines(const Region& part, const std::vector<Segment>& arcs) {
    constexpr double eps = 1e-3;
    const Polyline* body = nullptr;
    for (const Polyline& p : part) if (p.size() > 2 && (!body || area({p}) > area({*body}))) body = &p;
    if (!body) return {};
    const Box b = *bounds({*body});
    const std::size_t n = body->size();
    // The front and the back are divided where they are nearest to the centre.
    const auto innermost = [&](double z) {
        std::size_t best = n;
        for (std::size_t i = 0; i < n; ++i) if (std::abs((*body)[i].z - z) < eps && (best == n || (*body)[i].x < (*body)[best].x)) best = i;
        return best;
    };
    const std::size_t front = innermost(b.zMax), back = innermost(b.zMin);
    const auto walk = [&](std::size_t step) {
        Polyline out;
        for (std::size_t i = front;; i = (i + step) % n) { out.push_back((*body)[i]); if (i == back) return out; }
    };
    Polyline outside = walk(1), inside = walk(n - 1);
    double twice = 0;
    for (std::size_t i = 0; i < n; ++i) { const Point p = (*body)[i], q = (*body)[(i + 1) % n]; twice += p.z * q.x - p.x * q.z; }
    if (twice < 0) std::swap(outside, inside);
    while (outside.size() > 2 && outside[outside.size() - 2].z < b.zMin + eps) outside.pop_back();
    if (const auto axis = std::ranges::find_if(inside, [](Point p) { return p.x < eps; }); axis != inside.end()) inside.erase(axis + 1, inside.end());
    return {fitArcs(outside, arcs, {}, {}, 0.0025), inside.size() > 1 ? fitArcs(inside, arcs, {}, {}, 0.0025) : Profile{}};
}

Profile fitArcs(const Polyline& pts, const std::vector<Segment>& arcs, const std::vector<Point>& corners,
                const std::vector<double>& radii, double tol) {
    struct Candidate { Point c; double r; };
    std::vector<Candidate> candidates;
    for (const Segment& s : arcs) {
        candidates.push_back({*s.center, s.radius()});
        for (double r : radii) {
            candidates.push_back({*s.center, s.radius() + r});
            if (s.radius() > r) candidates.push_back({*s.center, s.radius() - r});
        }
    }
    for (Point c : corners) for (double r : radii) candidates.push_back({c, r});
    std::erase_if(candidates, [](const Candidate& c) { return c.r < 0.01; });

    const auto onCircle = [&](const Candidate& c, Point a, Point b) {
        return std::abs(distance(b, c.c) - c.r) < tol && std::abs(distance(lerp(a, b, 0.5), c.c) - c.r) < tol;
    };
    Profile out;
    for (std::size_t i = 0; i + 1 < pts.size();) {
        std::size_t best = 0;
        Candidate chosen{};
        for (const Candidate& c : candidates) {
            if (std::abs(distance(pts[i], c.c) - c.r) >= tol) continue;
            std::size_t j = i;
            double turned = 0;
            while (j + 1 < pts.size() && onCircle(c, pts[j], pts[j + 1])) {
                turned += 2.0 * std::asin(std::min(1.0, distance(pts[j], pts[j + 1]) / (2.0 * c.r)));
                if (turned > std::numbers::pi * 0.95) break;
                ++j;
            }
            if (j > best && j >= i + 2) { best = j; chosen = c; }
        }
        if (best > 0) {
            const Point a = pts[i] - chosen.c;
            const Point b = pts[i + 1] - chosen.c;
            out.push_back({pts[i], pts[best], chosen.c, a.z * b.x - a.x * b.z > 0});
            i = best;
            continue;
        }
        // Straight run: extend while every point stays on the line.
        std::size_t j = i + 1;
        while (j + 1 < pts.size()) {
            const Point d = pts[j + 1] - pts[i];
            const double len = length(d);
            bool straight = len > 1e-9;
            for (std::size_t k = i + 1; straight && k <= j; ++k) {
                const Point e = pts[k] - pts[i];
                straight = std::abs(d.z * e.x - d.x * e.z) / len < 2e-5 && d.z * e.z + d.x * e.x >= 0;
            }
            if (!straight) break;
            ++j;
        }
        out.push_back({pts[i], pts[j], {}, false});
        i = j;
    }
    return out;
}

std::array<std::vector<Point>, 2> waysOf(const Toolpath& path) {
    const auto& m = path.moves;
    std::array<std::vector<Point>, 2> out;
    std::size_t first = 0, last = m.size();
    while (first < m.size() && m[first].kind == MoveKind::Rapid) ++first;
    while (last > first && m[last - 1].kind == MoveKind::Rapid) --last;
    for (std::size_t i = 0; i + 1 < first || (i < first && first == 1); ++i) out[0].push_back(m[i].to);
    for (std::size_t i = last; i < m.size(); ++i) out[1].push_back(m[i].to);
    return out;
}
std::expected<Toolpath, Error> makeToolpath(const Operation& op, const Tool& tool, const Workpiece& work, const Region& chuck, bool around) {
    if (!usesTool(op.process)) return Toolpath{};
    if (const std::string p = tool.problem(); !p.empty()) return std::unexpected(p);
    if (op.feed <= 0) return std::unexpected("The feed must be positive.");
    if (op.process == Process::Contour && (op.cuts > 1 || op.part) && op.cutStep <= 0) return std::unexpected("The distance between the cuts must be positive.");
    if (op.process == Process::Rough && !tool.groove() && ((op.insertChange == InsertChange::Length && op.insertLength <= 0) || (op.insertChange == InsertChange::Time && op.insertTime <= 0))) return std::unexpected("Give how long one insert is to last.");
    if (op.chipBreak && !tool.groove() && (op.process == Process::Rough || op.process == Process::Contour) && (op.chipLength <= 0 || op.chipRetract <= 0)) return std::unexpected("Give the longest chip and the retract that breaks it.");
    if (op.corners != Corners::Sharp && (op.process == Process::Rough || op.process == Process::Contour) && op.cornerSize <= 0) return std::unexpected("The size of the chamfer or the radius must be positive.");
    if ((op.css && (op.cuttingSpeed <= 0 || op.maxRpm <= 0)) || (!op.css && op.rpm <= 0)) return std::unexpected("The spindle speed must be positive.");
    switch (op.process) {
    case Process::Drill: return drill(op, tool, work);
    case Process::Thread: return thread(op, tool, work);
    case Process::CutOff: return cutOff(op, tool, work);
    default: break;
    }
    if (tool.kind == ToolKind::Drill || tool.threading())
        return std::unexpected("This tool cannot be used for this process.");
    if (op.approach == Approach::Outside && tool.inside()) return std::unexpected("Use an outside tool for outside turning.");
    if (op.approach == Approach::Inside && !tool.inside()) return std::unexpected("Use an inside tool for inside turning.");
    if (tool.facing() && op.approach != Approach::Face) return std::unexpected("A face grooving tool only works on the front face.");
    if (tool.groove() && !tool.facing() && op.approach == Approach::Face && op.process != Process::Contour) return std::unexpected("Use a face grooving tool for the front face.");
    for (const Way* way : {&op.wayIn, &op.wayOut}) if (way->kind == WayKind::Points && way->points.empty()) return std::unexpected(way == &op.wayIn ? "The way in has no points. Add them, or choose another way." : "The way out has no points. Add them, or choose another way.");
    // A contour with a grooving insert has two edges to keep clear of the walls, so a groove is finished like one.
    if (op.process == Process::Contour && tool.groove() && tool.facing() == (op.approach == Approach::Face) && !op.onLine && !op.entry.on && !op.exit.on) {
        Operation finish = op;
        finish.process = Process::Groove;
        finish.grooveRough = GrooveRough::None;
        Planner planner(finish, tool, work, chuck, around);
        planner.inStages(op);
        if (auto path = planner.run(); path && planner.twoWalls()) return path;
        if (op.part == 1) { // the finished size has room, and then the cut before it does not go over the top of the groove instead
            Planner last(finish, tool, work, chuck, around);
            if (const auto path = last.run(); path && last.twoWalls()) return std::unexpected("There is no room in the groove for a cut before the stop. Use less between the cuts.");
        }
    }
    Planner planner(op, tool, work, chuck, around);
    if (op.process == Process::Contour && !op.onLine) planner.inStages(op);
    return planner.run();
}

double mostFeed(const Operation& op, const Tool& tool) {
    // Rules of thumb with room to spare. They are there for a decimal point in the wrong place.
    if (op.process == Process::Drill || op.process == Process::Holes) return tool.kind == ToolKind::Drill ? 0.1 * tool.diameter : 0;
    if (mills(op.process) || !usesTool(op.process) || op.process == Process::Thread) return 0;
    return tool.groove() ? 0.15 * tool.width : std::min(0.8 * std::max(tool.noseRadius, 0.2), 1.2); // a sharp insert also cuts, and a round one is all nose
}
std::vector<std::string> doubts(const Operation& op, const Tool& tool) {
    std::vector<std::string> out;
    if (op.mill.modelChanged) out.emplace_back(atPlaces(op.process) ? "The model was changed or removed after the holes were selected. Open the operation, select the holes, press From the selection, and then Redo." : "The model was changed or removed after the shape was selected. Select it again and press Redo.");
    if (op.offShape) out.emplace_back("The shape was changed or is gone, so a marker is no longer on it. Look at where the cut starts and ends, and press Redo.");
    const double feed = op.process == Process::Holes ? op.mill.feed / std::max(op.rpm, 1.0) : op.feed;
    if (const double most = mostFeed(op, tool); most > 0 && feed > most + 1e-9)
        out.emplace_back(tool.kind == ToolKind::Drill ? "The feed is high for a drill of this diameter. Check that it is typed right." : tool.groove() ? "The feed is high for the width of this insert. Check that it is typed right." : "The feed is high for the nose radius of this insert. Check that it is typed right.");
    if (op.process == Process::Rough && tool.insert == "R" && !tool.groove() && op.roughStyle != RoughStyle::Dynamic && op.depthOfCut > tool.inscribed / 4 + 1e-9) out.emplace_back("The depth of cut is more than a quarter of the diameter of the round insert. The forces get high, and the chips are hard to break.");
    if (op.process == Process::Rough && op.bothWays && !tool.groove() && tool.insert != "R" && 180 - tool.leadAngle - tool.tipAngle < 15) out.emplace_back("This insert has almost no clearance on the way back, so it should not cut both ways. Use a round or a neutral insert.");
    if (op.process == Process::MillContour && tool.milling() && tool.mill.form != MillForm::Chamfer) {
        const std::vector<double> levels = millLevels(op, tool);
        double high = op.mill.finishCut && op.mill.finishWhole ? op.depth + op.mill.above : 0, before = -op.mill.above;
        for (const double z : levels) { high = std::max(high, z - before); before = z; }
        if (op.mill.spiral) high = op.depthOfCut;
        if (high > 3 * tool.diameter + 1e-6) out.emplace_back("The tool touches the wall over more than three times its diameter, so it bends easily. About half the feed is usual there, and a thin cut.");
    }
    if (op.process == Process::Rough && !tool.groove() && tool.edgeLength > 0 && op.depthOfCut > tool.edgeLength * 2 / 3 + 1e-9) out.emplace_back("The depth of cut is more than two thirds of the cutting edge. Check that it is typed right.");
    return out;
}

} // namespace nc
