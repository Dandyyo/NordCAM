#include "cad/shapes.hpp"
#include "core/turning.hpp"
#include "core/progress.hpp"
#include "core/offset.hpp"
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <GCPnts_AbscissaPoint.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepBuilderAPI_MakeSolid.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_Sewing.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepClass_FaceClassifier.hxx>
#include <BRepFilletAPI_MakeChamfer.hxx>
#include <BRepFilletAPI_MakeFillet.hxx>
#include <BRepGProp.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepPrimAPI_MakeRevol.hxx>
#include <BRepTools.hxx>
#include <BRepTools_WireExplorer.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <GCPnts_QuasiUniformDeflection.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <GProp_GProps.hxx>
#include <IGESControl_Reader.hxx>
#include <Interface_Static.hxx>
#include <Message.hxx>
#include <Message_Messenger.hxx>
#include <Poly_Triangulation.hxx>
#include <RWStl.hxx>
#include <STEPControl_Reader.hxx>
#include <STEPControl_Writer.hxx>
#include <ShapeFix_Shape.hxx>
#include <ShapeUpgrade_UnifySameDomain.hxx>
#include <Standard_Failure.hxx>
#include <StlAPI_Writer.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <algorithm>
#include <array>
#include <future>
#include <map>
#include <sstream>
#include <thread>

namespace nc::cad {
namespace {

// Open CASCADE reports failure with exceptions; none may leave this layer.
template <class F> auto guarded(F&& f) -> decltype(f()) {
    static const bool quiet = [] { Message::DefaultMessenger()->ChangePrinters().Clear(); return true; }();
    (void)quiet;
    try {
        return f();
    } catch (const Standard_Failure& e) {
        const char* text = e.GetMessageString();
        return std::unexpected(std::string("Geometry error: ") + (text && *text ? text : "unknown"));
    } catch (const std::exception& e) {
        return std::unexpected(std::string("Error: ") + e.what());
    }
}

gp_Pnt to3d(Point p) { return {p.x, 0.0, p.z}; }

std::string extension(const std::filesystem::path& f) {
    std::string e = f.extension().string();
    std::ranges::transform(e, e.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return e;
}
std::string utf8(const std::filesystem::path& f) {
    const auto u = f.u8string();
    return {u.begin(), u.end()};
}

Result<TopoDS_Shape> checked(TopoDS_Shape s) {
    if (s.IsNull()) return std::unexpected("The operation gave no shape.");
    if (!TopExp_Explorer(s, TopAbs_FACE).More()) return std::unexpected("The operation gave an empty shape.");
    return s;
}

Result<TopoDS_Shape> meshToSolid(const Handle(Poly_Triangulation)& mesh) {
    if (mesh.IsNull() || mesh->NbTriangles() == 0) return std::unexpected("The STL file has no triangles.");
    if (mesh->NbTriangles() > 60000) return std::unexpected("The STL file has more than 60000 triangles. Reduce the mesh first.");
    BRepBuilderAPI_Sewing sewing(1e-4);
    for (int i = 1; i <= mesh->NbTriangles(); ++i) {
        int a = 0, b = 0, c = 0;
        mesh->Triangle(i).Get(a, b, c);
        const gp_Pnt pa = mesh->Node(a), pb = mesh->Node(b), pc = mesh->Node(c);
        if (gp_Vec(pa, pb).Crossed(gp_Vec(pa, pc)).Magnitude() < 1e-10) continue;
        BRepBuilderAPI_MakePolygon poly(pa, pb, pc, true);
        if (!poly.IsDone()) continue;
        BRepBuilderAPI_MakeFace face(poly.Wire(), true);
        if (face.IsDone()) sewing.Add(face.Face());
    }
    sewing.Perform();
    TopoDS_Shape shape = sewing.SewedShape();
    BRepBuilderAPI_MakeSolid solid;
    int shells = 0;
    for (TopExp_Explorer e(shape, TopAbs_SHELL); e.More(); e.Next()) { solid.Add(TopoDS::Shell(e.Current())); ++shells; }
    if (shells > 0 && solid.IsDone()) {
        TopoDS_Solid s = solid.Solid();
        GProp_GProps g;
        BRepGProp::VolumeProperties(s, g);
        if (g.Mass() < 0) s.Reverse();
        shape = s;
    }
    ShapeUpgrade_UnifySameDomain unify(shape, true, true, false);
    unify.SetAngularTolerance(1e-4);
    unify.Build();
    return checked(unify.Shape());
}

Result<TopoDS_Shape> faceFrom(const std::vector<Profile>& loops) {
    std::vector<TopoDS_Wire> wires;
    std::vector<double> size;
    std::vector<Region> rooms;
    std::vector<Profile> shapes;
    for (const Profile& loop : loops) {
        if (loop.empty()) continue;
        if (distance(loop.front().a, loop.back().b) > 1e-4) return std::unexpected("The outline is not closed.");
        BRepBuilderAPI_MakeWire wire;
        for (std::size_t i = 0; i < loop.size(); ++i) {
            const Segment& s = loop[i];
            const Point end = i + 1 < loop.size() ? loop[i + 1].a : loop.front().a;
            if (distance(s.a, end) < 1e-7) continue;
            if (s.center) {
                Polyline mid;
                appendPoints(s, s.radius() * 0.3, mid);
                const GC_MakeArcOfCircle arc(to3d(s.a), to3d(mid[mid.size() / 2 - (mid.size() > 1 ? 1 : 0)]), to3d(end));
                if (!arc.IsDone()) return std::unexpected("An arc in the outline is not valid.");
                wire.Add(BRepBuilderAPI_MakeEdge(arc.Value()).Edge());
            } else {
                wire.Add(BRepBuilderAPI_MakeEdge(to3d(s.a), to3d(end)).Edge());
            }
            if (!wire.IsDone()) return std::unexpected("The outline is not connected.");
        }
        Polyline p = toPolyline(loop, 0.05);
        p.pop_back();
        const double a = area({p});
        if (std::abs(a) < 1e-9) continue;
        bool again = false; // drawn twice
        for (std::size_t k = 0; k < rooms.size() && !again; ++k) again = std::abs(size[k] - std::abs(a)) < 1e-3 * size[k] && std::ranges::all_of(p, [&](Point q) { return distanceTo(shapes[k], q) < 1e-3; });
        if (again) continue;
        shapes.push_back(loop);
        if (a < 0) std::ranges::reverse(p);
        size.push_back(std::abs(a));
        rooms.push_back({std::move(p)});
        wires.push_back(wire.Wire());
    }
    if (wires.empty()) return std::unexpected("There is no closed outline.");
    const gp_Pln plane(gp_Pnt(0, 0, 0), gp_Dir(0, 1, 0));
    // Shapes inside each other are material and hole in turn. Those beside each other are faces of their own.
    const auto within = [&](std::size_t i, std::size_t k) { return size[k] > size[i] && std::ranges::any_of(rooms[i][0], [&](Point q) { return strictlyInside(rooms[k], q); }); };
    std::vector<int> depth(wires.size(), 0);
    for (std::size_t i = 0; i < wires.size(); ++i) for (std::size_t k = 0; k < wires.size(); ++k) depth[i] += within(i, k);
    TopoDS_Compound all;
    BRep_Builder make;
    make.MakeCompound(all);
    std::vector<TopoDS_Shape> faces;
    for (std::size_t i = 0; i < wires.size(); ++i) {
        if (depth[i] % 2) continue;
        TopoDS_Shape face = BRepBuilderAPI_MakeFace(plane, wires[i], true).Face();
        for (std::size_t k = 0; k < wires.size(); ++k) if (depth[k] == depth[i] + 1 && within(k, i)) face = BRepAlgoAPI_Cut(face, BRepBuilderAPI_MakeFace(plane, wires[k], true).Face()).Shape();
        const std::size_t before = faces.size();
        for (TopExp_Explorer e(face, TopAbs_FACE); e.More(); e.Next()) { faces.push_back(e.Current()); make.Add(all, e.Current()); }
        if (faces.size() == before) return std::unexpected("The outline is not valid.");
    }
    return faces.size() == 1 ? faces[0] : TopoDS_Shape(all);
}

template <class F> std::optional<Profile> asArc(const F& at, double t0, double t1) {
    const Point a = at(t0), m = at((t0 + t1) / 2), b = at(t1);
    const Point u = m - a, v = b - a;
    const double d = 2 * (u.z * v.x - u.x * v.z);
    if (std::abs(d) < 1e-9) return {};
    const double uu = u.z * u.z + u.x * u.x, vv = v.z * v.z + v.x * v.x;
    const Point c = a + Point{(v.x * uu - u.x * vv) / d, (u.z * vv - v.z * uu) / d};
    const double r = distance(a, c);
    if (r > 5000) return {};
    for (int i = 1; i < 24; ++i)
        if (std::abs(distance(at(t0 + (t1 - t0) * i / 24), c) - r) > 2e-4) return {};
    const bool ccw = d > 0;
    return Profile{{a, m, c, ccw}, {m, b, c, ccw}};
}

// One edge as lines and arcs, seen along Y with H = Z and V = X.
Result<Profile> readCurve(const BRepAdaptor_Curve& curve, bool reversed) {
    const double t0 = reversed ? curve.LastParameter() : curve.FirstParameter();
    const double t1 = reversed ? curve.FirstParameter() : curve.LastParameter();
    const auto at = [&](double t) { const gp_Pnt p = curve.Value(t); return Point{p.Z(), p.X()}; };
    Profile out;
    if (curve.GetType() == GeomAbs_Circle && std::abs(curve.Circle().Axis().Direction().Y()) > 1 - 1e-9) {
        const gp_Pnt c = curve.Circle().Location();
        const Point centre{c.Z(), c.X()};
        const auto piece = [&](double p, double q) {
            const Point a = at(p), m = at((p + q) / 2), b = at(q);
            out.push_back({a, b, centre, (m.z - a.z) * (b.x - m.x) - (m.x - a.x) * (b.z - m.z) > 0});
        };
        // Halves keep every arc below 180 degrees.
        if (std::abs(t1 - t0) < std::numbers::pi * 0.95) piece(t0, t1);
        else for (int i = 0; i < 3; ++i) piece(t0 + (t1 - t0) * i / 3, t0 + (t1 - t0) * (i + 1) / 3);
        return out;
    }
    if (curve.GetType() == GeomAbs_Line) return Profile{{at(t0), at(t1), {}, false}};
    // Sections of tori and spheres come back as splines; find the arc again.
    if (auto arc = asArc(at, t0, t1)) return std::move(*arc);
    // Seen from the side a flat curve is a line. It may turn back, and then it reaches past its own ends.
    constexpr int kLook = 96;
    const auto place = [&](double k) { return at(t0 + (t1 - t0) * std::clamp(k / kLook, 0.0, 1.0)); };
    const auto farthest = [&](Point from) {
        double best = 0;
        for (int i = 1; i <= kLook; ++i) if (distance(place(i), from) > distance(place(best), from) + 1e-9) best = i;
        for (double step = 0.5; step > 1e-7; step /= 2) for (const double k : {best - step, best + step}) if (distance(place(k), from) > distance(place(best), from)) best = k;
        return std::clamp(best, 0.0, static_cast<double>(kLook));
    };
    const double p = farthest(place(0)), q = farthest(place(p));
    const Point a = place(std::min(p, q)), b = place(std::max(p, q));
    const double len = distance(a, b);
    bool straight = len > 1e-9;
    for (int i = 0; straight && i <= kLook; ++i) { const Point d = place(i) - a; straight = std::abs(d.z * (b.x - a.x) - d.x * (b.z - a.z)) / len < 1e-4; }
    if (straight) return Profile{{a, b, {}, false}};
    const GCPnts_QuasiUniformDeflection pts(curve, 0.001);
    const int n = pts.IsDone() ? pts.NbPoints() : 0;
    if (n < 2) return std::unexpected("A curve in the model could not be read.");
    for (int i = 1; i < n; ++i)
        out.push_back({at(pts.Parameter(reversed ? n + 1 - i : i)), at(pts.Parameter(reversed ? n - i : i + 1)), {}, false});
    return out;
}
Result<std::vector<Profile>> readFace(const TopoDS_Face& face) {
    std::vector<Profile> out;
    for (TopExp_Explorer w(face, TopAbs_WIRE); w.More(); w.Next()) {
        Profile loop;
        for (BRepTools_WireExplorer x(TopoDS::Wire(w.Current()), face); x.More(); x.Next()) {
            const auto part = readCurve(BRepAdaptor_Curve(x.Current()), x.Current().Orientation() == TopAbs_REVERSED);
            if (!part) return std::unexpected(part.error());
            loop.insert(loop.end(), part->begin(), part->end());
        }
        if (loop.size() > 1) out.push_back(std::move(loop));
    }
    return out;
}

Result<TopoDS_Shape> transformed(const TopoDS_Shape& s, const gp_Trsf& t) {
    return checked(BRepBuilderAPI_Transform(s, t, true).Shape());
}

} // namespace

Result<TopoDS_Shape> importFile(const std::filesystem::path& file) {
    return guarded([&]() -> Result<TopoDS_Shape> {
        const std::string name = utf8(file);
        const std::string ext = extension(file);
        if (ext == ".step" || ext == ".stp") {
            STEPControl_Reader reader;
            if (reader.ReadFile(name.c_str()) != IFSelect_RetDone) return std::unexpected("The STEP file could not be read.");
            reader.TransferRoots();
            return checked(reader.OneShape());
        }
        if (ext == ".igs" || ext == ".iges") {
            IGESControl_Reader reader;
            if (reader.ReadFile(name.c_str()) != IFSelect_RetDone) return std::unexpected("The IGES file could not be read.");
            reader.TransferRoots();
            return checked(reader.OneShape());
        }
        if (ext == ".stl") return meshToSolid(RWStl::ReadFile(name.c_str()));
        if (ext == ".brep") {
            TopoDS_Shape s;
            BRep_Builder b;
            if (!BRepTools::Read(s, name.c_str(), b)) return std::unexpected("The BREP file could not be read.");
            return checked(s);
        }
        return std::unexpected("Unknown file type.");
    });
}

Result<void> exportFile(const TopoDS_Shape& shape, const std::filesystem::path& file) {
    return guarded([&]() -> Result<void> {
        if (shape.IsNull()) return std::unexpected("There is no model to export.");
        const std::string name = utf8(file);
        const std::string ext = extension(file);
        if (ext == ".step" || ext == ".stp") {
            STEPControl_Writer writer;
            Interface_Static::SetCVal("write.step.unit", "MM");
            if (writer.Transfer(shape, STEPControl_AsIs) != IFSelect_RetDone || writer.Write(name.c_str()) != IFSelect_RetDone)
                return std::unexpected("The STEP file could not be written.");
            return {};
        }
        if (ext == ".stl") {
            const BRepMesh_IncrementalMesh mesh(shape, 0.01, false, 0.1, true);
            StlAPI_Writer writer;
            writer.ASCIIMode() = false;
            if (!mesh.IsDone() || !writer.Write(shape, name.c_str())) return std::unexpected("The STL file could not be written.");
            return {};
        }
        if (ext == ".brep") {
            if (!BRepTools::Write(shape, name.c_str())) return std::unexpected("The BREP file could not be written.");
            return {};
        }
        return std::unexpected("Unknown file type.");
    });
}

Result<TopoDS_Shape> revolve(const std::vector<Profile>& loops, double degrees, const Plane& plane) {
    return guarded([&]() -> Result<TopoDS_Shape> {
        for (const Profile& p : loops)
            for (Point q : toPolyline(p, 0.01))
                if (q.x < -1e-6) return std::unexpected("The outline crosses the centre line.");
        auto face = faceFrom(loops);
        if (!face) return std::unexpected(face.error());
        const gp_Ax1 axis(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1));
        if (std::abs(degrees - 360.0) < 1e-9) return transformed(BRepPrimAPI_MakeRevol(*face, axis).Shape(), plane.toWorld());
        return transformed(BRepPrimAPI_MakeRevol(*face, axis, radians(degrees)).Shape(), plane.toWorld());
    });
}
Result<TopoDS_Shape> extrude(const std::vector<Profile>& loops, double len, const Plane& plane) {
    return guarded([&]() -> Result<TopoDS_Shape> {
        if (std::abs(len) < 1e-6) return std::unexpected("The length must not be zero.");
        auto face = faceFrom(loops);
        if (!face) return std::unexpected(face.error());
        return transformed(BRepPrimAPI_MakePrism(*face, gp_Vec(0, len, 0)).Shape(), plane.toWorld());
    });
}
Result<TopoDS_Shape> cylinder(double d, double len, double z) {
    return guarded([&]() -> Result<TopoDS_Shape> {
        if (d <= 0 || len <= 0) return std::unexpected("Diameter and length must be positive.");
        return checked(BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0, 0, z), gp_Dir(0, 0, 1)), d / 2, len).Shape());
    });
}
Result<TopoDS_Shape> box(double dx, double dy, double dz, gp_XYZ c) {
    return guarded([&]() -> Result<TopoDS_Shape> {
        if (dx <= 0 || dy <= 0 || dz <= 0) return std::unexpected("The sides must be positive.");
        return checked(BRepPrimAPI_MakeBox(gp_Pnt(c), dx, dy, dz).Shape());
    });
}

Result<TopoDS_Shape> combine(const TopoDS_Shape& a, const TopoDS_Shape& b, Boolean op) {
    return guarded([&]() -> Result<TopoDS_Shape> {
        TopTools_ListOfShape as, bs;
        as.Append(a);
        bs.Append(b);
        const auto run = [&](auto&& algo) -> Result<TopoDS_Shape> {
            algo.SetArguments(as);
            algo.SetTools(bs);
            algo.SetRunParallel(true);
            algo.SetNonDestructive(true);
            algo.Build();
            if (!algo.IsDone() || algo.HasErrors()) return std::unexpected("The solids could not be combined.");
            algo.SimplifyResult();
            return checked(algo.Shape());
        };
        switch (op) {
        case Boolean::Add: return run(BRepAlgoAPI_Fuse{});
        case Boolean::Cut: return run(BRepAlgoAPI_Cut{});
        case Boolean::Common: return run(BRepAlgoAPI_Common{});
        }
        return std::unexpected("Unknown operation.");
    });
}

Result<TopoDS_Shape> fillet(const TopoDS_Shape& s, const std::vector<TopoDS_Shape>& edges, double r) {
    return guarded([&]() -> Result<TopoDS_Shape> {
        if (edges.empty() || r <= 0) return std::unexpected("Select edges and give a positive size.");
        BRepFilletAPI_MakeFillet m(s);
        for (const auto& e : edges) m.Add(r, TopoDS::Edge(e));
        m.Build();
        if (!m.IsDone()) return std::unexpected("The fillet is too large for these edges.");
        return checked(m.Shape());
    });
}
Result<TopoDS_Shape> chamfer(const TopoDS_Shape& s, const std::vector<TopoDS_Shape>& edges, double d) {
    return guarded([&]() -> Result<TopoDS_Shape> {
        if (edges.empty() || d <= 0) return std::unexpected("Select edges and give a positive size.");
        BRepFilletAPI_MakeChamfer m(s);
        for (const auto& e : edges) m.Add(d, TopoDS::Edge(e));
        m.Build();
        if (!m.IsDone()) return std::unexpected("The chamfer is too large for these edges.");
        return checked(m.Shape());
    });
}

namespace {
gp_Dir direction(char axis) { return axis == 'X' ? gp_Dir(1, 0, 0) : axis == 'Y' ? gp_Dir(0, 1, 0) : gp_Dir(0, 0, 1); }
} // namespace

Result<TopoDS_Shape> transform(const TopoDS_Shape& s, const gp_Trsf& t) {
    return guarded([&] { return transformed(s, t); });
}
Result<TopoDS_Shape> move(const TopoDS_Shape& s, gp_XYZ d) {
    return guarded([&] { gp_Trsf t; t.SetTranslation(gp_Vec(d)); return transformed(s, t); });
}
Result<TopoDS_Shape> rotate(const TopoDS_Shape& s, char axis, double degrees) {
    return guarded([&] { gp_Trsf t; t.SetRotation(gp_Ax1(gp_Pnt(0, 0, 0), direction(axis)), radians(degrees)); return transformed(s, t); });
}
Result<TopoDS_Shape> mirror(const TopoDS_Shape& s, char normal) {
    return guarded([&] { gp_Trsf t; t.SetMirror(gp_Ax2(gp_Pnt(0, 0, 0), direction(normal))); return transformed(s, t); });
}

Result<TopoDS_Shape> alignToSpindle(const TopoDS_Shape& s) {
    return guarded([&]() -> Result<TopoDS_Shape> {
        // The axis that carries the largest total area of turned faces wins.
        struct Candidate { gp_Ax1 axis; double weight; };
        std::vector<Candidate> found;
        for (TopExp_Explorer e(s, TopAbs_FACE); e.More(); e.Next()) {
            const TopoDS_Face f = TopoDS::Face(e.Current());
            const BRepAdaptor_Surface surface(f);
            gp_Ax1 axis;
            switch (surface.GetType()) {
            case GeomAbs_Cylinder: axis = surface.Cylinder().Axis(); break;
            case GeomAbs_Cone: axis = surface.Cone().Axis(); break;
            case GeomAbs_Torus: axis = surface.Torus().Axis(); break;
            case GeomAbs_SurfaceOfRevolution: axis = surface.AxeOfRevolution(); break;
            default: continue;
            }
            GProp_GProps g;
            BRepGProp::SurfaceProperties(f, g);
            const auto same = std::ranges::find_if(found, [&](const Candidate& c) {
                return c.axis.Direction().IsParallel(axis.Direction(), 1e-4) && gp_Lin(c.axis).Distance(axis.Location()) < 1e-3;
            });
            if (same != found.end()) same->weight += g.Mass();
            else found.push_back({axis, g.Mass()});
        }
        if (found.empty()) return std::unexpected("No turned surfaces were found.");
        const gp_Ax1 axis = std::ranges::max_element(found, {}, &Candidate::weight)->axis;
        gp_Dir dir = axis.Direction();
        // Keep the direction the model already points in.
        const double main = std::abs(dir.Z()) > 0.5 ? dir.Z() : std::abs(dir.X()) > 0.5 ? dir.X() : dir.Y();
        if (main < 0) dir.Reverse();
        gp_Trsf t;
        const gp_Dir x = std::abs(dir.Dot(gp_Dir(1, 0, 0))) < 0.9 ? gp_Dir(1, 0, 0) : gp_Dir(0, 1, 0);
        t.SetDisplacement(gp_Ax3(axis.Location(), dir, x), gp_Ax3(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1), gp_Dir(1, 0, 0)));
        auto turned = transformed(s, t);
        if (!turned) return turned;
        gp_Trsf shift;
        shift.SetTranslation(gp_Vec(0, 0, -extents(*turned).hi.Z()));
        return transformed(*turned, shift);
    });
}

Result<TurnProfile> turningProfile(const TopoDS_Shape& s, double degrees) {
    return guarded([&]() -> Result<TurnProfile> {
        const Extents e = extents(s);
        const double r = std::max({std::abs(e.lo.X()), std::abs(e.hi.X()), std::abs(e.lo.Y()), std::abs(e.hi.Y())}) * 1.5 + 10;
        TopoDS_Shape body = s;
        if (std::abs(degrees) > 1e-9) {
            auto turned = rotate(s, 'Z', -degrees);
            if (!turned) return std::unexpected(turned.error());
            body = *turned;
        }
        BRepBuilderAPI_MakePolygon half(gp_Pnt(0, 0, e.lo.Z() - 10), gp_Pnt(r, 0, e.lo.Z() - 10), gp_Pnt(r, 0, e.hi.Z() + 10),
                                              gp_Pnt(0, 0, e.hi.Z() + 10), true);
        const TopoDS_Face plane = BRepBuilderAPI_MakeFace(gp_Pln(gp_Pnt(0, 0, 0), gp_Dir(0, 1, 0)), half.Wire(), true).Face();
        BRepAlgoAPI_Common common(plane, body);
        if (!common.IsDone()) return std::unexpected("The section could not be calculated.");
        ShapeUpgrade_UnifySameDomain unify(common.Shape(), true, true, false);
        unify.Build();
        TurnProfile out;
        out.zFront = e.hi.Z();
        out.length = e.hi.Z() - e.lo.Z();
        for (TopExp_Explorer f(unify.Shape(), TopAbs_FACE); f.More(); f.Next()) {
            const TopoDS_Face face = TopoDS::Face(f.Current());
            auto loops = readFace(face);
            if (!loops) return std::unexpected(loops.error());
            for (Profile& loop : *loops) {
                for (Segment& g : loop) {
                    g.a.x = std::max(0.0, g.a.x);
                    g.b.x = std::max(0.0, g.b.x);
                    out.maxDiameter = std::max({out.maxDiameter, 2 * g.a.x, 2 * g.b.x});
                }
                out.loops.push_back(std::move(loop));
            }
        }
        if (out.loops.empty()) return std::unexpected("The model does not cross the lathe plane.");
        return out;
    });
}

Result<TurnEnvelope> turningEnvelope(const TopoDS_Shape& s, int sections) {
    TurnEnvelope out;
    // Corners are the outermost points, so every corner angle gets its own section.
    // The small offset keeps the plane from running exactly along an edge.
    std::vector<double> angles;
    for (int i = 0; i < sections; ++i) angles.push_back(360.0 * i / sections);
    TopTools_IndexedMapOfShape corners;
    TopExp::MapShapes(s, TopAbs_VERTEX, corners);
    for (int i = 1; i <= corners.Extent(); ++i) {
        const gp_Pnt p = BRep_Tool::Pnt(TopoDS::Vertex(corners(i)));
        if (std::hypot(p.X(), p.Y()) < 1e-6) continue;
        const double a = std::atan2(p.Y(), p.X()) * 180.0 / std::numbers::pi + 0.003;
        angles.push_back(a < 0 ? a + 360.0 : a);
    }
    std::ranges::sort(angles);
    angles.erase(std::unique(angles.begin(), angles.end(), [](double a, double b) { return b - a < 0.002; }), angles.end());
    const std::size_t workers = std::max(1u, std::thread::hardware_concurrency() / 2);
    std::string error;
    const auto cutAt = [&](const std::vector<double>& where, double from, double to) {
        std::vector<std::future<Result<TurnProfile>>> jobs;
        std::vector<Result<TurnProfile>> profiles;
        for (std::size_t i = 0; i < where.size(); ++i) {
            // Each task gets its own copy; shapes cache data and are not thread safe.
            jobs.push_back(std::async(std::launch::async, [copy = TopoDS_Shape(BRepBuilderAPI_Copy(s).Shape()), angle = where[i]] { return turningProfile(copy, angle); }));
            if (jobs.size() >= workers || i + 1 == where.size()) {
                for (auto& j : jobs) profiles.push_back(j.get());
                jobs.clear();
                tell(from + (to - from) * static_cast<double>(i + 1) / static_cast<double>(where.size()));
            }
        }
        for (const auto& p : profiles) {
            if (!p) { error = p.error(); continue; }
            Region one;
            for (const Profile& loop : p->loops) {
                Polyline line = toPolyline(loop, 0.001);
                line.pop_back();
                one.push_back(std::move(line));
                for (const Segment& g : loop) {
                    const auto known = [&](const Segment& k) { return distance(*k.center, *g.center) < 1e-3 && std::abs(k.radius() - g.radius()) < 1e-3; };
                    if (g.center && std::ranges::none_of(out.arcs, known)) out.arcs.push_back(g);
                }
            }
            out.part = unite(out.part, normalized(one));
            out.length = std::max(out.length, p->length);
            out.maxDiameter = std::max(out.maxDiameter, p->maxDiameter);
        }
    };
    cutAt(angles, 0, 0.8);
    // The outermost place of a round edge beside the axis has no corner, and each height reaches farthest at an angle of its own. So
    // there are more sections where such an edge stands outside of what is found.
    struct Place { Point at; double angle; };
    std::vector<Place> beyond;
    TopTools_IndexedMapOfShape edges;
    for (TopExp_Explorer k(s, TopAbs_SOLID); k.More(); k.Next()) TopExp::MapShapes(k.Current(), TopAbs_EDGE, edges);
    for (int i = 1; i <= edges.Extent(); ++i) {
        const TopoDS_Edge e = TopoDS::Edge(edges(i));
        if (BRep_Tool::Degenerated(e) || !BRep_Tool::IsGeometric(e)) continue;
        const BRepAdaptor_Curve c(e);
        if (c.GetType() == GeomAbs_Line) continue;
        for (int k = 0; k <= 128; ++k) {
            const gp_Pnt p = c.Value(c.FirstParameter() + (c.LastParameter() - c.FirstParameter()) * k / 128);
            const double a = std::atan2(p.Y(), p.X()) * 180.0 / std::numbers::pi;
            beyond.push_back({{p.Z(), std::hypot(p.X(), p.Y())}, a < 0 ? a + 360.0 : a});
        }
    }
    std::ranges::sort(beyond, std::ranges::greater{}, [](const Place& p) { return p.at.x; });
    for (int round = 0; round < 12 && !out.part.empty(); ++round) {
        const Region known = inflate(out.part, 0.02);
        std::erase_if(beyond, [&](const Place& p) { return strictlyInside(known, p.at); });
        if (beyond.empty()) break;
        const std::size_t step = std::max<std::size_t>(1, beyond.size() / 8);
        std::vector<double> more;
        std::vector<Place> rest;
        for (std::size_t i = 0; i < beyond.size(); ++i) if (i % step == 0) more.push_back(beyond[i].angle); else rest.push_back(beyond[i]);
        beyond = std::move(rest);
        cutAt(more, 0.8 + 0.0125 * round, 0.8125 + 0.0125 * round);
    }
    if (out.part.empty()) return std::unexpected(error.empty() ? "The model does not cross the lathe plane." : error);
    // Slivers between sections are thinner than any tool can follow.
    std::erase_if(out.part, [](const Polyline& p) { return std::abs(area({p})) < 1e-3; });
    return out;
}

Touched touched(const TopoDS_Shape& picked) {
    Touched out;
    const auto add = [&out](const gp_Pnt& p) { out.points.push_back({p.Z(), std::hypot(p.X(), p.Y())}); };
    TopTools_IndexedMapOfShape vertices;
    TopExp::MapShapes(picked, TopAbs_VERTEX, vertices);
    for (int i = 1; i <= vertices.Extent(); ++i) add(BRep_Tool::Pnt(TopoDS::Vertex(vertices(i))));
    if (picked.ShapeType() != TopAbs_FACE) return out;
    const TopoDS_Face face = TopoDS::Face(picked);
    const BRepAdaptor_Surface surface(face);
    if (surface.GetType() != GeomAbs_Plane) return out;
    const gp_Pln plane = surface.Plane();
    out.flat = plane.Axis().Direction().IsParallel(gp_Dir(0, 0, 1), 1e-4);
    // A disc has no corner in its middle.
    const gp_Pnt middle(0, 0, plane.Location().Z());
    if (out.flat && BRepClass_FaceClassifier(face, middle, 1e-6).State() == TopAbs_IN) add(middle);
    return out;
}
int corners(const TopoDS_Shape& s) {
    TopTools_IndexedMapOfShape vertices;
    TopExp::MapShapes(s, TopAbs_VERTEX, vertices);
    return vertices.Extent();
}

Handle(Poly_Triangulation) revolvedMesh(const Region& r, double startDeg, double sweepDeg, const std::vector<ThreadCut>& cuts) {
    struct V { gp_Pnt p; gp_Dir n; };
    std::vector<V> nodes;
    std::vector<std::array<int, 3>> tris;
    const int steps = std::max(8, static_cast<int>(sweepDeg / 4.0));
    // Does a thread change this piece of the outline?
    const auto cuts_ = [&](const ThreadCut& c, Point a, Point b, double nx) {
        double reach = 0, high = 0;
        for (const Point p : c.tooth) { reach = std::max(reach, std::abs(p.z)); high = std::max(high, p.x); }
        if (std::max(a.z, b.z) < c.low.z - reach || std::min(a.z, b.z) > c.high.z + reach) return false;
        if (c.inside ? nx > 1e-6 : nx < -1e-6) return false;
        // Only surfaces the tooth reaches: from its tip and as high as it is.
        const double tip = c.inside ? std::max(c.low.x, c.high.x) : std::min(c.low.x, c.high.x);
        return c.inside ? std::min(a.x, b.x) < tip && std::max(a.x, b.x) > tip - 3 * high : std::max(a.x, b.x) > tip;
    };
    const auto threaded = [&](Point a, Point b, double nx) { return std::ranges::any_of(cuts, [&](const ThreadCut& c) { return cuts_(c, a, b, nx); }); };
    // The piece is divided along the helix, so that crests and roots become sharp lines.
    const auto helix = [&](Point a, Point b, double nx, double nz) {
        std::vector<ThreadCut> mine;
        for (const ThreadCut& c : cuts) if (cuts_(c, a, b, nx)) mine.push_back(c);
        const ThreadCut& main = mine.front();
        const double lo = std::min(a.z, b.z), hi = std::max(a.z, b.z);
        const auto surface = [&](double z, double turn) { return threadedRadius(mine, z, turn, std::abs(hi - lo) < 1e-9 ? 0.0 : a.x + (b.x - a.x) * (z - a.z) / (b.z - a.z)); };
        const auto place = [&](double x, double z, double t) { return gp_Pnt(x * std::cos(t), x * std::sin(t), z); };
        if (hi - lo < 1e-9) { // a flat face: its edge follows the thread
            const int base = static_cast<int>(nodes.size());
            for (int k = 0; k <= steps; ++k) {
                const double deg = startDeg + sweepDeg * k / steps, t = radians(deg);
                for (const Point p : {a, b}) nodes.push_back({place(threadedRadius(mine, p.z, deg / 360.0, p.x), p.z, t), gp_Dir(0, 0, nz)});
            }
            for (int k = 0; k < steps; ++k) {
                const int q = base + 2 * k + 1;
                tris.push_back({q, q + 1, q + 2});
                tris.push_back({q + 1, q + 3, q + 2});
            }
            return;
        }
        // Rows at the corners of the tooth and where neighbouring grooves meet the surface.
        std::vector<double> rows;
        const double turns = (hi - lo) / main.lead;
        const int fine = turns > 150 ? 6 : 16;
        for (int i = 0; i < fine; ++i) rows.push_back(main.lead * i / fine);
        for (const ThreadCut& c : mine) for (const Point p : c.tooth) rows.push_back(std::fmod(std::fmod(p.z + c.phase - main.phase, main.lead) + main.lead, main.lead));
        std::ranges::sort(rows);
        std::vector<double> kept;
        for (const double v : rows) if (kept.empty() || v - kept.back() > main.lead / (fine * 2.5)) kept.push_back(v);
        const double from = startDeg / 360.0, to = (startDeg + sweepDeg) / 360.0;
        const int first = static_cast<int>(std::floor((lo - main.phase) / main.lead - to)) - 1, last = static_cast<int>(std::ceil((hi - main.phase) / main.lead - from)) + 1;
        const auto rowZ = [&](int row, double turn) {
            const int n = static_cast<int>(kept.size());
            return std::clamp(main.phase + main.lead * (turn + first + row / n) + kept[static_cast<std::size_t>(row % n)], lo, hi);
        };
        const int count = (last - first) * static_cast<int>(kept.size());
        for (int row = 0; row < count; ++row) {
            const int base = static_cast<int>(nodes.size());
            std::vector<std::pair<double, double>> below, above; // z and radius per angle
            bool seen = false;
            for (int k = 0; k <= steps; ++k) {
                const double turn = (startDeg + sweepDeg * k / steps) / 360.0;
                const double z0 = rowZ(row, turn), z1 = rowZ(row + 1, turn);
                below.emplace_back(z0, surface(z0, turn));
                above.emplace_back(z1, surface(z1, turn));
                seen = seen || z1 - z0 > 1e-9;
            }
            if (!seen) continue;
            for (int k = 0; k <= steps; ++k) {
                const double t = radians(startDeg + sweepDeg * k / steps);
                const auto [z0, x0] = below[static_cast<std::size_t>(k)];
                const auto [z1, x1] = above[static_cast<std::size_t>(k)];
                const double side = nx < 0 ? -1.0 : 1.0, l = std::hypot(z1 - z0, x1 - x0);
                const gp_Dir n = l < 1e-9 ? gp_Dir(nx * std::cos(t), nx * std::sin(t), nz) : gp_Dir(side * (z1 - z0) / l * std::cos(t), side * (z1 - z0) / l * std::sin(t), -side * (x1 - x0) / l);
                nodes.push_back({place(x0, z0, t), n});
                nodes.push_back({place(x1, z1, t), n});
            }
            for (int k = 0; k < steps; ++k) {
                const int q = base + 2 * k + 1;
                if (nx > 0) { tris.push_back({q + 1, q, q + 3}); tris.push_back({q, q + 2, q + 3}); }
                else { tris.push_back({q, q + 1, q + 2}); tris.push_back({q + 1, q + 3, q + 2}); }
            }
        }
    };
    for (const Polyline& path : r)
        for (std::size_t i = 0; i < path.size(); ++i) {
            const Point a = path[i], b = path[(i + 1) % path.size()];
            const double len = distance(a, b);
            if (len < 1e-7 || (a.x < 1e-6 && b.x < 1e-6)) continue;
            const double nz = (b.x - a.x) / len, nx = -(b.z - a.z) / len; // outward for counter-clockwise loops
            if (threaded(a, b, nx)) { helix(a, b, nx, nz); continue; }
            const int base = static_cast<int>(nodes.size());
            for (int k = 0; k <= steps; ++k) {
                const double t = radians(startDeg + sweepDeg * k / steps);
                const gp_Dir n(nx * std::cos(t), nx * std::sin(t), nz);
                nodes.push_back({{a.x * std::cos(t), a.x * std::sin(t), a.z}, n});
                nodes.push_back({{b.x * std::cos(t), b.x * std::sin(t), b.z}, n});
            }
            for (int k = 0; k < steps; ++k) {
                const int q = base + 2 * k + 1; // Poly_Triangulation counts from 1
                tris.push_back({q, q + 1, q + 2});
                tris.push_back({q + 1, q + 3, q + 2});
            }
        }
    if (sweepDeg < 359.9) for (const double deg : {startDeg, startDeg + sweepDeg}) {
        std::vector<Profile> loops;
        for (const Polyline& path : cuts.empty() ? r : threadSection(r, cuts, deg / 360.0)) {
            Profile p;
            for (std::size_t i = 0; i < path.size(); ++i) p.push_back({path[i], path[(i + 1) % path.size()], {}, false});
            loops.push_back(std::move(p));
        }
        for (const Profile& loop : loops) {
            const auto face = guarded([&] { return faceFrom({loop}); });
            if (!face) continue;
            const BRepMesh_IncrementalMesh mesh(*face, 0.5);
            TopLoc_Location loc;
            const auto flat = BRep_Tool::Triangulation(TopoDS::Face(*face), loc);
            if (flat.IsNull()) continue;
            {
                const double t = radians(deg);
                const double side = deg == startDeg ? 1.0 : -1.0;
                const gp_Dir n(std::sin(t) * side, -std::cos(t) * side, 0);
                const int base = static_cast<int>(nodes.size());
                for (int i = 1; i <= flat->NbNodes(); ++i) {
                    const gp_Pnt p = flat->Node(i);
                    nodes.push_back({{p.X() * std::cos(t), p.X() * std::sin(t), p.Z()}, n});
                }
                for (int i = 1; i <= flat->NbTriangles(); ++i) {
                    int a = 0, b = 0, c = 0;
                    flat->Triangle(i).Get(a, b, c);
                    tris.push_back({base + a, base + b, base + c});
                }
            }
        }
    }
    if (tris.empty()) return {};
    Handle(Poly_Triangulation) out = new Poly_Triangulation(static_cast<int>(nodes.size()), static_cast<int>(tris.size()), false, true);
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        out->SetNode(static_cast<int>(i) + 1, nodes[i].p);
        out->SetNormal(static_cast<int>(i) + 1, nodes[i].n);
    }
    for (std::size_t i = 0; i < tris.size(); ++i) out->SetTriangle(static_cast<int>(i) + 1, Poly_Triangle(tris[i][0], tris[i][1], tris[i][2]));
    return out;
}

gp_Trsf Plane::toWorld() const {
    gp_Trsf t;
    t.SetDisplacement(gp_Ax3(gp_Pnt(0, 0, 0), gp_Dir(0, 1, 0), gp_Dir(0, 0, 1)), gp_Ax3(origin, normal(), h));
    return t;
}
gp_Pnt Plane::at(Point p) const { return gp_Pnt(origin.XYZ() + h.XYZ() * p.z + v.XYZ() * p.x); }
Point Plane::local(const gp_Pnt& p) const {
    const gp_XYZ d = p.XYZ() - origin.XYZ();
    return {d.Dot(h.XYZ()), d.Dot(v.XYZ())};
}
Result<Plane> planeFrom(const TopoDS_Shape& s) {
    return guarded([&]() -> Result<Plane> {
        if (s.IsNull() || s.ShapeType() != TopAbs_FACE) return std::unexpected("Select a flat face.");
        const BRepAdaptor_Surface f(TopoDS::Face(s));
        if (f.GetType() != GeomAbs_Plane) return std::unexpected("Select a flat face.");
        gp_Dir n = f.Plane().Axis().Direction();
        if ((s.Orientation() == TopAbs_REVERSED) == f.Plane().Direct()) n.Reverse(); // the axes of a mirrored model are left-handed
        GProp_GProps g;
        BRepGProp::SurfaceProperties(s, g);
        const gp_Dir up = std::abs(n.X()) < 0.9 ? gp_Dir(1, 0, 0) : gp_Dir(0, 1, 0);
        Plane p;
        p.origin = g.CentreOfMass();
        p.h = up.Crossed(n);
        p.v = n.Crossed(p.h);
        return p;
    });
}
Result<Plane> planeOf(const std::vector<TopoDS_Shape>& edges, const gp_Trsf& spindle) {
    return guarded([&]() -> Result<Plane> {
        std::vector<gp_Pnt> points;
        for (const TopoDS_Shape& e : edges) {
            const BRepAdaptor_Curve c(TopoDS::Edge(e));
            for (int i = 0; i <= 8; ++i) points.push_back(c.Value(c.FirstParameter() + (c.LastParameter() - c.FirstParameter()) * i / 8));
        }
        const auto flat = [&](const gp_Pnt& o, const gp_Dir& n) { return std::ranges::all_of(points, [&](const gp_Pnt& p) { return std::abs(gp_Vec(o, p).Dot(gp_Vec(n))) < 1e-4; }); };
        const auto make = [](const gp_Pnt& o, const gp_Dir& n) { const gp_Ax2 a(o, n); Plane p; p.origin = o; p.h = a.XDirection(); p.v = a.YDirection(); return p; };
        const gp_Dir front = gp_Dir(0, 0, 1).Transformed(spindle);
        if (flat(points[0], front)) return make(points[0], front);
        // The normal of the largest triangle of three of the points.
        gp_Vec best;
        for (const gp_Pnt& a : points) for (const gp_Pnt& b : points) { const gp_Vec n = gp_Vec(points[0], a).Crossed(gp_Vec(points[0], b)); if (n.Magnitude() > best.Magnitude()) best = n; }
        if (best.Magnitude() > 1e-6) { const gp_Dir n(best); if (flat(points[0], n)) return make(points[0], n); return std::unexpected("The edges do not lie in one plane."); }
        // One line along the spindle: straight in from outside it.
        gp_Vec out(gp_Pnt(0, 0, points[0].Z()), points[0]);
        const gp_Vec along(points[0], points[8]);
        if (out.Magnitude() < 1e-6 || std::abs(out.Dot(along)) > 1e-6) return std::unexpected("The edges do not lie in one plane.");
        return make(points[0], gp_Dir(out));
    });
}
Result<Rolled> rolledOut(const std::vector<TopoDS_Shape>& picked, const gp_Trsf& toSpindle) {
    return guarded([&]() -> Result<Rolled> {
        const char* const why = "Select a face or edges on a cylinder around the spindle.";
        TopTools_IndexedMapOfShape all;
        for (const TopoDS_Shape& s : picked) {
            if (s.ShapeType() != TopAbs_FACE) { TopExp::MapShapes(s, TopAbs_EDGE, all); continue; }
            const TopoDS_Face face = TopoDS::Face(s);
            std::vector<TopoDS_Shape> here;
            for (TopExp_Explorer e(face, TopAbs_EDGE); e.More(); e.Next()) here.push_back(e.Current());
            for (const TopoDS_Shape& e : here) if (std::ranges::count_if(here, [&](const TopoDS_Shape& o) { return o.IsSame(e); }) == 1) all.Add(e); // the seam is there twice
        }
        Rolled out;
        std::vector<Polyline> lines;
        for (int i = 1; i <= all.Extent(); ++i) {
            const TopoDS_Edge e = TopoDS::Edge(all(i));
            if (BRep_Tool::Degenerated(e)) continue;
            const BRepAdaptor_Curve c(e);
            const double length = GCPnts_AbscissaPoint::Length(c);
            const int n = c.GetType() == GeomAbs_Line ? 1 : std::max(12, static_cast<int>(std::ceil(length / 0.25)));
            Polyline line;
            for (int k = 0; k <= n; ++k) {
                const gp_Pnt p = c.Value(c.FirstParameter() + (c.LastParameter() - c.FirstParameter()) * k / n).Transformed(toSpindle);
                const double r = std::hypot(p.X(), p.Y());
                if (out.radius <= 0) out.radius = r;
                if (r < 1e-3 || std::abs(r - out.radius) > 1e-3) return std::unexpected(why);
                double a = std::atan2(p.Y(), p.X());
                if (!line.empty()) a = line.back().x + std::remainder(a - line.back().x, 2 * std::numbers::pi);
                line.push_back({-p.Z(), a});
            }
            if (n == 1 && std::abs(line[0].x - line[1].x) > 1e-6) return std::unexpected(why); // a line across the cylinder is not on it
            lines.push_back(std::move(line));
        }
        if (lines.empty()) return std::unexpected(why);
        // The edges are put side by side: each one starts or ends where another one does, on the same turn.
        const double turn = 2 * std::numbers::pi;
        std::vector<char> placed(lines.size(), 0);
        const auto meets = [&](Point a, Point b) { return std::abs(a.z - b.z) < 1e-3 && std::abs(std::remainder(a.x - b.x, turn)) * out.radius < 1e-3; };
        const auto near_ = [&](double from, double to) { return to + turn * std::round((from - to) / turn); };
        for (std::size_t first = 0; first < lines.size(); ++first) {
            if (placed[first]) continue;
            if (first > 0) { const double d = near_(lines[0][0].x, lines[first][0].x) - lines[first][0].x; for (Point& p : lines[first]) p.x += d; }
            std::vector<std::size_t> todo{first};
            placed[first] = 1;
            while (!todo.empty()) {
                const Polyline now = lines[todo.back()];
                todo.pop_back();
                for (std::size_t k = 0; k < lines.size(); ++k) if (!placed[k]) for (const Point end : {now.front(), now.back()}) {
                    const bool a = meets(end, lines[k].front()), b = meets(end, lines[k].back());
                    if (!a && !b) continue;
                    const double at = a ? lines[k].front().x : lines[k].back().x, d = near_(end.x, at) - at;
                    for (Point& p : lines[k]) p.x += d;
                    placed[k] = 1;
                    todo.push_back(k);
                    break;
                }
            }
        }
        double low = 1e18, high = -1e18;
        for (const Polyline& l : lines) for (const Point p : l) low = std::min(low, p.x), high = std::max(high, p.x);
        const double middle = (low + high) / 2;
        out.angle = std::round(std::remainder(middle, turn) * 180 / std::numbers::pi * 1e6) / 1e6;
        if (std::abs(out.angle) < 1e-6) out.angle = 0;
        if (out.angle < 0) out.angle += 360;
        for (Polyline& l : lines) {
            for (Point& p : l) p.x = (p.x - middle) * out.radius;
            // Straight pieces that go on in the same direction are one line.
            std::vector<Segment> pieces;
            std::vector<Point> between;
            for (const Segment& g : withArcs(l)) {
                if (!pieces.empty() && !pieces.back().center && !g.center) {
                    between.push_back(g.a);
                    const Point from = pieces.back().a, way = g.b - from;
                    const double all_ = length(way);
                    if (all_ > 1e-9 && std::ranges::all_of(between, [&](Point q) { const Point d = q - from; return std::abs(d.z * way.x - d.x * way.z) / all_ < 1e-4; })) { pieces.back().b = g.b; continue; }
                }
                between.clear();
                pieces.push_back(g);
            }
            out.segments.insert(out.segments.end(), pieces.begin(), pieces.end());
        }
        return out;
    });
}
std::vector<bool> filled(const TopoDS_Shape& s, const std::vector<gp_Pnt>& at) {
    std::vector<bool> out(at.size(), false);
    for (TopExp_Explorer e(s, TopAbs_SOLID); e.More(); e.Next()) {
        BRepClass3d_SolidClassifier in(e.Current());
        for (std::size_t i = 0; i < at.size(); ++i) if (!out[i]) { in.Perform(at[i], 1e-6); out[i] = in.State() == TopAbs_IN; }
    }
    return out;
}
Result<Plane> planeFrom(const gp_Pnt& o, const gp_Pnt& a, const gp_Pnt& b) {
    return guarded([&]() -> Result<Plane> {
        const gp_Vec h(o, a), w(o, b);
        if (h.Magnitude() < 1e-6 || h.Crossed(w).Magnitude() < 1e-6) return std::unexpected("The three points must not lie on one line.");
        Plane p;
        p.origin = o;
        p.h = gp_Dir(h);
        p.v = gp_Dir(h.Crossed(w)).Crossed(p.h);
        return p;
    });
}
Result<Extracted> section(const TopoDS_Shape& s, const Plane& plane) {
    return guarded([&]() -> Result<Extracted> {
        auto body = transformed(s, plane.toWorld().Inverted());
        if (!body) return std::unexpected(body.error());
        const Extents e = extents(*body);
        const TopoDS_Face sheet = BRepBuilderAPI_MakeFace(gp_Pln(gp_Ax3(gp_Pnt(0, 0, 0), gp_Dir(0, 1, 0), gp_Dir(0, 0, 1))),
            e.lo.Z() - 10, e.hi.Z() + 10, e.lo.X() - 10, e.hi.X() + 10).Face();
        BRepAlgoAPI_Common common(sheet, *body);
        if (!common.IsDone()) return std::unexpected("The section could not be calculated.");
        ShapeUpgrade_UnifySameDomain unify(common.Shape(), true, true, false);
        unify.Build();
        Extracted out;
        for (TopExp_Explorer f(unify.Shape(), TopAbs_FACE); f.More(); f.Next()) {
            const auto loops = readFace(TopoDS::Face(f.Current()));
            if (!loops) return std::unexpected(loops.error());
            for (const Profile& p : *loops) out.segments.insert(out.segments.end(), p.begin(), p.end());
        }
        if (out.segments.empty()) return std::unexpected("The plane does not cross the model.");
        return out;
    });
}
Result<Extracted> spun(const TopoDS_Shape& s, const Plane& plane, int sections) {
    return guarded([&]() -> Result<Extracted> {
        auto body = transformed(s, plane.toWorld().Inverted());
        if (!body) return std::unexpected(body.error());
        const auto env = turningEnvelope(*body, sections);
        if (!env) return std::unexpected(env.error());
        Extracted out;
        for (Polyline loop : env->part) {
            if (loop.size() < 3) continue;
            loop.push_back(loop.front());
            const Profile p = fitArcs(loop, env->arcs, {}, {}, 0.0025);
            out.segments.insert(out.segments.end(), p.begin(), p.end());
        }
        return out;
    });
}
Result<Extracted> project(const std::vector<TopoDS_Shape>& picked, const Plane& plane) {
    return guarded([&]() -> Result<Extracted> {
        Extracted out;
        const gp_Trsf back = plane.toWorld().Inverted();
        TopTools_IndexedMapOfShape edges;
        for (const TopoDS_Shape& s : picked) {
            if (s.ShapeType() == TopAbs_VERTEX) out.points.push_back(plane.local(BRep_Tool::Pnt(TopoDS::Vertex(s))));
            else TopExp::MapShapes(s, TopAbs_EDGE, edges);
        }
        const auto known = [&out](const Segment& n) { // two edges may project onto each other
            return std::ranges::any_of(out.segments, [&](const Segment& o) {
                const bool ends = (distance(o.a, n.a) < 1e-5 && distance(o.b, n.b) < 1e-5) || (distance(o.a, n.b) < 1e-5 && distance(o.b, n.a) < 1e-5);
                return ends && o.center.has_value() == n.center.has_value() && std::abs(o.radius() - n.radius()) < 1e-5
                    && (!o.center || (distance(*o.center, *n.center) < 1e-5 && (distance(o.a, n.a) < 1e-5 ? o.ccw == n.ccw : o.ccw != n.ccw)));
            });
        };
        for (int i = 1; i <= edges.Extent(); ++i) {
            const TopoDS_Edge e = TopoDS::Edge(edges(i));
            if (BRep_Tool::Degenerated(e)) continue;
            const TopoDS_Edge local = TopoDS::Edge(BRepBuilderAPI_Transform(e, back, true).Shape());
            const auto p = readCurve(BRepAdaptor_Curve(local), false);
            if (!p) return std::unexpected(p.error());
            for (const Segment& g : *p) {
                if (!g.center && distance(g.a, g.b) < 1e-6) { // seen end-on
                    if (std::ranges::none_of(out.points, [&](Point q) { return distance(q, g.a) < 1e-5; })) out.points.push_back(g.a);
                } else if (!known(g)) {
                    out.segments.push_back(g);
                }
            }
        }
        if (out.segments.empty() && out.points.empty()) return std::unexpected("Select edges, faces or points in the model first.");
        return out;
    });
}
TopoDS_Shape toShape(const Segment& s, const Plane& plane) {
    if (distance(s.a, s.b) < 1e-7 && (!s.center || s.radius() < 1e-7)) return BRepBuilderAPI_MakeVertex(plane.at(s.a)).Vertex();
    if (s.center) {
        Polyline mid;
        appendPoints(s, s.radius() * 0.3, mid);
        const GC_MakeArcOfCircle arc(plane.at(s.a), plane.at(mid[mid.size() / 2 - (mid.size() > 1 ? 1 : 0)]), plane.at(s.b));
        if (arc.IsDone()) return BRepBuilderAPI_MakeEdge(arc.Value()).Edge();
    }
    return BRepBuilderAPI_MakeEdge(plane.at(s.a), plane.at(s.b)).Edge();
}

Extents extents(const TopoDS_Shape& s) {
    Bnd_Box b;
    BRepBndLib::AddOptimal(s, b, false, false);
    if (b.IsVoid()) return {};
    return {b.CornerMin().XYZ(), b.CornerMax().XYZ()};
}
double volume(const TopoDS_Shape& s) {
    GProp_GProps g;
    BRepGProp::VolumeProperties(s, g);
    return g.Mass();
}
Physical physical(const TopoDS_Shape& s) {
    Physical p;
    TopTools_IndexedMapOfShape faces, edges, solids;
    TopExp::MapShapes(s, TopAbs_FACE, faces);
    TopExp::MapShapes(s, TopAbs_EDGE, edges);
    TopExp::MapShapes(s, TopAbs_SOLID, solids);
    p.faces = faces.Extent();
    p.edges = edges.Extent();
    p.solid = solids.Extent() > 0;
    GProp_GProps area, volume;
    BRepGProp::SurfaceProperties(s, area);
    p.area = area.Mass();
    p.centre = area.CentreOfMass().XYZ();
    if (p.solid) {
        BRepGProp::VolumeProperties(s, volume);
        p.volume = std::abs(volume.Mass());
        if (p.volume > 1e-9) p.centre = volume.CentreOfMass().XYZ();
    }
    return p;
}
bool sound(const TopoDS_Shape& s) { return BRepCheck_Analyzer(s).IsValid(); }

std::string toText(const TopoDS_Shape& s) {
    std::ostringstream out;
    BRepTools::Write(s, out, false, false, TopTools_FormatVersion_CURRENT);
    return out.str();
}
Result<TopoDS_Shape> fromText(const std::string& text) {
    return guarded([&]() -> Result<TopoDS_Shape> {
        std::istringstream in(text);
        TopoDS_Shape s;
        BRep_Builder b;
        BRepTools::Read(s, in, b);
        return checked(s);
    });
}

Reading read(const TopoDS_Shape& s, const gp_Pnt& click) {
    Reading out{click, {}, {}, {}, {}};
    if (s.IsNull()) return out;
    constexpr double kTiny = 1e-6;
    const auto degrees = [](const gp_Dir& d) { return std::acos(std::min(1.0, std::abs(d.Z()))) * 180 / std::numbers::pi; };
    // Turned around the lathe axis, and not only parallel with it.
    const auto turned = [](const gp_Ax1& a) { return std::abs(std::abs(a.Direction().Z()) - 1) < 1e-9 && std::hypot(a.Location().X(), a.Location().Y()) < 1e-4; };
    TopTools_IndexedMapOfShape corners;
    TopExp::MapShapes(s, TopAbs_VERTEX, corners);
    double best = 1e300, lo = 1e300, hi = -1e300;
    for (int i = 1; i <= corners.Extent(); ++i) {
        const gp_Pnt p = BRep_Tool::Pnt(TopoDS::Vertex(corners(i)));
        if (const double d = p.Distance(click); d < best) { best = d; out.at = p; }
        lo = std::min(lo, p.Z());
        hi = std::max(hi, p.Z());
    }
    if (s.ShapeType() == TopAbs_EDGE) {
        const BRepAdaptor_Curve c(TopoDS::Edge(s));
        if (c.GetType() == GeomAbs_Line) {
            if (std::abs(c.LastParameter() - c.FirstParameter()) < 1e7) out.length = GCPnts_AbscissaPoint::Length(c);
            out.angle = degrees(c.Line().Direction());
        } else if (c.GetType() == GeomAbs_Circle) {
            const gp_Circ circle = c.Circle();
            const bool whole = std::abs(c.LastParameter() - c.FirstParameter()) > 2 * std::numbers::pi - 1e-6;
            out.radius = circle.Radius();
            if (whole || turned(circle.Axis())) { out.diameter = 2 * circle.Radius(); out.at = circle.Location(); }
        }
    } else if (s.ShapeType() == TopAbs_FACE) {
        const BRepAdaptor_Surface f(TopoDS::Face(s));
        if (f.GetType() == GeomAbs_Cylinder) {
            out.radius = f.Cylinder().Radius();
            if (std::abs(f.LastUParameter() - f.FirstUParameter()) > std::numbers::pi || turned(f.Cylinder().Axis())) out.diameter = 2 * *out.radius;
            if (std::abs(f.LastVParameter() - f.FirstVParameter()) < 1e7) out.length = std::abs(f.LastVParameter() - f.FirstVParameter());
        } else if (f.GetType() == GeomAbs_Cone) {
            if (turned(f.Cone().Axis())) out.angle = std::abs(f.Cone().SemiAngle()) * 180 / std::numbers::pi;
            if (hi - lo > kTiny) out.length = hi - lo;
        } else if (f.GetType() == GeomAbs_Torus) out.radius = f.Torus().MinorRadius();
        else if (f.GetType() == GeomAbs_Sphere) out.radius = f.Sphere().Radius();
    }
    return out;
}
} // namespace nc::cad
