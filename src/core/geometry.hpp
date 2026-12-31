// Basic 2D geometry in the lathe plane. x is always a RADIUS in millimetres.
#pragma once
#include <cmath>
#include <numbers>
#include <optional>
#include <vector>

namespace nc {

struct Point {
    double z{};
    double x{};
    friend bool operator==(const Point&, const Point&) = default;
    friend Point operator+(Point a, Point b) { return {a.z + b.z, a.x + b.x}; }
    friend Point operator-(Point a, Point b) { return {a.z - b.z, a.x - b.x}; }
    friend Point operator*(Point a, double k) { return {a.z * k, a.x * k}; }
};
inline double length(Point p) { return std::hypot(p.z, p.x); }
inline double distance(Point a, Point b) { return length(a - b); }
inline Point lerp(Point a, Point b, double t) { return a + (b - a) * t; }
// A place in the frame of a spindle or of a milled surface.
struct Point3 {
    double x{}, y{}, z{};
    friend bool operator==(const Point3&, const Point3&) = default;
    friend Point3 operator+(Point3 a, Point3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
    friend Point3 operator-(Point3 a, Point3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
    friend Point3 operator*(Point3 a, double k) { return {a.x * k, a.y * k, a.z * k}; }
};
inline double dot(Point3 a, Point3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Point3 cross(Point3 a, Point3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline double length(Point3 p) { return std::sqrt(dot(p, p)); }
inline double distance(Point3 a, Point3 b) { return length(a - b); }
inline Point3 lerp(Point3 a, Point3 b, double t) { return a + (b - a) * t; }

inline double radians(double deg) { return deg * std::numbers::pi / 180.0; }
inline double degrees(double rad) { return rad * 180.0 / std::numbers::pi; }

// Straight line, or circular arc when `center` is set. "ccw" is seen with
// +Z to the right and +X up, which is G3 on the Integrex main spindle.
struct Segment {
    Point a;
    Point b;
    std::optional<Point> center;
    bool ccw{};
    friend bool operator==(const Segment&, const Segment&) = default;
    [[nodiscard]] double radius() const { return center ? distance(a, *center) : 0.0; }
    [[nodiscard]] Segment reversed() const { return {b, a, center, center && !ccw}; }
};

using Profile = std::vector<Segment>;
using Polyline = std::vector<Point>;

// Points along the segment, excluding the start point.
inline void appendPoints(const Segment& s, double tolerance, Polyline& out) {
    if (s.center) {
        const Point c = *s.center;
        const double r = s.radius();
        const double a0 = std::atan2(s.a.x - c.x, s.a.z - c.z);
        double sweep = std::atan2(s.b.x - c.x, s.b.z - c.z) - a0;
        constexpr double turn = 2.0 * std::numbers::pi;
        if (s.ccw) { while (sweep <= 1e-9) sweep += turn; }
        else { while (sweep >= -1e-9) sweep -= turn; }
        const double step = 2.0 * std::acos(std::max(0.0, 1.0 - tolerance / std::max(r, 2 * tolerance)));
        const int n = std::max(2, static_cast<int>(std::ceil(std::abs(sweep) / step)));
        for (int i = 1; i < n; ++i) {
            const double a = a0 + sweep * i / n;
            out.push_back({c.z + r * std::cos(a), c.x + r * std::sin(a)});
        }
    }
    out.push_back(s.b);
}

inline Polyline toPolyline(const Profile& profile, double tolerance) {
    Polyline out;
    if (profile.empty()) return out;
    out.push_back(profile.front().a);
    for (const Segment& s : profile) appendPoints(s, tolerance, out);
    return out;
}

// The way onto or off a cut: an arc that touches the cut, and a line that continues the arc. The angle is how
// far it turns away from the direction of the cut. Without a radius there is only a line at that angle.
struct Lead {
    bool on{false};             // off: the shortest free way is found
    double radius{1}, angle{90}, length{1};
    friend bool operator==(const Lead&, const Lead&) = default;
};
// In the order it is run. `along` is the direction of the cut at `at`, and the tool comes from its right or left side.
Profile leadPath(const Lead& lead, Point at, Point along, bool fromRight, bool exit);

// Joins loose segments end to end, whatever their order and direction.
std::vector<Profile> chain(std::vector<Segment> parts, double tolerance = 1e-4);
bool isClosed(const Profile& p, double tolerance = 1e-4);
// Edits of the corner between two lines; false when it cannot be done.
bool filletCorner(Segment& a, Segment& b, double radius, Segment& arc);
bool chamferCorner(Segment& a, Segment& b, double size, Segment& edge);
bool joinCorner(Segment& a, Segment& b); // trim or extend both to where they meet

} // namespace nc
