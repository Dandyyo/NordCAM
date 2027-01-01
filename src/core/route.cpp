#include "core/route.hpp"
#include <algorithm>
#include <array>
#include <limits>
#include <queue>

namespace nc {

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
bool solidHit(const Region& hit) { return !hit.empty() && area(inflate(unite(hit, {}), -0.01)) > 0.005; }
bool wayHits(const Tool& tool, const Polyline& tips, const Region& stock) {
    const Point toCentre = tool.tipOffset() * -1.0;
    Polyline line;
    for (const Point p : tips) line.push_back(p + toCentre);
    Region all;
    for (const Polyline& piece : tool.pieces()) for (Polyline& hull : intersect(stock, sweepAlong(line, piece))) all.push_back(std::move(hull));
    return solidHit(all) || solidHit(holderOverlap(tool.holderShape(), line, stock));
}
bool openInFront(Point tip, const Region& solid) {
    constexpr double kEverywhere = 1e4;
    return !solidHit(intersect(solid, rectangle({tip.z, kEverywhere, tip.x, kEverywhere})));
}

namespace {
constexpr double kSkin = 0.02;  // a tool can touch what it has just cut
constexpr double kTurn = 10.0;  // a corner costs as much as this many millimetres
using Spans = std::vector<std::pair<double, double>>;

// Every place of the tip where a convex piece of the tool is in the region.
Region reached(const Region& r, const Polyline& piece, Point tip) {
    if (r.empty() || piece.empty()) return {};
    Polyline shape;
    for (const Point p : piece) shape.push_back(piece.front() - p);
    Region out = sweep(r, convexHull(std::move(shape)));
    for (Polyline& l : out) for (Point& p : l) p = p + tip - piece.front();
    return out;
}
Region across(Region r) {
    for (Polyline& l : r) { for (Point& p : l) p = {p.x, p.z}; std::ranges::reverse(l); }
    return r;
}
Region mirrored(Region r) {
    for (Polyline& l : r) { for (Point& p : l) p.x = -p.x; std::ranges::reverse(l); }
    return r;
}
// What of a line at this height is inside. Along an edge it is outside.
Spans inside(const Region& r, double height) {
    const Spans a = scan(r, height - 1e-6), b = scan(r, height + 1e-6);
    Spans out;
    for (std::size_t i = 0, k = 0; i < a.size() && k < b.size();) {
        const double low = std::max(a[i].first, b[k].first), high = std::min(a[i].second, b[k].second);
        if (high > low) out.emplace_back(low, high);
        if (a[i].second < b[k].second) ++i; else ++k;
    }
    return out;
}
double overlap(const Spans& s, double low, double high) {
    double sum = 0;
    for (const auto& [a, b] : s) if (b > low && a < high) sum += std::min(b, high) - std::max(a, low);
    return sum;
}
// A way along the axes that is as short as it can be turns only beside the places that stand out.
void corners(const Region& r, std::vector<double>& z, std::vector<double>& x) {
    for (const Polyline& l : r) for (std::size_t i = 0, n = l.size(); i < n; ++i) {
        const Point a = l[(i + n - 1) % n], b = l[i], c = l[(i + 1) % n];
        if ((b.z - a.z) * (c.z - b.z) <= 1e-9) z.push_back(b.z);
        if ((b.x - a.x) * (c.x - b.x) <= 1e-9) x.push_back(b.x);
    }
}
void tidy(std::vector<double>& v) {
    std::ranges::sort(v);
    v.erase(std::unique(v.begin(), v.end(), [](double a, double b) { return b - a < 1e-5; }), v.end());
}
} // namespace

Router::Router(const Tool& tool, const Region& stock, const Region& chuck, double clearance, bool fromFront) : clearance_(std::max(clearance, 0.1)), fromFront_(fromFront), plungesZ_(tool.facing()), plungesX_(tool.groove() && !tool.facing()) {
    const Point tip = tool.tipOffset();
    Region all = simplified(stock, 0.005);
    const auto work = bounds(all);
    for (const Polyline& p : chuck) all.push_back(p);
    solid_ = all = unite(all, {});
    // The far end goes on backwards: a tool from the front does not come around it, and the others do not go in under it.
    if (work) {
        back_ = work->zMin;
        if (const auto end = bounds(intersect(all, rectangle({back_, back_ + 0.05, -1e4, 1e4})))) all = unite(all, rectangle({back_ - 1000, back_ + 0.01, end->xMin, fromFront ? bounds(all)->xMax : end->xMax}));
    }
    const Region both = unite(all, mirrored(all)); // it can reach across the centre line
    Region closed;
    const auto add = [&](const Region& r, const Polyline& piece) { for (Polyline& p : reached(r, piece, tip)) closed.push_back(std::move(p)); };
    for (const Polyline& p : tool.pieces()) add(both, p);
    for (const Polyline& p : tool.holderShape()) add(both, p);
    closed = simplified(unite(closed, {}), 0.002);
    const double c = clearance_;
    // On the surface only to get away from it, or when there is no other way, and best with all of the clearance.
    for (const auto& [by, weight] : {std::pair{-kSkin, 0.0}, {std::min(0.05, c / 16), 200.0}, {c / 16, 100.0}, {c / 4, 50.0}, {c, 8.0}}) {
        Region zone = simplified(inflate(closed, by), 0.002);
        corners(zone, z_, x_);
        if (weight == 0) for (auto* v : {&z_, &x_}) { // where the room is narrow, its middle is best
            tidy(*v);
            for (std::size_t i = 1, n = v->size(); i < n; ++i) if (const double a = (*v)[i - 1], b = (*v)[i]; b - a < c / 2) v->push_back((a + b) / 2);
        }
        for (const Polyline& l : zone) for (const Point p : l) top_ = std::max(top_, p.x);
        zones_.push_back({zone, across(zone), weight});
    }
    top_ += 10;
    tidy(z_);
    tidy(x_);
}

std::optional<Polyline> Router::out(Point from) const {
    auto way = search({}, from);
    if (!way) return {};
    std::ranges::reverse(*way);
    way->erase(way->begin());
    if (way->empty()) way->push_back({from.z, std::max(top_, from.x + 10)}); // straight up
    return way;
}

// Whether it runs along a surface that it touches, for instance back through the cut it has just made. It may only get away
// from the surface.
bool Router::scrapes(const Polyline& way) const {
    double sum = 0;
    for (std::size_t i = 1; i < way.size(); ++i) {
        const Point a = way[i - 1], b = way[i];
        const bool row = std::abs(a.x - b.x) < std::abs(a.z - b.z);
        if (row ? plungesZ_ : plungesX_) continue;
        const Spans in = inside(row ? zones_[1].along : zones_[1].across, row ? a.x : a.z);
        sum += row ? overlap(in, std::min(a.z, b.z), std::max(a.z, b.z)) : overlap(in, std::min(a.x, b.x), std::max(a.x, b.x));
    }
    return sum > 1;
}

std::optional<Polyline> Router::search(std::optional<Point> from, Point to) const {
    std::vector<double> z = z_, x = x_;
    double top = std::max(top_, to.x + 10), front = -1e9;
    if (from) { // beside each other but for the rounding, they are on the same line
        if (std::abs(from->z - to.z) < 1e-4) from->z = to.z;
        if (std::abs(from->x - to.x) < 1e-4) from->x = to.x;
        top = std::max(top, from->x + 10);
    } else if (fromFront_) { // it comes in from the front, clear of everything further out than where it goes
        if (const auto b = bounds(intersect(solid_, rectangle({-1e4, 1e4, to.x, 1e4})))) front = b->zMax;
        z.push_back(std::max(front, to.z) + clearance_);
    }
    const double back = std::min({back_, to.z, from ? from->z : to.z}) - 1e-9;
    std::erase_if(z, [&](double a) { return a < back; });
    // The two places themselves have to stay as they are, and nothing else is as close to them as the rounding.
    const auto keep = [](std::vector<double>& v, std::initializer_list<double> exact) {
        std::erase_if(v, [&](double a) { return std::ranges::any_of(exact, [&](double e) { return std::abs(a - e) < 1e-4; }); });
        v.insert(v.end(), exact);
        tidy(v);
    };
    if (from) { keep(z, {to.z, from->z}); keep(x, {to.x, from->x, top}); } else { keep(z, {to.z}); keep(x, {to.x, top}); }
    const std::size_t nz = z.size(), nx = x.size();
    const auto place = [](const std::vector<double>& v, double a) { return static_cast<std::size_t>(std::ranges::min_element(v, {}, [&](double b) { return std::abs(a - b); }) - v.begin()); };
    // How much each step along the lines costs; less than nothing is closed. Row by row, when they are needed.
    constexpr double kUnknown = -2, kClosed = -1;
    std::vector<double> right(nz * nx, kUnknown), up(nz * nx, kUnknown);
    std::vector<char> rows(nx, 0), columns(nz, 0);
    const auto measure = [&](bool row, std::size_t line) {
        char& known = row ? rows[line] : columns[line];
        if (known) return;
        known = 1;
        const std::vector<double>& v = row ? z : x;
        const double at = row ? x[line] : z[line];
        std::vector<Spans> in;
        for (const Zone& s : zones_) in.push_back(inside(row ? s.along : s.across, at));
        for (std::size_t i = 0; i + 1 < v.size(); ++i) {
            double cost = v[i + 1] - v[i];
            if (overlap(in[0], v[i], v[i + 1]) > 1e-5) cost = kClosed;
            else for (std::size_t k = 1; k < zones_.size(); ++k) cost += zones_[k].weight * overlap(in[k], v[i], v[i + 1]);
            (row ? right[line * nz + i] : up[i * nz + line]) = cost;
        }
    };
    const std::size_t none = std::numeric_limits<std::size_t>::max();
    std::vector<double> best(nz * nx * 2, std::numeric_limits<double>::infinity());
    std::vector<std::size_t> before(nz * nx * 2, none);
    using Entry = std::pair<double, std::size_t>; // the place, and whether it came there along z (0) or x (1)
    std::priority_queue<Entry, std::vector<Entry>, std::greater<>> open;
    const auto reach = [&](std::size_t state, double cost, std::size_t by) {
        if (cost >= best[state] - 1e-9) return;
        best[state] = cost;
        before[state] = by;
        open.emplace(cost, state);
    };
    if (from) {
        const std::size_t at = place(x, from->x) * nz + place(z, from->z);
        reach(2 * at, 0, none);
        reach(2 * at + 1, 0, none);
    } else for (std::size_t i = 0; i < nz; ++i) if (z[i] > front - 1e-9) reach(2 * (place(x, top) * nz + i) + 1, 0, none); // it only comes in along x
    const std::size_t goal = place(x, to.x) * nz + place(z, to.z);
    std::size_t end = none;
    while (!open.empty()) {
        const auto [cost, state] = open.top();
        open.pop();
        if (cost > best[state]) continue;
        const std::size_t at = state / 2, i = at % nz, j = at / nz;
        if (at == goal) { end = state; break; }
        for (const std::size_t way : {std::size_t{0}, std::size_t{1}}) {
            if (way == 0 && !from && j + 1 == nx) continue;
            measure(way == 0, way == 0 ? j : i);
            const double turn = way == state % 2 || before[state] == none ? 0.0 : kTurn;
            const auto step = [&](double length, std::size_t next) { if (length >= 0) reach(2 * next + way, cost + length + turn, state); };
            if (way == 0) {
                if (i + 1 < nz) step(right[at], at + 1);
                if (i > 0) step(right[at - 1], at - 1);
            } else {
                if (j + 1 < nx) step(up[at], at + nz);
                if (j > 0) step(up[at - nz], at - nz);
            }
        }
    }
    if (end == none) return {};
    Polyline way;
    for (std::size_t s = end; s != none; s = before[s]) way.push_back({z[s / 2 % nz], x[s / 2 / nz]});
    std::ranges::reverse(way);
    if (scrapes(way)) return {};
    Polyline out; // only where it turns
    for (std::size_t i = 0; i < way.size(); ++i) {
        if (i > 0 && i + 1 < way.size()) {
            const Point a = way[i - 1], b = way[i + 1];
            if (std::abs(a.z - b.z) < 1e-9 || std::abs(a.x - b.x) < 1e-9) continue;
        }
        out.push_back(way[i]);
    }
    if (out.size() > 1) out.erase(out.begin()); // where it came from
    return out;
}

} // namespace nc
