// A model seen along a milling tool: how far down the tool can go at every place before it touches the model, where it
// can be at one height, and how high the stock stands. Everything is in the plane of the operation (see Frame), where a
// Point has X in `z` and Y in `x`, as in the shapes of milling.
#pragma once
#include "core/milling.hpp"
#include <algorithm>
#include <functional>

namespace nc {

// The end of a tool as it meets a model from above: flat in the middle, then a radius, and then straight up or out in a
// cone. Whatever is wider or narrower higher up is taken as straight up from the widest place.
struct Nose {
    double flat{0}, corner{0};
    double slope{90};           // of the side, degrees; the radius goes no further than it
    double radius{0};           // the widest place
    static Nose of(const Tool& t);
    // Away from walls only, so that something is left on them; or the same distance everywhere, which also lifts the tip by it.
    // Less than nothing makes it smaller.
    [[nodiscard]] Nose wider(double by) const { return {flat + by, corner, slope, radius + by}; }
    [[nodiscard]] Nose thicker(double by) const { return {std::max(0.0, flat + std::min(0.0, corner + by)), std::max(0.0, corner + by), slope, std::max(0.0, radius + by)}; }
    [[nodiscard]] double rise(double d) const;       // from the tip to the edge at this distance from the axis
    [[nodiscard]] double reach(double tilt) const;   // how far from the axis it touches a surface that leans this much, radians
};

// The plane of an operation at one of its places. On a machine without a C axis the shapes are turned around a point instead.
Frame placeFrame(const Milling& m, double angle, const Machine& machine);

struct Grid {
    double x0{0}, y0{0}, step{1};
    int nx{0}, ny{0};
    static Grid over(const Box& b, double step, std::size_t most = 400'000); // with an edge around it; coarser when there would be too many
    [[nodiscard]] Point at(int i, int j) const { return {x0 + i * step, y0 + j * step}; }
    [[nodiscard]] std::size_t index(int i, int j) const { return static_cast<std::size_t>(j) * static_cast<std::size_t>(nx) + static_cast<std::size_t>(i); }
    [[nodiscard]] std::size_t size() const { return static_cast<std::size_t>(nx) * static_cast<std::size_t>(ny); }
};
inline constexpr double kNothing = -1e9; // the height where there is nothing under the tool

class Relief {
public:
    struct Touch {
        double height{kNothing};  // of the tip
        Point3 at{}, normal{0, 0, 1}; // where it touches, and the way out of the model there
        int face{-1};             // of the model
        bool edge{false};         // on a sharp edge or a corner, so that the tool rolls around it
        bool border{false};       // on an edge where the chosen faces end
    };
    // With `faces` only those of the model are there, and nothing else is in the way.
    Relief(const ModelMesh& mesh, const Frame& f, const Nose& n, const std::vector<int>& faces = {});
    [[nodiscard]] double height(Point p) const { return touch(p).height; } // the tip rests on the model here
    // Only what makes the tool stand higher than `over`, and as if the model was cut off at the height `under`.
    [[nodiscard]] Touch touch(Point p, double over = kNothing, double under = 1e18) const;
    [[nodiscard]] std::vector<double> heights(const Grid& g) const;
    // Where the tip can be at this height. `at` has the heights at the nodes.
    [[nodiscard]] Region free(const Grid& g, const std::vector<double>& at, double height) const;
    // Where it cannot be. For a nose without a size this is the model itself, from the height and up.
    [[nodiscard]] Region above(const Grid& g, const std::vector<double>& at, double height) const;
    [[nodiscard]] const std::optional<Box>& bounds() const { return bounds_; } // of the model, seen along the tool
    [[nodiscard]] std::pair<double, double> span(Point way) const; // from the first to the last of it in a direction
    [[nodiscard]] double top() const { return top_; }
    [[nodiscard]] double bottom() const { return bottom_; }
    [[nodiscard]] Region shadow() const;             // of the model, seen along the tool
    [[nodiscard]] std::vector<double> flats(double least) const; // the heights with more level surface than this, from the top

private:
    struct Face {
        std::array<Point3, 3> p;
        Point3 n;                 // up
        double top;
        int face;
        std::array<bool, 3> edge, sharp, border; // the edges that are tried here: what two faces share is tried once
        std::array<bool, 3> corner, sharpCorner, borderCorner;
    };
    std::vector<Face> faces_;
    Nose nose_;
    std::optional<Box> bounds_;
    double top_{kNothing}, bottom_{0};
    // The faces that the tool can touch from anywhere in a cell, the highest first.
    double x0_{0}, y0_{0}, cell_{1};
    int nx_{0}, ny_{0};
    std::vector<std::uint32_t> from_, list_;
};

// The work is shared by the processors. Every item is on its own, so the answer does not depend on how many there are.
void inParallel(int count, const std::function<void(int)>& f);

// Around everything where `in` says yes, within `fine`. `nodes` has the answers in the grid, and what is narrower than that can be
// missed. Without `in` the border is halfway between the nodes.
Region outlineOf(const Grid& g, const std::vector<char>& nodes, const std::function<bool(Point)>& in, double fine = 0.002);
std::vector<char> nodesIn(const Region& r, const Grid& g);
// How high the workpiece stands at the nodes, seen along the tool.
std::vector<double> stockTop(const Solid& s, const Frame& f, const Grid& g);
// The part of it that stands over a height, with this much around it: half a step makes it a little too large rather than too small.
Region standing(const Grid& g, const std::vector<double>& top, double height, double more);
// The heights after the tool has gone along a line.
void cutTop(std::vector<double>& top, const Grid& g, const Nose& n, Point3 from, Point3 to);

} // namespace nc
