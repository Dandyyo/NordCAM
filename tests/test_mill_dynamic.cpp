#include "core/milling.hpp"
#include "core/offset.hpp"
#include "core/post.hpp"
#include "core/region.hpp"
#include "core/turning.hpp"
#include <fstream>
#include <gtest/gtest.h>
#include <set>
#include <sstream>

using namespace nc;

namespace {
constexpr double kPi = std::numbers::pi;
Profile polygon(std::vector<Point> c) { Profile p; for (std::size_t i = 0; i < c.size(); ++i) p.push_back({c[i], c[(i + 1) % c.size()], {}, false}); return p; }
Profile rectangleOf(double x0, double y0, double x1, double y1) { return polygon({{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}}); }
Profile ring(double r, Point c = {}) { return {{{c.z + r, c.x}, {c.z - r, c.x}, c, true}, {{c.z - r, c.x}, {c.z + r, c.x}, c, true}}; }
Tool mill(double d, MillForm form = MillForm::End) {
    Tool t;
    t.number = 8;
    t.name = "END MILL";
    t.kind = ToolKind::Mill;
    t.diameter = d;
    t.setMillForm(form);
    t.fitHolder();
    return t;
}
Operation dynamic(std::vector<Profile> shapes, double depth) {
    Operation o;
    o.process = Process::MillDynamic;
    o.depth = depth;
    o.depthOfCut = 10;
    o.clearance = 3;
    o.finishStock = 0;
    o.rpm = 3000;
    o.mill.feed = 600;
    o.mill.plungeFeed = 200;
    o.mill.sideStep = 1;
    o.mill.shapes = std::move(shapes);
    return o;
}
Job plate(std::vector<Tool> tools, std::vector<Operation> ops) { // 100 x 80 x 20 with the zero in the middle of the top
    Job j;
    j.machine = fanucMill();
    j.partLength = 20;
    j.blocks[0] = Box3{-50, 50, -40, 40, -20, 0};
    j.work.part = rectangle({-20, 0, 0, 50});
    j.work.stock = cylinderStock(20, 130, 0, 0, 0);
    j.tools = std::move(tools);
    j.operations = std::move(ops);
    return j;
}
Job bar(std::vector<Tool> tools, std::vector<Operation> ops) { // 100 across and 100 long
    Job j;
    j.machine = integrexMachine();
    j.partLength = 100;
    j.work.part = j.work.stock = cylinderStock(100, 100, 0, 0, 0);
    j.tools = std::move(tools);
    j.operations = std::move(ops);
    return j;
}
std::string post(const Job& j, const char* file) {
    std::ifstream f(std::string(SOURCE_DIR) + "/posts/" + file, std::ios::binary);
    std::stringstream s;
    s << f.rdbuf();
    const auto r = runPost(s.str(), file, j, calculate(j));
    return r ? r->text : "ERROR " + r.error();
}
std::string all(const auto& v) { std::string t; for (const auto& s : v) t += s + "\n"; return t; }
double removed(const OperationResult& r) { return r.solidBefore->volume() - r.solidAfter->volume(); }
double corners(double r, int n) { return n * (1 - kPi / 4) * r * r; }

// The material seen from above in small squares, to check the numbers of the toolpath in another way.
struct Squares {
    static constexpr double cell = 0.1;
    static constexpr int n = 1100;
    std::vector<char> on = std::vector<char>(n * n, 1);
    static int index(double v) { return static_cast<int>(std::floor(v / cell)) + n / 2; }
    [[nodiscard]] bool at(double x, double y) const { const int i = index(x), j = index(y); return i >= 0 && j >= 0 && i < n && j < n && on[static_cast<std::size_t>(i * n + j)]; }
    int cut(Point3 c, double r) {
        int count = 0;
        for (int i = std::max(0, index(c.x - r)); i <= std::min(n - 1, index(c.x + r)); ++i) for (int j = std::max(0, index(c.y - r)); j <= std::min(n - 1, index(c.y + r)); ++j) {
            const double x = (i - n / 2 + 0.5) * cell - c.x, y = (j - n / 2 + 0.5) * cell - c.y;
            char& s = on[static_cast<std::size_t>(i * n + j)];
            if (x * x + y * y <= r * r && s) { s = 0; ++count; }
        }
        return count;
    }
    double engaged(Point3 c, double r) const { int in = 0; for (int a = 0; a < 360; ++a) in += at(c.x + (r - 0.12) * std::cos(radians(a)), c.y + (r - 0.12) * std::sin(radians(a))); return in; }
};
struct Seen { double most{0}, mean{0}; int linked{0}, links{0}; };
Seen follow(const Toolpath& path, const Operation& o, double r, double z) {
    Squares s;
    Seen out;
    double length = 0;
    std::vector<Point3> late; // cut a little after the tool has been there, so that the front of the cut can be seen
    const auto flush = [&](std::size_t keep) { if (late.size() <= keep) return; const auto end = late.end() - static_cast<std::ptrdiff_t>(keep); for (auto p = late.begin(); p != end; ++p) s.cut(*p, r); late.erase(late.begin(), end); };
    Point3 at = path.stations[0].moves[0].to;
    for (const MillMove& m : path.stations[0].moves) {
        const bool link = m.kind != MoveKind::Rapid && m.feed == o.mill.linkFeed, low = std::max(at.z, m.to.z) < z + 0.6, cutting = low && !link && std::max(at.z, m.to.z) < z + 1e-6;
        if (!cutting) flush(0);
        out.links += link && low;
        for (const Point3 p : millPoints(at, m, 0.01)) {
            const double l = distance(at, p);
            const int n = std::max(1, static_cast<int>(std::ceil(l / 0.25)));
            for (int i = 1; low && i <= n; ++i) {
                const Point3 q = lerp(at, p, static_cast<double>(i) / n);
                if (link) out.linked = std::max(out.linked, s.cut(q, r - 0.15));
                if (!cutting) { s.cut(q, r); continue; }
                late.push_back(q);
                flush(5);
                const double w = s.engaged(q, r);
                out.most = std::max(out.most, w);
                out.mean += w * l / n;
                length += l / n;
            }
            if (!low && p.z < z + 1) s.cut(p, r);
            at = p;
        }
    }
    out.mean /= std::max(1e-9, length);
    return out;
}
// The direction at the start and at the end of a move, seen from above.
std::pair<Point, Point> ways(Point3 from, const MillMove& m) {
    if (!m.centre) { const Point d{m.to.x - from.x, m.to.y - from.y}; return {d * (1 / length(d)), d * (1 / length(d))}; }
    const auto along = [&](Point3 p) { const Point d{p.x - m.centre->x, p.y - m.centre->y}; return (m.ccw ? Point{-d.x, d.z} : Point{d.x, -d.z}) * (1 / length(d)); };
    return {along(from), along(m.to)};
}
double turn(Point a, Point b) { return degrees(std::acos(std::clamp(a.z * b.z + a.x * b.x, -1.0, 1.0))); }
bool isLink(const Operation& o, const MillMove& m) { return m.kind != MoveKind::Rapid && m.feed == o.mill.linkFeed; }
double feedLength(const Toolpath& p, const Operation& o, bool links) {
    double sum = 0;
    Point3 at = p.stations[0].moves[0].to;
    for (const MillMove& m : p.stations[0].moves) { if (m.kind != MoveKind::Rapid && isLink(o, m) == links) for (Point3 a = at; const Point3 q : millPoints(at, m, 0.01)) { sum += distance(a, q); a = q; } at = m.to; }
    return sum;
}
// An arc is only right from where it starts: with another start it can go almost all the way round.
void arcsAreWhole(const Toolpath& p) {
    Point3 at = p.stations[0].moves[0].to;
    for (const MillMove& m : p.stations[0].moves) { if (m.kind == MoveKind::Arc) { EXPECT_NEAR(std::hypot(at.x - m.centre->x, at.y - m.centre->y), std::hypot(m.to.x - m.centre->x, m.to.y - m.centre->y), 0.01); } at = m.to; }
}
} // namespace

TEST(MillDynamic, OpensUpInOneCutAndThenTakesTheCorners) {
    const Operation o = dynamic({rectangleOf(-25, -15, 25, 15)}, 5);
    const auto r = calculate(plate({mill(10)}, {o}));
    ASSERT_EQ(r[0].error, "");
    const auto& moves = r[0].path.stations[0].moves;
    // The first cut goes on without a break until the middle is open.
    double first = 0;
    Point3 at = moves[0].to;
    std::size_t i = 0;
    Squares s;
    for (; i < moves.size() && !isLink(o, moves[i]); ++i) { for (const Point3 q : millPoints(at, moves[i], 0.01)) { if (at.z < -4.9) { first += distance(at, q); const int n = std::max(1, static_cast<int>(distance(at, q) / 0.3)); for (int k = 1; k <= n; ++k) s.cut(lerp(at, q, static_cast<double>(k) / n), 5); } at = q; } }
    EXPECT_GT(first, 300);
    for (const Point c : {Point{0, 0}, {10, 0}, {-10, 0}, {0, 10}, {0, -10}}) EXPECT_FALSE(s.at(c.z, c.x));
    for (const Point c : {Point{23, 13}, {-23, 13}, {-23, -13}, {23, -13}}) EXPECT_TRUE(s.at(c.z, c.x));
    // After that every corner is finished before the next one.
    std::vector<int> order;
    for (; i < moves.size(); ++i) {
        if (const Point3 q = moves[i].to; moves[i].kind != MoveKind::Rapid && !isLink(o, moves[i]) && std::abs(q.x) > 18.5 && std::abs(q.y) > 8.5) if (const int k = (q.x > 0) + 2 * (q.y > 0); order.empty() || order.back() != k) order.push_back(k);
    }
    EXPECT_GE(order.size(), 4u);
    EXPECT_LE(order.size(), 9u); // once more for the wall, all the way round
    arcsAreWhole(r[0].path);
}
TEST(MillDynamic, GoesBackWithoutSharpTurns) {
    for (const Profile& shape : {rectangleOf(-25, -15, 25, 15), polygon({{-30, -20}, {30, -20}, {30, -4}, {-10, -4}, {-10, 25}, {-30, 25}}), rectangleOf(-25, -8, 25, 8)}) {
        const Operation o = dynamic({shape}, 5);
        const auto r = calculate(plate({mill(10)}, {o}));
        ASSERT_EQ(r[0].error, "");
        EXPECT_EQ(all(r[0].problems), "");
        const auto& moves = r[0].path.stations[0].moves;
        arcsAreWhole(r[0].path);
        int links = 0, sharp = 0;
        Point3 at = moves[0].to;
        std::optional<Point> way;
        for (std::size_t i = 0; i < moves.size(); ++i) {
            const MillMove& m = moves[i];
            if (std::hypot(m.to.x - at.x, m.to.y - at.y) < 1e-6 || m.kind == MoveKind::Rapid) { way.reset(); at = m.to; continue; }
            const auto [a, b] = ways(at, m);
            const bool link = isLink(o, m), was = i > 0 && isLink(o, moves[i - 1]);
            if (link && !was) ++links;
            if ((link || was) && (!way || turn(*way, a) > 6)) ++sharp;
            way = b;
            at = m.to;
        }
        EXPECT_GT(links, 10);
        EXPECT_LT(sharp, links / 4) << links;
    }
}
TEST(MillDynamic, IsShorterThanLayerByLayer) { // what the first version needed for the same
    const auto minutes = [](const Operation& o, double d) { const auto r = calculate(plate({mill(d)}, {o})); EXPECT_EQ(r[0].error, ""); double sum = 0; for (std::size_t i = 0; i < r[0].path.stations[0].moves.size(); ++i) sum += millMinutes(r[0].path, i); return sum; };
    EXPECT_LT(minutes(dynamic({rectangleOf(-25, -15, 25, 15)}, 10), 10), 2.7);
    EXPECT_LT(minutes(dynamic({polygon({{-10, -30}, {10, -30}, {10, -10}, {35, -10}, {35, 10}, {10, 10}, {10, 30}, {-10, 30}, {-10, 10}, {-35, 10}, {-35, -10}, {-10, -10}})}, 10), 10), 5.4);
    // Around a boss it goes in from the outside, in one spiral as long as it can.
    Operation o = dynamic({ring(12)}, 6);
    o.mill.area = RoughArea::Outside;
    o.mill.sideStep = 2;
    const auto r = calculate(plate({mill(20)}, {o}));
    ASSERT_EQ(r[0].error, "");
    EXPECT_LT(feedLength(r[0].path, o, true), 0.2 * feedLength(r[0].path, o, false));
    arcsAreWhole(r[0].path);
}
TEST(MillDynamic, CutsAsWideAsItIsTold) { // around a square on a round bar: not in many thin layers
    Operation o = dynamic({rectangleOf(-24, -34.5, 24, 34.5)}, 8);
    o.mill.area = RoughArea::Outside;
    o.mill.sideStep = 1.5;
    Job j = bar({mill(12)}, {o});
    j.work.part = j.work.stock = cylinderStock(100, 90, 0, 0, 0);
    const auto r = calculate(j);
    ASSERT_EQ(r[0].error, "");
    const double least = (kPi * 45 * 45 - 48 * 69) / 1.5;
    EXPECT_LT(feedLength(r[0].path, o, false), 1.75 * least); // the layers get thin where they end
}
TEST(MillDynamic, StaysOutOfPlacesThatAreTooNarrow) {
    // Two rooms with a passage that is hardly wider than the tool: each room is cleared, and the passage is not cut at the full width.
    Operation o = dynamic({polygon({{-40, -12}, {-10, -12}, {-10, -5.2}, {10, -5.2}, {10, -12}, {40, -12}, {40, 12}, {10, 12}, {10, 5.2}, {-10, 5.2}, {-10, 12}, {-40, 12}})}, 5);
    const auto r = calculate(plate({mill(10)}, {o}));
    ASSERT_EQ(r[0].error, "");
    EXPECT_EQ(all(r[0].problems), "");
    EXPECT_FALSE(r[0].path.notes.empty());
    EXPECT_LT(r[0].path.engagement, 110);
    double least = 1e9;
    for (const MillMove& m : r[0].path.stations[0].moves) if (m.to.z < -0.01) least = std::min(least, std::abs(m.to.x));
    EXPECT_GT(least, 9);
    const double want = (2 * 30 * 24 - corners(5, 8)) * 5;
    EXPECT_GT(removed(r[0]), 0.97 * want);
}
TEST(MillDynamic, OnlyGoesOutWhereASideIsOpen) {
    // A shape that points out past the edge of the plate. Nothing beside it is touched.
    const Profile shape = polygon({{10, -14}, {34, -14}, {62, 0}, {34, 14}, {10, 14}});
    const Operation o = dynamic({shape}, 5);
    const auto r = calculate(plate({mill(8)}, {o}));
    ASSERT_EQ(r[0].error, "");
    EXPECT_EQ(all(r[0].problems), "");
    Point3 at = r[0].path.stations[0].moves[0].to;
    const Region outside = subtract(rectangle({-50, 50, -40, 40}), {[&] { Polyline l = toPolyline(shape, 0.01); l.pop_back(); return l; }()});
    std::vector<Polyline> line;
    for (const MillMove& m : r[0].path.stations[0].moves) { Polyline l{{at.x, at.y}}; for (const Point3 q : millPoints(at, m, 0.005)) l.push_back({q.x, q.y}); if (std::min(at.z, m.to.z) < -0.01) line.push_back(l); at = m.to; }
    EXPECT_LT(area(intersect(strip(line, 4 - 0.02), outside)), 0.05);
}
TEST(MillDynamic, ClearsAPocketWithThinCuts) {
    Operation o = dynamic({rectangleOf(-25, -15, 25, 15)}, 10);
    const auto r = calculate(plate({mill(10)}, {o}));
    ASSERT_EQ(r[0].error, "");
    EXPECT_EQ(all(r[0].problems), "");
    const double want = (50 * 30 - corners(5, 4)) * 10;
    EXPECT_NEAR(removed(r[0]), want, want * 0.01);
    const Toolpath& p = r[0].path;
    EXPECT_NEAR(p.engagementLimit, 36.87, 0.01); // a tenth of the tool
    // The squares show the same as the program says, and most of the way is as thin as asked for.
    const Seen seen = follow(p, o, 5, -10);
    EXPECT_LT(seen.most, p.engagement + 5);
    EXPECT_GT(seen.most, 0.6 * p.engagement); // the squares do not see the thinnest ends of a cut in a corner
    EXPECT_LT(p.engagement, 100);
    EXPECT_LT(seen.mean, 1.1 * p.engagementLimit);
    // Between the cuts it goes where everything is gone, and lifted from the bottom.
    EXPECT_GT(seen.links, 20);
    EXPECT_LT(seen.linked, 30); // not more than slivers of 0.3 mm²
    int rapids = 0;
    double highest = -10;
    for (const MillMove& m : p.stations[0].moves) {
        rapids += m.kind == MoveKind::Rapid;
        if (m.feed == o.mill.linkFeed && m.kind != MoveKind::Rapid) { EXPECT_GE(m.to.z, -10 - 1e-6); highest = std::max(highest, m.to.z); }
    }
    EXPECT_NEAR(highest, -9.5, 1e-6);
    EXPECT_LE(rapids, 6);
}
TEST(MillDynamic, NothingIsCutPastTheShape) {
    Operation o = dynamic({rectangleOf(-28, -18, 28, 18), ring(6, {6, 1})}, 8);
    o.finishStock = 0.3;
    const auto r = calculate(plate({mill(8)}, {o}));
    ASSERT_EQ(r[0].error, "");
    EXPECT_EQ(all(r[0].problems), "");
    double d = 1e9;
    Point3 at = r[0].path.stations[0].moves[0].to;
    for (const auto& m : r[0].path.stations[0].moves) { if (m.to.z < 0) for (const Point3 p : millPoints(at, m, 0.002)) for (const Profile& w : o.mill.shapes) d = std::min(d, distanceTo(w, {p.x, p.y})); at = m.to; }
    EXPECT_NEAR(d, 4.3, 0.015);
    const double want = (56 * 36 - kPi * 36 - 0.3 * (184 + 2 * kPi * 6) - corners(4, 4)) * 8;
    EXPECT_NEAR(removed(r[0]), want, want * 0.01);
}
TEST(MillDynamic, FeedFollowsTheChip) {
    EXPECT_NEAR(thinChipFactor(1, 10), 1.667, 0.001);
    EXPECT_NEAR(thinChipFactor(5, 10), 1, 1e-9);
    Operation o = dynamic({ring(14)}, 5);
    for (const bool thin : {true, false}) {
        o.thinChips = thin;
        const auto r = calculate(plate({mill(10)}, {o}));
        ASSERT_EQ(r[0].error, "");
        std::set<double> feeds;
        for (const MillMove& m : r[0].path.stations[0].moves) if (m.kind != MoveKind::Rapid && m.feed != o.mill.linkFeed) { feeds.insert(std::round(m.feed)); if (m.heavy) { EXPECT_LT(m.feed, thin ? 999 : 599); } }
        EXPECT_EQ(*feeds.rbegin(), thin ? 1000 : 600);
    }
}
TEST(MillDynamic, OpenSidesAndTheMaterialAroundAShape) {
    // Out through one side of the plate: it starts there, and does not go down in the material.
    Operation o = dynamic({rectangleOf(20, -12, 50, 12)}, 10);
    o.mill.openEdges = true;
    auto r = calculate(plate({mill(10)}, {o}));
    ASSERT_EQ(r[0].error, "");
    EXPECT_EQ(all(r[0].problems), "");
    double want = (30 * 24 - corners(5, 2)) * 10;
    EXPECT_NEAR(removed(r[0]), want, want * 0.015);
    for (const MillMove& m : r[0].path.stations[0].moves) if (m.kind == MoveKind::Arc && m.feed != o.mill.linkFeed) { EXPECT_NEAR(m.to.z, -10, 1e-6); }
    // Around a boss, out to the edges of the plate.
    o = dynamic({ring(32)}, 6);
    o.mill.area = RoughArea::Outside;
    o.mill.sideStep = 2.5;
    r = calculate(plate({mill(20)}, {o}));
    ASSERT_EQ(r[0].error, "");
    EXPECT_EQ(all(r[0].problems), "");
    want = (100 * 80 - kPi * 32 * 32) * 6;
    EXPECT_NEAR(removed(r[0]), want, want * 0.01);
}
TEST(MillDynamic, SlotsRestAndNarrowPlaces) {
    Operation o = dynamic({rectangleOf(-25, -8, 25, 8)}, 10);
    auto r = calculate(plate({mill(10)}, {o}));
    ASSERT_EQ(r[0].error, "");
    EXPECT_EQ(all(r[0].problems), "");
    EXPECT_NEAR(removed(r[0]), (50 * 16 - corners(5, 4)) * 10, 90);
    // As wide as the tool: there is no room for thin cuts.
    o = dynamic({rectangleOf(-25, -5.1, 25, 5.1)}, 10);
    r = calculate(plate({mill(10)}, {o}));
    EXPECT_NE(r[0].error, "");
    // What a larger tool left in the corners.
    Operation first = dynamic({rectangleOf(-25, -15, 25, 15)}, 6), rest = first;
    first.mill.sideStep = 4;
    rest.toolId = 1;
    rest.mill.before = 16;
    rest.mill.sideStep = 0.6;
    Tool other = mill(6);
    other.number = 9;
    r = calculate(plate({mill(16), other}, {first, rest}));
    ASSERT_EQ(r[1].error, "");
    EXPECT_EQ(all(r[1].problems), "");
    EXPECT_NEAR(removed(r[1]), (corners(8, 4) - corners(3, 4)) * 6, corners(8, 4) * 6 * 0.08);
}
TEST(MillDynamic, StartsInAHole) {
    Operation hole;
    hole.process = Process::Holes;
    hole.depth = 12;
    hole.clearance = 3;
    hole.rpm = 1000;
    hole.mill.holes = {{5, 0}};
    Tool drill;
    drill.kind = ToolKind::Drill;
    drill.diameter = 12;
    drill.fitHolder();
    Operation o = dynamic({ring(14)}, 8);
    o.toolId = 1;
    o.mill.entry = RoughEntry::Hole;
    o.mill.holeX = 5;
    Tool t = mill(10);
    t.mill.centre = false;
    const auto r = calculate(plate({drill, t}, {hole, o}));
    ASSERT_EQ(r[1].error, "");
    EXPECT_EQ(all(r[1].problems), "");
    EXPECT_NEAR(r[1].path.stations[0].moves[0].to.x, 5, 1e-9);
}
// The distance from the centre of the tool to the shapes, while it cuts.
double clearOf(const OperationResult& r, const std::vector<Profile>& walls) {
    double d = 1e9;
    for (const auto& s : r.path.stations) { Point3 at = s.moves[0].to; for (const auto& m : s.moves) { if (m.kind != MoveKind::Rapid && m.to.z < 0) for (const Point3 p : millPoints(at, m)) for (const Profile& w : walls) d = std::min(d, distanceTo(w, {p.x, p.y})); at = m.to; } }
    return d;
}
TEST(MillDynamic, GoesDownInARoomThatBends) {
    // The middle of a ring is the island, and the middle of a curved slot is beside it.
    const std::vector<Profile> around{ring(35), ring(13)};
    auto r = calculate(plate({mill(10)}, {dynamic(around, 5)}));
    ASSERT_EQ(r[0].error, "");
    EXPECT_GT(clearOf(r[0], around), 4.98);
    EXPECT_TRUE(r[0].solidAfter->contains({0, 0, -1}));
    const double want = kPi * (35 * 35 - 13 * 13) * 5;
    EXPECT_NEAR(removed(r[0]), want, want * 0.02);
    const std::vector<Profile> bow{{{{38, -30}, {-38, -30}, Point{0, -30}, true}, {{-38, -30}, {-14, -30}, {}, false}, {{-14, -30}, {14, -30}, Point{0, -30}, false}, {{14, -30}, {38, -30}, {}, false}}};
    r = calculate(plate({mill(10)}, {dynamic(bow, 5)}));
    ASSERT_EQ(r[0].error, "");
    EXPECT_GT(clearOf(r[0], bow), 4.98);
    const double half = kPi / 2 * (38 * 38 - 14 * 14) * 5;
    EXPECT_NEAR(removed(r[0]), half, half * 0.03);
}
TEST(MillDynamic, TheHoleIsOnlyForTheRoomItIsIn) {
    Operation hole;
    hole.process = Process::Holes;
    hole.depth = 8;
    hole.clearance = 3;
    hole.rpm = 1000;
    hole.mill.holes = {{-25, 0}};
    Tool drill;
    drill.kind = ToolKind::Drill;
    drill.diameter = 12;
    drill.fitHolder();
    const std::vector<Profile> two{rectangleOf(-45, -15, -5, 15), rectangleOf(5, -15, 45, 15)};
    Operation o = dynamic(two, 5);
    o.toolId = 1;
    o.mill.entry = RoughEntry::Hole;
    o.mill.holeX = -25;
    const auto r = calculate(plate({drill, mill(10)}, {hole, o}));
    ASSERT_EQ(r[1].error, "");
    EXPECT_GT(clearOf(r[1], two), 4.98);
    const double want = 2 * (40 * 30 - corners(5, 4)) * 5 - kPi * 36 * 5;
    EXPECT_NEAR(removed(r[1]), want, want * 0.02);
    EXPECT_NE(all(r[1].path.notes).find("goes down in a spiral in the others"), std::string::npos);
}
TEST(MillDynamic, AWideSpiralLeavesNoCore) {
    for (const Process p : {Process::MillDynamic, Process::MillRough}) {
        Operation o = dynamic({rectangleOf(-30, -30, 30, 30)}, 5);
        o.process = p;
        if (p == Process::MillRough) o.mill.sideStep = 5;
        o.mill.entry = RoughEntry::Spiral;
        o.mill.spiralDiameter = 16;
        const auto r = calculate(plate({mill(10)}, {o}));
        ASSERT_EQ(r[0].error, "");
        EXPECT_FALSE(r[0].solidAfter->contains({0, 0, -2}));
        EXPECT_NEAR(removed(r[0]), (3600 - corners(5, 4)) * 5, 180);
    }
}
TEST(MillDynamic, IsWrittenForBothMachines) {
    Operation o = dynamic({rectangleOf(-15, -10, 15, 10)}, 5);
    const std::string f = post(plate({mill(10)}, {o}), "fanuc-3-axis.lua");
    EXPECT_NE(f.find("DYNAMIC MILLING"), std::string::npos) << f.substr(0, 2000);
    EXPECT_NE(f.find("F5000"), std::string::npos);
    const std::string m = post(bar({mill(10)}, {o}), "mazak-integrex-i450hs.lua");
    EXPECT_NE(m.find("MILL DYNAMIC"), std::string::npos) << m.substr(0, 2000);
}
TEST(MillDynamic, SaysWhatIsMissing) {
    Operation o = dynamic({rectangleOf(-15, -10, 15, 10)}, 5);
    const auto error = [&] { return calculate(plate({mill(10)}, {o}))[0].error; };
    o.mill.sideStep = 6;
    EXPECT_NE(error().find("half the tool"), std::string::npos);
    o.mill.sideStep = 1;
    o.mill.lift = -1;
    EXPECT_NE(error(), "");
    o.mill.lift = 0.5;
    o.mill.linkFeed = 0;
    EXPECT_NE(error(), "");
}

namespace {
OperationResult cutOf(const Operation& o, double d = 10) { return calculate(plate({mill(d)}, {o}))[0]; }
} // namespace
// A slot of 14 mm with a tool of 10: round and round along the middle, quickly where nothing is cut.
TEST(MillDynamic, CirclesInANarrowSlot) {
    Operation o = dynamic({rectangleOf(-30, -7, 30, 7)}, 8);
    const auto before = cutOf(o);
    o.mill.circles = true;
    const auto r = cutOf(o);
    ASSERT_EQ(r.error, "");
    EXPECT_EQ(all(r.problems), "");
    const double want = (60 * 14 - 4 * (1 - kPi / 4) * 25) * 8;
    EXPECT_NEAR(removed(r), want, 0.01 * want);
    EXPECT_LT(r.path.engagement, before.path.engagement + 1); // in the corners
    int quick = 0;
    for (const auto& m : r.path.stations[0].moves) quick += m.kind != MoveKind::Rapid && m.feed > 4000;
    EXPECT_GT(quick, 30);
    EXPECT_NE(before.path.stations[0].moves.size(), r.path.stations[0].moves.size());
    // A wide pocket is as before.
    Operation p = dynamic({rectangleOf(-30, -20, 30, 20)}, 8);
    const auto wide = cutOf(p);
    p.mill.circles = true;
    EXPECT_EQ(cutOf(p).path.stations[0].moves.size(), wide.path.stations[0].moves.size());
}
TEST(MillDynamic, CirclesInASlotThatIsOpen) {
    Operation o = dynamic({rectangleOf(-60, -7, 20, 7)}, 8);
    o.mill.openEdges = true;
    o.mill.circles = true;
    const auto r = cutOf(o);
    ASSERT_EQ(r.error, "");
    EXPECT_EQ(all(r.problems), "");
    const double want = (70 * 14 - 2 * (1 - kPi / 4) * 25) * 8;
    EXPECT_NEAR(removed(r), want, 0.01 * want);
}
TEST(MillDynamic, BothWaysFromAnOpenSide) {
    Operation o = dynamic({rectangleOf(-60, -50, 0, 50)}, 8);
    o.mill.openEdges = true;
    const auto one = cutOf(o);
    o.mill.bothWays = true;
    EXPECT_LT(cutOf(o).cuttingTime, 0.9 * one.cuttingTime); // half of the ways back are gone
    o.mill.backFeed = 400;
    const auto r = cutOf(o);
    ASSERT_EQ(r.error, "");
    EXPECT_EQ(all(r.problems), "");
    EXPECT_NEAR(removed(r), removed(one), 30);
    double back = 0, there = 0;
    Point3 at{};
    for (const auto& m : r.path.stations[0].moves) { if (m.feed == 400) back += distance(at, m.to); else if (m.feed > 600 && m.feed < 2000) there += distance(at, m.to); at = m.to; }
    EXPECT_GT(back, 0.6 * there);
}
TEST(MillDynamic, FeedInSmallSteps) {
    Operation o = dynamic({rectangleOf(-30, -20, 30, 20)}, 8);
    o.mill.evenFeed = true;
    const auto r = cutOf(o);
    ASSERT_EQ(r.error, "");
    EXPECT_EQ(all(r.problems), "");
    std::set<double> feeds;
    for (const auto& m : r.path.stations[0].moves) if (m.kind != MoveKind::Rapid) feeds.insert(m.feed);
    EXPECT_GT(feeds.size(), 6u);
}
// A slower spindle in the spiral down, and a wait for it after. And the first cut starts to feed higher up.
TEST(MillDynamic, SpeedAndHeightOfTheWayDown) {
    Operation o = dynamic({rectangleOf(-30, -20, 30, 20)}, 8);
    o.mill.entryRpm = 2000;
    o.mill.entryDwell = 1.5;
    o.mill.firstMore = 3;
    const Job j = plate({mill(10)}, {o});
    const std::string t = post(j, "fanuc-3-axis.lua");
    const auto slow = t.find("\nS2000M3\r\n"), wait = t.find("\nS3000M3\r\nG4P1500\r\n");
    ASSERT_NE(slow, std::string::npos) << t.substr(150, 900);
    EXPECT_LT(slow, wait);
    double high = -1e9;
    for (const auto& m : cutOf(o).path.stations[0].moves) if (m.kind == MoveKind::Arc) { high = m.to.z; break; }
    o.mill.firstMore = 0;
    for (const auto& m : cutOf(o).path.stations[0].moves) if (m.kind == MoveKind::Arc) { EXPECT_GT(high, m.to.z + 1); break; }
}
TEST(MillDynamic, LongWaysBackGoOverTheWork) {
    Operation o = dynamic({rectangleOf(-60, -50, 0, 50)}, 8);
    o.mill.openEdges = true;
    const auto low = cutOf(o);
    o.mill.stayDown = 20;
    const auto r = cutOf(o);
    ASSERT_EQ(r.error, "");
    EXPECT_EQ(all(r.problems), "");
    EXPECT_NEAR(removed(r), removed(low), 30);
    const auto rapids = [](const OperationResult& k) { int n = 0; for (const auto& m : k.path.stations[0].moves) n += m.kind == MoveKind::Rapid; return n; };
    EXPECT_GT(rapids(r), rapids(low) + 20);
}
