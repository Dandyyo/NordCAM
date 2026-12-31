// Picking with the mouse: what a click takes, what is shown before the click, and what a double click takes with it.
#include "theme.hpp"
#include "viewer.hpp"
#include <AIS_Shape.hxx>
#include <AIS_TextLabel.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <Poly_Triangulation.hxx>
#include <Prs3d_LineAspect.hxx>
#include <Prs3d_PointAspect.hxx>
#include <Prs3d_ShadingAspect.hxx>
#include <QApplication>
#include <SelectMgr_Selection.hxx>
#include <SelectMgr_SensitiveEntity.hxx>
#include <StdSelect_BRepOwner.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <algorithm>

using namespace nc;

namespace {
constexpr std::size_t kUnder = 9;    // no more things than this under the mouse
Quantity_Color rgb(int r, int g, int b) { return {r / 255.0, g / 255.0, b / 255.0, Quantity_TOC_sRGB}; }
bool samePieces(const cad::Pieces& a, const cad::Pieces& b) {
    if (a.size() != b.size()) return false;
    if (a.size() == 1) return a[0].IsSame(b[0]);
    TopTools_IndexedMapOfShape all;
    for (const TopoDS_Shape& s : a) all.Add(s);
    return std::ranges::all_of(b, [&](const TopoDS_Shape& s) { return all.Contains(s); });
}
TopoDS_Shape together(const cad::Pieces& all) {
    TopoDS_Compound c;
    BRep_Builder b;
    b.MakeCompound(c);
    for (const TopoDS_Shape& s : all) b.Add(c, s);
    return c;
}
} // namespace
bool operator==(const Target& a, const Target& b) { return a.body == b.body && a.geometry == b.geometry && samePieces(a.shapes, b.shapes); }

std::shared_ptr<const cad::PartMap> Viewer::partMap(Uid body) const {
    const auto b = bodies_.find(body);
    if (b == bodies_.end()) return {};
    if (!b->second.map) b->second.map = std::make_shared<const cad::PartMap>(b->second.shape);
    return b->second.map;
}
std::vector<gp_Dir> Viewer::ways() const {
    std::vector<gp_Dir> out;
    const auto add = [&](const gp_Dir& d) { if (std::ranges::none_of(out, [&](const gp_Dir& o) { return o.IsParallel(d, 1e-6); })) out.push_back(d); };
    if (!lathePlane_) add(plane_.normal());
    add(gp_Dir(0, 0, 1));
    return out;
}
void Viewer::setPickMode(PickMode m) {
    if (m == mode_) return;
    mode_ = m; // what is selected stays
    dropHover();
    for (const auto& [uid, b] : bodies_) if (context_->IsDisplayed(b.object)) activate(b.object);
    redraw();
    emit pickModeChanged(m);
}
void Viewer::setPickFor(PickFor f) { if (f != for_) { for_ = f; dropHover(); } }

// ---- What is there ---------------------------------------------------------------------------
std::optional<Target> Viewer::unit(Uid body, const TopoDS_Shape& s, const gp_Pnt& at) const {
    Target t;
    t.body = body;
    t.at = at;
    if (mode_ == PickMode::Bodies) return t;
    if (mode_ == PickMode::Points) { if (s.ShapeType() != TopAbs_VERTEX) return {}; t.shapes = {s}; return t; }
    const bool edge = s.ShapeType() == TopAbs_EDGE, face = s.ShapeType() == TopAbs_FACE;
    if (!edge && !face) return {};
    if (mode_ == PickMode::Edges) { if (!edge) return {}; t.shapes = {s}; return t; }
    if (mode_ == PickMode::Faces) { if (!face) return {}; t.shapes = {s}; return t; }
    const auto map = partMap(body);
    const auto outline = [&](const TopoDS_Shape& e) { t.shapes = map->outline(e, ways()); return t.shapes.empty() ? std::nullopt : std::optional(t); };
    if (mode_ == PickMode::Outlines) return outline(edge ? s : map->nearestEdge(s, at));
    t.shapes = map->hole(s);
    if (mode_ == PickMode::Holes) return t.shapes.empty() ? std::nullopt : std::optional(t);
    // Auto: a face, or the whole hole it is in. Edges are only taken by those who can use them.
    if (face) { if (t.shapes.empty()) t.shapes = {s}; return t; }
    if (for_ == PickFor::Outlines) return outline(s);
    if (for_ == PickFor::Holes && !t.shapes.empty()) return t;
    if (for_ != PickFor::Anything) return {};
    if (!t.shapes.empty()) return t; // the edge of a hole is easier to hit than its wall
    t.shapes = {s};
    return t;
}
std::vector<Target> Viewer::underPixel(QPoint p, std::size_t want) {
    std::vector<Target> out, behind;
    if (overCube_) context_->ClearDetected(false);
    overCube_ = false;
    context_->SetAutomaticHilight(false); // what is shown before the click is more than the one face that was hit
    context_->MoveTo(p.x(), p.y(), view_, false);
    context_->SetAutomaticHilight(true);
    const auto s = context_->MainSelector();
    if (s->NbPicked() > 0 && s->Picked(1)->IsSameSelectable(cube_)) {
        context_->ClearDetected(false);
        context_->MoveTo(p.x(), p.y(), view_, false);
        overCube_ = true;
        return out;
    }
    const auto add = [](std::vector<Target>& to, Target t) { if (std::ranges::find(to, t) == to.end()) to.push_back(std::move(t)); };
    for (int i = 1; i <= s->NbPicked(); ++i) if (const auto g = geoIndex_.find(s->Picked(i)->Selectable().get()); g != geoIndex_.end()) {
        Target t;
        t.geometry = g->second;
        t.at = s->PickedPoint(i);
        t.elsewhere = elsewhere_.contains(t.geometry);
        add(t.elsewhere ? behind : out, std::move(t));
    }
    const std::size_t drawn = out.size();
    if (!measuring_) for (int i = 1; i <= s->NbPicked() && out.size() < want; ++i) {
        const Handle(StdSelect_BRepOwner) owner = Handle(StdSelect_BRepOwner)::DownCast(s->Picked(i));
        if (owner.IsNull() || !owner->HasShape()) continue;
        const auto b = bodyIndex_.find(owner->Selectable().get());
        if (b == bodyIndex_.end()) continue;
        if (auto t = unit(b->second, owner->Shape(), s->PickedPoint(i))) add(out, std::move(*t));
    }
    // Geometry is drawn on top of the models, so it is picked before them; not when an edge or a point is wanted.
    if (drawn && drawn < out.size() && (mode_ == PickMode::Edges || mode_ == PickMode::Points)) std::ranges::rotate(out, out.begin() + static_cast<std::ptrdiff_t>(drawn));
    out.insert(out.end(), behind.begin(), behind.end());
    if (out.size() > want) out.resize(want);
    return out;
}
std::vector<Target> Viewer::under(QPoint p) { return underPixel(pixel(QPointF(p)), kUnder); }

// ---- Before the click ------------------------------------------------------------------------
void Viewer::showHover(const std::vector<Target>& what, bool through) {
    if (what == hoverShown_) return;
    clear(hoverObjects_);
    hoverShown_ = what;
    const Quantity_Color cyan = rgb(0, 200, 235), light = rgb(190, 245, 255);
    cad::Pieces faces, lines, points;
    for (const Target& t : what) {
        if (t.geometry) { if (const auto g = geoShape_.find(t.geometry); g != geoShape_.end()) (g->second.ShapeType() == TopAbs_VERTEX ? points : lines).push_back(g->second); continue; }
        const auto b = bodies_.find(t.body);
        if (b == bodies_.end()) continue;
        if (t.shapes.empty()) faces.push_back(b->second.shape);
        for (const TopoDS_Shape& s : t.shapes) (s.ShapeType() == TopAbs_VERTEX ? points : s.ShapeType() == TopAbs_EDGE ? lines : faces).push_back(s);
    }
    const auto draw = [&](const cad::Pieces& all, int mode, bool over, float see) {
        if (all.empty()) return;
        Handle(AIS_Shape) a = new AIS_Shape(together(all));
        a->SetColor(cyan);
        if (mode == AIS_Shaded) {
            a->Attributes()->SetFaceBoundaryDraw(true);
            a->Attributes()->SetFaceBoundaryAspect(new Prs3d_LineAspect(light, Aspect_TOL_SOLID, 2.0));
            if (see > 0) a->SetTransparency(see);
            a->SetPolygonOffsets(Aspect_POM_Fill, 0.5f, 0.5f); // in front of the same face of the model, and behind its own edges
        } else { a->SetColor(cyan); a->SetWidth(4.0); }
        a->Attributes()->SetPointAspect(new Prs3d_PointAspect(Aspect_TOM_BALL, cyan, 3.5));
        a->SetZLayer(over ? Graphic3d_ZLayerId_Topmost : Graphic3d_ZLayerId_Top);
        if (mode != AIS_Shaded) a->SetInfiniteState(true); // not part of "show all"; Open CASCADE never shades what is infinite
        context_->Display(a, mode, -1, false);
        hoverObjects_.push_back(a);
    };
    if (through) draw(faces, AIS_Shaded, true, 0.45f);
    else draw(faces, AIS_Shaded, false, 0.45f); // the selection is seen under it
    draw(lines, AIS_WireFrame, through, 0);
    draw(points, AIS_WireFrame, true, 0);
}
void Viewer::dropHover() {
    rest_.stop();
    const bool had = !hover_.empty() || !hoverShown_.empty() || !hoverLabel_.empty();
    hover_.clear();
    turn_ = 0;
    hoverText_.clear();
    hoverShown_.clear();
    clear(hoverObjects_);
    clear(hoverLabel_);
    if (had) emit hoveredFor(false);
}
void Viewer::hover(QPoint p) {
    auto now = underPixel(p, kUnder);
    hoverAt_ = p;
    if (now.empty()) { dropHover(); if (isVisible()) view_->RedrawImmediate(); return; }
    const bool same = now == hover_;
    if (!same) { hover_ = std::move(now); turn_ = 0; } else for (std::size_t i = 0; i < now.size(); ++i) hover_[i].at = now[i].at;
    const Target& t = hover_[turn_];
    if (!same || hoverShown_.empty()) {
        showHover({t}, turn_ > 0);
        hoverText_ = nameOf ? nameOf(t) : QString();
        emit hoveredFor(false);
        rest_.start(180);
    }
    clear(hoverLabel_);
    if (!hoverText_.isEmpty()) {
        // Beside the mouse, on a patch of background so that it can be read on any surface.
        const auto cam = view_->Camera();
        const gp_Dir up = cam->Up(), right = cam->Direction().Crossed(up);
        int w = 0, h = 0;
        view_->Window()->Size(w, h);
        const bool left = p.x() > w * 6 / 10; // there may not be room for it to the right
        const auto o = Handle(AIS_TextLabel)::DownCast(label(hoverText_, t.at.Translated(gp_Vec(right) * pixels(left ? -18 : 18) + gp_Vec(up) * pixels(14)), t.elsewhere ? rgb(170, 185, 200) : rgb(255, 240, 150), 16));
        o->SetDisplayType(Aspect_TODT_SUBTITLE);
        o->SetHJustification(left ? Graphic3d_HTA_RIGHT : Graphic3d_HTA_LEFT);
        o->SetColorSubTitle(rgb(theme().sky.red(), theme().sky.green(), theme().sky.blue()));
        context_->Redisplay(o, false);
        hoverLabel_.push_back(o);
    }
    if (isVisible() && !window()->isMinimized()) view_->RedrawImmediate();
}
bool Viewer::nextUnder(bool back) {
    if (hover_.size() < 2) return false;
    turn_ = (turn_ + (back ? hover_.size() - 1 : 1)) % hover_.size();
    const Target t = hover_[turn_];
    showHover({t}, true);
    hoverText_ = nameOf ? nameOf(t) : QString();
    hover(hoverAt_);
    emit hoveredFor(true);
    return true;
}
void Viewer::highlight(const std::vector<Target>& what, bool through) {
    if (what.empty()) dropHover(); else showHover(what, through);
    redraw();
}

// ---- The click ---------------------------------------------------------------------------------
Handle(SelectMgr_EntityOwner) Viewer::ownerOf(Uid uid, const TopoDS_Shape& s) {
    const auto b = bodies_.find(uid);
    if (b == bodies_.end()) return {};
    const Object& o = b->second.object;
    const int mode = AIS_Shape::SelectionMode(s.ShapeType());
    Owners& known = b->second.owners[mode];
    if (known.owner.empty()) {
        if (!o->HasSelection(mode)) { context_->Activate(o, mode); activate(o); } // Open CASCADE makes them the first time
        if (!o->HasSelection(mode)) return {};
        for (const Handle(SelectMgr_SensitiveEntity)& e : o->Selection(mode)->Entities()) {
            const Handle(StdSelect_BRepOwner) k = Handle(StdSelect_BRepOwner)::DownCast(e->BaseSensitive()->OwnerId());
            if (k.IsNull() || !k->HasShape() || known.number.IsBound(k->Shape())) continue;
            known.number.Bind(k->Shape(), static_cast<int>(known.owner.size()));
            known.owner.push_back(k);
        }
    }
    const int* n = known.number.Seek(s);
    return n ? known.owner[static_cast<std::size_t>(*n)] : Handle(SelectMgr_EntityOwner){};
}
bool Viewer::isChosen(const Target& t) {
    if (t.geometry) return std::ranges::find(picked_, t.geometry) != picked_.end();
    const auto b = bodies_.find(t.body);
    if (b == bodies_.end()) return false;
    if (t.shapes.empty()) return context_->IsSelected(b->second.object);
    return std::ranges::all_of(t.shapes, [&](const TopoDS_Shape& s) { const auto o = ownerOf(t.body, s); return !o.IsNull() && context_->IsSelected(o); });
}
void Viewer::choose(const std::vector<Target>& what, Choose how) {
    if (how == Choose::Replace) {
        picked_.clear();
        if (!dimPicked_.empty()) { dimPicked_.clear(); colourDimensions(); }
        context_->ClearSelected(false);
    }
    for (const Target& t : what) {
        if (t.elsewhere) continue;
        const bool on = how == Choose::Toggle ? !isChosen(t) : how != Choose::Remove;
        if (t.geometry) {
            for (const auto& o : geometry_) if (const auto g = geoIndex_.find(o.get()); g != geoIndex_.end() && g->second == t.geometry && context_->IsSelected(o) != on) context_->AddOrRemoveSelected(o, false);
            if (!on) std::erase(picked_, t.geometry); else if (std::ranges::find(picked_, t.geometry) == picked_.end()) picked_.push_back(t.geometry);
            continue;
        }
        const auto b = bodies_.find(t.body);
        if (b == bodies_.end()) continue;
        const Object& o = b->second.object;
        const auto whole = [&](bool to) {
            if (context_->IsSelected(o) == to) return;
            context_->Activate(o, 0);
            context_->AddOrRemoveSelected(o, false);
            activate(o);
        };
        // A model is selected as a whole or in pieces.
        if (t.shapes.empty()) {
            if (on) for (const auto& [mode, known] : b->second.owners) for (const auto& k : known.owner) if (context_->IsSelected(k)) context_->AddOrRemoveSelected(k, false);
            whole(on);
            continue;
        }
        if (on) whole(false);
        for (const TopoDS_Shape& s : t.shapes) if (const auto k = ownerOf(t.body, s); !k.IsNull() && context_->IsSelected(k) != on) context_->AddOrRemoveSelected(k, false);
    }
    showChosen();
    redraw();
    emit selectionChanged();
}
void Viewer::showChosen() {
    clear(chosenEdges_);
    if (simulating_) return;
    cad::Pieces all;
    const Selection now = selection();
    for (const TopoDS_Shape& s : now.shapes) if (s.ShapeType() == TopAbs_FACE || s.ShapeType() == TopAbs_EDGE) all.push_back(s);
    if (all.empty() || all.size() > 600) return;
    Handle(AIS_Shape) a = new AIS_Shape(together(all));
    a->SetColor(rgb(255, 150, 230));
    a->SetWidth(1.5);
    a->SetZLayer(Graphic3d_ZLayerId_Topmost);
    a->SetInfiniteState(true);
    context_->Display(a, AIS_WireFrame, -1, false);
    chosenEdges_.push_back(a);
    // The faces are tinted too, but only where they are seen.
    cad::Pieces faces;
    std::ranges::copy_if(all, std::back_inserter(faces), [](const TopoDS_Shape& s) { return s.ShapeType() == TopAbs_FACE; });
    if (faces.empty()) return;
    Handle(AIS_Shape) f = new AIS_Shape(together(faces));
    f->SetColor(rgb(255, 90, 215));
    f->SetTransparency(0.55f);
    f->SetPolygonOffsets(Aspect_POM_Fill, 0.5f, 0.5f);
    context_->Display(f, AIS_Shaded, -1, false);
    chosenEdges_.push_back(f);
}
// Twice takes what belongs together with it, and three times the whole model.
void Viewer::widen(QPoint p, bool add, bool whole) {
    const auto all = underPixel(p, kUnder);
    if (all.empty()) return;
    Target t = all[turn_ < all.size() ? turn_ : 0];
    if (t.geometry) { if (!whole) { if (t.elsewhere) emit elsewhereClicked(t.geometry, true); else emit featureDoubleClicked(t.geometry); } return; }
    if (mode_ == PickMode::Bodies) { if (!whole) emit bodyDoubleClicked(t.body); return; }
    if (whole) t.shapes.clear();
    else if (const auto map = partMap(t.body)) {
        auto groups = map->around(t.shapes, ways());
        if (groups.empty()) t.shapes.clear(); else t.shapes = std::move(groups.front().shapes);
        widenedAt_ = p;
    }
    choose({t}, !add ? Choose::Replace : wasChosen_ && !whole ? Choose::Remove : Choose::Add);
    if (!whole) widened_.start(); // from when it is shown, so that a large model does not use up the time for the third click
}
// Open CASCADE counts a round face as inside when only a part of it is.
bool Viewer::allInside(const TopoDS_Shape& s, const QRect& box) const {
    const auto in = [&](const gp_Pnt& p) { return box.contains(pixel(p)); };
    bool faces = false;
    for (TopExp_Explorer e(s, TopAbs_FACE); e.More(); e.Next()) {
        faces = true;
        TopLoc_Location at;
        const Handle(Poly_Triangulation)& t = BRep_Tool::Triangulation(TopoDS::Face(e.Current()), at);
        if (!t.IsNull()) for (int i = 1; i <= t->NbNodes(); ++i) if (!in(t->Node(i).Transformed(at.Transformation()))) return false;
    }
    if (!faces) for (TopExp_Explorer e(s, TopAbs_EDGE); e.More(); e.Next()) {
        if (BRep_Tool::Degenerated(TopoDS::Edge(e.Current()))) continue;
        const BRepAdaptor_Curve c(TopoDS::Edge(e.Current()));
        for (int i = 0; i <= 24; ++i) if (!in(c.Value(c.FirstParameter() + (c.LastParameter() - c.FirstParameter()) * i / 24))) return false;
    }
    return true;
}
// Drawn to the right it takes what is all inside, and to the left also what it touches.
void Viewer::chooseInside(QPoint a, QPoint b, bool add) {
    const bool touching = b.x() < a.x();
    std::vector<Target> all;
    const Selection before = add ? selection() : Selection{};
    const TopAbs_ShapeEnum type = mode_ == PickMode::Edges || mode_ == PickMode::Outlines ? TopAbs_EDGE : mode_ == PickMode::Points ? TopAbs_VERTEX : mode_ == PickMode::Bodies ? TopAbs_SHAPE : TopAbs_FACE;
    for (const auto& [uid, k] : bodies_) if (context_->IsDisplayed(k.object)) { context_->Deactivate(k.object); context_->Activate(k.object, AIS_Shape::SelectionMode(type)); }
    context_->MainSelector()->AllowOverlapDetection(touching);
    context_->SelectRectangle(Graphic3d_Vec2i(std::min(a.x(), b.x()), std::min(a.y(), b.y())), Graphic3d_Vec2i(std::max(a.x(), b.x()), std::max(a.y(), b.y())), view_, AIS_SelectionScheme_Replace);
    context_->MainSelector()->AllowOverlapDetection(false);
    const QRect box = QRect(a, b).normalized().adjusted(-1, -1, 1, 1);
    for (context_->InitSelected(); context_->MoreSelected(); context_->NextSelected()) {
        const auto o = context_->SelectedInteractive();
        Target t;
        if (const auto g = geoIndex_.find(o.get()); g != geoIndex_.end()) { t.geometry = g->second; t.elsewhere = elsewhere_.contains(t.geometry); }
        else if (const auto m = bodyIndex_.find(o.get()); m != bodyIndex_.end()) {
            t.body = m->second;
            if (type != TopAbs_SHAPE && context_->HasSelectedShape()) t.shapes = {context_->SelectedShape()};
            if (type == TopAbs_FACE && mode_ != PickMode::Faces) { // whole holes, and nothing else when that is what is wanted
                auto hole = partMap(t.body)->hole(t.shapes[0]);
                if (!hole.empty()) t.shapes = std::move(hole);
                else if (mode_ == PickMode::Holes || for_ == PickFor::Holes) continue;
            }
            if (!touching && !std::ranges::all_of(t.shapes, [&](const TopoDS_Shape& s) { return allInside(s, box); })) continue;
        } else continue;
        if (!t.elsewhere) all.push_back(std::move(t));
    }
    context_->ClearSelected(false);
    for (const auto& [uid, k] : bodies_) if (context_->IsDisplayed(k.object)) activate(k.object);
    std::vector<Target> old;
    for (const int id : before.geometry) { Target t; t.geometry = id; old.push_back(std::move(t)); }
    for (std::size_t i = 0; i < before.shapes.size(); ++i) { Target t; t.body = before.owner[i]; if (before.shapes[i].ShapeType() >= TopAbs_FACE) t.shapes = {before.shapes[i]}; old.push_back(std::move(t)); }
    all.insert(all.begin(), old.begin(), old.end());
    const auto dims = dimPicked_;
    choose(all, Choose::Replace);
    if (add && !dims.empty()) { dimPicked_ = dims; colourDimensions(); redraw(); emit selectionChanged(); }
}
