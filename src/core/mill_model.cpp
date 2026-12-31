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
bool Standing::touches(Point p, double least) const {
    if (!known_) return true;
    const double r = nose_.radius - least;
    const auto low = [&](double v, double o) { return std::max(0, static_cast<int>(std::ceil((v - r - o) / grid_.step))); };
    const auto high = [&](double v, double o, int n) { return std::min(n - 1, static_cast<int>(std::floor((v + r - o) / grid_.step))); };
    for (int j = low(p.x, grid_.y0); j <= high(p.x, grid_.y0, grid_.ny); ++j) for (int i = low(p.z, grid_.x0); i <= high(p.z, grid_.x0, grid_.nx); ++i)
        if (top_[grid_.index(i, j)] > kNothing && distance(grid_.at(i, j), p) <= r) return true;
    return false;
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
    if (!m.faces.empty()) { // as far as the tool reaches from them, and beside walls it has to have room to move
        std::vector<Polyline> walls;
        for (std::size_t i = 0; i < stock.model->triangles.size(); ++i) if (std::ranges::find(m.faces, stock.model->faces[i]) != m.faces.end()) {
            const auto at = [&](int k) { return first.local(stock.model->nodes[static_cast<std::size_t>(stock.model->triangles[i][static_cast<std::size_t>(k)])]); };
            const Point3 a = at(0), b = at(1), c = at(2), n = cross(b - a, c - a);
            if (std::abs(n.z) < std::sin(radians(5)) * length(n)) walls.push_back({{a.x, a.y}, {b.x, b.y}, {c.x, c.y}, {a.x, a.y}});
        }
        Region near_ = grown(chosen.shadow(), nose.radius);
        if (!walls.empty()) near_ = unite(near_, strip(walls, 2 * nose.radius));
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
    return limit_ ? intersect(*out, *limit_) : std::move(*out);
}
std::optional<double> Reachable::lowest(const Standing& stock, double least) const {
    std::optional<double> out;
    const std::vector<char> in = limit_ ? nodesIn(*limit_, grid_) : std::vector<char>(grid_.size(), 1);
    for (int j = 0; j < grid_.ny; ++j) for (int i = 0; i < grid_.nx; ++i) {
        const std::size_t k = grid_.index(i, j);
        if (!in[k]) continue;
        double z = bottom_;
        for (const Place& p : places_) z = std::max(z, p.heights[k]);
        z += floor_;
        if (out && z >= *out - 1e-6) continue;
        if (stock.touches(grid_.at(i, j), least)) out = z;
    }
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
