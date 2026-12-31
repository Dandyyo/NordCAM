// Solid modelling, STEP/STL exchange and turning profiles, on top of Open CASCADE.
#pragma once
#include "core/region.hpp"
#include "core/simulate.hpp"
#include <Poly_Triangulation.hxx>
#include <TopoDS_Shape.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>
#include <gp_Trsf.hxx>
#include <expected>
#include <filesystem>
#include <string>

namespace nc::cad {

template <class T> using Result = std::expected<T, std::string>;

Result<TopoDS_Shape> importFile(const std::filesystem::path& file); // step, stl, iges, brep
Result<void> exportFile(const TopoDS_Shape& shape, const std::filesystem::path& file);

// A coordinate system (CS): geometry lives in its H/V plane. Point.z is H and
// Point.x is V. The default is the lathe plane: H = Z, V = X (radius).
struct Plane {
    std::string name{"ZX"};
    gp_Pnt origin{0, 0, 0};
    gp_Dir h{0, 0, 1};
    gp_Dir v{1, 0, 0};
    [[nodiscard]] gp_Dir normal() const { return h.Crossed(v); }
    [[nodiscard]] gp_Trsf toWorld() const;
    [[nodiscard]] gp_Pnt at(Point p) const;
    [[nodiscard]] Point local(const gp_Pnt& p) const; // projected along the normal
};
Result<Plane> planeFrom(const TopoDS_Shape& planarFace);
Result<Plane> planeOf(const std::vector<TopoDS_Shape>& edges, const gp_Trsf& spindle); // the plane they all lie in; a single line is in the front or on the side
// Edges on a cylinder around the spindle, rolled out flat: the length from the zero point is Z, and the length around it is X.
// The middle of them lies at `angle`, seen from the spindle. A shape that goes all the way round is open.
struct Rolled { double radius{0}, angle{0}; std::vector<Segment> segments; };
Result<Rolled> rolledOut(const std::vector<TopoDS_Shape>& picked, const gp_Trsf& toSpindle);
std::vector<bool> filled(const TopoDS_Shape& s, const std::vector<gp_Pnt>& at); // whether there is material at these places
Result<Plane> planeFrom(const gp_Pnt& origin, const gp_Pnt& onH, const gp_Pnt& onV);

// Revolves around the H axis of the plane; extrudes along its normal.
Result<TopoDS_Shape> revolve(const std::vector<Profile>& loops, double degrees = 360.0, const Plane& plane = {});
Result<TopoDS_Shape> extrude(const std::vector<Profile>& loops, double length, const Plane& plane = {});

// Geometry taken out of a model, in the H/V coordinates of any plane.
struct Extracted { std::vector<Segment> segments; std::vector<Point> points; };
Result<Extracted> section(const TopoDS_Shape& s, const Plane& plane);             // cut through the model
Result<Extracted> spun(const TopoDS_Shape& s, const Plane& plane, int sections);  // outline around the H axis
Result<Extracted> project(const std::vector<TopoDS_Shape>& picked, const Plane& plane); // edges, faces, vertices
TopoDS_Shape toShape(const Segment& s, const Plane& plane); // edge, or vertex for a point
Result<TopoDS_Shape> cylinder(double diameter, double length, double zBack);
Result<TopoDS_Shape> box(double dx, double dy, double dz, gp_XYZ corner);

enum class Boolean { Add, Cut, Common };
Result<TopoDS_Shape> combine(const TopoDS_Shape& a, const TopoDS_Shape& b, Boolean op);
Result<TopoDS_Shape> fillet(const TopoDS_Shape& s, const std::vector<TopoDS_Shape>& edges, double radius);
Result<TopoDS_Shape> chamfer(const TopoDS_Shape& s, const std::vector<TopoDS_Shape>& edges, double size);
Result<TopoDS_Shape> transform(const TopoDS_Shape& s, const gp_Trsf& t);
Result<TopoDS_Shape> move(const TopoDS_Shape& s, gp_XYZ offset);
Result<TopoDS_Shape> rotate(const TopoDS_Shape& s, char axis, double degrees);
Result<TopoDS_Shape> mirror(const TopoDS_Shape& s, char planeNormal);

// Finds the main turning axis, puts it on Z and the front face at Z = 0.
Result<TopoDS_Shape> alignToSpindle(const TopoDS_Shape& s);

struct TurnProfile {
    std::vector<Profile> loops; // closed half section, x = radius
    double length{};
    double zFront{};
    double maxDiameter{};
};
// Half section at an angle around the spindle axis.
Result<TurnProfile> turningProfile(const TopoDS_Shape& s, double degrees = 0.0);

// Union of the half sections all the way round: the shape a turned blank must
// keep so that later milling has material everywhere.
struct TurnEnvelope { Region part; std::vector<Segment> arcs; double length{}; double maxDiameter{}; };
Result<TurnEnvelope> turningEnvelope(const TopoDS_Shape& s, int sections);

// Where a picked face, edge or point lies in the turned half section, as points (z, radius).
struct Touched { std::vector<Point> points; bool flat{false}; }; // flat: a face square to the spindle
Touched touched(const TopoDS_Shape& picked);
int corners(const TopoDS_Shape& s); // how detailed a model is; the envelope takes a section for each

// Display mesh of a region revolved around Z, with flat caps when open.
// With thread cuts, `r` is the stock without the grooves and the grooves are laid in as real helixes.
Handle(Poly_Triangulation) revolvedMesh(const Region& r, double startDegrees, double sweepDegrees, const std::vector<ThreadCut>& cuts = {});

struct Extents { gp_XYZ lo, hi; };
Extents extents(const TopoDS_Shape& s);
double volume(const TopoDS_Shape& s);
// Millimetres all the way. A sheet has no volume, and its centre is that of the surface.
struct Physical { double volume{0}, area{0}; gp_XYZ centre; int faces{0}, edges{0}; bool solid{false}; };
Physical physical(const TopoDS_Shape& s);
bool sound(const TopoDS_Shape& s); // no faults in the model

std::string toText(const TopoDS_Shape& s);
Result<TopoDS_Shape> fromText(const std::string& text);

// What can be read off a point, an edge or a face of a shape, in the frame of the shape. The lathe axis is Z.
struct Reading {
    gp_Pnt at;                          // the point, the centre of a circle on the axis, or the end or corner closest to the click
    std::optional<double> diameter;     // of a whole circle, or of what is turned around the axis
    std::optional<double> radius;       // of an arc, a circle or a cylinder
    std::optional<double> length;       // of a line, or along the axis of what is turned
    std::optional<double> angle;        // between the axis and a line or a cone, in degrees from 0 to 90
};
Reading read(const TopoDS_Shape& s, const gp_Pnt& click);
} // namespace nc::cad
