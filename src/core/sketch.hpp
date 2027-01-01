// Connected geometry. Lines are endless and circles are whole until points
// trim them, so a finished shape is always linked and ready for machining.
#pragma once
#include "core/region.hpp"
#include <array>
#include <expected>
#include <functional>
#include <string>

namespace nc {

enum class Approach;
enum class Kind { Point, Line, Circle, Curve };
enum class PointState { Plain, Terminator, Connector };

struct Element {
    int id{0};                  // the label number, in order of creation
    Kind kind{Kind::Point};
    int group{0};
    int plane{0};
    double depth{0};            // along D of the coordinate system
    Point p;                    // the point, a point on the line, or the centre
    double angle{0};            // lines, radians
    double radius{0};
    bool ccw{true};             // direction of an arc
    bool major{false};          // use the longer side of a trimmed circle
    bool air{false};            // "air" instead of "wall"
    bool rapid{false};
    Polyline curve;
    std::array<int, 2> links{}; // points: the features they join
    [[nodiscard]] Point dir() const { return {std::cos(angle), std::sin(angle)}; }
    [[nodiscard]] bool feature() const { return kind != Kind::Point; }
    [[nodiscard]] bool linkedTo(int feature) const { return links[0] == feature || links[1] == feature; }
    [[nodiscard]] PointState state() const { return links[0] && links[1] ? PointState::Connector : links[0] || links[1] ? PointState::Terminator : PointState::Plain; }
    [[nodiscard]] std::string label() const;
};

struct Connection {
    enum { Done, Disconnected, Choose, Failed } result{Failed};
    std::vector<Point> choices; // possible connection points
    std::string error;
};

enum class ChamferBy { Side, Depth, Length };
struct OrderedShape {
    std::vector<int> features;
    std::vector<Profile> parts; // one per feature
    bool closed{false};
    [[nodiscard]] Profile profile() const;
};

struct Sketch {
    std::vector<Element> items;
    int nextId{1};

    // New elements are created in this group and plane.
    int group{0}, plane{0};
    double depth{0};

    [[nodiscard]] const Element* find(int id) const;
    [[nodiscard]] Element* find(int id);
    int add(Element e);
    int point(Point p);
    int line(Point p, double angle);
    int line(Point a, Point b);
    int circle(Point centre, double radius);
    int curve(Polyline points);
    // A finished shape: features joined by connectors, open ends terminated.
    std::vector<int> shape(const Profile& p, bool closed);
    std::vector<int> shape(const Profile& p) { return shape(p, isClosed(p, 1e-3)); }

    [[nodiscard]] std::vector<int> pointsOn(int feature) const; // connectors and terminators, at most two
    [[nodiscard]] bool trimmed(int feature) const;
    // The visible part; empty for an untrimmed line. Arcs stay below 180 degrees.
    [[nodiscard]] Profile segments(int feature) const;
    [[nodiscard]] OrderedShape connected(int feature) const;
    [[nodiscard]] std::vector<Profile> shapes(int group) const;  // everything in a workgroup that can be machined
    [[nodiscard]] bool liesOn(int feature, Point p, double tolerance = 1e-4) const;

    // The Connect/Disconnect button.
    Connection connect(const std::vector<int>& selection, const std::vector<Point>& chosen = {});
    void erase(const std::vector<int>& ids);
    void reverse(int arc);
    // Moves, turns, mirrors or scales; joints to elements that stay are broken.
    void apply(const std::vector<int>& ids, const std::function<Point(Point)>& map);
    std::vector<int> copy(const std::vector<int>& ids); // joints between the copies are kept
    void detach(const std::vector<int>& ids);
    [[nodiscard]] std::vector<int> withPoints(const std::vector<int>& ids) const; // adds the trimming points
    std::expected<std::vector<int>, std::string> fillet(int connector, double radius);
    std::expected<std::vector<int>, std::string> chamfer(int connector, double size, ChamferBy by);

private:
    void through(int arc, Point on);
    void replaceCorner(int connector, int a, int b, Point onA, Point onB, int middle);
};

// ---- Places on a profile, for the machining markers ----
struct OnProfile { std::size_t segment{0}; double t{0}; Point p; };
OnProfile nearest(const Profile& p, Point q);
Profile between(const Profile& p, Point a, Point b); // the part from a to b, in the profile's direction
// The machining markers: two places on a profile, and how far the cut goes past them. Past the shape a
// line goes straight on, and an arc follows its circle.
struct Markers {
    Point a, b;
    double beyondA{0}, beyondB{0};
    friend bool operator==(const Markers&, const Markers&) = default;
};
bool wholeWay(const Profile& p, const Markers& m);  // a closed shape with both at the same place
Markers inOrder(const Profile& p, Markers m);       // the start comes first; a marker inside the shape loses nothing
// The same places on a line that may run the other way now; nothing is lost of what is past the shape.
Markers markersOn(const Profile& p, const Markers& m);
Profile markedLine(const Profile& p, const Markers& m); // what is cut, with the parts outside the shape
// The outline of the material for that cut. Beyond a marker that is outside the shape there is nothing more of it.
Profile markedMaterial(const Profile& p, const Markers& m);
// A marker dragged to a place: on the profile, or past its own end of it. Less than `snap` past the end is the end.
// Held at its circle it stays on its own line or arc, and can leave it there; held at its square it goes to the
// line or arc that is nearest, and stands at the end of it.
// The start stays the start: on an open line the other marker goes out of the way, to the end of the line or arc that
// the moved one stands on. `m` is where they were when the mouse took hold.
enum class MarkerGrip { Free, Circle, Square };
Markers placeMarker(const Profile& p, Markers m, bool end, Point at);
Markers dragMarker(const Profile& p, Markers m, bool end, Point to, double snap, MarkerGrip grip = MarkerGrip::Free);
// "Move Start/End Point to": how far past (+) or inside (-) the end of its own line or arc a marker is.
double markerNumber(const Profile& p, const Markers& m, bool end);
std::expected<Markers, std::string> moveMarker(const Profile& p, Markers m, bool end, double number);
// The material a cutting shape stands for, seen from its spindle. `profile` is in that frame.
struct CutShape { Region region; std::vector<Segment> arcs; };
std::expected<CutShape, std::string> cutShape(Profile profile, bool inside, const Region& stock);
std::expected<CutShape, std::string> cutShape(Profile line, Approach way, const Region& stock); // an open one runs as cuttingLine() makes it
Profile frontFirst(Profile p, bool inside); // starts at the front face
// The line a turning tool follows, in the direction it goes: outside and inside from the front, and across the front from
// the outside in. A closed shape is opened along the centre line, or else at its back.
Profile cuttingLine(Profile p, Approach way);

// ---- Constructions; several answers mean that the user has to choose ------
std::vector<Point> intersections(const Element& a, const Element& b);
struct LineAnswer { Point p; double angle; Point from, to; };
std::vector<LineAnswer> tangentLines(Point c1, double r1, Point c2, double r2); // a radius of 0 is a point
struct CircleAnswer { Point centre; double radius; };
std::vector<CircleAnswer> tangentCircles(const Element& a, const Element& b, double radius);
std::vector<CircleAnswer> tangentCircles(const Element& a, const Element& b, const Element& c);

// ---- Shapes -----------------------------------------------------------------
Profile roundedPolygon(const Polyline& corners, double fillet);
Profile rectangleShape(Point centre, double h, double v, double fillet);
Profile polygonShape(Point centre, int sides, double distance, bool toFlat, double fillet);
Polyline ellipseShape(Point centre, double rh, double rv);
// Two shapes, one on each side; an open or closed profile.
std::expected<std::vector<Profile>, std::string> offsetShape(const Profile& p, double distance, bool square);

struct Gear {
    double pressureAngle{20}, pitchDiameter{50};
    int teeth{25};
    double addendum{2}, dedendum{2.5}, topFillet{0}, rootFillet{0.5};
    double toothWidth{0};       // 0 = half of the circular pitch
    bool internal{false};
};
std::expected<Polyline, std::string> gearTooth(const Gear& g, double tolerance);
enum class CamMotion { UniformVelocity, Harmonic, Cycloid, ModifiedSine };
Polyline camShape(CamMotion m, double r0, double r1, double startDegrees, double endDegrees, bool cw, double tolerance);

enum class Combine { Union, Subtract, Intersect };
std::expected<std::vector<Profile>, std::string> combineShapes(const std::vector<Profile>& closed, Combine how);
// Pieces of `p` inside or outside a closed shape.
std::vector<Profile> trimShape(const Profile& p, const Profile& closed, bool keepInside);
std::vector<Profile> sliceShapes(const std::vector<Profile>& shapes);

// ---- Curves -----------------------------------------------------------------
enum class Blending { ChordLength, Uniform, Foley, Centripetal };
Polyline lineFit(const Polyline& p, double tolerance, bool closed);
Polyline curveFit(const Polyline& p, double tolerance, bool closed, Blending b);
Polyline controlCurve(const Polyline& control);

} // namespace nc
