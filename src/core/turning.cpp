#include "core/turning.hpp"
#include <algorithm>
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

struct Window { double uEnd{-kFar}, uStart{kFar}, vMin{-kFar}, vMax{kFar}; };

Polyline negated(Polyline p) {
    for (Point& q : p) q = q * -1.0;
    return p;
}


// Keep the longest run of the polyline inside the window.
Polyline clip(const Polyline& line, const Window& w) {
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
        if (distance(run.back(), q) > 1e-7) { runLen += distance(run.back(), q); run.push_back(q); }
        if (t1 < 1) flush();
    }
    flush();
    return best;
}

class Planner {
public:
    Planner(const Operation& op, const Tool& tool, const Workpiece& work) : op_(op), tool_(tool), frame_{op.approach} {
        Region part = op.onLine ? Region{} : work.part;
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
        stock_ = frame_.map(stock);
        for (Segment s : work.arcs) {
            s.a = frame_.map(s.a); s.b = frame_.map(s.b); s.center = frame_.map(*s.center);
            arcs_.push_back(s);
        }
        const Point tipWorld = tool.tipOffset();
        tip_ = frame_.map(tipWorld);
        r_ = tool.noseRadius;
        const Limits& l = op.limits;
        switch (op.approach) {
        case Approach::Outside: window_ = {l.zEnd.value_or(-kFar), l.zStart.value_or(kFar), l.xMin.value_or(-kFar), l.xMax.value_or(kFar)}; break;
        case Approach::Inside: window_ = {l.zEnd.value_or(-kFar), l.zStart.value_or(kFar), -l.xMax.value_or(kFar), -l.xMin.value_or(-kFar)}; break;
        case Approach::Face: window_ = {l.xMin.value_or(0.0), l.xMax.value_or(kFar), l.zEnd.value_or(-kFar), l.zStart.value_or(kFar)}; break;
        }
    }

    std::expected<Toolpath, Error> run() {
        if (stock_.empty() || !bounds(stock_)) return std::unexpected("There is no stock left to machine.");
        if (!part_.empty()) {
            // Material hides everything below it for a tool that comes from above.
            const Box pb = *bounds(part_);
            Region down = sweep(part_, {{0, 0}, {0, -kFar}});
            down = intersect(down, rectangle({-kFar, kFar, pb.xMin - 50.0, kFar}));
            forbidden_ = sweep(down, forbiddenShape());
            forbidden_ = intersect(forbidden_, rectangle({-kFar, kFar, pb.xMin - 40.0, kFar}));
            floor_ = pb.xMin - 40.0;
        }
        limitTip();
        const Region window = rectangle({window_.uEnd, kFar, -kFar, kFar});
        const auto sb = bounds(intersect(stock_, window));
        if (!sb) return std::unexpected("The stock is outside the machining limits.");
        safe_ = {sb->zMax + op_.clearance + r_, sb->xMax + op_.clearance + r_};
        if (op_.approach == Approach::Inside && sb->xMax > -tool_.noseRadius)
            return std::unexpected("Inside turning needs a hole. Drill the stock first.");
        if (op_.limits.zStart && op_.approach != Approach::Face && tool_.groove()) safe_.z = std::min(safe_.z, *op_.limits.zStart);

        std::expected<void, Error> done;
        switch (op_.process) {
        case Process::Rough: done = tool_.groove() ? groove() : rough(); break;
        case Process::Contour: done = op_.onLine ? along() : contour(); break;
        case Process::Groove: done = groove(); break;
        default: done = std::unexpected("This process does not use a contour."); break;
        }
        if (!done) return std::unexpected(done.error());
        if (path_.moves.empty()) return std::unexpected("Nothing to cut with these settings.");
        return std::move(path_);
    }

private:
    const Operation& op_;
    const Tool& tool_;
    Frame frame_;
    Region part_, stock_, forbidden_;
    std::vector<Segment> arcs_;
    Point tip_{}, safe_{}, at_{};
    Window window_{};
    double r_{}, floor_{-kFar};
    bool cutting_{false};
    Toolpath path_;

    // The end Z is where the tip of the insert stops; the window is for the nose centre, one radius above it.
    void limitTip() {
        const auto& end = op_.limits.zEnd;
        if (op_.approach != Approach::Face) {
            // A marker is the last point of the shape that is cut; the nose has to reach over it.
            if (end && !op_.endByMarker) window_.uEnd = *end + r_;
            return;
        }
        if (!end && part_.empty()) return;
        // Facing without an end Z stops at the front face of the part.
        const double lowest = end.value_or(part_.empty() ? 0.0 : bounds(part_)->xMax) + r_;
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

    [[nodiscard]] double extra() const { return op_.finishStock; }
    [[nodiscard]] std::pair<double, double> axisStock() const { // canonical u, v
        return op_.approach == Approach::Face ? std::pair{op_.xStock, op_.zStock} : std::pair{op_.zStock, op_.xStock};
    }
    // Positions of the nose centre that would touch the part: part + (-insert).
    [[nodiscard]] Polyline forbiddenShape() const {
        Polyline shape = negated(frame_.map(tool_.shape(extra())));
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
        Move m{kind, frame_.map(to + tip_), {}, frame_.mirrors() ? !ccw : ccw, feed};
        if (center) m.center = frame_.map(*center + tip_);
        path_.moves.push_back(m);
        at_ = to;
        cutting_ = true;
    }
    void rapid(Point p) { add(MoveKind::Rapid, p, 0); }
    void feed(Point p) { add(MoveKind::Feed, p, op_.feed); }
    void follow(const Profile& profile) {
        for (const Segment& s : profile) add(s.center ? MoveKind::Arc : MoveKind::Feed, s.b, op_.feed, s.center, s.ccw);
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
        for (const auto& p : r)
            if (const double a = area({p}); a > best) { best = a; outer = &p; }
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
    [[nodiscard]] Profile fit(const Polyline& line) const {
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
        return fitArcs(line, arcs, corners, {r_ + extra()}, 0.0025);
    }
    [[nodiscard]] Window centreWindow() const { return {window_.uEnd, window_.uStart, window_.vMin, window_.vMax}; }

    // Where the nose touches stock, without touching the part.
    [[nodiscard]] Region removable() const {
        Region m = subtract(sweep(stock_, circle(r_)), forbidden_);
        const Window w = centreWindow();
        return intersect(m, rectangle({w.uEnd, w.uStart, w.vMin, w.vMax}));
    }

    std::expected<void, Error> rough() {
        if (op_.depthOfCut <= 0) return std::unexpected("The depth of cut must be positive.");
        const Region open = removable();
        const Region shadowed = forbidden_.empty() ? Region{} : sweep(forbidden_, {{0, 0}, {-2 * kFar, 0}});
        const Region direct = subtract(open, shadowed);
        rapid(safe_);
        if (const auto b = bounds(direct); b && b->xMax - b->xMin > 1e-3) {
            levels(direct, *b, false);
            if (op_.finishPass) cleanup(shadowed, *b);
        }
        if (op_.undercuts && !shadowed.empty()) {
            for (const auto& pocket : intersect(open, shadowed)) {
                const Region one{pocket};
                const auto b = bounds(one);
                if (area(one) < 0.05 || !b) continue;
                retreat();
                levels(one, *b, true);
            }
        }
        if (path_.moves.size() < 2) return std::unexpected("There is no material to rough here.");
        retreat();
        return {};
    }

    void levels(const Region& cut, const Box& b, bool pocket) {
        const double depth = b.xMax - b.xMin;
        // Nose contact starts one radius above the stock surface.
        const int n = std::max(1, static_cast<int>(std::ceil(depth / op_.depthOfCut - 1e-9)));
        double previous = b.xMax;
        for (int k = 1; k <= n; ++k) {
            const double v = b.xMax - depth * k / n;
            const auto spans = scan(cut, v + 1e-4);
            if (spans.empty()) continue;
            if (!pocket) {
                const Point start{spans.back().second + op_.clearance, v};
                const Point end{spans.front().first, v};
                rapid({std::max(start.z, at_.z), at_.x});
                rapid({at_.z, v});
                rapid(start);
                feed(end);
                add(MoveKind::Feed, end + Point{op_.pullOff, op_.pullOff}, op_.feed);
                rapid({start.z, at_.x});
            } else {
                for (auto it = spans.rbegin(); it != spans.rend(); ++it) {
                    const Point start{it->second, v};
                    const Point end{it->first, v};
                    if (start.z - end.z < 1e-3) continue;
                    // Enter along the wall so the insert never cuts below it.
                    const Polyline wall = clip(chain(forbidden_), {start.z - 1e-6, kFar, v, previous + op_.pullOff});
                    Polyline entry;
                    if (wall.size() > 1 && distance(wall.back(), start) < 0.01) entry = wall;
                    else entry = {start + Point{0, previous - v + op_.pullOff}, start};
                    rapid({at_.z, std::max(at_.x, b.xMax + op_.clearance)});
                    rapid({entry.front().z, at_.x});
                    rapid(entry.front());
                    follow(fit(entry));
                    feed(end);
                    const Point off{op_.pullOff, op_.pullOff};
                    feed(free(end, end + off, forbidden_) ? end + off : end + Point{0, op_.pullOff});
                    rapid({at_.z, b.xMax + op_.clearance});
                }
            }
            previous = v;
        }
    }

    void cleanup(const Region& shadowed, const Box& b) {
        Window w = centreWindow();
        w.uEnd = std::max(w.uEnd, b.zMin);
        w.vMin = std::max(w.vMin, b.xMin);
        w.vMax = std::min(w.vMax, b.xMax);
        const Polyline line = clip(chain(shadowed), w);
        if (line.size() < 2) return;
        double lo = kFar, hi = -kFar;
        for (Point p : line) { lo = std::min(lo, p.x); hi = std::max(hi, p.x); }
        if (hi - lo < 1e-3) return;
        lead(line.front(), shadowed);
        follow(fit(line));
        leave(shadowed);
    }

    // Rapid close to the first point from a direction that is free, then feed in.
    void lead(Point start, const Region& solid) {
        const double c = op_.clearance;
        for (const Point d : {Point{c, 0}, Point{c, c}, Point{0, c}})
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
        line.resize(last);
        if (const Point q = lerp(a, b, std::clamp((top - 1e-3 - a.x) / (b.x - a.x), 0.0, 1.0)); a.x < top - 1e-3 && distance(a, q) > 1e-3) line.push_back(q);
    }
    std::expected<void, Error> contour() {
        if (forbidden_.empty()) return std::unexpected("Contour needs a part profile.");
        Window w = centreWindow();
        const Box pb = *bounds(part_);
        if (op_.approach == Approach::Face) {
            if (!op_.limits.xMax) w.uStart = pb.zMax + r_;
        } else if (w.vMin <= -kFar) {
            // Start at the front corner, not down at the centre line.
            double corner = -kFar;
            for (const auto& path : part_)
                for (Point p : path)
                    if (p.z > pb.zMax - 1e-6) corner = std::max(corner, p.x);
            w.vMin = corner;
        }
        if (op_.limits.zEnd == std::nullopt && op_.approach != Approach::Face) w.uEnd = pb.zMin;
        Polyline line = clip(chain(forbidden_), w);
        if (op_.endByMarker && op_.approach != Approach::Face) stopAtMarker(line);
        if (line.size() < 2) return std::unexpected("The machining limits leave no contour to cut.");
        runAlong(fit(line), forbidden_, forbidden_);
        return {};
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
    // Entry, cut and exit. `solid` is what an entry of its own has to stay clear of, `part` what must not be cut.
    void runAlong(Profile cut, const Region& solid, const Region& part) {
        // With an entry of its own the cut starts on its first line, not on the way around the corner before it.
        const auto corner = [&](const Segment& s) { return !part.empty() && s.center && s.ccw && std::abs(s.radius() - r_ - extra()) < 0.005; };
        if (op_.entry.on && cut.size() > 1 && corner(cut.front())) cut.erase(cut.begin());
        if (op_.exit.on && cut.size() > 1 && corner(cut.back())) cut.pop_back();
        const auto direction = [](const Segment& s, Point p) { // of the cut, at one of its ends
            if (!s.center) return s.b - s.a;
            const Point o = p - *s.center;
            return s.ccw ? Point{-o.x, o.z} : Point{o.x, -o.z};
        };
        // The tool is always to the right of the cut here.
        const Profile in = op_.entry.on ? leadPath(op_.entry, cut.front().a, direction(cut.front(), cut.front().a), true, false) : Profile{};
        const Profile out = op_.exit.on ? leadPath(op_.exit, cut.back().b, direction(cut.back(), cut.back().b), true, true) : Profile{};
        const auto hits = [&](const Profile& p) { // a little outwards, because it touches the cut
            const Region inner = part.empty() ? Region{} : inflate(part, -0.005);
            return std::ranges::any_of(toPolyline(p, 0.005), [&](Point q) { return strictlyInside(inner, q); });
        };
        rapid(safe_);
        if (in.empty() && part.empty()) sink(cut.front().a, solid);
        else if (in.empty()) lead(cut.front().a, solid);
        else {
            const Region all = unite(part, sweep(stock_, circle(r_)));
            const Point p = in.front().a;
            if (free({p.z, safe_.x}, p, all)) { rapid({p.z, safe_.x}); rapid(p); }
            else if (free({safe_.z, p.x}, p, all)) { rapid({safe_.z, p.x}); rapid(p); }
            else lead(p, all);
            if (hits(in)) path_.warnings.emplace_back("The entry cuts into the shape. Change its radius, angle or line.");
            follow(in);
        }
        follow(cut);
        if (out.empty()) leave(part);
        else {
            if (hits(out)) path_.warnings.emplace_back("The exit cuts into the shape. Change its radius, angle or line.");
            follow(out);
        }
        retreat();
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

    std::expected<void, Error> groove() {
        const Region cut = removable();
        const auto b = bounds(cut);
        if (!b || area(cut) < 1e-3) return std::unexpected("There is no material to groove here.");
        const double span = tool_.width - 2.0 * r_;
        const double step = std::max(0.1, std::min(tool_.width * 0.8, std::max(span, tool_.width * 0.5)));
        // The left nose centre stays inside the window by the insert width.
        const double right = std::max(b->zMin, b->zMax - span);
        const double left = b->zMin;
        const int n = std::max(0, static_cast<int>(std::ceil((right - left) / step - 1e-9)));
        const double top = b->xMax + op_.clearance;
        rapid({safe_.z, std::max(safe_.x, top)});
        Region columns; // swapped axes, so scan() gives depth at a z position
        for (auto path : cut) {
            for (Point& p : path) p = {p.x, p.z};
            columns.push_back(std::move(path));
        }
        for (int i = 0; i <= n; ++i) {
            const double u = n == 0 ? left : right - (right - left) * i / n;
            const double probe = std::clamp(u, left + 1e-4, std::max(left + 1e-4, b->zMax - 1e-4));
            const auto spans = scan(columns, probe);
            if (spans.empty()) continue;
            rapid({u, at_.x});
            rapid({u, spans.back().second + std::min(op_.clearance, 1.0)});
            plunge(spans.front().first);
            rapid({u, top});
        }
        if (op_.finishPass && !forbidden_.empty()) {
            Window w = centreWindow();
            w.uEnd = std::max(w.uEnd, b->zMin);
            w.uStart = std::min(w.uStart, b->zMax);
            w.vMax = std::min(w.vMax, b->xMax);
            const Polyline line = clip(chain(forbidden_), w);
            if (line.size() > 1) finishGroove(line, top);
        }
        if (path_.moves.size() < 3) return std::unexpected("There is no material to groove here.");
        retreat();
        return {};
    }
    void plunge(double bottom) {
        if (op_.peck > 0)
            while (at_.x - bottom > op_.peck) {
                feed({at_.z, at_.x - op_.peck});
                const Point here = at_;
                rapid(here + Point{0, 0.2});
            }
        feed({at_.z, bottom});
    }
    // Both walls are cut downwards and meet in the middle of the bottom.
    void finishGroove(const Polyline& line, double top) {
        double low = kFar;
        for (Point p : line) low = std::min(low, p.x);
        std::size_t first = line.size(), last = 0;
        for (std::size_t i = 0; i < line.size(); ++i)
            if (line[i].x < low + 1e-5) { first = std::min(first, i); last = i; }
        const Point middle = lerp(line[first], line[last], 0.5);
        Polyline a(line.begin(), line.begin() + static_cast<std::ptrdiff_t>(first) + 1);
        Polyline b(line.rbegin(), line.rbegin() + static_cast<std::ptrdiff_t>(line.size() - last));
        a.push_back(middle);
        b.push_back(middle);
        for (const Polyline& side : {a, b}) {
            rapid({at_.z, top});
            rapid({side.front().z, top});
            feed(side.front());
            follow(fit(side));
            rapid({at_.z, top});
        }
    }
};

std::expected<Toolpath, Error> drill(const Operation& op, const Tool& tool, const Workpiece& work) {
    if (tool.kind != ToolKind::Drill) return std::unexpected("Drilling needs a drill.");
    if (op.depth <= 0) return std::unexpected("The drilling depth must be positive.");
    const auto sb = bounds(work.stock);
    if (!sb) return std::unexpected("There is no stock left to machine.");
    const double r = tool.diameter / 2.0;
    const double top = op.limits.zStart.value_or(sb->zMax);
    const double bottom = top - op.depth - r / std::tan(radians(tool.pointAngle / 2.0)); // full diameter at depth
    Toolpath t;
    const auto go = [&t](MoveKind k, double z, double f = 0) { t.moves.push_back({k, {z, 0}, {}, false, f}); };
    go(MoveKind::Rapid, sb->zMax + op.clearance);
    double z = top;
    while (op.peck > 0 && z - op.peck > bottom + 1e-6) {
        z -= op.peck;
        go(MoveKind::Feed, z, op.feed);
        go(MoveKind::Rapid, sb->zMax + op.clearance);
        go(MoveKind::Rapid, z + std::min(0.5, op.peck / 2));
    }
    go(MoveKind::Feed, bottom, op.feed);
    go(MoveKind::Rapid, sb->zMax + op.clearance);
    return t;
}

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

    const double z0 = first + std::max(op.clearance, 2.0 * lead);
    const double clear = in ? std::min(crest(z0), crest(z1)) - op.clearance : std::max(crest(z0), crest(z1)) + op.clearance;
    if (clear <= 0) return std::unexpected("The threading tool does not fit in the hole.");
    const double rough = std::max(op.firstCut, op.threadDepth - op.threadAllowance);
    std::vector<double> depths;
    for (int n = 1; n < 500; ++n) {
        const double d = op.firstCut * std::sqrt(n);
        if (d >= std::min(rough, op.threadDepth)) break;
        depths.push_back(d);
    }
    if (op.threadAllowance > 0 && rough < op.threadDepth) depths.push_back(rough);
    for (int i = 0; i < std::max(1, op.springPasses); ++i) depths.push_back(op.threadDepth);
    const double out = std::clamp(op.threadRunOut * lead, 0.0, (first - z1) * 0.9);
    const double lean = op.flankInfeed ? std::tan(radians(form.trail)) : 0.0;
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
    return t;
}

std::expected<Toolpath, Error> cutOff(const Operation& op, const Tool& tool, const Workpiece& work) {
    if (tool.kind != ToolKind::Groove) return std::unexpected("Cut-off needs an outside grooving tool.");
    if (!op.limits.zEnd) return std::unexpected("Cut-off needs an end Z.");
    const auto sb = bounds(work.stock);
    if (!sb) return std::unexpected("There is no stock left to machine.");
    // The right corner of the insert cuts the finished face at zEnd.
    const double z = *op.limits.zEnd - tool.width;
    const double top = sb->xMax + op.clearance;
    if (op.cutOffX >= top) return std::unexpected("The cut-off end diameter is larger than the stock.");
    Toolpath t;
    t.moves.push_back({MoveKind::Rapid, {z, top}, {}, false, 0});
    double x = top;
    while (op.peck > 0 && x - op.peck > op.cutOffX) {
        x -= op.peck;
        t.moves.push_back({MoveKind::Feed, {z, x}, {}, false, op.feed});
        t.moves.push_back({MoveKind::Rapid, {z, x + 0.2}, {}, false, 0});
    }
    const double slow = std::min(sb->xMax, op.cutOffX + 4.0);
    if (slow < x) t.moves.push_back({MoveKind::Feed, {z, slow}, {}, false, op.feed});
    t.moves.push_back({MoveKind::Feed, {z, op.cutOffX}, {}, false, op.feed * 0.5});
    t.moves.push_back({MoveKind::Rapid, {z, top}, {}, false, 0});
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

std::expected<Toolpath, Error> makeToolpath(const Operation& op, const Tool& tool, const Workpiece& work) {
    if (op.process == Process::Code) return Toolpath{};
    if (const std::string p = tool.problem(); !p.empty()) return std::unexpected(p);
    if (op.feed <= 0) return std::unexpected("The feed must be positive.");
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
    return Planner(op, tool, work).run();
}

} // namespace nc
