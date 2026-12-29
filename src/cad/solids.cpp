#include "cad/solids.hpp"
#include "core/turning.hpp"
#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Splitter.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeSolid.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_Sewing.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRepLib.hxx>
#include <BRepLib_ToolTriangulatedShape.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRepOffsetAPI_DraftAngle.hxx>
#include <BRepOffsetAPI_MakeFilling.hxx>
#include <BRepOffsetAPI_MakeOffsetShape.hxx>
#include <BRepOffsetAPI_MakePipe.hxx>
#include <BRepOffsetAPI_MakeThickSolid.hxx>
#include <BRepOffsetAPI_ThruSections.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepPrimAPI_MakeRevol.hxx>
#include <BRepPrimAPI_MakeSphere.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <ShapeFix_Shape.hxx>
#include <ShapeFix_Solid.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <algorithm>

namespace nc::cad {
namespace {
using Shape = Result<TopoDS_Shape>;
using Shapes = Result<std::vector<TopoDS_Shape>>;
template <class F> auto guarded(F&& f) -> decltype(f()) {
    try { return f(); }
    catch (const Standard_Failure& e) { const char* t = e.GetMessageString(); return std::unexpected(std::string("Geometry error: ") + (t && *t ? t : "unknown")); }
    catch (const std::exception& e) { return std::unexpected(std::string("Error: ") + e.what()); }
}
std::vector<TopoDS_Shape> all(const TopoDS_Shape& s, TopAbs_ShapeEnum type) {
    std::vector<TopoDS_Shape> out;
    for (TopExp_Explorer e(s, type); e.More(); e.Next()) out.push_back(e.Current());
    return out;
}
Shape checked(const TopoDS_Shape& s) {
    if (s.IsNull() || !TopExp_Explorer(s, TopAbs_FACE).More()) return std::unexpected("The operation gave no shape.");
    return s;
}
// Solids must enclose a positive volume, or later cuts turn inside out.
TopoDS_Shape outward(TopoDS_Shape s) { if (!all(s, TopAbs_SOLID).empty() && volume(s) < 0) s.Reverse(); return s; }
Result<TopoDS_Wire> wireOf(const Placed& p) {
    BRepBuilderAPI_MakeWire w;
    for (const Segment& s : p.profile) if (s.center || distance(s.a, s.b) > 1e-7) w.Add(TopoDS::Edge(toShape(s, p.plane)));
    if (!w.IsDone()) return std::unexpected("The outline is not connected.");
    return w.Wire();
}
Shape compound(const std::vector<TopoDS_Shape>& parts) {
    if (parts.size() == 1) return checked(parts[0]);
    TopoDS_Compound c;
    BRep_Builder b;
    b.MakeCompound(c);
    for (const auto& s : parts) b.Add(c, s);
    return checked(c);
}
} // namespace

Shape sphere(const gp_Pnt& c, double r) {
    return guarded([&]() -> Shape {
        if (r <= 0) return std::unexpected("The radius must be positive.");
        return checked(BRepPrimAPI_MakeSphere(c, r).Shape());
    });
}
Shape loft(const std::vector<Placed>& sections, bool solid) {
    return guarded([&]() -> Shape {
        if (sections.size() < 2) return std::unexpected("Select two or more shapes.");
        BRepOffsetAPI_ThruSections t(solid, false);
        for (const Placed& p : sections) { const auto w = wireOf(p); if (!w) return std::unexpected(w.error()); t.AddWire(*w); }
        t.CheckCompatibility(true);
        t.Build();
        if (!t.IsDone()) return std::unexpected("The shapes could not be joined.");
        return checked(outward(t.Shape()));
    });
}
Shape sweep(const Placed& section, const Placed& path, bool solid) {
    return guarded([&]() -> Shape {
        const auto w = wireOf(section), spine = wireOf(path);
        if (!w) return std::unexpected(w.error());
        if (!spine) return std::unexpected(spine.error());
        TopoDS_Shape profile = *w;
        if (solid) { const auto f = flatSheet({section.profile}, section.plane); if (!f) return f; profile = *f; }
        BRepOffsetAPI_MakePipe p(*spine, profile);
        if (!p.IsDone()) return std::unexpected("The shape could not be swept along the path.");
        return checked(outward(p.Shape()));
    });
}
Shape flatSheet(const std::vector<Profile>& loops, const Plane& plane) {
    return guarded([&]() -> Shape {
        const auto solid = extrude(loops, 1.0, plane); // the start face of an extrusion has the holes in place
        if (!solid) return solid;
        for (const auto& f : all(*solid, TopAbs_FACE)) {
            const BRepAdaptor_Surface s(TopoDS::Face(f));
            if (s.GetType() == GeomAbs_Plane && s.Plane().Axis().IsParallel(gp_Ax1(plane.origin, plane.normal()), 1e-9) && s.Plane().Distance(plane.origin) < 1e-7) return checked(f);
        }
        return std::unexpected("The operation gave no shape.");
    });
}
Shape extrudeSheet(const Placed& p, double len) {
    return guarded([&]() -> Shape {
        if (std::abs(len) < 1e-6) return std::unexpected("The length must not be zero.");
        const auto w = wireOf(p);
        if (!w) return std::unexpected(w.error());
        return checked(BRepPrimAPI_MakePrism(*w, gp_Vec(p.plane.normal()) * len).Shape());
    });
}
Shape revolveSheet(const Placed& p, double degrees) {
    return guarded([&]() -> Shape {
        const auto w = wireOf(p);
        if (!w) return std::unexpected(w.error());
        return checked(BRepPrimAPI_MakeRevol(*w, gp_Ax1(p.plane.origin, p.plane.h), radians(degrees)).Shape());
    });
}
Shape coons(const std::vector<Placed>& border) {
    return guarded([&]() -> Shape {
        BRepOffsetAPI_MakeFilling f;
        int n = 0;
        for (const Placed& p : border) for (const Segment& s : p.profile) { f.Add(TopoDS::Edge(toShape(s, p.plane)), GeomAbs_C0); ++n; }
        if (n < 2) return std::unexpected("Select the edges around the patch.");
        f.Build();
        if (!f.IsDone()) return std::unexpected("No surface fits between these edges.");
        return checked(f.Shape());
    });
}
Shape sheetFrom(const std::vector<TopoDS_Shape>& faces) {
    return guarded([&]() -> Shape {
        std::vector<TopoDS_Shape> f;
        for (const auto& s : faces) if (s.ShapeType() == TopAbs_FACE) f.push_back(s);
        if (f.empty()) return std::unexpected("Select faces in the model first.");
        return f.size() == 1 ? checked(f[0]) : stitch(f);
    });
}
Shape stitch(const std::vector<TopoDS_Shape>& sheets) {
    return guarded([&]() -> Shape {
        BRepBuilderAPI_Sewing sew(0.01);
        for (const auto& s : sheets) sew.Add(s);
        sew.Perform();
        return checked(sew.SewedShape());
    });
}
Shape extendSheet(const TopoDS_Shape& s, double len) {
    return guarded([&]() -> Shape {
        const auto f = all(s, TopAbs_FACE);
        if (f.size() != 1) return std::unexpected("Select a sheet with one face.");
        if (len <= 0) return std::unexpected("The length must be positive.");
        TopoDS_Face out;
        BRepLib::ExtendFace(TopoDS::Face(f[0]), len, true, true, true, true, out);
        return checked(out);
    });
}
Shape solidify(const TopoDS_Shape& s) {
    return guarded([&]() -> Shape {
        std::vector<TopoDS_Shape> out;
        for (const auto& shell : all(s, TopAbs_SHELL)) if (BRep_Tool::IsClosed(shell)) out.push_back(outward(ShapeFix_Solid().SolidFromShell(TopoDS::Shell(shell))));
        if (out.empty()) return std::unexpected("The sheet is not closed all the way round. Stitch it first.");
        return compound(out);
    });
}
Shape heal(const TopoDS_Shape& s) {
    return guarded([&]() -> Shape {
        ShapeFix_Shape f(s);
        f.SetPrecision(1e-4);
        f.SetMaxTolerance(0.02);
        f.Perform();
        return checked(f.Shape());
    });
}
Shapes unstitch(const TopoDS_Shape& s) {
    auto f = all(s, TopAbs_FACE);
    if (f.empty()) return std::unexpected("The operation gave no shape.");
    if (f.size() > 500) return std::unexpected("The model has too many faces to take apart.");
    return f;
}
Shape shell(const TopoDS_Shape& s, const std::vector<TopoDS_Shape>& faces, double t) {
    return guarded([&]() -> Shape {
        TopTools_ListOfShape open;
        for (const auto& f : faces) if (f.ShapeType() == TopAbs_FACE) open.Append(f);
        if (open.IsEmpty() || t <= 0) return std::unexpected("Select the faces to open, and give a positive thickness.");
        BRepOffsetAPI_MakeThickSolid m;
        m.MakeThickSolidByJoin(s, open, -t, 1e-3);
        if (!m.IsDone()) return std::unexpected("The model could not be hollowed with this thickness.");
        return checked(outward(m.Shape()));
    });
}
Shape offset(const TopoDS_Shape& s, double d) {
    return guarded([&]() -> Shape {
        if (std::abs(d) < 1e-6) return std::unexpected("The distance must not be zero.");
        BRepOffsetAPI_MakeOffsetShape m;
        m.PerformByJoin(s, d, 1e-3);
        if (!m.IsDone()) return std::unexpected("The model could not be offset by this distance.");
        const bool solid = !all(s, TopAbs_SOLID).empty();
        return solid && all(m.Shape(), TopAbs_SOLID).empty() ? solidify(m.Shape()) : checked(outward(m.Shape()));
    });
}
Shape draft(const TopoDS_Shape& s, const std::vector<TopoDS_Shape>& faces, double degrees, const Plane& n) {
    return guarded([&]() -> Shape {
        if (faces.empty()) return std::unexpected("Select faces in the model first.");
        BRepOffsetAPI_DraftAngle d(s);
        for (const auto& f : faces) {
            if (f.ShapeType() != TopAbs_FACE) continue;
            d.Add(TopoDS::Face(f), n.normal(), radians(degrees), gp_Pln(n.origin, n.normal()));
            if (!d.AddDone()) return std::unexpected("This face cannot be tilted.");
        }
        d.Build();
        if (!d.IsDone()) return std::unexpected("This face cannot be tilted.");
        return checked(d.Shape());
    });
}
Shapes slice(const TopoDS_Shape& s, const Plane& p) {
    return guarded([&]() -> Shapes {
        const Extents e = extents(s);
        const double size = (e.hi - e.lo).Modulus() + gp_Pnt((e.hi + e.lo) / 2).Distance(p.origin) + 10;
        TopTools_ListOfShape what, with;
        what.Append(s);
        with.Append(BRepBuilderAPI_MakeFace(gp_Pln(p.origin, p.normal()), -size, size, -size, size).Face());
        BRepAlgoAPI_Splitter split;
        split.SetArguments(what);
        split.SetTools(with);
        split.SetNonDestructive(true);
        split.Build();
        if (!split.IsDone()) return std::unexpected("The model could not be divided.");
        auto out = all(split.Shape(), TopAbs_SOLID);
        if (out.empty()) out = all(split.Shape(), TopAbs_FACE);
        if (out.size() < 2) return std::unexpected("The plane does not cross the model.");
        return out;
    });
}
Shapes separate(const TopoDS_Shape& s) {
    auto out = all(s, TopAbs_SOLID);
    if (out.empty()) out = all(s, TopAbs_SHELL);
    if (out.size() < 2) return std::unexpected("The model is a single piece.");
    return out;
}

Result<std::vector<Hole>> holes(const TopoDS_Shape& s, const Plane& plane, double tol) {
    return guarded([&]() -> Result<std::vector<Hole>> {
        std::vector<Hole> out;
        for (const auto& f : all(s, TopAbs_FACE)) {
            const BRepAdaptor_Surface a(TopoDS::Face(f));
            if (a.GetType() != GeomAbs_Cylinder || !a.Cylinder().Axis().IsParallel(gp_Ax1(plane.origin, plane.normal()), 1e-4)) continue;
            // Material outside the cylinder: the face normal points at the axis.
            const bool outwardNormal = a.Cylinder().Direct() == (f.Orientation() != TopAbs_REVERSED);
            if (outwardNormal) continue;
            const Hole h{plane.local(a.Cylinder().Location()), a.Cylinder().Radius()};
            if (std::ranges::none_of(out, [&](const Hole& o) { return distance(o.centre, h.centre) < tol && std::abs(o.radius - h.radius) < tol; })) out.push_back(h);
        }
        if (out.empty()) return std::unexpected("No holes run along the depth axis of the coordinate system.");
        return out;
    });
}
Result<Extracted> silhouette(const TopoDS_Shape& s, const Plane& plane, double tol) {
    return guarded([&]() -> Result<Extracted> {
        BRepMesh_IncrementalMesh(s, tol, false, 0.2, true);
        Region parts;
        for (const auto& f : all(s, TopAbs_FACE)) {
            TopLoc_Location at;
            const auto mesh = BRep_Tool::Triangulation(TopoDS::Face(f), at);
            if (mesh.IsNull()) continue;
            Region face;
            for (int i = 1; i <= mesh->NbTriangles(); ++i) {
                int a = 0, b = 0, c = 0;
                mesh->Triangle(i).Get(a, b, c);
                Polyline t;
                for (const int k : {a, b, c}) t.push_back(plane.local(mesh->Node(k).Transformed(at.Transformation())));
                const double w = area({t});
                if (std::abs(w) < 1e-9) continue;
                if (w < 0) std::ranges::reverse(t);
                face.push_back(std::move(t));
            }
            const Region joined = unite(face, {});
            parts.insert(parts.end(), joined.begin(), joined.end());
        }
        // Close the hairlines between neighbouring triangles before reading the outline.
        const Region outline = inflate(inflate(unite(parts, {}), 0.002), -0.002);
        Extracted out;
        for (Polyline l : outline) {
            if (std::abs(area({l})) < 0.01 || l.size() < 3) continue;
            l.push_back(l.front());
            const Profile p = fitArcs(l, {}, {}, {}, std::max(0.003, tol));
            out.segments.insert(out.segments.end(), p.begin(), p.end());
        }
        if (out.segments.empty()) return std::unexpected("The operation gave no shape.");
        return out;
    });
}

} // namespace nc::cad
