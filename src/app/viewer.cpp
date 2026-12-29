#include "viewer.hpp"
#include <AIS_Trihedron.hxx>
#include <AIS_ViewCube.hxx>
#include <Aspect_DisplayConnection.hxx>
#include <BRep_Builder.hxx>
#include <Geom_Axis2Placement.hxx>
#include <Graphic3d_ArrayOfSegments.hxx>
#include <Graphic3d_ArrayOfTriangles.hxx>
#include <OpenGl_GraphicDriver.hxx>
#include <PrsMgr_PresentationManager.hxx>
#include <Prs3d_LineAspect.hxx>
#include <Prs3d_PointAspect.hxx>
#include <Prs3d_ShadingAspect.hxx>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QTimer>
#include <SelectMgr_EntityOwner.hxx>
#include <StdSelect_BRepOwner.hxx>
#include <TopoDS_Compound.hxx>
#include <gp_Lin.hxx>
#include <algorithm>
#include <array>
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
    Handle(Poly_Triangulation) mesh;
    Quantity_Color meshColor;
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
        if (!mesh.IsNull()) {
            Handle(Graphic3d_ArrayOfTriangles) a = new Graphic3d_ArrayOfTriangles(mesh->NbNodes(), mesh->NbTriangles() * 3, true);
            for (int i = 1; i <= mesh->NbNodes(); ++i) a->AddVertex(mesh->Node(i), mesh->Normal(i));
            for (int i = 1; i <= mesh->NbTriangles(); ++i) {
                int x = 0, y = 0, z = 0;
                mesh->Triangle(i).Get(x, y, z);
                a->AddEdges(x, y, z);
            }
            Graphic3d_MaterialAspect m(Graphic3d_NameOfMaterial_Steel);
            m.SetColor(meshColor);
            m.SetTransparency(transparency);
            Handle(Graphic3d_AspectFillArea3d) fill = new Graphic3d_AspectFillArea3d(Aspect_IS_SOLID, meshColor, meshColor, Aspect_TOL_SOLID, 1, m, m);
            fill->SetFaceCulling(Graphic3d_TypeOfBackfacingModel_DoubleSided);
            const auto g = prs->NewGroup();
            g->SetGroupPrimitivesAspect(fill);
            g->AddPrimitiveArray(a);
        }
    }
    void ComputeSelection(const Handle(SelectMgr_Selection)&, const Standard_Integer) override {}
};
Quantity_Color rgb(int r, int g, int b) { return {r / 255.0, g / 255.0, b / 255.0, Quantity_TOC_sRGB}; }
} // namespace

Viewer::Viewer(QWidget* parent) : QWidget(parent) {
    setAttribute(Qt::WA_PaintOnScreen);
    setAttribute(Qt::WA_NoSystemBackground);
    setAttribute(Qt::WA_NativeWindow);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setMinimumSize(320, 240);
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
    view_ = viewer_->CreateView();
#ifdef _WIN32
    Handle(WNT_Window) window = new WNT_Window(reinterpret_cast<Aspect_Handle>(winId()));
#else
    Handle(Xw_Window) window = new Xw_Window(display, static_cast<Aspect_Drawable>(winId()));
#endif
    view_->SetWindow(window);
    if (!window->IsMapped()) window->Map();
    view_->SetBgGradientColors(rgb(214, 222, 230), rgb(150, 166, 182), Aspect_GFM_VER);
    view_->ChangeRenderingParams().NbMsaaSamples = 4;
    view_->ChangeRenderingParams().RenderResolutionScale = 1.0f;
    context_ = new AIS_InteractiveContext(viewer_);
    context_->SetDisplayMode(AIS_Shaded, false);
    context_->SetPixelTolerance(6);
    context_->HighlightStyle(Prs3d_TypeOfHighlight_LocalDynamic)->SetColor(rgb(0, 190, 220));
    context_->HighlightStyle(Prs3d_TypeOfHighlight_Dynamic)->SetColor(rgb(0, 190, 220));
    context_->HighlightStyle(Prs3d_TypeOfHighlight_LocalSelected)->SetColor(rgb(255, 150, 0));
    context_->HighlightStyle(Prs3d_TypeOfHighlight_Selected)->SetColor(rgb(255, 150, 0));
    Handle(AIS_ViewCube) cube = new AIS_ViewCube();
    cube->SetSize(46);
    cube->SetFixedAnimationLoop(false);
    cube->SetDrawAxes(true);
    cube->SetTransformPersistence(new Graphic3d_TransformPers(Graphic3d_TMF_TriedronPers, Aspect_TOTP_RIGHT_UPPER, Graphic3d_Vec2i(80, 80)));
    context_->Display(cube, false);
    setView(gp_Dir(0.45, 1, 0.55), gp_Dir(1, 0, 0));
}

QPoint Viewer::pixel(QPointF p) const { const double r = devicePixelRatioF(); return {qRound(p.x() * r), qRound(p.y() * r)}; }

void Viewer::clear(std::vector<Handle(AIS_InteractiveObject)>& list) {
    for (const auto& o : list) context_->Remove(o, false);
    list.clear();
}
void Viewer::activate(const Handle(AIS_InteractiveObject)& o) {
    context_->Deactivate(o);
    const TopAbs_ShapeEnum type = mode_ == PickMode::Faces ? TopAbs_FACE : mode_ == PickMode::Edges ? TopAbs_EDGE : mode_ == PickMode::Points ? TopAbs_VERTEX : TopAbs_SHAPE;
    context_->Activate(o, geoIndex_.contains(o.get()) ? 0 : AIS_Shape::SelectionMode(type));
}

void Viewer::show(const State& s) {
    clear(bodies_);
    clear(geometry_);
    bodyIndex_.clear();
    geoIndex_.clear();
    snaps_.clear();
    plane_ = s.planes[static_cast<std::size_t>(s.activePlane)];
    if (!axes_.IsNull()) context_->Remove(axes_, false);
    Handle(AIS_Trihedron) axes = new AIS_Trihedron(new Geom_Axis2Placement(gp_Ax2(plane_.origin, plane_.normal(), plane_.h)));
    axes->SetSize(20);
    axes->SetLabel(Prs3d_DatumParts_XAxis, "H");
    axes->SetLabel(Prs3d_DatumParts_YAxis, "V");
    axes->SetLabel(Prs3d_DatumParts_ZAxis, "D");
    context_->Display(axes, 0, -1, false);
    axes_ = axes;
    static const std::array palette{rgb(150, 165, 180), rgb(190, 160, 120), rgb(130, 170, 140), rgb(165, 145, 180)};
    int i = 0;
    for (const Body& b : s.bodies) {
        const int index = i++;
        if (!b.visible || !bodiesVisible_) continue;
        Handle(AIS_Shape) a = new AIS_Shape(b.shape);
        a->SetColor(palette[static_cast<std::size_t>(index) % palette.size()]);
        a->Attributes()->SetFaceBoundaryDraw(true);
        a->Attributes()->SetFaceBoundaryAspect(new Prs3d_LineAspect(rgb(40, 50, 60), Aspect_TOL_SOLID, 1.0));
        bodyIndex_[a.get()] = index;
        context_->Display(a, AIS_Shaded, 0, false);
        activate(a);
        bodies_.push_back(a);
    }
    i = 0;
    for (const GeoItem& g : s.geometry) {
        const int index = i++;
        if (!s.groups[static_cast<std::size_t>(g.group)].visible) continue;
        const bool active = g.group == s.activeGroup;
        Handle(AIS_Shape) a = new AIS_Shape(cad::toShape(g.seg, s.planes[static_cast<std::size_t>(g.plane)]));
        const Quantity_Color c = active ? rgb(20, 60, 200) : rgb(110, 110, 120);
        a->SetColor(c);
        a->SetWidth(active ? 2.5 : 1.5);
        a->Attributes()->SetPointAspect(new Prs3d_PointAspect(Aspect_TOM_PLUS, c, 3.0));
        a->SetZLayer(Graphic3d_ZLayerId_Top);
        geoIndex_[a.get()] = index;
        context_->Display(a, AIS_WireFrame, 0, false);
        activate(a);
        geometry_.push_back(a);
        if (g.plane == s.activePlane) { snaps_.push_back(g.seg.a); snaps_.push_back(g.seg.b); if (g.seg.center) snaps_.push_back(*g.seg.center); }
    }
    if (first_ && !(bodies_.empty() && geometry_.empty())) { first_ = false; fitAll(); }
    view_->Redraw();
    emit selectionChanged();
}

void Viewer::showPaths(const std::vector<OperationResult>& results, const State& s, int selected) {
    clear(paths_);
    for (std::size_t i = 0; i < results.size() && i < s.operations.size(); ++i) {
        const auto& moves = results[i].path.moves;
        if (moves.empty() || (selected >= 0 && static_cast<int>(i) != selected)) continue;
        const bool sub = s.operations[i].side == Side::Sub;
        const auto world = [&](Point p) { return gp_Pnt(p.x, 0, sub ? -(p.z + s.setup.partLength) : p.z); };
        Handle(Primitives) o = new Primitives;
        Primitives::Lines rapid{{}, rgb(210, 40, 40), Aspect_TOL_DASH, 1.0}, cut{{}, rgb(0, 90, 220), Aspect_TOL_SOLID, 2.0}, arc{{}, rgb(0, 140, 90), Aspect_TOL_SOLID, 2.0};
        Point at = moves.front().to;
        for (const Move& m : moves) {
            Polyline line{at};
            appendPoints({at, m.to, m.center, m.ccw}, 0.01, line);
            auto& target = m.kind == MoveKind::Rapid ? rapid : m.kind == MoveKind::Arc ? arc : cut;
            for (std::size_t k = 1; k < line.size(); ++k) { target.points.push_back(world(line[k - 1])); target.points.push_back(world(line[k])); }
            at = m.to;
        }
        o->lines = {std::move(rapid), std::move(cut), std::move(arc)};
        o->SetZLayer(Graphic3d_ZLayerId_Top);
        context_->Display(o, 0, -1, false);
        paths_.push_back(o);
    }
    view_->Redraw();
}

void Viewer::showStock(const Region& stock, bool cut, bool translucent) {
    if (!stock_.IsNull()) context_->Remove(stock_, false);
    stock_.Nullify();
    Handle(Primitives) o = new Primitives;
    // Open towards the viewer in the lathe plane, so the inside can be seen.
    o->mesh = cad::revolvedMesh(stock, cut ? 90 : 0, cut ? 270 : 360);
    o->meshColor = rgb(176, 184, 190);
    o->transparency = translucent ? 0.6f : 0.0f;
    if (!o->mesh.IsNull()) { context_->Display(o, 0, -1, false); stock_ = o; }
    for (const auto& b : bodies_) if (context_->IsDisplayed(b)) context_->Erase(b, false); // they would hide the stock
    view_->Redraw();
}
void Viewer::hideStock() {
    if (!stock_.IsNull()) context_->Remove(stock_, false);
    if (!tool_.IsNull()) context_->Remove(tool_, false);
    stock_.Nullify();
    tool_.Nullify();
    for (const auto& b : bodies_) if (!context_->IsDisplayed(b)) { context_->Display(b, AIS_Shaded, 0, false); activate(b); }
    view_->Redraw();
}
void Viewer::showTool(const Tool* tool, Point tip, bool sub, double length) {
    if (!tool_.IsNull()) context_->Remove(tool_, false);
    tool_.Nullify();
    if (!tool) return;
    Polyline shape = tool->shape();
    for (Point& p : shape) {
        if (tool->kind == ToolKind::Drill) p.z = std::min(p.z, tool->edgeLength + 40);
        p = p + tip - tool->tipOffset();
        if (sub) p.z = -(p.z + length);
    }
    // A plate, 5 mm thick, drawn as a fan on both sides.
    const int n = static_cast<int>(shape.size());
    if (n >= 3) {
        const double half = tool->kind == ToolKind::Drill ? 0.05 : 2.5;
        Handle(Poly_Triangulation) m = new Poly_Triangulation(n * 2, (n - 2) * 2 + n * 2, false, true);
        for (int i = 0; i < n; ++i)
            for (int side = 0; side < 2; ++side) {
                const Point p = shape[static_cast<std::size_t>(i)];
                m->SetNode(i + 1 + side * n, gp_Pnt(p.x, side ? -2 * half : 0.0, p.z));
                m->SetNormal(i + 1 + side * n, gp_Dir(0, side ? -1 : 1, 0));
            }
        int t = 0;
        for (int i = 1; i < n - 1; ++i) { m->SetTriangle(++t, Poly_Triangle(1, i + 1, i + 2)); m->SetTriangle(++t, Poly_Triangle(n + 1, n + i + 1, n + i + 2)); }
        for (int i = 0; i < n; ++i) { const int j = (i + 1) % n; m->SetTriangle(++t, Poly_Triangle(i + 1, j + 1, n + i + 1)); m->SetTriangle(++t, Poly_Triangle(j + 1, n + j + 1, n + i + 1)); }
        Handle(Primitives) o = new Primitives;
        o->mesh = m;
        o->meshColor = rgb(235, 185, 40);
        o->SetZLayer(Graphic3d_ZLayerId_Top);
        context_->Display(o, 0, -1, false);
        tool_ = o;
    }
    view_->Redraw();
}

void Viewer::setPickMode(PickMode m) {
    mode_ = m;
    context_->ClearSelected(false);
    for (const auto& b : bodies_) activate(b);
    view_->Redraw();
    emit selectionChanged();
}
void Viewer::setBodiesVisible(bool on) { bodiesVisible_ = on; }
void Viewer::setView(const gp_Dir& eye, const gp_Dir& up) {
    view_->SetProj(eye.X(), eye.Y(), eye.Z());
    view_->SetUp(up.X(), up.Y(), up.Z());
    fitAll();
}
void Viewer::lookAt(const cad::Plane& p) { setView(p.normal(), p.v); }
void Viewer::fitAll() {
    view_->FitAll(0.08, false);
    view_->ZFitAll();
    view_->Redraw();
}
void Viewer::setDrawing(bool on) { drawing_ = on; setCursor(on ? Qt::CrossCursor : Qt::ArrowCursor); }

std::optional<Point> Viewer::inPlane(QPoint px, bool snap) const {
    double x = 0, y = 0, z = 0, dx = 0, dy = 0, dz = 0;
    view_->ConvertWithProj(px.x(), px.y(), x, y, z, dx, dy, dz);
    const gp_XYZ d(dx, dy, dz), n = plane_.normal().XYZ();
    const double slope = d.Dot(n);
    if (std::abs(slope) < 0.02) return {};
    const gp_XYZ at = gp_XYZ(x, y, z) + d * ((plane_.origin.XYZ() - gp_XYZ(x, y, z)).Dot(n) / slope);
    Point p = plane_.local(gp_Pnt(at));
    if (!snap) return p;
    const double reach = view_->Convert(10);
    const Point* best = nullptr;
    double near = reach;
    for (const Point& q : snaps_) if (const double e = distance(p, q); e < near) { near = e; best = &q; }
    if (best) return *best;
    if (grid_ > 0) p = {std::round(p.z / grid_) * grid_, std::round(p.x / grid_) * grid_};
    return p;
}

Viewer::Selection Viewer::selection() const {
    Selection out;
    for (context_->InitSelected(); context_->MoreSelected(); context_->NextSelected()) {
        const auto o = context_->SelectedInteractive();
        if (o.IsNull()) continue;
        if (const auto g = geoIndex_.find(o.get()); g != geoIndex_.end()) out.geometry.push_back(g->second);
        else if (const auto b = bodyIndex_.find(o.get()); b != bodyIndex_.end()) {
            if (std::ranges::find(out.bodies, b->second) == out.bodies.end()) out.bodies.push_back(b->second);
            if (context_->HasSelectedShape()) out.shapes.push_back(context_->SelectedShape());
        }
    }
    return out;
}
void Viewer::clearSelection() { context_->ClearSelected(true); emit selectionChanged(); }
bool Viewer::saveImage(const QString& file) { view_->Redraw(); return view_->Dump(file.toUtf8().constData()); }

void Viewer::paintEvent(QPaintEvent*) { view_->InvalidateImmediate(); view_->Redraw(); }
void Viewer::resizeEvent(QResizeEvent*) {
    view_->MustBeResized();
    // The window system may apply the new size a little later than Qt reports it.
    for (const int ms : {0, 60, 250}) QTimer::singleShot(ms, this, [this] { view_->MustBeResized(); view_->Redraw(); });
}

void Viewer::mousePressEvent(QMouseEvent* e) {
    last_ = pressed_ = pixel(e->position());
    setFocus();
    if (e->button() == Qt::MiddleButton && !(e->modifiers() & Qt::ShiftModifier)) view_->StartRotation(last_.x(), last_.y());
}
void Viewer::mouseMoveEvent(QMouseEvent* e) {
    const QPoint p = pixel(e->position());
    const bool pan = (e->buttons() & Qt::RightButton) || ((e->buttons() & Qt::MiddleButton) && (e->modifiers() & Qt::ShiftModifier));
    if (pan) view_->Pan(p.x() - last_.x(), last_.y() - p.y());
    else if (e->buttons() & Qt::MiddleButton) view_->Rotation(p.x(), p.y());
    else if (!(e->buttons() & Qt::LeftButton)) context_->MoveTo(p.x(), p.y(), view_, true);
    last_ = p;
    if (const auto q = inPlane(p, drawing_)) emit cursorMoved(*q, plane_.h.IsEqual(gp_Dir(0, 0, 1), 1e-9) && plane_.v.IsEqual(gp_Dir(1, 0, 0), 1e-9));
}
void Viewer::mouseReleaseEvent(QMouseEvent* e) {
    const QPoint p = pixel(e->position());
    const bool click = (p - pressed_).manhattanLength() < 6;
    if (e->button() == Qt::LeftButton && drawing_) {
        if (const auto q = inPlane(p, true)) emit pointClicked(*q);
        return;
    }
    if (e->button() == Qt::RightButton && click && drawing_) { emit drawingFinished(); return; }
    if (e->button() != Qt::LeftButton) return;
    const auto scheme = e->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier) ? AIS_SelectionScheme_XOR : AIS_SelectionScheme_Replace;
    if (click) {
        context_->MoveTo(p.x(), p.y(), view_, false);
        context_->SelectDetected(scheme);
    } else {
        context_->SelectRectangle(Graphic3d_Vec2i(std::min(p.x(), pressed_.x()), std::min(p.y(), pressed_.y())), Graphic3d_Vec2i(std::max(p.x(), pressed_.x()), std::max(p.y(), pressed_.y())), view_, scheme);
    }
    context_->UpdateCurrentViewer();
    emit selectionChanged();
}
void Viewer::wheelEvent(QWheelEvent* e) {
    const QPoint p = pixel(e->position());
    const int d = e->angleDelta().y() / 8;
    view_->StartZoomAtPoint(p.x(), p.y());
    view_->ZoomAtPoint(0, 0, d * 2, 0);
}
void Viewer::keyPressEvent(QKeyEvent* e) {
    if (e->key() == Qt::Key_Escape && drawing_) emit drawingFinished();
    else if (e->key() == Qt::Key_Escape) clearSelection();
    else QWidget::keyPressEvent(e);
}
