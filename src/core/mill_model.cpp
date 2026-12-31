#include "core/mill_model.hpp"

namespace nc::clearing {

Standing::Standing(const Operation& op, const Tool& tool, const Reach& stock, const Machine& machine, const Box& over)
    : mill_(&op.mill), stock_(&stock), turns_(machine.turns()), nose_(Nose::of(tool)) {
    if (!stock.solid || stock.solid->empty()) return;
    known_ = true;
    grid_ = Grid::over(over, std::clamp(stock.solid->step() / 2, 0.15, 1.0));
    for (const double angle : placeAngles(op.mill)) {
        const std::vector<double> one = stockTop(*stock.solid, placeFrame(op.mill, angle, machine), grid_);
        if (top_.empty()) top_ = one; else for (std::size_t i = 0; i < one.size(); ++i) top_[i] = std::max(top_[i], one[i]);
    }
}
double Standing::wide(double up) const {
    if (nose_.corner <= 0 && nose_.slope >= 90) return nose_.radius;
    double lo = nose_.flat, hi = nose_.radius;
    if (nose_.rise(hi) <= up + 1e-9) return hi;
    for (int i = 0; i < 30; ++i) { const double mid = (lo + hi) / 2; (nose_.rise(mid) <= up + 1e-9 ? lo : hi) = mid; }
    return lo;
}
Region Standing::at(double z) const {
    Region out = stockOutline(*stock_, *mill_, z, turns_);
    if (known_) out = intersect(out, standing(grid_, top_, z + 0.01, grid_.step / 2));
    for (const Cut& c : cuts_) if (c.z <= z + 1e-6) if (const double r = wide(z - c.z); r > 1e-6) out = subtract(out, c.lines.empty() ? grown(c.centres, r) : strip(c.lines, r));
    return simplified(out, 0.001);
}
double Standing::over(Point p) const {
    double out = known_ ? kNothing : nc::highest(*stock_, *mill_);
    if (known_) {
        const double r = nose_.radius + grid_.step;
        const int i0 = static_cast<int>(std::floor((p.z - r - grid_.x0) / grid_.step)), i1 = static_cast<int>(std::ceil((p.z + r - grid_.x0) / grid_.step));
        const int j0 = static_cast<int>(std::floor((p.x - r - grid_.y0) / grid_.step)), j1 = static_cast<int>(std::ceil((p.x + r - grid_.y0) / grid_.step));
        for (int j = std::max(0, j0); j <= std::min(grid_.ny - 1, j1); ++j) for (int i = std::max(0, i0); i <= std::min(grid_.nx - 1, i1); ++i) if (distance(grid_.at(i, j), p) <= r) out = std::max(out, top_[grid_.index(i, j)]);
    }
    for (const Cut& c : cuts_) if (c.z < out && c.lines.empty() && strictlyInside(c.centres, p)) out = c.z;
    return out;
}
double Standing::highest(const Region& in) const {
    if (!known_) return nc::highest(*stock_, *mill_);
    const std::vector<char> on = nodesIn(in, grid_);
    double out = kNothing;
    for (std::size_t i = 0; i < on.size(); ++i) if (on[i]) out = std::max(out, top_[i]);
    return out;
}
std::optional<Region> Standing::reach(double least) const {
    if (!known_) return std::nullopt;
    return grown(standing(grid_, top_, kNothing / 2, 0), nose_.radius - least - grid_.step / 2); // the border lies half a step outside the nodes
}
void Standing::cut(const Region& centres, double z) { if (!centres.empty()) cuts_.push_back({z, centres, {}}); }
void Standing::follow(const std::vector<Polyline>& lines, double z) { if (!lines.empty()) cuts_.push_back({z, {}, lines}); }

Reachable::Reachable(const Operation& op, const Tool& tool, const Reach& stock, const Machine& machine, const Box& over, std::optional<Region> border)
    : floor_(op.mill.floorStock), limit_(std::move(border)) {
    const Milling& m = op.mill;
    const Nose nose = Nose::of(tool).wider(op.finishStock);
    const std::vector<double> angles = placeAngles(m);
    const Frame first = placeFrame(m, angles.front(), machine);
    const Relief chosen(*stock.model, first, {}, m.faces);
    if (!chosen.bounds()) return;
    found_ = true;
    bottom_ = chosen.bottom();
    top_ = chosen.top();
    flats_ = chosen.flats(0.5);
    Box b = over;
    if (!m.faces.empty()) { // as far as the tool reaches from them, and in front of walls all the way out through the stock
        std::vector<Polyline> walls;
        Region front;
        const double out = std::max(over.zMax - over.zMin, over.xMax - over.xMin);
        for (std::size_t i = 0; i < stock.model->triangles.size(); ++i) if (std::ranges::find(m.faces, stock.model->faces[i]) != m.faces.end()) {
            const auto at = [&](int k) { return first.local(stock.model->nodes[static_cast<std::size_t>(stock.model->triangles[i][static_cast<std::size_t>(k)])]); };
            const Point3 u = at(0), v = at(1), w = at(2), n = cross(v - u, w - u);
            if (std::abs(n.z) >= std::sin(radians(5)) * length(n)) continue;
            walls.push_back({{u.x, u.y}, {v.x, v.y}, {w.x, w.y}, {u.x, u.y}});
            const Point way = Point{n.x, n.y} * (out / std::hypot(n.x, n.y)), along{-way.x, way.z};
            std::array<Point, 3> q{{{u.x, u.y}, {v.x, v.y}, {w.x, w.y}}};
            const auto [lo, hi] = std::ranges::minmax(q, {}, [&](Point p) { return p.z * along.z + p.x * along.x; });
            Polyline swept{lo, lo + way, hi + way, hi};
            if (const double s = area({swept}); std::abs(s) < 1e-6) continue; else if (s < 0) std::ranges::reverse(swept);
            front.push_back(std::move(swept));
        }
        const Region own = grown(chosen.shadow(), nose.radius);
        asked_ = grown(chosen.shadow(), 0.1);
        Region near_ = own;
        if (!walls.empty()) {
            front = simplified(unite(front, {}), 0.002);
            asked_ = unite(*asked_, grown(front, 0.1));
            near_ = unite(near_, unite(grown(front, nose.radius), strip(walls, 2 * nose.radius)));
            beside_ = unite(own, strip(walls, 2 * nose.radius));
        }
        limit_ = limit_ ? intersect(*limit_, near_) : near_;
    }
    if (limit_) if (const auto k = bounds(*limit_)) b = {std::max(b.zMin, k->zMin), std::min(b.zMax, k->zMax), std::max(b.xMin, k->xMin), std::min(b.xMax, k->xMax)};
    grid_ = Grid::over(b, std::clamp(0.05 * nose.radius, 0.2, 1.0));
    for (const double angle : angles) {
        Relief r(*stock.model, placeFrame(m, angle, machine), nose);
        std::vector<double> h = r.heights(grid_);
        places_.push_back({std::move(r), std::move(h)});
    }
}
Region Reachable::at(double z) const {
    std::optional<Region> out;
    for (const Place& p : places_) {
        const Region one = p.relief.free(grid_, p.heights, z - floor_);
        out = out ? intersect(*out, one) : one;
    }
    if (!out) return {};
    if (!limit_) return std::move(*out);
    Region in = intersect(*out, *limit_);
    if (beside_.empty()) return in;
    Region reached; // not what is behind something else in front of a wall
    for (Region& one : components(in)) if (!intersect(one, beside_).empty()) reached.insert(reached.end(), one.begin(), one.end());
    return reached;
}
std::optional<double> Reachable::lowest(const Standing& stock, double least) const {
    std::optional<double> out;
    const std::vector<char> in = limit_ ? nodesIn(*limit_, grid_) : std::vector<char>(grid_.size(), 1);
    const std::optional<Region> under = stock.reach(least);
    const std::vector<char> on = under ? nodesIn(*under, grid_) : std::vector<char>(grid_.size(), 1);
    for (int j = 0; j < grid_.ny; ++j) for (int i = 0; i < grid_.nx; ++i) {
        const std::size_t k = grid_.index(i, j);
        if (!in[k] || !on[k]) continue;
        double z = bottom_;
        for (const Place& p : places_) z = std::max(z, p.heights[k]);
        z += floor_;
        if (!out || z < *out) out = z;
    }
    return out;
}

std::vector<double> deepCuts(double top, double bottom, double most, const std::vector<double>& flats) {
    std::vector<double> out;
    const int n = std::max(1, static_cast<int>(std::ceil((top - bottom) / most - 1e-6)));
    double z = top;
    for (int left = n - 1; left > 0; --left) {
        const double lowest = z - most, highest = std::min(z - 0.2 * most, bottom + left * most); // the rest has to be enough for the others
        double next = z - (z - bottom) / (left + 1), found = 1e18;
        for (const double f : flats) if (f > lowest - 1e-6 && f < highest + 1e-6 && f > bottom + 1e-3) found = std::min(found, f);
        if (found < 1e17) next = found;
        out.push_back(z = next);
    }
    out.push_back(bottom);
    return out;
}
std::vector<double> heightsUp(double deep, double above, const std::vector<double>& flats, double step) {
    std::vector<double> up;
    for (const double f : flats) if (f > deep + 1e-3 && f < above - 1e-3) up.push_back(f);
    if (step > 0) for (double s = deep + step; s < above - 0.3 * step; s += step) if (std::ranges::none_of(up, [&](double u) { return std::abs(u - s) < 0.3 * step; })) up.push_back(s);
    std::ranges::sort(up);
    return up;
}

} // namespace nc::clearing
