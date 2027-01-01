#include "core/finished.hpp"
#include "core/milling.hpp"
#include <algorithm>
#include <limits>
#include <numeric>

namespace nc {

const ModelMesh* FinishedModel::mesh() const {
    std::call_once(made_, [this] { mesh_ = make_ ? make_() : nullptr; });
    return mesh_ && !mesh_->triangles.empty() ? mesh_.get() : nullptr;
}
// The triangles in a tree of boxes, each split in the middle of its longest side.
void FinishedModel::sort() const {
    const ModelMesh& m = *mesh_;
    const auto corner = [&](int t, std::size_t k) { return m.nodes[static_cast<std::size_t>(m.triangles[static_cast<std::size_t>(t)][k])]; };
    std::vector<Point3> middle;
    for (const auto& t : m.triangles) middle.push_back((m.nodes[static_cast<std::size_t>(t[0])] + m.nodes[static_cast<std::size_t>(t[1])] + m.nodes[static_cast<std::size_t>(t[2])]) * (1.0 / 3));
    order_.resize(m.triangles.size());
    std::iota(order_.begin(), order_.end(), 0);
    const auto split = [&](auto&& self, int first, int count) -> void {
        const std::size_t here = nodes_.size();
        nodes_.push_back({{1e30f, 1e30f, 1e30f}, {-1e30f, -1e30f, -1e30f}, first, count, 0});
        Point3 low{1e30, 1e30, 1e30}, high{-1e30, -1e30, -1e30};
        for (int i = first; i < first + count; ++i) {
            const int t = order_[static_cast<std::size_t>(i)];
            const Point3 c = middle[static_cast<std::size_t>(t)];
            low = {std::min(low.x, c.x), std::min(low.y, c.y), std::min(low.z, c.z)};
            high = {std::max(high.x, c.x), std::max(high.y, c.y), std::max(high.z, c.z)};
            Node& n = nodes_[here];
            for (std::size_t k = 0; k < 3; ++k) {
                const Point3 p = corner(t, k);
                const std::array<double, 3> v{p.x, p.y, p.z};
                for (std::size_t a = 0; a < 3; ++a) { n.low[a] = std::min(n.low[a], static_cast<float>(v[a])); n.high[a] = std::max(n.high[a], static_cast<float>(v[a])); }
            }
        }
        if (count <= 6) return;
        const Point3 size = high - low;
        const auto along = [&](int t) { const Point3 c = middle[static_cast<std::size_t>(t)]; return size.x >= size.y && size.x >= size.z ? c.x : size.y >= size.z ? c.y : c.z; };
        const auto begin = order_.begin() + first;
        std::nth_element(begin, begin + count / 2, begin + count, [&](int a, int b) { return along(a) < along(b); });
        self(self, first, count / 2);
        nodes_[here].count = 0;
        nodes_[here].next = static_cast<int>(nodes_.size());
        self(self, first + count / 2, count - count / 2);
    };
    split(split, 0, static_cast<int>(order_.size()));
}
namespace {
double toTriangle(Point3 p, Point3 a, Point3 b, Point3 c) { // squared
    const Point3 ab = b - a, ac = c - a, n = cross(ab, ac);
    const double nn = dot(n, n);
    const auto toLine = [&](Point3 from, Point3 to) { const Point3 d = to - from, q = p - from; const double t = std::clamp(dot(q, d) / std::max(1e-30, dot(d, d)), 0.0, 1.0); const Point3 r = q - d * t; return dot(r, r); };
    if (nn > 1e-30) {
        const Point3 q = p - a;
        const double v = dot(cross(q, ac), n) / nn, w = dot(cross(ab, q), n) / nn;
        if (v >= 0 && w >= 0 && v + w <= 1) { const double h = dot(q, n); return h * h / nn; }
    }
    return std::min({toLine(a, b), toLine(b, c), toLine(c, a)});
}
} // namespace
double FinishedModel::depth(Point3 p) const {
    const ModelMesh* m = mesh();
    if (!m) return 0;
    std::call_once(sorted_, [this] { sort(); });
    const std::array<double, 3> at{p.x, p.y, p.z};
    const auto away = [&](const Node& n) { double d = 0; for (std::size_t k = 0; k < 3; ++k) { const double e = std::max({n.low[k] - at[k], at[k] - n.high[k], 0.0}); d += e * e; } return d; };
    double best = std::numeric_limits<double>::infinity();
    const auto look = [&](auto&& self, std::size_t i) -> void {
        const Node& n = nodes_[i];
        for (int k = n.first; k < n.first + n.count; ++k) {
            const auto& t = m->triangles[static_cast<std::size_t>(order_[static_cast<std::size_t>(k)])];
            best = std::min(best, toTriangle(p, m->nodes[static_cast<std::size_t>(t[0])], m->nodes[static_cast<std::size_t>(t[1])], m->nodes[static_cast<std::size_t>(t[2])]));
        }
        if (n.count) return;
        const std::size_t a = i + 1, b = static_cast<std::size_t>(n.next);
        const double da = away(nodes_[a]), db = away(nodes_[b]);
        if (std::min(da, db) < best) self(self, da <= db ? a : b);
        if (std::max(da, db) < best) self(self, da <= db ? b : a);
    };
    look(look, 0);
    return std::sqrt(best);
}

namespace {
// Two surfaces that are the same differ a little: both are made of flat pieces, and around the cylinder so is the path.
// A hole for a thread is often drawn with the smallest diameter of the thread, and the drill for it is a little wider.
double closeEnough(const Operation& op, const Tool& tool, const Toolpath& path) {
    const double hole = op.process != Process::Holes && op.process != Process::Drill ? 0 : op.process == Process::Holes && op.mill.work == HoleWork::Spiral ? op.mill.holeDiameter : tool.kind == ToolKind::Drill ? tool.diameter : 0;
    return std::max(path.rolled > 0 ? 0.15 : 0.1, 0.007 * hole);
}
} // namespace
std::optional<CutInto> cutInto(const Operation& op, const Tool& tool, const Toolpath& path, const Solid& before, const Solid& after, const Solid& part, const FinishedModel& model) {
    const double close = closeEnough(op, tool, path);
    // The bottom of a hole is often drawn flat, where the depth is measured at the full diameter. Then the point goes deeper,
    // and so does the lead of a reamer.
    const double point = op.process == Process::Holes && op.mill.work != HoleWork::Spiral ? tipLength(tool) : 0;
    const auto inPoint = [&](Point3 p) {
        if (point <= 0) return false;
        for (const MillStation& s : path.stations) {
            const Point3 q = millFrame(op.mill, s.angle).local(p);
            if (q.z < path.bottom + point - 0.005) for (const MillMove& m : s.moves) if (m.to.z < path.bottom + 0.01 && std::hypot(q.x - m.to.x, q.y - m.to.y) < tool.diameter / 2 + close) return true;
        }
        return false;
    };
    struct Place { Point3 at; double most; };
    std::vector<Place> places;
    Solid::eachCut(before, after, part, close, [&](Point3 at, double most) { places.push_back({at, most}); });
    std::ranges::sort(places, std::ranges::greater{}, &Place::most);
    CutInto worst{close, {}, 0};
    for (const Place& p : places) { // the way out along a ray is never shorter than the nearest one
        if (p.most <= worst.depth) break;
        if (inPoint(p.at)) continue;
        if (const double d = model.depth(p.at); d > worst.depth) worst = {d, p.at, 0};
    }
    if (worst.depth <= close) return std::nullopt;
    worst.move = movesUntil(op, tool, path, worst.at);
    return worst;
}
std::optional<CutInto> drilledInto(const Operation& op, const Tool& tool, const Toolpath& path, const Region& before, const Region& after, const Region& part) {
    const double close = closeEnough(op, tool, path), wide = std::max({tool.diameter, tool.bodyDiameter, tool.chamferDiameter});
    Region taken = subtract(before, after);
    const auto b = bounds(taken);
    if (!b || path.moves.empty()) return std::nullopt;
    // The bottom may be drawn flat. Where there was a hole already, the tip is deeper than what was taken.
    const double point = tipLength(tool), tip = std::ranges::min_element(path.moves, {}, [](const Move& m) { return m.to.z; })->to.z;
    taken = subtract(taken, rectangle({std::min(tip, b->zMin) - 1, tip + point, -1, wide / 2 + close}));
    // The other half is there too, or the centre line would be an edge.
    Region whole = part;
    for (Polyline half : part) {
        for (Point& p : half) p.x = -p.x;
        std::ranges::reverse(half);
        whole = unite(whole, {half});
    }
    const auto deeper = [&](double d) { Region hit = intersect(taken, inflate(whole, -d)); return area(hit) > 0.002 ? hit : Region{}; };
    const Region hit = deeper(close);
    if (hit.empty()) return std::nullopt;
    double low = close, high = std::max(wide, b->zMax - b->zMin) + 1;
    while (high - low > 0.005) (deeper((low + high) / 2).empty() ? high : low) = (low + high) / 2;
    const double top = bounds(hit)->zMax;
    Point at = path.moves.front().to;
    for (std::size_t n = 0; n < path.moves.size(); ++n) {
        const Move& m = path.moves[n];
        if (m.kind != MoveKind::Rapid && m.to.z + point < top) return CutInto{low, {0, 0, top}, static_cast<double>(n) + (at.z > m.to.z ? std::clamp((at.z + point - top) / (at.z - m.to.z), 0.0, 1.0) : 0)};
        at = m.to;
    }
    return CutInto{low, {0, 0, top}, 0};
}

} // namespace nc
