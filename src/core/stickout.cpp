#include "core/stickout.hpp"
#include "core/milling.hpp"
#include "core/region.hpp"
#include "core/solid.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace nc {
namespace {
struct Ring { double radius, behind; }; // a piece of the holder, and how far behind the end of the tool it starts
std::vector<Ring> ringsOf(const Tool& tool) {
    std::vector<Ring> out;
    for (const Polyline& piece : tool.holderShape()) {
        double low = 1e9, r = 0;
        for (const Point q : piece) { low = std::min(low, q.z); r = std::max(r, q.x); }
        out.push_back({r, low - tool.edgeLength});
    }
    return out;
}
// The holder cannot go over the edges, nor over a neck that is thinner than the shank. How long the flutes of a drill are is not known.
double ownLength(const Tool& tool) {
    if (!tool.centre.empty()) return tool.centreProfile().back().z;
    if (!tool.milling()) return tipLength(tool);
    const double edges = tool.millProfile().back().z;
    return tool.mill.neck > 0 ? std::max(edges, std::min(tool.edgeLength, edges + tool.mill.neckLength)) : edges;
}

// The top of the workpiece seen along the tool, in squares. They are lowered as the tool cuts, when their middle is under it.
// What is beside the tool in such a square is found by looking half a square wider, so a wall is never lost.
class Tops {
public:
    Tops(const Solid& stock, const Frame& f, Box3 box, double cell) : x_(box.x0), y_(box.y0), h_(cell), w_(static_cast<int>((box.x1 - box.x0) / cell) + 1), d_(static_cast<int>((box.y1 - box.y0) / cell) + 1),
        tw_((w_ + kTile - 1) / kTile), top_(at(w_, d_ - 1), -1e9F), tiles_(static_cast<std::size_t>(tw_) * static_cast<std::size_t>((d_ + kTile - 1) / kTile), -1e9F) {
        stock.eachEnd([&](Point3 p) {
            const Point3 q = f.local(p);
            const double i = std::floor((q.x - x_) / h_), j = std::floor((q.y - y_) / h_);
            if (i < 0 || j < 0 || i >= w_ || j >= d_) return;
            const int a = static_cast<int>(i), b = static_cast<int>(j);
            const auto z = static_cast<float>(q.z);
            float &cellTop = top_[at(a, b)], &tile = tiles_[tileAt(a / kTile, b / kTile)];
            cellTop = std::max(cellTop, z);
            tile = std::max(tile, z);
        });
    }
    [[nodiscard]] double corner() const { return h_ * std::numbers::sqrt2 / 2; } // from the middle of a square
    void cut(Point3 tip, const Polyline& half, double radius) {
        const auto [i0, i1] = range(tip.x - x_, radius, w_);
        const auto [j0, j1] = range(tip.y - y_, radius, d_);
        for (int j = j0; j <= j1; ++j) for (int i = i0; i <= i1; ++i) {
            const double r = std::hypot(middle(i, x_) - tip.x, middle(j, y_) - tip.y);
            float& z = top_[at(i, j)];
            if (r > radius || z <= tip.z || z > tip.z + half.back().z + 0.01) continue; // it may also cut under something that stays
            z = std::min(z, static_cast<float>(tip.z + heightAt(half, std::min(radius, r + corner()))));
        }
    }
    // The highest place within a radius, or `least` when nothing is higher than that.
    double highest(Point3 tip, double radius, double least) {
        const auto [i0, i1] = range(tip.x - x_, radius, w_);
        const auto [j0, j1] = range(tip.y - y_, radius, d_);
        for (int tj = j0 / kTile; tj <= j1 / kTile; ++tj) for (int ti = i0 / kTile; ti <= i1 / kTile; ++ti) {
            float& tile = tiles_[tileAt(ti, tj)];
            if (tile <= least) continue;
            float now = -1e9F; // the tile may have been lowered since it was looked at
            for (int j = tj * kTile; j < std::min(d_, (tj + 1) * kTile); ++j) for (int i = ti * kTile; i < std::min(w_, (ti + 1) * kTile); ++i) {
                const float z = top_[at(i, j)];
                now = std::max(now, z);
                if (z > least && std::hypot(middle(i, x_) - tip.x, middle(j, y_) - tip.y) <= radius) least = z;
            }
            tile = now;
        }
        return least;
    }

private:
    static constexpr int kTile = 8;
    double x_, y_, h_;
    int w_, d_, tw_;
    std::vector<float> top_, tiles_;
    [[nodiscard]] std::size_t at(int i, int j) const { return static_cast<std::size_t>(j) * static_cast<std::size_t>(w_) + static_cast<std::size_t>(i); }
    [[nodiscard]] std::size_t tileAt(int i, int j) const { return static_cast<std::size_t>(j) * static_cast<std::size_t>(tw_) + static_cast<std::size_t>(i); }
    [[nodiscard]] double middle(int i, double from) const { return from + (i + 0.5) * h_; }
    [[nodiscard]] std::pair<int, int> range(double middle, double radius, int n) const { return {std::max(0, static_cast<int>((middle - radius) / h_)), std::min(n - 1, static_cast<int>(std::floor((middle + radius) / h_)))}; }
    static double heightAt(const Polyline& half, double r) { // of the cutting edges, above the tip
        double z = 0;
        for (std::size_t i = 1; i < half.size(); ++i) {
            const Point a = half[i - 1], b = half[i];
            if (b.x <= a.x) continue;
            if (r <= a.x) return z;
            z = r >= b.x ? b.z : a.z + (b.z - a.z) * (r - a.x) / (b.x - a.x);
        }
        return z;
    }
};
} // namespace

double stickOut(const Operation& op, const Tool& tool, const Toolpath& path, const Solid& stock) {
    std::vector<Ring> rings = ringsOf(tool);
    if (rings.empty() || stock.empty() || path.stations.empty() || path.rolled > 0) return 0;
    const Polyline half = cutterProfile(tool);
    double radius = 0;
    for (const Point p : half) radius = std::max(radius, p.x);
    double least = ownLength(tool);
    // A drill has to be longer than the hole, also in a holder that is thin enough to go down in it.
    if (!tool.milling()) for (Ring& r : rings) r.radius = std::max(r.radius, radius + 1e-3);
    const double air = std::max(kHolderAir, stock.step());
    double wide = 0;
    for (const Ring& r : rings) wide = std::max(wide, r.radius + air);
    for (const MillStation& s : path.stations) {
        if (s.moves.empty()) continue;
        Box3 box{1e9, -1e9, 1e9, -1e9, 0, 0};
        const auto take = [&](Point3 p) { box.x0 = std::min(box.x0, p.x - wide); box.x1 = std::max(box.x1, p.x + wide); box.y0 = std::min(box.y0, p.y - wide); box.y1 = std::max(box.y1, p.y + wide); };
        for (const MillMove& m : s.moves) { take(m.to); if (m.centre) { const double r = std::hypot(m.to.x - m.centre->x, m.to.y - m.centre->y); take(*m.centre + Point3{r, r, 0}); take(*m.centre - Point3{r, r, 0}); } }
        const double cell = std::max({std::min(1.5 * stock.step(), radius / 3), (box.x1 - box.x0) / 1000, (box.y1 - box.y0) / 1000, 0.1}), step = std::max(cell, radius / 4);
        const Frame f = millFrame(op.mill, s.angle);
        Tops tops(stock, f, box, cell);
        // The stock is known where its rays end. Seen along one of them the top is exact, and from a corner it can be a part of a step higher.
        std::array<double, 3> way{std::abs(f.z.x), std::abs(f.z.y), std::abs(f.z.z)};
        std::ranges::sort(way);
        const double over = kHolderAir + stock.step() * way[1];
        const auto look = [&](Point3 tip) {
            for (const Ring& r : rings) {
                // What is not wider than the cutter follows in the way it has made, as long as nothing stands over the edges.
                const double reach = r.radius > radius + 1e-6 ? r.radius + air + tops.corner() : std::min(r.radius + air, radius - tops.corner());
                if (reach <= 0) continue;
                const double known = tip.z + least - over + r.behind, top = tops.highest(tip, reach, known);
                if (top > known) least = top - tip.z + over - r.behind;
            }
        };
        Point3 at = s.moves.front().to;
        for (const MillMove& m : s.moves) {
            Point3 a = at;
            for (const Point3 b : millPoints(at, m)) {
                const double flat = std::hypot(b.x - a.x, b.y - a.y);
                const int parts = flat < 1e-9 ? 1 : std::max({1, static_cast<int>(std::ceil(flat / step)), static_cast<int>(std::ceil(std::abs(b.z - a.z)))});
                for (int k = 1; k <= parts; ++k) {
                    const Point3 tip = lerp(a, b, static_cast<double>(k) / parts);
                    if (m.kind != MoveKind::Rapid) tops.cut(tip, half, radius);
                    look(tip);
                }
                a = b;
            }
            at = m.to;
        }
    }
    return least;
}

double stickOut(const Tool& drill, const Toolpath& path, const Region& stock) {
    const std::vector<Ring> rings = ringsOf(drill);
    if (rings.empty() || path.moves.empty()) return 0;
    const double deepest = std::ranges::min_element(path.moves, {}, [](const Move& m) { return m.to.z; })->to.z;
    double least = ownLength(drill);
    for (const Ring& r : rings) // a drill has to be longer than the hole, also in a holder that is thin enough to go down in it
        if (const auto box = bounds(intersect(stock, rectangle({-1e5, 1e5, drill.largest() / 2, std::max(r.radius, drill.largest() / 2) + kHolderAir})))) least = std::max(least, box->zMax - deepest + kHolderAir - r.behind);
    return least;
}

} // namespace nc
