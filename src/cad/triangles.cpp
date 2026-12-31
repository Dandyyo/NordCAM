#include "cad/triangles.hpp"
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRep_Tool.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <algorithm>

namespace nc::cad {

Result<ModelMesh> triangles(const TopoDS_Shape& s, const gp_Trsf& toSpindle, double tolerance) {
    if (s.IsNull()) return std::unexpected("The model is empty.");
    try {
        // A copy of its own, so that the picture of the model keeps the triangles it has.
        BRepBuilderAPI_Copy copy(s, false, false);
        const TopoDS_Shape own = copy.Shape();
        const BRepMesh_IncrementalMesh mesh(own, tolerance, false, 0.2, true);
        TopTools_IndexedMapOfShape faces;
        TopExp::MapShapes(own, TopAbs_FACE, faces); // in the same order as in the model
        std::vector<std::array<Point3, 3>> loose;
        std::vector<int> numbers;
        for (int i = 1; i <= faces.Extent(); ++i) {
            const TopoDS_Face& face = TopoDS::Face(faces(i));
            TopLoc_Location at;
            const Handle(Poly_Triangulation) t = BRep_Tool::Triangulation(face, at);
            if (t.IsNull()) continue;
            const gp_Trsf place = toSpindle * at.Transformation();
            const bool turned = (face.Orientation() == TopAbs_REVERSED) != (place.IsNegative());
            for (int k = 1; k <= t->NbTriangles(); ++k) {
                int a = 0, b = 0, c = 0;
                t->Triangle(k).Get(a, b, c);
                if (turned) std::swap(b, c);
                const auto node = [&](int n) { const gp_Pnt p = t->Node(n).Transformed(place); return Point3{p.X(), p.Y(), p.Z()}; };
                loose.push_back({node(a), node(b), node(c)});
                numbers.push_back(i - 1);
            }
        }
        if (loose.empty()) return std::unexpected("The model has no surface.");
        ModelMesh out = ModelMesh::joined(loose, numbers);
        out.faceCount = faces.Extent();
        return out;
    } catch (const Standard_Failure&) { return std::unexpected("The surface of the model could not be made into triangles."); }
}
std::vector<int> faceNumbers(const TopoDS_Shape& s, const std::vector<TopoDS_Shape>& picked) {
    TopTools_IndexedMapOfShape faces;
    TopExp::MapShapes(s, TopAbs_FACE, faces);
    std::vector<int> out;
    for (const TopoDS_Shape& p : picked) if (p.ShapeType() == TopAbs_FACE) if (const int i = faces.FindIndex(p); i > 0) out.push_back(i - 1);
    std::ranges::sort(out);
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}
std::vector<TopoDS_Shape> facesOf(const TopoDS_Shape& s, const std::vector<int>& numbers) {
    TopTools_IndexedMapOfShape faces;
    TopExp::MapShapes(s, TopAbs_FACE, faces);
    std::vector<TopoDS_Shape> out;
    for (const int i : numbers) if (i >= 0 && i < faces.Extent()) out.push_back(faces(i + 1));
    return out;
}

} // namespace nc::cad
