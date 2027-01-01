#include "library.hpp"
#include "dialogs.hpp"
#include "editor.hpp"
#include "icons.hpp"
#include "report.hpp"
#include "theme.hpp"
#include <BRepBuilderAPI_Transform.hxx>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QStyledItemDelegate>
#include <QTabWidget>
#include <algorithm>
#include <numeric>

using namespace nc;

namespace {
QString ending(Library::Kind k) { return k == Library::Tools ? QStringLiteral(".ncamtools") : QStringLiteral(".ncamops"); }
QString kindFolder(Library::Kind k) { return Library::folder() + (k == Library::Tools ? "/tools" : "/operations"); }
QString filter(Library::Kind k) { return k == Library::Tools ? Library::tr("NordCAM tools (*.ncamtools)") : Library::tr("NordCAM operations (*.ncamops)"); }
std::vector<int> toolTiles(const State& s) { std::vector<int> out; for (const Tool& t : s.tools) out.push_back(t.tile); return out; }
Tool plain(Tool t) { t.tile = t.number = t.suffix = 0; t.comment.clear(); t.data.clear(); return t; }
QString toolLine(const Tool& t) { return toolId(t) + "  " + QString::fromStdString(t.name); }

class TwoLines : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter* p, const QStyleOptionViewItem& o, const QModelIndex& i) const override {
        QStyleOptionViewItem v = o;
        initStyleOption(&v, i);
        const QWidget* w = v.widget;
        const QStyle* style = w ? w->style() : QApplication::style();
        const int from = style->subElementRect(QStyle::SE_ItemViewItemText, &v, w).left() + 3;
        const QString first = std::exchange(v.text, QString()), second = i.data(kSecondLine).toString();
        style->drawControl(QStyle::CE_ItemViewItem, &v, p, w); // the background and the picture
        const bool done = i.data(kDone).toBool();
        const int high = v.fontMetrics.height(), top = v.rect.top() + (v.rect.height() - (second.isEmpty() ? 1 : 2) * high) / 2, wide = v.rect.right() - from - (done ? 24 : 6);
        p->save();
        p->setFont(v.font);
        p->setPen(theme().text);
        p->drawText(QRect(from, top, wide, high), Qt::AlignLeft | Qt::AlignVCenter, v.fontMetrics.elidedText(first, Qt::ElideRight, wide));
        p->setPen(theme().dim);
        p->drawText(QRect(from, top + high, wide, high), Qt::AlignLeft | Qt::AlignVCenter, v.fontMetrics.elidedText(second, Qt::ElideRight, wide));
        if (done) {
            p->setRenderHint(QPainter::Antialiasing);
            p->setPen(QPen(theme().dim, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            const QPointF at(v.rect.right() - 13, v.rect.center().y());
            p->drawPolyline(QPolygonF{at + QPointF(-5, 0), at + QPointF(-1.5, 3.5), at + QPointF(5, -4)});
        }
        p->restore();
    }
    [[nodiscard]] QSize sizeHint(const QStyleOptionViewItem& o, const QModelIndex& i) const override {
        const QSize s = QStyledItemDelegate::sizeHint(o, i);
        return {s.width(), std::max(s.height(), 2 * o.fontMetrics.height() + 6)};
    }
};
} // namespace

void twoLines(QListWidget* list) { list->setItemDelegate(new TwoLines(list)); }

QString numbersText(const std::vector<NewNumber>& changed) {
    if (changed.empty()) return {};
    const auto t = [](int n) { return "T" + QString::number(n); };
    if (const NewNumber& n = changed.front(); changed.size() == 1) return Library::tr("%1 is used by %2 already. %3 became %4. Check the number against the magazine.").arg(t(n.from), n.taken, n.name, t(n.to));
    QStringList all;
    for (const NewNumber& n : changed) all << t(n.from) + " → " + t(n.to);
    if (all.size() > 8) all = all.first(8) << "…";
    return Library::tr("Other tools have these numbers already, so the tools got new ones: %1. Check them against the magazine.").arg(all.join(", "));
}
int adoptTool(State& s, const Tool& given, bool newest, const std::set<int>& except, std::vector<NewNumber>* changed) {
    Tool t = given;
    auto same = std::ranges::find(s.tools, t);
    for (const bool number : {true, false}) if (same == s.tools.end())
        same = std::ranges::find_if(s.tools, [&](const Tool& k) { return !except.contains(static_cast<int>(&k - s.tools.data())) && (!number || (k.number == t.number && k.suffix == t.suffix)) && plain(k) == plain(t); });
    const int index = static_cast<int>(same - s.tools.begin());
    if (same != s.tools.end()) { // what it knows about other materials comes along; the numbers that are here stay
        for (const CutData& d : given.data) {
            const auto here = std::ranges::find_if(same->data, [&](const CutData& k) { return k.material == d.material && k.process == d.process; });
            if (here == same->data.end()) same->data.push_back(d); else if (newest) *here = d;
        }
        return index;
    }
    int highest = 0;
    for (const Tool& k : s.tools) highest = std::max(highest, k.number);
    if (const auto used = toolTiles(s); t.tile < 1 || std::ranges::find(used, t.tile) != used.end()) t.tile = s.freeTile(used);
    if (const auto has = std::ranges::find_if(s.tools, [&](const Tool& k) { return k.number == t.number && k.suffix == t.suffix; }); has != s.tools.end()) {
        t.number = std::min(999, highest + 1);
        if (changed) changed->push_back({given.number, t.number, t.suffix, QString::fromStdString(t.name), QString::fromStdString(has->name)});
    }
    s.tools.push_back(t);
    return index;
}
ToolsAlong::ToolsAlong(State& to, const std::vector<Tool>& from) : to_(to), from_(from) {
    for (std::size_t i = 0; i < to.tools.size(); ++i) if (std::ranges::find(from, to.tools[i]) != from.end()) taken_.insert(static_cast<int>(i));
}
int ToolsAlong::operator()(int id) {
    if (id < 0 || id >= static_cast<int>(from_.size())) return 0;
    if (const auto i = known_.find(id); i != known_.end()) return i->second;
    const int index = adoptTool(to_, from_[static_cast<std::size_t>(id)], false, taken_, &changed);
    taken_.insert(index);
    return known_[id] = index;
}
State operationsOnly(const State& s, const std::set<int>& tiles) {
    State n;
    n.setup = s.setup;
    n.setup.ownLength = n.setup.second.ownLength = true; // the length does not follow a part that is not here
    n.setup.info = {};
    n.setup.comment.clear();
    n.stock = s.stock;
    n.second.stock = s.second.stock;
    n.secondZ = s.secondZ;
    n.planes = s.planes;
    n.planeCategories = s.planeCategories;
    std::vector<int> features;
    std::set<int> groups;
    std::set<Uid> models;
    ToolsAlong tool(n, s.tools);
    for (const Operation& o : s.operations) {
        if (!tiles.contains(o.tile)) continue;
        Operation p = o;
        if (usesTool(o.process) && o.toolId >= 0 && o.toolId < static_cast<int>(s.tools.size())) p.toolId = tool(o.toolId);
        features.insert(features.end(), o.features.begin(), o.features.end());
        if (o.model) models.insert(o.model);
        n.operations.push_back(std::move(p));
    }
    std::vector<int> all;
    for (const int f : features) for (const int id : s.sketch.connected(f).features) all.push_back(id);
    for (const int id : s.sketch.withPoints(all)) if (const Element* e = s.sketch.find(id); e && !n.sketch.find(id)) { n.sketch.items.push_back(*e); groups.insert(e->group); }
    n.sketch.nextId = s.sketch.nextId;
    for (Element& e : n.sketch.items) for (int& l : e.links) if (l && !n.sketch.find(l)) l = 0;
    if (!groups.empty()) { n.groups.clear(); for (const Workgroup& g : s.groups) if (groups.contains(g.number)) { n.groups.push_back(g); n.groups.back().stock = false; n.groups.back().category.clear(); } n.activeGroup = n.groups.front().number; }
    for (const Body& b : s.bodies) if (models.contains(b.uid)) n.bodies.push_back(b);
    n.nextUid = s.nextUid;
    return n;
}
std::set<int> addOperations(State& s, const State& from, bool asProcesses, std::vector<NewNumber>* changed) {
    std::set<int> out;
    int link = 0, last = 0;
    ToolsAlong tool(s, from.tools);
    if (asProcesses) {
        for (const ProcessTile& p : s.processes) last = std::max(last, p.tile);
        std::set<std::pair<int, int>> done; // a process that made several operations comes once
        for (const Operation& o : from.operations) {
            if (o.step > 0 && !atPlaces(o.process) && !done.insert({o.link, o.step}).second) continue;
            if (last >= 99) return {}; // there is no room for all of them
            ProcessTile p{++last, true, usesTool(o.process), o};
            p.op.features.clear(); p.op.shape.clear(); p.op.shapeArcs.clear(); p.op.line.clear();
            p.op.mill.from.clear();
            p.op.mill.faces.clear();
            p.op.mill.faceCount = 0;
            p.op.mill.modelChanged = p.op.offShape = false;
            p.op.model = p.op.step = p.op.link = 0;
            asOneCut(p.op);
            p.op.beyondA = p.op.beyondB = 0;
            p.op.off = p.op.mayCutPart = false;
            if (!o.features.empty() || o.model || !o.shape.empty()) p.op.limits = {}; // they came from the shape it was made on
            p.op.toolId = p.hasTool ? tool(o.toolId) : 0;
            settleAim(s, p.op);
            out.insert(p.tile);
            s.processes.push_back(std::move(p));
        }
        if (changed) *changed = tool.changed;
        return out;
    }
    for (const Operation& o : s.operations) { link = std::max(link, o.link); last = std::max(last, o.tile); }
    // Shapes and models come along, in workgroups of their own.
    std::map<int, int> group, plane, model;
    std::map<std::string, std::string> names; // of coordinate systems that had to get another one
    const int ids = s.sketch.nextId;
    const int current = s.activeGroup;
    for (const Element& e : from.sketch.items) {
        if (!group.contains(e.group)) { const Workgroup* g = from.group(e.group); group[e.group] = s.addGroup(g ? g->name : QString()); if (Workgroup* made = s.group(group[e.group])) { made->category.clear(); made->visible = true; } }
        if (!plane.contains(e.plane)) {
            plane[e.plane] = e.plane;
            if (e.plane >= kStandardPlanes) {
                Cs c = from.planes[static_cast<std::size_t>(e.plane)];
                if (c.second) c.origin.Translate(gp_Vec(0, 0, s.secondZ - from.secondZ));
                if (!s.planeCategories.contains(c.category)) c.category.clear();
                const auto here = std::ranges::find_if(s.planes, [&](const Cs& k) { return k.name == c.name && k.second == c.second && k.origin.Distance(c.origin) < 1e-7 && k.h.IsEqual(c.h, 1e-9) && k.v.IsEqual(c.v, 1e-9); });
                plane[e.plane] = static_cast<int>(here - s.planes.begin());
                if (here == s.planes.end()) {
                    const std::string was = c.name;
                    names[was] = c.name = s.freePlaneName(was);
                    s.planes.push_back(c);
                }
            }
        }
        Element n = e;
        n.id += ids;
        for (int& l : n.links) if (l) l += ids;
        n.group = group[e.group];
        n.plane = plane[e.plane];
        s.sketch.nextId = std::max(s.sketch.nextId, n.id + 1);
        s.sketch.items.push_back(std::move(n));
    }
    s.activeGroup = current;
    for (const Body& b : from.bodies) {
        Body n = b;
        if (const auto known = std::ranges::find_if(s.bodies, [&](const Body& k) { return k.shape.IsPartner(b.shape) && k.name == b.name; }); known != s.bodies.end()) { model[b.uid] = known->uid; continue; }
        n.uid = model[b.uid] = s.nextUid++;
        if (b.second) { gp_Trsf t; t.SetTranslation(gp_Vec(0, 0, s.secondZ - from.secondZ)); n.shape = b.shape.Moved(TopLoc_Location(t)); }
        s.bodies.push_back(std::move(n));
    }
    for (const Operation& o : from.operations) {
        Operation n = o;
        n.tile = n.id = ++last;
        if (n.link) n.link += link;
        for (int& f : n.features) f += ids;
        n.model = n.model && model.contains(n.model) ? model[n.model] : 0;
        // Only the models that are milled directly come along.
        if (atPlaces(n.process)) n.mill.from.clear();
        std::erase_if(n.mill.from, [&](const ModelPart& p) { return !model.contains(p.model); });
        for (ModelPart& p : n.mill.from) p.model = model[p.model];
        if (usesTool(o.process)) n.toolId = tool(o.toolId);
        if (const auto i = names.find(n.mill.aimName); i != names.end()) n.mill.aimName = i->second;
        settleAim(s, n);
        out.insert(n.tile);
        s.operations.push_back(std::move(n));
    }
    if (changed) *changed = tool.changed;
    return out;
}

// ---- Files ------------------------------------------------------------------------
QString Library::folder() { return QSettings().value("library", QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/library").toString(); }
QString Library::file(Kind k, const QString& name) { return kindFolder(k) + "/" + name + ending(k); }
QStringList Library::names(Kind k) {
    QStringList out;
    for (const QFileInfo& f : QDir(kindFolder(k)).entryInfoList({"*" + ending(k)}, QDir::Files, QDir::Name | QDir::IgnoreCase)) out << f.completeBaseName();
    return out;
}
namespace {
QString wrongName(const QString& n) {
    static const QRegularExpression bad(R"([/\\:*?"<>|])");
    return n.isEmpty() || n.startsWith('.') || n.endsWith('.') || n.contains(bad) ? Library::tr("Type a name without any of these characters: / \\ : * ? \" < > |") : QString();
}
QString write(const QString& file, const State& content) {
    if (!QDir().mkpath(QFileInfo(file).path())) return Library::tr("The folder cannot be made: %1").arg(QDir::toNativeSeparators(QFileInfo(file).path()));
    Document d;
    d.edit({}, [&](State& s) { s = content; });
    return d.save(file);
}
} // namespace
QString Library::saveTools(const QString& name, const std::set<int>& tiles) {
    if (const QString e = wrongName(name); !e.isEmpty()) return e;
    if (before) before();
    State s;
    if (QFile::exists(file(Tools, name))) { Document d; if (const QString e = d.load(file(Tools, name)); !e.isEmpty()) return e; s.tools = d.state().tools; }
    int n = 0;
    for (const Tool& t : doc_.state().tools) if (tiles.contains(t.tile)) { adoptTool(s, t, true); ++n; }
    if (!n) return tr("Select the tools in the tool list first.");
    if (const QString e = write(file(Tools, name), s); !e.isEmpty()) return e;
    fill(Tools, name);
    return {};
}
QString Library::saveOperations(const QString& name, const std::set<int>& tiles, bool replace) {
    if (const QString e = wrongName(name); !e.isEmpty()) return e;
    if (before) before();
    const State s = operationsOnly(doc_.state(), tiles);
    if (s.operations.empty()) return tr("Select the operations in the operation list first.");
    const QStringList all = names(Operations);
    const auto old = std::ranges::find_if(all, [&](const QString& n) { return n.compare(name, Qt::CaseInsensitive) == 0; });
    if (!replace && old != all.end()) return tr("There is already a file with this name.");
    const QString to = old == all.end() || all.contains(name) ? name : *old; // on Linux two names can differ in this alone
    if (const QString e = write(file(Operations, to), s); !e.isEmpty()) return e;
    fill(Operations, to);
    return {};
}
QString Library::takeTools(const QString& name, const std::vector<int>& rows) {
    Document d;
    if (const QString e = d.load(file(Tools, name)); !e.isEmpty()) return e;
    if (before) before();
    std::set<int> tiles;
    std::vector<NewNumber> changed;
    doc_.edit(tr("Tools from the library"), [&](State& s) {
        const auto& all = d.state().tools;
        for (int i = 0; i < static_cast<int>(all.size()); ++i) if (rows.empty() || std::ranges::find(rows, i) != rows.end()) tiles.insert(s.tools[static_cast<std::size_t>(adoptTool(s, all[static_cast<std::size_t>(i)], false, {}, &changed))].tile);
    });
    emit added(Tools, tiles);
    if (!changed.empty()) emit numbered(changed);
    return {};
}
QString Library::takeOperations(const QString& name, bool asProcesses) {
    Document d;
    if (const QString e = d.load(file(Operations, name)); !e.isEmpty()) return e;
    if (before) before();
    State next = doc_.state();
    std::vector<NewNumber> changed;
    const std::set<int> tiles = addOperations(next, d.state(), asProcesses, &changed);
    if (asProcesses && tiles.empty()) return tr("There is no room for the processes in the process list.");
    doc_.edit(asProcesses ? tr("Processes from the library") : tr("Operations from the library"), [&](State& s) { s = std::move(next); });
    emit added(asProcesses ? 2 : Operations, tiles);
    if (!changed.empty()) emit numbered(changed);
    return {};
}

// ---- The palette --------------------------------------------------------------------
Library::Library(Document& doc, QWidget* owner) : Palette(tr("Library"), owner, true), doc_(doc) {
    place({188, 200});
    connect(this, &Palette::escaped, this, &QWidget::close);
    tabs_ = new QTabWidget;
    body()->addWidget(tabs_);
    build(Tools);
    build(Operations);
    auto* row = new QHBoxLayout;
    auto *where = new QPushButton(tr("Folder…")), *look = new QPushButton(tr("Open the folder"));
    where->setObjectName("libraryFolder");
    setBalloon(where, tr("<b>Folder</b><br>Where the files are. Choose a folder that several computers can reach, such as a network disk, and they all have the same tools and operations."));
    where->setToolTip(tr("Choose where the library is kept, such as a folder that several computers share"));
    look->setToolTip(tr("Shows the files, so that they can be copied to a memory stick or sent"));
    connect(where, &QPushButton::clicked, this, [this] {
        const QString f = QFileDialog::getExistingDirectory(this, tr("Folder of the library"), folder());
        if (f.isEmpty()) return;
        QSettings().setValue("library", f);
        fill(Tools);
        fill(Operations);
    });
    connect(look, &QPushButton::clicked, this, [this] { const QString f = kindFolder(static_cast<Kind>(tabs_->currentIndex())); QDir().mkpath(f); openOutside(f); });
    row->addWidget(where);
    row->addWidget(look);
    row->addStretch(1);
    body()->addLayout(row);
    connect(this, &Palette::visibilityChanged, this, [this](bool on) { if (on) { fill(Tools); fill(Operations); } });
    connect(&doc_, &Document::changed, this, [this] { if (isVisible()) markHere(); });
}
void Library::build(Kind k) {
    Page& p = pages_[k];
    p.widget = new QWidget;
    auto* l = new QVBoxLayout(p.widget);
    const QString id = k == Tools ? "tools" : "operations";
    p.files = new QComboBox;
    p.files->setObjectName(id + "File");
    p.files->setToolTip(k == Tools ? tr("The tool list, which is one file") : tr("The operations that were saved together, which is one file"));
    p.files->setAccessibleName(tr("File"));
    p.search = new QLineEdit;
    p.search->setAccessibleName(tr("Search"));
    p.search->setPlaceholderText(tr("Search by name, number, type or holder"));
    p.search->setClearButtonEnabled(true);
    p.search->setVisible(k == Tools);
    p.list = new QListWidget;
    p.list->setObjectName(id + "List");
    p.list->setIconSize({34, 34});
    if (k == Tools) twoLines(p.list);
    p.list->setSelectionMode(k == Tools ? QAbstractItemView::ExtendedSelection : QAbstractItemView::NoSelection);
    p.list->setMinimumSize(390, 230);
    setBalloon(p.list, k == Tools ? tr("<b>Tools in the file</b><br>Double-click a tool to put it in the tool list of the part. Select several and press the button to take them all.")
                                  : tr("<b>Operations in the file</b><br>As operations they keep their shapes, and the toolpaths are calculated on the stock of this part. As processes they are used on another shape, with the same tools and settings."));
    p.empty = new QLabel(k == Tools ? tr("Select tools in the tool list, and save them here to use them in other parts and on other computers.") : tr("Select operations in the operation list, and save them here with their tools."));
    p.empty->setWordWrap(true);
    setLook(p.empty, "dim");
    auto* top = new QHBoxLayout;
    top->addWidget(p.files, 1);
    auto* more = iconButton(uiIcon("operations"), tr("More"), tr("Rename or delete the file, bring in one from another computer, or make a copy to share."), 16);
    connect(more, &QToolButton::clicked, this, [this, k, more] { menu(k, more->mapToGlobal(QPoint(0, more->height()))); });
    top->addWidget(more);
    l->addLayout(top);
    l->addWidget(p.search);
    l->addWidget(p.empty);
    l->addWidget(p.list, 1);
    auto* row = new QHBoxLayout;
    const auto button = [&](const char* name, const QString& text, const QString& tip, auto f) { auto* b = new QPushButton(text); b->setObjectName(name); b->setToolTip(tip); connect(b, &QPushButton::clicked, this, f); row->addWidget(b); };
    if (k == Tools) {
        const auto take = [this] {
            std::vector<int> rows;
            for (const auto* i : pages_[Tools].list->selectedItems()) rows.push_back(i->data(Qt::UserRole).toInt());
            if (!pages_[Tools].files->currentText().isEmpty()) report(takeTools(pages_[Tools].files->currentText(), rows));
        };
        button("takeTools", tr("Put in the tool list"), tr("The selected tools, or all of them when none is selected"), take);
        connect(p.list, &QListWidget::itemDoubleClicked, this, [this](const QListWidgetItem* i) { report(takeTools(pages_[Tools].files->currentText(), {i->data(Qt::UserRole).toInt()})); });
        button("saveTools", tr("Save the selected tools…"), tr("Saves the tools that are selected in the tool list of the part"), [this] { askAndSave(Tools); });
    } else {
        button("takeOperations", tr("Put last as operations"), tr("With the shapes they were made on, in workgroups of their own"), [this] { if (const QString n = pages_[Operations].files->currentText(); !n.isEmpty()) report(takeOperations(n, false)); });
        button("takeProcesses", tr("Put in the process list"), tr("Only tools and settings, to be used on another shape"), [this] { if (const QString n = pages_[Operations].files->currentText(); !n.isEmpty()) report(takeOperations(n, true)); });
        button("saveOperations", tr("Save the selected operations…"), tr("Saves the operations that are selected in the operation list, with their tools and shapes"), [this] { askAndSave(Operations); });
    }
    l->addLayout(row);
    connect(p.files, &QComboBox::currentIndexChanged, this, [this, k] { showList(k); });
    connect(p.search, &QLineEdit::textChanged, this, [this, k] { showList(k); });
    tabs_->addTab(p.widget, k == Tools ? tr("Tools") : tr("Operations"));
}
void Library::show(Kind k) { tabs_->setCurrentIndex(k); open(); activateWindow(); }
void Library::fill(Kind k, const QString& choose) {
    Page& p = pages_[k];
    const QString now = choose.isEmpty() ? p.files->currentText() : choose;
    { const QSignalBlocker quiet(p.files); p.files->clear(); p.files->addItems(names(k)); p.files->setCurrentIndex(std::max(p.files->count() ? 0 : -1, p.files->findText(now))); }
    showList(k);
}
void Library::showList(Kind k) {
    Page& p = pages_[k];
    p.list->clear();
    const QString name = p.files->currentText();
    p.empty->setVisible(name.isEmpty());
    p.files->setEnabled(!name.isEmpty());
    if (name.isEmpty()) return;
    Document d;
    if (const QString e = d.load(file(k, name)); !e.isEmpty()) { p.empty->setText(e); p.empty->show(); return; }
    const State& s = d.state();
    const auto add = [&](const QIcon& icon, const QString& text, const QString& tip, int row) { auto* i = new QListWidgetItem(icon, text, p.list); i->setData(Qt::UserRole, row); i->setToolTip(tip); i->setSizeHint({0, 42}); };
    if (k == Tools) {
        shown_ = s.tools;
        std::vector<int> rows(shown_.size()); // in the file they lie as they were saved
        std::iota(rows.begin(), rows.end(), 0);
        std::ranges::stable_sort(rows, {}, [this](int i) { const Tool& t = shown_[static_cast<std::size_t>(i)]; return std::pair(t.number, t.suffix); });
        for (const int i : rows) {
            const Tool& t = shown_[static_cast<std::size_t>(i)];
            const QString about = toolAbout(t, !doc_.state().machine || doc_.state().machine->turns()) + (t.material.empty() ? QString() : "  ·  " + tr("grade %1").arg(QString::fromStdString(t.material)));
            if (!(toolLine(t) + "  " + about).contains(p.search->text().trimmed(), Qt::CaseInsensitive)) continue;
            add(toolIcon(t), toolLine(t), about, i);
            p.list->item(p.list->count() - 1)->setData(kSecondLine, about);
        }
        markHere();
    } else for (const Operation& o : s.operations) {
        const bool tool = usesTool(o.process) && o.toolId >= 0 && o.toolId < static_cast<int>(s.tools.size());
        add(processIcon(o.process), operationName(o) + (tool ? "   " + toolLine(s.tools[static_cast<std::size_t>(o.toolId)]) : QString()) + (o.comment.empty() ? QString() : "   " + QString::fromStdString(o.comment)), {}, o.tile);
    }
}
void Library::markHere() {
    const auto& here = doc_.state().tools;
    for (int r = 0; r < pages_[Tools].list->count(); ++r) {
        auto* i = pages_[Tools].list->item(r);
        const bool there = std::ranges::contains(here, plain(shown_[static_cast<std::size_t>(i->data(Qt::UserRole).toInt())]), plain);
        if (i->data(kDone).toBool() == there) continue;
        i->setData(kDone, there);
        i->setToolTip(i->data(kSecondLine).toString() + (there ? "\n" + tr("It is in the tool list of the part already.") : QString()));
    }
}
QString Library::askName(const QString& title, const QString& now) {
    bool ok = false;
    const QString n = QInputDialog::getText(this, title, tr("Name"), QLineEdit::Normal, now, &ok).trimmed();
    return ok ? n : QString();
}
void Library::askAndSave(Kind k) {
    const auto tiles = chosen ? chosen(k) : std::set<int>{};
    if (tiles.empty()) return report(k == Tools ? tr("Select the tools in the tool list first.") : tr("Select the operations in the operation list first."));
    const QString name = askName(k == Tools ? tr("Save tools in the list") : tr("Save operations"), k == Tools ? pages_[k].files->currentText() : QString());
    if (name.isEmpty()) return;
    if (k == Tools) return report(saveTools(name, tiles));
    const bool there = names(k).contains(name, Qt::CaseInsensitive);
    if (there && QMessageBox::question(this, "NordCAM", tr("%1 exists already. Replace it?").arg(name)) != QMessageBox::Yes) return;
    report(saveOperations(name, tiles, there));
}
void Library::menu(Kind k, QPoint at) {
    QMenu m;
    const QString name = pages_[k].files->currentText();
    m.addAction(tr("Bring in a file…"), this, [this, k] {
        const QString f = QFileDialog::getOpenFileName(this, tr("Bring in a file"), QSettings().value("folder", QDir::homePath()).toString(), filter(k));
        if (f.isEmpty()) return;
        Document d;
        if (const QString e = d.load(f); !e.isEmpty()) return report(e);
        QString n = QFileInfo(f).completeBaseName();
        for (int i = 2; QFile::exists(file(k, n)); ++i) n = QFileInfo(f).completeBaseName() + QStringLiteral(" (%1)").arg(i);
        QDir().mkpath(kindFolder(k));
        if (!QFile::copy(f, file(k, n))) return report(tr("The file could not be copied."));
        fill(k, n);
    });
    m.addAction(tr("Make a copy to share…"), this, [this, k, name] {
        QString f = QFileDialog::getSaveFileName(this, tr("Make a copy to share"), QSettings().value("folder", QDir::homePath()).toString() + "/" + name + ending(k), filter(k));
        if (f.isEmpty() || QFileInfo(f) == QFileInfo(file(k, name))) return;
        if (!f.endsWith(ending(k), Qt::CaseInsensitive)) f += ending(k); // and then nothing is replaced
        else QFile::remove(f); // the dialog has asked already
        if (!QFile::copy(file(k, name), f)) report(tr("The file could not be copied."));
    })->setEnabled(!name.isEmpty());
    m.addSeparator();
    if (k == Tools) m.addAction(tr("Remove the selected tools from the file"), this, [this, name] {
        std::set<int> gone;
        for (const auto* i : pages_[Tools].list->selectedItems()) gone.insert(i->data(Qt::UserRole).toInt());
        Document d;
        if (const QString e = d.load(file(Tools, name)); !e.isEmpty()) return report(e);
        State s;
        for (int i = 0; i < static_cast<int>(d.state().tools.size()); ++i) if (!gone.contains(i)) s.tools.push_back(d.state().tools[static_cast<std::size_t>(i)]);
        report(write(file(Tools, name), s));
        showList(Tools);
    })->setEnabled(!pages_[Tools].list->selectedItems().isEmpty());
    m.addAction(tr("Rename…"), this, [this, k, name] {
        const QString n = askName(tr("Rename"), name);
        if (n.isEmpty() || n == name) return;
        if (const QString e = wrongName(n); !e.isEmpty()) return report(e);
        if (!QFile::rename(file(k, name), file(k, n))) return report(tr("There is already a file with this name."));
        fill(k, n);
    })->setEnabled(!name.isEmpty());
    m.addAction(tr("Delete…"), this, [this, k, name] {
        if (QMessageBox::question(this, "NordCAM", tr("Delete %1 from the library?").arg(name)) != QMessageBox::Yes) return;
        if (!QFile::moveToTrash(file(k, name))) return report(tr("The file could not be deleted."));
        fill(k);
    })->setEnabled(!name.isEmpty());
    m.exec(at);
}
