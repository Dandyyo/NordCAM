#include "viewer.hpp"
#include "core/offset.hpp"
#include "panels.hpp"
#include "theme.hpp"
#include "units.hpp"
#include <AIS_Trihedron.hxx>
#include <AIS_ViewCube.hxx>
#include <Aspect_DisplayConnection.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRep_Builder.hxx>
#include <Geom_Axis2Placement.hxx>
#include <Graphic3d_ArrayOfSegments.hxx>
#include <Graphic3d_Text.hxx>
#include <OpenGl_GraphicDriver.hxx>
#include <PrsMgr_PresentationManager.hxx>
#include <Prs3d_DatumAspect.hxx>
#include <Prs3d_LineAspect.hxx>
#include <Prs3d_PointAspect.hxx>
#include <Prs3d_ShadingAspect.hxx>
#include <Prs3d_TextAspect.hxx>
#include <QKeyEvent>
#include <AIS_TextLabel.hxx>
#include <QDragEnterEvent>
#include <QFileInfo>
#include <QMimeData>
#include <QMouseEvent>
#include <TColStd_HArray1OfByte.hxx>
#include <TColStd_IndexedDataMapOfStringString.hxx>
#include <TCollection_ExtendedString.hxx>
#include <QTimer>
#include <QtConcurrent>
#include <SelectMgr_EntityOwner.hxx>
#include <StdSelect_BRepOwner.hxx>
#include <TopoDS_Compound.hxx>
#include <V3d.hxx>
#include <gp_Lin.hxx>
#include <gp_Pln.hxx>
#include <algorithm>
#include <array>
#include <map>
#ifdef _WIN32
#include <WNT_Window.hxx>
#else
#include <Xw_Window.hxx>
#endif

using namespace nc;

namespace {
// Coloured line segments or triangles, drawn in one go and never selectable.
class Primitives : public AIS_InteractiveObject {
    DEFINE_STANDARD_RTTI_INLINE(Primitives, AIS_InteractiveObject)
public:
    struct Lines { std::vector<gp_Pnt> points; Quantity_Color color; Aspect_TypeOfLine type; double width; };
    std::vector<Lines> lines;
    struct Area { std::vector<gp_Pnt> triangles; Quantity_Color color; };
    std::vector<Area> areas; // flat colours, drawn after the lines and each on top of the one before
    Handle(Poly_Triangulation) mesh;
    Quantity_Color meshColor;
    Handle(Graphic3d_ArrayOfTriangles) ready; // instead of the mesh, when it was made beforehand
    std::function<Quantity_Color(int)> colourOf; // for each node, instead of the one colour
    float transparency{0};
private:
    void Compute(const Handle(PrsMgr_PresentationManager)&, const Handle(Prs3d_Presentation)& prs, const Standard_Integer) override {
        for (const Lines& l : lines) {
            if (l.points.size() < 2) continue;
            Handle(Graphic3d_ArrayOfSegments) a = new Graphic3d_ArrayOfSegments(static_cast<int>(l.points.size()));
            for (const gp_Pnt& p : l.points) a->AddVertex(p);
            const auto g = prs->NewGroup();
            g->SetGroupPrimitivesAspect(new Graphic3d_AspectLine3d(l.color, l.type, l.width));
            g->AddPrimitiveArray(a);
        }
        for (const Area& f : areas) {
            Handle(Graphic3d_ArrayOfTriangles) a = new Graphic3d_ArrayOfTriangles(static_cast<int>(f.triangles.size()));
            for (const gp_Pnt& p : f.triangles) a->AddVertex(p);
            Handle(Graphic3d_AspectFillArea3d) fill = new Graphic3d_AspectFillArea3d(Aspect_IS_SOLID, f.color, f.color, Aspect_TOL_SOLID, 1, Graphic3d_MaterialAspect(), Graphic3d_MaterialAspect());
            fill->SetShadingModel(Graphic3d_TypeOfShadingModel_Unlit);
            fill->SetFaceCulling(Graphic3d_TypeOfBackfacingModel_DoubleSided);
            const auto g = prs->NewGroup();
            g->SetGroupPrimitivesAspect(fill);
            g->AddPrimitiveArray(a);
        }
        if (!ready.IsNull()) paint(prs, ready);
        if (!mesh.IsNull()) {
            Handle(Graphic3d_ArrayOfTriangles) a = new Graphic3d_ArrayOfTriangles(mesh->NbNodes(), mesh->NbTriangles() * 3, true, static_cast<bool>(colourOf));
            for (int i = 1; i <= mesh->NbNodes(); ++i) if (colourOf) a->AddVertex(mesh->Node(i), mesh->Normal(i), colourOf(i)); else a->AddVertex(mesh->Node(i), mesh->Normal(i));
            for (int i = 1; i <= mesh->NbTriangles(); ++i) {
                int x = 0, y = 0, z = 0;
                mesh->Triangle(i).Get(x, y, z);
                a->AddEdges(x, y, z);
            }
            paint(prs, a);
        }
    }
    void paint(const Handle(Prs3d_Presentation)& prs, const Handle(Graphic3d_ArrayOfTriangles)& a) {
            Graphic3d_MaterialAspect m(Graphic3d_NameOfMaterial_Steel);
            m.SetSpecularColor(Quantity_Color(0.03, 0.03, 0.03, Quantity_TOC_RGB)); // no glare on faces that look straight at the viewer
            m.SetAmbientColor(Quantity_Color(0.1, 0.1, 0.1, Quantity_TOC_RGB));
            m.SetColor(colourOf ? Quantity_Color(Quantity_NOC_WHITE) : meshColor);
            m.SetTransparency(transparency);
            Handle(Graphic3d_AspectFillArea3d) fill = new Graphic3d_AspectFillArea3d(Aspect_IS_SOLID, meshColor, meshColor, Aspect_TOL_SOLID, 1, m, m);
            fill->SetFaceCulling(Graphic3d_TypeOfBackfacingModel_DoubleSided);
            const auto g = prs->NewGroup();
            g->SetGroupPrimitivesAspect(fill);
            g->AddPrimitiveArray(a);
    }
    void ComputeSelection(const Handle(SelectMgr_Selection)&, const Standard_Integer) override {}
};
Handle(Graphic3d_ArrayOfTriangles) arrayOf(const Solid::Mesh& m) {
    const int faces = static_cast<int>(m.faces());
    Handle(Graphic3d_ArrayOfTriangles) a = new Graphic3d_ArrayOfTriangles(4 * faces, 6 * faces, true);
    for (std::size_t i = 0; i < m.nodes.size(); ++i) { const auto &p = m.nodes[i], &n = m.normals[i]; a->AddVertex(p[0], p[1], p[2], n[0], n[1], n[2]); }
    for (int k = 1; k < 4 * faces; k += 4) { a->AddEdges(k, k + 1, k + 2); a->AddEdges(k, k + 2, k + 3); }
    return a;
}
// The cube in the corner. Its own texts are always written with Z up; on a lathe X is up, and then they would lie down.
class Cube : public AIS_ViewCube {
    DEFINE_STANDARD_RTTI_INLINE(Cube, AIS_ViewCube)
public:
    Cube() { for (int i = V3d_Xpos; i <= V3d_Zneg; ++i) SetBoxSideLabel(static_cast<V3d_TypeOfOrientation>(i), ""); }
    bool turns{true};
    double scale{1}; // of the screen. The text follows the dots to the inch too, and must not count it twice.
    std::map<V3d_TypeOfOrientation, QString> sides;
protected:
    void Compute(const Handle(PrsMgr_PresentationManager)& m, const Handle(Prs3d_Presentation)& prs, const Standard_Integer mode) override {
        AIS_ViewCube::Compute(m, prs, mode);
        if (mode != 0) return;
        const auto g = prs->NewGroup();
        g->SetGroupPrimitivesAspect(Attributes()->TextAspect()->Aspect());
        for (const auto& [side, name] : sides) {
            const gp_Dir out = V3d::GetProjAxis(side), high = turns ? gp::DX() : gp::DZ();
            // The two sides across it are read by someone who stands where the part is usually seen from.
            const gp_Dir up = !out.IsParallel(high, 0.1) ? high : turns ? gp_Dir(0, -out.X(), 0) : gp_Dir(0, out.Z(), 0);
            Handle(Graphic3d_Text) t = new Graphic3d_Text(static_cast<float>(Size() / scale * (name.size() < 3 ? 0.5 : 0.32)));
            t->SetText(name.toUtf8().constData());
            t->SetOrientation(gp_Ax2(gp_Pnt(out.XYZ() * (Size() / 2 + BoxFacetExtension() + 2)), out, up.Crossed(out)));
            t->SetOwnAnchorPoint(false);
            t->SetHorizontalAlignment(Graphic3d_HTA_CENTER);
            t->SetVerticalAlignment(Graphic3d_VTA_CENTER);
            g->AddText(t);
        }
    }
};
// Small filled square: connectors, terminators and machining markers.
Handle(Prs3d_PointAspect) square(const Quantity_Color& c, int size) {
    const int bytes = (size + 7) / 8;
    Handle(TColStd_HArray1OfByte) bits = new TColStd_HArray1OfByte(1, bytes * size);
    bits->Init(255);
    return new Prs3d_PointAspect(c, size, size, bits);
}
[[maybe_unused]] Quantity_Color rgb(int r, int g, int b) { return {r / 255.0, g / 255.0, b / 255.0, Quantity_TOC_sRGB}; }
} // namespace

const std::vector<LeftBand>& leftBands() {
    static const std::vector<LeftBand> bands{{-kSame, QColor(240, 70, 60)}, {kSame, QColor(176, 184, 190)}, {0.1, QColor(150, 225, 255)}, {0.5, QColor(70, 165, 255)}, {2, QColor(40, 95, 235)}, {1e9, QColor(130, 60, 200)}};
    return bands;
}
Viewer::Viewer(QWidget* parent) : QWidget(parent) {
    setAttribute(Qt::WA_PaintOnScreen);
    setAttribute(Qt::WA_NoSystemBackground);
    setAttribute(Qt::WA_DontCreateNativeAncestors); // the rest of the window stays ordinary Qt
    setAttribute(Qt::WA_NativeWindow);
    setAcceptDrops(true);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setMinimumSize(320, 240);
    rest_.setSingleShot(true);
    connect(&rest_, &QTimer::timeout, this, [this] { if (!hover_.empty()) emit hoveredFor(true); });
    init();
}
Viewer::~Viewer() {
    if (!context_.IsNull()) context_->RemoveAll(false);
    if (!view_.IsNull()) view_->Remove();
}

void Viewer::init() {
    Handle(Aspect_DisplayConnection) display = new Aspect_DisplayConnection();
    Handle(OpenGl_GraphicDriver) driver = new OpenGl_GraphicDriver(display, false);
    driver->ChangeOptions().swapInterval = 0;
    viewer_ = new V3d_Viewer(driver);
    viewer_->SetDefaultLights();
    viewer_->SetLightOn();
    Graphic3d_ZLayerSettings flat; // the markers: over everything, in the order they are drawn
    flat.SetEnableDepthTest(false);
    flat.SetEnableDepthWrite(false);
    flat.SetImmediate(true); // as the two layers it is over
    // The toolpaths lie on the shape, so they are drawn over it. Each new layer comes below the one before.
    for (int* layer : {&flatLayer_, &pathLayer_, &lineLayer_}) viewer_->InsertLayerAfter(*layer, flat, Graphic3d_ZLayerId_TopOSD);
    view_ = viewer_->CreateView();
    view_->SetImmediateUpdate(false); // until it is shown
#ifdef _WIN32
    Handle(WNT_Window) window = new WNT_Window(reinterpret_cast<Aspect_Handle>(winId()));
#else
    Handle(Xw_Window) window = new Xw_Window(display, static_cast<Aspect_Drawable>(winId()));
#endif
    view_->SetWindow(window);
    if (!window->IsMapped()) window->Map();
    setSky();
    view_->ChangeRenderingParams().NbMsaaSamples = 4;
    view_->ChangeRenderingParams().RenderResolutionScale = 1.0f;
    context_ = new AIS_InteractiveContext(viewer_);
    context_->SetDisplayMode(AIS_Shaded, false);
    context_->SetPixelTolerance(6);
    context_->HighlightStyle(Prs3d_TypeOfHighlight_LocalDynamic)->SetColor(rgb(0, 190, 220));
    context_->HighlightStyle(Prs3d_TypeOfHighlight_Dynamic)->SetColor(rgb(0, 190, 220));
    context_->HighlightStyle(Prs3d_TypeOfHighlight_LocalSelected)->SetColor(rgb(255, 90, 215));
    context_->HighlightStyle(Prs3d_TypeOfHighlight_Selected)->SetColor(rgb(255, 90, 215));
    Handle(AIS_ViewCube) cube = new Cube();
    cube->SetSize(46);
    cube->SetFixedAnimationLoop(false);
    cube->SetDrawAxes(true);
    cube->SetBoxColor(rgb(178, 188, 198));
    cube->SetTextColor(rgb(24, 30, 36));
    cube->Attributes()->TextAspect()->Aspect()->SetTextFontAspect(Font_FA_Bold); // it is small, and seen from the side
    if (!cube->Attributes()->HasOwnDatumAspect()) cube->Attributes()->SetDatumAspect(new Prs3d_DatumAspect());
    for (const auto part : {Prs3d_DatumParts_XAxis, Prs3d_DatumParts_YAxis, Prs3d_DatumParts_ZAxis}) cube->Attributes()->DatumAspect()->TextAspect(part)->SetColor(rgb(225, 232, 238));
    cube->SetTransformPersistence(new Graphic3d_TransformPers(Graphic3d_TMF_TriedronPers, Aspect_TOTP_RIGHT_UPPER, Graphic3d_Vec2i(80, 80)));
    cube_ = cube;
    nameCube(true);
    context_->Display(cube, false);
    band_ = new AIS_RubberBand(rgb(255, 255, 255), Aspect_TOL_DASH, 1.0);
    setView(gp_Dir(0.45, 1, 0.55), gp_Dir(1, 0, 0));
}

// A turned part has a front and a back along Z; on a milling machine Z is up, and the operator stands at Y-.
void Viewer::nameCube(bool turns) {
    const Handle(Cube) c = Handle(Cube)::DownCast(cube_);
    if (c->turns == turns && !c->sides.empty()) return;
    c->turns = turns;
    if (turns) c->sides = {{V3d_Zpos, tr("Front\n(Z+)")}, {V3d_Zneg, tr("Back\n(Z-)")}, {V3d_Xpos, "X+"}, {V3d_Xneg, "X-"}, {V3d_Ypos, "Y+"}, {V3d_Yneg, "Y-"}};
    else c->sides = {{V3d_Zpos, tr("Top")}, {V3d_Zneg, tr("Bottom")}, {V3d_Xpos, tr("Right")}, {V3d_Xneg, tr("Left")}, {V3d_Ypos, tr("Back")}, {V3d_Yneg, tr("Front")}};
    c->SetToUpdate();
    if (context_->IsDisplayed(cube_)) context_->Redisplay(cube_, false);
}
QStringList Viewer::cubeTexts() const { QStringList out; for (const auto& [side, name] : Handle(Cube)::DownCast(cube_)->sides) out << name; return out; }
void Viewer::setSky() {
    const auto c = [](const QColor& q) { return rgb(q.red(), q.green(), q.blue()); };
    view_->SetBgGradientColors(c(theme().sky), c(theme().ground), Aspect_GFM_VER);
}
QPoint Viewer::pixel(const gp_Pnt& p) const { int x = 0, y = 0; view_->Convert(p.X(), p.Y(), p.Z(), x, y); return {x, y}; }
QPoint Viewer::onScreen(const gp_Pnt& p) const { const QPoint q = pixel(p); const double r = devicePixelRatioF(); return {qRound(q.x() / r), qRound(q.y() / r)}; }
QPoint Viewer::pixel(QPointF p) const { const double r = devicePixelRatioF(); return {qRound(p.x() * r), qRound(p.y() * r)}; }

void Viewer::clear(std::vector<Handle(AIS_InteractiveObject)>& list) {
    for (const auto& o : list) context_->Remove(o, false);
    list.clear();
}
void Viewer::activate(const Handle(AIS_InteractiveObject)& o) {
    context_->Deactivate(o);
    if (taking_ && !geoIndex_.contains(o.get())) { for (const TopAbs_ShapeEnum t : {TopAbs_VERTEX, TopAbs_EDGE, TopAbs_FACE}) context_->Activate(o, AIS_Shape::SelectionMode(t)); return; }
    if (geoIndex_.contains(o.get()) || mode_ == PickMode::Bodies) { context_->Activate(o, 0); return; }
    if (mode_ == PickMode::Points) { context_->Activate(o, AIS_Shape::SelectionMode(TopAbs_VERTEX)); return; }
    if (mode_ != PickMode::Edges) context_->Activate(o, AIS_Shape::SelectionMode(TopAbs_FACE));
    if (mode_ != PickMode::Faces) context_->Activate(o, AIS_Shape::SelectionMode(TopAbs_EDGE));
}

Viewer::Object Viewer::label(const QString& text, const gp_Pnt& at, const Quantity_Color& c, double height) {
    Handle(AIS_TextLabel) l = new AIS_TextLabel();
    l->SetText(TCollection_ExtendedString(text.toUtf8().constData(), true));
    l->SetPosition(at);
    l->SetColor(c);
    l->SetHeight(height);
    l->SetFont(Font_NOF_SANS_SERIF);
    l->SetZLayer(Graphic3d_ZLayerId_Topmost);
    context_->Display(l, 0, -1, false);
    return l;
}

void Viewer::show(const State& s) {
    const auto keepGeometry = picked_;
    dropHover();
    rightClicked_.clear();
    clear(geometry_);
    clear(dimensions_);
    geoIndex_.clear();
    geoShape_.clear();
    elsewhere_.clear();
    snaps_.clear();
    nameCube(!s.machine || s.machine->turns());
    plane_ = s.plane();
    lathePlane_ = s.lathe();
    clear(axes_);
    const auto axes = [this](const cad::Plane& p, double size, const Quantity_Color& c, bool lathe) {
        Handle(AIS_Trihedron) a = new AIS_Trihedron(new Geom_Axis2Placement(gp_Ax2(p.origin, p.normal(), p.h)));
        a->SetSize(size);
        a->SetLabel(Prs3d_DatumParts_XAxis, lathe ? "Z" : "H");
        a->SetLabel(Prs3d_DatumParts_YAxis, lathe ? "X" : "V");
        a->SetLabel(Prs3d_DatumParts_ZAxis, "D");
        for (const auto part : {Prs3d_DatumParts_XAxis, Prs3d_DatumParts_YAxis, Prs3d_DatumParts_ZAxis}) a->SetTextColor(part, c);
        context_->Display(a, 0, -1, false);
        axes_.push_back(a);
    };
    axes(plane_, 20, rgb(235, 235, 235), s.lathe());
    // Z0 of the spindle that is not worked on.
    if (const Cs& other = s.planes[s.plane().second ? 0 : kSecondPlane]; !s.machine || s.machine->spindles > 1) axes(other, 12, rgb(150, 165, 180), true);
    if (std::abs(secondZ_ - s.secondZ) > 1e-9) { // the view stays at what it looks at
        if (atSecond_) { gp_Trsf t; t.SetTranslation(gp_Vec(0, 0, s.secondZ - secondZ_)); view_->Camera()->Transform(t); }
        secondZ_ = s.secondZ;
        clip();
    }
    workAtSecond_ = s.plane().second;
    if (!simulating_) lookAtSpindle(workAtSecond_);
    // Unchanged models stay as they are, with whatever is selected on them.
    std::erase_if(bodies_, [&](const auto& item) {
        const Body* b = s.body(item.first);
        if (b && b->visible && bodiesVisible_ && b->shape.IsEqual(item.second.shape) && b->colour == item.second.colour) return false;
        bodyIndex_.erase(item.second.object.get());
        context_->Remove(item.second.object, false);
        return true;
    });
    for (const Body& b : s.bodies) {
        if (!b.visible || !bodiesVisible_ || bodies_.contains(b.uid)) continue;
        Handle(AIS_Shape) a = new AIS_Shape(b.shape);
        const QColor paint = modelColour(b);
        a->SetColor(rgb(paint.red(), paint.green(), paint.blue()));
        a->Attributes()->SetFaceBoundaryDraw(true);
        a->Attributes()->SetFaceBoundaryAspect(new Prs3d_LineAspect(rgb(20, 28, 36), Aspect_TOL_SOLID, 1.0));
        bodyIndex_[a.get()] = b.uid;
        bodies_[b.uid] = {b.shape, b.colour, a, {}, {}};
        context_->Display(a, AIS_Shaded, 0, false);
        activate(a);
        if (simulating_) context_->Erase(a, false); // the context has to know it, or it cannot be selected
    }
    double reach = 300;
    for (const Element& e : s.sketch.items) reach = std::max({reach, std::abs(e.p.z) * 8, std::abs(e.p.x) * 8, e.radius * 8});
    const Quantity_Color blue = rgb(95, 180, 255), yellow = rgb(255, 224, 60), gray = rgb(125, 140, 155), red = rgb(255, 95, 85);
    for (const Element& e : s.sketch.items) {
        const Workgroup* g = s.group(e.group);
        if (!g || !s.shown(*g)) continue;
        const bool current = e.group == s.activeGroup;
        cad::Plane plane = s.planeOf(e);
        plane.origin.Translate(gp_Vec(plane.normal()) * e.depth);
        TopoDS_Shape shape;
        Quantity_Color colour = gray;
        const bool trimmed = s.sketch.trimmed(e.id) || (e.kind == Kind::Circle && s.sketch.pointsOn(e.id).size() == 2);
        if (e.kind == Kind::Point) { shape = cad::toShape({e.p, e.p, {}, false}, plane); if (current) colour = e.state() == PointState::Connector ? blue : yellow; }
        else {
            Profile p = s.sketch.segments(e.id);
            if (p.empty()) {
                // One end may be fixed; the other end has no limit.
                p.push_back({e.p - e.dir() * reach, e.p + e.dir() * reach, {}, false});
            }
            if (p.size() == 1) shape = cad::toShape(p[0], plane);
            else {
                TopoDS_Compound c;
                BRep_Builder b;
                b.MakeCompound(c);
                for (const Segment& q : p) if (q.center || distance(q.a, q.b) > 1e-7) b.Add(c, cad::toShape(q, plane));
                shape = c;
            }
            if (current) colour = e.air ? red : trimmed ? blue : yellow;
        }
        Handle(AIS_Shape) a = new AIS_Shape(shape);
        a->SetColor(colour);
        a->SetWidth(current && e.feature() && trimmed ? 2.5 : 1.5);
        if (e.kind == Kind::Point) a->Attributes()->SetPointAspect(e.state() == PointState::Plain ? Handle(Prs3d_PointAspect)(new Prs3d_PointAspect(Aspect_TOM_BALL, colour, 2.0)) : square(colour, current ? 8 : 6));
        if (e.rapid) for (const auto& w : {a->Attributes()->WireAspect(), a->Attributes()->UnFreeBoundaryAspect(), a->Attributes()->FreeBoundaryAspect(), a->Attributes()->SeenLineAspect()}) w->SetTypeOfLine(Aspect_TOL_DASH);
        if (e.kind == Kind::Line && !trimmed) a->SetInfiniteState(true); // not part of "show all"
        a->SetZLayer(Graphic3d_ZLayerId_Top);
        geoIndex_[a.get()] = e.id;
        geoShape_[e.id] = shape;
        if (!current) elsewhere_.insert(e.id);
        // Mode 0, not -1: Open CASCADE never makes an object selectable that was displayed with -1.
        context_->Display(a, AIS_WireFrame, 0, false);
        activate(a); // in the other workgroups too, so that a click can tell where it is
        geometry_.push_back(a);
        if (labels_ && current) {
            const Profile p = s.sketch.segments(e.id);
            const Point at = p.empty() ? e.p : p.size() == 1 && !p[0].center ? (p[0].a + p[0].b) * 0.5 : p[0].a;
            geometry_.push_back(label(QString::fromStdString(e.label()), plane.at(at), rgb(255, 255, 255), 13));
        }
        if (e.plane == s.activePlane && (e.kind == Kind::Point || e.kind == Kind::Circle)) snaps_.push_back(e.p);
    }
    picked_.clear();
    std::vector<int> still;
    for (const int id : keepGeometry) if (const Element* e = s.sketch.find(id); e && e->group == s.activeGroup) still.push_back(id);
    if (!still.empty()) select(still, true);
    showChosen();
    activePlane_ = s.activePlane;
    drawDimensions(s);
    if (first_ && !(bodies_.empty() && geometry_.empty())) { first_ = false; fitAll(); }
    redraw();
    emit selectionChanged();
}
void Viewer::drawDimensions(const State& s) {
    dims_.clear();
    for (const Dimension& d : s.dimensions) {
        const Workgroup* g = s.group(d.group);
        const auto m = measure(s, d);
        if (g && s.shown(*g) && m) dims_.push_back({d, *m, s.planes[static_cast<std::size_t>(d.plane)], {}});
    }
    std::erase_if(dimPicked_, [this](int id) { return std::ranges::none_of(dims_, [id](const ShownDim& d) { return d.d.id == id; }); });
    colourDimensions();
}
void Viewer::colourDimensions() {
    clear(dimensions_);
    for (ShownDim& d : dims_) {
        d.objects.clear();
        const bool chosen = std::ranges::find(dimPicked_, d.d.id) != dimPicked_.end();
        showDimension(d.d, d.m, d.plane, onWhite_ ? rgb(0, 0, 0) : chosen ? rgb(255, 90, 215) : rgb(225, 232, 240), d.objects);
        dimensions_.insert(dimensions_.end(), d.objects.begin(), d.objects.end());
    }
}
void Viewer::showDimension(const Dimension& d, const Measure& m, const cad::Plane& p, const Quantity_Color& c, std::vector<Object>& to) {
    Handle(Primitives) o = new Primitives;
    Primitives::Lines l{{}, c, Aspect_TOL_SOLID, 1.0};
    for (const Segment& q : m.lines) { l.points.push_back(p.at(q.a)); l.points.push_back(p.at(q.b)); }
    o->lines = {std::move(l)};
    o->SetZLayer(Graphic3d_ZLayerId_Top);
    context_->Display(o, 0, -1, false);
    to.push_back(o);
    const Object t = label(m.text, p.at(d.at), c, 18);
    // On a patch of background, so that the line does not run through the number.
    Handle(AIS_TextLabel)::DownCast(t)->SetDisplayType(Aspect_TODT_SUBTITLE);
    Handle(AIS_TextLabel)::DownCast(t)->SetColorSubTitle(onWhite_ ? rgb(255, 255, 255) : rgb(theme().sky.red(), theme().sky.green(), theme().sky.blue()));
    Handle(AIS_TextLabel)::DownCast(t)->SetHJustification(Graphic3d_HTA_CENTER);
    Handle(AIS_TextLabel)::DownCast(t)->SetVJustification(Graphic3d_VTA_CENTER);
    context_->Redisplay(t, false);
    to.push_back(t);
}
void Viewer::previewDimension(const std::optional<Dimension>& d) {
    clear(preview_);
    if (d && measureOf) if (const auto m = measureOf(*d)) showDimension(*d, *m, plane_, rgb(120, 255, 140), preview_);
    redraw();
}
// The text is the handle, with some room around it; the lines can be used as well when nothing else is there.
int Viewer::dimensionAt(QPoint px, bool lines) const {
    for (auto it = dims_.rbegin(); it != dims_.rend(); ++it) {
        const QPoint at = pixel(it->plane.at(it->d.at));
        const int half = static_cast<int>(it->m.text.size()) * dots(6) + dots(10);
        if (QRect(at.x() - half, at.y() - dots(18), 2 * half, dots(36)).contains(px)) return it->d.id;
    }
    if (lines) for (const ShownDim& d : dims_) for (const Segment& s : d.m.lines) {
        const QPointF a = pixel(d.plane.at(s.a)), b = pixel(d.plane.at(s.b)), u = b - a, q = QPointF(px) - a;
        const double n = QPointF::dotProduct(u, u), t = n > 0 ? std::clamp(QPointF::dotProduct(q, u) / n, 0.0, 1.0) : 0.0;
        const QPointF off = q - u * t;
        if (std::hypot(off.x(), off.y()) < dots(6)) return d.d.id;
    }
    return 0;
}
// The coordinates stand beside the mouse, where one is looking.
void Viewer::showCoordinates(std::optional<Point> p) {
    if (!p && coordinate_.empty()) return;
    clear(coordinate_);
    if (p && coordinates) {
        labelAt(plane_.at(*p), coordinates(*p));
    }
    redraw();
}
void Viewer::setPreview(const std::vector<Segment>& lines) {
    if (preview_.empty() && lines.empty()) return;
    clear(preview_);
    Handle(Primitives) o = new Primitives;
    Primitives::Lines l{{}, rgb(255, 255, 255), Aspect_TOL_DASH, 1.5};
    for (const Segment& s : lines) {
        Polyline p{s.a};
        appendPoints(s, 0.02, p);
        for (std::size_t i = 1; i < p.size(); ++i) { l.points.push_back(plane_.at(p[i - 1])); l.points.push_back(plane_.at(p[i])); }
    }
    o->lines = {std::move(l)};
    o->SetZLayer(Graphic3d_ZLayerId_Topmost);
    o->SetInfiniteState(true);
    context_->Display(o, 0, -1, false);
    preview_.push_back(o);
    redraw();
}
void Viewer::setCandidates(const std::vector<Element>& answers, const std::vector<bool>& chosen) {
    clear(candidates_);
    answers_ = answers;
    for (std::size_t i = 0; i < answers.size(); ++i) {
        const Element& e = answers[i];
        const Quantity_Color c = i < chosen.size() && chosen[i] ? rgb(255, 90, 215) : rgb(140, 255, 160);
        Handle(Primitives) o = new Primitives;
        Primitives::Lines l{{}, c, i < chosen.size() && chosen[i] ? Aspect_TOL_SOLID : Aspect_TOL_DASH, 2.0};
        Point at = e.p;
        if (e.kind == Kind::Circle) {
            const Polyline ring = circle(e.radius, 0.02);
            for (std::size_t k = 0; k < ring.size(); ++k) { l.points.push_back(plane_.at(e.p + ring[k])); l.points.push_back(plane_.at(e.p + ring[(k + 1) % ring.size()])); }
            at = e.p + Point{e.radius * 0.707, e.radius * 0.707};
        } else if (e.kind == Kind::Line) {
            const double reach = std::max(200.0, length(e.p) * 4);
            l.points = {plane_.at(e.p - e.dir() * reach), plane_.at(e.p + e.dir() * reach)};
        } else {
            const double d = pixels(7);
            l.points = {plane_.at(e.p + Point{-d, -d}), plane_.at(e.p + Point{d, d}), plane_.at(e.p + Point{-d, d}), plane_.at(e.p + Point{d, -d})};
        }
        o->lines = {std::move(l)};
        o->SetZLayer(Graphic3d_ZLayerId_Topmost);
        o->SetInfiniteState(true);
        context_->Display(o, 0, -1, false);
        candidates_.push_back(o);
        candidates_.push_back(label(QString::number(i + 1), plane_.at(at), c, 16));
    }
    redraw();
}
std::optional<Point> Viewer::onMarkers(QPoint px) const {
    if (markerPlane_) return inPlane(px, false, *markerPlane_);
    const auto q = inPlane(px, false, cad::Plane{});
    return q && markerSub_ ? std::optional(Point{-(q->z + markerLength_), q->x}) : q;
}
gp_Pnt Viewer::markerAt(Point p) const {
    if (markerPlane_) return markerPlane_->at(p);
    return {p.x, 0, markerSub_ ? -(p.z + markerLength_) : p.z};
}
void Viewer::setMarkers(const Profile& shape, const Markers& m, bool sub, double length, const OffsetChoice& offset, const std::optional<cad::Plane>& plane) {
    markerPlane_ = plane;
    markerShape_ = shape;
    marker_ = m;
    markerSub_ = sub;
    markerLength_ = length;
    offset_ = offset;
    drawMarkers();
}
double Viewer::pixels(int n) const { return view_->Convert(dots(n)); }
void Viewer::drawHandles() {
    if (!ways_[0].empty() || !ways_[1].empty()) drawWays();
    if (markerShape_.empty()) redraw(); else drawMarkers();
}
void Viewer::drawMarkers() {
    clear(markers_);
    circles_.clear();
    handles_.clear();
    if (!markerShape_.empty()) {
        const Quantity_Color blue = rgb(40, 130, 255), white = rgb(255, 255, 255), black = rgb(12, 14, 18), yellow = rgb(255, 205, 40);
        Handle(Primitives) o = new Primitives;
        Primitives::Lines cutLine{{}, blue, Aspect_TOL_SOLID, 6.0}, edge{{}, white, Aspect_TOL_SOLID, 9.0}, rest{{}, rgb(190, 205, 220), Aspect_TOL_SOLID, 1.5};
        const auto draw = [this](Primitives::Lines& to, const Polyline& p) { for (std::size_t i = 1; i < p.size(); ++i) { to.points.push_back(markerAt(p[i - 1])); to.points.push_back(markerAt(p[i])); } };
        const auto fill = [&](const Polyline& p, const Quantity_Color& c) { // a shape without inward corners
            Primitives::Area a{{}, c};
            for (std::size_t i = 2; i < p.size(); ++i) for (const Point q : {p[0], p[i - 1], p[i]}) a.triangles.push_back(markerAt(q));
            o->areas.push_back(std::move(a));
        };
        const auto disc = [&](Point at, int r, const Quantity_Color& c) { Polyline ring = circle(pixels(r), pixels(1) * 0.1); for (Point& p : ring) p = p + at; fill(ring, c); };
        const auto box = [&](Point at, int r, const Quantity_Color& c) { const double d = pixels(r); fill({at + Point{-d, -d}, at + Point{d, -d}, at + Point{d, d}, at + Point{-d, d}}, c); };
        const auto stem = [&](Point from, Point to, int half, const Quantity_Color& c) { const double l = distance(from, to); if (l < 1e-9) return; const Point d = (to - from) * (1 / l), n = Point{-d.x, d.z} * pixels(half); fill({from + n, to + n, to - n, from - n}, c); };
        const auto arrow = [&](Point from, Point d, const Quantity_Color& c, const Quantity_Color& rim) {
            const Point n{-d.x, d.z};
            for (const auto& [more, colour] : {std::pair{3, rim}, {0, c}}) {
                const double w = pixels(5 + more), wide = pixels(14) + pixels(more) * 1.7, neck = pixels(26 - more), tip = pixels(50) + pixels(more) * 1.6, back = -pixels(more);
                fill({from + d * back + n * w, from + d * (neck + pixels(1)) + n * w, from + d * (neck + pixels(1)) - n * w, from + d * back - n * w}, colour);
                fill({from + d * neck + n * wide, from + d * tip, from + d * neck - n * wide}, colour);
            }
        };
        draw(rest, toPolyline(markerShape_, 0.02));
        const Polyline cut = toPolyline(markedLine(markerShape_, marker_), 0.02);
        draw(edge, cut);
        draw(cutLine, cut);
        markerEnds_ = cut.empty() ? std::array{marker_.a, marker_.b} : std::array{cut.front(), cut.back()};
        Handle(Primitives) below = new Primitives;
        below->lines = {std::move(rest), std::move(edge), std::move(cutLine)};
        below->SetZLayer(lineLayer_);
        context_->Display(below, 0, -1, false);
        markers_.push_back(below);
        const auto way = [](Point a, Point b) { return (b - a) * (1 / std::max(1e-9, distance(a, b))); };
        // The tool is to the right of a cut that is turned outside, and to the left in a hole and on the front. A closed shape
        // to mill runs the way it was drawn.
        double turns = 0; // twice its area, positive when the work is to the left
        if (isClosed(markerShape_, 1e-3)) { const Polyline all = toPolyline(markerShape_, 0.02); for (std::size_t i = 1; i < all.size(); ++i) turns += all[i - 1].z * all[i].x - all[i - 1].x * all[i].z; }
        const double away = (offset_.turning ? *offset_.turning != Approach::Outside : turns < 0) ? -1.0 : 1.0;
        const Offset beside = offset_.turning == Approach::Inside ? Offset::Inner : Offset::Outer; // the circle on that side
        // On a short piece everything would lie on top of each other, so each finds a free place. The start stands where it is.
        struct Taken { Point a, b; double reach; };
        std::vector<Taken> taken;
        const auto free = [&](Point q, int r) {
            return std::ranges::none_of(taken, [&](const Taken& t) {
                const Point d = t.b - t.a;
                const double l = d.z * d.z + d.x * d.x, k = l < 1e-12 ? 0.0 : std::clamp(((q.z - t.a.z) * d.z + (q.x - t.a.x) * d.x) / l, 0.0, 1.0);
                return distance(q, lerp(t.a, t.b, k)) < t.reach + pixels(r);
            });
        };
        struct Stand { Point p, d, ring, square; };
        std::array<Stand, 2> stands;
        for (const std::size_t i : {0U, 1U}) {
            const Point p = markerEnds_[i], d = cut.size() < 2 ? Point{-1, 0} : i ? way(cut[cut.size() - 2], cut.back()) : way(cut[0], cut[1]), out = Point{d.x, -d.z} * away;
            stands[i] = {p, d, p + out * pixels(42), p - out * pixels(42)};
        }
        const std::size_t first = offset_.reverse ? 1 : 0;
        Stand &begin = stands[first], &stop = stands[1 - first];
        const Point go = offset_.reverse ? begin.d * -1.0 : begin.d;
        taken = {{begin.p, begin.p, pixels(6)}, {stop.p, stop.p, pixels(6)}, {begin.ring, begin.ring, pixels(12)}, {begin.square, begin.square, pixels(12)}, {begin.ring + go * pixels(24), begin.ring + go * pixels(70), pixels(14)}};
        // The other arrow stands behind the circle, or in front of the blue one when it would be outside the picture there.
        int w = 0, h = 0;
        view_->Window()->Size(w, h);
        const Point turnFrom = begin.ring + go * (QRect(0, 0, w, h).contains(pixel(markerAt(begin.ring - go * pixels(70)))) ? -pixels(20) : pixels(134));
        if (offset_.turns) taken.push_back({turnFrom - go * pixels(4), turnFrom - go * pixels(50), pixels(14)});
        if (cut.size() > 1 && !offset_.can.empty()) { // beside the middle of the longest straight piece
            std::size_t k = 1;
            for (std::size_t i = 2; i < cut.size(); ++i) if (distance(cut[i - 1], cut[i]) > distance(cut[k - 1], cut[k]) + 1e-6) k = i;
            const Point d = way(cut[k - 1], cut[k]), out = Point{d.x, -d.z} * away;
            // On a short piece the arrows and the squares of the markers are in the way, so the circles stand outside them.
            const double half = distance(cut[k - 1], cut[k]) / 2, beyond = pixels(half < pixels(95) ? 84 : 36), into = pixels(half < pixels(36) ? 78 : 36);
            const auto place = [&](Offset c, double t, double more) { return lerp(cut[k - 1], cut[k], t) + out * (c == Offset::On ? 0.0 : c == beside ? beyond + more : -into - more); };
            constexpr std::array along{0.5, 0.6, 0.4, 0.7, 0.3, 0.8, 0.2};
            const auto open = [&](Point q) { return free(q, 18); };
            const auto clear = std::ranges::find_if(along, [&](double t) { return std::ranges::all_of(offset_.can, [&](Offset c) { const Point q = place(c, t, 0); return open(q) && distance(q, stop.ring) > pixels(30) && distance(q, stop.square) > pixels(30); }); });
            for (const Offset c : offset_.can) {
                Point q = place(c, clear == along.end() ? 0.5 : *clear, 0);
                if (clear == along.end()) for (int more = 0; more <= 100 && !open(q); more += 10) for (const double t : along) if (const Point there = place(c, t, pixels(more)); open(there)) { q = there; break; }
                circles_[c] = q;
                const bool now = c == offset_.now;
                disc(q, 16, now ? white : black);
                disc(q, 13, now ? blue : white);
                if (now) disc(q, 5, white);
                taken.push_back({q, q, pixels(16)});
            }
        }
        // The end goes on along the cut first, away from the start.
        const bool whole = wholeWay(markerShape_, marker_), dragged = (drag_ == Drag::Start || drag_ == Drag::End) && grip_ == MarkerGrip::Circle;
        const bool held = dragged && (endTurned() || (drag_ == Drag::End) == (first == 0)); // the circle of the end is under the mouse
        const Point on = offset_.reverse ? stop.d * -1.0 : stop.d, side{-on.x, on.z};
        for (Point* q : {&stop.ring, &stop.square}) {
            if (held && q == &stop.ring) { *q = stop.p - gripOffset_; taken.push_back({*q, *q, pixels(12)}); continue; }
            const Point from = *q;
            for (int k = 4; k <= 140 && !free(*q, 14); k += 4)
                for (const auto& [f, g] : {std::pair{1.0, 0.0}, {0.7, 0.7}, {0.7, -0.7}, {0.0, 1.0}, {0.0, -1.0}, {-1.0, 0.0}}) if (const Point there = from + (on * f + side * g) * pixels(k); free(there, 14)) { *q = there; break; }
            taken.push_back({*q, *q, pixels(12)});
        }
        for (const std::size_t i : {1 - first, first}) { // the start is on top
            const auto& [p, d, ring, square] = stands[i];
            const bool start = i == first;
            const Quantity_Color in = start ? white : black, rim = start ? black : white;
            stem(p, ring, 3, rim); stem(p, square, 3, rim);
            stem(p, ring, 1, in); stem(p, square, 1, in);
            if (start) {
                arrow(ring + go * pixels(20), go, blue, white);
                if (offset_.turns) { arrow(turnFrom, go * -1.0, black, yellow); handles_.push_back({Drag::Turn, {}, turnFrom - go * pixels(28), 26}); }
            }
            disc(p, 6, rim); disc(p, 4, in);
            disc(ring, 12, rim); disc(ring, 9, in);
            box(square, 12, rim); box(square, 9, in);
            const Drag which = (whole ? !start : i == 1) ? Drag::End : Drag::Start;
            handles_.push_back({which, MarkerGrip::Circle, ring, 18});
            handles_.push_back({which, MarkerGrip::Square, square, 18});
            handles_.push_back({which, MarkerGrip::Free, p, 16});
        }
        std::ranges::reverse(handles_);
        o->SetZLayer(flatLayer_); // also seen in the hole of a model
        context_->Display(o, 0, -1, false);
        markers_.push_back(o);
    }
    redraw();
}
void Viewer::setWays(const std::array<std::vector<Point>, 2>& ways, bool sub, double secondZ) {
    // While a point is dragged only the picture has the new place. Other points than before put an end to that.
    const bool held = drag_ == Drag::Way && heldWay_.second >= 0;
    auto known = ways_;
    if (held) known[heldWay_.first][static_cast<std::size_t>(heldWay_.second)] = heldFrom_;
    if (ways == known && sub == waySub_ && secondZ == waySecond_) return;
    heldWay_.second = -1;
    ways_ = ways;
    waySub_ = sub;
    waySecond_ = secondZ;
    drawWays();
}
void Viewer::drawWays() {
    clear(wayMarks_);
    for (const bool out : {false, true}) {
        const auto& points = ways_[out];
        if (points.empty()) continue;
        const Quantity_Color colour = out ? rgb(255, 120, 90) : rgb(255, 205, 40), black = rgb(12, 14, 18);
        Handle(Primitives) o = new Primitives;
        Primitives::Lines line{{}, colour, Aspect_TOL_DASH, 2.0};
        for (std::size_t i = 1; i < points.size(); ++i) { line.points.push_back(wayAt(points[i - 1])); line.points.push_back(wayAt(points[i])); }
        for (const Point p : points) for (const auto& [r, c] : {std::pair{12, black}, {10, colour}}) {
            const double d = pixels(r);
            Primitives::Area a{{}, c};
            for (const Point q : {Point{-d, -d}, Point{d, -d}, Point{d, d}, Point{-d, -d}, Point{d, d}, Point{-d, d}}) a.triangles.push_back(wayAt(p + q));
            o->areas.push_back(std::move(a));
        }
        o->lines = {std::move(line)};
        o->SetZLayer(flatLayer_);
        context_->Display(o, 0, -1, false);
        wayMarks_.push_back(o);
        for (std::size_t i = 0; i < points.size(); ++i) wayMarks_.push_back(label((out ? tr("Out") : tr("In")) + " " + QString::number(i + 1), wayAt(points[i] + Point{pixels(out ? 16 : -16), pixels(16)}), colour, 14));
    }
    redraw();
}
std::optional<std::pair<bool, int>> Viewer::wayPointAt(QPoint p) const {
    std::optional<std::pair<bool, int>> best;
    int nearest = dots(18) - 1; // of two at one place the one on top
    for (const bool out : {false, true}) for (std::size_t i = 0; i < ways_[out].size(); ++i)
        if (const int d = (pixel(wayAt(ways_[out][i])) - p).manhattanLength(); d <= nearest) { nearest = d; best = {out, static_cast<int>(i)}; }
    return best;
}
QPoint Viewer::wayHandle(bool out, int index) const { return onScreen(wayAt(ways_[out][static_cast<std::size_t>(index)])); }
// The end of a cut that goes all the way round is where it starts. In one that is turned around, it is the first marker that moves.
bool Viewer::endTurned() const { return drag_ == Drag::End && offset_.reverse && wholeWay(markerShape_, grabbed_); }
const Viewer::Handle_* Viewer::handleAt(QPoint p) const {
    const auto away = [&](Point q) { return (pixel(markerAt(q)) - p).manhattanLength(); };
    const Handle_* best = nullptr; // the nearest, and of two at one place the one on top
    for (const Handle_& h : handles_) if (away(h.at) < dots(h.reach) && (!best || away(h.at) < away(best->at))) best = &h;
    if (best && std::ranges::any_of(circles_, [&](const auto& c) { return away(c.second) < std::min(dots(20), away(best->at)); })) return nullptr;
    return best;
}
QPoint Viewer::markerHandle(bool end, MarkerGrip g) const {
    for (const Handle_& h : handles_) if (h.drag == (end ? Drag::End : Drag::Start) && h.grip == g) return onScreen(markerAt(h.at));
    return {};
}
std::optional<QPoint> Viewer::otherArrow() const {
    for (const Handle_& h : handles_) if (h.drag == Drag::Turn) return onScreen(markerAt(h.at));
    return {};
}
QString Viewer::markerHint(QPoint q) const {
    const QPoint p = pixel(QPointF(q));
    if (const auto way = wayPointAt(p)) return way->first ? tr("<b>Way out</b><br>Drag the point to where the tool should go. Then press Redo.") : tr("<b>Way in</b><br>Drag the point to where the tool should go. Then press Redo.");
    if (const Handle_* h = handleAt(p)) {
        if (h->drag == Drag::Turn) return tr("<b>The other way</b><br>Click to cut in this direction instead. The blue arrow shows the direction now.");
        const bool start = (h->drag == Drag::Start) != (offset_.reverse && !wholeWay(markerShape_, marker_));
        if (h->grip == MarkerGrip::Square) return start ? tr("<b>Start line</b><br>Drag the square to the line or arc where the cut should start.") : tr("<b>End line</b><br>Drag the square to the line or arc where the cut should end.");
        return start ? tr("<b>Start point</b><br>Drag the circle along the line to choose exactly where the cut starts. It can go past the end of the line. Right-click on the shape to type a number.")
                     : tr("<b>End point</b><br>Drag the circle along the line to choose exactly where the cut ends. It can go past the end of the line. Right-click on the shape to type a number.");
    }
    for (const auto& [o, at] : circles_) if ((pixel(markerAt(at)) - p).manhattanLength() < dots(20))
        return o == Offset::Outer ? tr("<b>Outside the line</b><br>The tool runs on this side of the shape.") : o == Offset::Inner ? tr("<b>Inside the line</b><br>The tool runs on this side of the shape.") : tr("<b>On the line</b><br>The centre of the tool nose follows the shape itself.");
    return {};
}

void Viewer::showPaths(const std::vector<OperationResult>& results, const State& s, const std::set<int>& only) {
    clear(paths_);
    for (std::size_t i = 0; i < results.size() && i < s.operations.size(); ++i) {
        const auto& moves = results[i].path.moves;
        if (results[i].path.empty() || (!only.empty() && !only.contains(static_cast<int>(i)))) continue;
        const bool sub = s.operations[i].side == Side::Sub;
        const auto world = [&](Point p) { return gp_Pnt(p.x, 0, sub ? s.secondZ - p.z : p.z); };
        Handle(Primitives) o = new Primitives;
        Primitives::Lines rapid{{}, rgb(255, 120, 90), Aspect_TOL_DASH, 1.0}, cut{{}, rgb(110, 240, 130), Aspect_TOL_SOLID, 2.0}, arc{{}, rgb(60, 235, 215), Aspect_TOL_SOLID, 2.0}, heavy{{}, rgb(255, 190, 60), Aspect_TOL_SOLID, 2.0};
        for (const MillStation& station : results[i].path.stations) {
            const OperationResult& r = results[i];
            const auto there = [&](Point3 q) { const MillPlaceNow at = millPlace(r.path, station.angle, q); const Point3 p = millFrame(s.operations[i].mill, at.angle).at(at.at); return sub ? gp_Pnt(p.x, -p.y, s.secondZ - p.z) : gp_Pnt(p.x, p.y, p.z); };
            Point3 from = station.moves.front().to;
            for (const MillMove& m : station.moves) {
                auto& target = m.kind == MoveKind::Rapid ? rapid : m.heavy ? heavy : m.kind == MoveKind::Arc ? arc : cut;
                for (const Point3 p : roundPoints(r.path, from, millPoints(from, m, 0.01))) { target.points.push_back(there(from)); target.points.push_back(there(p)); from = p; }
            }
        }
        Point at = moves.empty() ? Point{} : moves.front().to;
        const auto& shown = results[i].path.shown;
        for (std::size_t n = 0; n < moves.size(); ++n) {
            const Move& m = moves[n];
            Polyline line{at};
            if (n < shown.size()) line = shown[n]; else appendPoints({at, m.to, m.center, m.ccw}, 0.01, line);
            auto& target = m.kind == MoveKind::Rapid ? rapid : m.kind == MoveKind::Arc ? arc : cut;
            for (std::size_t k = 1; k < line.size(); ++k) { target.points.push_back(world(line[k - 1])); target.points.push_back(world(line[k])); }
            at = m.to;
        }
        o->lines = {std::move(rapid), std::move(cut), std::move(arc), std::move(heavy)};
        o->SetZLayer(pathLayer_);
        context_->Display(o, 0, -1, false);
        paths_.push_back(o);
    }
    redraw();
}

void Viewer::showStock(const std::array<Region, 2>& stocks, const std::array<std::vector<ThreadCut>, 2>& threads, double length, bool cut, bool translucent,
                       const std::array<std::shared_ptr<const Solid>, 2>& solids, const std::array<SolidBlocks, 2>& made) {
    simulating_ = true;
    clear(outlines_);
    dropHover();
    clear(chosenEdges_);
    for (std::size_t i = 0; i < 2; ++i) {
        // The comparison is with the turned outline, and that is about the round workpiece.
        const bool solid = solids[i] && !solids[i]->empty() && finished_[i].empty();
        ShownStock next{solid ? Region{} : stocks[i], solid ? std::vector<ThreadCut>{} : threads[i], i ? length : 0, cut, translucent, finished_[i], solid};
        const bool same = next == shownStock_[i];
        if (solid) { // only the blocks that changed are drawn again
            if (!stock_[i].IsNull()) context_->Remove(stock_[i], false);
            stock_[i].Nullify();
            compared_[i] = {};
            shownStock_[i] = std::move(next);
            showSolid(i, *solids[i], !same, made[i]);
            continue;
        }
        if (same) continue; // the one that waits stays as it is
        dropBlocks(i);
        shownStock_[i] = std::move(next);
        compared_[i] = {};
        if (!stock_[i].IsNull()) context_->Remove(stock_[i], false);
        stock_[i].Nullify();
        if (stocks[i].empty()) continue;
        Handle(Primitives) o = new Primitives;
        // Open towards the viewer in the lathe plane, so the inside can be seen.
        if (!finished_[i].empty()) {
            const auto box = bounds(stocks[i]);
            compared_[i] = compare(stocks[i], finished_[i], std::max(0.3, std::max(box->zMax - box->zMin, box->xMax) / 400));
            Region dense;
            std::map<std::pair<long long, long long>, const Comparison::At*> known;
            const auto key = [](double z, double x) { return std::pair{std::llround(z * 1e4), std::llround(x * 1e4)}; };
            for (const auto& l : compared_[i].outline) { Polyline& p = dense.emplace_back(); for (const auto& at : l) { p.push_back(at.p); known[key(at.p.z, at.p.x)] = &at; } }
            if (i) dense = seenFromOther(dense, length);
            o->mesh = cad::revolvedMesh(dense, cut ? 90 : 0, cut ? 270 : 360);
            o->colourOf = [&mesh = o->mesh, known = std::move(known), key, turn = i == 1, length](int n) {
                const gp_Pnt p = mesh->Node(n);
                const gp_Dir d = mesh->Normal(n);
                const double r = std::hypot(p.X(), p.Y());
                // The faces where the workpiece is cut open are not surfaces of it.
                const bool open = std::abs(d.Z()) < 1e-6 && std::abs(d.X() * p.X() + d.Y() * p.Y()) < 1e-6 * std::max(1.0, r);
                const double z = turn ? -(p.Z() + length) : p.Z();
                auto at = known.end();
                for (const int dz : {0, 1, -1}) for (const int dx : {0, 1, -1}) if (at == known.end()) { const auto k = key(z, r); at = known.find({k.first + dz, k.second + dx}); }
                if (open || at == known.end() || at->second->behind) return rgb(118, 124, 130);
                const double left = at->second->left;
                for (const LeftBand& b : leftBands()) if (left <= b.upTo) return rgb(b.colour.red(), b.colour.green(), b.colour.blue());
                return rgb(118, 124, 130);
            };
        } else if (i == 0) o->mesh = cad::revolvedMesh(stocks[i], cut ? 90 : 0, cut ? 270 : 360, threads[i]);
        else {
            std::vector<ThreadCut> turned;
            for (const ThreadCut& t : threads[i]) turned.push_back(t.flipped(length));
            o->mesh = cad::revolvedMesh(seenFromOther(stocks[i], length), cut ? 90 : 0, cut ? 270 : 360, turned);
        }
        o->meshColor = rgb(176, 184, 190);
        o->transparency = translucent ? 0.6f : 0.0f;
        if (!o->mesh.IsNull()) { context_->Display(o, 0, -1, false); stock_[i] = o; }
    }
    // The models would hide the stock. Open CASCADE takes what is erased out of the selection, but for the user it is still selected.
    if (std::ranges::any_of(bodies_, [this](const auto& b) { return context_->IsDisplayed(b.second.object); })) {
        std::vector<Handle(SelectMgr_EntityOwner)> chosen;
        for (context_->InitSelected(); context_->MoreSelected(); context_->NextSelected()) chosen.push_back(context_->SelectedOwner());
        for (const auto& [uid, b] : bodies_) if (context_->IsDisplayed(b.object)) context_->Erase(b.object, false);
        context_->SetAutomaticHilight(false); // it is not drawn over the stock
        for (const auto& o : chosen) if (!o->IsSelected()) context_->AddOrRemoveSelected(o, false);
        context_->SetAutomaticHilight(true);
    }
    // showTool draws the picture; twice would be half as fast.
}
void Viewer::dropBlocks(std::size_t spindle) {
    for (Block& b : blocks_[spindle]) if (!b.object.IsNull()) context_->Remove(b.object, false);
    blocks_[spindle].clear();
}
SolidBlocks Viewer::drawnBlocks(std::size_t spindle, bool section) const {
    SolidBlocks out;
    out.open = !section ? Solid::Open::No : spindle ? Solid::Open::Below : Solid::Open::Above;
    if (shownStock_[spindle].section == section) for (std::size_t k = 0; k < blocks_[spindle].size(); ++k) out.blocks.push_back({k, blocks_[spindle][k].stamp, {}});
    return out;
}
SolidBlocks Viewer::newBlocks(const Solid& solid, const SolidBlocks& drawn) {
    SolidBlocks out;
    out.open = drawn.open;
    const auto all = static_cast<std::size_t>(solid.blocks());
    for (std::size_t k = 0; k < all; ++k) {
        const std::uint64_t stamp = solid.stamp(static_cast<int>(k));
        if (drawn.blocks.size() != all || drawn.blocks[k].stamp != stamp) out.blocks.push_back({k, stamp, {}});
    }
    QtConcurrent::blockingMap(out.blocks, [&](SolidBlocks::Block& b) { if (const Solid::Mesh mesh = solid.mesh(static_cast<int>(b.number), out.open); mesh.faces()) b.triangles = arrayOf(mesh); });
    return out;
}
std::size_t Viewer::solidFaces() const {
    std::size_t n = 0;
    for (const auto& spindle : blocks_) for (const Block& b : spindle) n += b.faces;
    return n;
}
// The solid is drawn as its own spindle sees it, and the second one is turned around by the graphics card.
void Viewer::showSolid(std::size_t spindle, const Solid& solid, bool renew, const SolidBlocks& made) {
    auto& have = blocks_[spindle];
    const ShownStock& look = shownStock_[spindle];
    if (renew || have.size() != static_cast<std::size_t>(solid.blocks())) dropBlocks(spindle);
    have.resize(static_cast<std::size_t>(solid.blocks()));
    gp_Trsf place;
    if (spindle) { place.SetRotation(gp_Ax1(gp_Pnt(), gp_Dir(1, 0, 0)), std::numbers::pi); place.SetTranslationPart(gp_Vec(0, 0, -look.length)); }
    const auto draw = [&](const SolidBlocks& from) {
        for (const SolidBlocks::Block& m : from.blocks) {
            if (m.number >= have.size() || m.stamp != solid.stamp(static_cast<int>(m.number))) continue; // of another solid
            Block& b = have[m.number];
            if (b.stamp == m.stamp) continue;
            b.stamp = m.stamp;
            if (!b.object.IsNull()) context_->Remove(b.object, false);
            b.object.Nullify();
            b.faces = m.triangles.IsNull() ? 0 : static_cast<std::size_t>(m.triangles->EdgeNumber() / 6);
            if (m.triangles.IsNull()) continue;
            Handle(Primitives) o = new Primitives;
            o->ready = m.triangles;
            o->meshColor = rgb(176, 184, 190);
            o->transparency = look.translucent ? 0.6f : 0.0f;
            if (spindle) o->SetLocalTransformation(place);
            context_->Display(o, 0, -1, false);
            b.object = o;
        }
    };
    if (made.open == drawnBlocks(spindle, look.section).open) draw(made);
    draw(newBlocks(solid, drawnBlocks(spindle, look.section)));
}
void Viewer::setFinished(const std::array<Region, 2>& parts) {
    finished_ = parts;
    if (parts[0].empty() && parts[1].empty()) clear(coordinate_);
}
// The number at the edge of the workpiece under the mouse, in the plane it is cut open along.
std::optional<std::pair<gp_Pnt, double>> Viewer::leftAt(QPoint p) const {
    std::optional<std::pair<gp_Pnt, double>> out;
    int closest = dots(12);
    for (std::size_t i = 0; i < 2; ++i) for (const auto& l : compared_[i].outline) for (const auto& at : l) if (!at.behind && at.p.x > 1e-6)
        for (const double side : {1.0, -1.0}) {
            const gp_Pnt q(side * at.p.x, 0, i ? -(at.p.z + shownStock_[i].length) : at.p.z);
            if (const int d = (pixel(q) - p).manhattanLength(); d < closest) { closest = d; out = {q, at.left}; }
        }
    return out;
}
// Puts a place that the comparison tells about in the middle of the picture, with its number beside it until the mouse moves there.
void Viewer::showLeft(std::size_t spindle, Point p, const QString& text) {
    const gp_Pnt at(p.x, 0, spindle ? -(p.z + shownStock_[spindle].length) : p.z);
    const QPoint q = pixel(at), middle = pixel(QPointF(width() / 2.0, height() * 0.4)); // the simulation window is often in the lower part
    view_->Pan(middle.x() - q.x(), q.y() - middle.y());
    clear(coordinate_);
    Handle(AIS_Shape) dot = new AIS_Shape(BRepBuilderAPI_MakeVertex(at));
    dot->Attributes()->SetPointAspect(new Prs3d_PointAspect(Aspect_TOM_BALL, rgb(255, 240, 150), 3.5));
    dot->SetZLayer(Graphic3d_ZLayerId_Topmost);
    context_->Display(dot, 0, -1, false);
    coordinate_.push_back(dot);
    labelAt(at, text);
    redraw();
}
void Viewer::labelAt(const gp_Pnt& at, const QString& text) {
    const auto cam = view_->Camera();
    const gp_Dir up = cam->Up(), right = cam->Direction().Crossed(up);
    const double k = pixels(14);
    coordinate_.push_back(label(text, at.Translated(gp_Vec(right) * k + gp_Vec(up) * k), rgb(255, 240, 150), 18));
}
void Viewer::showStockOutlines(const std::array<Region, 2>& stocks, double length, const std::array<std::optional<Box3>, 2>& boxes) {
    clear(outlines_);
    if (simulating_) return;
    Handle(Primitives) o = new Primitives;
    Primitives::Lines l{{}, rgb(170, 185, 200), Aspect_TOL_DASH, 1.0};
    for (std::size_t i = 0; i < 2; ++i) if (boxes[i]) { // its twelve edges
        const Box3& b = *boxes[i];
        const auto at = [&](int k) { const gp_Pnt p(k & 1 ? b.x1 : b.x0, k & 2 ? b.y1 : b.y0, k & 4 ? b.z1 : b.z0); return i ? gp_Pnt(p.X(), -p.Y(), -(p.Z() + length)) : p; };
        for (int k = 0; k < 8; ++k) for (const int axis : {1, 2, 4}) if (!(k & axis)) { l.points.push_back(at(k)); l.points.push_back(at(k | axis)); }
    }
    for (std::size_t i = 0; i < 2; ++i) if (!boxes[i]) for (const Polyline& p : i ? seenFromOther(stocks[i], length) : stocks[i]) for (std::size_t k = 0; k < p.size(); ++k) {
        const Point a = p[k], b = p[(k + 1) % p.size()];
        for (const double side : {1.0, -1.0}) { l.points.emplace_back(side * a.x, 0, a.z); l.points.emplace_back(side * b.x, 0, b.z); }
    }
    if (!l.points.empty()) {
        o->lines = {std::move(l)};
        context_->Display(o, 0, -1, false);
        outlines_.push_back(o);
    }
    redraw();
}
// Nothing is drawn or can be clicked behind the plane between the spindles.
void Viewer::clip() {
    if (half_.IsNull()) { half_ = new Graphic3d_ClipPlane; half_->SetCapping(false); view_->AddClipPlane(half_); }
    half_->SetEquation(atSecond_ ? gp_Pln(gp_Pnt(0, 0, secondZ_ / 2), gp_Dir(0, 0, 1)) : gp_Pln(gp_Pnt(0, 0, secondZ_ / 2), gp_Dir(0, 0, -1)));
    half_->SetOn(one_ && !meeting_);
}
void Viewer::showOneSpindle(bool on) { one_ = on; clip(); fitAll(); }
void Viewer::setMeeting(bool on) { if (on != meeting_) { meeting_ = on; clip(); } }
void Viewer::lookAtSpindle(bool second) {
    if (second == atSecond_) return;
    atSecond_ = second;
    clip();
    gp_Trsf t;
    t.SetTranslation(gp_Vec(0, 0, second ? secondZ_ : -secondZ_));
    view_->Camera()->Transform(t);
    view_->ZFitAll();
    redraw();
}
void Viewer::hideStock() {
    simulating_ = false;
    setMeeting(false);
    for (Object& o : stock_) { if (!o.IsNull()) context_->Remove(o, false); o.Nullify(); }
    for (const std::size_t k : {0u, 1u}) dropBlocks(k);
    shownStock_ = {};
    setFinished({});
    compared_ = {};
    if (!tool_.IsNull()) context_->Remove(tool_, false);
    if (!holder_.IsNull()) context_->Remove(holder_, false);
    clear(chucks_);
    shownChucks_ = {};
    tool_.Nullify();
    holder_.Nullify();
    for (const auto& [uid, b] : bodies_) if (!context_->IsDisplayed(b.object)) { context_->Display(b.object, AIS_Shaded, 0, false); activate(b.object); }
    context_->HilightSelected(false); // what has been selected all the time is seen again
    showChosen();
    lookAtSpindle(workAtSecond_);
    redraw();
}
void Viewer::showChucks(const std::array<Held, 2>& held, double length, bool section, int hit, bool translucent) {
    const ShownChucks next{held, length, section, hit, translucent};
    if (next == shownChucks_) return; // the same through a whole operation
    shownChucks_ = next;
    clear(chucks_);
    const auto add = [&](const Handle(Poly_Triangulation)& m, const Quantity_Color& c) {
        if (m.IsNull()) return;
        Handle(Primitives) o = new Primitives;
        o->mesh = m;
        o->meshColor = c;
        o->transparency = translucent ? 0.72f : 0.0f;
        context_->Display(o, 0, -1, false);
        chucks_.push_back(o);
    };
    for (int i = 0; i < 2; ++i) {
        const Held& h = held[static_cast<std::size_t>(i)];
        if (!h.on && h.diameter <= 0) continue;
        const auto world = [&](Region r) { return i == 0 ? r : Workpiece{{}, {}, std::move(r)}.flipped(length).stock; };
        const Quantity_Color body = hit == i ? rgb(200, 70, 60) : rgb(112, 122, 132), jaw = hit == i ? rgb(220, 60, 50) : rgb(196, 160, 90);
        add(cad::revolvedMesh(world(h.body()), section ? 90 : 0, section ? 270 : 360), body);
        for (HeldJaw j : h.jaws) {
            if (i) { j.angle = -j.angle; std::swap(j.left, j.right); } // the second spindle is turned about X, so its angles go the other way here
            if (section && std::cos(radians(j.angle)) > 0.2) continue; // the half that is open
            const Region pieces = world(h.jaw(j, false));
            if (h.segments) {
                const double off = std::asin(std::min(1.0, h.gap / 2 / std::max(1.0, j.grip))) * 180 / std::numbers::pi;
                if (j.left + j.right > 2 * off + 0.1) add(cad::revolvedMesh(pieces, j.angle - j.left + off, j.left + j.right - 2 * off), jaw);
                continue;
            }
            // The jaw as it is seen along the spindle, given a depth: round the work, and with its own outer end.
            const double a = radians(j.angle);
            std::vector<std::pair<gp_Pnt, gp_Dir>> nodes;
            std::vector<std::array<int, 3>> tris;
            const auto at = [&](Point p, double z) { return gp_Pnt(p.x * std::cos(a) - p.z * std::sin(a), p.x * std::sin(a) + p.z * std::cos(a), z); };
            for (std::size_t part = 0; part < pieces.size(); ++part) {
                const Box b = *bounds({pieces[part]});
                HeldJaw layer = j;
                if (h.drawn) layer.outer = b.xMax; // a chamfer at the outer edge
                const Polyline p = h.across(layer, b.xMin);
                const int n = static_cast<int>(p.size()), side = n / 2;
                for (const double z : {b.zMin, b.zMax}) {
                    const int base = static_cast<int>(nodes.size()) + 1;
                    for (const Point q : p) nodes.emplace_back(at(q, z), gp_Dir(0, 0, z == b.zMax ? 1 : -1));
                    for (int k = 0; k + 1 < side; ++k) { tris.push_back({base + k, base + k + 1, base + n - 2 - k}); tris.push_back({base + k, base + n - 2 - k, base + n - 1 - k}); }
                }
                for (int k = 0; k < n; ++k) {
                    const Point u = p[static_cast<std::size_t>(k)], v = p[static_cast<std::size_t>((k + 1) % n)];
                    const double l = distance(u, v);
                    if (l < 1e-7) continue;
                    const Point out{(v.x - u.x) / l, -(v.z - u.z) / l};
                    const gp_Dir d(out.x * std::cos(a) - out.z * std::sin(a), out.x * std::sin(a) + out.z * std::cos(a), 0);
                    const int base = static_cast<int>(nodes.size()) + 1;
                    for (const auto& [q, z] : {std::pair{u, b.zMin}, {v, b.zMin}, {v, b.zMax}, {u, b.zMax}}) nodes.emplace_back(at(q, z), d);
                    tris.push_back({base, base + 1, base + 2});
                    tris.push_back({base, base + 2, base + 3});
                }
            }
            if (tris.empty()) continue;
            Handle(Poly_Triangulation) m = new Poly_Triangulation(static_cast<int>(nodes.size()), static_cast<int>(tris.size()), false, true);
            for (std::size_t k = 0; k < nodes.size(); ++k) { m->SetNode(static_cast<int>(k) + 1, nodes[k].first); m->SetNormal(static_cast<int>(k) + 1, nodes[k].second); }
            for (std::size_t k = 0; k < tris.size(); ++k) m->SetTriangle(static_cast<int>(k) + 1, Poly_Triangle(tris[k][0], tris[k][1], tris[k][2]));
            add(m, jaw);
        }
    }
    redraw();
}
void Viewer::showTool(const Tool* tool, Point tip, bool sub, double length, bool holderHit) {
    for (auto* o : {&tool_, &holder_}) {
        if (!o->IsNull()) context_->Remove(*o, false);
        o->Nullify();
    }
    if (!tool) { redraw(); return; }
    // Plates, each drawn as a fan on both sides. The top of the insert is in the lathe plane.
    const auto plates = [&](const Region& shapes, double top, double thick, const Quantity_Color& colour) {
        struct Corner { gp_Pnt p; gp_Dir n; };
        std::vector<Corner> nodes;
        std::vector<std::array<int, 3>> tris;
        for (Polyline shape : shapes) {
            for (Point& p : shape) {
                p = p + tip - tool->tipOffset();
                if (sub) p.z = -(p.z + length);
            }
            const int n = static_cast<int>(shape.size()), base = static_cast<int>(nodes.size());
            if (n < 3) continue;
            for (int side = 0; side < 2; ++side) for (const Point p : shape) nodes.push_back({gp_Pnt(p.x, side ? top - thick : top, p.z), gp_Dir(0, side ? -1 : 1, 0)});
            for (int i = 1; i < n - 1; ++i) { tris.push_back({base + 1, base + i + 1, base + i + 2}); tris.push_back({base + n + 1, base + n + i + 1, base + n + i + 2}); }
            for (int i = 0; i < n; ++i) { const int j = (i + 1) % n; tris.push_back({base + i + 1, base + j + 1, base + n + i + 1}); tris.push_back({base + j + 1, base + n + j + 1, base + n + i + 1}); }
        }
        Handle(Primitives) o;
        if (tris.empty()) return o;
        Handle(Poly_Triangulation) m = new Poly_Triangulation(static_cast<int>(nodes.size()), static_cast<int>(tris.size()), false, true);
        for (std::size_t i = 0; i < nodes.size(); ++i) { m->SetNode(static_cast<int>(i) + 1, nodes[i].p); m->SetNormal(static_cast<int>(i) + 1, nodes[i].n); }
        for (std::size_t i = 0; i < tris.size(); ++i) m->SetTriangle(static_cast<int>(i) + 1, Poly_Triangle(tris[i][0], tris[i][1], tris[i][2]));
        o = new Primitives;
        o->mesh = m;
        o->meshColor = colour;
        o->SetZLayer(Graphic3d_ZLayerId_Top);
        context_->Display(o, 0, -1, false);
        return o;
    };
    // The holder is thicker and a little lower than the insert, so that both can be seen.
    holder_ = plates(tool->holderShape(), -0.5, 6.0, holderHit ? rgb(220, 60, 50) : rgb(120, 132, 146));
    tool_ = plates(tool->outline(), 0.0, tool->kind == ToolKind::Drill ? 0.1 : 5.0, rgb(235, 185, 40));
    redraw();
}

void Viewer::showMillingTool(const Tool& tool, const Frame& frame, Point3 tip, bool sub, double length, bool hit) {
    for (auto* o : {&tool_, &holder_}) {
        if (!o->IsNull()) context_->Remove(*o, false);
        o->Nullify();
    }
    const auto solid = [&](const Polyline& half, const Quantity_Color& colour, double transparency) {
        Region r;
        Polyline p;
        for (const Point q : half) p.push_back(q);
        if (p.front().x > 1e-9) p.insert(p.begin(), {p.front().z, 0});
        if (p.back().x > 1e-9) p.push_back({p.back().z, 0});
        r.push_back(std::move(p));
        Handle(Primitives) o;
        const auto mesh = cad::revolvedMesh(normalized(r), 0, 360);
        if (mesh.IsNull()) return o;
        const auto place = [&](Point3 q) { return sub ? gp_XYZ(q.x, -q.y, -(q.z + length)) : gp_XYZ(q.x, q.y, q.z); };
        const auto turn = [&](Point3 q) { return sub ? gp_XYZ(q.x, -q.y, -q.z) : gp_XYZ(q.x, q.y, q.z); };
        for (int i = 1; i <= mesh->NbNodes(); ++i) {
            const gp_Pnt a = mesh->Node(i);
            const gp_Dir n = mesh->Normal(i);
            mesh->SetNode(i, gp_Pnt(place(frame.at(tip + Point3{a.X(), a.Y(), a.Z()}))));
            mesh->SetNormal(i, gp_Dir(turn(frame.x * n.X() + frame.y * n.Y() + frame.z * n.Z())));
        }
        o = new Primitives;
        o->mesh = mesh;
        o->meshColor = colour;
        o->transparency = static_cast<float>(transparency);
        context_->Display(o, 0, -1, false);
        return o;
    };
    // The shank and the holder in one outline: the widest at each height, from the cutter and back.
    Polyline behind;
    for (const Polyline& p : holderProfiles(tool)) behind.insert(behind.end(), p.begin(), p.end());
    if (behind.size() > 1) holder_ = solid(behind, hit ? rgb(220, 60, 50) : rgb(120, 132, 146), 0.35);
    tool_ = solid(cutterProfile(tool), rgb(235, 185, 40), 0);
    redraw();
}

void Viewer::setView(const gp_Dir& eye, const gp_Dir& up) {
    view_->SetProj(eye.X(), eye.Y(), eye.Z());
    view_->SetUp(up.X(), up.Y(), up.Z());
    fitAll();
}
void Viewer::lookAt(const cad::Plane& p) { setView(p.normal(), p.v); }
void Viewer::fitAll() {
    Bnd_Box all;
    const auto add = [&](const Object& o) {
        if (o.IsNull() || o->IsInfinite() || !context_->IsDisplayed(o)) return;
        Bnd_Box b;
        o->BoundingBox(b);
        if (b.IsVoid() || b.IsOpen()) return;
        if (((b.CornerMin().Z() + b.CornerMax().Z()) / 2 > secondZ_ / 2) == atSecond_) all.Add(b);
    };
    for (const auto& [uid, b] : bodies_) add(b.object);
    for (const auto* list : {&geometry_, &paths_, &dimensions_}) for (const Object& o : *list) add(o);
    for (const Object& o : stock_) add(o);
    for (const auto& list : blocks_) for (const Block& b : list) add(b.object);
    if (!outlines_.empty()) if (const auto o = Handle(Primitives)::DownCast(outlines_[0]); !o.IsNull())
        for (const gp_Pnt& p : o->lines[0].points) if ((p.Z() > secondZ_ / 2) == atSecond_) all.Add(p);
    if (simulating_) for (const Object& o : chucks_) add(o);
    if (all.IsVoid()) view_->FitAll(0.08, false); else { all.Enlarge(1.0); view_->FitAll(all, 0.08, false); }
    view_->ZFitAll();
    drawHandles();
}
void Viewer::fitBoth() {
    if (one_ && !meeting_) { fitAll(); return; }
    view_->FitAll(0.08, false);
    view_->ZFitAll();
    drawHandles();
}
void Viewer::zoom(double f) { view_->SetZoom(f); drawHandles(); }
void Viewer::setDrawing(bool on) {
    drawing_ = on;
    if (!on) showCoordinates({});
    setCursor(on ? Qt::CrossCursor : Qt::ArrowCursor);
}

std::optional<Point> Viewer::inPlane(QPoint px, bool snap, const cad::Plane& plane) const {
    double x = 0, y = 0, z = 0, dx = 0, dy = 0, dz = 0;
    view_->ConvertWithProj(px.x(), px.y(), x, y, z, dx, dy, dz);
    const gp_XYZ d(dx, dy, dz), n = plane.normal().XYZ();
    const double slope = d.Dot(n);
    if (std::abs(slope) < 0.02) return {};
    const gp_XYZ at = gp_XYZ(x, y, z) + d * ((plane.origin.XYZ() - gp_XYZ(x, y, z)).Dot(n) / slope);
    Point p = plane.local(gp_Pnt(at));
    if (!snap) return p;
    const double reach = pixels(10);
    const Point* best = nullptr;
    double closest = reach;
    for (const Point& q : snaps_) if (const double e = distance(p, q); e < closest) { closest = e; best = &q; }
    if (best) return *best;
    if (grid_ > 0) p = {std::round(p.z / grid_) * grid_, std::round(p.x / grid_) * grid_};
    return p;
}

Viewer::Selection Viewer::selection() const {
    Selection out;
    out.geometry = picked_;
    out.dimensions = dimPicked_;
    for (context_->InitSelected(); context_->MoreSelected(); context_->NextSelected()) {
        const auto o = context_->SelectedInteractive();
        if (o.IsNull()) continue;
        if (const auto b = bodyIndex_.find(o.get()); b != bodyIndex_.end()) {
            if (std::ranges::find(out.bodies, b->second) == out.bodies.end()) out.bodies.push_back(b->second);
            if (context_->HasSelectedShape()) { out.shapes.push_back(context_->SelectedShape()); out.owner.push_back(b->second); }
        }
    }
    return out;
}
void Viewer::dropDimensions() { if (!dimPicked_.empty()) { dimPicked_.clear(); colourDimensions(); } }
void Viewer::clearSelection() {
    picked_.clear();
    dropDimensions();
    context_->ClearSelected(false);
    clear(chosenEdges_);
    redraw();
    emit selectionChanged();
}
void Viewer::select(const std::vector<int>& ids, bool add) {
    if (!add) { picked_.clear(); dropDimensions(); context_->ClearSelected(false); clear(chosenEdges_); }
    for (const auto& o : geometry_) {
        const auto g = geoIndex_.find(o.get());
        if (g != geoIndex_.end() && std::ranges::find(ids, g->second) != ids.end() && !context_->IsSelected(o)) context_->AddOrRemoveSelected(o, false);
    }
    for (const int id : ids) if ((!elementOf || elementOf(id)) && std::ranges::find(picked_, id) == picked_.end()) picked_.push_back(id); // an operation can remember geometry that is gone
    redraw();
    if (!add) emit selectionChanged();
}
void Viewer::selectBodies(const std::vector<Uid>& uids) {
    picked_.clear();
    dropDimensions();
    context_->ClearSelected(false);
    for (const Uid u : uids) if (const auto b = bodies_.find(u); b != bodies_.end()) {
        // The whole model, whatever a click selects at the moment.
        context_->Activate(b->second.object, 0);
        context_->AddOrRemoveSelected(b->second.object, false);
        if (mode_ != PickMode::Bodies) context_->Deactivate(b->second.object, 0);
    }
    clear(chosenEdges_);
    redraw();
    emit selectionChanged();
}
bool Viewer::saveImage(const QString& file, bool onWhite, bool everything) {
    onWhite_ = onWhite;
    Handle(Graphic3d_Camera) was; // the user gets the same view back, to the last figure
    if (everything) { was = new Graphic3d_Camera(view_->Camera()); fitAll(); }
    if (onWhite) { colourDimensions(); context_->Erase(cube_, false); }
    if (onWhite) { view_->SetBgGradientColors(rgb(255, 255, 255), rgb(255, 255, 255), Aspect_GFM_NONE); view_->SetBackgroundColor(rgb(255, 255, 255)); }
    redraw();
    const bool ok = view_->Dump(file.toUtf8().constData());
    if (everything) view_->Camera()->Copy(was);
    if (onWhite) { setSky(); onWhite_ = false; colourDimensions(); context_->Display(cube_, false); }
    if (everything && !markerShape_.empty()) drawMarkers(); // they are as large on the screen in any view
    else if (onWhite || everything) redraw();
    return ok;
}

// The graphics driver can wait for ever for a window that is not on the screen (XWayland), and the program with it.
// The palettes close after the main window, for example, and some of them change what is seen here.
void Viewer::redraw() {
    if (!isVisible() || window()->isMinimized()) return; // paintEvent() draws it when it is seen again
    ++drawings_;
    view_->Redraw();
}
QString Viewer::graphics() const {
    TColStd_IndexedDataMapOfStringString all;
    view_->DiagnosticInformation(all, Graphic3d_DiagnosticInfo_Basic);
    QStringList out;
    for (const char* key : {"GLdevice", "GLversion"}) if (const TCollection_AsciiString* v = all.Seek(key)) out << QString::fromUtf8(v->ToCString());
    return out.join(", ");
}
// Open CASCADE draws by itself when the camera or the size changes.
void Viewer::showEvent(QShowEvent* e) { QWidget::showEvent(e); setScale(); view_->SetImmediateUpdate(true); }
void Viewer::hideEvent(QHideEvent* e) { view_->SetImmediateUpdate(false); QWidget::hideEvent(e); }
void Viewer::paintEvent(QPaintEvent*) { view_->InvalidateImmediate(); redraw(); }
void Viewer::resizeEvent(QResizeEvent*) { fitWindow(); }
void Viewer::fitWindow() {
    view_->MustBeResized();
    // The window system may apply the new size a little later than Qt reports it.
    for (const int ms : {0, 60, 250}) QTimer::singleShot(ms, this, [this] { view_->MustBeResized(); redraw(); });
}
// On a screen with another scale the window is as large as before to Qt, but not in pixels.
bool Viewer::event(QEvent* e) {
    if (e->type() == QEvent::DevicePixelRatioChange && !cube_.IsNull()) { // it also comes while the window is made, before there is anything to draw
        setScale();
        fitWindow();
        if (!handles_.empty()) drawMarkers();
    }
    return QWidget::event(e);
}
// Text, the cube and how near the mouse has to be are as large on every screen.
void Viewer::setScale() {
    const int n = dots(72); // the height of text is for 72 dots to the inch
    if (view_->RenderingParams().Resolution == static_cast<unsigned int>(n)) return;
    view_->ChangeRenderingParams().Resolution = static_cast<unsigned int>(n);
    context_->SetPixelTolerance(dots(6));
    const Handle(Cube) cube = Handle(Cube)::DownCast(cube_);
    cube->scale = n / 72.0;
    cube->SetSize(dots(46));
    cube->SetTransformPersistence(new Graphic3d_TransformPers(Graphic3d_TMF_TriedronPers, Aspect_TOTP_RIGHT_UPPER, Graphic3d_Vec2i(dots(80), dots(80))));
    if (context_->IsDisplayed(cube)) context_->Redisplay(cube, false);
}

// Finds what is under the mouse. Geometry is drawn on top of the models, so it is also picked before them.
void Viewer::detect(QPoint p) {
    context_->MoveTo(p.x(), p.y(), view_, false);
    if (mode_ == PickMode::Edges || mode_ == PickMode::Points) return;
    int first = -1, i = 0;
    for (context_->InitDetected(); context_->MoreDetected() && first < 0; context_->NextDetected(), ++i) {
        const Handle(SelectMgr_EntityOwner) owner = context_->DetectedCurrentOwner();
        if (const Handle(AIS_InteractiveObject) o = owner.IsNull() ? nullptr : Handle(AIS_InteractiveObject)::DownCast(owner->Selectable()); geoIndex_.contains(o.get())) first = i;
    }
    for (; first > 0; --first) context_->HilightNextDetected(view_, false);
}
void Viewer::setTaking(bool on) {
    if (on == taking_) return;
    taking_ = on;
    dropHover();
    context_->ClearDetected(false);
    for (const auto& [uid, b] : bodies_) if (context_->IsDisplayed(b.object)) activate(b.object);
    if (!on) clear(coordinate_);
    setCursor(on ? Qt::CrossCursor : Qt::ArrowCursor);
}
void Viewer::takeOnce() { once_ = true; setTaking(true); }
std::optional<std::pair<cad::Reading, bool>> Viewer::readAt(QPoint p) {
    detect(p);
    const auto s = context_->MainSelector();
    if (!context_->HasDetected() || s->NbPicked() == 0) return {};
    const Handle(StdSelect_BRepOwner) owner = Handle(StdSelect_BRepOwner)::DownCast(context_->DetectedOwner());
    if (owner.IsNull() || !owner->HasShape()) return {};
    const gp_Pnt at = s->PickedPoint(1);
    return std::pair{cad::read(owner->Shape(), at), at.Z() > secondZ_ / 2};
}
void Viewer::leaveEvent(QEvent*) { if (taking_ && !once_) setTaking(false); dropHover(); redraw(); }
void Viewer::mousePressEvent(QMouseEvent* e) {
    // The picture can be turned while something is dragged. What is dragged is let go of with the left button.
    if (drag_ != Drag::None && e->button() != Qt::LeftButton && (e->buttons() & Qt::LeftButton)) {
        last_ = pixel(e->position());
        if (e->button() == Qt::MiddleButton && !(e->modifiers() & Qt::ShiftModifier)) view_->StartRotation(last_.x(), last_.y());
        return;
    }
    last_ = pressed_ = pixel(e->position());
    if (e->button() == Qt::LeftButton && (e->modifiers() & Qt::AltModifier) && mayTake && mayTake()) setTaking(true); // also when the mouse has not moved since
    if (e->button() == Qt::LeftButton && taking_) { drag_ = Drag::None; doubled_ = panning_ = mayPan_ = false; return; } // the field keeps the focus
    setFocus();
    drag_ = Drag::None;
    doubled_ = panning_ = false;
    mayPan_ = e->button() == Qt::LeftButton && (e->modifiers() & Qt::ControlModifier);
    if (e->button() == Qt::MiddleButton && !(e->modifiers() & Qt::ShiftModifier)) view_->StartRotation(last_.x(), last_.y());
    if (e->button() != Qt::LeftButton || drawing_ || !answers_.empty()) return;
    // The third click in a row takes the whole model.
    if (widened_.isValid() && widened_.elapsed() < QApplication::doubleClickInterval() && (widenedAt_ - pressed_).manhattanLength() < dots(6)) {
        widened_.invalidate();
        doubled_ = true;
        widen(pressed_, multi_ || adding_ || (e->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier)), true);
        return;
    }
    const auto close = [this](const gp_Pnt& p, int reach) { return (pixel(p) - pressed_).manhattanLength() < dots(reach); };
    if (beforeWay && wayPointAt(pressed_)) beforeWay();
    if (const auto way = wayPointAt(pressed_)) {
        drag_ = Drag::Way;
        heldWay_ = *way;
        heldFrom_ = ways_[way->first][static_cast<std::size_t>(way->second)];
        wayDragged_ = false;
    } else if (const Handle_* h = handleAt(pressed_)) {
        drag_ = h->drag;
        grip_ = h->grip;
        grabbed_ = marker_;
        if (drag_ != Drag::Turn) gripOffset_ = markerEnds_[drag_ == Drag::End ? 1 : 0] - h->at;
    } else if (std::ranges::any_of(circles_, [&](const auto& c) { return close(markerAt(c.second), 20); })) drag_ = Drag::Circle;
    else if (!measuring_) {
        if (const int id = dimensionAt(pressed_, underPixel(pressed_, 1).empty())) { drag_ = Drag::Dimension; dragged_ = id; moved_.reset(); }
    }
}
void Viewer::mouseMoveEvent(QMouseEvent* e) {
    // A late move from before the button was pressed must not take over what is being dragged.
    if ((drag_ != Drag::None || panning_) && !(e->buttons() & Qt::LeftButton)) return;
    const QPoint p = pixel(e->position());
    if (mayPan_ && (e->buttons() & Qt::LeftButton) && !panning_ && (p - pressed_).manhattanLength() >= dots(6)) {
        panning_ = true; // a click with Ctrl adds to the selection; a drag moves the picture
        drag_ = Drag::None;
        setCursor(Qt::ClosedHandCursor);
    }
    const bool pan = panning_ || (e->buttons() & Qt::RightButton) || ((e->buttons() & Qt::MiddleButton) && (e->modifiers() & Qt::ShiftModifier));
    const auto here = inPlane(p, drawing_, plane_);
    if (once_ && mayTake && !mayTake()) once_ = false; // the field is gone
    if (e->buttons() == Qt::NoButton) setTaking(once_ || ((e->modifiers() & Qt::AltModifier) && mayTake && mayTake()));
    if (taking_ && !pan && !(e->buttons() & Qt::MiddleButton)) {
        const auto r = readAt(p);
        clear(coordinate_);
        if (const QString text = r && taking ? taking(r->first, r->second) : QString(); !text.isEmpty()) {
            labelAt(context_->MainSelector()->PickedPoint(1), text);
        }
        redraw();
        last_ = p;
        return;
    }
    if (pan) view_->Pan(p.x() - last_.x(), last_.y() - p.y());
    else if (e->buttons() & Qt::MiddleButton) view_->Rotation(p.x(), p.y());
    else if (drag_ == Drag::Start || drag_ == Drag::End) {
        if (const auto q = onMarkers(p)) {
            const Point at = *q;
            // The square goes to the line under the mouse; the circle moves as far as the mouse does.
            const bool turned = endTurned();
            marker_ = dragMarker(turned ? reversed(markerShape_) : markerShape_, grabbed_, drag_ == Drag::End, grip_ == MarkerGrip::Circle ? at + gripOffset_ : at, pixels(8), grip_);
            if (turned) marker_ = {marker_.b, marker_.a, marker_.beyondB, marker_.beyondA};
            drawMarkers();
        }
    } else if (drag_ == Drag::Way) {
        // Straight above or beside the point next to it when it is close to that, because the axes then move one at a time.
        wayDragged_ = wayDragged_ || (p - pressed_).manhattanLength() >= dots(6);
        if (auto q = inPlane(p, false, cad::Plane{}); q && wayDragged_ && heldWay_.second >= 0) {
            if (waySub_) q->z = waySecond_ - q->z;
            auto& points = ways_[heldWay_.first];
            const auto k = static_cast<std::size_t>(heldWay_.second);
            const double reach = pixels(8);
            const auto to = [](double v) { return std::round(v * 10) / 10; };
            *q = {to(q->z), to(q->x)};
            for (const std::size_t i : {k - 1, k + 1}) if (i < points.size()) {
                if (std::abs(points[i].z - q->z) < reach) q->z = points[i].z;
                if (std::abs(points[i].x - q->x) < reach) q->x = points[i].x;
            }
            points[k] = *q;
            drawWays();
        }
    } else if (drag_ == Drag::Dimension) {
        const auto d = std::ranges::find(dims_, dragged_, [](const ShownDim& o) { return o.d.id; });
        if (here && d != dims_.end() && d->d.plane == activePlane_ && (moved_ || (p - pressed_).manhattanLength() > dots(6))) {
            if (!moved_) for (const auto& o : d->objects) context_->Erase(o, false);
            moved_ = here;
            Dimension now = d->d;
            now.at = *here;
            previewDimension(now);
            showCoordinates(here);
            setCursor(overTrash && overTrash(e->globalPosition().toPoint()) ? Qt::ForbiddenCursor : Qt::SizeAllCursor);
        }
    } else if (e->buttons() & Qt::LeftButton) {
        if (!drawing_ && answers_.empty() && (p - pressed_).manhattanLength() >= dots(6)) {
            int w = 0, h = 0;
            view_->Window()->Size(w, h);
            dropHover();
            band_->SetRectangle(pressed_.x(), h - pressed_.y(), p.x(), h - p.y());
            band_->SetLineType(p.x() < pressed_.x() ? Aspect_TOL_DASH : Aspect_TOL_SOLID); // to the left it also takes what it touches
            if (context_->IsDisplayed(band_)) context_->Redisplay(band_, false); else context_->Display(band_, 0, -1, false);
            redraw();
        }
    } else {
        if (drawing_) { detect(p); view_->RedrawImmediate(); } else if (!simulating_) hover(p);
        if (drawing_) showCoordinates(here);
        else if (simulating_ && !(finished_[0].empty() && finished_[1].empty())) {
            clear(coordinate_);
            if (const auto at = leftAt(p)) labelAt(at->first, lenUnit(at->second));
            redraw();
        } else {
            const bool handle = !measuring_ && (handleAt(p) || !markerHint(e->position().toPoint()).isEmpty());
            if (handle && !hover_.empty()) { dropHover(); redraw(); } // the click is for the marker
            setCursor(handle ? Qt::PointingHandCursor : !measuring_ && dimensionAt(p, hover_.empty()) ? Qt::SizeAllCursor : measuring_ ? Qt::PointingHandCursor : Qt::ArrowCursor);
        }
    }
    last_ = p;
    if (here) emit cursorMoved(*here);
}
void Viewer::mouseReleaseEvent(QMouseEvent* e) {
    const QPoint p = pixel(e->position());
    const bool click = (p - pressed_).manhattanLength() < dots(6);
    if (drag_ != Drag::None && e->button() != Qt::LeftButton) return;
    if (context_->IsDisplayed(band_)) context_->Remove(band_, false);
    mayPan_ = false;
    if (std::exchange(panning_, false)) { setCursor(Qt::ArrowCursor); return; }
    if (doubled_) { doubled_ = false; return; } // the second release of a double click
    if (e->button() == Qt::RightButton && click) {
        if (std::exchange(once_, false)) { setTaking(false); redraw(); return; }
        if (drawing_ || measuring_) { emit drawingFinished(); return; }
        rightClicked_ = underPixel(p, 9);
        if (const int id = dimensionAt(p, rightClicked_.empty()); id && std::ranges::find(dimPicked_, id) == dimPicked_.end()) { // the menu is for what was clicked
            picked_.clear();
            context_->ClearSelected(false);
            dimPicked_ = {id};
            colourDimensions();
            redraw();
            emit selectionChanged();
        }
        place_.reset();
        if (!markerShape_.empty()) {
            std::optional<Point> at = markerPlane_ ? onMarkers(p) : inPlane(p, false, cad::Plane{});
            if (!markerPlane_ && !rightClicked_.empty() && rightClicked_[0].body) { const gp_Pnt q = rightClicked_[0].at; at = Point{q.Z(), std::hypot(q.X(), q.Y())}; }
            if (at) place_ = nearest(markerShape_, markerSub_ && !markerPlane_ ? Point{-(at->z + markerLength_), at->x} : *at).p;
        }
        // The menu is about what is selected, and with nothing selected about what was clicked.
        if (selection().empty() && !rightClicked_.empty()) choose({rightClicked_[0]}, Choose::Replace);
        dropHover();
        emit menuRequested(e->globalPosition().toPoint());
        return;
    }
    if (e->button() != Qt::LeftButton) return;
    if (taking_) {
        const auto r = click ? readAt(p) : std::nullopt;
        if (click && !r) return; // nothing there; try again
        once_ = false;
        setTaking(false);
        redraw();
        if (r) emit taken(r->first, r->second);
        return;
    }
    if (drawing_) { if (const auto q = inPlane(p, true, plane_)) emit pointClicked(*q); return; }
    if (!answers_.empty()) {
        const auto q = click ? inPlane(p, false, plane_) : std::nullopt;
        if (!q) return;
        const auto off = [&](const Element& a) { return a.kind == Kind::Line ? std::abs((q->z - a.p.z) * a.dir().x - (q->x - a.p.x) * a.dir().z) : std::abs(distance(*q, a.p) - (a.kind == Kind::Circle ? a.radius : 0)); };
        const auto best = std::ranges::min_element(answers_, {}, off);
        if (off(*best) < pixels(30)) emit candidatePicked(static_cast<int>(best - answers_.begin()));
        return;
    }
    const Drag was = std::exchange(drag_, Drag::None);
    if (was == Drag::Start || was == Drag::End) { emit markersMoved(marker_); return; }
    if (was == Drag::Turn) { if (click) emit directionClicked(); return; }
    if (was == Drag::Way) {
        if (heldWay_.second < 0) return;
        if (const Point to = ways_[heldWay_.first][static_cast<std::size_t>(heldWay_.second)]; wayDragged_ && to != heldFrom_) emit wayMoved(heldWay_.first, heldWay_.second, heldFrom_, to);
        return;
    }
    if (was == Drag::Circle) {
        for (const auto& [o, at] : circles_) if (click && (pixel(markerAt(at)) - p).manhattanLength() < dots(20)) { emit offsetClicked(o); return; } // the signal draws them again
        return;
    }
    if (was == Drag::Dimension) {
        const int id = dragged_;
        const auto to = std::exchange(moved_, std::nullopt);
        previewDimension({});
        showCoordinates({});
        setCursor(Qt::ArrowCursor);
        if (to && overTrash && overTrash(e->globalPosition().toPoint())) {
            QList<int> ids{id};
            if (std::ranges::find(dimPicked_, id) != dimPicked_.end()) ids = QList<int>(dimPicked_.begin(), dimPicked_.end());
            colourDimensions(); // it was hidden while it was dragged
            emit dimensionsDropped(ids);
        } else if (to) emit dimensionMoved(id, *to);
        else {
            const bool more = e->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier), had = std::ranges::find(dimPicked_, id) != dimPicked_.end();
            if (!more) { picked_.clear(); context_->ClearSelected(false); dimPicked_.clear(); }
            if (more && had) std::erase(dimPicked_, id); else dimPicked_.push_back(id);
            colourDimensions();
            redraw();
            emit selectionChanged();
        }
        return;
    }
    const bool add = multi_ || adding_ || (e->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier));
    if (!click) return chooseInside(pressed_, p, add);
    const auto all = underPixel(p, 9);
    if (overCube_) { context_->SelectDetected(AIS_SelectionScheme_Replace); context_->UpdateCurrentViewer(); return; }
    if (all.empty()) { if (!add) clearSelection(); return; } // a click on nothing must not lose a long selection
    const Target t = all == hover_ ? all[turn_] : all[0]; // Tab went on to something behind the first one
    if (t.elsewhere) { emit elsewhereClicked(t.geometry, false); return; }
    wasChosen_ = isChosen(t);
    clear(hoverObjects_); // now the selection is what to look at, until the mouse finds something else
    clear(hoverLabel_);
    hoverText_.clear();
    choose({t}, add ? Choose::Toggle : Choose::Replace);
}
void Viewer::mouseDoubleClickEvent(QMouseEvent* e) {
    const QPoint p = pixel(e->position());
    doubled_ = true;
    if (e->button() != Qt::LeftButton) return;
    if (drawing_) { emit drawingFinished(); return; }
    if (taking_ || !answers_.empty() || wayPointAt(p) || handleAt(p)) return;
    // The circles and the dimensions have had their click, and what is behind them was not meant.
    if (std::ranges::any_of(circles_, [&](const auto& c) { return (pixel(markerAt(c.second)) - p).manhattanLength() < dots(20); })) return;
    if (!measuring_ && dimensionAt(p, underPixel(p, 1).empty())) return;
    widen(p, multi_ || adding_ || (e->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier)), false);
}
void Viewer::wheelEvent(QWheelEvent* e) {
    const QPoint p = pixel(e->position());
    wheel_ += e->angleDelta().y();
    const int d = wheel_ / 4; // one step of an ordinary wheel is 120, and makes the picture 30 % larger
    wheel_ -= d * 4;
    if (!d) return;
    view_->StartZoomAtPoint(p.x(), p.y());
    view_->ZoomAtPoint(0, 0, d, 0);
    drawHandles(); // they keep their size on the screen
}
void Viewer::keyPressEvent(QKeyEvent* e) {
    if (e->key() == Qt::Key_Escape && taking_) { once_ = false; setTaking(false); redraw(); }
    else if (e->key() == Qt::Key_Escape && (drawing_ || measuring_)) emit drawingFinished();
    else if (e->key() == Qt::Key_Escape && !selection().empty()) clearSelection();
    else if (e->key() == Qt::Key_Delete && !selection().empty()) emit deletePressed();
    else QWidget::keyPressEvent(e);
}
void Viewer::dragEnterEvent(QDragEnterEvent* e) { if (e->mimeData()->hasUrls()) e->acceptProposedAction(); }
void Viewer::dropEvent(QDropEvent* e) {
    QStringList files;
    for (const QUrl& u : e->mimeData()->urls()) if (u.isLocalFile()) files << u.toLocalFile();
    if (!files.isEmpty()) emit filesDropped(files);
}
