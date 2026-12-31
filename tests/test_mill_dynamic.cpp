#include "core/milling.hpp"
#include "core/offset.hpp"
#include "core/post.hpp"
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
std::string all(const std::vector<std::string>& v) { std::string t; for (const auto& s : v) t += s + "\n"; return t; }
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
        const bool link = m.kind == MoveKind::Feed && m.feed == o.mill.linkFeed, low = std::max(at.z, m.to.z) < z + 0.6, cutting = low && !link && std::max(at.z, m.to.z) < z + 1e-6;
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
} // namespace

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
    EXPECT_GT(seen.links, 50);
    EXPECT_LT(seen.linked, 30); // not more than slivers of 0.3 mm²
    int rapids = 0;
    for (const MillMove& m : p.stations[0].moves) {
        rapids += m.kind == MoveKind::Rapid;
        if (m.feed == o.mill.linkFeed && m.kind == MoveKind::Feed) { EXPECT_TRUE(std::abs(m.to.z + 9.5) < 1e-6 || std::abs(m.to.z + 10) < 1e-6); }
    }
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
    auto r = calculate(plate({mill(10)}, {o}));
    ASSERT_EQ(r[0].error, "");
    EXPECT_EQ(all(r[0].problems), "");
    double want = (30 * 24 - corners(5, 2)) * 10;
    EXPECT_NEAR(removed(r[0]), want, want * 0.015);
    for (const MillMove& m : r[0].path.stations[0].moves) if (m.kind == MoveKind::Arc && m.centre) { EXPECT_NEAR(m.to.z, -10, 1e-6); }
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
    r = calculate(plate({mill(16), mill(6)}, {first, rest}));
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
