#include "mainwindow.hpp"
#include "core/post.hpp"
#include "core/turning.hpp"
#include "editor.hpp"
#include "icons.hpp"
#include <BRep_Tool.hxx>
#include <QActionGroup>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QDir>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenuBar>
#include <QMessageBox>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QSlider>
#include <QStatusBar>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidget>
#include <QtConcurrentRun>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <QApplication>
#include <TopTools_ShapeMapHasher.hxx>
#include <algorithm>

using namespace nc;

namespace {
constexpr int kKind = Qt::UserRole, kId = Qt::UserRole + 1;
enum Node { kBody = 1, kGroup, kPlane };
struct Wait {
    Wait() { QApplication::setOverrideCursor(Qt::WaitCursor); }
    ~Wait() { QApplication::restoreOverrideCursor(); }
    Wait(const Wait&) = delete;
    Wait& operator=(const Wait&) = delete;
};
QString num(double v) { QString s = QString::number(v, 'f', 3); s.remove(QRegularExpression("\\.?0+$")); return s == "-0" ? "0" : s; }
gp_Trsf transform(const cad::Plane& p, const MoveValues& v, double times) {
    gp_Trsf t;
    const std::array dirs{p.h, p.v, p.normal()};
    for (std::size_t i = 0; i < 3; ++i) {
        if (v.angle[i] == 0) continue;
        gp_Trsf r;
        r.SetRotation(gp_Ax1(p.origin, dirs[i]), radians(v.angle[i] * times));
        t.PreMultiply(r);
    }
    gp_Trsf m;
    m.SetTranslation((gp_Vec(p.h) * v.offset[0] + gp_Vec(p.v) * v.offset[1] + gp_Vec(p.normal()) * v.offset[2]) * times);
    t.PreMultiply(m);
    return t;
}
} // namespace

MainWindow::MainWindow(Document& doc) : doc_(doc), viewer_(new Viewer) {
    setCentralWidget(viewer_);
    setDockOptions(AnimatedDocks | AllowNestedDocks | AllowTabbedDocks);
    buildMenus();
    buildDocks();
    cursor_ = new QLabel;
    info_ = new QLabel;
    hint_ = new QLabel;
    typed_ = new QLineEdit;
    typed_->setMaximumWidth(150);
    typed_->hide();
    statusBar()->addWidget(hint_);
    statusBar()->addWidget(typed_);
    statusBar()->addWidget(info_, 1);
    statusBar()->addPermanentWidget(cursor_);
    connect(typed_, &QLineEdit::returnPressed, this, &MainWindow::typedPoint);
    connect(viewer_, &Viewer::pointClicked, this, &MainWindow::drawPoint);
    connect(viewer_, &Viewer::drawingFinished, this, [this] { if (clicked_.empty()) startDraw(Draw::None); else clicked_.clear(); });
    connect(viewer_, &Viewer::cursorMoved, this, [this](Point p, bool lathe) {
        cursor_->setText(lathe ? QStringLiteral("Z %1   X ⌀%2").arg(p.z, 0, 'f', 3).arg(p.x * 2, 0, 'f', 3) : QStringLiteral("H %1   V %2").arg(p.z, 0, 'f', 3).arg(p.x, 0, 'f', 3));
    });
    connect(viewer_, &Viewer::selectionChanged, this, [this] {
        const auto s = viewer_->selection();
        QString t;
        if (s.shapes.size() + s.geometry.size() > 0) t = tr("%1 selected").arg(s.shapes.size() + s.geometry.size());
        if (s.geometry.size() == 1 && s.shapes.empty()) {
            const Segment& g = doc_.state().geometry[static_cast<std::size_t>(s.geometry[0])].seg;
            t += g.center ? "   R" + num(g.radius()) : "   L" + num(distance(g.a, g.b));
        }
        info_->setText(t);
    });
    connect(&doc_, &Document::changed, this, &MainWindow::refresh);
    connect(&watcher_, &QFutureWatcherBase::finished, this, [this] {
        if (again_) { again_ = false; recalculate(); return; }
        results_ = watcher_.result();
        showResults();
    });
    timer_.setInterval(40);
    connect(&timer_, &QTimer::timeout, this, [this] {
        if (slider_->value() >= slider_->maximum()) { play_->setChecked(false); return; }
        slider_->setValue(slider_->value() + 1);
    });
    resize(1440, 900);
    refresh();
}
MainWindow::~MainWindow() {
    doc_.disconnect(this);
    watcher_.disconnect(this);
    watcher_.waitForFinished();
}

void MainWindow::error(const QString& text) { QMessageBox::warning(this, "NordCAM", text); }

QString MainWindow::askFile(bool save, const QString& title, const QString& filter, const QString& name) {
    QSettings s;
    const QString dir = s.value("folder", QDir::homePath()).toString();
    const QString f = save ? QFileDialog::getSaveFileName(this, title, dir + "/" + name, filter) : QFileDialog::getOpenFileName(this, title, dir, filter);
    if (!f.isEmpty()) s.setValue("folder", QFileInfo(f).path());
    return f;
}

void MainWindow::buildMenus() {
    const QString project = tr("NordCAM part (*.ncam)");
    const QString models = tr("Models (*.step *.stp *.stl *.igs *.iges *.brep)");
    auto* bar = addToolBar(tr("Commands"));
    bar->setObjectName("commands");
    bar->setMovable(false);
    auto* file = menuBar()->addMenu(tr("&File"));
    file->addAction(tr("New"), QKeySequence::New, this, [this] { if (confirmDiscard()) doc_.reset(); });
    bar->addAction(file->addAction(tr("Open…"), QKeySequence::Open, this, [=, this] {
        if (!confirmDiscard()) return;
        if (const QString f = askFile(false, tr("Open"), project); !f.isEmpty()) if (const QString e = doc_.load(f); !e.isEmpty()) error(e);
    }));
    bar->addAction(file->addAction(tr("Save"), QKeySequence::Save, this, [this] { save(false); }));
    file->addAction(tr("Save as…"), QKeySequence::SaveAs, this, [this] { save(true); });
    file->addSeparator();
    bar->addAction(file->addAction(tr("Import model…"), QKeySequence("Ctrl+I"), this, [=, this] {
        if (const QString f = askFile(false, tr("Import model"), models); !f.isEmpty()) importModel(f);
    }));
    file->addAction(tr("Export model…"), QKeySequence("Ctrl+E"), this, [this] {
        if (const QString f = askFile(true, tr("Export model"), "STEP (*.step);;STL (*.stl);;BREP (*.brep)", doc_.state().setup.name + ".step"); !f.isEmpty()) exportModel(f);
    });
    file->addSeparator();
    file->addAction(tr("Settings…"), this, [this] { if (editSettings(this)) emit languageChanged(); });
    file->addAction(tr("Quit"), QKeySequence::Quit, this, &QWidget::close);

    auto* edit = menuBar()->addMenu(tr("&Edit"));
    undo_ = edit->addAction(tr("Undo"), QKeySequence::Undo, &doc_, &Document::undo);
    redo_ = edit->addAction(tr("Redo"), QKeySequence::Redo, &doc_, &Document::redo);
    bar->addSeparator();
    bar->addAction(undo_);
    bar->addAction(redo_);
    edit->addSeparator();
    edit->addAction(tr("Move and rotate…"), QKeySequence("Ctrl+M"), this, [this] {
        const State& s = doc_.state();
        if (const auto v = askMove(this, QString::fromStdString(s.planes[static_cast<std::size_t>(s.activePlane)].name))) moveSelection(*v);
    });
    edit->addAction(tr("Delete"), QKeySequence::Delete, this, &MainWindow::deleteSelected);
    edit->addAction(tr("Select nothing"), viewer_, &Viewer::clearSelection);

    auto* view = menuBar()->addMenu(tr("&View"));
    bar->addSeparator();
    bar->addAction(view->addAction(tr("Show all"), QKeySequence("F"), viewer_, &Viewer::fitAll));
    view->addAction(tr("Lathe plane"), QKeySequence("1"), this, [this] { viewer_->setView(gp_Dir(0, 1, 0), gp_Dir(1, 0, 0)); });
    view->addAction(tr("End face"), QKeySequence("2"), this, [this] { viewer_->setView(gp_Dir(0, 0, 1), gp_Dir(1, 0, 0)); });
    view->addAction(tr("From above"), QKeySequence("3"), this, [this] { viewer_->setView(gp_Dir(1, 0, 0), gp_Dir(0, -1, 0)); });
    view->addAction(tr("Isometric"), QKeySequence("4"), this, [this] { viewer_->setView(gp_Dir(0.45, 1, 0.55), gp_Dir(1, 0, 0)); });
    view->addAction(tr("Look straight at the active plane"), QKeySequence("5"), this, [this] { viewer_->lookAt(doc_.state().planes[static_cast<std::size_t>(doc_.state().activePlane)]); });
    view->addSeparator();
    auto* solids = view->addAction(tr("Show models"));
    solids->setCheckable(true);
    solids->setChecked(true);
    connect(solids, &QAction::toggled, this, [this](bool on) { viewer_->setBodiesVisible(on); viewer_->show(doc_.state()); });
    paths_ = view->addAction(tr("Show toolpaths"));
    paths_->setCheckable(true);
    paths_->setChecked(true);
    connect(paths_, &QAction::toggled, this, &MainWindow::showResults);
    bar->addAction(solids);
    bar->addAction(paths_);
    bar->addSeparator();
    auto* picks = new QActionGroup(this);
    const auto pick = [&](const QString& t, PickMode m, bool on = false) {
        auto* a = bar->addAction(t, this, [this, m] { viewer_->setPickMode(m); });
        a->setCheckable(true);
        a->setChecked(on);
        a->setToolTip(tr("What a click selects"));
        picks->addAction(a);
    };
    pick(tr("Models"), PickMode::Bodies);
    pick(tr("Faces"), PickMode::Faces, true);
    pick(tr("Edges"), PickMode::Edges);
    pick(tr("Points"), PickMode::Points);
    bar->addSeparator();
    bar->addAction(tr("Document control"), this, [this] {
        Setup s = doc_.state().setup;
        const QStringList posts = QDir(postDir()).entryList({"*.lua"}, QDir::Files);
        if (editSetup(this, s, posts)) doc_.edit(tr("Document control"), [&](State& n) { n.setup = s; });
    });
    bar->addAction(tr("Post"), this, [this] {
        if (const QString f = askFile(true, tr("Save the NC program"), tr("NC programs (*.EIA *.nc *.txt);;All files (*)"), doc_.state().setup.name + ".EIA"); !f.isEmpty() && post(f))
            if (const QString e = openInEditor(f, this); !e.isEmpty()) error(e);
    });

    auto* cam = menuBar()->addMenu(tr("&Machining"));
    cam->addAction(tr("Use as finished part"), this, &MainWindow::usePart);
    auto* st = cam->addMenu(tr("Stock"));
    st->addAction(tr("From the selected model or workgroup"), this, &MainWindow::useStock);
    st->addAction(tr("Cylinder from document control"), this, [this] { doc_.edit(tr("Stock"), [](State& s) { s.stockFrom = Source::Cylinder; s.stock.clear(); }); });
    cam->addAction(tr("Make a model of the simulated stock"), this, &MainWindow::stockToModel);
    cam->addSeparator();
    cam->addAction(tr("Edit the post processor…"), this, [this] {
        if (const QString e = openInEditor(postDir() + "/" + doc_.state().setup.post, this); !e.isEmpty()) error(e);
    });
    menuBar()->addMenu(tr("&Help"))->addAction(tr("About"), this, [this] {
        QMessageBox::about(this, "NordCAM", "<b>NordCAM " + QCoreApplication::applicationVersion() + "</b><br>" + tr("CAM for turning on the Mazak Integrex i-450H S.") + "<br>"
            + tr("Always check a new program with a dry run on the machine. Toolholders are not checked for collisions."));
    });
}

void MainWindow::buildDocks() {
    const auto dock = [this](const QString& title, const char* id, QWidget* w, Qt::DockWidgetArea area) {
        auto* d = new QDockWidget(title, this);
        d->setObjectName(id);
        d->setWidget(w);
        d->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);
        addDockWidget(area, d);
        return d;
    };
    const auto palette = [this](const std::vector<std::pair<QString, std::function<void()>>>& items) {
        auto* w = new QWidget;
        auto* g = new QGridLayout(w);
        g->setSpacing(3);
        g->setContentsMargins(4, 4, 4, 4);
        int i = 0;
        for (const auto& [text, f] : items) {
            auto* b = new QToolButton;
            b->setText(text);
            b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
            connect(b, &QToolButton::clicked, this, f);
            g->addWidget(b, i / 2, i % 2);
            ++i;
        }
        g->setRowStretch(i / 2 + 1, 1);
        return w;
    };

    tree_ = new QTreeWidget;
    tree_->setHeaderHidden(true);
    tree_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    tree_->setContextMenuPolicy(Qt::ActionsContextMenu);
    connect(tree_, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem* it) {
        if (filling_) return;
        const int kind = it->data(0, kKind).toInt(), id = it->data(0, kId).toInt();
        const bool on = it->checkState(0) == Qt::Checked;
        // Rebuilding the tree inside its own signal is not safe.
        QMetaObject::invokeMethod(this, [this, kind, id, on] {
            doc_.edit(tr("Visibility"), [&](State& s) {
                if (kind == kGroup) s.groups[static_cast<std::size_t>(id)].visible = on;
                if (kind == kBody) for (Body& b : s.bodies) if (b.uid == id) b.visible = on;
            });
        }, Qt::QueuedConnection);
    });
    connect(tree_, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* it) {
        const int kind = it->data(0, kKind).toInt(), id = it->data(0, kId).toInt();
        QMetaObject::invokeMethod(this, [this, kind, id] {
            if (kind == kGroup) doc_.edit(tr("Active workgroup"), [&](State& s) { s.activeGroup = id; s.groups[static_cast<std::size_t>(id)].visible = true; });
            if (kind == kPlane) doc_.edit(tr("Active coordinate system"), [&](State& s) { s.activePlane = id; });
        }, Qt::QueuedConnection);
    });
    const auto treeAction = [this](const QString& text, auto f) { auto* a = new QAction(text, tree_); connect(a, &QAction::triggered, this, f); tree_->addAction(a); };
    treeAction(tr("Use as finished part"), [this] { usePart(); });
    treeAction(tr("Use as stock"), [this] { useStock(); });
    treeAction(tr("Move and rotate…"), [this] {
        const State& s = doc_.state();
        if (const auto v = askMove(this, QString::fromStdString(s.planes[static_cast<std::size_t>(s.activePlane)].name))) moveSelection(*v);
    });
    treeAction(tr("Rename…"), [this] {
        auto* it = tree_->currentItem();
        if (!it || !it->parent()) return;
        const int kind = it->data(0, kKind).toInt(), id = it->data(0, kId).toInt();
        const State& s = doc_.state();
        const QString old = kind == kBody ? s.body(id)->name : kind == kGroup ? s.groups[static_cast<std::size_t>(id)].name : QString::fromStdString(s.planes[static_cast<std::size_t>(id)].name);
        bool ok = false;
        const QString name = QInputDialog::getText(this, tr("Rename"), tr("Name"), QLineEdit::Normal, old, &ok).trimmed();
        if (!ok || name.isEmpty()) return;
        doc_.edit(tr("Rename"), [&](State& n) {
            if (kind == kBody) for (Body& b : n.bodies) if (b.uid == id) b.name = name;
            if (kind == kGroup) n.groups[static_cast<std::size_t>(id)].name = name;
            if (kind == kPlane) n.planes[static_cast<std::size_t>(id)].name = name.toStdString();
        });
    });
    treeAction(tr("New workgroup"), [this] { newGroup({}); });
    treeAction(tr("Delete"), [this] { deleteSelected(); });
    auto* parts = dock(tr("Parts"), "parts", tree_, Qt::LeftDockWidgetArea);

    auto* geo = dock(tr("Geometry"), "geometry", palette({
        {tr("Point"), [this] { startDraw(Draw::Point); }}, {tr("Line"), [this] { startDraw(Draw::Line); }},
        {tr("Arc"), [this] { startDraw(Draw::Arc); }}, {tr("Circle"), [this] { startDraw(Draw::Circle); }},
        {tr("Rectangle"), [this] { startDraw(Draw::Rectangle); }}, {tr("Join corner"), [this] { corner(0); }},
        {tr("Fillet corner"), [this] { corner(1); }}, {tr("Chamfer corner"), [this] { corner(2); }},
        {tr("Move and rotate…"), [this] { const State& s = doc_.state(); if (const auto v = askMove(this, QString::fromStdString(s.planes[static_cast<std::size_t>(s.activePlane)].name))) moveSelection(*v); }},
        {tr("New workgroup"), [this] { newGroup({}); }},
        {tr("Section of model"), [this] { takeGeometry(Take::Section); }}, {tr("Turned outline"), [this] { takeGeometry(Take::Spun); }},
        {tr("From selection"), [this] { takeGeometry(Take::Picked); }}, {tr("New CS…"), [this] { newPlane(0); }},
        {tr("CS from face"), [this] { newPlane(1); }}, {tr("CS from 3 points"), [this] { newPlane(2); }},
    }), Qt::LeftDockWidgetArea);
    using cad::Boolean;
    auto* sol = dock(tr("Solids"), "solids", palette({
        {tr("Cylinder"), [this] {
            const auto v = askNumbers(this, tr("Cylinder"), {{tr("Diameter"), 50, 0.01}, {tr("Length"), 100, 0.01}, {tr("Front face Z"), 0}});
            if (!v) return;
            if (const auto s = cad::cylinder((*v)[0], (*v)[1], (*v)[2] - (*v)[1])) doc_.edit(tr("Cylinder"), [&](State& n) { n.addBody(tr("Cylinder"), *s); }); else error(s.error());
        }},
        {tr("Box"), [this] {
            const auto v = askNumbers(this, tr("Box"), {{"X", 50, 0.01}, {"Y", 50, 0.01}, {"Z", 50, 0.01}, {tr("Front face Z"), 0}});
            if (!v) return;
            if (const auto s = cad::box((*v)[0], (*v)[1], (*v)[2], {-(*v)[0] / 2, -(*v)[1] / 2, (*v)[3] - (*v)[2]})) doc_.edit(tr("Box"), [&](State& n) { n.addBody(tr("Box"), *s); }); else error(s.error());
        }},
        {tr("Revolve"), [this] { solidFromGeometry(true); }}, {tr("Extrude"), [this] { solidFromGeometry(false); }},
        {tr("Add"), [this] { combine(Boolean::Add); }}, {tr("Subtract"), [this] { combine(Boolean::Cut); }},
        {tr("Common"), [this] { combine(Boolean::Common); }},
        {tr("Align to spindle"), [this] { changeBody(tr("Align to spindle"), [](const TopoDS_Shape& s) { return cad::alignToSpindle(s); }); }},
        {tr("Fillet"), [this] { edges(true); }}, {tr("Chamfer"), [this] { edges(false); }},
        {tr("Move and rotate…"), [this] { const State& s = doc_.state(); if (const auto v = askMove(this, QString::fromStdString(s.planes[static_cast<std::size_t>(s.activePlane)].name))) moveSelection(*v); }},
        {tr("Mirror X"), [this] { changeBody(tr("Mirror X"), [](const TopoDS_Shape& s) { return cad::mirror(s, 'X'); }); }},
        {tr("Mirror Y"), [this] { changeBody(tr("Mirror Y"), [](const TopoDS_Shape& s) { return cad::mirror(s, 'Y'); }); }},
        {tr("Mirror Z"), [this] { changeBody(tr("Mirror Z"), [](const TopoDS_Shape& s) { return cad::mirror(s, 'Z'); }); }},
    }), Qt::LeftDockWidgetArea);
    tabifyDockWidget(geo, sol);
    geo->raise();
    resizeDocks({parts, geo}, {300, 420}, Qt::Vertical);

    const auto tiles = [] {
        auto* l = new QListWidget;
        l->setIconSize({40, 40});
        l->setSpacing(1);
        return l;
    };
    tools_ = tiles();
    tools_->setContextMenuPolicy(Qt::ActionsContextMenu);
    const auto toolAction = [this](const QString& t, auto f) { auto* a = new QAction(t, tools_); connect(a, &QAction::triggered, this, f); tools_->addAction(a); };
    const auto editRow = [this] {
        const int r = tools_->currentRow();
        if (r < 0) return;
        Tool t = doc_.state().tools[static_cast<std::size_t>(r)];
        if (editTool(this, t)) doc_.edit(tr("Tool"), [&](State& s) { s.tools[static_cast<std::size_t>(r)] = t; });
    };
    connect(tools_, &QListWidget::itemDoubleClicked, this, [this, editRow] { QMetaObject::invokeMethod(this, editRow, Qt::QueuedConnection); });
    toolAction(tr("Edit tool…"), editRow);
    toolAction(tr("New tool…"), [this] {
        Tool t;
        for (const Tool& o : doc_.state().tools) t.number = std::max(t.number, o.number + 1);
        if (editTool(this, t)) doc_.edit(tr("New tool"), [&](State& s) { s.tools.push_back(t); });
    });
    toolAction(tr("Delete tool"), [this] {
        const int r = tools_->currentRow();
        if (r < 0) return;
        for (const Operation& o : doc_.state().operations) if (o.process != Process::Code && o.toolId == r) return error(tr("The tool is used by an operation."));
        doc_.edit(tr("Delete tool"), [&](State& s) {
            s.tools.erase(s.tools.begin() + r);
            for (Operation& o : s.operations) if (o.toolId > r) --o.toolId;
        });
    });
    dock(tr("Tools"), "tools", tools_, Qt::RightDockWidgetArea);

    auto* processes = new QWidget;
    auto* grid = new QGridLayout(processes);
    grid->setSpacing(3);
    grid->setContentsMargins(4, 4, 4, 4);
    for (int i = 0; i < 7; ++i) {
        const auto p = static_cast<Process>(i);
        auto* b = new QToolButton;
        b->setIcon(processIcon(p));
        b->setIconSize({36, 36});
        b->setText(processName(p));
        b->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        connect(b, &QToolButton::clicked, this, [this, p] { addOperation(p); });
        grid->addWidget(b, i / 4, i % 4);
    }
    dock(tr("Machining"), "machining", processes, Qt::RightDockWidgetArea);

    ops_ = tiles();
    ops_->setContextMenuPolicy(Qt::ActionsContextMenu);
    const auto opAction = [this](const QString& t, auto f) { auto* a = new QAction(t, ops_); connect(a, &QAction::triggered, this, f); ops_->addAction(a); };
    connect(ops_, &QListWidget::itemDoubleClicked, this, [this] { QMetaObject::invokeMethod(this, [this] { editOperationAt(ops_->currentRow()); }, Qt::QueuedConnection); });
    connect(ops_, &QListWidget::currentRowChanged, this, [this] { if (!filling_) showResults(); });
    opAction(tr("Edit…"), [this] { editOperationAt(ops_->currentRow()); });
    opAction(tr("Move up"), [this] { moveOperation(-1); });
    opAction(tr("Move down"), [this] { moveOperation(1); });
    opAction(tr("Duplicate"), [this] {
        const int r = ops_->currentRow();
        if (r >= 0) doc_.edit(tr("Duplicate"), [&](State& s) { const Operation o = s.operations[static_cast<std::size_t>(r)]; s.operations.insert(s.operations.begin() + r + 1, o); });
    });
    opAction(tr("Delete"), [this] {
        const int r = ops_->currentRow();
        if (r >= 0) doc_.edit(tr("Delete operation"), [&](State& s) { s.operations.erase(s.operations.begin() + r); });
    });
    opAction(tr("Show all toolpaths"), [this] { ops_->setCurrentRow(-1); showResults(); });
    dock(tr("Operations"), "operations", ops_, Qt::RightDockWidgetArea);

    auto* bar = new QToolBar(tr("Simulation"));
    bar->setObjectName("simulation");
    addToolBar(Qt::BottomToolBarArea, bar);
    bar->addAction(QStringLiteral("⏮"), this, [this] { slider_->setValue(0); showPlayback(); })->setToolTip(tr("To the start"));
    play_ = bar->addAction(QStringLiteral("▶"));
    play_->setCheckable(true);
    play_->setToolTip(tr("Play the simulation"));
    connect(play_, &QAction::toggled, this, [this](bool on) {
        if (on && slider_->value() >= slider_->maximum()) slider_->setValue(0);
        if (on) { showPlayback(); timer_.start(); } else timer_.stop();
    });
    bar->addAction(QStringLiteral("⏭"), this, [this] { slider_->setValue(slider_->maximum()); showPlayback(); })->setToolTip(tr("To the end"));
    slider_ = new QSlider(Qt::Horizontal);
    connect(slider_, &QSlider::valueChanged, this, &MainWindow::showPlayback);
    bar->addWidget(slider_);
    section_ = bar->addAction(tr("Cut open"));
    section_->setCheckable(true);
    section_->setChecked(true);
    connect(section_, &QAction::toggled, this, &MainWindow::showPlayback);
    bar->addAction(tr("Make model"), this, &MainWindow::stockToModel)->setToolTip(tr("Make a model of the simulated stock"));
    bar->addAction(tr("Close simulation"), this, [this] { play_->setChecked(false); shownStock_.clear(); viewer_->hideStock(); });
}

bool MainWindow::confirmDiscard() {
    if (!doc_.modified()) return true;
    const auto a = QMessageBox::question(this, "NordCAM", tr("Save the changes?"), QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    return a == QMessageBox::Discard || (a == QMessageBox::Save && save(false));
}
void MainWindow::closeEvent(QCloseEvent* e) { if (!confirmDiscard()) e->ignore(); }
bool MainWindow::save(bool as) {
    QString f = doc_.path;
    if (as || f.isEmpty()) f = askFile(true, tr("Save"), tr("NordCAM part (*.ncam)"), doc_.state().setup.name + ".ncam");
    if (f.isEmpty()) return false;
    if (QFileInfo(f).suffix().isEmpty()) f += ".ncam";
    if (const QString e = doc_.save(f); !e.isEmpty()) { error(e); return false; }
    return true;
}
void MainWindow::openPath(const QString& f) {
    if (f.endsWith(".ncam", Qt::CaseInsensitive)) { if (const QString e = doc_.load(f); !e.isEmpty()) error(e); }
    else importModel(f);
}

void MainWindow::refresh() {
    undo_->setEnabled(doc_.canUndo());
    redo_->setEnabled(doc_.canRedo());
    undo_->setToolTip(tr("Undo") + ": " + doc_.undoText());
    redo_->setToolTip(tr("Redo") + ": " + doc_.redoText());
    setWindowModified(doc_.modified());
    setWindowTitle((doc_.path.isEmpty() ? tr("New part") : QFileInfo(doc_.path).fileName()) + "[*] – NordCAM");
    refreshTree();
    refreshTiles();
    viewer_->show(doc_.state());
    recalculate();
}
void MainWindow::refreshTree() {
    filling_ = true;
    tree_->clear();
    const State& s = doc_.state();
    const auto heading = [this](const QString& t) { auto* i = new QTreeWidgetItem(tree_, {t}); i->setFlags(Qt::ItemIsEnabled); QFont f = i->font(0); f.setBold(true); i->setFont(0, f); return i; };
    const auto item = [](QTreeWidgetItem* p, const QString& t, int kind, int id, std::optional<bool> visible, bool bold) {
        auto* i = new QTreeWidgetItem(p, {t});
        i->setData(0, kKind, kind);
        i->setData(0, kId, id);
        if (visible) i->setCheckState(0, *visible ? Qt::Checked : Qt::Unchecked);
        QFont f = i->font(0); f.setBold(bold); i->setFont(0, f);
    };
    const auto role = [&](Source from, int id) {
        QString t;
        if (s.partFrom == from && s.partId == id) t += "  [" + tr("part") + "]";
        if (s.stockFrom == from && s.stockId == id) t += "  [" + tr("stock") + "]";
        return t;
    };
    auto* bodies = heading(tr("Models"));
    for (const Body& b : s.bodies) item(bodies, b.name + role(Source::Model, b.uid), kBody, b.uid, b.visible, false);
    auto* groups = heading(tr("Workgroups"));
    for (int i = 0; i < static_cast<int>(s.groups.size()); ++i) {
        const auto n = std::ranges::count(s.geometry, i, &GeoItem::group);
        const Workgroup& g = s.groups[static_cast<std::size_t>(i)];
        item(groups, QStringLiteral("%1 (%2)").arg(g.name).arg(n) + role(Source::Workgroup, i), kGroup, i, g.visible, i == s.activeGroup);
    }
    auto* planes = heading(tr("Coordinate systems"));
    for (int i = 0; i < static_cast<int>(s.planes.size()); ++i) item(planes, QString::fromStdString(s.planes[static_cast<std::size_t>(i)].name), kPlane, i, {}, i == s.activePlane);
    tree_->expandAll();
    filling_ = false;
}
void MainWindow::refreshTiles() {
    filling_ = true;
    const State& s = doc_.state();
    const int tool = tools_->currentRow(), op = ops_->currentRow();
    tools_->clear();
    for (const Tool& t : s.tools) new QListWidgetItem(toolIcon(t), QStringLiteral("T%1.%2\n%3").arg(t.number).arg(t.suffix, 2, 10, QLatin1Char('0')).arg(QString::fromStdString(t.name)), tools_);
    tools_->setCurrentRow(std::clamp(tool, 0, std::max(0, tools_->count() - 1)));
    ops_->clear();
    int n = 0;
    for (const Operation& o : s.operations) {
        QString t = QStringLiteral("%1. %2").arg(++n).arg(processName(o.process));
        if (o.process != Process::Code && o.toolId >= 0 && o.toolId < static_cast<int>(s.tools.size())) t += QStringLiteral("  T%1").arg(s.tools[static_cast<std::size_t>(o.toolId)].number);
        if (o.side == Side::Sub) t += "  [" + tr("sub") + "]";
        new QListWidgetItem(processIcon(o.process), t + "\n" + QString::fromStdString(o.comment), ops_);
    }
    ops_->setCurrentRow(op < ops_->count() ? op : -1);
    filling_ = false;
}

// ---- Models -------------------------------------------------------------
bool MainWindow::importModel(const QString& f) {
    const Wait wait;
    auto s = cad::importFile(std::filesystem::path(f.toStdU16String()));
    if (!s) { error(s.error()); return false; }
    doc_.edit(tr("Import model"), [&](State& n) { n.addBody(QFileInfo(f).completeBaseName(), *s); });
    viewer_->fitAll();
    return true;
}
bool MainWindow::exportModel(const QString& f) {
    const State& s = doc_.state();
    std::vector<Uid> ids = selectedBodies();
    if (ids.empty() && s.bodies.size() == 1) ids = {s.bodies[0].uid};
    if (ids.size() != 1) { error(tr("Select one model first.")); return false; }
    if (const auto r = cad::exportFile(s.body(ids[0])->shape, std::filesystem::path(f.toStdU16String())); !r) { error(r.error()); return false; }
    statusBar()->showMessage(tr("Saved %1").arg(f), 5000);
    return true;
}
std::vector<Uid> MainWindow::selectedBodies() const {
    std::vector<Uid> out;
    const auto add = [&](Uid u) { if (std::ranges::find(out, u) == out.end()) out.push_back(u); };
    for (const int i : viewer_->selection().bodies) add(doc_.state().bodies[static_cast<std::size_t>(i)].uid);
    for (const auto* it : tree_->selectedItems()) if (it->data(0, kKind).toInt() == kBody) add(it->data(0, kId).toInt());
    return out;
}
std::vector<int> MainWindow::selectedGeometry() const {
    auto out = viewer_->selection().geometry;
    if (!out.empty()) return out;
    std::vector<int> groups;
    for (const auto* it : tree_->selectedItems()) if (it->data(0, kKind).toInt() == kGroup) groups.push_back(it->data(0, kId).toInt());
    const auto& g = doc_.state().geometry;
    for (int i = 0; i < static_cast<int>(g.size()); ++i) if (std::ranges::find(groups, g[static_cast<std::size_t>(i)].group) != groups.end()) out.push_back(i);
    return out;
}
void MainWindow::selectBody(Uid uid) {
    viewer_->clearSelection();
    tree_->clearSelection();
    for (QTreeWidgetItemIterator i(tree_); *i; ++i) if ((*i)->data(0, kKind).toInt() == kBody && (*i)->data(0, kId).toInt() == uid) (*i)->setSelected(true);
}
void MainWindow::selectGroup(int index) {
    viewer_->clearSelection();
    tree_->clearSelection();
    for (QTreeWidgetItemIterator i(tree_); *i; ++i) if ((*i)->data(0, kKind).toInt() == kGroup && (*i)->data(0, kId).toInt() == index) (*i)->setSelected(true);
}
void MainWindow::withStateError(const QString& what, State next, const std::string& e) {
    if (!e.empty()) return error(e);
    doc_.edit(what, [&](State& s) { s = std::move(next); });
}
// A selected model wins, then a selected workgroup, then the active workgroup.
static std::pair<Source, int> sourceOf(const std::vector<Uid>& bodies, const QTreeWidget* tree, const State& s) {
    if (bodies.size() == 1) return {Source::Model, bodies[0]};
    for (const auto* it : tree->selectedItems()) if (it->data(0, kKind).toInt() == kGroup) return {Source::Workgroup, it->data(0, kId).toInt()};
    if (std::ranges::count(s.geometry, s.activeGroup, &GeoItem::group) > 0) return {Source::Workgroup, s.activeGroup};
    if (bodies.empty() && s.bodies.size() == 1) return {Source::Model, s.bodies[0].uid};
    return {Source::None, 0};
}
bool MainWindow::usePart() {
    const Wait wait;
    State n = doc_.state();
    std::tie(n.partFrom, n.partId) = sourceOf(selectedBodies(), tree_, n);
    if (n.partFrom == Source::None) { error(tr("Select one model or one workgroup first.")); return false; }
    std::string e = n.refreshPart();
    const auto b = bounds(n.part);
    if (e.empty() && b && std::abs(b->zMax) > 0.01) e = "The front face of the part must be at Z0. Use Align to spindle, or move the model.";
    withStateError(tr("Use as finished part"), std::move(n), e);
    viewer_->fitAll();
    return e.empty();
}
bool MainWindow::useStock() {
    const Wait wait;
    State n = doc_.state();
    std::tie(n.stockFrom, n.stockId) = sourceOf(selectedBodies(), tree_, n);
    if (n.stockFrom == Source::None) { error(tr("Select one model or one workgroup first.")); return false; }
    const std::string e = n.refreshStock();
    withStateError(tr("Use as stock"), std::move(n), e);
    return e.empty();
}
void MainWindow::changeBody(const QString& what, const std::function<cad::Result<TopoDS_Shape>(const TopoDS_Shape&)>& f) {
    auto ids = selectedBodies();
    if (ids.empty() && doc_.state().bodies.size() == 1) ids = {doc_.state().bodies[0].uid};
    if (ids.empty()) return error(tr("Select a model first."));
    const Wait wait;
    State n = doc_.state();
    std::string e;
    bool part = false, stock = false;
    for (Body& b : n.bodies) {
        if (std::ranges::find(ids, b.uid) == ids.end()) continue;
        auto r = f(b.shape);
        if (!r) return error(r.error());
        b.shape = *r;
        part |= n.partFrom == Source::Model && n.partId == b.uid;
        stock |= n.stockFrom == Source::Model && n.stockId == b.uid;
    }
    if (part) e = n.refreshPart();
    if (stock && e.empty()) e = n.refreshStock();
    withStateError(what, std::move(n), e);
}
void MainWindow::moveSelection(const MoveValues& v) {
    const auto ids = selectedBodies();
    const auto geo = selectedGeometry();
    if (ids.empty() && geo.empty()) return error(tr("Select models, geometry or a workgroup first."));
    const Wait wait;
    State n = doc_.state();
    const cad::Plane plane = n.planes[static_cast<std::size_t>(n.activePlane)];
    std::string e;
    bool part = false, stock = false;
    for (int k = 1; k <= std::max(1, v.copies); ++k) {
        const gp_Trsf t = transform(plane, v, k);
        for (const Uid id : ids) {
            const Body* b = n.body(id);
            auto r = cad::transform(b->shape, t);
            if (!r) return error(r.error());
            if (v.copies > 0) { n.addBody(b->name + QStringLiteral(" (%1)").arg(k), *r); continue; }
            std::ranges::find(n.bodies, id, &Body::uid)->shape = *r;
            part |= n.partFrom == Source::Model && n.partId == id;
            stock |= n.stockFrom == Source::Model && n.stockId == id;
        }
        n.transformGeometry(geo, t, v.copies > 0);
    }
    if (part) e = n.refreshPart();
    if (stock && e.empty()) e = n.refreshStock();
    withStateError(tr("Move and rotate"), std::move(n), e);
}
void MainWindow::combine(cad::Boolean op) {
    const auto ids = selectedBodies();
    if (ids.size() < 2) return error(tr("Select two or more models first. The first one is kept and changed."));
    const Wait wait;
    State n = doc_.state();
    TopoDS_Shape shape = n.body(ids[0])->shape;
    for (std::size_t i = 1; i < ids.size(); ++i) {
        auto r = cad::combine(shape, n.body(ids[i])->shape, op);
        if (!r) return error(r.error());
        shape = *r;
    }
    for (std::size_t i = 1; i < ids.size(); ++i) n.removeBody(ids[i]);
    std::ranges::find(n.bodies, ids[0], &Body::uid)->shape = shape;
    std::string e;
    if (n.partFrom == Source::Model && n.partId == ids[0]) e = n.refreshPart();
    if (e.empty() && n.stockFrom == Source::Model && n.stockId == ids[0]) e = n.refreshStock();
    withStateError(tr("Combine models"), std::move(n), e);
}
void MainWindow::edges(bool fillet) {
    const auto sel = viewer_->selection();
    std::vector<TopoDS_Shape> picked;
    for (const auto& s : sel.shapes) if (s.ShapeType() == TopAbs_EDGE) picked.push_back(s);
    if (picked.empty() || sel.bodies.size() != 1) return error(tr("Choose Edges in the command bar and select edges on one model."));
    const QString what = fillet ? tr("Fillet") : tr("Chamfer");
    const auto v = askNumbers(this, what, {{fillet ? tr("Radius") : tr("Size"), 1, 0.001}});
    if (!v) return;
    changeBody(what, [&](const TopoDS_Shape& s) { return fillet ? cad::fillet(s, picked, (*v)[0]) : cad::chamfer(s, picked, (*v)[0]); });
}
void MainWindow::solidFromGeometry(bool revolve) {
    const State& s = doc_.state();
    auto items = selectedGeometry();
    if (items.empty()) for (int i = 0; i < static_cast<int>(s.geometry.size()); ++i) if (s.geometry[static_cast<std::size_t>(i)].group == s.activeGroup) items.push_back(i);
    std::vector<Segment> segs;
    int plane = -1;
    for (const int i : items) {
        const GeoItem& g = s.geometry[static_cast<std::size_t>(i)];
        if (g.isPoint()) continue;
        if (plane >= 0 && plane != g.plane) return error(tr("The geometry must lie in one coordinate system."));
        plane = g.plane;
        segs.push_back(g.seg);
    }
    if (segs.empty()) return error(tr("Draw or select a closed shape first."));
    auto loops = chain(segs, 1e-3);
    const cad::Plane& p = s.planes[static_cast<std::size_t>(plane)];
    cad::Result<TopoDS_Shape> r = std::unexpected(std::string());
    const QString what = revolve ? tr("Revolve") : tr("Extrude");
    if (revolve) {
        const auto v = askNumbers(this, what, {{tr("Angle"), 360, 0.01, 360, "°"}}, tr("Revolves around the H axis. Open shapes are closed to the axis."));
        if (!v) return;
        r = cad::revolve(closedToAxis(loops), (*v)[0], p);
    } else {
        const auto v = askNumbers(this, what, {{tr("Length"), 10}});
        if (!v) return;
        r = cad::extrude(loops, (*v)[0], p);
    }
    if (!r) return error(r.error());
    doc_.edit(what, [&](State& n) { n.addBody(what, *r); });
}
void MainWindow::deleteSelected() {
    const auto bodies = selectedBodies();
    auto geo = viewer_->selection().geometry;
    std::vector<int> groups, planes;
    for (const auto* it : tree_->selectedItems()) {
        if (it->data(0, kKind).toInt() == kGroup) groups.push_back(it->data(0, kId).toInt());
        if (it->data(0, kKind).toInt() == kPlane) planes.push_back(it->data(0, kId).toInt());
    }
    // Clicked geometry goes first, so a highlighted workgroup is not lost with it.
    if (!geo.empty()) { groups.clear(); planes.clear(); }
    if (bodies.empty() && geo.empty() && groups.empty() && planes.empty()) return;
    for (const int p : planes) {
        if (p == 0) return error(tr("The lathe plane cannot be deleted."));
        for (const GeoItem& g : doc_.state().geometry) if (g.plane == p) return error(tr("The coordinate system has geometry in it."));
    }
    doc_.edit(tr("Delete"), [&](State& n) {
        for (const Uid u : bodies) n.removeBody(u);
        std::ranges::sort(geo, std::greater{});
        for (const int i : geo) n.geometry.erase(n.geometry.begin() + i);
        std::ranges::sort(groups, std::greater{});
        for (const int g : groups) n.removeGroup(g);
        std::ranges::sort(planes, std::greater{});
        for (const int p : planes) {
            n.planes.erase(n.planes.begin() + p);
            for (GeoItem& g : n.geometry) if (g.plane > p) --g.plane;
            if (n.activePlane == p) n.activePlane = 0; else if (n.activePlane > p) --n.activePlane;
        }
    });
}

// ---- Geometry -----------------------------------------------------------
bool MainWindow::lathePlane() const {
    const cad::Plane& p = doc_.state().planes[static_cast<std::size_t>(doc_.state().activePlane)];
    return p.h.IsEqual(gp_Dir(0, 0, 1), 1e-9) && p.v.IsEqual(gp_Dir(1, 0, 0), 1e-9);
}
void MainWindow::startDraw(Draw d) {
    draw_ = d;
    clicked_.clear();
    viewer_->setDrawing(d != Draw::None);
    typed_->setVisible(d != Draw::None);
    typed_->setPlaceholderText(lathePlane() ? tr("Z  X (diameter)") : "H  V");
    switch (d) {
    case Draw::None: hint_->clear(); break;
    case Draw::Point: hint_->setText(tr("Point: click, or type the position. Right click ends.")); break;
    case Draw::Line: hint_->setText(tr("Line: click from point to point. Right click ends.")); break;
    case Draw::Arc: hint_->setText(tr("Arc: start, end, and a point on the arc.")); break;
    case Draw::Circle: hint_->setText(tr("Circle: centre, and a point on the circle.")); break;
    case Draw::Rectangle: hint_->setText(tr("Rectangle: two opposite corners.")); break;
    }
    if (d != Draw::None) viewer_->lookAt(doc_.state().planes[static_cast<std::size_t>(doc_.state().activePlane)]);
}
void MainWindow::typedPoint() {
    const auto parts = typed_->text().replace(',', '.').split(QRegularExpression("[\\s;]+"), Qt::SkipEmptyParts);
    bool a = false, b = false;
    if (parts.size() == 2) {
        const Point p{parts[0].toDouble(&a), parts[1].toDouble(&b) / (lathePlane() ? 2 : 1)};
        if (a && b) { typed_->clear(); drawPoint(p); return; }
    }
    statusBar()->showMessage(tr("Type two numbers, for example: -25 60"), 4000);
}
void MainWindow::addSegments(const QString& what, const std::vector<Segment>& segs) {
    doc_.edit(what, [&](State& s) { for (const Segment& g : segs) s.geometry.push_back({g, s.activePlane, s.activeGroup}); });
}
void MainWindow::drawPoint(Point p) {
    if (draw_ == Draw::None || (!clicked_.empty() && distance(clicked_.back(), p) < 1e-6)) return;
    clicked_.push_back(p);
    const auto& c = clicked_;
    const auto circle = [](Point m, double r) {
        std::vector<Segment> out;
        for (int i = 0; i < 3; ++i) {
            const auto at = [&](int k) { const double t = 2 * std::numbers::pi * k / 3; return Point{m.z + r * std::cos(t), m.x + r * std::sin(t)}; };
            out.push_back({at(i), at((i + 1) % 3), m, true});
        }
        return out;
    };
    switch (draw_) {
    case Draw::Point: clicked_.clear(); addSegments(tr("Point"), {{p, p, {}, false}}); break;
    case Draw::Line: if (c.size() == 2) { const Segment s{c[0], c[1], {}, false}; clicked_ = {p}; addSegments(tr("Line"), {s}); } break;
    case Draw::Circle: if (c.size() == 2) { const auto s = circle(c[0], distance(c[0], c[1])); clicked_.clear(); addSegments(tr("Circle"), s); } break;
    case Draw::Rectangle: if (c.size() == 2) {
        const Point a = c[0], b = c[1], ab{b.z, a.x}, ba{a.z, b.x};
        clicked_.clear();
        if (std::abs(a.z - b.z) > 1e-6 && std::abs(a.x - b.x) > 1e-6) addSegments(tr("Rectangle"), {{a, ab, {}, false}, {ab, b, {}, false}, {b, ba, {}, false}, {ba, a, {}, false}});
    } break;
    case Draw::Arc: if (c.size() == 3) {
        const Point a = c[0], b = c[1], m = c[2];
        clicked_.clear();
        const double d = 2 * (a.z * (m.x - b.x) + m.z * (b.x - a.x) + b.z * (a.x - m.x));
        if (std::abs(d) < 1e-9) { statusBar()->showMessage(tr("The three points lie on one line."), 4000); break; }
        const double aa = a.z * a.z + a.x * a.x, bb = b.z * b.z + b.x * b.x, mm = m.z * m.z + m.x * m.x;
        const Point centre{(aa * (m.x - b.x) + mm * (b.x - a.x) + bb * (a.x - m.x)) / d, (aa * (b.z - m.z) + mm * (a.z - b.z) + bb * (m.z - a.z)) / d};
        const bool ccw = (m.z - a.z) * (b.x - m.x) - (m.x - a.x) * (b.z - m.z) > 0;
        addSegments(tr("Arc"), {{a, m, centre, ccw}, {m, b, centre, ccw}}); 
    } break;
    case Draw::None: break;
    }
}
void MainWindow::corner(int kind) {
    const auto sel = viewer_->selection().geometry;
    if (sel.size() != 2) return error(tr("Select two lines first."));
    const auto ia = static_cast<std::size_t>(sel[0]), ib = static_cast<std::size_t>(sel[1]);
    GeoItem a = doc_.state().geometry[ia], b = doc_.state().geometry[ib];
    if (a.plane != b.plane) return error(tr("The geometry must lie in one coordinate system."));
    double size = 0;
    if (kind > 0) {
        const auto v = askNumbers(this, kind == 1 ? tr("Fillet corner") : tr("Chamfer corner"), {{kind == 1 ? tr("Radius") : tr("Size"), 1, 0.001}});
        if (!v) return;
        size = (*v)[0];
    }
    Segment extra;
    const bool ok = kind == 0 ? joinCorner(a.seg, b.seg) : kind == 1 ? filletCorner(a.seg, b.seg, size, extra) : chamferCorner(a.seg, b.seg, size, extra);
    if (!ok) return error(tr("This cannot be done with these two lines and this size."));
    doc_.edit(tr("Corner"), [&](State& s) { s.geometry[ia] = a; s.geometry[ib] = b; if (kind > 0) s.geometry.push_back({extra, a.plane, a.group}); });
}
void MainWindow::newGroup(const QString& name) {
    doc_.edit(tr("New workgroup"), [&](State& s) {
        s.groups.push_back({name.isEmpty() ? QString::number(s.groups.size() + 1) : name, true});
        s.activeGroup = static_cast<int>(s.groups.size()) - 1;
    });
}
void MainWindow::takeGeometry(Take how) {
    const State& s = doc_.state();
    const cad::Plane plane = s.planes[static_cast<std::size_t>(s.activePlane)];
    cad::Extracted all;
    const Wait wait;
    if (how == Take::Picked) {
        auto r = cad::project(viewer_->selection().shapes, plane);
        if (!r) return error(r.error());
        all = std::move(*r);
    } else {
        auto ids = selectedBodies();
        if (ids.empty() && s.bodies.size() == 1) ids = {s.bodies[0].uid};
        if (ids.empty()) return error(tr("Select a model first."));
        for (const Uid id : ids) {
            auto r = how == Take::Section ? cad::section(s.body(id)->shape, plane) : cad::spun(s.body(id)->shape, plane, 24);
            if (!r) return error(r.error());
            all.segments.insert(all.segments.end(), r->segments.begin(), r->segments.end());
        }
    }
    for (const Point p : all.points) all.segments.push_back({p, p, {}, false});
    addSegments(tr("Geometry from model"), all.segments);
}
void MainWindow::newPlane(int how) {
    cad::Plane p;
    const auto sel = viewer_->selection();
    if (how == 1) {
        const auto r = sel.shapes.size() == 1 ? cad::planeFrom(sel.shapes[0]) : cad::Result<cad::Plane>(std::unexpected("Select a flat face."));
        if (!r) return error(r.error());
        p = *r;
    } else if (how == 2) {
        std::vector<gp_Pnt> pts;
        for (const auto& s : sel.shapes) if (s.ShapeType() == TopAbs_VERTEX) pts.push_back(BRep_Tool::Pnt(TopoDS::Vertex(s)));
        for (const int i : sel.geometry) { const GeoItem& g = doc_.state().geometry[static_cast<std::size_t>(i)]; if (g.isPoint()) pts.push_back(doc_.state().planes[static_cast<std::size_t>(g.plane)].at(g.seg.a)); }
        if (pts.size() != 3) return error(tr("Choose Points in the command bar and select three: origin, along H, towards V."));
        const auto r = cad::planeFrom(pts[0], pts[1], pts[2]);
        if (!r) return error(r.error());
        p = *r;
    } else {
        p = doc_.state().planes[static_cast<std::size_t>(doc_.state().activePlane)];
    }
    p.name = "CS " + std::to_string(doc_.state().planes.size() + 1);
    if (how == 0 && !editPlane(this, p)) return;
    doc_.edit(tr("New CS"), [&](State& s) { s.planes.push_back(p); s.activePlane = static_cast<int>(s.planes.size()) - 1; });
}

// ---- Machining ----------------------------------------------------------
std::optional<Box> MainWindow::limitsFromSelection(Side side) const {
    const auto sel = viewer_->selection();
    std::optional<Box> b;
    const auto add = [&b](const gp_Pnt& p) {
        const double x = std::hypot(p.X(), p.Y());
        if (!b) b = Box{p.Z(), p.Z(), x, x};
        *b = {std::min(b->zMin, p.Z()), std::max(b->zMax, p.Z()), std::min(b->xMin, x), std::max(b->xMax, x)};
    };
    for (const auto& s : sel.shapes) {
        TopTools_IndexedMapOfShape v;
        TopExp::MapShapes(s, TopAbs_VERTEX, v);
        for (int i = 1; i <= v.Extent(); ++i) add(BRep_Tool::Pnt(TopoDS::Vertex(v(i))));
    }
    for (const int i : sel.geometry) {
        const GeoItem& g = doc_.state().geometry[static_cast<std::size_t>(i)];
        const cad::Plane& p = doc_.state().planes[static_cast<std::size_t>(g.plane)];
        add(p.at(g.seg.a));
        add(p.at(g.seg.b));
    }
    if (b && side == Side::Sub) { const double l = doc_.state().setup.partLength; b = Box{-(b->zMax + l), -(b->zMin + l), b->xMin, b->xMax}; }
    return b;
}
void MainWindow::addOperation(Process p) {
    Operation o;
    o.process = p;
    const State& s = doc_.state();
    if (p != Process::Code) {
        if (s.tools.empty()) return error(tr("Make a tool first."));
        if (s.part.empty() && p != Process::Drill) return error(tr("Choose the finished part first: select a model or workgroup and use Machining > Use as finished part."));
        o.toolId = std::max(0, tools_->currentRow());
        const Tool& t = s.tools[static_cast<std::size_t>(o.toolId)];
        if (t.inside()) o.approach = Approach::Inside;
        if (p == Process::Contour) { o.feed = 0.12; }
        if (p == Process::Rough) o.finishStock = 0.2;
        if (p == Process::Thread || p == Process::Drill) o.css = false;
    }
    if (!editOperation(this, o, s.tools, [this](Side side) { return limitsFromSelection(side); })) return;
    const int row = ops_->currentRow() < 0 ? ops_->count() : ops_->currentRow() + 1;
    doc_.edit(processName(p), [&](State& n) { o.id = static_cast<int>(n.operations.size()) + 1; n.operations.insert(n.operations.begin() + row, o); });
    ops_->setCurrentRow(row);
}
void MainWindow::editOperationAt(int row) {
    if (row < 0) return;
    Operation o = doc_.state().operations[static_cast<std::size_t>(row)];
    if (editOperation(this, o, doc_.state().tools, [this](Side side) { return limitsFromSelection(side); }))
        doc_.edit(processName(o.process), [&](State& n) { n.operations[static_cast<std::size_t>(row)] = o; });
}
void MainWindow::moveOperation(int by) {
    const int r = ops_->currentRow(), to = r + by;
    if (r < 0 || to < 0 || to >= ops_->count()) return;
    doc_.edit(tr("Move operation"), [&](State& s) { std::swap(s.operations[static_cast<std::size_t>(r)], s.operations[static_cast<std::size_t>(to)]); });
    ops_->setCurrentRow(to);
}
void MainWindow::recalculate() {
    if (watcher_.isRunning()) { again_ = true; return; } // one at a time; the newest state wins
    job_ = doc_.state().job();
    watcher_.setFuture(QtConcurrent::run([job = job_] {
        try { return calculate(job); }
        catch (const std::exception& e) { std::vector<OperationResult> r(job.operations.size()); for (auto& o : r) o.error = e.what(); return r; }
    }));
}
void MainWindow::waitForPaths() {
    while (watcher_.isRunning() || again_) { watcher_.waitForFinished(); QCoreApplication::processEvents(); }
    QCoreApplication::processEvents();
}
void MainWindow::showResults() {
    double minutes = 0;
    filling_ = true;
    for (int i = 0; i < ops_->count() && i < static_cast<int>(results_.size()); ++i) {
        const auto& r = results_[static_cast<std::size_t>(i)];
        auto* it = ops_->item(i);
        QStringList tips;
        if (!r.error.empty()) tips << coreText(r.error);
        for (const auto& p : r.problems) tips << coreText(p);
        for (const auto& w : r.path.warnings) tips << coreText(w);
        it->setToolTip(tips.isEmpty() ? tr("%1 min").arg(r.cuttingTime, 0, 'f', 2) : tips.join("\n"));
        it->setForeground(r.error.empty() && r.problems.empty() ? palette().text() : QBrush(QColor(190, 30, 30)));
        minutes += r.cuttingTime;
    }
    filling_ = false;
    const QSignalBlocker block(slider_);
    slider_->setRange(0, playbackLength());
    viewer_->showPaths(paths_->isChecked() ? results_ : std::vector<OperationResult>{}, doc_.state(), ops_->currentRow());
    if (!shownStock_.empty()) showPlayback();
    if (minutes > 0) info_->setText(tr("Cutting time %1 min").arg(minutes, 0, 'f', 1));
}
int MainWindow::playbackLength() const {
    std::size_t n = 0;
    for (const auto& r : results_) n += r.path.moves.size();
    return static_cast<int>(n);
}
std::pair<std::size_t, std::size_t> MainWindow::locate(int position) const {
    auto left = static_cast<std::size_t>(std::max(0, position));
    std::size_t last = 0;
    for (std::size_t i = 0; i < results_.size(); ++i) {
        const std::size_t n = results_[i].path.moves.size();
        if (n == 0) continue;
        if (left <= n) return {i, left};
        left -= n;
        last = i;
    }
    return {last, results_.empty() ? 0 : results_[last].path.moves.size()};
}
void MainWindow::setPlayback(int position) { slider_->setValue(position); showPlayback(); }
void MainWindow::showPlayback() {
    const double length = job_.partLength;
    if (playbackLength() == 0) {
        shownStock_ = job_.work.stock;
        shownSub_ = false;
        viewer_->showStock(shownStock_, section_->isChecked(), false);
        return;
    }
    const auto [i, n] = locate(slider_->value());
    if (i >= job_.operations.size()) return;
    const Operation& op = job_.operations[i];
    const OperationResult& r = results_[i];
    const Tool* tool = findTool(job_, op);
    if (!tool) return;
    shownStock_ = simulate(op, *tool, r.path, r.before.part, r.before.stock, n).stock;
    shownSub_ = op.side == Side::Sub;
    Workpiece w;
    w.stock = shownStock_;
    viewer_->showStock(shownSub_ ? w.flipped(length).stock : shownStock_, section_->isChecked(), false);
    viewer_->showTool(tool, n > 0 ? r.path.moves[n - 1].to : r.path.moves.front().to, shownSub_, length);
}
bool MainWindow::stockToModel() {
    waitForPaths();
    if (shownStock_.empty()) setPlayback(playbackLength());
    if (shownStock_.empty()) { error(tr("Simulate the part first.")); return false; }
    const Wait wait;
    Workpiece w;
    w.stock = shownStock_;
    if (shownSub_) w = w.flipped(job_.partLength);
    // Turn the many small steps back into lines and exact arcs.
    std::vector<Point> corners;
    for (const Polyline& p : job_.work.part) corners.insert(corners.end(), p.begin(), p.end());
    std::vector<double> radii;
    for (const Tool& t : job_.tools) if (t.noseRadius > 0 && std::ranges::find(radii, t.noseRadius) == radii.end()) radii.push_back(t.noseRadius);
    if (corners.size() > 2000) corners.clear();
    std::vector<Profile> loops;
    for (Polyline p : w.stock) {
        if (p.size() < 3 || std::abs(area({p})) < 1e-3) continue;
        p.push_back(p.front());
        loops.push_back(fitArcs(p, job_.work.arcs, corners, radii, 0.0025));
    }
    // Separate pieces, as after a cut-off, become separate models.
    std::vector<std::vector<Profile>> pieces;
    for (std::size_t i = 0; i < loops.size(); ++i) {
        const Polyline line = toPolyline(loops[i], 0.01);
        if (area({line}) > 0 || pieces.empty()) pieces.push_back({loops[i]});
        else {
            std::size_t owner = pieces.size() - 1;
            for (std::size_t k = 0; k < pieces.size(); ++k) if (strictlyInside({toPolyline(pieces[k][0], 0.01)}, line.front())) owner = k;
            pieces[owner].push_back(loops[i]);
        }
    }
    std::vector<TopoDS_Shape> made;
    for (const auto& piece : pieces) {
        auto s = cad::revolve(piece);
        if (!s) { error(s.error()); return false; }
        made.push_back(*s);
    }
    doc_.edit(tr("Make model"), [&](State& s) { for (const auto& m : made) s.addBody(tr("Simulated stock"), m); });
    return !made.empty();
}
QString MainWindow::postDir() const { return QCoreApplication::applicationDirPath() + "/posts"; }
bool MainWindow::post(const QString& file) {
    waitForPaths();
    if (results_.empty()) { error(tr("There are no operations to post.")); return false; }
    QStringList bad;
    for (std::size_t i = 0; i < results_.size(); ++i) {
        if (!results_[i].error.empty()) { error(tr("Operation %1 has no toolpath: %2").arg(i + 1).arg(coreText(results_[i].error))); return false; }
        for (const auto& p : results_[i].problems) bad << tr("Operation %1: %2").arg(i + 1).arg(coreText(p));
    }
    if (!bad.isEmpty() && QMessageBox::warning(this, "NordCAM", bad.join("\n") + "\n\n" + tr("Post anyway?"), QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return false;
    QFile f(postDir() + "/" + doc_.state().setup.post);
    if (!f.open(QIODevice::ReadOnly)) { error(tr("Could not read the post processor: %1").arg(f.errorString())); return false; }
    const Wait wait;
    const auto r = runPost(f.readAll().toStdString(), doc_.state().setup.post.toStdString(), job_, results_);
    if (!r) { error(r.error()); return false; }
    QSaveFile out(file);
    if (!out.open(QIODevice::WriteOnly) || out.write(r->text.data(), static_cast<qint64>(r->text.size())) < 0 || !out.commit()) { error(out.errorString()); return false; }
    statusBar()->showMessage(tr("Saved %1").arg(file), 5000);
    return true;
}
