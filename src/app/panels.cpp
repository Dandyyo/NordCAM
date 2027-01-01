#include "panels.hpp"
#include "theme.hpp"
#include "cad/solids.hpp"
#include "icons.hpp"
#include <BRep_Tool.hxx>
#include <QPainter>
#include <QApplication>
#include <QGridLayout>
#include <QHeaderView>
#include <QListWidget>
#include <QMenu>
#include <QTableWidget>
#include <QTreeWidget>
#include <TopoDS.hxx>
#include <algorithm>

using namespace nc;
using F = Field;

namespace {
// For a row in the accent colour, where the usual icons are hard to see.
QIcon white(const QString& name, double strength) {
    QPixmap p = uiIcon(name).pixmap(QSize(48, 48));
    QPainter paint(&p);
    paint.setCompositionMode(QPainter::CompositionMode_SourceIn);
    paint.fillRect(p.rect(), QColor::fromRgbF(1, 1, 1, static_cast<float>(strength)));
    paint.end();
    QIcon out;
    for (const auto state : {QIcon::On, QIcon::Off}) for (const auto mode : {QIcon::Normal, QIcon::Selected, QIcon::Active}) out.addPixmap(p, mode, state);
    return out;
}
constexpr int kNumber = Qt::UserRole; // -1 heading, -2 new item, -3 new category
constexpr int kCategory = Qt::UserRole + 1; // the name behind a heading, or the category of a row
CategoryTree* list(const QStringList& columns, const std::vector<int>& widths) {
    auto* t = new CategoryTree;
    t->setHeaderLabels(columns);
    t->setSelectionMode(QAbstractItemView::ExtendedSelection);
    t->setContextMenuPolicy(Qt::CustomContextMenu);
    t->setRootIsDecorated(false);
    t->setIndentation(12);
    t->setMinimumSize(250, 150);
    t->header()->setStretchLastSection(false);
    for (std::size_t i = 0; i < widths.size(); ++i) { if (widths[i] > 0) { t->header()->setSectionResizeMode(static_cast<int>(i), QHeaderView::Fixed); t->setColumnWidth(static_cast<int>(i), widths[i]); } else t->header()->setSectionResizeMode(static_cast<int>(i), QHeaderView::Stretch); }
    return t;
}
// The two categories that are there from the start follow the language.
QString categoryName(const QString& c) { return c == "Main" ? GroupPanel::tr("Main") : c == "Sub" ? GroupPanel::tr("Sub") : c; }
QTreeWidgetItem* heading(QTreeWidget* t, const QString& name) {
    auto* i = new QTreeWidgetItem(t, {categoryName(name)});
    i->setFirstColumnSpanned(true);
    i->setData(0, kNumber, -1);
    i->setData(0, kCategory, name);
    i->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDropEnabled);
    i->setToolTip(0, GroupPanel::tr("Drag rows here to put them in this category. While it is chosen, new ones are made in it."));
    QFont f = i->font(0);
    f.setBold(true);
    i->setFont(0, f);
    i->setExpanded(true);
    return i;
}
void action(QTreeWidget* t, const QString& text, int code) {
    auto* i = new QTreeWidgetItem(t, {text});
    i->setFirstColumnSpanned(true);
    i->setData(0, kNumber, code);
    i->setFlags(Qt::ItemIsEnabled);
    i->setForeground(0, QPalette().color(QPalette::Link));
}
// A heading in the menus of the command bar.
void section(QMenu* m, const QString& name) {
    if (!m->isEmpty()) m->addSeparator();
    QAction* a = m->addAction(categoryName(name));
    a->setEnabled(false);
    QFont f = a->font();
    f.setBold(true);
    a->setFont(f);
}
QMenu* menuFor(QTreeWidgetItem* i, QMenu& m, const std::function<void(const QString&)>& rename, const std::function<void(const QString&)>& remove) {
    const QString name = i->data(0, kCategory).toString();
    m.addAction(GroupPanel::tr("Rename the category…"), &m, [=] { rename(name); });
    m.addAction(GroupPanel::tr("Remove the category"), &m, [=] { remove(name); })->setToolTip(GroupPanel::tr("What is in it stays, without a category."));
    m.setToolTipsVisible(true);
    return &m;
}
} // namespace

// ---- A list with categories -----------------------------------------------------
CategoryTree::CategoryTree() {
    setDragDropMode(QAbstractItemView::DragDrop);
    setDefaultDropAction(Qt::CopyAction); // the rows are made again from the document, so none is moved by the list itself
}
void CategoryTree::mark(QTreeWidgetItem* i) {
    if (i == marked_) return;
    if (marked_) marked_->setBackground(0, QBrush());
    marked_ = i;
    if (i) i->setBackground(0, theme().soft);
}
QTreeWidgetItem* CategoryTree::headingAt(QPoint p) const {
    QTreeWidgetItem* i = itemAt(p);
    if (i && i->parent()) i = i->parent();
    return i && i->data(0, kNumber).toInt() == -1 ? i : nullptr;
}
void CategoryTree::dragEnterEvent(QDragEnterEvent* e) { if (e->source() == this) e->acceptProposedAction(); }
void CategoryTree::dragMoveEvent(QDragMoveEvent* e) {
    if (e->source() != this) return;
    mark(headingAt(e->position().toPoint()));
    e->acceptProposedAction();
}
void CategoryTree::dragLeaveEvent(QDragLeaveEvent*) { mark(nullptr); }
void CategoryTree::dropEvent(QDropEvent* e) {
    if (e->source() != this) return;
    const QTreeWidgetItem* to = headingAt(e->position().toPoint());
    const QString category = to ? to->data(0, kCategory).toString() : QString();
    mark(nullptr);
    std::vector<int> rows;
    for (const auto* i : selectedItems()) if (const int n = i->data(0, kNumber).toInt(); n >= 0) rows.push_back(n);
    e->setDropAction(Qt::CopyAction);
    e->accept();
    // The list is built again by the answer, so leave this handler first.
    if (!rows.empty() && dropped) QMetaObject::invokeMethod(this, [this, rows, category] { dropped(rows, category); }, Qt::QueuedConnection);
}
void CategoryTree::startAgain() { marked_ = nullptr; clear(); }

// ---- Workgroups ---------------------------------------------------------------
GroupPanel::GroupPanel(Document& doc, GeometryUi* geometry, QWidget* owner) : Palette(tr("Workgroups"), owner, true), doc_(doc), geometry_(geometry) {
    place({188, 96});
    list_ = list({tr("No."), "", tr("Comment"), tr("Type")}, {48, 28, 0, 60});
    body()->addWidget(list_);
    setBalloon(list_, tr("<b>Workgroups</b><br>Click a row to work in that workgroup. The current one is always seen. The eye shows a workgroup also while another one is the current one, and it stays as you set it. Drag rows to a category to put them there."));
    list_->dropped = [this](const std::vector<int>& which, const QString& category) { doc_.edit(tr("Move to category"), [&](State& s) { for (const int n : which) if (Workgroup* g = s.group(n)) g->category = category; }); };
    connect(list_, &QTreeWidget::customContextMenuRequested, this, [this](QPoint p) {
        if (auto* i = list_->itemAt(p); i && i->data(0, kNumber).toInt() == -1) { QMenu m; menuFor(i, m, [this](const QString& c) { renameCategory(c); }, [this](const QString& c) { removeCategory(c); })->exec(list_->viewport()->mapToGlobal(p)); return; }
        menu(list_->viewport()->mapToGlobal(p));
    });
    connect(list_, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* i, int column) {
        const int n = i->data(0, kNumber).toInt();
        if (n == -1) category_ = i->data(0, kCategory).toString(); else if (n > 0) category_.reset();
        if (QApplication::keyboardModifiers() & (Qt::ControlModifier | Qt::ShiftModifier)) return;
        QMetaObject::invokeMethod(this, [this, n, column] {
            if (n == -2) run("new");
            else if (n == -3) run("category");
            else if (n > 0 && column == 1) toggleEye(n);
            else if (n > 0) makeCurrent(n);
        }, Qt::QueuedConnection);
    });
    connect(list_, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* i, int column) {
        const int n = i->data(0, kNumber).toInt();
        if (n > 0 && column != 1) QMetaObject::invokeMethod(this, [this] { run("info"); }, Qt::QueuedConnection);
    });
}
void GroupPanel::toggleEye(int n) { if (doc_.state().group(n)) doc_.edit(tr("Show or hide workgroup"), [n](State& s) { s.group(n)->visible = !s.group(n)->visible; }); }
void GroupPanel::makeCurrent(int n) {
    if (doc_.state().activeGroup == n || !doc_.state().group(n)) return;
    doc_.edit(tr("Current workgroup"), [n](State& s) { s.activeGroup = n; });
}
void GroupPanel::renameCategory(const QString& old) {
    geometry_->openForm({tr("Rename the category"), {}, false, {{F::Text, "name", tr("Name"), 0, {}, categoryName(old)}}, [this, old](const Input& in) {
        const QString n = in.text("name").trimmed();
        if (n.isEmpty()) return tr("Type a name.");
        if (n == old || n == categoryName(old)) return QString();
        if (doc_.state().groupCategories.contains(n)) return tr("There is already a category with this name.");
        if (category_ == old) category_ = n;
        doc_.edit(tr("Rename the category"), [&](State& s) { s.groupCategories.replace(s.groupCategories.indexOf(old), n); for (Workgroup& g : s.groups) if (g.category == old) g.category = n; });
        return QString();
    }, {}, false});
}
void GroupPanel::removeCategory(const QString& c) {
    if (category_ == c) category_.reset();
    doc_.edit(tr("Remove the category"), [&](State& s) { s.groupCategories.removeAll(c); for (Workgroup& g : s.groups) if (g.category == c) g.category.clear(); });
}
std::vector<int> GroupPanel::selected() const {
    std::vector<int> out;
    for (const auto* i : list_->selectedItems()) if (const int n = i->data(0, kNumber).toInt(); n > 0) out.push_back(n);
    if (out.empty()) out.push_back(doc_.state().activeGroup);
    return out;
}
void GroupPanel::refresh() {
    std::vector<int> keep;
    for (const auto* i : list_->selectedItems()) keep.push_back(i->data(0, kNumber).toInt());
    list_->startAgain();
    const State& s = doc_.state();
    if (category_ && !s.groupCategories.contains(*category_)) category_.reset();
    std::map<QString, QTreeWidgetItem*> parents;
    for (const QString& c : s.groupCategories) { parents[c] = heading(list_, c); if (c == category_) parents[c]->setSelected(true); }
    for (const Workgroup& g : s.groups) {
        QString type = g.stock ? tr("Stock") : tr("Part");
        for (const bool k : {false, true}) if (s.work(k).partFrom == Source::Workgroup && s.work(k).partId == g.number) type = "● " + tr("Part");
        for (const bool k : {false, true}) if (s.work(k).stockFrom == Source::Workgroup && s.work(k).stockId == g.number) type = "● " + tr("Stock");
        const QStringList text{QString::number(g.number), QString(), g.name, type};
        auto* i = !parents.contains(g.category) ? new QTreeWidgetItem(list_, text) : new QTreeWidgetItem(parents[g.category], text);
        i->setData(0, kNumber, g.number);
        const auto n = std::ranges::count_if(s.sketch.items, [&](const Element& e) { return e.group == g.number; });
        i->setToolTip(2, tr("%1 elements").arg(n));
        i->setIcon(1, uiIcon(g.visible ? "view" : "eye_off"));
        i->setData(1, Qt::AccessibleTextRole, g.visible ? tr("Shown") : tr("Hidden"));
        i->setToolTip(1, g.visible ? tr("Shown also while another workgroup is the current one. Click to hide it then.") : tr("Seen only while it is the current one. Click to show it always."));
        if (g.number == s.activeGroup) i->setIcon(1, white("view", g.visible ? 1 : 0.55)); // it is seen now, whatever is set
        if (g.number == s.activeGroup) for (int c = 0; c < 4; ++c) { i->setBackground(c, theme().accent); i->setForeground(c, Qt::white); }
        else if (!g.visible) for (int c = 0; c < 4; ++c) i->setForeground(c, theme().dim);
        if (std::ranges::find(keep, g.number) != keep.end()) i->setSelected(true);
    }
    action(list_, tr("New workgroup"), -2);
    action(list_, tr("New category"), -3);
    list_->expandAll();
}
void GroupPanel::quickMenu(Document& doc, QMenu* menu) {
    menu->clear();
    QStringList categories{QString()};
    categories << doc.state().groupCategories;
    for (const QString& c : categories) for (bool first = true; const Workgroup& g : doc.state().groups) {
        if (g.category != c) continue;
        if (std::exchange(first, false) && !c.isEmpty()) section(menu, c);
        auto* a = menu->addAction(QStringLiteral("%1  %2").arg(g.number).arg(g.name));
        a->setCheckable(true);
        a->setChecked(g.number == doc.state().activeGroup);
        const int n = g.number;
        connect(a, &QAction::triggered, &doc, [&doc, n] { doc.edit(tr("Current workgroup"), [n](State& s) { s.activeGroup = n; }); });
    }
}
void GroupPanel::menu(QPoint at) {
    QMenu m;
    const auto entry = [&](const QString& text, const char* command) { m.addAction(text, this, [this, command] { run(command); }); };
    entry(tr("Workgroup info…"), "info");
    entry(tr("New workgroup"), "new");
    entry(tr("Delete"), "delete");
    m.addSeparator();
    entry(tr("Duplicate the visible workgroups"), "duplicate");
    entry(tr("Duplicate and move…"), "copies");
    entry(tr("Set the depth…"), "depth");
    entry(tr("Mirror…"), "mirror");
    entry(tr("Turn…"), "rotate");
    entry(tr("Scale…"), "scale");
    entry(tr("Move…"), "translate");
    entry(tr("Curves to lines…"), "segment");
    entry(tr("Sort by comment"), "sort");
    entry(tr("Reverse the arcs"), "reverse");
    entry(tr("Change CS, keep the place in space"), "cs_xyz");
    entry(tr("Change CS, keep the coordinates"), "cs_hvd");
    m.addSeparator();
    entry(tr("Show all"), "all");
    entry(tr("Show only the current one"), "current");
    entry(tr("Delete the hidden workgroups"), "delete_hidden");
    entry(tr("Merge the visible workgroups"), "merge");
    m.exec(at);
}
std::vector<int> GroupPanel::visibleGeometry() const {
    std::vector<int> out;
    const State& s = doc_.state();
    for (const Element& e : s.sketch.items) if (s.shown(*s.group(e.group))) out.push_back(e.id);
    return out;
}
void GroupPanel::applyTransform(const QString& what, const std::function<Point(Point)>& map) {
    const auto ids = visibleGeometry();
    doc_.edit(what, [&](State& s) { s.sketch.apply(ids, map); });
}
void GroupPanel::run(const QString& c) {
    const State& now = doc_.state();
    const auto visible = [&now](const Workgroup& g) { return now.shown(g); };
    const auto turned = [](Point p, Point centre, double degrees) { const double a = radians(degrees); const Point d = p - centre; return centre + Point{d.z * std::cos(a) - d.x * std::sin(a), d.z * std::sin(a) + d.x * std::cos(a)}; };
    if (c == "new") { doc_.edit(tr("New workgroup"), [this](State& s) { s.addGroup({}); if (category_) s.group(s.activeGroup)->category = *category_; }); return; }
    if (c == "category") {
        geometry_->openForm({tr("New category"), {}, false, {{F::Text, "name", tr("Name")}}, [this](const Input& in) {
            const QString n = in.text("name").trimmed();
            if (n.isEmpty()) return tr("Type a name.");
            std::vector<int> which;
            for (const auto* i : list_->selectedItems()) if (const int g = i->data(0, kNumber).toInt(); g > 0) which.push_back(g);
            category_ = n; // the next workgroup is made in it
            doc_.edit(tr("New category"), [&](State& s) { if (!s.groupCategories.contains(n)) s.groupCategories << n; for (const int g : which) s.group(g)->category = n; });
            return QString();
        }, tr("The selected workgroups are put in the category."), false});
        return;
    }
    if (c == "info") {
        const Workgroup g = *now.group(selected().front());
        QStringList cats{tr("None")};
        for (const QString& k : now.groupCategories) cats << categoryName(k);
        geometry_->openForm({tr("Workgroup %1").arg(g.number), {}, false, {{F::Text, "name", tr("Comment"), 0, {}, g.name}, {F::Choice, "type", tr("Type"), g.stock ? 1.0 : 0.0, {tr("Part geometry"), tr("Part stock, turned")}},
            {F::Choice, "category", tr("Category"), static_cast<double>(std::max<qsizetype>(0, now.groupCategories.indexOf(g.category) + 1)), cats}}, [this, g, known = now.groupCategories](const Input& in) {
            State s = doc_.state();
            Workgroup* w = s.group(g.number);
            w->name = in.text("name");
            w->category = in["category"] > 0 ? known.value(static_cast<int>(in["category"]) - 1) : QString();
            const bool stock = in["type"] != 0;
            if (stock != w->stock) {
                w->stock = stock;
                if (stock) {
                    const auto o = groupOutline(s, g.number);
                    if (!o) return coreText(o.error());
                    Work& k = s.work(o->second);
                    k.stockFrom = Source::Workgroup;
                    k.stockId = g.number;
                    if (const auto e = s.refreshStock(o->second); !e.empty()) return coreText(e);
                }
                else for (Work* k : {static_cast<Work*>(&s), &s.second}) if (k->stockFrom == Source::Workgroup && k->stockId == g.number) { k->stockFrom = Source::Cylinder; k->stock.clear(); }
            }
            doc_.edit(tr("Workgroup info"), [&](State& n) { n = std::move(s); });
            return QString();
        }, {}, false});
        return;
    }
    if (c == "delete") {
        const auto which = selected();
        if (which.size() >= now.groups.size()) { emit geometry_->problem(tr("There must be at least one workgroup.")); return; }
        doc_.edit(tr("Delete workgroup"), [&](State& s) { for (const int n : which) s.removeGroup(n); });
        return;
    }
    if (c == "duplicate") {
        doc_.edit(tr("Duplicate workgroups"), [&](State& s) {
            const int was = s.activeGroup;
            int current = was;
            for (const Workgroup& g : std::vector(s.groups)) {
                if (!g.visible && g.number != was) continue;
                std::vector<int> ids;
                for (const Element& e : s.sketch.items) if (e.group == g.number) ids.push_back(e.id);
                const int n = s.addGroup(g.name);
                s.group(n)->category = g.category;
                s.group(n)->visible = g.visible;
                if (g.number == was) current = n;
                for (const int id : s.sketch.copy(ids)) s.sketch.find(id)->group = n;
            }
            s.activeGroup = current; // the copy of the one that was worked in
        });
        return;
    }
    if (c == "copies" || c == "translate") {
        const bool copy = c == "copies";
        std::vector<Field> f{{F::Number, "h", tr("Move along H"), 0}, {F::Number, "v", tr("Move along V"), 0}, {F::Number, "d", tr("Move along D"), 0}};
        if (copy) { f.push_back({F::Number, "a", tr("Turn around D"), 0}); f.push_back({F::Number, "n", tr("Number of copies"), 1}); }
        geometry_->openForm({copy ? tr("Duplicate and move") : tr("Move"), {}, false, f, [this, copy](const Input& in) {
            const int n = copy ? static_cast<int>(in["n"]) : 1;
            if (n < 1 || n > 1000) return tr("The numbers are not valid.");
            const auto ids = visibleGeometry();
            doc_.edit(copy ? tr("Duplicate and move") : tr("Move"), [&](State& s) {
                const cad::Plane p = s.plane();
                for (int k = 1; k <= n; ++k) {
                    gp_Trsf t, m;
                    t.SetRotation(gp_Ax1(p.origin, p.normal()), radians(in["a"] * k));
                    m.SetTranslation((gp_Vec(p.h) * in["h"] + gp_Vec(p.v) * in["v"] + gp_Vec(p.normal()) * in["d"]) * k);
                    s.transformGeometry(ids, m.Multiplied(t), copy);
                }
            });
            return QString();
        }, tr("Applies to all visible workgroups."), false});
        return;
    }
    if (c == "depth") {
        geometry_->openForm({tr("Set the depth"), {}, false, {{F::Number, "d", tr("Depth"), 0}}, [this](const Input& in) {
            const auto ids = visibleGeometry();
            doc_.edit(tr("Set the depth"), [&](State& s) { for (const int id : ids) s.sketch.find(id)->depth = in["d"]; });
            return QString();
        }, tr("Applies to all visible workgroups."), false});
        return;
    }
    if (c == "mirror") {
        geometry_->openForm({tr("Mirror"), {}, false, {{F::Choice, "way", tr("Mirror line"), 0, {tr("Horizontal"), tr("Vertical")}}, {F::Number, "at", tr("Position of the line"), 0}}, [this](const Input& in) {
            const bool flat = in["way"] == 0;
            const double at = in["at"] / (flat ? doc_.state().vScale() : 1);
            applyTransform(tr("Mirror"), [=](Point p) { return flat ? Point{p.z, 2 * at - p.x} : Point{2 * at - p.z, p.x}; });
            return QString();
        }, tr("Applies to all visible workgroups."), false});
        return;
    }
    if (c == "rotate" || c == "scale") {
        const bool turn = c == "rotate";
        geometry_->openForm({turn ? tr("Turn") : tr("Scale"), {"CP"}, false, {{F::Number, "k", turn ? tr("Angle") : tr("Factor"), turn ? 0.0 : 1.0}}, [=, this](const Input& in) {
            const Point o = in.points[0];
            const double k = in["k"];
            if (!turn && k <= 0) return tr("The factor must be positive.");
            applyTransform(turn ? tr("Turn") : tr("Scale"), [=](Point p) { return turn ? turned(p, o, k) : o + (p - o) * k; });
            return QString();
        }, tr("Applies to all visible workgroups."), false});
        return;
    }
    if (c == "segment") {
        geometry_->openForm({tr("Curves to lines"), {}, false, {{F::Number, "t", tr("Tolerance"), 0.01}}, [this](const Input& in) {
            const auto ids = visibleGeometry();
            doc_.edit(tr("Curves to lines"), [&](State& s) {
                for (const int id : ids) {
                    const Element* f = s.sketch.find(id); // a point goes together with the last curve it was on
                    if (!f || f->kind != Kind::Curve) continue;
                    const Element e = *f;
                    const Polyline l = lineFit(e.curve, std::max(1e-4, in["t"]), false);
                    Profile q;
                    for (std::size_t i = 1; i < l.size(); ++i) q.push_back({l[i - 1], l[i], {}, false});
                    s.sketch.erase({id});
                    s.sketch.group = e.group; s.sketch.plane = e.plane; s.sketch.depth = e.depth;
                    s.sketch.shape(q);
                }
            });
            return QString();
        }, tr("Applies to all visible workgroups."), false});
        return;
    }
    if (c == "sort") {
        doc_.edit(tr("Sort workgroups"), [](State& s) {
            std::ranges::stable_sort(s.groups, [](const Workgroup& a, const Workgroup& b) { return std::pair(a.category.toLower(), a.name.toLower()) < std::pair(b.category.toLower(), b.name.toLower()); });
            std::map<int, int> to;
            int n = 0;
            for (Workgroup& g : s.groups) { to[g.number] = ++n; g.number = n; }
            for (Element& e : s.sketch.items) e.group = to[e.group];
            for (Dimension& d : s.dimensions) d.group = to[d.group];
            s.activeGroup = to[s.activeGroup];
            for (Work* k : {static_cast<Work*>(&s), &s.second}) {
                if (k->partFrom == Source::Workgroup) k->partId = to[k->partId];
                if (k->stockFrom == Source::Workgroup) k->stockId = to[k->stockId];
            }
        });
        return;
    }
    if (c == "reverse") { const auto ids = visibleGeometry(); doc_.edit(tr("Reverse arcs"), [&](State& s) { for (const int id : ids) s.sketch.reverse(id); }); return; }
    if (c == "cs_xyz" || c == "cs_hvd") {
        const auto ids = visibleGeometry();
        const cad::Plane to = now.plane();
        if (c == "cs_xyz") for (const int id : ids) if (!now.planeOf(*now.sketch.find(id)).normal().IsParallel(to.normal(), 1e-7)) { emit geometry_->problem(tr("The geometry does not lie flat in the current coordinate system.")); return; }
        doc_.edit(tr("Change CS"), [&](State& s) {
            std::map<int, std::vector<int>> by;
            for (const int id : ids) by[s.sketch.find(id)->plane].push_back(id);
            for (const auto& [index, part] : by) {
                const cad::Plane from = s.planes[static_cast<std::size_t>(index)];
                if (c == "cs_xyz") {
                    const double lift = gp_Vec(to.origin, from.origin).Dot(gp_Vec(to.normal())), sign = from.normal().Dot(to.normal()) < 0 ? -1 : 1;
                    s.sketch.apply(part, [&](Point p) { return to.local(from.at(p)); });
                    for (const int id : part) s.sketch.find(id)->depth = lift + sign * s.sketch.find(id)->depth;
                }
                for (const int id : part) s.sketch.find(id)->plane = s.activePlane;
            }
        });
        return;
    }
    if (c == "all") { doc_.edit(tr("Show all"), [](State& s) { for (Workgroup& g : s.groups) g.visible = true; }); return; }
    if (c == "current") { doc_.edit(tr("Show only the current one"), [](State& s) { for (Workgroup& g : s.groups) g.visible = false; }); return; }
    if (c == "delete_hidden") {
        if (std::ranges::all_of(now.groups, visible)) return;
        doc_.edit(tr("Delete hidden workgroups"), [](State& s) { for (const Workgroup& g : std::vector(s.groups)) if (!s.shown(g)) s.removeGroup(g.number); });
        return;
    }
    if (c == "merge") {
        const auto goes = [&](int n) { const Workgroup* g = now.group(n); return g && now.shown(*g); };
        for (const bool k : {false, true}) if (const Work& w = now.work(k); w.partFrom == Source::Workgroup && w.stockFrom == Source::Workgroup && w.partId != w.stockId && goes(w.partId) && goes(w.stockId)) {
            emit geometry_->problem(tr("The finished part and the stock are in two of these workgroups, so they cannot be merged."));
            return;
        }
        doc_.edit(tr("Merge workgroups"), [](State& s) {
            const int to = s.activeGroup;
            for (const Workgroup& g : std::vector(s.groups)) {
                if (!g.visible || g.number == to) continue;
                for (Element& e : s.sketch.items) if (e.group == g.number) e.group = to;
                for (Dimension& d : s.dimensions) if (d.group == g.number) d.group = to;
                for (Work* w : {static_cast<Work*>(&s), &s.second}) { // the part and the stock go along with their geometry
                    if (w->partFrom == Source::Workgroup && w->partId == g.number) w->partId = to;
                    if (w->stockFrom == Source::Workgroup && w->stockId == g.number) { w->stockId = to; s.group(to)->stock = true; }
                }
                s.removeGroup(g.number);
            }
        });
    }
}

// ---- Coordinate systems ---------------------------------------------------------
CsPanel::CsPanel(Document& doc, Viewer* viewer, GeometryUi* geometry, QWidget* owner) : Palette(tr("Coordinate systems"), owner, true), doc_(doc), viewer_(viewer), geometry_(geometry) {
    place({188, 350});
    list_ = list({tr("No."), tr("Name"), tr("Spindle"), tr("Offset")}, {36, 0, 62, 72});
    body()->addWidget(list_);
    tools_ = new Palette(tr("Coordinate system"), owner);
    tools_->place({188, 600});
    std::vector<QWidget*> all;
    const std::vector<std::array<QString, 3>> buttons{
        {"cs_xz", tr("Lathe plane ZX"), tr("Sets the current coordinate system to the lathe plane.")}, {"cs_xy", tr("End face XY"), tr("Sets the current coordinate system to the front face.")}, {"cs_yz", tr("From the side ZY"), tr("Sets the current coordinate system to the plane seen from the side. H is Z and V is Y. YZ in the list is the same plane, with H and V the other way round.")},
        {"cs_face", tr("From a flat face"), tr("Puts the current coordinate system on the selected face.")}, {"cs_points", tr("From three points"), tr("Origin, a point along the horizontal axis, and a point towards the vertical axis.")},
        {"cs_origin", tr("Move the origin"), tr("Moves the origin to the selected point.")}, {"cs_flip", tr("Turn the depth axis"), tr("Turns the depth axis the other way.")}, {"cs_edit", tr("By numbers"), tr("Origin, angles and distance by numbers.")}};
    for (const auto& [name, label, text] : buttons) {
        auto* b = iconButton(uiIcon(name), label, text);
        connect(b, &QToolButton::clicked, this, [this, name = name] { run(name); });
        all.push_back(b);
    }
    tools_->body()->addLayout(sections({{tr("Plane"), {all[0], all[1], all[2]}}, {tr("From the drawing or a model"), {all[3], all[4]}}, {tr("Change"), {all[5], all[6], all[7]}}}, 3, 3));
    setBalloon(list_, tr("<b>Coordinate systems</b><br>Click a row to draw in that coordinate system. Those of the two spindles are always there. Drag rows to a category to put them there."));
    list_->dropped = [this](const std::vector<int>& which, const QString& category) { doc_.edit(tr("Move to category"), [&](State& s) { for (const int n : which) s.planes[static_cast<std::size_t>(n)].category = category; }); };
    connect(list_, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* i) {
        const int n = i->data(0, kNumber).toInt();
        if (n == -1) category_ = i->data(0, kCategory).toString(); else if (n >= 0) category_.reset();
        if (QApplication::keyboardModifiers() & (Qt::ControlModifier | Qt::ShiftModifier)) return;
        QMetaObject::invokeMethod(this, [this, n] {
            if (n == -2) run("new");
            else if (n == -3) run("category");
            else if (n >= 0 && n != doc_.state().activePlane) doc_.edit(tr("Current coordinate system"), [n](State& s) { s.activePlane = n; });
        }, Qt::QueuedConnection);
    });
    connect(list_, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* i) { if (i->data(0, kNumber).toInt() >= 0) QMetaObject::invokeMethod(this, [this] { run("name"); }, Qt::QueuedConnection); });
    connect(list_, &QTreeWidget::customContextMenuRequested, this, [this](QPoint p) {
        QMenu m;
        if (auto* i = list_->itemAt(p); i && i->data(0, kNumber).toInt() == -1) { menuFor(i, m, [this](const QString& c) { renameCategory(c); }, [this](const QString& c) { removeCategory(c); })->exec(list_->viewport()->mapToGlobal(p)); return; }
        // It is about the row that was clicked, and not about the current one. The rows are made again when something is changed.
        const auto* at = list_->itemAt(p);
        const int row = at ? at->data(0, kNumber).toInt() : -1;
        m.addAction(tr("Rename…"), this, [this, row] {
            if (row >= 0 && row != doc_.state().activePlane) doc_.edit(tr("Current coordinate system"), [row](State& s) { s.activePlane = row; });
            run("name");
        });
        m.addAction(tr("New CS"), this, [this] { run("new"); });
        m.addAction(tr("Look straight at it"), this, [this, row] { const State& s = doc_.state(); viewer_->lookAt(row >= 0 ? s.planes[static_cast<std::size_t>(row)] : s.plane()); });
        m.addAction(tr("Delete"), this, &CsPanel::removeSelected);
        m.exec(list_->viewport()->mapToGlobal(p));
    });
}
void CsPanel::renameCategory(const QString& old) {
    geometry_->openForm({tr("Rename the category"), {}, false, {{F::Text, "name", tr("Name"), 0, {}, categoryName(old)}}, [this, old](const Input& in) {
        const QString n = in.text("name").trimmed();
        if (n.isEmpty()) return tr("Type a name.");
        if (n == old || n == categoryName(old)) return QString();
        if (doc_.state().planeCategories.contains(n)) return tr("There is already a category with this name.");
        if (category_ == old) category_ = n;
        doc_.edit(tr("Rename the category"), [&](State& s) { s.planeCategories.replace(s.planeCategories.indexOf(old), n); for (Cs& p : s.planes) if (p.category == old) p.category = n; });
        return QString();
    }, {}, false});
}
void CsPanel::removeCategory(const QString& c) {
    if (category_ == c) category_.reset();
    doc_.edit(tr("Remove the category"), [&](State& s) { s.planeCategories.removeAll(c); for (Cs& p : s.planes) if (p.category == c) p.category.clear(); });
}
QString CsPanel::nameOf(const State& s, int k) {
    const Cs& p = s.planes[static_cast<std::size_t>(k)];
    return k < kStandardPlanes ? (p.second ? tr("Sub") : tr("Main")) + " " + QString::fromStdString(p.name).section(' ', -1) : QString::fromStdString(p.name);
}
void CsPanel::quickMenu(Document& doc, QMenu* menu) {
    menu->clear();
    const State& s = doc.state();
    QStringList categories{QString()};
    categories << s.planeCategories;
    for (const QString& c : categories) for (int k = 0, first = 1; k < static_cast<int>(s.planes.size()); ++k) {
        const Cs& p = s.planes[static_cast<std::size_t>(k)];
        if (p.category != c || (p.second && s.machine && s.machine->spindles < 2)) continue;
        if (std::exchange(first, 0) && !c.isEmpty()) section(menu, c);
        auto* a = menu->addAction(QStringLiteral("%1  %2").arg(k + 1).arg(nameOf(s, k)));
        a->setCheckable(true);
        a->setChecked(k == s.activePlane);
        connect(a, &QAction::triggered, &doc, [&doc, k] { if (k != doc.state().activePlane) doc.edit(tr("Current coordinate system"), [k](State& n) { n.activePlane = k; }); });
    }
}
void CsPanel::refresh() {
    std::vector<int> keep;
    for (const auto* i : list_->selectedItems()) if (const int n = i->data(0, kNumber).toInt(); n >= 0) keep.push_back(n);
    list_->startAgain();
    const State& s = doc_.state();
    if (category_ && !s.planeCategories.contains(*category_)) category_.reset();
    const bool one = s.machine && s.machine->spindles < 2;
    std::map<QString, QTreeWidgetItem*> parents;
    for (const QString& c : s.planeCategories) {
        if (one && c == "Sub" && std::ranges::all_of(s.planes, [&](const Cs& p) { return p.category != c || p.second; })) continue;
        parents[c] = heading(list_, c);
        if (c == category_) parents[c]->setSelected(true);
    }
    for (int k = 0; k < static_cast<int>(s.planes.size()); ++k) {
        const Cs& p = s.planes[static_cast<std::size_t>(k)];
        if (p.second && s.machine && s.machine->spindles < 2) continue;
        const QStringList text{QString::number(k + 1), nameOf(s, k), p.second ? tr("Sub") : tr("Main"), p.second ? "G55" : "G54"};
        auto* i = !parents.contains(p.category) ? new QTreeWidgetItem(list_, text) : new QTreeWidgetItem(parents[p.category], text);
        i->setData(0, kNumber, k);
        if (std::ranges::find(keep, k) != keep.end()) i->setSelected(true);
        if (k == s.activePlane) for (int c = 0; c < 4; ++c) { i->setBackground(c, theme().accent); i->setForeground(c, Qt::white); }
    }
    action(list_, tr("New CS"), -2);
    action(list_, tr("New category"), -3);
    list_->expandAll();
}
void CsPanel::removeSelected() {
    std::vector<int> which;
    for (const auto* i : list_->selectedItems()) if (const int n = i->data(0, kNumber).toInt(); n >= 0) which.push_back(n);
    std::ranges::sort(which, std::greater{});
    for (const int p : which) {
        if (p < kStandardPlanes) { emit geometry_->problem(tr("The standard coordinate systems cannot be deleted.")); return; }
        if (std::ranges::any_of(doc_.state().sketch.items, [p](const Element& e) { return e.plane == p; })) { emit geometry_->problem(tr("The coordinate system has geometry in it.")); return; }
    }
    if (which.empty()) return;
    doc_.edit(tr("Delete CS"), [&](State& s) {
        for (const int p : which) {
            s.planes.erase(s.planes.begin() + p);
            for (Element& e : s.sketch.items) if (e.plane > p) --e.plane;
            std::erase_if(s.dimensions, [p](const Dimension& d) { return d.plane == p; });
            for (Dimension& d : s.dimensions) if (d.plane > p) --d.plane;
            if (s.activePlane == p) s.activePlane = 0; else if (s.activePlane > p) --s.activePlane;
        }
    });
}
void CsPanel::run(const QString& c) {
    const State& now = doc_.state();
    if (c == "new") {
        doc_.edit(tr("New CS"), [this](State& s) {
            Cs p = s.plane();
            // In the category of the other spindle it starts as the lathe plane there.
            if (category_ && (*category_ == "Main" || *category_ == "Sub") && p.second != (*category_ == "Sub")) p = s.planes[p.second ? 0 : kSecondPlane];
            if (category_) p.category = *category_;
            p.name = s.freePlaneName("CS " + std::to_string(s.planes.size() + 1)); s.planes.push_back(p); s.activePlane = static_cast<int>(s.planes.size()) - 1; });
        tools_->open();
        return;
    }
    if (c == "category" || c == "name") {
        const bool name = c == "name";
        geometry_->openForm({name ? tr("Rename") : tr("New category"), {}, false, {{F::Text, "name", tr("Name"), 0, {}, name ? QString::fromStdString(now.plane().name) : QString()}}, [this, name](const Input& in) {
            const QString t = in.text("name").trimmed();
            if (t.isEmpty()) return tr("Type a name.");
            if (name && doc_.state().activePlane < kStandardPlanes) return tr("The standard coordinate systems keep their names.");
            if (const auto& all = doc_.state().planes; name && std::ranges::any_of(all, [&](const Cs& p) { return &p != &doc_.state().plane() && p.name == t.toStdString(); })) return tr("There is already a coordinate system with this name.");
            if (name) { doc_.edit(tr("Rename"), [&](State& s) { renamePlane(s, s.activePlane, t.toStdString()); }); return QString(); }
            std::vector<int> which;
            for (const auto* i : list_->selectedItems()) if (const int k = i->data(0, kNumber).toInt(); k >= 0) which.push_back(k);
            category_ = t; // the next coordinate system is made in it
            doc_.edit(tr("New category"), [&](State& s) { if (!s.planeCategories.contains(t)) s.planeCategories << t; for (const int k : which) s.planes[static_cast<std::size_t>(k)].category = t; });
            return QString();
        }, name ? QString() : tr("The selected coordinate systems are put in the category."), false});
        return;
    }
    // The rest changes the current CS. Geometry in it would move along, so the standard ones are protected.
    if (now.activePlane < kStandardPlanes) { emit geometry_->problem(tr("The standard coordinate systems of the spindles stay as they are. Make a new CS first.")); return; }
    cad::Plane p = now.plane();
    const auto sel = viewer_->selection();
    std::vector<gp_Pnt> pts;
    for (const auto& s : sel.shapes) if (s.ShapeType() == TopAbs_VERTEX) pts.push_back(BRep_Tool::Pnt(TopoDS::Vertex(s)));
    for (const int id : sel.geometry) if (const Element* e = now.sketch.find(id); e && !e->feature()) pts.push_back(now.planeOf(*e).at(e->p));
    const auto fail = [this](const std::string& e) { emit geometry_->problem(coreText(e)); };
    const double k = now.plane().second ? -1 : 1; // the second spindle looks the other way
    if (c == "cs_xz") { p.h = gp_Dir(0, 0, k); p.v = gp_Dir(1, 0, 0); }
    else if (c == "cs_xy") { p.h = gp_Dir(1, 0, 0); p.v = gp_Dir(0, k, 0); }
    else if (c == "cs_yz") { p.h = gp_Dir(0, 0, k); p.v = gp_Dir(0, k, 0); }
    else if (c == "cs_flip") p.v.Reverse();
    else if (c == "cs_origin") { if (pts.size() != 1) return fail("Select one point."); p.origin = pts[0]; }
    else if (c == "cs_face") { const auto r = sel.shapes.size() == 1 ? cad::planeFrom(sel.shapes[0]) : cad::Result<cad::Plane>(std::unexpected("Select a flat face.")); if (!r) return fail(r.error()); p = *r; }
    else if (c == "cs_points") { if (pts.size() != 3) return fail("Select three points: the origin, one along H, and one towards V."); const auto r = cad::planeFrom(pts[0], pts[1], pts[2]); if (!r) return fail(r.error()); p = *r; }
    else if (c == "cs_edit") { // the numbers are those of the spindle
        const auto turn = [&p](const gp_Trsf& t) { p.origin.Transform(t); p.h.Transform(t); p.v.Transform(t); };
        const gp_Trsf t = now.spindleFrame(now.plane().second);
        turn(t.Inverted());
        if (!editPlane(this, p, now.setup.diameters && (!now.machine || now.machine->turns()))) return;
        turn(t);
    }
    if (c != "cs_edit") p.name = now.plane().name;
    doc_.edit(tr("Coordinate system"), [&](State& s) { static_cast<cad::Plane&>(s.planes[static_cast<std::size_t>(s.activePlane)]) = p; });
}

// ---- Managers ---------------------------------------------------------------------
Manager::Manager(const QString& title, const QStringList& columns, QWidget* owner) : Palette(title, owner, true) {
    place({330, 330});
    table_ = new QTableWidget(0, static_cast<int>(columns.size()));
    table_->setHorizontalHeaderLabels(columns);
    table_->verticalHeader()->hide();
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSortingEnabled(true);
    table_->horizontalHeader()->setStretchLastSection(true);
    table_->setMinimumSize(620, 240);
    body()->addWidget(table_);
    below_ = new QLabel;
    below_->hide();
    body()->addWidget(below_);
    connect(table_, &QTableWidget::cellDoubleClicked, this, [this](int r) { const int n = table_->item(r, 0)->data(Qt::DisplayRole).toInt(); QMetaObject::invokeMethod(this, [this, n] { emit opened(n); }, Qt::QueuedConnection); });
}
namespace {
struct Cell : QTableWidgetItem { // sorted by the number that is kept in it, when both have one
    bool operator<(const QTableWidgetItem& o) const override { const QVariant a = data(Qt::UserRole), b = o.data(Qt::UserRole); return a.isValid() && b.isValid() && a != b ? a.toDouble() < b.toDouble() : QTableWidgetItem::operator<(o); }
};
} // namespace
void Manager::refresh() {
    if (!isVisible() || !rows) return;
    const auto lines = rows();
    table_->setSortingEnabled(false);
    table_->setRowCount(static_cast<int>(lines.size()));
    for (int r = 0; r < table_->rowCount(); ++r) for (int c = 0; c < table_->columnCount(); ++c) {
        const QString all = lines[static_cast<std::size_t>(r)].value(c), t = all.section('\t', 0, 0), key = all.section('\t', 1);
        auto* i = new Cell;
        if (!key.isEmpty()) i->setData(Qt::UserRole, key.toDouble());
        bool number = false;
        const double v = t.toDouble(&number);
        if (number) i->setData(Qt::DisplayRole, v); else i->setText(t); // numbers sort as numbers
        table_->setItem(r, c, i);
    }
    table_->setSortingEnabled(true);
    table_->resizeColumnsToContents();
    below_->setVisible(static_cast<bool>(summary));
    if (summary) below_->setText(summary());
}

// ---- Solids -------------------------------------------------------------------------
SolidsUi::SolidsUi(Document& doc, Viewer* viewer, GeometryUi* geometry, QWidget* owner) : QObject(owner), doc_(doc), viewer_(viewer), geometry_(geometry) {
    main_ = new Palette(tr("Solids"), owner);
    create_ = new Palette(tr("Create solid"), owner);
    advanced_ = new Palette(tr("Advanced"), owner);
    sheets_ = new Palette(tr("Sheets"), owner);
    main_->place({560, 96});
    for (auto* p : {create_, advanced_, sheets_}) { p->place({560, 196}); p->under(main_); connect(p, &Palette::escaped, p, &QWidget::close); }
    connect(main_, &Palette::closed, this, [this] { for (auto* p : {create_, advanced_, sheets_}) p->close(); });
    const auto open = [this](Palette* p) { for (auto* o : {create_, advanced_, sheets_}) if (o != p) o->close(); p->open(); };
    const auto form = [this](Form f) { f.stays = false; geometry_->openForm(f); };
    const auto run = [this](const QString& what, auto f) { const Wait w; insert(what, f()); return QString(); };
    using cad::Boolean;
    // Put on the spindle that the current coordinate system belongs to.
    const auto seated = [this](cad::Result<TopoDS_Shape> r) { const State& s = doc_.state(); return r && s.plane().second ? cad::transform(*r, s.spindleFrame(true)) : r; };
    add(main_, {
        {"solids", tr("Create solid"), tr("Solids from numbers or from closed shapes."), [=, this] { open(create_); }},
        {"advanced", tr("Advanced"), tr("Hollow, offset, fillet, chamfer, repair, tilt, mirror and align."), [=, this] { open(advanced_); }},
        {"sheets", tr("Sheets"), tr("Surfaces without thickness."), [=, this] { open(sheets_); }},
        {"slice", tr("Slice"), tr("Divides the selected models by the plane of the coordinate system."), [this] { for (const Uid u : selectedBodies()) { const Wait w; replaceWith(tr("Slice"), u, cad::slice(doc_.state().body(u)->shape, doc_.state().plane())); } }},
        {"swap", tr("Swap"), tr("Puts the models in the workspace in the bag, and takes out the ones that were there."), [this] { doc_.edit(tr("Swap"), [](State& s) { for (Body& b : s.bodies) b.visible = !b.visible; }); }},
        {"replace", tr("Replace"), tr("The model selected last takes the place of the first, so part, stock and operations follow the new one."), [this] {
            const auto ids = selectedBodies();
            if (ids.size() != 2) return report(tr("Select two models first."));
            State n = doc_.state();
            const TopoDS_Shape shape = n.body(ids[1])->shape;
            n.removeBody(ids[1]);
            std::ranges::find(n.bodies, ids[0], &Body::uid)->shape = shape;
            const std::string e = n.refreshModel(ids[0]);
            if (!e.empty()) return report(coreText(e));
            doc_.edit(tr("Replace"), [&](State& s) { s = std::move(n); });
        }},
        {"add", tr("Add"), tr("Joins the selected models. The first one is kept."), [this] { combine(Boolean::Add); }},
        {"subtract", tr("Subtract"), tr("Cuts the other models out of the first one. Also trims sheets."), [this] { combine(Boolean::Cut); }},
        {"intersect", tr("Overlap"), tr("Keeps only what the models have in common."), [this] { combine(Boolean::Common); }},
        {"separate", tr("Separate"), tr("Turns the loose pieces of a model into models of their own."), [this] { for (const Uid u : selectedBodies()) replaceWith(tr("Separate"), u, cad::separate(doc_.state().body(u)->shape)); }},
        {"move", tr("Move and turn"), tr("Moves, turns or copies the selected models and geometry along and around H, V and D."), [this] { if (const auto v = askMove(main_, QString::fromStdString(doc_.state().plane().name))) move(*v); }},
    }, {{tr("More palettes"), 3}, {tr("Models"), 3}, {tr("Combine and divide"), 4}, {tr("Place"), 1}});
    add(create_, {
        {"sphere", tr("Sphere"), tr("A ball around a point."), [=, this] { form({tr("Sphere"), {"CP"}, false, {{F::Number, "r", tr("Radius"), 25}}, [=, this](const Input& in) { return run(tr("Sphere"), [&] { return cad::sphere(doc_.state().plane().at(in.points[0]), in["r"]); }); }}); }},
        {"cuboid", tr("Box"), tr("A box centred on the spindle."), [=, this] { form({tr("Box"), {}, false, {{F::Number, "x", "X", 50}, {F::Number, "y", "Y", 50}, {F::Number, "z", "Z", 50}, {F::Number, "front", tr("Front face Z"), 0}}, [=, this](const Input& in) { return run(tr("Box"), [&] { return seated(cad::box(in["x"], in["y"], in["z"], {-in["x"] / 2, -in["y"] / 2, in["front"] - in["z"]})); }); }}); }},
        {"cylinder", tr("Cylinder"), tr("A cylinder on the spindle axis."), [=, this] { form({tr("Cylinder"), {}, false, {{F::Number, "d", tr("Diameter"), 50}, {F::Number, "l", tr("Length"), 100}, {F::Number, "front", tr("Front face Z"), 0}}, [=, this](const Input& in) { return run(tr("Cylinder"), [&] { return seated(cad::cylinder(in["d"], in["l"], in["front"] - in["l"])); }); }}); }},
        {"extrude", tr("Extrude"), tr("Gives closed shapes a depth. Shapes inside each other become holes."), [=, this] { form({tr("Extrude"), {}, false, {{F::Number, "l", tr("Length"), 10}}, [=, this](const Input& in) {
            const auto p = placed();
            if (p.empty()) return tr("Draw or select a closed shape first.");
            return run(tr("Extrude"), [&] { std::vector<Profile> l; for (const auto& q : p) l.push_back(q.profile); return cad::extrude(l, in["l"], p[0].plane); });
        }}); }},
        {"revolve", tr("Revolve"), tr("Turns closed shapes around the horizontal axis. Open shapes are closed to the axis."), [=, this] { form({tr("Revolve"), {}, false, {{F::Number, "a", tr("Angle"), 360}}, [=, this](const Input& in) {
            const auto p = placed();
            if (p.empty()) return tr("Draw or select a closed shape first.");
            return run(tr("Revolve"), [&] { std::vector<Profile> l; for (const auto& q : p) l.push_back(q.profile); return cad::revolve(closedToAxis(l), std::clamp(in["a"], 0.01, 360.0), p[0].plane); });
        }}); }},
        {"loft", tr("Loft"), tr("Joins two or more closed shapes in different planes."), [=, this] { run(tr("Loft"), [&] { return cad::loft(placed(), true); }); }},
        {"sweep", tr("Sweep"), tr("Moves the first shape along the second one."), [=, this] { const auto p = placed(); if (p.size() != 2) return report(tr("Select the shape first, then the path.")); run(tr("Sweep"), [&] { return cad::sweep(p[0], p[1], true); }); }},
        {"solidify", tr("Solidify"), tr("Makes a solid of a sheet that is closed all the way round."), [this] { change(tr("Solidify"), cad::solidify); }},
    }, {{tr("By numbers"), 3}, {tr("From shapes"), 4}, {tr("From sheets"), 1}});
    const auto edges = [=, this](bool round) {
        const auto sel = viewer_->selection();
        std::vector<TopoDS_Shape> picked;
        for (const auto& s : sel.shapes) if (s.ShapeType() == TopAbs_EDGE) picked.push_back(s);
        if (picked.empty() || sel.bodies.size() != 1) return report(tr("Select edges on one model. Choose Edges over the workspace to pick them one by one."));
        form({round ? tr("Round edges") : tr("Chamfer edges"), {}, false, {{F::Number, "r", round ? tr("Radius") : tr("Size"), 1}}, [=, this](const Input& in) {
            change(round ? tr("Round edges") : tr("Chamfer edges"), [&](const TopoDS_Shape& s) { return round ? cad::fillet(s, picked, in["r"]) : cad::chamfer(s, picked, in["r"]); });
            return QString();
        }});
    };
    const auto mirror = [this](char axis) { change(tr("Mirror"), [axis](const TopoDS_Shape& s) { return cad::mirror(s, axis); }); };
    add(advanced_, {
        {"offset3", tr("Offset"), tr("Grows or shrinks a model."), [=, this] { form({tr("Offset"), {}, false, {{F::Number, "d", tr("Distance"), 1}}, [=, this](const Input& in) { change(tr("Offset"), [&](const TopoDS_Shape& s) { return cad::offset(s, in["d"]); }); return QString(); }}); }},
        {"shell", tr("Hollow"), tr("Hollows a model out. The selected faces are left open."), [=, this] {
            const auto sel = viewer_->selection();
            form({tr("Hollow"), {}, false, {{F::Number, "t", tr("Wall thickness"), 2}}, [=, this](const Input& in) { change(tr("Hollow"), [&](const TopoDS_Shape& s) { return cad::shell(s, sel.shapes, in["t"]); }); return QString(); }});
        }},
        {"round", tr("Round edges"), tr("Rounds the selected edges."), [=] { edges(true); }},
        {"chamfer3", tr("Chamfer edges"), tr("Breaks the selected edges."), [=] { edges(false); }},
        {"draft", tr("Tilt faces"), tr("Tilts the selected faces around the plane of the coordinate system."), [=, this] {
            const auto sel = viewer_->selection();
            form({tr("Tilt faces"), {}, false, {{F::Number, "a", tr("Angle"), 3}}, [=, this](const Input& in) { change(tr("Tilt faces"), [&](const TopoDS_Shape& s) { return cad::draft(s, sel.shapes, in["a"], doc_.state().plane()); }); return QString(); }});
        }},
        {"unstitch", tr("Take apart"), tr("Every face becomes a sheet of its own."), [this] { for (const Uid u : selectedBodies()) replaceWith(tr("Take apart"), u, cad::unstitch(doc_.state().body(u)->shape)); }},
        {"heal", tr("Repair"), tr("Closes small gaps and corrects faults in imported models."), [this] { change(tr("Repair"), cad::heal); }},
        {"align", tr("Align to spindle"), tr("Puts the main turning axis on Z and the front face at Z0."), [this] { change(tr("Align to spindle"), cad::alignToSpindle, true); }},
        {"mirror", tr("Mirror"), tr("Mirrors the model."), [=, this] { form({tr("Mirror"), {}, false, {{F::Choice, "a", tr("Direction"), 2, {"X", "Y", "Z"}}}, [=](const Input& in) { mirror("XYZ"[static_cast<int>(in["a"])]); return QString(); }}); }},
    }, {{tr("Size"), 2}, {tr("Edges and faces"), 3}, {tr("Repair"), 2}, {tr("Place"), 2}});
    add(sheets_, {
        {"sheet_plane", tr("Flat sheet"), tr("A flat surface inside closed shapes."), [=, this] { const auto p = placed(); if (p.empty()) return report(tr("Draw or select a closed shape first.")); run(tr("Flat sheet"), [&] { std::vector<Profile> l; for (const auto& q : p) l.push_back(q.profile); return cad::flatSheet(l, p[0].plane); }); }},
        {"sheet_extrude", tr("Extruded sheet"), tr("Gives a shape a depth, without closing it."), [=, this] { form({tr("Extruded sheet"), {}, false, {{F::Number, "l", tr("Length"), 10}}, [=, this](const Input& in) { const auto p = placed(); if (p.empty()) return tr("Select a shape first."); return run(tr("Extruded sheet"), [&] { return cad::extrudeSheet(p[0], in["l"]); }); }}); }},
        {"sheet_revolve", tr("Revolved sheet"), tr("Turns a shape around the horizontal axis, without closing it."), [=, this] { form({tr("Revolved sheet"), {}, false, {{F::Number, "a", tr("Angle"), 360}}, [=, this](const Input& in) { const auto p = placed(); if (p.empty()) return tr("Select a shape first."); return run(tr("Revolved sheet"), [&] { return cad::revolveSheet(p[0], in["a"]); }); }}); }},
        {"loft", tr("Loft sheet"), tr("A surface between two or more shapes."), [=, this] { run(tr("Loft sheet"), [&] { return cad::loft(placed(), false); }); }},
        {"coons", tr("Patch"), tr("A surface that fills the space between edges that meet."), [=, this] { run(tr("Patch"), [&] { return cad::coons(placed()); }); }},
        {"sweep", tr("Swept sheet"), tr("Moves the first shape along the second one."), [=, this] { const auto p = placed(); if (p.size() != 2) return report(tr("Select the shape first, then the path.")); run(tr("Swept sheet"), [&] { return cad::sweep(p[0], p[1], false); }); }},
        {"sheet_face", tr("Sheet from faces"), tr("Copies the selected faces of a model."), [=, this] { run(tr("Sheet from faces"), [&] { return cad::sheetFrom(viewer_->selection().shapes); }); }},
        {"stitch", tr("Stitch"), tr("Joins sheets along their common edges."), [this] {
            const auto ids = selectedBodies();
            std::vector<TopoDS_Shape> s;
            for (const Uid u : ids) s.push_back(doc_.state().body(u)->shape);
            if (s.size() < 2) return report(tr("Select two or more sheets."));
            auto r = cad::stitch(s);
            if (!r) return report(coreText(r.error()));
            doc_.edit(tr("Stitch"), [&](State& n) { for (const Uid u : ids) n.removeBody(u); n.addBody(tr("Sheet"), *r); });
        }},
        {"extend", tr("Extend"), tr("Makes a sheet with one face larger on every side."), [=, this] { form({tr("Extend"), {}, false, {{F::Number, "l", tr("Length"), 5}}, [=, this](const Input& in) { change(tr("Extend"), [&](const TopoDS_Shape& s) { return cad::extendSheet(s, in["l"]); }); return QString(); }}); }},
    }, {{tr("From shapes"), 6}, {tr("From models and sheets"), 3}});
}
void SolidsUi::add(Palette* p, const std::vector<Tool>& tools, const std::vector<std::pair<QString, int>>& groups) {
    std::vector<QWidget*> all;
    for (const Tool& t : tools) {
        auto* b = iconButton(uiIcon(t.name), t.label, t.balloon);
        connect(b, &QToolButton::clicked, this, t.run);
        const QString key = tools_.contains(t.name) ? "sheet_" + t.name : t.name;
        tools_[key] = t.run;
        all.push_back(b);
    }
    std::vector<Section> parts;
    auto from = all.begin();
    for (const auto& [heading, count] : groups) { parts.push_back({heading, {from, from + count}}); from += count; }
    p->body()->addLayout(sections(parts, 12, static_cast<int>(parts.size())));
}
void SolidsUi::press(const QString& t) { if (const auto i = tools_.find(t); i != tools_.end()) i->second(); }
std::vector<Uid> SolidsUi::selectedBodies() const {
    auto out = viewer_->selection().bodies;
    if (!out.empty()) return out;
    for (const Body& b : doc_.state().bodies) if (b.visible) out.push_back(b.uid);
    if (out.size() != 1) out.clear();
    return out;
}
void SolidsUi::insert(const QString& what, cad::Result<TopoDS_Shape> r) {
    if (!r) return report(coreText(r.error()));
    viewer_->clearSelection();
    doc_.edit(what, [&](State& s) { s.addBody(what, *r); });
}
void SolidsUi::replaceWith(const QString& what, Uid uid, cad::Result<std::vector<TopoDS_Shape>> r) {
    if (!r) return report(coreText(r.error()));
    doc_.edit(what, [&](State& s) { const QString name = s.body(uid)->name; const bool second = s.body(uid)->second; s.removeBody(uid); int k = 0; for (const auto& p : *r) s.addBody(name + QStringLiteral(" (%1)").arg(++k), p, second); });
}
std::vector<cad::Placed> SolidsUi::placed() const {
    const State& s = doc_.state();
    std::vector<int> done;
    std::vector<cad::Placed> out;
    std::vector<int> from;
    for (const int id : viewer_->selection().geometry) if (const Element* e = s.sketch.find(id); e && e->feature()) from.push_back(id);
    if (from.empty()) for (const Element& e : s.sketch.items) if (e.feature() && e.group == s.activeGroup) from.push_back(e.id);
    for (const int id : from) {
        if (std::ranges::find(done, id) != done.end()) continue;
        const OrderedShape o = s.sketch.connected(id);
        done.insert(done.end(), o.features.begin(), o.features.end());
        cad::Plane p = s.planeOf(*s.sketch.find(id));
        p.origin.Translate(gp_Vec(p.normal()) * s.sketch.find(id)->depth);
        if (Profile q = o.profile(); !q.empty()) out.push_back({std::move(q), p});
    }
    return out;
}
void SolidsUi::change(const QString& what, const std::function<cad::Result<TopoDS_Shape>(const TopoDS_Shape&)>& f, bool seat) {
    const auto ids = selectedBodies();
    if (ids.empty()) return report(tr("Select a model first."));
    const Wait wait;
    State n = doc_.state();
    std::string e;
    for (Body& b : n.bodies) {
        if (std::ranges::find(ids, b.uid) == ids.end()) continue;
        auto r = f(b.shape);
        if (!r) return report(coreText(r.error()));
        if (seat && b.second) r = cad::transform(*r, n.spindleFrame(true));
        if (!r) return report(coreText(r.error()));
        b.shape = *r;
        if (e.empty()) e = n.refreshModel(b.uid);
    }
    if (!e.empty()) return report(coreText(e));
    doc_.edit(what, [&](State& s) { s = std::move(n); });
}
void SolidsUi::move(const MoveValues& v) {
    const auto sel = viewer_->selection();
    if (sel.bodies.empty() && sel.geometry.empty()) return report(tr("Select models or geometry first."));
    const Wait wait;
    State n = doc_.state();
    const cad::Plane p = n.plane();
    std::string e;
    for (int k = 1; k <= std::max(1, v.copies); ++k) {
        gp_Trsf t;
        const std::array dirs{p.h, p.v, p.normal()};
        for (std::size_t i = 0; i < 3; ++i) if (v.angle[i] != 0) { gp_Trsf r; r.SetRotation(gp_Ax1(p.origin, dirs[i]), radians(v.angle[i] * k)); t.PreMultiply(r); }
        gp_Trsf m;
        m.SetTranslation((gp_Vec(p.h) * v.offset[0] + gp_Vec(p.v) * v.offset[1] + gp_Vec(p.normal()) * v.offset[2]) * k);
        t.PreMultiply(m);
        for (const Uid id : sel.bodies) {
            const Body b = *n.body(id);
            auto r = cad::transform(b.shape, t);
            if (!r) return report(coreText(r.error()));
            if (v.copies > 0) { n.addBody(b.name + QStringLiteral(" (%1)").arg(k), *r, b.second); continue; }
            std::ranges::find(n.bodies, id, &Body::uid)->shape = *r;
            if (k == std::max(1, v.copies) && e.empty()) e = n.refreshModel(id);
        }
        if (!sel.geometry.empty()) n.transformGeometry(sel.geometry, t, v.copies > 0);
    }
    if (!e.empty()) return report(coreText(e));
    doc_.edit(tr("Move and turn"), [&](State& s) { s = std::move(n); });
}
void SolidsUi::combine(cad::Boolean op) {
    const auto ids = viewer_->selection().bodies;
    if (ids.size() < 2) return report(tr("Select two or more models first. The first one is kept and changed."));
    const Wait wait;
    State n = doc_.state();
    TopoDS_Shape shape = n.body(ids[0])->shape;
    for (std::size_t i = 1; i < ids.size(); ++i) {
        auto r = cad::combine(shape, n.body(ids[i])->shape, op);
        if (!r) return report(coreText(r.error()));
        shape = *r;
    }
    for (std::size_t i = 1; i < ids.size(); ++i) n.removeBody(ids[i]);
    std::ranges::find(n.bodies, ids[0], &Body::uid)->shape = shape;
    const std::string e = n.refreshModel(ids[0]);
    if (!e.empty()) return report(coreText(e));
    doc_.edit(tr("Combine models"), [&](State& s) { s = std::move(n); });
}
