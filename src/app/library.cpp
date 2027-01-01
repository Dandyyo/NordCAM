#include "library.hpp"
#include "dialogs.hpp"
#include "editor.hpp"
#include "icons.hpp"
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
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QTabWidget>
#include <algorithm>

using namespace nc;

namespace {
QString ending(Library::Kind k) { return k == Library::Tools ? QStringLiteral(".ncamtools") : QStringLiteral(".ncamops"); }
QString kindFolder(Library::Kind k) { return Library::folder() + (k == Library::Tools ? "/tools" : "/operations"); }
QString filter(Library::Kind k) { return k == Library::Tools ? Library::tr("NordCAM tools (*.ncamtools)") : Library::tr("NordCAM operations (*.ncamops)"); }
std::vector<int> toolTiles(const State& s) { std::vector<int> out; for (const Tool& t : s.tools) out.push_back(t.tile); return out; }
Tool plain(Tool t) { t.tile = t.number = t.suffix = 0; t.comment.clear(); t.data.clear(); return t; }
QString toolLine(const Tool& t) { return QStringLiteral("T%1  %2").arg(t.number).arg(QString::fromStdString(t.name)); }
} // namespace

int adoptTool(State& s, const Tool& given, bool newest) {
    Tool t = given;
    auto same = std::ranges::find(s.tools, t);
    if (same == s.tools.end()) same = std::ranges::find_if(s.tools, [&](const Tool& k) { return plain(k) == plain(t); });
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
    if (std::ranges::any_of(s.tools, [&](const Tool& k) { return k.number == t.number && k.suffix == t.suffix; })) t.number = std::min(999, highest + 1);
    s.tools.push_back(t);
    return index;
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
    for (const Operation& o : s.operations) {
        if (!tiles.contains(o.tile)) continue;
        Operation p = o;
        if (usesTool(o.process) && o.toolId >= 0 && o.toolId < static_cast<int>(s.tools.size())) p.toolId = adoptTool(n, s.tools[static_cast<std::size_t>(o.toolId)]);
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
std::set<int> addOperations(State& s, const State& from, bool asProcesses) {
    std::set<int> out;
    int link = 0, last = 0;
    if (asProcesses) {
        for (const ProcessTile& p : s.processes) last = std::max(last, p.tile);
        std::set<std::pair<int, int>> done; // a process that made several operations comes once
        for (const Operation& o : from.operations) {
            if (o.step > 0 && !atPlaces(o.process) && !done.insert({o.link, o.step}).second) continue;
            if (last >= 99) break;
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
            p.op.toolId = p.hasTool && o.toolId >= 0 && o.toolId < static_cast<int>(from.tools.size()) ? adoptTool(s, from.tools[static_cast<std::size_t>(o.toolId)]) : 0;
            out.insert(p.tile);
            s.processes.push_back(std::move(p));
        }
        return out;
    }
    for (const Operation& o : s.operations) { link = std::max(link, o.link); last = std::max(last, o.tile); }
    // Shapes and models come along, in workgroups of their own.
    std::map<int, int> group, plane, model;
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
                plane[e.plane] = static_cast<int>(s.planes.size());
                s.planes.push_back(c);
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
        if (usesTool(o.process)) n.toolId = o.toolId >= 0 && o.toolId < static_cast<int>(from.tools.size()) ? adoptTool(s, from.tools[static_cast<std::size_t>(o.toolId)]) : 0;
        out.insert(n.tile);
        s.operations.push_back(std::move(n));
    }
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
    if (!replace && names(Operations).contains(name, Qt::CaseInsensitive)) return tr("There is already a file with this name.");
    if (const QString e = write(file(Operations, name), s); !e.isEmpty()) return e;
    fill(Operations, name);
    return {};
}
QString Library::takeTools(const QString& name, const std::vector<int>& rows) {
    Document d;
    if (const QString e = d.load(file(Tools, name)); !e.isEmpty()) return e;
    if (before) before();
    std::set<int> tiles;
    doc_.edit(tr("Tools from the library"), [&](State& s) {
        const auto& all = d.state().tools;
        for (int i = 0; i < static_cast<int>(all.size()); ++i) if (rows.empty() || std::ranges::find(rows, i) != rows.end()) tiles.insert(s.tools[static_cast<std::size_t>(adoptTool(s, all[static_cast<std::size_t>(i)]))].tile);
    });
    emit added(Tools, tiles);
    return {};
}
QString Library::takeOperations(const QString& name, bool asProcesses) {
    Document d;
    if (const QString e = d.load(file(Operations, name)); !e.isEmpty()) return e;
    if (before) before();
    std::set<int> tiles;
    doc_.edit(asProcesses ? tr("Processes from the library") : tr("Operations from the library"), [&](State& s) { tiles = addOperations(s, d.state(), asProcesses); });
    emit added(asProcesses ? 2 : Operations, tiles);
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
    p.search->setPlaceholderText(tr("Search by name, number or holder"));
    p.search->setClearButtonEnabled(true);
    p.search->setVisible(k == Tools);
    p.list = new QListWidget;
    p.list->setObjectName(id + "List");
    p.list->setIconSize({34, 34});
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
        for (int i = 0; i < static_cast<int>(s.tools.size()); ++i) {
            const Tool& t = s.tools[static_cast<std::size_t>(i)];
            const QString about = QStringList{toolKindName(t.kind), QString::fromStdString(t.holder), QString::fromStdString(t.material), QString::fromStdString(t.comment)}.filter(QRegularExpression(".")).join("  ·  ");
            if (const QString text = toolLine(t) + "  " + about; text.contains(p.search->text().trimmed(), Qt::CaseInsensitive)) add(toolIcon(t), toolLine(t), about, i);
        }
    } else for (const Operation& o : s.operations) {
        const bool tool = usesTool(o.process) && o.toolId >= 0 && o.toolId < static_cast<int>(s.tools.size());
        add(processIcon(o.process), operationName(o) + (tool ? "   " + toolLine(s.tools[static_cast<std::size_t>(o.toolId)]) : QString()) + (o.comment.empty() ? QString() : "   " + QString::fromStdString(o.comment)), {}, o.tile);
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
