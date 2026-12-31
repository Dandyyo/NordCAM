#include "core/milling.hpp"
#include "core/solid.hpp"
#include <gtest/gtest.h>
#include <random>

using namespace nc;

namespace {
constexpr double kPi = std::numbers::pi;
const Polyline kFlat{{0, 0}, {0, 5}, {30, 5}}; // a 10 mm end mill
// The volume inside a closed surface, which also tells that it is closed and faces outwards.
double enclosed(const Solid::Mesh& m) {
    double v = 0;
    for (std::size_t f = 0; f < m.faces(); ++f) {
        const auto p = [&](std::size_t i) { const auto& n = m.nodes[4 * f + i]; return Point3{n[0], n[1], n[2]}; };
        v += dot(p(0), cross(p(1), p(2))) / 6 + dot(p(0), cross(p(2), p(3))) / 6;
    }
    return v;
}
} // namespace

TEST(Solid, ABlockAndABarHaveTheirVolume) {
    const Solid b = Solid::block({-40, 40, -30, 30, -20, 0});
    EXPECT_NEAR(b.volume(), 80 * 60 * 20, 700);
    EXPECT_NEAR(enclosed(b.mesh()), 80 * 60 * 20, 100);
    const Solid r = Solid::revolved(rectangle({-100, 0, 10, 40}));
    EXPECT_NEAR(enclosed(r.mesh()), kPi * (1600 - 100) * 100, 1500);
    EXPECT_FALSE(r.contains({0, 5, -50}));
    EXPECT_TRUE(r.contains({0, 25, -50}));
}
TEST(Solid, AHoleASlotAndAnArcTakeWhatTheyShould) {
    const double all = 80.0 * 60 * 20;
    Solid hole = Solid::block({-40, 40, -30, 30, -20, 0});
    hole.cut(kFlat, {}, {{0, 0, 5}, {0, 0, -10}, {0, 0, 5}}, 1);
    EXPECT_NEAR(enclosed(hole.mesh()), all - kPi * 25 * 10, 40);
    Solid slot = Solid::block({-40, 40, -30, 30, -20, 0});
    slot.cut(kFlat, {}, {{-60, 0, -4}, {60, 0, -4}}, 1);
    EXPECT_NEAR(enclosed(slot.mesh()), all - 80 * 10 * 4, 40);
    // Slanted and across the grid.
    Solid cross = Solid::block({-40, 40, -30, 30, -20, 0});
    cross.cut(kFlat, {}, {{-20, -15, -4}, {20, 15, -4}}, 1);
    EXPECT_NEAR(enclosed(cross.mesh()), all - (50 * 10 + kPi * 25) * 4, 40);
    Solid ramp = Solid::block({-40, 40, -30, 30, -20, 0});
    ramp.cut(kFlat, {}, {{-15, 0, 0}, {15, 0, -4}}, 1);
    // The flat bottom cuts deeper than the middle of the slope: half of its width ahead of the tool.
    EXPECT_NEAR(enclosed(ramp.mesh()), all - (30 * 10 * 2 + kPi * 25 * 4), 40);
}
TEST(Solid, ATiltedToolCutsAsMuchAsAStraightOne) {
    // A hole on the circumference at 30 degrees, to the middle of the bar.
    Solid s = Solid::revolved(rectangle({-60, 0, 0, 30}));
    const double before = enclosed(s.mesh()), a = radians(30);
    const Frame f{{0, 0, -1}, {-std::sin(a), std::cos(a), 0}, {std::cos(a), std::sin(a), 0}, {}};
    s.cut(kFlat, f, {{30, 0, 40}, {30, 0, 10}}, 1);
    // A cylinder out to the surface: 20 deep, less the curved cap.
    EXPECT_NEAR(before - enclosed(s.mesh()), kPi * 25 * (20 - 25.0 / 4 / 30), 25);
    EXPECT_FALSE(s.contains({25 * std::cos(a), 25 * std::sin(a), -30}));
    EXPECT_TRUE(s.contains({25 * std::cos(a), -25 * std::sin(a), -30}));
}
TEST(Solid, UndercutsStayUnderTheSurface) {
    Solid s = Solid::block({-20, 20, -20, 20, -20, 0});
    const Polyline tee{{0, 0}, {0, 8}, {4, 8}, {4, 3}, {30, 3}};
    s.cut(tee, {}, {{-40, 0, -10}, {40, 0, -10}}, 1);
    EXPECT_TRUE(s.contains({0, 6, -3}));
    EXPECT_FALSE(s.contains({0, 6, -8}));
    EXPECT_NEAR(enclosed(s.mesh()), 40.0 * 40 * 20 - 40 * (16 * 4 + 6 * 6), 60);
}
TEST(Solid, TurningAfterMillingAndTheOtherSpindle) {
    Solid s = Solid::block({-30, 30, -30, 30, -50, 0});
    s.removeRevolved(rectangle({-20, 0, 20, 45}), 2);
    EXPECT_NEAR(enclosed(s.mesh()), 60 * 60 * 30 + kPi * 400 * 20, 300);
    s.cut(kFlat, {}, {{0, 10, 1}, {0, 10, -5}}, 1);
    const Solid f = s.flipped(50);
    EXPECT_NEAR(enclosed(f.mesh()), enclosed(s.mesh()), 5);
    EXPECT_FALSE(s.contains({0, 10, -2}));
    EXPECT_FALSE(f.contains({0, -10, -48}));
    EXPECT_TRUE(f.contains({0, 10, -48}));
    // The first one is not changed by what is done to a copy.
    Solid copy = s;
    copy.cut(kFlat, {}, {{0, -10, 1}, {0, -10, -5}}, 1);
    EXPECT_TRUE(s.contains({0, -10, -2}));
    EXPECT_FALSE(copy.contains({0, -10, -2}));
}
TEST(Solid, TouchedTellsHowDeep) {
    const Solid s = Solid::block({-30, 30, -30, 30, -50, 0});
    EXPECT_LT(s.touched(kFlat, {}, {{-60, 0, 0.5}, {60, 0, 0.5}}), 0.01);
    EXPECT_GT(s.touched(kFlat, {}, {{-60, 0, -2}, {60, 0, -2}}), 2);
}
TEST(Solid, TheSlicesAreTheWholeSurface) {
    Solid s = Solid::block({-30, 30, -30, 30, -50, 0}, 60'000);
    const Solid before = s;
    s.cut(kFlat, {}, {{0, 0, 1}, {0, 0, -5}, {20, 7, -5}}, 1);
    std::size_t faces = 0;
    double v = 0;
    for (int i = 0; i < s.blocks(); ++i) { const auto m = s.mesh(i); faces += m.faces(); v += enclosed(m); }
    EXPECT_EQ(faces, s.mesh().faces());
    EXPECT_NEAR(v, enclosed(s.mesh()), 1);
    // Only what is around the hole is another one now, also seen from behind.
    const auto same = [](const Solid::Mesh& a, const Solid::Mesh& b) { return a.nodes == b.nodes && a.normals == b.normals; };
    const auto compare = [&](const Solid& now, const Solid& then, Solid::Open open) {
        int fresh = 0;
        for (int i = 0; i < now.blocks(); ++i) {
            if (now.stamp(i) != then.stamp(i)) ++fresh;
            else EXPECT_TRUE(same(now.mesh(i, open), then.mesh(i, open))) << "block " << i;
        }
        EXPECT_GT(fresh, 0);
        EXPECT_LT(fresh, now.blocks() / 3);
    };
    for (const auto open : {Solid::Open::No, Solid::Open::Above, Solid::Open::Below}) { compare(s, before, open); compare(s.flipped(50), before.flipped(50), open); }
}
TEST(Solid, TheFacesWhereItIsCutOpenFollowAWideCut) {
    // Blocks that lie wholly inside what goes away have no end of a ray, but they had faces where the workpiece is cut open.
    const Solid drilled = Solid::revolved(rectangle({-100, 0, 0, 25})), parted = Solid::revolved(rectangle({-100, 0, 0, 40}));
    Solid hole = drilled, rest = parted;
    hole.cut({{0, 0}, {0, 10}, {60, 10}}, {}, {{0, 0, 5}, {0, 0, -40}}, 1);
    rest.removeRevolved(rectangle({-40, 0, 0, 50}), 2);
    for (const auto& [now, then] : {std::pair{&hole, &drilled}, std::pair{&rest, &parted}}) for (const auto open : {Solid::Open::No, Solid::Open::Above, Solid::Open::Below}) {
        int stale = 0;
        for (int i = 0; i < now->blocks(); ++i) if (now->stamp(i) == then->stamp(i) && now->mesh(i, open).nodes != then->mesh(i, open).nodes) ++stale;
        EXPECT_EQ(stale, 0);
    }
}
TEST(Solid, ALookInsideLeavesOutAQuarter) {
    const Solid s = Solid::block({-30, 30, -20, 20, -50, 0});
    for (const auto open : {Solid::Open::Above, Solid::Open::Below}) {
        const auto m = s.mesh(-1, open);
        EXPECT_NEAR(enclosed(m), 0.75 * 60 * 40 * 50, 100);
        for (const auto& p : m.nodes) EXPECT_FALSE(p[0] > 0.5 && (open == Solid::Open::Above ? p[1] : -p[1]) > 0.5);
    }
    EXPECT_NEAR(s.volume(), 60 * 40 * 50, 1000); // it is only how it is drawn
}
TEST(Solid, ARayCanGoInAndOutManyTimes) {
    // Forty grooves across a long bar: every one has to be there, and the material between them.
    Solid s = Solid::block({-10, 10, -10, 10, -100, 0});
    for (int i = 0; i < 40; ++i) s.cut({{0, 0}, {0, 4}, {1, 4}}, {}, {{-20, 8, -2.0 - 2.4 * i}, {20, 8, -2.0 - 2.4 * i}}, 1);
    for (int i = 0; i < 40; ++i) {
        EXPECT_FALSE(s.contains({0, 8, -1.5 - 2.4 * i})) << i;
        EXPECT_TRUE(s.contains({0, 8, -2.7 - 2.4 * i})) << i;
    }
    EXPECT_NEAR(enclosed(s.mesh()), 20 * 20 * 100 - 40 * 20 * 6, 150);
}

TEST(Solid, ASlopeTakesWhatTheToolPasses) {
    // Against the tool at many places along the way, for ends that are flat, round and pointed, and every kind of slope.
    std::mt19937 random(11);
    std::uniform_real_distribution<double> u(-1, 1);
    const std::vector<Polyline> tools{{{0, 0}, {0, 3}, {40, 3}}, {{0, 0}, {0.27, 1.5}, {1, 2.45}, {2, 2.9}, {3, 3}, {40, 3}}, {{0, 0}, {3, 3}, {40, 3}}, {{0, 0}, {0, 1}, {1, 3}, {5, 4}, {40, 4}}};
    for (int k = 0; k < 24; ++k) {
        const Polyline& half = tools[static_cast<std::size_t>(k) % tools.size()];
        const double tilt = k % 3 == 0 ? 0 : k % 3 == 1 ? 90 : 35, steep = k < 8 ? 1 : k < 16 ? 8 : 0.2;
        const Frame f = millFrame(tilt == 0 ? MillPlane::Front : tilt == 90 ? MillPlane::Around : MillPlane::Tilted, 20.0 * k, tilt);
        const Point3 a{2 * u(random), 2 * u(random), 3 * u(random)}, b = a + Point3{5 * u(random), 5 * u(random), steep * 4 * u(random)};
        const auto inside = [&](Point3 world) { // how deep in the tool, at the best place on the way
            const Point3 p = f.local(world);
            double most = -1e9;
            for (int i = 0; i <= 1500; ++i) {
                const Point3 q = p - lerp(a, b, i / 1500.0);
                const double d = std::hypot(q.x, q.y);
                double least = q.z; // to the end, and to every side
                for (std::size_t n = 1; n < half.size(); ++n) { const Point w = half[n] - half[n - 1]; const double l = length(w); if (w.z > 1e-9) least = std::min(least, ((q.z - half[n - 1].z) * w.x - (d - half[n - 1].x) * w.z) / l); }
                most = std::max(most, least);
            }
            return most;
        };
        Solid s = Solid::block({-9, 9, -9, 9, -9, 9}, 20'000);
        s.cut(half, f, {a, b}, 1);
        int cut = 0;
        s.eachEnd([&](Point3 p) { if (std::max({std::abs(p.x), std::abs(p.y), std::abs(p.z)}) > 8.999) return; ++cut; if (cut % 7 == 0) { EXPECT_NEAR(inside(p), 0, 0.01) << k << ": " << p.x << " " << p.y << " " << p.z; } });
        EXPECT_GT(cut, 100);
        for (int i = 0; i < 300; ++i) {
            const Point3 p{8 * u(random), 8 * u(random), 8 * u(random)};
            const double deep = inside(p);
            if (std::abs(deep) > 1.2 * s.step()) { EXPECT_EQ(s.contains(p), deep < 0) << k << ": " << p.x << " " << p.y << " " << p.z << " " << deep; }
        }
    }
}
