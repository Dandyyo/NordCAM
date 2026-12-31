#include "pick_ui.hpp"
#include "core/offset.hpp"
#include "icons.hpp"
#include "theme.hpp"
#include "units.hpp"
#include <QActionGroup>
#include <QApplication>
#include <QCoreApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <algorithm>
#include <cmath>
#include <numbers>

using namespace nc;
using cad::Form;

namespace {
struct Text { Q_DECLARE_TR_FUNCTIONS(Pick) };
const QString kDeg = QStringLiteral("°"), kDia = QStringLiteral("⌀");
QString signedLen(double v) { return len(std::abs(v) < 5e-4 ? 0.0 : v); }
// As its own spindle sees it.
gp_Pnt seen(const gp_Pnt& p, const State& s, bool second) { return second ? gp_Pnt(p.X(), -p.Y(), s.secondZ - p.Z()) : p; }
gp_Dir seen(const gp_Dir& d, bool second) { return second ? gp_Dir(d.X(), -d.Y(), -d.Z()) : d; }
QString turned(double x, double y) { const double a = std::atan2(y, x) * 180 / std::numbers::pi; return num(a < -1e-6 ? a + 360 : std::abs(a), 2); }
bool turns(const State& s) { return !s.machine || s.machine->turns(); }
} // namespace

QString pickName(const cad::What& w, const State& s, bool second) {
    const gp_Pnt at = seen(w.at, s, second);
    const gp_Dir way = seen(w.way, second);
    const auto dia = [&] { return kDia + len(w.diameter.value_or(0)); };
    const auto length = [&] { return len(w.length.value_or(0)); };
    switch (w.form) {
    case Form::Flat:
        if (way.Z() > 0.99999) return Text::tr("Flat face Z %1").arg(signedLen(at.Z()));
        if (way.Z() < -0.99999) return Text::tr("Flat face Z %1, seen from the back").arg(signedLen(at.Z()));
        if (std::abs(way.Z()) < 1e-4) {
            const double out = at.X() * way.X() + at.Y() * way.Y();
            if (turns(s) && out < -5e-4) return Text::tr("Inner wall, C%1, %2 from the centre line").arg(turned(-way.X(), -way.Y()) + kDeg, signedLen(-out)); // told by where it is, not by the way it looks
            if (turns(s)) return Text::tr("Flat side, C%1, %2 from the centre line").arg(turned(way.X(), way.Y()) + kDeg, signedLen(out));
            if (std::abs(way.X()) > 0.99999) return Text::tr("Flat side X %1").arg(signedLen(at.X()));
            if (std::abs(way.Y()) > 0.99999) return Text::tr("Flat side Y %1").arg(signedLen(at.Y()));
            return Text::tr("Flat side at %1").arg(turned(way.X(), way.Y()) + kDeg);
        }
        return Text::tr("Flat face, leans %1").arg(num(std::acos(way.Z()) * 180 / std::numbers::pi, 2) + kDeg);
    case Form::Hole: return w.through ? Text::tr("Hole %1, through, %2 long").arg(dia(), length()) : Text::tr("Hole %1, %2 deep").arg(dia(), length());
    case Form::Round: return w.inside ? Text::tr("Inside %1, %2 long").arg(dia(), length()) : Text::tr("Outside %1, %2 long").arg(dia(), length());
    case Form::Cone: return Text::tr("Cone %1, %2 long").arg(num(w.angle.value_or(0), 2) + kDeg, length());
    case Form::Fillet: return w.inside ? Text::tr("Inside radius R%1").arg(len(w.radius.value_or(0))) : Text::tr("Outside radius R%1").arg(len(w.radius.value_or(0)));
    case Form::Ball: return Text::tr("Ball R%1").arg(len(w.radius.value_or(0)));
    case Form::Free: return Text::tr("Free-form face");
    case Form::Line: return Text::tr("Edge, %1 long").arg(length());
    case Form::Circle: return Text::tr("Circle %1").arg(dia());
    case Form::Arc: return Text::tr("Arc R%1").arg(len(w.radius.value_or(0)));
    case Form::Curve: return Text::tr("Curve, %1 long").arg(length());
    case Form::Outline: return (w.closed ? Text::tr("Outline, %1 edges, %2 long") : Text::tr("Open outline, %1 edges, %2 long")).arg(w.count).arg(length());
    case Form::Corner: return QStringLiteral("X %1   Y %2   Z %3").arg(signedLen(at.X()), signedLen(at.Y()), signedLen(at.Z()));
    case Form::Model: break;
    }
    return Text::tr("Whole model");
}
QString pickPlace(const cad::What& w, const State& s, bool second) {
    const gp_Pnt at = seen(w.at, s, second);
    const gp_Dir way = seen(w.way, second);
    if (w.form == Form::Hole && turns(s) && std::abs(way.Z()) < 1e-3) return QStringLiteral("Z %1   C%2").arg(signedLen(at.Z()), turned(way.X(), way.Y()) + kDeg);
    return QStringLiteral("X %1   Y %2   Z %3").arg(signedLen(at.X()), signedLen(at.Y()), signedLen(at.Z()));
}
QString pickName(const Target& t, const State& s, const Viewer& v) {
    if (t.geometry) {
        const Element* e = s.sketch.find(t.geometry);
        if (!e) return {};
        if (t.elsewhere) return Text::tr("In workgroup %1. Double-click to work there").arg(e->group);
        if (e->kind == Kind::Point) return v.coordinates ? v.coordinates(e->p) : QString();
        const Profile p = s.sketch.segments(e->id);
        if (e->kind == Kind::Circle) return p.size() == 1 && distance(p[0].a, p[0].b) > 1e-6 ? Text::tr("Arc R%1").arg(len(e->radius)) : Text::tr("Circle %1").arg(kDia + len(2 * e->radius));
        if (e->kind == Kind::Line) return p.empty() ? Text::tr("Line, not connected") : Text::tr("Line, %1 long").arg(len(lengthOf(p)));
        return Text::tr("Curve, %1 long").arg(len(lengthOf(p)));
    }
    const Body* b = s.body(t.body);
    if (!b) return {};
    if (t.shapes.empty()) return b->name;
    const auto map = v.partMap(t.body);
    return map ? pickName(map->what(t.shapes), s, b->second) : QString();
}
QString groupName(const cad::Group& g) {
    using enum cad::Together;
    switch (g.how) {
    case LikeHoles: return Text::tr("%1 holes like this").arg(g.count);
    case SameDiameter: return Text::tr("%1 holes with this diameter, at any depth").arg(g.count);
    case Outline: return Text::tr("The whole outline, %1 edges").arg(g.count);
    case Chain: return Text::tr("%1 edges that run into each other").arg(g.count);
    case Smooth: return Text::tr("%1 faces that run into each other").arg(g.count);
    case Pocket: return Text::tr("Floor and walls, %1 faces").arg(g.count);
    case Level: return Text::tr("%1 faces at this height").arg(g.count);
    case SameRadius: return Text::tr("%1 faces with this radius").arg(g.count);
    }
    return {};
}
QString selectionText(const Viewer::Selection& sel, const State& s, const Viewer& v) {
    QStringList out;
    for (const Uid u : sel.bodies) {
        const Body* b = s.body(u);
        const auto map = v.partMap(u);
        if (!b || !map) continue;
        cad::Pieces faces, edges, points;
        bool whole = false;
        for (std::size_t i = 0; i < sel.shapes.size(); ++i) if (sel.owner[i] == u) switch (sel.shapes[i].ShapeType()) {
            case TopAbs_FACE: faces.push_back(sel.shapes[i]); break;
            case TopAbs_EDGE: edges.push_back(sel.shapes[i]); break;
            case TopAbs_VERTEX: points.push_back(sel.shapes[i]); break;
            default: whole = true;
        }
        if (whole) { out << Text::tr("Model: %1").arg(b->name); continue; }
        // Holes are counted by diameter, and a single face or hole is told all about.
        TopTools_IndexedMapOfShape counted;
        std::vector<std::pair<double, int>> holes;
        int rest = 0;
        cad::Pieces last;
        for (const TopoDS_Shape& f : faces) {
            if (counted.Contains(f)) continue;
            const cad::Pieces hole = map->hole(f);
            last = hole.empty() ? cad::Pieces{f} : hole;
            for (const TopoDS_Shape& p : last) counted.Add(p);
            if (hole.empty()) { ++rest; continue; }
            const double wide = map->holeDiameter(f);
            const auto same = std::ranges::find_if(holes, [&](const auto& h) { return std::abs(h.first - wide) < 1e-3; });
            if (same == holes.end()) holes.emplace_back(wide, 1); else ++same->second;
        }
        int count = rest;
        for (const auto& h : holes) count += h.second;
        if (count == 1) out << pickName(map->what(last), s, b->second);
        else {
            for (const auto& [wide, n] : holes) out << (n == 1 ? Text::tr("1 hole %1") : Text::tr("%2 holes %1").arg(QStringLiteral("%1"), QString::number(n))).arg(kDia + len(wide));
            if (rest) out << (rest == 1 ? Text::tr("1 face") : Text::tr("%1 faces").arg(rest));
        }
        if (!edges.empty()) {
            const cad::What w = map->what(edges);
            out << (edges.size() == 1 || (w.closed && w.loops == 1) ? pickName(w, s, b->second) : w.closed ? Text::tr("%1 outlines").arg(w.loops) : Text::tr("%1 edges").arg(edges.size()));
        }
        if (!points.empty()) out << (points.size() == 1 ? pickName(map->what(points), s, b->second) : Text::tr("%1 points").arg(points.size()));
    }
    if (sel.geometry.size() == 1) { Target t; t.geometry = sel.geometry[0]; out << pickName(t, s, v); }
    else if (!sel.geometry.empty()) out << Text::tr("%1 elements of geometry").arg(sel.geometry.size());
    if (!sel.dimensions.empty()) out << (sel.dimensions.size() == 1 ? Text::tr("1 dimension") : Text::tr("%1 dimensions").arg(sel.dimensions.size()));
    return out.join(QStringLiteral("  ·  "));
}

// ---- The bar -----------------------------------------------------------------------------------
PickBar::PickBar(Viewer* viewer, QWidget* parent) : QWidget(parent) {
    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(0);
    auto* bar = new QToolBar;
    bar->setObjectName("pickBar");
    bar->setIconSize({18, 18});
    bar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    bar->setMovable(false);
    auto* one = new QActionGroup(this);
    const auto add = [&](PickMode m, const char* icon, const QString& name, const QString& balloon) {
        QAction* a = bar->addAction(uiIcon(icon), name);
        a->setCheckable(true);
        a->setChecked(m == viewer->pickMode());
        a->setWhatsThis(balloon);
        a->setToolTip(name);
        one->addAction(a);
        modes_[m] = a;
        connect(a, &QAction::triggered, viewer, [viewer, m] { viewer->setPickMode(m); });
    };
    const QString more = " " + tr("Double-click takes what belongs together, and a third click takes the whole model.");
    add(PickMode::Auto, "pick_auto", tr("Auto"), tr("A click takes a face, a whole hole or an edge. It follows the process that waits: whole outlines for milling, holes for drilling, and faces for turning.") + more);
    add(PickMode::Faces, "pick_faces", tr("Faces"), tr("A click takes one face, also inside a hole.") + more);
    add(PickMode::Holes, "pick_holes", tr("Holes"), tr("Only holes can be picked, also through the model. Double-click takes all the holes that are alike."));
    add(PickMode::Outlines, "pick_outlines", tr("Outlines"), tr("A click takes all the edges round a pocket, an island or a face. Point near the outline you want."));
    add(PickMode::Edges, "pick_edges", tr("Edges"), tr("A click takes one edge. Double-click takes the whole outline."));
    add(PickMode::Points, "pick_points", tr("Points"), tr("A click takes a corner of the model."));
    add(PickMode::Bodies, "pick_bodies", tr("Models"), tr("A click takes the whole model. Double-click puts it in the bag."));
    bar->addSeparator();
    adding_ = bar->addAction(uiIcon("plus"), tr("Add"));
    adding_->setCheckable(true);
    adding_->setToolTip(tr("Add"));
    adding_->setWhatsThis(tr("While it is pressed in, every click adds to the selection, or takes away what is selected already. It is the same as holding Ctrl."));
    connect(adding_, &QAction::toggled, viewer, &Viewer::setAdding);
    QAction* list = bar->addAction(uiIcon("find"), tr("On the model…"));
    list->setObjectName("partList");
    list->setToolTip(tr("On the model"));
    list->setWhatsThis(tr("A list of all the holes, flat faces, diameters and radii of the model. Click a line to select them."));
    connect(list, &QAction::triggered, this, &PickBar::listWanted);
    row->addWidget(bar, 1);
    text_ = new QLabel;
    text_->setObjectName("picked");
    text_->setTextFormat(Qt::PlainText);
    text_->setContentsMargins(8, 0, 4, 0);
    text_->setMinimumWidth(0);
    row->addWidget(text_);
    none_ = iconButton(uiIcon("close"), tr("Select nothing"), tr("Forgets the selection. Esc in the workspace does the same."), 14);
    none_->setObjectName("selectNothing");
    none_->hide();
    connect(none_, &QToolButton::clicked, viewer, &Viewer::clearSelection);
    row->addWidget(none_);
    connect(viewer, &Viewer::pickModeChanged, this, [this](PickMode m) { modes_.at(m)->setChecked(true); });
    bar->setMinimumWidth(120); // the rest goes in its own menu when the window is narrow
}
void PickBar::setText(const QString& t) {
    text_->setText(t.size() > 70 ? t.left(68) + QStringLiteral("…") : t);
    text_->setToolTip(t);
    none_->setVisible(!t.isEmpty());
}

// ---- The list ----------------------------------------------------------------------------------
PartList::PartList(Document& doc, Viewer* viewer, QWidget* owner) : Palette(tr("On the model"), owner, true), doc_(doc), viewer_(viewer) {
    place({196, 150});
    tree_ = new QTreeWidget;
    tree_->setObjectName("partTree");
    tree_->setHeaderLabels({tr("What"), tr("Count")});
    tree_->header()->setStretchLastSection(false);
    tree_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    tree_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    tree_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    tree_->setMouseTracking(true);
    tree_->setMinimumSize(330, 380);
    tree_->viewport()->installEventFilter(this);
    setBalloon(tree_, tr("<b>On the model</b><br>What the models have, sorted by size. Hold the mouse over a line to see where it is, also behind the model. Click to select, with Ctrl for more. Open a line to choose one at a time."));
    body()->addWidget(tree_, 1);
    connect(tree_, &QTreeWidget::itemEntered, this, [this](QTreeWidgetItem* i) { viewer_->highlight(of(i)); });
    connect(tree_, &QTreeWidget::itemSelectionChanged, this, [this] {
        std::vector<Target> all;
        for (const QTreeWidgetItem* i : tree_->selectedItems()) for (Target& t : of(i)) all.push_back(std::move(t));
        choosing_ = true;
        viewer_->choose(all, Choose::Replace);
        choosing_ = false;
    });
    connect(viewer_, &Viewer::selectionChanged, this, [this] { if (choosing_ || tree_->selectedItems().isEmpty()) return; const QSignalBlocker quiet(tree_); tree_->clearSelection(); });
    connect(&doc_, &Document::changed, this, [this] { if (isVisible()) refresh(); });
    connect(this, &Palette::visibilityChanged, this, [this](bool on) { if (on) refresh(); else viewer_->highlight({}); });
}
bool PartList::eventFilter(QObject* o, QEvent* e) {
    if (o == tree_->viewport() && e->type() == QEvent::Leave) viewer_->highlight({});
    return Palette::eventFilter(o, e);
}
std::vector<Target> PartList::of(const QTreeWidgetItem* i) const {
    const int n = i->data(0, Qt::UserRole).toInt();
    if (n > 0) return rows_[static_cast<std::size_t>(n - 1)];
    std::vector<Target> all; // a heading stands for all its lines
    for (int k = 0; k < i->childCount(); ++k) for (Target& t : of(i->child(k))) all.push_back(std::move(t));
    return all;
}
void PartList::refresh() {
    const State& s = doc_.state();
    std::vector<TopoDS_Shape> now;
    for (const Body& b : s.bodies) if (viewer_->partMap(b.uid)) now.push_back(b.shape);
    if (std::ranges::equal(now, shown_, [](const TopoDS_Shape& a, const TopoDS_Shape& b) { return a.IsEqual(b); }) && tree_->topLevelItemCount() > 0) return;
    shown_ = now;
    const QSignalBlocker quiet(tree_);
    tree_->clear();
    rows_.clear();
    const auto line = [](QTreeWidgetItem* parent, const QString& a, const QString& b) { auto* i = new QTreeWidgetItem(parent, {a, b}); i->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter); return i; };
    constexpr std::size_t kMost = 400;
    for (const Body& b : s.bodies) {
        const auto map = viewer_->partMap(b.uid);
        if (!map) continue;
        QTreeWidgetItem* top = tree_->invisibleRootItem();
        if (now.size() > 1) { top = line(top, b.name, {}); top->setExpanded(true); }
        std::map<int, QTreeWidgetItem*> parts;
        std::size_t lines = 0;
        for (const cad::PartMap::Found& f : map->found()) {
            const Form form = f.what.form;
            const int part = form == Form::Hole ? 0 : form == Form::Flat ? 1 : form == Form::Round || form == Form::Cone ? 2 : form == Form::Free ? 4 : 3;
            QTreeWidgetItem*& heading = parts[part];
            if (!heading) {
                heading = line(top, QStringList{tr("Holes"), tr("Flat faces"), tr("Diameters and cones"), tr("Radii"), tr("Free-form faces")}[part], {});
                QFont bold = heading->font(0);
                bold.setBold(true);
                heading->setFont(0, bold);
                heading->setExpanded(part < 3);
            }
            if (++lines > kMost) continue;
            // Several lengths can have the same diameter.
            cad::What w = f.what;
            const bool holes = form == Form::Hole;
            QString name = pickName(w, s, b.second);
            if (f.each.size() > 1 && !holes && w.length && name.contains(',')) name = name.left(name.lastIndexOf(','));
            const auto row = [&](QTreeWidgetItem* i, std::vector<Target> what) { rows_.push_back(std::move(what)); i->setData(0, Qt::UserRole, static_cast<int>(rows_.size())); };
            std::vector<Target> all;
            for (const cad::Pieces& p : f.each) all.push_back({b.uid, p});
            auto* i = line(heading, name, QString::number(f.each.size()));
            row(i, all);
            if (all.size() > 1 && all.size() <= 100) for (const Target& t : all) row(line(i, pickPlace(map->what(t.shapes), s, b.second), {}), {t});
        }
    }
    if (tree_->topLevelItemCount() == 0) { auto* i = line(tree_->invisibleRootItem(), tr("There is no model in the workspace."), {}); i->setFlags(Qt::ItemIsEnabled); }
}

// ---- The menu ----------------------------------------------------------------------------------
void addPickMenus(QMenu& m, Viewer* viewer, const State& s) {
    const auto show = [&](QMenu* menu) {
        QObject::connect(menu, &QMenu::hovered, viewer, [viewer](QAction* a) { if (const auto t = a->data(); t.canConvert<Target>()) viewer->highlight({t.value<Target>()}); });
        QObject::connect(menu, &QMenu::aboutToHide, viewer, [viewer] { viewer->highlight({}); });
    };
    const auto line = [&](QMenu* menu, const QString& name, const Target& t, Choose how) {
        QAction* a = menu->addAction(QString(name).replace('&', "&&"));
        a->setData(QVariant::fromValue(t));
        QObject::connect(a, &QAction::triggered, viewer, [viewer, t, how] { viewer->choose({t}, how); });
    };
    const auto& here = viewer->rightClicked();
    bool any = false;
    if (here.size() > 1) {
        auto* menu = m.addMenu(uiIcon("pick_auto"), Text::tr("Under the mouse"));
        menu->setObjectName("underMouse");
        for (const Target& t : here) if (const QString name = pickName(t, s, *viewer); !name.isEmpty() && !t.elsewhere) line(menu, name, t, Choose::Replace);
        show(menu);
        any = true;
    }
    // What belongs together with the thing that was clicked, or else with what was selected first.
    const auto sel = viewer->selection();
    Target from;
    for (const Target& t : here) if (t.body && !t.shapes.empty()) { const auto in = [&](const TopoDS_Shape& p) { return std::ranges::any_of(sel.shapes, [&](const TopoDS_Shape& o) { return o.IsSame(p); }); }; if (std::ranges::all_of(t.shapes, in)) { from = t; break; } }
    if (!from.body) for (std::size_t i = 0; i < sel.shapes.size(); ++i) if (sel.shapes[i].ShapeType() >= TopAbs_FACE && sel.shapes[i].ShapeType() < TopAbs_VERTEX) { from.body = sel.owner[i]; from.shapes = {sel.shapes[i]}; break; }
    if (const auto map = from.body ? viewer->partMap(from.body) : nullptr) {
        if (const auto hole = map->hole(from.shapes[0]); !hole.empty() && from.shapes[0].ShapeType() == TopAbs_FACE) from.shapes = hole;
        auto* menu = m.addMenu(uiIcon("many"), Text::tr("Select with it"));
        menu->setObjectName("selectWith");
        for (const cad::Group& g : map->around(from.shapes, viewer->ways())) line(menu, groupName(g), {from.body, g.shapes}, Choose::Add);
        line(menu, Text::tr("The whole model"), {from.body}, Choose::Replace);
        show(menu);
        any = true;
    }
    if (any) m.addSeparator();
}
