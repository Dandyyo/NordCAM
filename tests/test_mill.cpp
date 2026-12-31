#include "core/simulate.hpp"
#include <gtest/gtest.h>
#include <algorithm>

using namespace nc;

namespace {
Tool mill(MillForm f, double diameter) {
    Tool t;
    t.kind = ToolKind::Mill;
    t.diameter = diameter;
    t.setMillForm(f);
    return t;
}
double radiusAt(const Tool& t, double z) {
    const Polyline p = t.millProfile();
    for (std::size_t i = 1; i < p.size(); ++i) if (z <= p[i].z && p[i].z > p[i - 1].z) return lerp(p[i - 1], p[i], (z - p[i - 1].z) / (p[i].z - p[i - 1].z)).x;
    return p.back().x;
}
} // namespace

TEST(Mill, EveryFormIsUsableInEverySize) {
    for (int f = 0; f < kMillForms; ++f)
        for (const double d : {1.0, 3.0, 6.0, 10.0, 16.0, 50.0}) {
            const Tool t = mill(static_cast<MillForm>(f), d);
            // A corner rounding tool has to be larger than its radius, and large threads need a wider tool than 1 mm.
            if (d < 6 && (t.mill.form == MillForm::CornerRound || t.threadMill())) continue;
            EXPECT_EQ(t.problem(), "") << f << " " << d;
            const Polyline p = t.millProfile();
            EXPECT_EQ(p.front().z, 0);
            EXPECT_EQ(p.front().x, 0);
            EXPECT_TRUE(std::ranges::is_sorted(p, {}, &Point::z)) << f << " " << d;
            EXPECT_LE(p.back().z, t.edgeLength + 1e-9);
            EXPECT_FALSE(t.outline().empty());
        }
}
TEST(Mill, TheFormsHaveTheShapeTheyAreNamedAfter) {
    EXPECT_NEAR(radiusAt(mill(MillForm::Ball, 10), 5), 5, 1e-6);
    EXPECT_NEAR(radiusAt(mill(MillForm::Ball, 10), 1), 3, 0.01);        // 3-4-5
    Tool bull = mill(MillForm::Bull, 10);
    bull.mill.corner = 2;
    EXPECT_NEAR(radiusAt(bull, 0.8), 3 + 1.6, 0.01);                    // 2 mm radius, 1.2 from its middle
    Tool chamfer = mill(MillForm::Chamfer, 10);
    chamfer.mill.tip = 2;
    EXPECT_NEAR(radiusAt(chamfer, 3), 4, 1e-6);                         // 90 degrees: as far out as back
    Tool lolly = mill(MillForm::Lollipop, 10);
    lolly.mill.neck = 6;
    EXPECT_NEAR(lolly.millProfile().back().z, 9, 1e-6);                 // where the ball meets the neck
    EXPECT_NEAR(lolly.millProfile().back().x, 3, 1e-6);
    Tool round = mill(MillForm::CornerRound, 10);
    round.mill.corner = 3; round.mill.tip = 4;
    EXPECT_NEAR(radiusAt(round, 3), 5, 1e-6);
    // Every point of the hollow is one radius from the middle of the corner that it makes.
    for (const Point p : round.millProfile()) { if (p.z > 0 && p.z < 3) { EXPECT_NEAR(std::hypot(p.z, p.x - 5), 3, 1e-6); } }
    Tool taper = mill(MillForm::Taper, 4);
    taper.mill.corner = 0; taper.mill.angle = 45; taper.mill.cut = 10;
    EXPECT_NEAR(taper.largest(), 24, 1e-6);
    const Tool dove = mill(MillForm::Dovetail, 20);
    EXPECT_NEAR(dove.millProfile().back().x, 10 - dove.mill.cut / std::tan(radians(60)), 1e-6);
}
TEST(Mill, AThreadMillHasTheToothOfItsPitch) {
    Tool t = mill(MillForm::ThreadMulti, 8);
    t.pitchMax = 1.5; t.mill.rows = 4;
    t.fitThreadMill();
    EXPECT_NEAR(t.toothHeight, 0.57733 * 1.5, 1e-6);
    const Polyline p = t.millProfile();
    EXPECT_NEAR(p.back().z, 3 * 1.5 + t.tipFlat + 2 * t.toothHeight * std::tan(radians(30)), 1e-6);
    EXPECT_LE(t.tipFlat + 2 * t.toothHeight * std::tan(radians(30)), 1.5 + 1e-9);
    // One tooth for several pitches: narrow enough for the finest, high enough for the coarsest.
    Tool one = mill(MillForm::ThreadSingle, 8);
    one.pitchMin = 0.5; one.pitchMax = 1.5;
    one.fitThreadMill();
    EXPECT_LT(one.tipFlat, t.tipFlat);
    EXPECT_GT(one.toothHeight, t.toothHeight);
    one.toothHeight = 4;
    EXPECT_NE(one.problem(), "");
}
TEST(Mill, SpeedAndFeedStopAtTheLimit) {
    Tool t = mill(MillForm::End, 10);
    EXPECT_EQ(t.millRpm(12000), 0);
    t.mill.speed = 100; t.mill.feed = 0.05; t.mill.teeth = 4;
    EXPECT_NEAR(t.millRpm(12000), 3183, 0.5);
    EXPECT_NEAR(t.millFeed(12000), 3183 * 0.2, 0.5);
    EXPECT_EQ(t.millRpm(2000), 2000);
    Tool tap = mill(MillForm::Tap, 10);
    tap.pitchMax = 1.5; tap.mill.speed = 10;
    EXPECT_NEAR(tap.millFeed(0), 318 * 1.5, 0.5);
}
TEST(Mill, WhatCannotBeMadeIsRefused) {
    Tool t = mill(MillForm::Bull, 10);
    t.mill.corner = 6;
    EXPECT_NE(t.problem(), "");
    t = mill(MillForm::End, 10);
    t.edgeLength = 5;
    EXPECT_NE(t.problem(), "");
    t = mill(MillForm::Own, 10);
    t.mill.drawn = {{0, 5}, {4, 5}, {3, 8}};
    EXPECT_NE(t.problem(), "");
    t.mill.drawn = {{0, 5}, {4, 5}, {4, 2}, {9, 2}};
    EXPECT_EQ(t.problem(), "");
    EXPECT_NEAR(t.largest(), 10, 1e-9);
}
TEST(Mill, ItIsNotATurningTool) {
    Job job;
    job.tools = {mill(MillForm::End, 10)};
    Operation op;
    op.toolId = 0;
    job.operations = {op};
    EXPECT_EQ(calculate(job).at(0).error, "A milling tool cannot be used for turning.");
}
