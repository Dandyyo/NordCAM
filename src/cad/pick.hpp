// What belongs together on a model: a whole hole, the outline round a pocket, faces that run into each other.
#pragma once
#include "cad/holes.hpp"
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS_Edge.hxx>
#include <map>
#include <memory>

namespace nc::cad {

using Pieces = std::vector<TopoDS_Shape>; // faces or edges of one model

enum class Form { Flat, Hole, Round, Cone, Fillet, Ball, Free, Line, Circle, Arc, Curve, Outline, Corner, Model };
// What there is to say about something that is picked, in the coordinates of the model.
struct What {
    Form form{Form::Free};
    int count{1};                       // faces, or edges in an outline
    int loops{1};                       // of several edges: how many lines they make that do not touch
    std::optional<double> diameter, radius, length, angle; // the angle of a cone is to its axis; that of a flat face is between it and the front
    bool through{false};                // a hole that is open at both ends
    bool inside{false};                 // the material is around it
    bool closed{false};                 // an outline that comes back to where it starts
    bool turned{false};                 // around the spindle
    gp_Pnt at;                          // on it; the mouth of a hole
    gp_Dir way{0, 0, 1};                // straight out of a flat face or a hole
};
// Why some pieces belong together with the one that was picked.
enum class Together { LikeHoles, SameDiameter, Outline, Chain, Smooth, Pocket, Level, SameRadius };
struct Group { Together how; Pieces shapes; int count; }; // holes are counted as whole ones

// It is made once for a model, and then asked every time the mouse moves. What takes time is found when it is needed.
class PartMap {
public:
    explicit PartMap(const TopoDS_Shape& shape);
    // All the faces of the hole that a face or an edge belongs to. Nothing when it is not in a hole.
    [[nodiscard]] Pieces hole(const TopoDS_Shape& p) const;
    [[nodiscard]] double holeDiameter(const TopoDS_Shape& p) const; // or 0; much quicker than what()
    // The edges round a shape, from one of them. It is looked for in the planes across `ways`, the most important first.
    [[nodiscard]] Pieces outline(const TopoDS_Shape& edge, const std::vector<gp_Dir>& ways) const;
    [[nodiscard]] TopoDS_Shape nearestEdge(const TopoDS_Shape& face, const gp_Pnt& to) const;
    // What belongs together with something that is picked, the likeliest first. Groups with only that are left out.
    [[nodiscard]] std::vector<Group> around(const Pieces& p, const std::vector<gp_Dir>& ways) const;
    [[nodiscard]] What what(const Pieces& p) const;
    // Everything on the model that is worth a line in a list, sorted: holes, flat faces, what is round, fillets and the rest.
    struct Found { What what; std::vector<Pieces> each; };
    [[nodiscard]] std::vector<Found> found() const;

private:
    enum class Bend { Convex, Concave, Smooth, Open };
    [[nodiscard]] Bend bend(int edge) const;
    [[nodiscard]] int holeOf(const TopoDS_Shape& p) const; // or -1
    [[nodiscard]] const RoundHole& asHole(int bore) const;
    [[nodiscard]] std::vector<int> likeHoles(int bore, bool depth) const;
    [[nodiscard]] Pieces piecesOf(const std::vector<int>& bores) const;
    template <class Cross> [[nodiscard]] Pieces flood(const TopoDS_Shape& from, Cross cross) const;
    [[nodiscard]] Pieces walk(const TopoDS_Edge& from, const std::optional<gp_Dir>& across, bool& closed) const;

    TopoDS_Shape shape_;
    TopTools_IndexedMapOfShape faces_, edges_;
    TopTools_IndexedDataMapOfShapeListOfShape edgeFaces_, vertexEdges_;
    Pieces all_;                        // the faces in the same order
    std::vector<Bore> bores_;
    std::vector<Pieces> holes_;         // of each bore, with the point of the drill
    std::map<int, int> boreOfFace_;     // from the number of the face
    mutable std::map<int, Bend> bends_;
    mutable std::map<int, RoundHole> known_;
    mutable std::shared_ptr<BRepClass3d_SolidClassifier> inside_;
};

// Picked faces in heaps that hang together.
std::vector<Pieces> heaps(const Pieces& faces);
// Picked faces without the walls that stand on another one of them, so that a whole pocket is worked from its floor.
// `sideways`: the tool also comes in from other sides than the front.
Pieces withoutWalls(const Pieces& faces, const gp_Dir& front, bool sideways = true);
// The edges at the foot of walls that hang together: of a hole, a pocket or something round that stands up.
// Nothing for flats on the outside, what a lathe turns, and walls that end at different heights.
Pieces footOfWalls(const Pieces& heap, const gp_Ax1& spindle);
// The same for a tool that comes along a chosen way: the flat faces that look straight at it, and the foot of the walls along it.
Pieces facingAlong(const Pieces& faces, const gp_Dir& up);
Pieces footAlong(const Pieces& heap, const gp_Dir& up);
double lowestAlong(const Pieces& shapes, const gp_Dir& up), highestAlong(const Pieces& shapes, const gp_Dir& up); // from the zero point

} // namespace nc::cad
