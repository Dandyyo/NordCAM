#include "mainwindow.hpp"
#include "mill_form.hpp"
#include "own_start.hpp"
#include "cad/triangles.hpp"
#include "core/offset.hpp"
#include "core/post.hpp"
#include "core/turning.hpp"
#include "editor.hpp"
#include "hole_recipe_ui.hpp"
#include "icons.hpp"
#include "part_files.hpp"
#include "theme.hpp"
#include "units.hpp"
#include <BRep_Tool.hxx>
#include <QDoubleSpinBox>
#include <QKeyEvent>
#include <QButtonGroup>
#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFormLayout>
#include <QGridLayout>
#include <QHelpEvent>
#include <QJsonArray>
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QListWidget>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPrintDialog>
#include <QPrinter>
#include <QPushButton>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSaveFile>
#include <QSettings>
#include <QSlider>
#include <QStyleOptionSlider>
#include <QSplitter>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QToolBar>
#include <QToolTip>
#include <QVersionNumber>
#include <QtConcurrentRun>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopTools_ShapeMapHasher.hxx>
#include <TopoDS.hxx>
#include <algorithm>

using namespace nc;

const char* calculationSum(); // of the sources that the toolpaths come from; made by tools/kildesum.cmake
namespace {
QString partFilter() { return MainWindow::tr("NordCAM part (*.ncam)"); }
QString modelFilter() { return MainWindow::tr("Models (*.step *.stp *.stl *.igs *.iges *.brep)"); }
// The way of the cut. A grooving insert has a choice of its own, which is about the walls as well.
bool backwards(const std::vector<Tool>& tools, const Operation& o) {
    const bool groove = o.toolId >= 0 && o.toolId < static_cast<int>(tools.size()) && tools[static_cast<std::size_t>(o.toolId)].groove();
    return o.process == Process::Groove || (o.process == Process::Contour && groove && !o.onLine) ? o.grooveReverse : o.reverse;
}
double usualClearance(const State& s, Process p) { return mills(p) ? std::max(s.setup.clearance, 2.0) : s.setup.clearance; } // of a new process
bool cutsShape(Process p) { return p == Process::Rough || p == Process::Contour || p == Process::Groove; }
// Settings that follow from the tool a process gets.
void fitTool(Operation& o, const Tool& t) {
    o.approach = approachFor(t, o.process, o.approach);
    if (o.process == Process::Thread && t.threading()) {
        if (t.fullProfile) { o.threadForm = t.threadForm; o.pitch = t.pitchMax; }
        else if (threadShape(o.threadForm).lead != threadShape(t.threadForm).lead) o.threadForm = t.threadForm;
        o.threadDepth = std::round(threadDepthFor(o.threadForm, o.pitch, t.inside(), t) * 1000) / 1000;
        o.firstCut = std::round(firstCutFor(o.pitch, o.threadDepth, o.threadAllowance) * 100) / 100;
    }
    if (o.process != Process::Drill || t.kind != ToolKind::Drill) return;
    o.rpm = clearRpm(o.cuttingSpeed, t.centre.empty() ? t.diameter : centreMouthOf(t));
    if (!t.centre.empty()) {
        o.depth = std::round(t.centreDepth(centreMouthOf(t)) * 100) / 100;
        o.feed = centreFeed(t);
        o.peck = 0;
        o.drillStart = DrillStart::Surface; // it makes its own hole
    }
}
// A thread belongs to one cylinder (or a slight cone) of the shape: the one with its diameter, else the first from the front.
std::optional<Box> threadSpan(const Profile& shape, const Operation& o) {
    std::optional<Box> best;
    double score = 1e18;
    for (const Segment& g : shape) {
        const double dz = std::abs(g.b.z - g.a.z), dx = std::abs(g.b.x - g.a.x);
        if (g.center || dz < o.pitch || dx > 0.06 * dz) continue;
        const Box b{std::min(g.a.z, g.b.z), std::max(g.a.z, g.b.z), std::min(g.a.x, g.b.x), std::max(g.a.x, g.b.x)};
        const double away = o.threadFromShape ? 0.0 : std::abs((o.approach == Approach::Inside ? b.xMin : b.xMax) * 2 - o.threadDiameter);
        if (const double q = away * 1e4 - b.zMax; q < score) { score = q; best = b; }
    }
    return best ? best : bounds({toPolyline(shape, 0.01)});
}
// What the post calls the zero point of each spindle. It is read from the lines in the file, as the ending of the program is.
std::array<QString, 2> zeroPoints(const QString& post) {
    static const QRegularExpression comment("--[^\n]*"), code(R"re(\bwcs\s*=\s*["']([^"'\n]+)["'])re");
    QFile f(post);
    std::array<QString, 2> out;
    if (!f.open(QIODevice::ReadOnly)) return out;
    auto all = code.globalMatch(QString::fromUtf8(f.readAll()).remove(comment));
    for (QString& z : out) if (all.hasNext()) z = all.next().captured(1);
    return out;
}
// A part can be called "Shaft 12/5", but a file cannot.
// The name with the ending of the kind that is chosen, unless it has one of the endings already. "Shaft 12.5" has none.
QString withEnding(const QString& file, const QString& filters, const QString& chosen) {
    static const QRegularExpression ending(R"(\*(\.\w+))");
    for (auto i = ending.globalMatch(filters); i.hasNext();) if (file.endsWith(i.next().captured(1), Qt::CaseInsensitive)) return file;
    if (filters.contains("(*)")) return file;
    const QString own = ending.match(chosen).captured(1);
    return file + (own.isEmpty() ? ending.match(filters).captured(1) : own);
}
QString shortText(const QString& file) {
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object(), s = o["setup"].toObject(), block = s["block"].toObject();
    if (o["format"].toString() != "nordcam") return {};
    return "<b>" + s["name"].toString().toHtmlEscaped() + "</b><br>" + (block["on"].toBool() ? num(block["x"].toDouble()) + " × " + num(block["y"].toDouble()) : "⌀" + num(s["stockDiameter"].toDouble())) + " × " + num(s["length"].toDouble()) + "<br>"
        + MainWindow::tr("%1 tools, %2 operations").arg(o["tools"].toArray().size()).arg(o["operations"].toArray().size()) + "<p>" + s["comment"].toString().toHtmlEscaped().replace('\n', "<br>");
}
} // namespace

MainWindow::MainWindow(Document& doc) : doc_(doc), viewer_(new Viewer) {
    geometry_ = new GeometryUi(doc_, viewer_, this);
    solids_ = new SolidsUi(doc_, viewer_, geometry_, this);
    groups_ = new GroupPanel(doc_, geometry_, this);
    systems_ = new CsPanel(doc_, viewer_, geometry_, this);
    bag_ = new BodyBag(doc_, this);
    model_ = new ModelProperties(doc_, this);
    partList_ = new PartList(doc_, viewer_, this);
    library_ = new Library(doc_, this);
    library_->chosen = [this](Library::Kind k) { return (k == Library::Tools ? tools_ : operations_)->selection(); };
    library_->before = [this] { commitForms(); };
    recipe_ = new HoleRecipeUi(this);
    recipe_->find = [this, was = std::make_shared<Viewer::Selection>()](Side side, bool again) -> std::expected<FoundHoles, QString> {
        const Viewer::Selection picked = again ? *was : viewer_->selection();
        // Where holes are picked on a model it is only those, also when they are not there any more.
        std::vector<Uid> whole = picked.bodies;
        for (std::size_t i = 0; i < picked.shapes.size(); ++i) if (picked.shapes[i].ShapeType() >= TopAbs_FACE) std::erase(whole, picked.owner[i]);
        auto all = holesFrom(doc_.state(), picked.geometry, picked.shapes, whole, side, true);
        if (!all) return std::unexpected(all.error());
        *was = picked;
        // What is drawn on the side starts at the stock.
        if (const auto around = bounds(doc_.state().stockSeen(side))) for (HoleGroup& g : *all) if (g.plane == MillPlane::Around && g.top <= 0) g.top = around->xMax;
        return FoundHoles{*all, holesFrom(doc_.state(), {}, {}, picked.bodies, side, true).value_or(std::vector<HoleGroup>{})};
    };
    recipe_->side = [this] { const auto sel = viewer_->selection(); return sel.bodies.empty() ? (doc_.state().plane().second ? Side::Sub : Side::Main) : doc_.state().shapeAtSecond({}, sel.bodies[0]) ? Side::Sub : Side::Main; };
    recipe_->choice = [this] { return machine_.spindles > 1; };
    recipe_->turns = [this] { return machine_.turns(); };
    recipe_->tools = [this] { return doc_.state().tools; };
    recipe_->fresh = [this](Process p, int tool, Side side) {
        QString trouble;
        const Operation o = freshProcess(doc_.state(), p, tool, true, side, nullptr, &trouble);
        if (!trouble.isEmpty()) statusBar()->showMessage(trouble, 12000);
        return o;
    };
    recipe_->use = [this](const std::vector<Operation>& work, bool run) {
        if (!canRun(machine_, Process::Holes)) { error(tr("%1 cannot do this. Choose another machine in the document, or another process.").arg(QString::fromStdString(machine_.name))); return false; }
        commitForms();
        doc_.edit(tr("Hole recipe"), [&](State& s) {
            s.processes.clear();
            for (const Operation& o : work) { ProcessTile p; p.tile = static_cast<int>(s.processes.size()) + 1; p.op = o; p.hasTool = p.hasProcess = true; s.processes.push_back(std::move(p)); }
        });
        operations_->select({});
        return !run || doIt();
    };
    connect(recipe_, &HoleRecipeUi::problem, this, qOverload<const QString&>(&MainWindow::error));
    report_ = new ReportPalette(doc_, this);
    report_->data = [this] {
        ReportData d;
        if (const auto t = times()) { d.job = job_; d.results = results_; d.minutes = t->all(); d.changing = t->changing; }
        else d.job = doc_.state().job();
        d.job.machine = machine_;
        d.file = QFileInfo(doc_.path).fileName();
        if (const auto last = lastProgram()) d.program = QFileInfo(last->file).fileName() + ", " + QLocale().toString(last->at, "dd.MM.yyyy HH:mm");
        d.older = checked_ && checked_->changes.any();
        d.zero = zeroPoints(postDir() + "/" + doc_.state().setup.post);
        return d;
    };
    report_->photograph = [this] {
        const QString file = QDir::tempPath() + QStringLiteral("/nordcam-report-%1.png").arg(QCoreApplication::applicationPid());
        const QImage image = viewer_->saveImage(file, true, true) ? QImage(file) : QImage();
        QFile::remove(file);
        return image;
    };
    report_->askFile = [this](const QString& title, const QString& filter, const QString& name) { return askFile(true, title, filter, name); };
    connect(report_, &ReportPalette::problem, this, qOverload<const QString&>(&MainWindow::error));
    connect(library_, &Library::problem, this, qOverload<const QString&>(&MainWindow::error));
    connect(library_, &Library::added, this, [this](int kind, const std::set<int>& tiles) { (kind == Library::Tools ? tools_ : kind == Library::Operations ? operations_ : processes_)->select(tiles); });
    connect(library_, &Library::added, this, [this] { if (const QVariant p = choices_ && new_->isVisible() ? choices_->property("process") : QVariant(); p.isValid()) chooseTool(static_cast<Process>(p.toInt()), choices_->property("place").toInt()); }); // one of them may be what the process waits for
    connect(library_, &Library::numbered, this, &MainWindow::tellNumbers);
    connect(bag_, &BodyBag::propertiesWanted, model_, &ModelProperties::show);
    buildColumns();
    buildCam();
    buildSim();
    buildPost();
    buildPalettes();
    buildMenus();
    cursor_ = new QLabel;
    cursor_->setFont(codeFont());
    info_ = new QLabel;
    hint_ = new QLabel;
    auto* trash = new Trash;
    setBalloon(trash, tr("<b>Trash</b><br>Drag tools, processes, operations or dimensions here to delete them."));
    trash->setToolTip(tr("Trash"));
    connect(trash, &Trash::dropped, this, &MainWindow::deleteTiles);
    statusBar()->addWidget(hint_);
    statusBar()->addWidget(info_, 1);
    statusBar()->addPermanentWidget(cursor_);
    statusBar()->addPermanentWidget(trash);
    connect(geometry_, &GeometryUi::problem, this, qOverload<const QString&>(&MainWindow::error));
    connect(solids_, &SolidsUi::problem, this, qOverload<const QString&>(&MainWindow::error));
    connect(geometry_, &GeometryUi::hint, hint_, &QLabel::setText);
    connect(viewer_, &Viewer::cursorMoved, this, [this](Point p) {
        const State& s = doc_.state();
        const double u = unitScale();
        const int places = inches() ? 4 : 3;
        // A diameter is never negative; below the centre line the side is told after it.
        const double x = p.x * s.vScale() * u;
        const QString below = x * std::pow(10.0, places) <= -0.5 ? QStringLiteral(" (X-)") : QString();
        cursor_->setText(s.lathe() ? s.setup.diameters ? QStringLiteral("Z %1   X ⌀%2").arg(p.z * u, 0, 'f', places).arg(std::abs(x), 0, 'f', places) + below : QStringLiteral("Z %1   X R%2").arg(p.z * u, 0, 'f', places).arg(x, 0, 'f', places)
                                   : QStringLiteral("H %1   V %2").arg(p.z * u, 0, 'f', places).arg(p.x * u, 0, 'f', places));
    });
    connect(viewer_, &Viewer::selectionChanged, this, [this] {
        const auto s = viewer_->selection();
        if (!s.empty()) { reopened_.clear(); reopenedSurface_.reset(); }
        picks_->setText(selectionText(s, doc_.state(), *viewer_));
        updateMarkers();
    });
    viewer_->nameOf = [this](const Target& t) { return pickName(t, doc_.state(), *viewer_); };
    // After a moment the status bar tells what more a click can do there.
    connect(viewer_, &Viewer::hoveredFor, this, [this](bool on) {
        const auto t = on ? viewer_->hovered() : std::nullopt;
        QStringList what;
        if (t && t->body && viewer_->pickMode() != PickMode::Bodies) if (const auto map = viewer_->partMap(t->body)) {
            const auto more = map->around(t->shapes, viewer_->ways());
            what << tr("Double-click: %1").arg(more.empty() ? tr("the whole model") : groupName(more.front()));
        }
        if (t && viewer_->manyUnder()) what << tr("Tab: what is behind it");
        info_->setText(what.join(QStringLiteral("   ·   ")));
    });
    connect(viewer_, &Viewer::elsewhereClicked, this, [this](int id, bool twice) {
        const Element* e = doc_.state().sketch.find(id);
        if (!e) return;
        if (!twice) { statusBar()->showMessage(tr("This geometry is in workgroup %1. Double-click it to work there.").arg(e->group), 6000); return; }
        groups_->makeCurrent(e->group);
        geometry_->selectShape(id);
    }, Qt::QueuedConnection);
    connect(picks_, &PickBar::listWanted, partList_, &Palette::open);
    connect(viewer_, &Viewer::featureDoubleClicked, geometry_, &GeometryUi::selectShape);
    connect(viewer_, &Viewer::bodyDoubleClicked, this, [this](int uid) { doc_.edit(tr("Put in the bag"), [uid](State& s) { for (Body& b : s.bodies) if (b.uid == uid) b.visible = false; }); });
    connect(viewer_, &Viewer::menuRequested, this, &MainWindow::workspaceMenu);
    connect(viewer_, &Viewer::markersMoved, this, [this](const Markers& m) {
        if (!shown_) return;
        setMarked(shownSlot_, m);
        QMetaObject::invokeMethod(this, &MainWindow::updateMarkers, Qt::QueuedConnection);
        for (const double d : {m.beyondA, m.beyondB}) if (d > 0) statusBar()->showMessage(tr("The cut goes %1 past the shape.").arg(lenUnit(d)), 6000);
    });
    connect(viewer_, &Viewer::wayMoved, this, &MainWindow::moveWay, Qt::QueuedConnection);
    connect(viewer_, &Viewer::directionClicked, this, &MainWindow::turnDirection, Qt::QueuedConnection);
    connect(viewer_, &Viewer::offsetClicked, this, &MainWindow::chooseOffset, Qt::QueuedConnection);
    connect(viewer_, &Viewer::dimensionMoved, this, [this](int id, Point at) { doc_.edit(tr("Move dimension"), [&](State& s) { for (Dimension& d : s.dimensions) if (d.id == id) d.at = at; }); });
    connect(viewer_, &Viewer::deletePressed, this, &MainWindow::deleteSelected, Qt::QueuedConnection);
    viewer_->overTrash = [trash](QPoint p) { return trash->rect().adjusted(-12, -12, 12, 12).contains(trash->mapFromGlobal(p)); };
    connect(viewer_, &Viewer::dimensionsDropped, this, [this](const QList<int>& ids) { doc_.edit(tr("Delete"), [&](State& s) { std::erase_if(s.dimensions, [&](const Dimension& d) { return ids.contains(d.id); }); }); });
    connect(viewer_, &Viewer::filesDropped, this, [this](const QStringList& files) { for (const QString& f : files) if (!f.endsWith(".ncam", Qt::CaseInsensitive) || confirmDiscard()) openPath(f); });
    connect(&doc_, &Document::changed, this, &MainWindow::refresh);
    progressWindow_ = new ProgressWindow(this, viewer_);
    progressWindow_->underway = [this] { return underway(); };
    connect(progressWindow_, &ProgressWindow::moved, this, [this](int percent) { if (waiting_ && !reading_.progress) total_->setText(tr("Calculating") + QStringLiteral(" <b>%1 %</b>").arg(percent)); });
    connect(&watcher_, &QFutureWatcherBase::finished, this, [this] {
        waiting_ = false;
        if (calculatedFor_ == opened_) { // and not of a part that is closed
            results_ = watcher_.result();
            resultsOf_ = calculating_;
        } else again_ = true;
        if (std::exchange(again_, false) || progress_->stopped()) { // what was done until then is kept
            calculated_ = false;
            recalculate(asked_);
            return;
        }
        asked_ = Calculate::Changed;
        for (std::size_t i = 0; i < std::min(results_.size(), progress_->took.size()); ++i)
            if (const Operation& o = job_.operations[i]; !o.off && !results_[i].kept && results_[i].error.empty()) took_[o.tile] = {o.process, progress_->took[i]};
        showResults();
        progressWindow_->follow();
        if (std::exchange(saveAgain_, false) && !doc_.modified() && !doc_.path.isEmpty() && !doc_.changedOnDisk()) if (const QString e = doc_.save(doc_.path); !e.isEmpty()) statusBar()->showMessage(e, 10000);
    });
    doc_.calculated = [this]() -> Document::Paths {
        if (waiting_ || results_.empty() || results_.size() != doc_.state().operations.size()) return {};
        const std::string all = packResults(job_, results_);
        return {madeBy(), qCompress(reinterpret_cast<const uchar*>(all.data()), static_cast<qsizetype>(all.size()), 1)};
    };
    connect(total_, &QLabel::linkActivated, this, &MainWindow::calculateOutdated);
    connect(&cutter_, &QFutureWatcherBase::finished, this, [this] {
        if (!cutting_ || !cutter_.future().isFinished()) return; // it was not needed after all
        cutting_ = false;
        if (sim_->isVisible()) showPicture(cuttingAt_.first, cuttingAt_.second, cutter_.result());
        if (std::exchange(behind_, false) && sim_->isVisible()) playOn();
    });
    timer_.setInterval(33);
    connect(&timer_, &QTimer::timeout, this, [this] {
        if (waiting_) return; // the operations have changed, and their paths are on the way
        // The slider is a multiple of the time the machine takes, by the clock on the wall. After a pause it does not jump ahead.
        double left = static_cast<double>(std::min<qint64>(clock_.restart(), 200)) / 60000.0 * playSpeed();
        while (left > 0 && played_ < slider_->maximum()) {
            const auto [i, n] = locate(played_ + 1e-9);
            const Toolpath& path = results_[i].path;
            const Operation& op = job_.operations[i];
            const auto k = static_cast<std::size_t>(n);
            const bool transfer = op.process == Process::Transfer;
            if (n > 1e-6) passed_ = -1;
            else if (passed_ != static_cast<int>(i) && stopsBefore(i)) {
                passed_ = static_cast<int>(i);
                played_ = startOf(i);
                { const QSignalBlocker block(slider_); slider_->setValue(static_cast<int>(played_)); }
                playButton_->setChecked(false);
                showPlayback();
                simText_->setText("<b>" + tr("Stopped before %1").arg(operationTitle(i).toHtmlEscaped()) + "</b>   " + tr("Press play to go on."));
                return;
            }
            if (k >= steps(i)) { played_ = std::floor(played_) + 1; continue; }
            const double done = n - static_cast<double>(k);
            // The rapid speed of W is a guess.
            const double time = transfer ? std::abs(op.transferW.value_or(0)) / 30000 : k == 0 ? 0.0 : mills(op.process) ? millMinutes(path, k, machine_.rapid) : moveMinutes(job_.operations[i], path.moves[k - 1].to, path.moves[k], machine_.rapid);
            const double rest = time * (1.0 - done);
            if (rest <= left) { left -= rest; played_ = std::floor(played_ + 1e-9) + 1; } else { played_ += left / time; left = 0; }
        }
        { const QSignalBlocker block(slider_); slider_->setValue(static_cast<int>(played_)); }
        if (played_ < slider_->maximum()) { playOn(); return; }
        showPlayback();
        playButton_->setChecked(false);
    });
    qApp->installEventFilter(this);
    // The field stays the one to fill in while the workspace has the focus.
    connect(qApp, &QApplication::focusChanged, this, [this](QWidget*, QWidget* now) {
        if (auto* b = qobject_cast<QDoubleSpinBox*>(now)) field_ = b;
        else if (now && now->window() != this) field_ = nullptr;
    });
    viewer_->mayTake = [this] { return fieldToFill() != nullptr; };
    viewer_->beforeWay = [this] { commitForms(); };
    viewer_->taking = [this](const cad::Reading& r, bool second) {
        const auto* b = fieldToFill();
        const auto v = b ? valueFor(b, r, second) : std::nullopt;
        return v ? b->textFromValue(std::clamp(*v, b->minimum(), b->maximum())) + b->suffix() : QString();
    };
    connect(viewer_, &Viewer::taken, this, &MainWindow::fillField);
    resize(1440, 900);
    columns_->setObjectName("columns");
    left_->setObjectName("left");
    { // as it was when it was closed
        const QSettings set;
        if (const QByteArray g = set.value("window/place").toByteArray(); !g.isEmpty()) restoreGeometry(g);
        for (QSplitter* p : {columns_, left_}) if (const QByteArray g = set.value("window/" + p->objectName()).toByteArray(); !g.isEmpty()) p->restoreState(g);
    }
    // Written down a little after a change too, for the program is not always closed with its own button.
    layout_.setSingleShot(true);
    layout_.setInterval(2000);
    connect(&layout_, &QTimer::timeout, this, [this] { if (isVisible() && !isMinimized()) keepLayout(); });
    for (const QSplitter* p : {columns_, left_}) connect(p, &QSplitter::splitterMoved, this, [this] { layout_.start(); });
    oneSpindle_->setChecked(QSettings().value("oneSpindle").toBool());
    close_->setChecked(QSettings().value("closeSpindles").toBool());
    setLevel(QSettings().value("level", 2).toInt());
    refresh();
}
MainWindow::~MainWindow() {
    qApp->removeEventFilter(this);
    for (Palette* p : findChildren<Palette*>()) p->disconnect(this);
    doc_.disconnect(this);
    watcher_.disconnect(this);
    if (progress_) progress_->stop();
    watcher_.waitForFinished();
    cutter_.disconnect(this);
    cutter_.waitForFinished();
}
void MainWindow::error(const QString& text) { if (!text.isEmpty()) QMessageBox::warning(this, "NordCAM", text); }

QString MainWindow::askFile(bool save, const QString& title, const QString& filter, const QString& name, const QString& in, bool remember) {
    QSettings s;
    const QString dir = in.isEmpty() ? s.value("folder", QDir::homePath()).toString() : in;
    QString used, f = save ? QFileDialog::getSaveFileName(this, title, dir + "/" + fileName(name), filter, &used) : QFileDialog::getOpenFileName(this, title, dir, filter);
    if (save && !f.isEmpty()) if (const QString full = withEnding(f, filter, used); full != f) {
        if (QFile::exists(full) && QMessageBox::question(this, "NordCAM", tr("%1 exists already. Replace it?").arg(QDir::toNativeSeparators(full))) != QMessageBox::Yes) return {};
        f = full;
    }
    if (!f.isEmpty() && remember) s.setValue("folder", QFileInfo(f).path());
    return f;
}
QString MainWindow::postDir() const { return ::postDir(); }
QString MainWindow::defaultsFile() { return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/default.ncam"; }

// ---- Building the window --------------------------------------------------
void MainWindow::buildColumns() {
    const auto column = [](const QString& title, QWidget* list, QWidget* corner, QWidget* above = nullptr) {
        auto* w = new QWidget;
        auto* l = new QVBoxLayout(w);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(0);
        auto* t = new QLabel(title);
        setLook(t, "heading");
        t->setMinimumHeight(24);
        auto* top = new QHBoxLayout;
        top->setContentsMargins(11, 6, 6, 4);
        top->addWidget(t, 1);
        top->addWidget(corner);
        l->addLayout(top);
        if (above) l->addWidget(above);
        l->addWidget(list, 1);
        return w;
    };
    tools_ = new TileList("tool", 999);
    processes_ = new TileList("process", 99);
    operations_ = new TileList("operation", 999);
    setBalloon(tools_, tr("<b>Tools</b><br>Double-click an empty place to make a tool, or a tool to change it. Drag tools to another place, or to the process list."));
    setBalloon(processes_, tr("<b>Processes</b><br>Double-click an empty place to choose the machining and the tool step by step, or drag a tool and a machining function to the same place. Select the shape, the model or faces on the model, and press Do It."));
    setBalloon(operations_, tr("<b>Operations</b><br>Finished toolpaths in the order they are run. Double-click one to get its processes and geometry back. Click the line between two of them to put new operations there."));
    auto* buttons = new QWidget;
    auto* bl = new QHBoxLayout(buttons);
    bl->setContentsMargins(5, 2, 5, 4);
    bl->setSpacing(4);
    const auto button = [&](const QString& t, const QString& balloon, const char* look, auto f) {
        auto* b = new QPushButton(t);
        b->setFocusPolicy(Qt::NoFocus);
        b->setMinimumWidth(20);
        setLook(b, look);
        setBalloon(b, "<b>" + t + "</b><br>" + balloon);
        connect(b, &QPushButton::clicked, this, f);
        return b;
    };
    const QString make = tr("Makes operations from all processes, on the selected shape."), again = tr("Replaces the selected operations with new ones from the processes.");
    doIt_ = button(tr("Do It"), make, "go", [this] { doIt(); });
    redoIt_ = button(tr("Redo", "operations"), again, "again", [this] { doIt(true); });
    clear_ = button(tr("Clear"), tr("Empties the process list. The operations stay."), "quiet", [this] { clearProcesses(); });
    for (auto* b : {doIt_, redoIt_, clear_}) bl->addWidget(b, 1);
    const auto plus = [this](const char* id, const QString& name, auto f) {
        auto* b = iconButton(uiIcon("plus"), name, tr("Makes one in the empty place that is chosen, or else in the first free one."), 16);
        b->setObjectName(id);
        connect(b, &QToolButton::clicked, this, f);
        return b;
    };
    auto* newTool = plus("addTool", tr("New tool"), [this] { std::vector<int> used; for (const Tool& t : doc_.state().tools) used.push_back(t.tile); openTool(tools_->emptyPlace() ? tools_->emptyPlace() : doc_.state().freeTile(used)); });
    auto* newOne = plus("addProcess", tr("New process"), [this] { std::vector<int> used; for (const ProcessTile& t : doc_.state().processes) used.push_back(t.tile); newProcess(processes_->emptyPlace() ? processes_->emptyPlace() : doc_.state().freeTile(used)); });
    total_ = new QLabel;
    total_->setObjectName("totalTime");
    total_->setContentsMargins(11, 6, 8, 7);
    total_->setTextFormat(Qt::RichText);
    setBalloon(total_, tr("<b>Total time</b><br>Cutting, rapid moves and tool changes for all operations. The speed of the rapid moves and the time for a tool change are in the machine definition (MDD). Loading the part is not in it."));
    auto* list = iconButton(uiIcon("operations"), tr("Operation manager"), tr("A table of all operations with speed, feed and time."), 16);
    connect(list, &QToolButton::clicked, this, [this] { operationManager_->open(); });
    tools_->setHint(tr("Double-click to make a tool"));
    processes_->setHint(tr("Double-click to choose the machining"));
    operations_->setHint(tr("Do It puts the toolpaths here"));
    operations_->setInsertHint(tr("Click to put new operations here. Click again to put them last."));
    auto* left = left_ = new QSplitter(Qt::Vertical);
    left->addWidget(column(tr("Tools"), tools_, newTool));
    left->addWidget(column(tr("Processes"), processes_, newOne, buttons));
    left->setSizes({450, 350});
    left->setMinimumWidth(160);
    auto* right = column(tr("Operations"), operations_, list);
    right->layout()->addWidget(total_);
    right->setMinimumWidth(160);
    auto* all = columns_ = new QSplitter;
    all->addWidget(left);
    auto* middle = new QWidget;
    auto* ml = new QVBoxLayout(middle);
    ml->setContentsMargins(0, 0, 0, 0);
    ml->setSpacing(0);
    ml->addWidget(picks_ = new PickBar(viewer_));
    ml->addWidget(viewer_, 1);
    all->addWidget(middle);
    all->addWidget(right);
    all->setStretchFactor(1, 1);
    all->setSizes({172, 1096, 172});
    all->setChildrenCollapsible(false);
    setCentralWidget(all);
    // The same buttons once more, over the workspace.
    doItBox_ = new Palette(tr("Machine the selection"), this);
    doItBox_->setWindowOpacity(0.88);
    doItBox_->place({640, 760});
    auto* row = new QHBoxLayout;
    boxDoIt_ = button(tr("Do It"), make, "go", [this] { doIt(); });
    boxRedo_ = button(tr("Redo", "operations"), again, "again", [this] { doIt(true); });
    for (auto* b : {boxDoIt_, boxRedo_}) { b->setMinimumWidth(80); row->addWidget(b); }
    doItBox_->body()->addLayout(row);

    connect(tools_, &TileList::opened, this, [this](int n) { openTool(n); });
    connect(tools_, &TileList::clicked, this, [this](int n, Qt::KeyboardModifiers k) { if (k & (Qt::ControlModifier | Qt::ShiftModifier)) return; if (tool_.palette->isVisible() && toolAt(n) >= 0 && n != tool_.tile) openTool(n); });
    connect(tools_, &TileList::menuRequested, this, &MainWindow::toolMenu);
    connect(tools_, &TileList::dropped, this, [this](const QString& kind, const QList<int>& what, int at) { if (kind == "tool") moveTiles('t', {what.begin(), what.end()}, at); });
    connect(processes_, &TileList::opened, this, [this](int n) {
        const int i = processAt(n);
        if (i >= 0 && doc_.state().processes[static_cast<std::size_t>(i)].hasProcess) openProcess(n); else newProcess(n);
    });
    connect(processes_, &TileList::clicked, this, [this](int n, Qt::KeyboardModifiers k) { if (k & (Qt::ControlModifier | Qt::ShiftModifier)) return; const int i = processAt(n); if (process_.palette->isVisible() && i >= 0 && n != process_.tile && doc_.state().processes[static_cast<std::size_t>(i)].hasProcess) openProcess(n); });
    connect(processes_, &TileList::selectionChanged, this, &MainWindow::updateMarkers);
    connect(processes_, &TileList::menuRequested, this, &MainWindow::processMenu);
    connect(processes_, &TileList::dropped, this, [this](const QString& kind, const QList<int>& what, int at, Qt::KeyboardModifiers m) {
        std::vector<int> places{at};
        if ((m & Qt::AltModifier) && !processes_->selection().empty()) places.assign(processes_->selection().begin(), processes_->selection().end());
        if (kind == "process") moveTiles('p', {what.begin(), what.end()}, at);
        else if (places.size() == 1 && processes_->droppedBetween() && (kind == "function" || kind == "tool")) makeRoom(at, static_cast<int>(what.size()));
        if (kind == "function") for (const int p : places) placeProcess(static_cast<Process>(what[0]), p);
        if (kind == "tool") { if (places.size() > 1) for (const int p : places) placeTool(what[0], p); else for (int i = 0; i < what.size(); ++i) placeTool(what[i], at + i); }
        if (kind == "operation" && !what.isEmpty()) openOperation(what[0]);
    });
    connect(operations_, &TileList::opened, this, [this](int n) { if (operationAt(n) >= 0) openOperation(n); });
    connect(operations_, &TileList::menuRequested, this, &MainWindow::operationMenu);
    connect(operations_, &TileList::selectionChanged, this, [this] { updateButtons(); showChanged(); showResults(); });
    connect(operations_, &TileList::dropped, this, [this](const QString& kind, const QList<int>& what, int at) {
        if (kind == "operation") moveTiles('o', {what.begin(), what.end()}, at);
        if (kind == "process") { if (operations_->droppedBetween()) operations_->setInsertAt(at); doIt(); }
    });
}

void MainWindow::buildCam() {
    cam_ = new Palette(tr("Machining"), this);
    cam_->place({330, 104});
    std::vector<QWidget*> all;
    const std::array text{tr("Removes the stock outside the shape in many cuts."), tr("Follows the shape in one cut."), tr("Plunges the shape with a grooving tool."), tr("Cuts a thread along a cylinder."),
                          tr("Drills along the centre line."), tr("Parts the workpiece off."), tr("Your own lines of code between the operations."),
                          tr("Moves the part from one spindle to the other."), tr("Drills, taps and mills holes with the milling spindle, in the front or from the side, and at several angles of the C axis."), tr("Mills along a shape: outside, inside or on the line, in depths or in a spiral, with radius compensation and chamfers."),
                          tr("Clears an area: pockets with islands, open sides, the material around a shape, flats, and what a larger tool left."),
                          tr("Mills threads in holes and around bosses, with a thread mill that has one tooth or several rows."),
                          tr("Clears an area with thin cuts at the full depth. The tool is never far into the material, and turns before it reaches a corner."),
                          tr("Finishes the surfaces of a model: all of it or only some faces, in levels where it is steep and in rows or rings on the rest, or only where stock is left.")};
    static_assert(text.size() == kProcesses);
    for (int i = 0; i < static_cast<int>(text.size()); ++i) {
        const auto p = static_cast<Process>(i);
        auto* b = new DragButton("function", i);
        b->setObjectName(QStringLiteral("function%1").arg(i));
        b->setIcon(processIcon(p));
        b->setIconSize({34, 34});
        b->setText(processName(p));
        b->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        b->setAutoRaise(true);
        b->setFocusPolicy(Qt::NoFocus);
        setBalloon(b, "<b>" + processName(p) + "</b><br>" + text[static_cast<std::size_t>(i)] + " " + tr("Drag it to a place in the process list, or double-click it for the next place. With Alt it is given to all selected processes."));
        connect(b, &DragButton::doubleClicked, this, [this, p](Qt::KeyboardModifiers m) {
            const std::set<int> chosen = processes_->selection();
            if ((m & Qt::AltModifier) && !chosen.empty()) { for (const int t : chosen) placeProcess(p, t); return; }
            const State& s = doc_.state();
            if (chosen.size() == 1) if (const int k = processAt(*chosen.begin()); k >= 0 && !s.processes[static_cast<std::size_t>(k)].hasProcess) return placeProcess(p, *chosen.begin());
            if (const int n = processes_->emptyPlace()) return placeProcess(p, n);
            std::vector<int> used;
            for (const ProcessTile& t : s.processes) used.push_back(t.tile);
            placeProcess(p, s.freeTile(used));
        });
        b->setToolTip("<b>" + processName(p) + "</b><br>" + text[static_cast<std::size_t>(i)]);
        all.push_back(b);
    }
    cam_->body()->addLayout(sections({{tr("Turning"), {all[0], all[1], all[2], all[3], all[5]}}, {tr("Holes"), {all[4], all[8]}}, {tr("Milling"), {all[9], all[10], all[12], all[13], all[11]}}, {tr("Other"), {all[6], all[7]}}}, 8, 3));
    connect(cam_, &Palette::visibilityChanged, this, [this] { updateButtons(); });
}

// Shows where the operations start, and where something is wrong.
class MarkedSlider : public QSlider {
public:
    struct Mark { int at; enum Kind { Start, Stop, Wrong } kind; };
    std::function<std::vector<Mark>()> marks;
    MarkedSlider() : QSlider(Qt::Horizontal) {}
protected:
    void paintEvent(QPaintEvent* e) override {
        QSlider::paintEvent(e);
        QStyleOptionSlider o;
        initStyleOption(&o);
        const int handle = style()->pixelMetric(QStyle::PM_SliderLength, &o, this), room = width() - handle;
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        for (const auto& [at, kind] : marks()) {
            if (at < minimum() || at > maximum()) continue;
            const int x = handle / 2 + QStyle::sliderPositionFromValue(minimum(), maximum(), at, room);
            if (kind == Mark::Wrong) { // the same triangle as beside the text
                p.setPen(Qt::NoPen);
                p.setBrush(theme().error);
                p.drawPolygon(QPolygonF{{x - 4.0, height() - 0.5}, {x + 4.0, height() - 0.5}, {x + 0.0, height() - 7.5}});
                continue;
            }
            p.setPen(QPen(kind == Mark::Stop ? theme().error : theme().dim, kind == Mark::Stop ? 2 : 1));
            p.drawLine(x, 0, x, kind == Mark::Stop ? height() : 4);
        }
    }
};

void MainWindow::buildSim() {
    sim_ = new Palette(tr("Simulation"), this, true);
    sim_->place({420, 640});
    auto* row = new QHBoxLayout;
    row->setSpacing(1);
    const auto button = [&](const char* icon, const QString& name, const QString& balloon, auto f) { auto* b = iconButton(uiIcon(icon), name, balloon); connect(b, &QToolButton::clicked, this, f); row->addWidget(b); return b; };
    withKey(button("rewind", tr("To the start"), tr("Shows the workpiece before the first operation that is simulated."), [this] { setPlayback(slider_->minimum()); }), "Home");
    withKey(button("prev_op", tr("Previous operation"), tr("Goes back to where this operation starts, and then to the one before."), [this] { toOperation(false); }), "Page Up");
    playButton_ = button("play", tr("Play"), tr("Runs the operations. Press again to stop."), [] {});
    playButton_->setCheckable(true);
    playButton_->setObjectName("play");
    withKey(playButton_, tr("Space"));
    connect(playButton_, &QToolButton::toggled, this, [this](bool on) {
        playButton_->setIcon(uiIcon(on ? "pause" : "play"));
        if (on && played_ >= slider_->maximum()) slider_->setValue(slider_->minimum());
        if (on && !results_.empty()) { const auto [i, n] = locate(played_ + 1e-9); passed_ = n <= 1e-6 ? static_cast<int>(i) : -1; } // it does not stop where it already stands
        if (on) { showPlayback(); clock_.start(); timer_.start(); } else timer_.stop();
    });
    withKey(button("step", tr("One move"), tr("Runs one single move. The arrow to the left goes one back."), [this] { setPlayback(slider_->value() + 1); }), "→");
    withKey(button("next_op", tr("Next operation"), tr("Runs to the end of this operation."), [this] { toOperation(true); }), "Page Down");
    withKey(button("to_end", tr("To the end"), tr("Shows the finished workpiece."), [this] { setPlayback(slider_->maximum()); }), "End");
    row->addSpacing(8);
    cut_ = button("cut_open", tr("Cut open"), tr("Shows the workpiece with a quarter removed."), [this] { showPlayback(); });
    cut_->setObjectName("cutOpen");
    cut_->setCheckable(true);
    cut_->setChecked(true);
    glass_ = button("glass", tr("See through"), tr("Makes the workpiece transparent."), [this] { showPlayback(); });
    glass_->setCheckable(true);
    compare_ = button("compare", tr("Compare with the finished part"), tr("Colours the workpiece by how much material is left outside the finished part, and where too much is cut. Hold the mouse at the edge of the workpiece to read the number. Threads are left out."), [this] { showPlayback(); });
    compare_->setObjectName("compare");
    compare_->setCheckable(true);
    button("model", tr("Make model"), tr("Turns the simulated workpiece into a model, which can be stock for the next setup."), [this] { stockToModel(); });
    row->addSpacing(8);
    row->addWidget(new QLabel(tr("Speed")));
    speed_ = new QSlider(Qt::Horizontal);
    speed_->setObjectName("speed");
    speed_->setFocusPolicy(Qt::NoFocus); // it has keys of its own, and the arrows are for the slider
    speed_->setRange(0, 100);
    speed_->setFixedWidth(140);
    setBalloon(speed_, tr("<b>Speed</b><br>1× is the time the machine takes. Drag to the right for faster, or press + and −."));
    speedText_ = new QLabel;
    speedText_->setMinimumWidth(44);
    connect(speed_, &QSlider::valueChanged, this, [this](int v) {
        const double k = playSpeed();
        speedText_->setText(QString::number(k, 'f', k < 10 ? 1 : 0) + QStringLiteral("×"));
        QSettings().setValue("simSpeed", v);
    });
    row->addSpacing(6);
    row->addWidget(speed_);
    row->addSpacing(6);
    row->addWidget(speedText_);
    speed_->setValue(std::max(1, QSettings().value("simSpeed", 48).toInt()));
    row->addStretch(1);
    sim_->body()->addLayout(row);
    auto* which = new QHBoxLayout;
    which->addWidget(new QLabel(tr("Simulate")));
    only_ = new QComboBox;
    only_->setObjectName("simOnly");
    only_->setFocusPolicy(Qt::TabFocus); // after a choice the keys are for the simulation
    only_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    setBalloon(only_, tr("<b>Simulate</b><br>All the operations, or only one of them. The workpiece is then drawn as it is when that operation starts, and the slider and the buttons stay inside it."));
    connect(only_, &QComboBox::activated, this, [this] { simulateOnly(only_->currentData().toInt()); });
    which->addWidget(only_, 1);
    stops_ = iconButton(uiIcon("op_stop"), tr("Optional stop"), tr("While it is pressed in, the simulation waits before the operations that are ticked in the list beside it. Press play to go on. The NC program is not changed."));
    stops_->setObjectName("simStops");
    stops_->setCheckable(true);
    stops_->setChecked(QSettings().value("simStops", true).toBool());
    stops_->setPopupMode(QToolButton::MenuButtonPopup);
    stopMenu_ = new QMenu(stops_);
    stops_->setMenu(stopMenu_);
    connect(stops_, &QToolButton::toggled, this, [this](bool on) { QSettings().setValue("simStops", on); slider_->update(); });
    connect(stopMenu_, &QMenu::aboutToShow, this, &MainWindow::fillStops);
    which->addWidget(stops_);
    sim_->body()->addLayout(which);
    auto* marked = new MarkedSlider;
    marked->marks = [this] {
        std::vector<MarkedSlider::Mark> at;
        for (std::size_t i = 0; i < results_.size() && i < job_.operations.size(); ++i) if (steps(i) > 0) at.push_back({startOf(i), stopsBefore(i) ? MarkedSlider::Mark::Stop : MarkedSlider::Mark::Start});
        for (const ProblemPlace p : problemPlaces()) if (!onlyTile_ || operationAt(onlyTile_) == static_cast<int>(p.operation)) at.push_back({startOf(p.operation) + static_cast<int>(p.move), MarkedSlider::Mark::Wrong});
        return at;
    };
    slider_ = marked;
    slider_->setObjectName("simWhere");
    slider_->setMinimumWidth(420);
    setBalloon(slider_, tr("<b>Where the simulation is</b><br>Drag to go forwards or back in the program. The arrow keys go one move at a time. The lines are where the operations start, and the red ones are optional stops. A red triangle is where something is wrong."));
    connect(slider_, &QSlider::valueChanged, this, [this](int v) { played_ = v; playOn(); });
    sim_->body()->addWidget(slider_);
    slider_->setFocus(); // for the keys, when the palette is clicked
    sim_->body()->addLayout(numbersRow());
    simText_ = new QLabel;
    simText_->setObjectName("simText");
    simText_->setWordWrap(true);
    simText_->setMaximumWidth(620);
    simText_->setTextInteractionFlags(Qt::LinksAccessibleByMouse);
    connect(simText_, &QLabel::linkActivated, this, [this](const QString& to) { showProblem({static_cast<std::size_t>(to.section(':', 0, 0).toULongLong()), to.section(':', 1).toDouble()}); });
    sim_->body()->addWidget(simText_);
    difference_ = new QLabel;
    difference_->setObjectName("difference");
    difference_->hide();
    difference_->setTextInteractionFlags(Qt::LinksAccessibleByMouse);
    connect(difference_, &QLabel::linkActivated, this, [this](const QString& place) {
        const std::size_t k = shownSub_ ? 1 : 0;
        const Comparison& c = viewer_->comparison(k);
        const bool most = place == "most";
        viewer_->showLeft(k, most ? c.mostAt : c.leastAt, lenUnit(most ? c.most : c.least));
    });
    sim_->body()->addWidget(difference_);
    // Not closed(): that comes while the palette is still seen, and then the chucks and the stock would stay away.
    connect(sim_, &Palette::visibilityChanged, this, [this](bool on) {
        if (on || sim_->isVisible()) return;
        playButton_->setChecked(false);
        shownStock_.clear();
        viewer_->hideStock();
        showSetting();
    });
}

void MainWindow::buildPalettes() {
    const auto form = [this](const QString& title, QPoint at) {
        auto* p = new Palette(title, this);
        p->place(at);
        connect(p, &Palette::escaped, p, &QWidget::close);
        p->onClose = [this] { commitForms(); return true; };
        return p;
    };
    tool_.palette = form(tr("Tool"), {188, 96});
    process_.palette = form(tr("Process"), {188, 96});
    setup_.palette = form(tr("Document control"), {330, 90});
    machineForm_.palette = form(tr("Machine definition (MDD)"), {360, 200});
    data_ = form(tr("Operation data"), {700, 200});
    formDoIt_ = new QPushButton;
    formDoIt_->setObjectName("formDoIt");
    formDoIt_->setFocusPolicy(Qt::NoFocus);
    connect(formDoIt_, &QPushButton::clicked, this, [this] { doIt(!operations_->selection().empty()); });
    process_.palette->addHeader(formDoIt_);
    new_ = form(tr("New process"), {188, 96});

    view_ = new Palette(tr("View"), this);
    view_->place({890, 104});
    std::vector<QWidget*> all;
    const auto button = [&](const char* icon, const QString& name, const QString& balloon, auto f) { auto* b = iconButton(uiIcon(icon), name, balloon, 24); connect(b, &QToolButton::clicked, this, f); all.push_back(b); return b; };
    const auto toggle = [&](const char* icon, const QString& name, const QString& balloon, bool on, auto f) { auto* b = button(icon, name, balloon, [] {}); b->setCheckable(true); b->setChecked(on); connect(b, &QToolButton::toggled, this, f); return b; };
    button("view_fit", tr("Show everything (F)"), tr("Zooms so that everything is seen."), [this] { viewer_->fitAll(); });
    button("view_plane", tr("Straight at the coordinate system"), tr("Turns the view to the current coordinate system."), [this] { viewer_->lookAt(doc_.state().plane()); });
    button("view_face", tr("End face"), tr("Looks along the spindle."), [this] { viewer_->setView(gp_Dir(0, 0, 1), gp_Dir(1, 0, 0)); })->setObjectName("viewEnd");
    button("view_face", tr("From the front"), tr("Looks along Y."), [this] { viewer_->setView(gp_Dir(0, -1, 0), gp_Dir(0, 0, 1)); })->setObjectName("viewFront");
    button("view_top", tr("From above"), tr("Looks down on the part."), [this] { if (machine_.turns()) viewer_->setView(gp_Dir(1, 0, 0), gp_Dir(0, -1, 0)); else viewer_->setView(gp_Dir(0, 0, 1), gp_Dir(0, 1, 0)); });
    button("view_iso", tr("Isometric"), tr("Looks from a corner."), [this] { lookFromCorner(); });
    toggle("labels", tr("Labels"), tr("Shows the number of each line, circle and point."), false, [this](bool on) { viewer_->setLabels(on); viewer_->show(doc_.state()); });
    button("part", tr("Use as finished part"), tr("The selected model, or the current workgroup, becomes the finished part."), [this] { usePart(); });
    button("stock", tr("Use as stock"), tr("The selected model, or the current workgroup, becomes the stock."), [this] { useStock(); });
    oneSpindle_ = toggle("one_spindle", tr("Only one spindle"), tr("Shows only the spindle that is worked on, or the one the simulation is at. Both are shown while the part goes over."), false, [this](bool on) { QSettings().setValue("oneSpindle", on); viewer_->showOneSpindle(on); });
    close_ = toggle("spindles_close", tr("Spindles close together"), tr("Draws a short distance between the spindles. Only the picture changes: the real distance is in the machine definition (MDD), and the program is the same."), false,
                    [this](bool on) { QSettings().setValue("closeSpindles", on); doc_.setClose(on); refresh(); if (!results_.empty()) showResults(); viewer_->fitAll(); });
    view_->body()->addLayout(sections({{tr("Spindles"), {oneSpindle_, close_}}, {tr("Look from"), {all[0], all[1], all[2], all[3], all[4], all[5]}}, {tr("Show"), {all[6]}}, {tr("Use as"), {all[7], all[8]}}}, 6, 2));

    using Rows = std::vector<QStringList>;
    groupManager_ = new Manager(tr("Workgroup manager"), {tr("No."), tr("Comment"), tr("Category"), tr("Visible"), tr("Type"), tr("Elements")}, this);
    groupManager_->rows = [this] { Rows r; const State& s = doc_.state(); for (const Workgroup& g : s.groups) r.push_back({QString::number(g.number), g.name, g.category, s.shown(g) ? tr("Yes") : tr("No"), g.stock ? tr("Stock") : tr("Part"), QString::number(std::ranges::count(s.sketch.items, g.number, &Element::group))}); return r; };
    connect(groupManager_, &Manager::opened, groups_, &GroupPanel::makeCurrent);
    toolManager_ = new Manager(tr("Tool manager"), {tr("Place"), tr("No."), tr("Name"), tr("Type"), tr("Measures"), tr("Holder"), tr("Tool material"), tr("Used by"), tr("In the cut"), tr("Life of an edge"), tr("Comment")}, this);
    toolManager_->rows = [this] {
        Rows r;
        const State& s = doc_.state();
        for (int i = 0; i < static_cast<int>(s.tools.size()); ++i) {
            const Tool& t = s.tools[static_cast<std::size_t>(i)];
            const bool known = times().has_value();
            const ToolUse use = known ? toolUse(job_, results_, t) : ToolUse{};
            QStringList used;
            for (const Operation& o : s.operations) if (usesTool(o.process) && o.toolId == i) used << (o.off ? QStringLiteral("(%1)") : QStringLiteral("%1")).arg(o.tile);
            r.push_back({QString::number(t.tile), toolId(t) + QStringLiteral("\t%1").arg(t.number + t.suffix / 100.0), QString::fromStdString(t.name), t.milling() ? millFormName(t.mill.form) : toolKindName(t.kind), toolMeasures(t), QString::fromStdString(t.holder), QString::fromStdString(t.material), used.join(", "), known && !used.isEmpty() ? clockText(use.cutting) : QString(),
                         partsText(use, t.life).isEmpty() ? t.life > 0 ? num(t.life) + tr(" min") : QString() : num(t.life) + tr(" min") + ", " + partsText(use, t.life), QString::fromStdString(t.comment)});
        }
        return r;
    };
    connect(toolManager_, &Manager::opened, this, &MainWindow::openTool);
    // Numbers with a unit are sorted by the number, which comes after the tab.
    const auto sorted = [](const QString& text) { return text.isEmpty() ? text : text + "\t" + text.section(' ', 0, 0); };
    const auto opRow = [this, sorted](int tile, const Operation& o, bool process, bool tool) {
        const State& s = doc_.state();
        const double down = depthOfCutIn(o);
        const Tool* t = tool && usesTool(o.process) && o.toolId < static_cast<int>(s.tools.size()) ? &s.tools[static_cast<std::size_t>(o.toolId)] : nullptr;
        return QStringList{QString::number(tile), process ? operationName(o) : QString(), t ? toolId(*t, s.tools) : QString(), o.side == Side::Sub ? tr("Second") : tr("Main"),
                           sorted(speedOf(o, ", ")), sorted(feedOf(o)), down > 0 ? sorted(lenUnit(down)) : QString(), coolantText(machine_, o), QString::fromStdString(o.comment)};
    };
    const QStringList columns{tr("Place"), tr("Process"), tr("Tool"), tr("Spindle"), tr("Speed"), tr("Feed"), tr("Depth of cut"), tr("Coolant"), tr("Comment")};
    processManager_ = new Manager(tr("Process manager"), columns, this);
    processManager_->rows = [this, opRow] { Rows r; for (const ProcessTile& p : doc_.state().processes) r.push_back(opRow(p.tile, p.op, p.hasProcess, p.hasTool)); return r; };
    connect(processManager_, &Manager::opened, this, &MainWindow::openProcess);
    operationManager_ = new Manager(tr("Operation manager"), columns + QStringList{tr("Time")}, this);
    operationManager_->rows = [this, opRow] {
        Rows r;
        const auto& ops = doc_.state().operations;
        for (std::size_t i = 0; i < ops.size(); ++i) r.push_back(opRow(ops[i].tile, ops[i], true, true) << (ops[i].off ? tr("Deactivated") : i < results_.size() && !waiting_ ? clockText(results_[i].cuttingTime) + QStringLiteral("\t%1").arg(results_[i].cuttingTime) : QString()));
        return r;
    };
    operationManager_->summary = [this] { return total_->text(); };
    connect(operationManager_, &Manager::opened, this, &MainWindow::openOperation);
    for (Manager* m : {groupManager_, toolManager_, processManager_, operationManager_}) connect(m, &Palette::visibilityChanged, m, [m](bool on) { if (on) m->refresh(); });
}

void MainWindow::buildMenus() {
    bar_ = addToolBar(tr("Commands"));
    bar_->setMovable(false);
    bar_->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    bar_->setIconSize({26, 26});
    setContextMenuPolicy(Qt::NoContextMenu);
    const auto panel = [this](const char* icon, const QString& name, const QString& balloon, Palette* p, bool two, const std::function<void()>& open = {}) {
        auto* a = bar_->addAction(uiIcon(icon), name);
        a->setCheckable(true);
        a->setWhatsThis("<b>" + name + "</b><br>" + balloon);
        connect(a, &QAction::triggered, this, [=](bool on) { if (!on) p->close(); else if (open) open(); else p->open(); });
        connect(p, &Palette::visibilityChanged, a, &QAction::setChecked);
        if (two) levelTwo_.push_back(a);
        return a;
    };
    panel("document", tr("Document"), tr("Machine, material, stock, clearances and comments, and the files."), setup_.palette, false, [this] { openSetup(); });
    auto* wg = panel("workgroups", tr("Workgroups"), tr("The list of workgroups. The arrow chooses the current one quickly."), groups_, false);
    auto* quick = new QMenu(this);
    connect(quick, &QMenu::aboutToShow, this, [this, quick] { GroupPanel::quickMenu(doc_, quick); });
    if (auto* b = qobject_cast<QToolButton*>(bar_->widgetForAction(wg))) { b->setMenu(quick); b->setPopupMode(QToolButton::MenuButtonPopup); }
    auto* cs = panel("cs", tr("Coordinates"), tr("The coordinate systems geometry is drawn in. The arrow chooses the current one quickly."), systems_, true);
    auto* systems = new QMenu(this);
    connect(systems, &QMenu::aboutToShow, this, [this, systems] { CsPanel::quickMenu(doc_, systems); });
    if (auto* b = qobject_cast<QToolButton*>(bar_->widgetForAction(cs))) { b->setMenu(systems); b->setPopupMode(QToolButton::MenuButtonPopup); }
    connect(cs, &QAction::toggled, this, [this](bool on) { if (on) systems_->tools()->open(); else systems_->tools()->close(); });
    panel("geometry", tr("Geometry"), tr("Draw points, lines, circles and shapes."), geometry_->palette(), false);
    panel("dimensions", tr("Dimensions"), tr("Measure geometry and write the numbers in the drawing."), geometry_->dimensions(), true);
    panel("solids", tr("Solids"), tr("Create, combine and change models."), solids_->palette(), true);
    panel("bag", tr("Body bag"), tr("Models that are put away."), bag_, true);
    bar_->addSeparator();
    panel("cam", tr("Machining"), tr("The machining functions that are dragged to the process list."), cam_, false);
    panel("sim", tr("Simulation"), tr("Runs the operations on the stock."), sim_, false, [this] { sim_->open(); showPlayback(); });
    postAction_ = panel("post", tr("Post"), tr("Writes the program for the machine."), post_, false);
    panel("report", tr("Report"), tr("The job report for the one at the machine: job, stock, jaws, tools, operations and times. Print it or save it as a PDF."), report_, false, [this] { commitForms(); report_->open(); });
    panel("library", tr("Library"), tr("Saved tools and operations. They are files, so they can be shared with other computers."), library_, false);
    bar_->addSeparator();
    panel("view", tr("View"), tr("Directions to look from, and what a click selects."), view_, false);
    auto* balloon = bar_->addAction(uiIcon("balloon"), tr("Balloons"));
    balloon->setCheckable(true);
    balloon->setShortcut(QKeySequence("Ctrl+B"));
    balloon->setWhatsThis(tr("<b>Balloons</b><br>Explains what the mouse points at."));
    connect(balloon, &QAction::toggled, this, [this](bool on) { balloons_ = on; });

    auto* file = menuBar()->addMenu(tr("&File"));
    file->addAction(uiIcon("new"), tr("New…"), QKeySequence::New, this, &MainWindow::newPart);
    auto* open = file->addAction(uiIcon("open"), tr("Open…"), QKeySequence::Open, this, &MainWindow::openFile);
    auto* recent = file->addMenu(tr("Recent parts"));
    recent->setObjectName("recentParts");
    connect(recent, &QMenu::aboutToShow, this, [this, recent] { fillRecent(recent); });
    auto* versions = file->addAction(tr("Earlier versions…"), this, &MainWindow::earlierVersions);
    connect(file, &QMenu::aboutToShow, this, [this, versions] { versions->setEnabled(!versionsOf(doc_.path).empty()); });
    file->addAction(tr("Close"), QKeySequence::Close, this, [this] { if (confirmDiscard()) doc_.begin(defaultsFile()); });
    file->addSeparator();
    auto* keep = file->addAction(uiIcon("save"), tr("Save"), QKeySequence::Save, this, [this] { save(false); });
    file->addAction(tr("Save as…"), QKeySequence("Ctrl+Shift+S"), this, [this] { save(true); });
    file->addAction(tr("Save copy"), this, &MainWindow::saveCopy);
    file->addAction(tr("Save as the default for new parts"), this, [this] { commitForms(); QDir().mkpath(QFileInfo(defaultsFile()).path()); error(doc_.saveDefault(defaultsFile())); });
    file->addSeparator();
    file->addAction(uiIcon("import"), tr("Import model…"), QKeySequence("Ctrl+I"), this, [this] { if (const QString f = askFile(false, tr("Import model"), modelFilter()); !f.isEmpty()) importModel(f); });
    file->addAction(tr("Export model…"), QKeySequence("Ctrl+E"), this, [this] { if (const QString f = askFile(true, tr("Export model"), "STEP (*.step);;STL (*.stl);;BREP (*.brep)", doc_.state().setup.name + ".step"); !f.isEmpty()) exportModel(f); });
    file->addSeparator();
    file->addAction(tr("Print drawing…"), QKeySequence::Print, this, &MainWindow::print);
    file->addAction(uiIcon("report"), tr("Job report…"), this, [this] { commitForms(); report_->open(); });
    file->addAction(tr("Preferences…"), this, [this] {
        const QVariant language = QSettings().value("language", "nb");
        if (!editSettings(this)) return;
        setLevel(QSettings().value("level", 2).toInt());
        checkAgain();
        if (QSettings().value("language", "nb") == language) return;
        if (!closeEditors(this)) return QSettings().setValue("language", language); // the window keeps the one it has
        commitForms();
        emit appearanceChanged();
    });
    file->addAction(tr("Quit"), QKeySequence::Quit, this, &QWidget::close);

    auto* edit = menuBar()->addMenu(tr("&Edit"));
    undo_ = edit->addAction(uiIcon("undo"), tr("Undo"), QKeySequence::Undo, this, [this] { commitForms(false); doc_.undo(); }); // what is typed in a form is the last change
    redo_ = edit->addAction(uiIcon("redo"), tr("Redo"), QKeySequence::Redo, this, [this] { commitForms(false); doc_.redo(); });
    // The menu says what is undone; the button keeps its width.
    undo_->setIconText(tr("Undo"));
    redo_->setIconText(tr("Redo"));
    QAction* first = bar_->actions().constFirst();
    bar_->insertActions(first, {open, keep, undo_, redo_});
    if (auto* b = qobject_cast<QToolButton*>(bar_->widgetForAction(open))) { b->setMenu(recent); b->setPopupMode(QToolButton::MenuButtonPopup); }
    bar_->insertSeparator(first);
    edit->addSeparator();
    edit->addAction(tr("Delete"), QKeySequence::Delete, this, [this] {
        const QWidget* at = QApplication::focusWidget(); // in a form or a list the key is for what is there, also where it is not used
        for (const QWidget* p : std::initializer_list<const QWidget*>{tool_.palette, process_.palette, setup_.palette, machineForm_.palette, data_, groups_, systems_, library_}) if (at && p->isAncestorOf(at)) return;
        deleteSelected();
    });
    edit->addAction(tr("Select all geometry in the workgroup"), QKeySequence::SelectAll, this, [this] { viewer_->setFocus(); selectGroup(doc_.state().activeGroup); }); // so that Delete is about the geometry
    edit->addAction(tr("Select nothing"), this, [this] { viewer_->clearSelection(); operations_->select({}); });
    edit->addAction(tr("Properties…"), QKeySequence("Alt+Return"), this, &MainWindow::properties);
    edit->addSeparator();
    edit->addAction(tr("Calculate the outdated operations"), QKeySequence("F5"), this, &MainWindow::calculateOutdated);
    edit->addAction(tr("Calculate all operations again"), this, &MainWindow::calculateAgain);

    auto* view = menuBar()->addMenu(tr("&View"));
    view->addAction(tr("Show everything"), QKeySequence("F"), viewer_, &Viewer::fitAll);
    view->addAction(tr("Zoom in"), QKeySequence("Ctrl++"), this, [this] { viewer_->zoom(1.25); });
    view->addAction(tr("Zoom out"), QKeySequence("Ctrl+-"), this, [this] { viewer_->zoom(0.8); });
    view->addAction(tr("Straight at the coordinate system"), QKeySequence("Ctrl+H"), this, [this] { viewer_->lookAt(doc_.state().plane()); });
    view->addAction(tr("Isometric"), QKeySequence("Ctrl+Shift+I"), this, [this] { lookFromCorner(); });
    view->addSeparator();
    const auto check = [&](const QString& t, bool on, auto f) { auto* a = view->addAction(t); a->setCheckable(true); a->setChecked(on); connect(a, &QAction::toggled, this, f); return a; };
    check(tr("Show models"), true, [this](bool on) { viewer_->setBodiesVisible(on); viewer_->show(doc_.state()); });
    paths_ = check(tr("Show toolpaths"), true, [this] { showResults(); });
    for (const auto& [name, id, b] : {std::tuple{tr("Only one spindle"), "oneSpindle", oneSpindle_}, {tr("Spindles close together"), "closeSpindles", close_}}) {
        auto* a = check(name, b->isChecked(), [b](bool on) { b->setChecked(on); });
        a->setWhatsThis(b->whatsThis());
        a->setObjectName(id);
        connect(b, &QToolButton::toggled, a, &QAction::setChecked);
    }
    check(tr("Large tiles"), true, [this](bool on) { for (TileList* l : {tools_, processes_, operations_}) l->setLarge(on); });

    check(tr("Names under the icons"), namesShown(), [](bool on) { showNames(on); })->setObjectName("names");
    view->addSeparator();
    auto* looks = view->addMenu(tr("Colours"));
    auto* one = new QActionGroup(looks);
    for (const auto& [name, id] : {std::pair{tr("Dark"), "dark"}, {tr("Light"), "light"}, {tr("Same as the desktop"), "system"}}) {
        auto* a = looks->addAction(name, this, [this, id, one] {
            if (themeChoice() == id) return;
            if (!closeEditors(this)) { for (QAction* o : one->actions()) o->setChecked(o->data() == themeChoice()); return; }
            QSettings().setValue("theme", id);
            commitForms();
            emit appearanceChanged();
        });
        a->setData(QString(id));
        a->setCheckable(true);
        a->setChecked(themeChoice() == id);
        one->addAction(a);
    }

    auto* modify = menuBar()->addMenu(tr("&Modify"));
    const auto group = [&](const QString& t, const char* c) { modify->addAction(t, this, [this, c] { groups_->run(c); }); };
    modify->addAction(tr("Reverse arc"), QKeySequence("Ctrl+T"), geometry_, &GeometryUi::reverseArcs);
    modify->addAction(tr("Move and turn the selection…"), QKeySequence("Ctrl+M"), this, [this] { solids_->press("move"); });
    modify->addSeparator();
    group(tr("Duplicate and move…"), "copies"); group(tr("Move…"), "translate"); group(tr("Turn…"), "rotate"); group(tr("Mirror…"), "mirror"); group(tr("Scale…"), "scale"); group(tr("Set the depth…"), "depth");
    group(tr("Curves to lines…"), "segment"); group(tr("Change CS, keep the place in space"), "cs_xyz"); group(tr("Change CS, keep the coordinates"), "cs_hvd");

    auto* cam = menuBar()->addMenu(tr("&Machining"));
    cam->addAction(uiIcon("part"), tr("Use as finished part"), this, &MainWindow::usePart);
    cam->addAction(uiIcon("stock"), tr("Use as stock"), this, &MainWindow::useStock);
    cam->addAction(tr("Use the cylinder in document control as stock"), this, [this] { doc_.edit(tr("Stock"), [](State& s) { s.stockFrom = Source::Cylinder; s.stock.clear(); }); });
    cam->addAction(tr("Machine definition (MDD)…"), this, &MainWindow::openMachine);
    cam->addSeparator();
    recipeAction_ = cam->addAction(processIcon(Process::Holes), tr("Hole recipe…"), this, [this] { commitForms(); recipe_->open(); });
    cam->addSeparator();
    cam->addAction(tr("Do It"), QKeySequence("Ctrl+D"), this, [this] { doIt(); });
    cam->addAction(tr("Redo the selected operations"), QKeySequence("Ctrl+R"), this, [this] { doIt(true); });
    cam->addAction(tr("Deactivate or activate the selected operations"), QKeySequence("Ctrl+Shift+D"), this, &MainWindow::activateSelected);
    cam->addAction(tr("Clear the process list"), this, &MainWindow::clearProcesses);
    cam->addAction(tr("Make a model of the simulated stock"), this, &MainWindow::stockToModel);

    auto* window = menuBar()->addMenu(tr("&Window"));
    for (Manager* m : {groupManager_, toolManager_, processManager_, operationManager_}) window->addAction(m->windowTitle(), m, &Palette::open);
    window->addSeparator();
    window->addAction(tr("Close all palettes"), this, [this] { for (Palette* p : findChildren<Palette*>()) if (p->isVisible()) p->close(); });
    window->addAction(tr("Put the palettes back"), this, &MainWindow::palettesBack)->setObjectName("putBack");

    auto* help = menuBar()->addMenu(tr("&Help"));
    help->addAction(balloon);
    help->addAction(tr("About"), this, [this] {
        QMessageBox::about(this, "NordCAM", "<b>NordCAM " + QCoreApplication::applicationVersion() + "</b><br>" + tr("CAM for turning on the Mazak Integrex i-450H S.") + "<br>"
            + tr("Always check a new program with a dry run on the machine.") + "<p>" + tr("Icons: Tabler Icons (MIT). Fonts: Inter and JetBrains Mono (SIL Open Font License).") + "<p>" + tr("Graphics card: %1").arg(viewer_->graphics().toHtmlEscaped()));
    });
    // What the balloons say about the menus. A test finds the ones that are missing.
    const std::vector<std::pair<QString, QString>> about{
        {tr("New…"), tr("Starts a new part with your default settings.")}, {tr("Open…"), tr("Opens a part, or imports a model.")}, {tr("Recent parts"), tr("The last ten parts that were opened or saved.")}, {tr("Earlier versions…"), tr("The part as it was before each time it was saved. Opens one of them.")}, {tr("Close"), tr("Closes the part and starts an empty one.")},
        {tr("Save"), tr("Saves the part in its file.")}, {tr("Save as…"), tr("Saves the part in another file, and goes on with that one.")}, {tr("Save copy"), tr("Saves a copy beside the file. You go on with the one you have.")},
        {tr("Save as the default for new parts"), tr("The machine, tools, stock and settings you have now are what new parts start with.")},
        {tr("Import model…"), tr("Brings a STEP, STL, IGES or BREP model into the part.")}, {tr("Export model…"), tr("Saves the selected model, or the only one that is seen, as STEP, STL or BREP.")},
        {tr("Print drawing…"), tr("Prints what is seen in the workspace, or saves it as a PDF.")}, {tr("Job report…"), tr("The job, the stock, the jaws, the tools and the operations on paper or as a PDF.")}, {tr("Preferences…"), tr("Language, level and how the program behaves.")}, {tr("Quit"), tr("Closes the program. It asks first when something is not saved.")},
        {tr("Undo"), tr("Takes back the last change.")}, {tr("Redo"), tr("Does again what was taken back.")}, {tr("Delete"), tr("Deletes what is selected in the workspace or in the lists.")},
        {tr("Select all geometry in the workgroup"), tr("Selects everything that is drawn in the current workgroup.")}, {tr("Select nothing"), tr("Lets go of everything that is selected.")},
        {tr("Properties…"), tr("Numbers and settings of the one thing that is selected: geometry, a model or an operation.")}, {tr("Calculate the outdated operations"), tr("Only the operation you work on is calculated when you change something. What comes after it, and was made from a workpiece that is another one now, is outdated. This calculates those again, and nothing else.")}, {tr("Calculate all operations again"), tr("Makes all the toolpaths again from the stock and the shapes as they are now.")},
        {tr("Show everything"), tr("Zooms so that everything is seen.")}, {tr("Zoom in"), tr("Closer. The wheel of the mouse does the same.")}, {tr("Zoom out"), tr("Farther away. The wheel of the mouse does the same.")},
        {tr("Straight at the coordinate system"), tr("Turns the view to the current coordinate system.")}, {tr("Isometric"), tr("Looks from a corner.")}, {tr("Show models"), tr("Shows or hides all models.")},
        {tr("Show toolpaths"), tr("Shows or hides the toolpaths of the operations.")}, {tr("Large tiles"), tr("Large tiles show the picture and the comment. Small ones give room for more of them.")},
        {tr("Names under the icons"), tr("Writes the name under every picture in the palettes. Without it the name comes when the mouse stays on the button.")}, {tr("Colours"), tr("Dark, light, or the same as the desktop.")},
        {tr("Reverse arc"), tr("The selected arc goes the other way round its circle.")}, {tr("Move and turn the selection…"), tr("Moves, turns or copies the selected models and geometry.")},
        {tr("Duplicate and move…"), tr("Copies of what is in the visible workgroups, each moved the same distance.")}, {tr("Move…"), tr("Moves what is in the visible workgroups.")}, {tr("Turn…"), tr("Turns what is in the visible workgroups.")},
        {tr("Mirror…"), tr("Mirrors what is in the visible workgroups.")}, {tr("Scale…"), tr("Makes what is in the visible workgroups larger or smaller.")}, {tr("Set the depth…"), tr("Sets where the geometry lies along the depth axis.")},
        {tr("Curves to lines…"), tr("Divides arcs and curves into short lines.")}, {tr("Change CS, keep the place in space"), tr("Moves the geometry to the current coordinate system. It stays where it is, and gets new numbers.")},
        {tr("Change CS, keep the coordinates"), tr("Moves the geometry to the current coordinate system. It keeps its numbers, and moves in space.")},
        {tr("Use as finished part"), tr("The selected model, or the current workgroup, becomes the finished part.")}, {tr("Use as stock"), tr("The selected model, or the current workgroup, becomes the stock.")},
        {tr("Use the cylinder in document control as stock"), tr("The stock is the diameter and length in the document again.")}, {tr("Hole recipe…"), tr("All the tools for the holes at once: centre drill, drill, chamfer, tap, reamer or mill, chosen from the holes and the tools you have.")}, {tr("Machine definition (MDD)…"), tr("Travel, speeds, coolants, codes and chucks of the machine.")},
        {tr("Do It"), tr("Makes operations from all processes, on the selected shape.")}, {tr("Redo the selected operations"), tr("Replaces the selected operations with new ones from the processes.")},
        {tr("Deactivate or activate the selected operations"), tr("A deactivated operation stays in the list, but it is not calculated, simulated or in the program.")},
        {tr("Clear the process list"), tr("Empties the process list. The operations stay.")}, {tr("Make a model of the simulated stock"), tr("Turns the simulated workpiece into a model, which can be stock for the next setup.")},
        {tr("Workgroup manager"), tr("A table of all workgroups.")}, {tr("Tool manager"), tr("A table of all tools, with the operations that use them.")}, {tr("Process manager"), tr("A table of all processes.")},
        {tr("Operation manager"), tr("A table of all operations with speed, feed and time.")}, {tr("Close all palettes"), tr("Leaves only the workspace and the lists.")}, {tr("Put the palettes back"), tr("Every palette gets its first place and size, and the lists at the sides their first width.")}, {tr("About"), tr("The version of the program.")}};
    for (QAction* top : menuBar()->actions()) for (QAction* a : top->menu()->actions()) if (a->whatsThis().isEmpty()) for (const auto& [name, text] : about) if (a->text() == name || (a == undo_ && name == tr("Undo")) || (a == redo_ && name == tr("Redo"))) a->setWhatsThis(text);
    for (QAction* a : bar_->actions()) if (!a->whatsThis().isEmpty() && !a->whatsThis().startsWith("<b>")) a->setToolTip(a->whatsThis());
}
// What the mouse does in the workspace now.
QString MainWindow::viewerHelp() const {
    QString t = "<b>" + tr("Workspace") + "</b><br>";
    if (!hint_->text().isEmpty()) t += hint_->text() + "<br><br>";
    if (shown_) t += tr("The blue line is what is cut. White is the start and black is the end. Drag the squares to other lines, and the circles to the exact points. The blue arrow shows the direction; click the other one to turn it. The large circles beside the line choose the side the tool runs on.") + "<br><br>";
    return t + tr("Click to select, and hold Ctrl to add to the selection. Double-click takes what belongs together, such as a pocket, an outline or all the holes that are alike, and a third click takes the whole model. Tab goes on to what is behind. Drag a box to the right to select what is inside it, or to the left to take what it touches too.") + "<br><br>" + tr("Drag with the wheel pressed to turn the view, and with the right button, or Ctrl and the left button, to move it. Turn the wheel to zoom. Right-click for more. Stand in a number field, hold Alt and click a point, an edge or a face to get the number from there.");
}
void MainWindow::setLevel(int level) {
    for (QAction* a : levelTwo_) { a->setVisible(level > 1); if (level < 2 && a->isChecked()) a->trigger(); }
    fitBar();
}
// In a narrow window the buttons stand closer together, so that the last ones do not hide behind an arrow.
void MainWindow::fitBar() {
    const bool tight = bar_->property("look").toString() == "tight";
    int less = 0; // 3 on each side of them, as in theme.qss
    for (const QAction* a : bar_->actions()) if (a->isVisible() && !a->isSeparator()) less += 6;
    const bool narrow = bar_->sizeHint().width() + (tight ? less : 0) > width();
    if (narrow == tight) return;
    setLook(bar_, narrow ? "tight" : "");
    for (auto* b : bar_->findChildren<QToolButton*>()) { b->style()->unpolish(b); b->style()->polish(b); b->updateGeometry(); }
}

// ---- Window events ----------------------------------------------------------
void MainWindow::showEvent(QShowEvent* e) {
    QMainWindow::showEvent(e);
    if (!e->spontaneous()) QTimer::singleShot(0, this, [this] { view_->open(); });
    fitBar();
}
void MainWindow::moveEvent(QMoveEvent* e) {
    QMainWindow::moveEvent(e);
    if (!isVisible()) return;
    for (Palette* p : findChildren<Palette*>()) p->follow();
    layout_.start();
}
void MainWindow::resizeEvent(QResizeEvent* e) { QMainWindow::resizeEvent(e); if (!isVisible()) return; fitBar(); layout_.start(); }
bool MainWindow::eventFilter(QObject* o, QEvent* e) {
    // The palettes are never the active window, and without this Qt gives their buttons no names.
    if (e->type() == QEvent::Show) if (auto* w = qobject_cast<QWidget*>(o); w && w->isWindow()) w->setAttribute(Qt::WA_AlwaysShowToolTips);
    if (e->type() == QEvent::ToolTip && !balloons_ && o == viewer_) if (const auto* h = static_cast<QHelpEvent*>(e); !viewer_->markerHint(h->pos()).isEmpty()) { QToolTip::showText(h->globalPos(), "<div style='width:260px'>" + viewer_->markerHint(h->pos()) + "</div>", viewer_); return true; }
    if (e->type() == QEvent::ToolTip && !balloons_) if (auto* b = qobject_cast<QToolButton*>(o); b && b->defaultAction()) { QToolTip::showText(static_cast<QHelpEvent*>(e)->globalPos(), helpFor(b, {}, false), b); return true; }
    if (e->type() == QEvent::ToolTip && balloons_) {
        if (auto* w = qobject_cast<QWidget*>(o)) {
            const auto* h = static_cast<QHelpEvent*>(e);
            const QString mark = w == viewer_ ? viewer_->markerHint(h->pos()) : QString(), t = !mark.isEmpty() ? mark : w == viewer_ ? viewerHelp() : helpFor(w, h->pos(), true);
            if (!t.isEmpty()) { QToolTip::showText(h->globalPos(), "<div style='width:280px'>" + t + "</div>", w, {}, 30000); return true; }
        }
    }
    // Only a click or a key puts the user in a field. Qt lets the wheel do it too, and then it would change the number on the way past.
    if (e->type() == QEvent::Polish) if (auto* f = qobject_cast<QWidget*>(o); f && f->focusPolicy() == Qt::WheelFocus && (qobject_cast<QAbstractSpinBox*>(f) || qobject_cast<QComboBox*>(f))) f->setFocusPolicy(Qt::StrongFocus);
    if (e->type() == QEvent::Wheel && scrollsInstead(o, e)) return true;
    // Some window managers keep Alt and a click for themselves, so the menu of a number field offers the same.
    if (e->type() == QEvent::ContextMenu) if (auto* line = qobject_cast<QLineEdit*>(o)) if (auto* b = qobject_cast<QDoubleSpinBox*>(line->parent()); b && b->isEnabled() && whatItTakes(b) != Takes::Nothing) {
        QMenu* m = line->createStandardContextMenu();
        m->setAttribute(Qt::WA_DeleteOnClose);
        QAction* first = m->actions().value(0);
        auto* take = new QAction(tr("Take from the model…"), m);
        connect(take, &QAction::triggered, this, [this, b = QPointer(b)] { if (!b) return; b->setFocus(); field_ = b; viewer_->takeOnce(); hint_->setText(tr("Click a point, an edge or a face. Esc or a right-click ends it.")); });
        m->insertAction(first, take);
        m->insertSeparator(first);
        m->popup(static_cast<QContextMenuEvent*>(e)->globalPos());
        return true;
    }
    // Esc ends what "Take from the model" began, and not the form that the field is in.
    if (e->type() == QEvent::KeyPress && o->isWidgetType() && static_cast<QKeyEvent*>(e)->key() == Qt::Key_Escape && viewer_->takingOnce()) { viewer_->endTaking(); hint_->clear(); return true; }
    if (e->type() == QEvent::KeyPress && o->isWidgetType() && simKey(static_cast<QWidget*>(o), static_cast<QKeyEvent*>(e))) return true;
    // Tab goes on to what is behind the thing under the mouse, wherever the focus is; not while something is being typed.
    if (e->type() == QEvent::KeyPress && o->isWidgetType() && viewer_->manyUnder() && static_cast<QWidget*>(o)->window() == this) if (const auto* k = static_cast<QKeyEvent*>(e); (k->key() == Qt::Key_Tab || k->key() == Qt::Key_Backtab) && !(k->modifiers() & (Qt::ControlModifier | Qt::AltModifier))) {
        const QWidget* f = QApplication::focusWidget();
        if (!(f && f->testAttribute(Qt::WA_InputMethodEnabled)) && !qobject_cast<const QComboBox*>(f)) { viewer_->nextUnder(k->key() == Qt::Key_Backtab); return true; }
    }
    // The comma of a Norwegian keyboard, and of its number pad, is the decimal point in a number field.
    if (e->type() == QEvent::KeyPress) if (auto* k = static_cast<QKeyEvent*>(e); k->text() == "," && !(k->modifiers() & (Qt::ControlModifier | Qt::AltModifier)) && (qobject_cast<QDoubleSpinBox*>(o) || (o->parent() && qobject_cast<QDoubleSpinBox*>(o->parent())))) {
        QKeyEvent point(QEvent::KeyPress, Qt::Key_Period, k->modifiers(), ".", k->isAutoRepeat());
        QApplication::sendEvent(o, &point);
        return true;
    }
    // A form is saved when the user goes on to something else.
    if (e->type() == QEvent::WindowDeactivate && (o == tool_.palette || o == process_.palette || o == setup_.palette || o == machineForm_.palette || o == data_)) QMetaObject::invokeMethod(this, [this] { commitForms(); }, Qt::QueuedConnection);
    return QMainWindow::eventFilter(o, e);
}
bool MainWindow::confirmDiscard() {
    commitForms();
    if (!doc_.modified()) return true;
    const auto a = QMessageBox::question(this, "NordCAM", tr("Save the changes?"), QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    return a == QMessageBox::Discard || (a == QMessageBox::Save && save(false));
}
void MainWindow::changeEvent(QEvent* e) {
    QMainWindow::changeEvent(e);
    if (e->type() == QEvent::WindowStateChange && !isMinimized()) viewer_->update(); // nothing was drawn while it was minimized
}
void MainWindow::closeEvent(QCloseEvent* e) { keepLayout(); if (!closeEditors(this) || !confirmDiscard()) e->ignore(); }
void MainWindow::keepLayout() const {
    QSettings set;
    set.setValue("window/place", saveGeometry());
    for (const QSplitter* p : {columns_, left_}) set.setValue("window/" + p->objectName(), p->saveState());
    for (Palette* p : findChildren<Palette*>()) p->keep();
}
void MainWindow::palettesBack() {
    layout_.stop();
    QSettings().remove("window");
    columns_->setSizes({172, std::max(200, columns_->width() - 344), 172});
    left_->setSizes({450, 350});
    for (Palette* p : findChildren<Palette*>()) p->putBack();
}

// ---- Files --------------------------------------------------------------------
void MainWindow::newPart() {
    if (!confirmDiscard()) return;
    const QString f = askFile(true, tr("Name and place of the new part"), partFilter(), tr("New part") + ".ncam");
    if (f.isEmpty()) return;
    doc_.begin(defaultsFile());
    doc_.edit(tr("New part"), [&](State& s) { s.setup.name = QFileInfo(f).completeBaseName(); });
    if (write(f)) openSetup();
}
void MainWindow::openFile() {
    if (!confirmDiscard()) return;
    QSettings set;
    QFileDialog d(this, tr("Open"), set.value("folder", QDir::homePath()).toString(), partFilter() + ";;" + modelFilter());
    d.setOption(QFileDialog::DontUseNativeDialog); // room for the comment beside the list
    d.setFileMode(QFileDialog::ExistingFile);
    auto* text = new QLabel(tr("Select a part to see its comment."));
    text->setWordWrap(true);
    text->setAlignment(Qt::AlignTop);
    text->setFixedWidth(230);
    setLook(text, "note");
    if (auto* g = qobject_cast<QGridLayout*>(d.layout())) g->addWidget(text, 0, g->columnCount(), g->rowCount(), 1);
    connect(&d, &QFileDialog::currentChanged, text, [text](const QString& f) { text->setText(f.endsWith(".ncam", Qt::CaseInsensitive) ? shortText(f) : QFileInfo(f).fileName()); });
    if (d.exec() != QDialog::Accepted) return;
    set.setValue("folder", d.directory().path());
    openPath(d.selectedFiles().value(0));
}
bool MainWindow::save(bool as) {
    commitForms();
    QString f = doc_.path;
    if (as || f.isEmpty()) f = askFile(true, tr("Save"), partFilter(), doc_.state().setup.name + ".ncam");
    if (f.isEmpty()) return false;
    return write(f);
}
// What is already in the file is kept among the earlier versions.
bool MainWindow::write(const QString& f) {
    const bool asked = QFileInfo(f) == QFileInfo(doc_.path) && doc_.changedOnDisk();
    if (asked && QMessageBox::question(this, "NordCAM", tr("%1 has been changed by another program or another window since it was opened here. Save over it? What is there now is kept in File, Earlier versions.").arg(QFileInfo(f).fileName()), QMessageBox::Save | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Save) return false;
    const bool again = !asked && !doc_.modified() && QFileInfo(f) == QFileInfo(doc_.path) && doc_.savedWith == QCoreApplication::applicationVersion(); // the same is written once more
    const bool kept = again || keepVersion(f);
    if (!kept && asked && QMessageBox::warning(this, "NordCAM", tr("What is there now could not be kept among the earlier versions. Save over it anyway?"), QMessageBox::Save | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Save) return false;
    saveAgain_ = waiting_;
    if (const QString e = doc_.save(f); !e.isEmpty()) { error(e); return false; }
    rememberPart(f);
    if (!kept) statusBar()->showMessage(tr("The part is saved, but the one from before could not be kept among the earlier versions."), 10000);
    return true;
}
void MainWindow::fillRecent(QMenu* menu) {
    menu->clear();
    for (int n = 1; const QString& f : recentParts()) {
        const QFileInfo i(f);
        QString text = i.completeBaseName() + "  –  " + QDir::toNativeSeparators(i.path());
        // Whether it is still there is not asked before it is chosen: a network disk that is away can take a long time to answer.
        menu->addAction((n < 10 ? "&" + QString::number(n) + "  " : QString()) + text.replace('&', "&&"), this, [this, f] {
            if (const QFileInfo now(f); !now.exists()) {
                if (now.dir().exists()) { forgetPart(f); return error(tr("%1 is not there any more.").arg(QDir::toNativeSeparators(f))); }
                return error(tr("The folder %1 is not there now.").arg(QDir::toNativeSeparators(now.path())));
            }
            if (confirmDiscard()) openPath(f);
        });
        ++n;
    }
    if (menu->isEmpty()) menu->addAction(tr("No parts yet"))->setEnabled(false);
}
void MainWindow::earlierVersions() {
    auto* text = new QLabel;
    text->setWordWrap(true);
    text->setAlignment(Qt::AlignTop);
    text->setFixedWidth(230);
    setLook(text, "note");
    const auto chosen = chooseVersion(this, tr("Earlier versions of %1").arg(QFileInfo(doc_.path).completeBaseName()),
        tr("The part as it was before each time it was saved. The one you open becomes the part when you save, and the one you have now is then kept here. Until then the file of the part is not changed."),
        versionsOf(doc_.path), text, [text](const QString& f) { text->setText(shortText(f)); }, tr("Open"));
    if (chosen) openVersion(chosen->file);
}
void MainWindow::openVersion(const QString& version) {
    // The part may be saved first, and the oldest version goes when there is a new one.
    const QTemporaryDir aside;
    const QString file = aside.filePath("version.ncam");
    if (!QFile::copy(version, file)) return error(tr("Could not read %1").arg(QDir::toNativeSeparators(version)));
    if (!confirmDiscard()) return;
    if (const QString e = doc_.restore(file, doc_.path); !e.isEmpty()) return error(e);
    viewer_->fitAll();
}
void MainWindow::saveCopy() {
    if (doc_.path.isEmpty()) { save(true); return; }
    commitForms();
    const QFileInfo i(doc_.path);
    QString f;
    for (int n = 1; f.isEmpty() || QFile::exists(f); ++n) f = i.path() + "/" + i.completeBaseName() + " " + tr("copy") + (n > 1 ? " " + QString::number(n) : QString()) + ".ncam";
    QSaveFile copy(f); // just what Save would have written
    if (!copy.open(QIODevice::WriteOnly) || copy.write(doc_.file()) < 0 || !copy.commit()) return error(copy.errorString());
    statusBar()->showMessage(tr("Saved %1").arg(f), 5000);
}
void MainWindow::openPath(const QString& f) {
    if (!f.endsWith(".ncam", Qt::CaseInsensitive)) { importModel(f); return; }
    if (const QString e = doc_.load(f); !e.isEmpty()) return error(e);
    rememberPart(f);
    viewer_->fitAll();
    if (const QString now = QCoreApplication::applicationVersion(); QVersionNumber::fromString(doc_.savedWith) > QVersionNumber::fromString(now) && !now.isEmpty())
        error(tr("The part was last saved with NordCAM %1, and this is %2. What is new in it is lost if you save the part here.").arg(doc_.savedWith, now));
}
bool MainWindow::importModel(const QString& f) {
    const Wait wait;
    auto s = cad::importFile(std::filesystem::path(f.toStdU16String()));
    if (!s) { error(s.error()); return false; }
    if (const State& n = doc_.state(); n.plane().second) s = cad::transform(*s, n.spindleFrame(true)); // seen from the spindle that is worked on
    if (!s) { error(coreText(s.error())); return false; }
    doc_.edit(tr("Import model"), [&](State& n) { n.addBody(QFileInfo(f).completeBaseName(), *s); });
    viewer_->fitAll();
    return true;
}
bool MainWindow::exportModel(const QString& f) {
    const auto ids = solids_->selectedBodies();
    if (ids.size() != 1) { error(tr("Select one model first.")); return false; }
    const State& s = doc_.state();
    const Body& b = *s.body(ids[0]);
    const auto out = b.second ? cad::transform(b.shape, s.spindleFrame(true).Inverted()) : cad::Result<TopoDS_Shape>(b.shape);
    if (!out) { error(coreText(out.error())); return false; }
    if (const auto r = cad::exportFile(*out, std::filesystem::path(f.toStdU16String())); !r) { error(r.error()); return false; }
    statusBar()->showMessage(tr("Saved %1").arg(f), 5000);
    return true;
}
void MainWindow::print() {
    QPrinter p(QPrinter::HighResolution);
    p.setPageOrientation(QPageLayout::Landscape);
    QPrintDialog d(&p, this);
    if (d.exec() != QDialog::Accepted) return;
    const QString file = QDir::tempPath() + QStringLiteral("/nordcam-print-%1.png").arg(QCoreApplication::applicationPid());
    if (!viewer_->saveImage(file, true)) return error(tr("The drawing could not be made."));
    const QImage image(file);
    QFile::remove(file);
    QPainter paint(&p);
    const QRect page = paint.viewport();
    const int line = paint.fontMetrics().height();
    const Setup& s = doc_.state().setup;
    paint.drawText(0, line, s.name + "   " + s.size() + "   " + s.comment.section('\n', 0, 0));
    const QSize size = image.size().scaled(page.width(), page.height() - 2 * line, Qt::KeepAspectRatio);
    paint.drawImage(QRect(QPoint((page.width() - size.width()) / 2, 2 * line), size), image);
}

namespace {
template <class T> void fill(Open<T>& o, Sheet<T> sheet, const T& value, int tile) {
    if (tile != o.tile || !o.palette->isVisible()) o.palette->toTop();
    if (o.sheet.widget) { o.palette->body()->removeWidget(o.sheet.widget); o.sheet.widget->hide(); o.sheet.widget->setParent(nullptr); o.sheet.widget->deleteLater(); }
    o.sheet = std::move(sheet);
    o.shown = value;
    o.tile = tile;
    o.palette->body()->addWidget(o.sheet.widget);
    o.sheet.widget->show(); // now and not later, so that the palette gets its height at once
}
} // namespace

namespace {
// A number counts as soon as it is typed, also when the cursor is still in the field.
void settle(const QWidget* form) {
    QWidget* now = form->window()->focusWidget();
    if (!now || !form->isAncestorOf(now)) return;
    if (auto* b = dynamic_cast<SumBox*>(now)) { if (b->text() != b->prefix() + b->textFromValue(b->value()) + b->suffix()) b->interpretText(); b->finished(); }
    if (auto* b = dynamic_cast<WholeBox*>(now)) { b->interpretText(); b->finished(); }
}
// Speed and feed that nobody has changed follow the tool when it is changed.
void followTool(State& s, int tool, Tool before, const Machine& machine) {
    const Tool& now = s.tools[static_cast<std::size_t>(tool)];
    before.data = now.data; // numbers that are kept for a material change nothing that is made already
    const auto data = [](const Operation& o) { return std::tuple(o.rpm, o.mill.feed, o.mill.plungeFeed); };
    const auto suggested = [&](Operation o, const Tool& t) { suggestMillOperation(o, t, machine, s.setup.material); return o; };
    const auto estimate = [](Tool t) { t.data.clear(); return t; }; // what was made before the tool had any numbers of its own
    const std::array then{before, estimate(before)}, after{now, estimate(now)};
    for (ProcessTile& p : s.processes) if (p.hasTool && p.op.toolId == tool && mills(p.op.process)) for (std::size_t k = 0; k < then.size(); ++k) {
        Operation fitted = p.op;
        fitMillTool(fitted, then[k], machine, s.setup.material);
        if (fitted == p.op) { fitMillTool(p.op, after[k], machine, s.setup.material); break; } // nothing in it was changed
        if (data(suggested(p.op, then[k])) == data(p.op)) { p.op = suggested(p.op, after[k]); break; }
    }
    for (Operation& o : s.operations) if (o.toolId == tool && mills(o.process) && !o.lockData) for (std::size_t k = 0; k < then.size(); ++k)
        if (data(suggested(o, then[k])) == data(o)) { o = suggested(o, after[k]); break; }
}
} // namespace

// ---- Keeping everything up to date ----------------------------------------------
void MainWindow::refresh() {
    const bool another = opened_ != doc_.opened;
    if (another) { // nothing of the part that was here before stays behind
        opened_ = doc_.opened;
        renumbered_.clear();
        disconnect(afterTool_);
        playButton_->setChecked(false);
        settlePlayback();
        results_.clear();
        took_.clear();
        playback_.forget();
        timesOf_ = -1;
        calculated_ = false;
        asked_ = Calculate::Changed;
        saveAgain_ = false;
        showRange();
        for (auto& m : marked_) m.reset();
        madeFrom_.reset();
        reopened_.clear();
        reopenedSurface_.reset();
        geometry_->closeAll();
        committing_ = true; // what is in them is not for this part
        new_->close();
        committing_ = false;
        for (TileList* l : {tools_, processes_, operations_}) { const QSignalBlocker quiet(l); l->select({}); }
        postWhich_->setCurrentIndex(0);
        report_->partChanged();
        operations_->setInsertAt(0);
        onlyTile_ = 0;
        for (auto* f : {&postAll_, &postSome_}) f->reset();
        postFile_->clear();
        postText_->clear();
        textOf_ = {};
        checked_.reset();
        viewer_->clearSelection();
        recipe_->forget();
    } else if (doc_.path != partPath_ && partPath_.isEmpty()) { // saved for the first time, so now the programs have a part
        for (Posted& p : std::exchange(doc_.posted, {})) if (postedTo(p.file) == p) { p.part = doc_.path; rememberPosted(p); }
    } else if (doc_.path != partPath_) { // saved as another part, with programs of its own
        for (auto* f : {&postAll_, &postSome_}) f->reset();
        checked_.reset();
    }
    partPath_ = doc_.path;
    checkAgain();
    undo_->setEnabled(doc_.canUndo());
    redo_->setEnabled(doc_.canRedo());
    undo_->setText(tr("Undo") + (doc_.canUndo() ? ": " + doc_.undoText() : QString()));
    redo_->setText(tr("Redo") + (doc_.canRedo() ? ": " + doc_.redoText() : QString()));
    setWindowModified(doc_.modified());
    setWindowTitle((doc_.path.isEmpty() ? tr("New part") : QFileInfo(doc_.path).fileName()) + "[*] – NordCAM");
    if (const QString& name = doc_.state().setup.machine; machineName_ != name) {
        machineName_ = name;
        const auto m = loadMachine(name);
        machine_ = m.value_or(integrexMachine());
        if (!m) QMetaObject::invokeMethod(this, [this, name] { error(tr("Could not read the machine definition %1. The standard Integrex i-450H S is used instead. Copy the file to this folder, or choose another in the document:\n%2").arg(name, QDir::toNativeSeparators(machineDir()))); }, Qt::QueuedConnection);
        if (machineForm_.palette->isVisible()) fill(machineForm_, machineEditor(machine_), machine_, 0);
    }
    doc_.setMachine(machine_);
    if (seenTurning_ != machine_.turns()) { seenTurning_ = machine_.turns(); lookFromCorner(); } // Z is up on a milling machine
    if (auto* end = view_->findChild<QToolButton*>("viewEnd")) end->setVisible(machine_.turns());
    if (auto* front = view_->findChild<QToolButton*>("viewFront")) front->setVisible(!machine_.turns());
    recipeAction_->setEnabled(canRun(machine_, Process::Holes));
    for (int i = 0; auto* b = cam_->findChild<DragButton*>(QStringLiteral("function%1").arg(i)); ++i) b->setEnabled(canRun(machine_, static_cast<Process>(i)));
    if (doc_.state().setup.inch != inches()) {
        setInches(doc_.state().setup.inch);
        for (Palette* p : findChildren<Palette*>()) if (p != tool_.palette) showUnits(p, inches());
    }
    refreshTiles();
    refreshForms();
    groups_->refresh();
    systems_->refresh();
    bag_->refresh();
    model_->refresh();
    report_->refresh();
    recipe_->refresh();
    for (Manager* m : {groupManager_, toolManager_, processManager_, operationManager_}) m->refresh();
    viewer_->show(doc_.state());
    if (partList_->isVisible()) partList_->refresh(); // it reads the models from the workspace
    if (another) {
        viewer_->showPaths({}, doc_.state(), {});
        job_ = doc_.state().job(); // for the picture of the stock; the paths are worked out below
        job_.machine = machine_;
        if (sim_->isVisible()) showPicture(0, 0, {});
        resultsOf_ = job_;
        for (Operation& o : resultsOf_.operations) o.simulationStop = false;
        // The paths that were saved with the part are as good as new, when this is the same program and the same machine.
        if (!doc_.paths.data.isEmpty() && doc_.paths.madeBy == madeBy()) {
            const QByteArray bytes = qUncompress(doc_.paths.data);
            if (auto r = unpackResults(resultsOf_, {bytes.constData(), static_cast<std::size_t>(bytes.size())})) results_ = std::move(*r);
        }
        doc_.paths = {};
    }
    if (post_->isVisible()) fillPost(); else if (another) showProgram();
    showSetting();
    updateMarkers();
    recalculate();
}
void MainWindow::lookFromCorner() {
    if (machine_.turns()) viewer_->setView(gp_Dir(0.45, 1, 0.55), gp_Dir(1, 0, 0));
    else viewer_->setView(gp_Dir(0.5, -1, 0.7), gp_Dir(0, 0, 1));
}
// What to look at before the program is used: red and yellow operations, and what nobody has checked.
void MainWindow::refreshTiles() {
    const State& s = doc_.state();
    changed_ = changedSince();
    std::vector<Tile> t;
    for (const Tool& o : s.tools) {
        QStringList tips{toolAbout(o, machine_.turns())};
        if (const auto n = renumbered_.find({o.number, o.suffix}); n != renumbered_.end() && n->second.name == QString::fromStdString(o.name)) tips.prepend(numbersText({n->second}));
        if (!o.problem().empty()) tips.prepend(coreText(o.problem()));
        t.push_back({o.tile, toolIcon(o), toolId(o), QString::fromStdString(o.name), tips.join("\n"), !o.problem().empty()});
    }
    tools_->setTiles(std::move(t));
    const auto toolName = [&](const Operation& o) { return o.toolId >= 0 && o.toolId < static_cast<int>(s.tools.size()) ? toolId(s.tools[static_cast<std::size_t>(o.toolId)], s.tools) : QString(); };
    t.clear();
    for (const ProcessTile& p : s.processes) {
        Tile i{p.tile, p.hasProcess ? processIcon(p.op.process) : p.hasTool ? toolIcon(s.tools[static_cast<std::size_t>(p.op.toolId)]) : QIcon(), p.hasProcess ? processName(p.op.process) : tr("Function?"), {}, {}};
        i.detail = !usesTool(p.op.process) && p.hasProcess ? QString::fromStdString(p.op.comment) : p.hasTool ? toolName(p.op) + "  " + QString::fromStdString(p.op.comment) : tr("Tool?");
        t.push_back(std::move(i));
    }
    processes_->setTiles(std::move(t));
    t.clear();
    QStringList off;
    for (const Operation& o : s.operations) {
        Tile i{o.tile, processIcon(o.process), operationName(o), (!usesTool(o.process) ? QString() : toolName(o) + "  ") + QString::fromStdString(o.comment), {}};
        if (o.side == Side::Sub) i.mark = tr("Second spindle");
        i.locked = o.lockData;
        i.extra = !o.textBefore.empty() || !o.textAfter.empty() || o.stop > 0;
        i.markers = !o.features.empty() || o.model;
        i.off = o.off;
        const Tool* with = usesTool(o.process) && o.toolId >= 0 && o.toolId < static_cast<int>(s.tools.size()) ? &s.tools[static_cast<std::size_t>(o.toolId)] : nullptr;
        if (o.comment.empty() && with) i.detail += QString::fromStdString(with->name); // else many of them look the same
        i.tip = operationAbout(o, with);
        const std::size_t k = t.size();
        if (o.off) {
            i.tip.prepend(tr("Deactivated: it is not calculated, simulated or in the program.") + "\n");
            off << QString::number(o.tile);
        } else if (k < results_.size() && !waiting_) {
            const auto& r = results_[k];
            QStringList tips;
            if (!r.error.empty()) tips << coreText(r.error);
            for (const auto& p : r.problems) tips << coreText(p);
            for (const auto& w : r.path.notes) tips << coreText(w);
            const bool good = tips.isEmpty();
            if (!i.tip.isEmpty()) tips << i.tip;
            if (good) {
                if (r.cuttingTime > 0) tips << clockText(r.cuttingTime);
                const Tool* tool = usesTool(o.process) ? findTool(job_, job_.operations[k]) : nullptr;
                if (const QString reach = tool ? reachText(*tool, r.stickOut) : QString(); !reach.isEmpty()) tips << reach;
            }
            if (const QString sizes = measuredText(r.path); !sizes.isEmpty()) tips << sizes;
            i.tip = tips.join("\n");
            i.error = !r.error.empty() || !r.problems.empty();
            i.note = !i.error && !r.path.notes.empty();
            if (r.outdated) {
                i.mark += (i.mark.isEmpty() ? QString() : QStringLiteral(" · ")) + tr("Outdated");
                i.tip.prepend(outdatedText() + "\n");
                i.note = !i.error;
            }
        }
        if (changed_.contains(o.tile)) {
            i.detail = tr("Changed, press Redo");
            i.tip = tr("The process has been changed since this operation was made. Redo makes the operation again with the change.") + "\n" + i.tip;
            i.note = !i.error;
        }
        t.push_back(std::move(i));
    }
    operations_->setTiles(std::move(t));
    postOff_->setText(tr("Deactivated, and not in the program: %1").arg(off.join(", ")));
    postOff_->setVisible(!off.isEmpty());
    showPostNotes();
    if (const auto sum = times()) {
        total_->setText(tr("Total time") + " <b>" + clockText(sum->all()) + "</b>");
        total_->setToolTip(tr("Cutting %1, rapid moves %2, %3 tool changes %4").arg(clockText(sum->cutting), clockText(sum->rapid)).arg(sum->changes).arg(clockText(sum->changing)));
        if (const auto old = outdated(); !old.empty())
            total_->setText(total_->text() + QStringLiteral("<br><span style='color:%1'>▲</span> ").arg(theme().warn.name()) + tr("%n outdated", nullptr, static_cast<int>(old.size()))
                + QStringLiteral("&nbsp; <a href='calculate' style='color:%1'>%2</a>").arg(theme().accent.name(), tr("Calculate")));
    } else { total_->setText(tr("Total time") + (s.operations.empty() ? " –" : " …")); total_->setToolTip({}); }
    updateButtons();
}
std::optional<MainWindow::Times> MainWindow::times(std::optional<std::size_t> until) const {
    const State& s = doc_.state();
    if (s.operations.empty() || results_.size() != s.operations.size() || job_.operations.size() != results_.size() || waiting_) return {};
    Times t;
    const Tool* last = nullptr;
    for (std::size_t i = 0; i < results_.size(); ++i) {
        const Operation& o = job_.operations[i];
        if (until && i > *until) break;
        if (o.off || (!results_[i].error.empty() && results_[i].path.empty())) continue; // nothing is run there
        if (const Tool* tool = usesTool(o.process) ? findTool(job_, o) : nullptr) {
            if (!last || last->number != tool->number || last->suffix != tool->suffix) ++t.changes;
            last = tool;
        }
        if (until && i == *until) break;
        t.cutting += results_[i].cuttingTime - results_[i].rapidTime;
        t.rapid += results_[i].rapidTime;
    }
    t.changing = t.changes * machine_.toolChange / 60;
    return t;
}
void MainWindow::updateButtons() {
    const bool ready = std::ranges::any_of(doc_.state().processes, [](const ProcessTile& p) { return p.hasProcess && (p.hasTool || !usesTool(p.op.process)); });
    const bool redo = ready && !operations_->selection().empty();
    for (auto* b : {doIt_, boxDoIt_}) b->setEnabled(ready);
    for (auto* b : {redoIt_, boxRedo_}) b->setEnabled(redo);
    clear_->setEnabled(!doc_.state().processes.empty());
    // The button in the form replaces the selected operations when there are some, and says so.
    const auto& chosen = operations_->selection();
    QStringList tiles;
    for (const int n : chosen) tiles << QString::number(n);
    const QString which = chosen.empty() ? tr("Redo", "operations") : chosen.size() > 3 ? tr("Redo %n operation(s)", nullptr, static_cast<int>(chosen.size())) : tr("Redo %1", "operations").arg(tiles.join(", "));
    boxRedo_->setText(which);
    if (const QString now = chosen.empty() ? tr("Do It") : which; formDoIt_->text() != now) {
        formDoIt_->setText(now);
        setLook(formDoIt_, chosen.empty() ? "go" : "again");
        setBalloon(formDoIt_, "<b>" + now + "</b><br>" + (chosen.empty() ? tr("Makes operations from all processes, on the selected shape.") : tr("Replaces the selected operations with new ones from the processes.") + " " + tr("Select none of the operations to make new ones instead.")));
    }
    if (ready && cam_->isVisible()) { if (!doItBox_->isVisible()) doItBox_->open(); } else doItBox_->hide();
}
void MainWindow::remember(int link, int tile, std::vector<ProcessTile> before) {
    const State& s = doc_.state();
    const auto sel = viewer_->selection();
    madeFrom_ = MadeFrom{link, tile, s.processes, std::move(before), s.tools, marked_, sel.geometry, sel.bodies, sel.shapes};
    markersMoved_ = false;
    showChanged();
}
namespace {
// What Redo keeps in an operation with locked data.
// Apart from its name and its place in the list.
bool cutsAlike(Tool a, const Tool& b) {
    a.tile = b.tile; a.name = b.name; a.comment = b.comment; a.holder = b.holder; a.life = b.life; a.data = b.data;
    return a == b;
}
} // namespace
bool MainWindow::differs(bool locked) const {
    const State& s = doc_.state();
    const MadeFrom& was = *madeFrom_;
    if (s.processes == was.before && !(was.before == was.processes)) return false; // it was taken back
    const auto sel = viewer_->selection();
    const bool none = sel.geometry.empty() && sel.bodies.empty() && sel.shapes.empty();
    const bool same = std::ranges::is_permutation(sel.geometry, was.geometry) && std::ranges::is_permutation(sel.bodies, was.bodies) && std::ranges::is_permutation(sel.shapes, was.faces, [](const TopoDS_Shape& a, const TopoDS_Shape& b) { return a.IsSame(b); });
    const auto toolOf = [](const std::vector<Tool>& tools, const ProcessTile& p) { return p.hasTool && usesTool(p.op.process) && p.op.toolId >= 0 && p.op.toolId < static_cast<int>(tools.size()) ? &tools[static_cast<std::size_t>(p.op.toolId)] : nullptr; };
    for (const ProcessTile& p : was.processes) {
        const auto now = std::ranges::find(s.processes, p.tile, &ProcessTile::tile);
        if (now == s.processes.end() || !now->hasProcess || now->op.process != p.op.process) continue;
        // With another shape the next operation is under way; a process that has its places itself does not ask what is selected.
        if (!none && !same && !(atPlaces(p.op.process) && !p.op.mill.holes.empty())) continue;
        // With another tool, or one with other numbers, it is on its way to be something else.
        const Tool *a = toolOf(was.tools, p), *b = toolOf(s.tools, *now);
        if ((a == nullptr) != (b == nullptr) || (a && !cutsAlike(*a, *b))) continue;
        Operation o = now->op;
        o.toolId = p.op.toolId;
        o.step = p.op.step;
        o.mill.from = p.op.mill.from; o.mill.modelChanged = p.op.mill.modelChanged; o.mill.faces = p.op.mill.faces; o.mill.faceCount = p.op.mill.faceCount; // these follow the model
        if (locked) keepData(o, p.op);
        if (!(o == p.op)) return true;
    }
    // The markers that are shown follow the shape when it is changed, and so does the operation.
    if (markersMoved_ && (none || same)) for (std::size_t i = 0; i < marked_.size(); ++i) {
        const auto &a = was.marked[i], &b = marked_[i];
        if (!b || !(i == 4 || b->own || (a && a->own))) continue;
        if (!a || !a->cut.same(b->cut)) { if (same) return true; continue; }
        const bool round = wholeWay(a->line, a->at);
        const Markers to = i == 4 ? a->at : markersOn(b->line, a->at);
        const Point start = nearest(b->line, to.a).p, end = round ? start : nearest(b->line, to.b).p;
        if (distance(start, b->at.a) > 1e-6 || distance(end, b->at.b) > 1e-6 || std::abs(to.beyondA - b->at.beyondA) > 1e-6 || std::abs(to.beyondB - b->at.beyondB) > 1e-6) return true;
    }
    return false;
}
std::set<int> MainWindow::changedSince() const {
    std::set<int> made;
    bool locked = true;
    for (const Operation& o : doc_.state().operations) if (madeThese(o)) { made.insert(o.tile); locked = locked && o.lockData; }
    // Redo makes all of them, so it must also replace all of them.
    return !made.empty() && std::ranges::includes(operations_->selection(), made) && differs(locked) ? made : std::set<int>{};
}
void MainWindow::showChanged() { if (changedSince() != changed_) refreshTiles(); }
int MainWindow::toolAt(int tile) const { const auto& t = doc_.state().tools; const auto i = std::ranges::find(t, tile, &Tool::tile); return i == t.end() ? -1 : static_cast<int>(i - t.begin()); }
int MainWindow::processAt(int tile) const { const auto& t = doc_.state().processes; const auto i = std::ranges::find(t, tile, &ProcessTile::tile); return i == t.end() ? -1 : static_cast<int>(i - t.begin()); }
int MainWindow::operationAt(int tile) const { const auto& t = doc_.state().operations; const auto i = std::ranges::find(t, tile, &Operation::tile); return i == t.end() ? -1 : static_cast<int>(i - t.begin()); }

// ---- Forms: document control, tool, process, operation data -------------------------
void MainWindow::openSetup() {
    commitForms();
    const auto later = [this](auto f) { return [this, f] { QMetaObject::invokeMethod(this, f, Qt::QueuedConnection); }; };
    const FileButtons files{later([this] { newPart(); }), later([this] { openFile(); }), later([this] { if (confirmDiscard()) doc_.begin(defaultsFile()); }),
                            later([this] { save(false); }), later([this] { save(true); }), later([this] { saveCopy(); }), later([this] { openMachine(); }), later([this] { newMachine(); })};
    const Setup& s = doc_.state().setup;
    std::array<StockInfo, 2> info;
    for (const bool k : {false, true}) {
        const State& now = doc_.state();
        const Work& work = now.work(k);
        StockInfo& i = info[k ? 1 : 0];
        if (work.stockFrom == Source::Model) { if (const Body* b = now.body(work.stockId)) i.stock = tr("the model \"%1\"").arg(b->name); }
        else if (work.stockFrom == Source::Workgroup) i.stock = tr("workgroup %1").arg(work.stockId);
        const auto box = bounds(work.part);
        i.part = box.has_value();
        if (box) i.partLength = box->zMax - box->zMin;
        if (const Body* b = work.partFrom == Source::Model ? now.body(work.partId) : nullptr) i.size = boxOf(b->shape);
        i.useNumbers = later([this, k] {
            commitForms();
            doc_.edit(tr("Stock"), [k](State& n) { n.work(k).stockFrom = Source::Cylinder; n.work(k).stock.clear(); });
            openSetup();
        });
    }
    // Opened again, it shows the same page.
    std::vector<int> pages;
    bool second = doc_.state().plane().second;
    if (setup_.sheet.widget) {
        for (const auto* t : setup_.sheet.widget->findChildren<QTabWidget*>()) pages.push_back(t->currentIndex());
        if (const auto* b = setup_.sheet.widget->findChild<QRadioButton*>("stockSpindle1")) second = b->isChecked();
    }
    fill(setup_, setupEditor(s, QDir(postDir()).entryList({"*.lua"}, QDir::Files), files, machine_, [this](int spindle) { return stockFor(spindle); }, info), s, 0);
    if (const auto t = setup_.sheet.widget->findChildren<QTabWidget*>(); t.size() == static_cast<qsizetype>(pages.size())) for (std::size_t i = 0; i < pages.size(); ++i) t[static_cast<qsizetype>(i)]->setCurrentIndex(pages[i]);
    if (auto* b = setup_.sheet.widget->findChild<QRadioButton*>("stockSpindle1"); b && second) b->setChecked(true);
    // What the form gives back untouched is what later changes are compared with.
    setup_.shown = setup_.sheet.read();
    setup_.palette->open();
    setup_.palette->activateWindow();
}
Region MainWindow::stockFor(int spindle) const {
    // What the first operation on the second spindle gets, when it is known.
    const Job job = doc_.state().job();
    if (spindle == 0) return job.work.stock;
    if (!job.second.stock.empty()) return job.second.stock;
    if (const Region r = arrived(); !r.empty()) return r;
    return !results_.empty() && !results_.back().stocks[0].empty() && job_.partLength == job.partLength ? seenFromOther(results_.back().stocks[0], job.partLength) : secondStock(job);
}
// The part as it comes to the second spindle; nothing when it never does.
Region MainWindow::arrived() const {
    if (job_.partLength != doc_.state().setup.partLength) return {};
    for (std::size_t i = 0; i < results_.size() && i < job_.operations.size(); ++i) {
        if (job_.operations[i].off) continue;
        if (job_.operations[i].process == Process::Transfer && job_.operations[i].side == Side::Main) return results_[i].stocks[1];
        if (job_.operations[i].side == Side::Sub && job_.operations[i].process != Process::Code) return results_[i].before.stock;
    }
    return {};
}
cad::Result<double> MainWindow::transferAt(Side giver) {
    waitForPaths();
    // As it is after the operations that are there; when the giver has nothing yet, the part of the other one.
    std::array<Region, 2> stocks{job_.work.stock, job_.second.stock};
    std::array<double, 2> lengths{job_.partLength, job_.secondLength};
    if (!results_.empty()) { stocks = results_.back().stocks; lengths = results_.back().lengths; }
    const std::size_t from = giver == Side::Sub ? 1 : 0, other = 1 - from;
    if (stocks[from].empty()) { stocks[from] = seenFromOther(stocks[other], lengths[other]); lengths[from] = lengths[other]; }
    return transferPosition(job_, stocks[from], giver, lengths[from]);
}
void MainWindow::openMachine() {
    commitForms();
    fill(machineForm_, machineEditor(machine_), machine_, 0);
    machineForm_.palette->open();
    machineForm_.palette->activateWindow();
}
void MainWindow::newMachine() {
    commitForms();
    std::vector<Machine> from = machineTemplates();
    QStringList names;
    for (const Machine& m : from) names << coreText(m.name);
    for (const QString& f : machineFiles()) if (const auto m = loadMachine(f); m && std::ranges::find(from, m->name, &Machine::name) == from.end()) { names << QString::fromStdString(m->name); from.push_back(*m); }
    ask(tr("New machine"), {{Field::Text, "name", tr("Name")}, {Field::Choice, "from", tr("Start from"), 2, names}}, [this, from](const Input& in) {
        const auto file = createMachine(in.text("name"), from[static_cast<std::size_t>(std::clamp(static_cast<int>(in["from"]), 0, static_cast<int>(from.size()) - 1))]);
        if (!file) return file.error();
        QMetaObject::invokeMethod(this, [this, name = *file] {
            if (const auto m = loadMachine(name)) doc_.edit(tr("Machine"), [&](State& s) { s.setup.machine = name; s.useMachine(*m, true); });
            openMachine();
            openSetup();
        }, Qt::QueuedConnection);
        return QString();
    });
}
void MainWindow::openTool(int tile) {
    commitForms();
    if (toolAt(tile) < 0) {
        Tool t = newTool(machine_.turns() ? ToolKind::Outside : ToolKind::Mill, inches());
        t.number = 1;
        t.tile = tile;
        for (const Tool& o : doc_.state().tools) t.number = std::max(t.number, std::min(998, o.number) + 1);
        likeTheOthers(t, doc_.state().tools);
        doc_.edit(tr("New tool"), [&](State& s) { s.tools.push_back(t); });
    }
    const int index = toolAt(tile);
    const Tool t = doc_.state().tools[static_cast<std::size_t>(index)];
    ToolPlace place{machine_.turns(), machine_.mills(), machine_.millRpm, doc_.state().setup.material, [this] { return profileFromSelection(); }, doc_.state().tools, {}, {}};
    place.others.erase(place.others.begin() + index);
    for (const Operation& o : doc_.state().operations) if (usesTool(o.process) && o.toolId == index) place.usedIn.push_back(o.tile);
    place.named = [this, tile](const Tool& now) { tool_.palette->setTitle(tr("Tool %1: T%2.%3  %4").arg(tile).arg(now.number).arg(now.suffix, 2, 10, QLatin1Char('0')).arg(QString::fromStdString(now.name))); };
    if (tile != tool_.tile) disconnect(afterTool_); // it was about the tool that was open before
    fill(tool_, toolEditor(t, place), t, tile);
    if (renumbered_.erase({t.number, t.suffix})) refreshTiles(); // it has been seen
    tools_->select({tile});
    tool_.palette->open();
    tool_.palette->activateWindow();
}
void MainWindow::openProcess(int tile) {
    commitForms();
    const int i = processAt(tile);
    if (i < 0) return;
    const ProcessTile p = doc_.state().processes[static_cast<std::size_t>(i)];
    if (!p.hasProcess) return;
    if (doc_.state().tools.empty() && usesTool(p.op.process)) return error(tr("Make a tool first."));
    if (!p.hasTool && mills(p.op.process)) if (const int t = suitableTool(p.op.process); t >= 0) { // with the speed and the feed of that tool
        placeTool(doc_.state().tools[static_cast<std::size_t>(t)].tile, tile);
        return openProcess(tile);
    }
    fillProcess(p);
    processes_->select({tile});
    process_.palette->open();
    process_.palette->activateWindow();
}
// The form of a process, with the tools and the material as they are now.
void MainWindow::fillProcess(const ProcessTile& p) {
    const int tile = p.tile;
    processMaterial_ = doc_.state().setup.material;
    processTools_ = doc_.state().tools;
    Operation shows = p.op;
    // Its tool is gone. The form shows another one, and then also the speed and the feed of that one.
    if (!p.hasTool && mills(p.op.process)) if (const int t = suitableTool(p.op.process); t >= 0) { shows.toolId = t; fitMillTool(shows, processTools_[static_cast<std::size_t>(t)], machine_, processMaterial_); }
    fill(process_, operationEditor(shows, doc_.state().tools, machine_, doc_.state().setup.material, [this](Side side) { return limitsFromSelection(side); },
                                   [this](Side giver) { return transferAt(giver); },
                                   {[this](Side side) { const auto sel = viewer_->selection(); return holesFrom(doc_.state(), sel.geometry, sel.shapes, sel.bodies, side); },
                                    [this](Side side) { const auto b = bounds(doc_.state().stockSeen(side)); return b ? b->xMax : 0.0; },
                                    [this](Side side) { return millAims(doc_.state(), side); },
                                    {[this](const Tool& t) { const int k = toolAt(t.tile); return k < 0 ? t.data : doc_.state().tools[static_cast<std::size_t>(k)].data; }, [this] { keepNumbers(); }}, [this](const Operation& o) { return madeNow(o); }, [this] { return waysNow(); }}, [this](Side side) { return limitOn(side); }, [this](const Operation& o) { return shapeFacts(o); }), p.op, tile);
    processFilled_ = process_.sheet.read();
    process_.palette->setTitle(tr("Process %1: %2").arg(tile).arg(processName(p.op.process)));
}
// New processes of the same kind start with the settings of this one.
void MainWindow::startLike(int tile) {
    commitForms();
    const int i = processAt(tile);
    if (i < 0) return;
    const Operation& o = doc_.state().processes[static_cast<std::size_t>(i)].op;
    if (const QString e = keepStart(groupFolder(), o, usualClearance(doc_.state(), o.process)); !e.isEmpty()) return error(e);
    statusBar()->showMessage(tr("New processes start with these settings: %1. The tool, the limits, the depth of holes, the speed and the feed are not kept.").arg(startName(o.process, o.approach)), 12000);
}
// The numbers of the process that is open are kept in its tool, for the next time.
void MainWindow::keepNumbers() {
    commitForms();
    const int i = processAt(process_.tile);
    if (i < 0) return;
    const State& s = doc_.state();
    const Operation& o = s.processes[static_cast<std::size_t>(i)].op;
    if (!s.processes[static_cast<std::size_t>(i)].hasTool) return error(tr("Choose a tool first."));
    const Tool& t = s.tools[static_cast<std::size_t>(o.toolId)];
    const int material = s.setup.material;
    Operation cut = o;
    if (o.process == Process::Thread && o.threadFromShape) { // the process does not know the diameter before Do It
        const auto shapes = cuts();
        const auto m = shapes.size() == 1 ? mark(s, shapes[0], o) : nc::cad::Result<Marked>(std::unexpected(std::string()));
        const auto box = m ? threadSpan(markedLine(m->line, m->at), o) : std::nullopt;
        if (!box) return error(tr("The diameter of the thread comes from the shape. Select the shape first, or type the diameter, so that the cutting speed is known."));
        cut.threadDiameter = 2 * (o.approach == Approach::Inside ? box->xMin : box->xMax);
    }
    const auto used = usedData(cut, t, material);
    if (!used) return error(used.error());
    const QString what = materials()[static_cast<std::size_t>(std::clamp(material, 0, 9))].name;
    const auto there = [](const Tool& k, const CutData& d) { return std::ranges::find_if(k.data, [&](const CutData& h) { return h.material == d.material && h.process == d.process; }); };
    const bool all = t.kind == ToolKind::Drill; // the same numbers in the spindle and in the milling head
    CutData wanted = *used;
    if (all) wanted.process = -1;
    const auto old = there(t, wanted);
    const QString now = QString::fromStdString(old == t.data.end() ? std::string() : old->note);
    const bool same = old != t.data.end() && std::abs(old->speed - used->speed) < 0.5 && std::abs(old->feed - used->feed) < 1e-4; // other numbers are not tried because those were
    geometry_->openForm({tr("Keep the numbers in T%1").arg(t.number), {}, false,
        {{Field::Choice, "for", tr("Use them for"), all ? 1.0 : 0.0, {processName(o.process), tr("All processes with this tool")}}, {Field::Check, "tried", tr("Tried on the machine"), same && old->tried ? 1.0 : 0.0}, {Field::Text, "note", tr("Note"), 0, {}, now}},
        [=, this, tile = t.tile, d = *used, shown = wanted.process](const Input& in) {
            CutData kept = d;
            if (in["for"] > 0.5) kept.process = -1;
            kept.tried = in["tried"] > 0.5;
            kept.note = in.text("note").trimmed().toStdString();
            const int k = toolAt(tile);
            if (k < 0) return tr("The tool is not there any more.");
            QString instead;
            doc_.edit(tr("Keep the numbers"), [&](State& n) {
                Tool& to = n.tools[static_cast<std::size_t>(k)];
                if (const auto at = there(to, kept); at != to.data.end()) {
                    CutData& row = to.data[static_cast<std::size_t>(at - to.data.begin())];
                    if (kept.note.empty() && kept.process != shown) kept.note = row.note; // the form did not show that one
                    if (row.speed > 0 && !(row.speed == kept.speed && row.feed == kept.feed)) instead = dataText(row, to);
                    row = kept;
                } else to.data.push_back(kept);
                // A row for this process alone would come before the new one.
                if (kept.process < 0) std::erase_if(to.data, [&](const CutData& h) { return h.material == d.material && h.process == d.process; });
            });
            const int number = doc_.state().tools[static_cast<std::size_t>(k)].number;
            statusBar()->showMessage(instead.isEmpty() ? tr("Kept in T%1. Save the tool in the library to have the numbers in other parts too.").arg(number) : tr("Kept in T%1 instead of %2. Save the tool in the library to have the numbers in other parts too.").arg(number).arg(instead), 12000);
            return QString();
        }, tr("%1: %2. Suggestions for this material use them from now on. Nothing that is made already is changed.").arg(what, dataText(*used, t)), false});
}
RpmLimit MainWindow::limitOn(Side side) const { return rpmLimit(machine_, doc_.state().setup.chucking, side == Side::Sub ? 1 : 0); }
void MainWindow::commitForms(bool give) {
    if (committing_) return;
    committing_ = true;
    bool changed = false;           // another machine definition, or changes in it
    bool toolChanged = false;
    for (const Palette* p : {setup_.palette, tool_.palette, process_.palette, machineForm_.palette}) if (p->isVisible()) settle(p);
    if (setup_.palette->isVisible()) {
        Setup n = setup_.sheet.read();
        n.info = setup_.shown.info = doc_.state().setup.info; // belongs to the job report
        if (!(n == setup_.shown)) {
            changed = n.machine != setup_.shown.machine;
            setup_.shown = n;
            const auto other = changed ? loadMachine(n.machine) : std::nullopt;
            doc_.edit(tr("Document control"), [&](State& s) { s.setup = n; if (other) s.useMachine(*other, false); });
        }
    }
    // The process first: what is typed there is about the tool as it was, and then its numbers can follow the tool.
    if (process_.palette->isVisible() && processAt(process_.tile) >= 0) {
        Operation read = process_.sheet.read();
        const State& s = doc_.state();
        const ProcessTile& now = s.processes[static_cast<std::size_t>(processAt(process_.tile))];
        read.step = process_.shown.step = processFilled_.step = now.op.step; // Do It gives it that, and not the form
        Operation n = read;
        // The form has the tools as they were when it was filled, and since then one of them can have been deleted.
        const int tool = n.toolId >= 0 && n.toolId < static_cast<int>(processTools_.size()) ? toolAt(processTools_[static_cast<std::size_t>(n.toolId)].tile) : -1;
        const bool has = usesTool(n.process) && tool >= 0;
        n.toolId = has ? tool : now.op.toolId;
        // The tool that the form shows is the one it gets, also when it had none.
        const bool given = give && !now.hasTool && has && toolFits(n.process, s.tools[static_cast<std::size_t>(tool)]);
        const bool untouched = !give && !now.hasTool && read == processFilled_; // another tool that it only shows, because its own is gone
        if (given || !(untouched || read == process_.shown || n == process_.shown)) {
            process_.shown = n;
            doc_.edit(tr("Process"), [&](State& to) { ProcessTile& p = to.processes[static_cast<std::size_t>(processAt(process_.tile))]; p.op = n; p.hasTool = has && (give || p.hasTool); });
        }
    }
    if (tool_.palette->isVisible() && toolAt(tool_.tile) >= 0) {
        Tool n = tool_.sheet.read();
        n.tile = tool_.tile;
        if (!(n == tool_.shown)) { toolChanged = true; tool_.shown = n; doc_.edit(tr("Tool"), [&](State& s) { const int i = toolAt(n.tile); const Tool before = std::exchange(s.tools[static_cast<std::size_t>(i)], n); followTool(s, i, before, machine_); }); }
    }
    if (machineForm_.palette->isVisible()) {
        const Machine n = machineForm_.sheet.read();
        if (!(n == machineForm_.shown)) {
            if (n.turns() != machine_.turns()) doc_.edit(tr("Machine"), [&](State& s) { s.useMachine(n, false); });
            machineForm_.shown = machine_ = n;
            doc_.setMachine(n);
            changed = true;
            if (const QString e = saveMachine(machineName_, n); !e.isEmpty()) QMetaObject::invokeMethod(this, [this, e] { error(e); }, Qt::QueuedConnection);
        }
    }
    if (data_->isVisible() && saveData_) saveData_();
    committing_ = false;
    if (process_.palette->isVisible() && !otherInProcess() && toolChanged) process_.sheet.again(); // what it says about the numbers in the tool
    if (changed) { // the chucks and spindles decide what is checked and what the document offers
        refresh();
        recalculate();
        if (setup_.palette->isVisible()) QMetaObject::invokeMethod(this, [this] { if (setup_.palette->isVisible()) openSetup(); }, Qt::QueuedConnection);
    }
}
// The form of a process is for one material and has the tools in it, so it is filled again when one of them is another.
bool MainWindow::otherInProcess() {
    const State& s = doc_.state();
    const auto same = [](Tool a, Tool b) { a.data.clear(); b.data.clear(); return a == b; }; // the cutting data is looked up when it is needed
    if (processMaterial_ == s.setup.material && std::ranges::equal(processTools_, s.tools, same)) return false;
    processMaterial_ = s.setup.material;
    QMetaObject::invokeMethod(this, [this] {
        commitForms(false);
        const int i = processAt(process_.tile);
        if (!process_.palette->isVisible() || i < 0) return;
        const ProcessTile p = doc_.state().processes[static_cast<std::size_t>(i)];
        if (!p.hasProcess || (usesTool(p.op.process) && doc_.state().tools.empty())) { process_.palette->close(); return; }
        // The user goes on where they were.
        const QWidget* at = process_.palette->focusWidget();
        const QString field = at ? at->objectName() : QString();
        const auto* tabs = process_.palette->findChild<QTabWidget*>("millTabs");
        const int tab = tabs ? tabs->currentIndex() : 0;
        fillProcess(p);
        if (auto* t = process_.sheet.widget->findChild<QTabWidget*>("millTabs")) t->setCurrentIndex(tab);
        if (auto* w = field.isEmpty() ? nullptr : process_.sheet.widget->findChild<QWidget*>(field)) w->setFocus();
    }, Qt::QueuedConnection);
    return true;
}
// Undo, or a change made elsewhere, must also be seen in an open form.
void MainWindow::refreshForms() {
    if (committing_) return;
    const State& s = doc_.state();
    const auto close = [this](Palette* p) { committing_ = true; p->close(); committing_ = false; };
    if (setup_.palette->isVisible()) {
        if (!(s.setup == setup_.shown)) { close(setup_.palette); openSetup(); }
    }
    if (tool_.palette->isVisible()) { const int i = toolAt(tool_.tile); if (i < 0 || !(s.tools[static_cast<std::size_t>(i)] == tool_.shown)) close(tool_.palette); }
    if (process_.palette->isVisible()) {
        const int i = processAt(process_.tile);
        const Operation* now = i < 0 ? nullptr : &s.processes[static_cast<std::size_t>(i)].op;
        if (now) process_.shown.step = now->step;
        // The same tool has another place in the list when one before it was deleted.
        const auto tileIn = [](const std::vector<Tool>& tools, int k) { return k >= 0 && k < static_cast<int>(tools.size()) ? tools[static_cast<std::size_t>(k)].tile : -1; };
        if (now && tileIn(s.tools, now->toolId) == tileIn(processTools_, process_.shown.toolId)) process_.shown.toolId = now->toolId;
        if (!now || !(*now == process_.shown)) close(process_.palette);
        else if (!otherInProcess()) process_.sheet.again();
    }
    if (data_->isVisible()) close(data_);
}
void MainWindow::operationData(int tile) {
    commitForms();
    const int i = operationAt(tile);
    if (i < 0) return;
    const Operation o = doc_.state().operations[static_cast<std::size_t>(i)];
    while (QLayoutItem* old = data_->body()->takeAt(0)) { if (old->widget()) { old->widget()->hide(); old->widget()->deleteLater(); } delete old; }
    auto* w = new QWidget;
    auto* f = new QFormLayout(w);
    auto* lock = new QCheckBox(tr("Keep speed, feed, coolant and comment when it is redone"));
    lock->setChecked(o.lockData);
    auto* comment = new QLineEdit(QString::fromStdString(o.comment));
    auto* stop = new QComboBox;
    stop->addItems({tr("None"), tr("Optional stop (M1)"), tr("Program stop (M0)")});
    stop->setCurrentIndex(o.stop);
    const auto text = [](const std::string& t) { auto* e = new QPlainTextEdit(QString::fromStdString(t)); e->setMaximumHeight(70); e->setMinimumWidth(320); return e; };
    auto *before = text(o.textBefore), *after = text(o.textAfter);
    f->addRow(lock);
    f->addRow(tr("Comment"), comment);
    f->addRow(tr("Stop after the operation"), stop);
    auto* meant = new QCheckBox(tr("It is meant to cut into the finished part"));
    meant->setObjectName("mayCutPart");
    meant->setChecked(o.mayCutPart);
    setBalloon(meant, tr("<b>It is meant to cut into the finished part</b><br>Milling and drilling are checked against the finished part when that is a model. Tick here when the operation makes something that is not drawn in the model, and the warning goes away for this operation."));
    if (mills(o.process) || o.process == Process::Drill) f->addRow(meant); else { meant->setParent(w); meant->hide(); }
    f->addRow(tr("Lines before"), before);
    f->addRow(tr("Lines after"), after);
    data_->body()->addWidget(w);
    data_->setTitle(tr("Operation %1").arg(tile));
    saveData_ = [=, this] {
        const int k = operationAt(tile);
        if (k < 0) return;
        Operation n = doc_.state().operations[static_cast<std::size_t>(k)];
        const Operation was = n;
        n.lockData = lock->isChecked(); n.mayCutPart = meant->isChecked(); n.comment = comment->text().toStdString(); n.stop = stop->currentIndex(); n.textBefore = before->toPlainText().toStdString(); n.textAfter = after->toPlainText().toStdString();
        if (!(n == was)) doc_.edit(tr("Operation data"), [&](State& s) { s.operations[static_cast<std::size_t>(k)] = n; });
    };
    data_->open();
    data_->activateWindow();
}
void MainWindow::ask(const QString& title, const std::vector<Field>& fields, const std::function<QString(const Input&)>& f) { geometry_->openForm({title, {}, false, fields, f, {}, false}); }

// ---- Tiles ----------------------------------------------------------------------------
void MainWindow::moveTiles(char list, const std::set<int>& from, int to) {
    commitForms();
    const auto run = [&](auto& items) {
        std::vector<int> all, moved(from.begin(), from.end());
        for (const auto& i : items) all.push_back(i.tile);
        const auto places = rearrange(all, moved, to);
        for (auto& i : items) for (const auto& [a, b] : places) if (a == i.tile) { i.tile = b; break; }
    };
    doc_.edit(tr("Move tiles"), [&](State& s) {
        if (list == 't') { run(s.tools); }
        if (list == 'p') { run(s.processes); std::ranges::stable_sort(s.processes, {}, &ProcessTile::tile); }
        if (list == 'o') { run(s.operations); s.sortOperations(); }
    });
    std::set<int> now;
    for (int i = 0; i < static_cast<int>(from.size()); ++i) now.insert(to + i);
    (list == 't' ? tools_ : list == 'p' ? processes_ : operations_)->select(now);
}
void MainWindow::deleteTiles(const QString& kind, const QList<int>& tiles) {
    if (kind == "function") return; // dragged from the palette, and not in any list
    commitForms();
    if (tiles.isEmpty()) return;
    if (kind == "tool") {
        int used = 0;
        for (const Operation& o : doc_.state().operations) if (usesTool(o.process)) for (const int t : tiles) used += toolAt(t) == o.toolId;
        if (used && QMessageBox::question(this, "NordCAM", tr("%1 operations use these tools and are deleted with them. Continue?").arg(used)) != QMessageBox::Yes) return;
    }
    doc_.edit(tr("Delete"), [&](State& s) {
        const auto gone = [&](const auto& i) { return tiles.contains(i.tile); };
        if (kind == "tool") for (int i = static_cast<int>(s.tools.size()) - 1; i >= 0; --i) if (gone(s.tools[static_cast<std::size_t>(i)])) s.removeTool(i);
        if (kind == "process") std::erase_if(s.processes, gone);
        if (kind == "operation") std::erase_if(s.operations, gone);
    });
}
void MainWindow::deleteSelected() {
    for (const auto& [list, kind] : {std::pair{tools_, "tool"}, {processes_, "process"}, {operations_, "operation"}})
        if (list->hasFocus()) return deleteTiles(kind, QList<int>(list->selection().begin(), list->selection().end()));
    const auto sel = viewer_->selection();
    if (sel.empty()) return;
    // A face cannot be deleted, and the model it is on is not what was meant.
    std::vector<Uid> whole;
    for (std::size_t i = 0; i < sel.shapes.size(); ++i) if (sel.shapes[i].ShapeType() < TopAbs_FACE) whole.push_back(sel.owner[i]);
    if (whole.empty() && sel.geometry.empty() && sel.dimensions.empty()) { statusBar()->showMessage(tr("Only faces or edges are selected. Click three times on the model to select all of it, and delete it then."), 10000); return; }
    doc_.edit(tr("Delete"), [&](State& s) {
        s.sketch.erase(sel.geometry);
        for (const Uid u : whole) s.removeBody(u);
        std::erase_if(s.dimensions, [&](const Dimension& d) { return std::ranges::find(sel.dimensions, d.id) != sel.dimensions.end(); });
    });
}
void MainWindow::toolMenu(int tile, QPoint at) {
    QMenu m;
    const bool there = toolAt(tile) >= 0;
    const std::set<int> sel = tools_->selection();
    m.addAction(there ? tr("Open…") : tr("New tool…"), this, [=, this] { openTool(tile); });
    if (there) {
        m.addAction(tr("Copy"), this, [=, this] {
            doc_.edit(tr("Copy tool"), [&](State& s) { std::vector<int> used; for (const Tool& t : s.tools) used.push_back(t.tile); Tool t = s.tools[static_cast<std::size_t>(toolAt(tile))]; t.tile = s.freeTile(used); for (const Tool& o : s.tools) t.number = std::max(t.number, std::min(998, o.number) + 1); s.tools.push_back(t); });
        });
        m.addAction(tr("Move to…"), this, [=, this] { ask(tr("Move to"), {{Field::Number, "n", tr("Place"), 1}}, [=, this](const Input& in) { moveTiles('t', sel, std::clamp(static_cast<int>(in["n"]), 1, 990)); return QString(); }); });
        m.addAction(tr("Delete"), this, [=, this] { deleteTiles("tool", QList<int>(sel.begin(), sel.end())); });
    }
    m.addSeparator();
    m.addAction(tr("Find…"), this, [this] {
        ask(tr("Find tool"), {{Field::Text, "t", tr("Number or name")}}, [this](const Input& in) {
            const QString t = in.text("t");
            for (const Tool& o : doc_.state().tools) if (QString::number(o.number) == t || QString::fromStdString(o.name).contains(t, Qt::CaseInsensitive)) { tools_->select({o.tile}); tools_->reveal(o.tile); return QString(); }
            return tr("Not found.");
        });
    });
    const auto sort = [this](auto key) {
        commitForms();
        std::set<int> now; // the same tools stay selected
        doc_.edit(tr("Sort tools"), [&, key, was = tools_->selection()](State& s) {
            std::vector<Tool*> t;
            for (Tool& o : s.tools) t.push_back(&o);
            std::ranges::stable_sort(t, {}, key);
            int n = 0;
            for (Tool* o : t) { ++n; if (was.contains(o->tile)) now.insert(n); o->tile = n; }
        });
        tools_->select(now);
    };
    m.addAction(tr("Sort by number"), this, [=] { sort([](const Tool* t) { return std::pair(t->number, t->suffix); }); });
    m.addAction(tr("Sort by type"), this, [=] { sort([](const Tool* t) { return std::pair(static_cast<int>(t->kind), t->number); }); });
    m.addSeparator();
    if (!sel.empty()) m.addAction(tr("Save in the library…"), this, [this] { library_->show(Library::Tools); if (auto* b = library_->findChild<QPushButton*>("saveTools")) b->click(); });
    m.addAction(tr("Take from the library…"), this, [this] { library_->show(Library::Tools); });
    const QString filter = tr("NordCAM tools (*.ncamtools)");
    if (!sel.empty()) m.addAction(tr("Save the selected tools…"), this, [=, this] {
        QString f = askFile(true, tr("Save tools"), filter, tr("Tools") + ".ncamtools");
        if (f.isEmpty()) return;
        Document d;
        d.edit({}, [&](State& s) { s = State{}; for (const Tool& t : doc_.state().tools) if (sel.contains(t.tile)) s.tools.push_back(t); });
        error(d.save(f));
    });
    m.addAction(tr("Load tools…"), this, [=, this] {
        const QString f = askFile(false, tr("Load tools"), filter + ";;" + partFilter());
        if (f.isEmpty()) return;
        Document d;
        if (const QString e = d.load(f); !e.isEmpty()) return error(e);
        doc_.edit(tr("Load tools"), [&](State& s) { for (Tool t : d.state().tools) { std::vector<int> used; for (const Tool& o : s.tools) used.push_back(o.tile); if (std::ranges::find(used, t.tile) != used.end() || t.tile < 1) t.tile = s.freeTile(used); s.tools.push_back(t); } });
    });
    m.addAction(tr("Tool manager"), toolManager_, &Palette::open);
    m.addAction(tools_->large() ? tr("Small tiles") : tr("Large tiles"), this, [this] { tools_->setLarge(!tools_->large()); });
    m.exec(at);
}
void MainWindow::processMenu(int tile, QPoint at) {
    QMenu m;
    const int i = processAt(tile);
    const std::set<int> sel = processes_->selection();
    auto* change = m.addMenu(i >= 0 ? tr("Change the process") : tr("New process"));
    for (int k = 0; k < kProcesses; ++k) { const auto p = static_cast<Process>(k); change->addAction(processIcon(p), processName(p), this, [=, this] { placeProcess(p, tile); }); }
    auto* tool = m.addMenu(tr("Change the tool"));
    std::vector<const Tool*> tools;
    for (const Tool& t : doc_.state().tools) tools.push_back(&t);
    std::ranges::sort(tools, {}, [](const Tool* t) { return t->tile; });
    for (const Tool* t : tools) { const int from = t->tile; tool->addAction(toolIcon(*t), toolId(*t, doc_.state().tools) + "  " + QString::fromStdString(t->name), this, [=, this] { placeTool(from, tile); }); }
    if (i >= 0) {
        const ProcessTile p = doc_.state().processes[static_cast<std::size_t>(i)];
        m.addAction(tr("Open…"), this, [=, this] { openProcess(tile); })->setEnabled(p.hasProcess);
        m.addAction(tr("Open the tool…"), this, [=, this] { openTool(doc_.state().tools[static_cast<std::size_t>(p.op.toolId)].tile); })->setEnabled(p.hasTool);
        // A new process with a turning tool is outside or inside. Only a tool for face grooves starts at the front face.
        const bool never = (p.op.process == Process::Rough || p.op.process == Process::Contour) && p.op.approach == Approach::Face && !(p.hasTool && doc_.state().tools[static_cast<std::size_t>(p.op.toolId)].facing());
        if (p.hasProcess && canStartAs(p.op.process) && !never) {
            const QString what = startName(p.op.process, p.op.approach);
            m.addAction(tr("Use these settings for new processes: %1").arg(what), this, [=, this] { startLike(tile); });
            if (const auto own = ownStart(groupFolder(), p.op.process, p.op.approach); own && *own) m.addAction(tr("Back to the values of NordCAM: %1").arg(what), this, [=, this] {
                if (const QString e = forgetStart(groupFolder(), p.op.process, p.op.approach); !e.isEmpty()) return error(e);
                statusBar()->showMessage(tr("New processes start with the values of NordCAM again: %1").arg(what), 12000);
            });
        }
        if (p.hasProcess && mills(p.op.process) && machine_.turns()) { // for all the milling that is selected
            auto* aim = m.addMenu(tr("Lock to coordinate plane"));
            const auto choose = [=, this](const QString& text, std::optional<NamedAim> to) {
                const bool now = to ? p.op.mill.ownAim && p.op.mill.aimName == to->name : !p.op.mill.ownAim;
                auto* a = aim->addAction(text, this, [=, this] {
                    std::size_t gone = 0, other = 0;
                    doc_.edit(tr("Lock to coordinate plane"), [&](State& s) {
                        for (ProcessTile& q : s.processes) if (q.hasProcess && mills(q.op.process) && (q.tile == tile || sel.contains(q.tile))) {
                            if (to && to->plane != MillPlane::Front && q.op.side != p.op.side) { ++other; continue; } // that spindle has coordinate systems of its own
                            Milling& k = q.op.mill;
                            const Milling was = k;
                            k.ownAim = to.has_value();
                            if (to) { k.aimPlane = to->plane; k.aimAngle = to->angle; k.aimTilt = to->tilt; k.aimName = to->name; }
                            gone += moveLock(q.op, was);
                        }
                    });
                    if (other) statusBar()->showMessage(tr("%1 of the processes are at the other spindle, which has coordinate systems of its own. They were left as they are.").arg(other), 12000);
                    else if (gone) statusBar()->showMessage(tr("%1 of the places do not go along the coordinate plane, so they were taken out of the processes.").arg(gone), 12000);
                });
                a->setCheckable(true);
                a->setChecked(now);
            };
            choose(tr("Automatic, from the selection"), {});
            for (const NamedAim& a : millAims(doc_.state(), p.op.side)) choose(QString::fromStdString(a.name), a);
        }
        m.addAction(tr("Move to…"), this, [=, this] { ask(tr("Move to"), {{Field::Number, "n", tr("Place"), 1}}, [=, this](const Input& in) { moveTiles('p', sel, std::clamp(static_cast<int>(in["n"]), 1, 90)); return QString(); }); });
        m.addAction(tr("Delete"), this, [=, this] { deleteTiles("process", QList<int>(sel.begin(), sel.end())); });
    }
    m.addSeparator();
    const QString filter = tr("NordCAM processes (*.ncamproc)");
    m.addAction(tr("Save the processes…"), this, [=, this] {
        const QString f = askFile(true, tr("Save processes"), filter, tr("Processes") + ".ncamproc");
        if (f.isEmpty()) return;
        error(writeProcesses(f));
    })->setEnabled(!doc_.state().processes.empty());
    m.addAction(tr("Load processes…"), this, [=, this] {
        const QString f = askFile(false, tr("Load processes"), filter);
        if (f.isEmpty()) return;
        Document d;
        if (const QString e = d.load(f); !e.isEmpty()) return error(e);
        std::vector<NewNumber> changed;
        doc_.edit(tr("Load processes"), [&](State& s) {
            s.processes.clear();
            ToolsAlong along(s, d.state().tools);
            for (ProcessTile p : d.state().processes) { settleAim(s, p.op); addProcess(s, along, p); }
            changed = along.changed;
        });
        tellNumbers(changed);
    });
    m.addAction(tr("Process manager"), processManager_, &Palette::open);
    m.addAction(processes_->large() ? tr("Small tiles") : tr("Large tiles"), this, [this] { processes_->setLarge(!processes_->large()); });
    m.exec(at);
}
void MainWindow::operationMenu(int tile, QPoint at) {
    QMenu m;
    const int i = operationAt(tile);
    const std::set<int> sel = operations_->selection();
    if (i >= 0) {
        const Operation o = doc_.state().operations[static_cast<std::size_t>(i)];
        m.addAction(tr("Operation data…"), this, [=, this] { operationData(tile); });
        m.addAction(tr("Open the processes"), this, [=, this] { openOperation(tile); });
        m.addAction(tr("Open the tool…"), this, [=, this] { openTool(doc_.state().tools[static_cast<std::size_t>(o.toolId)].tile); })->setEnabled(usesTool(o.process));
        m.addSeparator();
        m.addAction((o.off ? tr("Activate") : tr("Deactivate")) + "\t" + QKeySequence("Ctrl+Shift+D").toString(QKeySequence::NativeText), this, [=, this] { activate(sel, o.off); });
        if (o.off && std::ranges::any_of(doc_.state().operations, [&](const Operation& p) { return p.off && !sel.contains(p.tile); }))
            m.addAction(tr("Activate all"), this, [this] { std::set<int> all; for (const Operation& p : doc_.state().operations) all.insert(p.tile); activate(all, true); });
        m.addAction(tr("Simulate only this operation"), this, [=, this] { simulateOnly(tile); })->setEnabled(!o.off);
        m.addAction(tr("Simulate to this operation"), this, [=, this] { simulateTo(tile); })->setEnabled(!o.off);
        if (const auto all = problemPlaces(); !waiting_) if (const auto p = std::ranges::find(all, static_cast<std::size_t>(i), &ProblemPlace::operation); p != all.end()) m.addAction(tr("Show the problem in the simulation"), this, [this, to = *p] { simulateOnly(0); showProblem(to); });
        m.addAction(o.simulationStop ? tr("Take away the optional stop") : tr("Optional stop in the simulation before this one"), this, [=, this] { stopBefore(sel.contains(tile) ? sel : std::set{tile}, !o.simulationStop); });
        m.addSeparator();
        m.addAction(tr("Toolpath to geometry"), this, [=, this] { operationToGeometry(tile); })->setEnabled(!o.off);
        if (clearsArea(o.process)) m.addAction(tr("Mill what is left with a smaller tool"), this, [=, this] { restAfter(tile); });
        m.addAction(tr("Redo the selected operations"), this, [this] { doIt(true); })->setEnabled(redoIt_->isEnabled());
        m.addAction(o.lockData ? tr("Unlock the data") : tr("Lock the data"), this, [=, this] { doc_.edit(tr("Lock"), [&](State& s) { for (Operation& p : s.operations) if (sel.contains(p.tile)) p.lockData = !o.lockData; }); });
        m.addSeparator();
        m.addAction(tr("Duplicate"), this, [=, this] {
            doc_.edit(tr("Duplicate"), [&](State& s) { duplicateOperations(s, sel); });
        });
        m.addAction(tr("Put new operations before this one"), this, [=, this] { operations_->setInsertAt(tile); });
        m.addAction(tr("Move to…"), this, [=, this] { ask(tr("Move to"), {{Field::Number, "n", tr("Place"), 1}}, [=, this](const Input& in) { moveTiles('o', sel, std::clamp(static_cast<int>(in["n"]), 1, 900)); return QString(); }); });
        m.addSeparator();
        m.addAction(tr("Delete"), this, [=, this] { deleteTiles("operation", QList<int>(sel.begin(), sel.end())); });
        m.addSeparator();
    }
    if (i >= 0) m.addAction(tr("Save in the library…"), this, [this] { library_->show(Library::Operations); if (auto* b = library_->findChild<QPushButton*>("saveOperations")) b->click(); });
    m.addAction(tr("Take from the library…"), this, [this] { library_->show(Library::Operations); });
    if (operations_->insertAt()) m.addAction(tr("Put new operations last"), this, [this] { operations_->setInsertAt(0); });
    m.addAction(tr("Find…"), this, [this] {
        ask(tr("Find operation"), {{Field::Text, "t", tr("Tool number or comment")}}, [this](const Input& in) {
            std::set<int> hit;
            const State& s = doc_.state();
            const QString t = in.text("t");
            for (const Operation& o : s.operations) if ((usesTool(o.process) && QString::number(s.tools[static_cast<std::size_t>(o.toolId)].number) == t) || (!t.isEmpty() && QString::fromStdString(o.comment).contains(t, Qt::CaseInsensitive))) hit.insert(o.tile);
            if (hit.empty()) return tr("Not found.");
            operations_->select(hit);
            operations_->reveal(*hit.begin());
            return QString();
        });
    });
    const auto sort = [this](bool byTool) {
        commitForms();
        std::set<int> now; // the same operations stay selected
        doc_.edit(tr("Sort operations"), [&, byTool, was = operations_->selection()](State& s) {
            // Code belongs to the operation before it, so it only moves when gaps are removed.
            if (byTool) std::ranges::stable_sort(s.operations, {}, [&](const Operation& o) { return !usesTool(o.process) ? 9999 : s.tools[static_cast<std::size_t>(o.toolId)].number; });
            int n = 0;
            for (Operation& o : s.operations) { ++n; if (was.contains(o.tile)) now.insert(n); o.tile = n; }
        });
        operations_->select(now);
    };
    m.addAction(tr("Remove the gaps"), this, [=] { sort(false); })->setToolTip(tr("Moves the tiles together, so that there are no empty places between them. The holes in the part are not touched."));
    m.setToolTipsVisible(true);
    m.addAction(tr("Sort by tool number"), this, [=] { sort(true); });
    m.addAction(tr("Calculate the outdated operations"), this, &MainWindow::calculateOutdated);
    m.addAction(tr("Calculate all operations again"), this, &MainWindow::calculateAgain);
    m.addAction(tr("Operation manager"), operationManager_, &Palette::open);
    m.addAction(operations_->large() ? tr("Small tiles") : tr("Large tiles"), this, [this] { operations_->setLarge(!operations_->large()); });
    m.exec(at);
}

// ---- Processes and operations ---------------------------------------------------------
int MainWindow::suitableTool(Process p) const {
    const auto fits = [p](const Tool& t) { return toolFits(p, t); };
    const auto& tools = doc_.state().tools;
    if (tools_->selection().size() == 1) if (const int i = toolAt(*tools_->selection().begin()); i >= 0 && fits(tools[static_cast<std::size_t>(i)])) return i;
    int best = -1;
    if (followsModel(p)) for (int i = 0; i < static_cast<int>(tools.size()); ++i) if (const Tool& t = tools[static_cast<std::size_t>(i)]; fits(t) && t.mill.form == MillForm::Ball && (best < 0 || t.tile < tools[static_cast<std::size_t>(best)].tile)) best = i;
    if (best >= 0) return best;
    for (int i = 0; i < static_cast<int>(tools.size()); ++i) if (fits(tools[static_cast<std::size_t>(i)]) && (best < 0 || tools[static_cast<std::size_t>(i)].tile < tools[static_cast<std::size_t>(best)].tile)) best = i;
    return best;
}
void MainWindow::placeTool(int from, int tile) {
    commitForms();
    const int tool = toolAt(from);
    if (tool < 0 || tile < 1 || tile > 99) return;
    doc_.edit(tr("Tool in process"), [&](State& s) {
        if (processAt(tile) < 0) { ProcessTile p; p.tile = tile; p.op.clearance = s.setup.clearance; s.processes.push_back(p); std::ranges::sort(s.processes, {}, &ProcessTile::tile); }
        ProcessTile& p = *std::ranges::find(s.processes, tile, &ProcessTile::tile);
        const bool other = !p.hasTool || p.op.toolId != tool;
        const Tool& t = s.tools[static_cast<std::size_t>(tool)];
        // The numbers that were kept in the tool that was there are not for this one. What is typed stays.
        if (other && p.hasTool && p.hasProcess && !mills(p.op.process)) if (const CutData* d = s.tools[static_cast<std::size_t>(p.op.toolId)].dataFor(s.setup.material, static_cast<int>(p.op.process))) {
            Operation next = p.op;
            suggest(next, s.setup.material);
            easeFeed(next, t);
            if (std::abs(p.op.cuttingSpeed - d->speed) < 1e-9) p.op.cuttingSpeed = next.cuttingSpeed;
            if (d->feed > 0 && std::abs(p.op.feed - d->feed) < 1e-9) p.op.feed = t.centre.empty() ? next.feed : centreFeed(t);
        }
        p.op.toolId = tool;
        p.hasTool = true;
        fitTool(p.op, t);
        if (other && p.hasProcess && mills(p.op.process) && toolFits(p.op.process, t)) fitMillTool(p.op, t, machine_, s.setup.material);
        if (other && p.hasProcess && !mills(p.op.process)) useToolData(p.op, t, s.setup.material);
        if (!mills(p.op.process)) p.op.rpm = limitOn(p.op.side).held(p.op.rpm);
    });
    processes_->select({tile});
}
void MainWindow::makeRoom(int tile, int count) {
    commitForms();
    doc_.edit(tr("Move tiles"), [&](State& s) {
        int next = tile + count; // tiles after a gap can stay
        for (ProcessTile& p : s.processes) if (p.tile >= tile) { p.tile = std::max(p.tile, next); next = p.tile + 1; }
    });
}
void MainWindow::ownTitle(int tile) { process_.palette->setTitle(tr("Process %1: %2, with your start values").arg(tile).arg(processName(process_.shown.process))); }
// A process as it is when it is new. Without a tool the values are only those that do not depend on one.
Operation MainWindow::freshProcess(const State& s, Process kind, int toolId, bool hasTool, Side side, bool* own, QString* trouble) const {
    Operation o;
    o.process = kind;
    o.toolId = toolId;
    o.side = side;
    suggest(o, s.setup.material);
    if (usesTool(kind)) for (const CoolantType& c : machine_.coolants) if (c.standard) o.coolants.push_back({c.id, c.standardLevel});
    if (kind == Process::Rough) o.finishStock = 0.2;
    if (kind == Process::Thread || kind == Process::Drill || mills(kind)) o.css = false;
    o.clearance = usualClearance(s, kind);
    if (mills(kind)) { o.depth = 10; o.peck = 3; o.depthOfCut = 1; o.mill.checkTolerance = machine_.toolCheck.tolerance; o.mill.smoothLevel = machine_.smoothing.usual; }
    if (clearsArea(kind)) { o.mill.height = MillTop::Auto; o.mill.overlap = 2; }
    if (followsModel(kind)) { o.finishStock = 0; o.mill.height = MillTop::Auto; o.mill.way = RoughWay::Rows; o.mill.overlap = 0.5; o.entry = o.exit = {true, 1, 90, 0}; }
    if (kind == Process::MillThread) o.threadFromShape = false;
    o.mill.depthOfHole = kind == Process::Holes;
    if (kind == Process::Thread) o.rpm = clearRpm(o.cuttingSpeed, o.threadDiameter);
    if (kind == Process::Groove) o.grooveStock = 0.1;
    const Tool* t = hasTool ? &s.tools[static_cast<std::size_t>(toolId)] : nullptr;
    // The user's own values come before what follows from the tool, such as the peck of a centre drill.
    const auto start = ownStart(groupFolder(), kind, t ? approachFor(*t, kind, o.approach) : o.approach);
    if (!start) { if (trouble) *trouble = start.error(); } else if (*start) { startAs(o, **start, machine_.coolants); if (own) *own = true; }
    if (t) {
        fitTool(o, *t);
        if (mills(kind)) fitMillTool(o, *t, machine_, s.setup.material);
        else { easeFeed(o, *t); useToolData(o, *t, s.setup.material); }
        if (kind == Process::Groove) o.depthOfCut = grooveLayer(o.grooveRough, t->width);
        if (start && *start) startAfterTool(o, **start, *t);
    }
    if (!mills(kind)) { const RpmLimit limit = limitOn(o.side); o.rpm = limit.held(o.rpm); o.maxRpm = limit.held(o.maxRpm); }
    return o;
}
void MainWindow::placeProcess(Process kind, int tile, int toolTile) {
    commitForms();
    if (tile < 1 || tile > 99) return;
    if (!canRun(machine_, kind)) return error(tr("%1 cannot do this. Choose another machine in the document, or another process.").arg(QString::fromStdString(machine_.name)));
    const int chosen = toolAt(toolTile), found = chosen >= 0 ? chosen : suitableTool(kind);
    bool own = false;
    QString trouble;
    doc_.edit(processName(kind), [&](State& s) {
        auto i = std::ranges::find(s.processes, tile, &ProcessTile::tile);
        ProcessTile p;
        if (i != s.processes.end()) p = *i;
        // A tool that cannot do this is replaced by one that can.
        if (p.hasTool && !toolFits(kind, s.tools[static_cast<std::size_t>(p.op.toolId)]) && usesTool(kind)) p.hasTool = false;
        if ((!p.hasTool || chosen >= 0) && found >= 0) { p.op.toolId = found; p.hasTool = true; }
        p.op = freshProcess(s, kind, p.op.toolId, p.hasTool, s.plane().second ? Side::Sub : p.op.side, &own, &trouble);
        p.tile = tile;
        p.hasProcess = true;
        if (i != s.processes.end()) *i = p; else { s.processes.push_back(p); std::ranges::sort(s.processes, {}, &ProcessTile::tile); }
    });
    if (!trouble.isEmpty()) statusBar()->showMessage(trouble, 12000);
    own_ = own ? tile : 0;
    if (doc_.state().processes[static_cast<std::size_t>(processAt(tile))].hasTool || !usesTool(kind)) {
        openProcess(tile);
        if (own && process_.tile == tile) ownTitle(tile);
        return;
    }
    // Nothing in the tool list can do this: choose or make a tool before the dialog.
    new_->setTitle(tr("New process %1").arg(tile));
    chooseTool(kind, tile);
    new_->open();
}
// ---- A new process, step by step ---------------------------------------------------------
void MainWindow::newProcess(int tile) {
    if (tile < 1 || tile > 99) return;
    commitForms();
    const int i = processAt(tile);
    const Tool* given = i >= 0 && doc_.state().processes[static_cast<std::size_t>(i)].hasTool ? &doc_.state().tools[static_cast<std::size_t>(doc_.state().processes[static_cast<std::size_t>(i)].op.toolId)] : nullptr;
    auto* w = new QWidget;
    auto* l = new QGridLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    l->addWidget(new QLabel(given ? tr("What should T%1 do?").arg(given->number) : tr("1. Choose the type of machining")), 0, 0, 1, 4);
    for (int k = 0; k < kProcesses; ++k) {
        const auto p = static_cast<Process>(k);
        auto* b = new QToolButton;
        b->setObjectName(QStringLiteral("type%1").arg(k));
        b->setIcon(processIcon(p));
        b->setIconSize({40, 40});
        b->setText(processName(p));
        b->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        b->setAutoRaise(true);
        b->setMinimumWidth(92);
        b->setEnabled(canRun(machine_, p) && (!given || !usesTool(p) || toolFits(p, *given)));
        connect(b, &QToolButton::clicked, this, [this, p, tile, has = given != nullptr] {
            if (has || !usesTool(p)) { new_->close(); placeProcess(p, tile); } else chooseTool(p, tile);
        }, Qt::QueuedConnection);
        l->addWidget(b, 1 + k / 4, k % 4);
    }
    // All the tools for the holes at once.
    auto* recipe = new QToolButton;
    recipe->setObjectName("holeRecipe");
    recipe->setIcon(uiIcon("g_holes"));
    recipe->setIconSize({40, 40});
    recipe->setText(tr("Hole recipe"));
    recipe->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    recipe->setAutoRaise(true);
    recipe->setMinimumWidth(92);
    recipe->setToolTip(tr("All the tools for the holes that are selected at once: centre drill, drill, chamfer and tap."));
    recipe->setEnabled(canRun(machine_, Process::Holes));
    connect(recipe, &QToolButton::clicked, this, [this] { new_->close(); recipe_->open(); }, Qt::QueuedConnection);
    l->addWidget(recipe, 1 + kProcesses / 4, kProcesses % 4);
    // Own groups: several processes with their tools and settings at once.
    int row = 5;
    const QStringList groups = processGroups();
    l->addWidget(new QLabel("<b>" + tr("Process groups") + "</b>"), row++, 0, 1, 4);
    if (groups.isEmpty()) l->addWidget(new QLabel(tr("Fill the process list, and save it here as a group to use again.")), row++, 0, 1, 4);
    for (int k = 0; k < groups.size(); ++k) {
        const QString name = groups[k];
        Document d;
        QStringList what;
        QIcon icon;
        const QString bad = d.load(groupFolder() + "/" + name + ".ncamproc");
        if (bad.isEmpty()) for (const ProcessTile& p : d.state().processes) {
            if (!p.hasProcess) continue;
            if (what.isEmpty()) icon = processIcon(p.op.process);
            what << processName(p.op.process) + (p.hasTool ? "  " + QString::fromStdString(d.state().tools[static_cast<std::size_t>(p.op.toolId)].name) : QString());
        }
        auto* b = new QToolButton;
        b->setObjectName("group_" + name);
        b->setIcon(icon);
        b->setIconSize({24, 24});
        b->setText(name + "  (" + (bad.isEmpty() ? QString::number(what.size()) : tr("cannot be read")) + ")");
        b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        b->setAutoRaise(true);
        b->setToolTip((bad.isEmpty() ? what.join("\n") : bad) + "\n\n" + tr("Right-click to change the group."));
        b->setContextMenuPolicy(Qt::CustomContextMenu);
        b->setEnabled(!what.isEmpty() || !bad.isEmpty());
        connect(b, &QToolButton::clicked, this, [this, name, tile] { new_->close(); error(insertGroup(name, tile)); }, Qt::QueuedConnection);
        connect(b, &QWidget::customContextMenuRequested, this, [this, b, name, tile](QPoint p) { groupMenu(name, tile, b->mapToGlobal(p)); });
        l->addWidget(b, row + k / 2, (k % 2) * 2, 1, 2);
    }
    row += static_cast<int>(groups.size() + 1) / 2;
    auto *keep = new QPushButton(tr("Save the process list as a group…")), *folder = new QPushButton(tr("Folder…"));
    keep->setObjectName("saveGroup");
    keep->setEnabled(std::ranges::any_of(doc_.state().processes, &ProcessTile::hasProcess));
    folder->setToolTip(groupFolder());
    connect(keep, &QPushButton::clicked, this, [this, tile] {
        ask(tr("Save as a process group"), {{Field::Text, "name", tr("Name")}}, [this, tile](const Input& in) { const QString e = saveGroup(in.text("name")); if (e.isEmpty() && new_->isVisible()) QMetaObject::invokeMethod(this, [this, tile] { newProcess(tile); }, Qt::QueuedConnection); return e; });
    });
    connect(folder, &QPushButton::clicked, this, [this, tile] {
        const QString f = QFileDialog::getExistingDirectory(this, tr("Folder with process groups"), groupFolder());
        if (f.isEmpty()) return;
        QSettings().setValue("processGroups", f);
        newProcess(tile);
    }, Qt::QueuedConnection);
    l->addWidget(keep, row, 0, 1, 3);
    l->addWidget(folder, row, 3);
    new_->setTitle(tr("New process %1").arg(tile));
    if (choices_) { choices_->hide(); choices_->setParent(nullptr); choices_->deleteLater(); }
    new_->body()->addWidget(choices_ = w);
    processes_->select({tile});
    new_->open();
    new_->activateWindow();
}
// What to make or to look for when no tool in the list can do it.
static QString toolNeeded(Process p) {
    switch (p) {
    case Process::Groove: return MainWindow::tr("a grooving tool");
    case Process::Thread: return MainWindow::tr("a threading tool");
    case Process::Drill: return MainWindow::tr("a drill");
    case Process::CutOff: return MainWindow::tr("a grooving tool for outside grooves");
    case Process::Holes: return MainWindow::tr("a drill, a tap or a milling tool");
    case Process::MillThread: return MainWindow::tr("a thread mill");
    default: return mills(p) ? MainWindow::tr("a milling tool") : MainWindow::tr("a turning tool");
    }
}
void MainWindow::chooseTool(Process kind, int tile) {
    const auto& tools = doc_.state().tools;
    std::vector<const Tool*> fits;
    for (const Tool& t : tools) if (toolFits(kind, t)) fits.push_back(&t);
    std::ranges::sort(fits, {}, [](const Tool* t) { return t->tile; });
    auto* w = new QWidget;
    auto* l = new QVBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    w->setProperty("process", static_cast<int>(kind));
    w->setProperty("place", tile);
    auto* first = new QLabel(fits.empty() ? tr("No tool in the list can do this.") + " " + tr("%1 needs %2. Press New tool, or get one from the library.").arg(processName(kind), toolNeeded(kind)) : tr("2. Choose the tool for %1").arg(processName(kind)));
    first->setObjectName("chooseTool");
    first->setWordWrap(fits.empty());
    if (fits.empty()) first->setMinimumWidth(380);
    l->addWidget(first);
    auto* list = new QListWidget;
    list->setObjectName("tools");
    list->setIconSize({34, 34});
    twoLines(list);
    list->setVisible(!fits.empty()); // an empty one looks as if something was not loaded
    list->setMouseTracking(true);
    list->setMinimumSize(380, std::clamp(static_cast<int>(fits.size()) * 42 + 6, 60, 380));
    const int now = suitableTool(kind);
    for (const Tool* t : fits) {
        auto* i = new QListWidgetItem(toolIcon(*t), toolId(*t) + "   " + QString::fromStdString(t->name), list);
        i->setData(Qt::UserRole, t->tile);
        i->setSizeHint({0, 42});
        i->setToolTip(toolAbout(*t, machine_.turns()));
        i->setData(kSecondLine, i->toolTip());
        if (now >= 0 && t == &tools[static_cast<std::size_t>(now)]) list->setCurrentItem(i);
    }
    l->addWidget(list);
    const auto take = [this, kind, tile](const QListWidgetItem* i) { const int from = i->data(Qt::UserRole).toInt(); new_->close(); placeProcess(kind, tile, from); };
    connect(list, &QListWidget::itemClicked, this, take, Qt::QueuedConnection);
    auto* row = new QHBoxLayout;
    auto *back = new QPushButton(tr("Back")), *make = new QPushButton(tr("New tool…"));
    connect(back, &QPushButton::clicked, this, [this, tile] { newProcess(tile); }, Qt::QueuedConnection);
    make->setObjectName("newTool");
    if (fits.empty()) setLook(make, "go");
    connect(make, &QPushButton::clicked, this, [this, kind, tile] { new_->close(); makeToolFor(kind, tile); }, Qt::QueuedConnection);
    row->addWidget(back);
    row->addWidget(make);
    row->addStretch(1);
    l->addLayout(row);
    if (choices_) { choices_->hide(); choices_->setParent(nullptr); choices_->deleteLater(); }
    new_->body()->addWidget(choices_ = w);
    list->setFocus();
}

// A tool of the kind the process needs. Its dialog opens first, and the process follows when it is closed.
void MainWindow::makeToolFor(Process kind, int tile) {
    commitForms();
    Tool t = newTool(kind == Process::Thread ? ToolKind::Thread : kind == Process::Drill || kind == Process::Holes ? ToolKind::Drill : kind == Process::Groove || kind == Process::CutOff ? ToolKind::Groove : mills(kind) ? ToolKind::Mill : ToolKind::Outside, inches());
    if (kind == Process::MillThread) { t.setMillForm(MillForm::ThreadSingle); t.fitHolder(); }
    if (followsModel(kind)) { t.setMillForm(MillForm::Ball); t.fitHolder(); }
    std::vector<int> used;
    t.number = 1;
    for (const Tool& o : doc_.state().tools) { used.push_back(o.tile); t.number = std::max(t.number, std::min(998, o.number) + 1); }
    t.tile = doc_.state().freeTile(used);
    likeTheOthers(t, doc_.state().tools);
    doc_.edit(tr("New tool"), [&](State& s) { s.tools.push_back(t); });
    placeProcess(kind, tile, t.tile);
    process_.palette->close();
    openTool(t.tile);
    disconnect(afterTool_);
    afterTool_ = connect(tool_.palette, &Palette::closed, this, [this, tile, own = own_ == tile] { if (processAt(tile) >= 0) openProcess(tile); if (own && process_.palette->isVisible() && process_.tile == tile) ownTitle(tile); }, static_cast<Qt::ConnectionType>(Qt::QueuedConnection | Qt::SingleShotConnection));
}

// ---- Process groups ------------------------------------------------------------------------
QString MainWindow::groupFolder() { return QSettings().value("processGroups", QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/processes").toString(); }
QStringList MainWindow::processGroups() {
    QStringList out;
    for (const QFileInfo& f : QDir(groupFolder()).entryInfoList({"*.ncamproc"}, QDir::Files, QDir::Name | QDir::IgnoreCase)) out << f.completeBaseName();
    return out;
}
// The process list with only the tools it uses.
QString MainWindow::writeProcesses(const QString& file) {
    commitForms();
    Document d;
    d.edit({}, [&](State& s) {
        s = State{};
        ToolsAlong tool(s, doc_.state().tools);
        for (const ProcessTile& p : doc_.state().processes) addProcess(s, tool, p);
    });
    return d.save(file);
}
void MainWindow::addProcess(State& s, ToolsAlong& tool, ProcessTile p) {
    Operation& o = p.op;
    o.features.clear(); o.shape.clear(); o.shapeArcs.clear(); o.line.clear();
    o.mill.from.clear(); // it is on a model in the other part
    o.mill.faces.clear();
    o.mill.faceCount = 0;
    o.mill.modelChanged = o.offShape = false;
    o.model = o.step = o.link = 0;
    o.mayCutPart = false;
    o.beyondA = o.beyondB = 0;
    o.toolId = p.hasTool ? tool(o.toolId) : 0;
    s.processes.push_back(std::move(p));
    std::ranges::sort(s.processes, {}, &ProcessTile::tile);
}
QString MainWindow::saveGroup(const QString& given, bool replace) {
    const QString name = given.trimmed();
    if (name.isEmpty() || name.startsWith('.') || name.endsWith('.') || name.contains(QRegularExpression(R"([/\\:*?"<>|])"))) return tr("Type a name without any of these characters: / \\ : * ? \" < > |");
    if (!replace && processGroups().contains(name, Qt::CaseInsensitive)) return tr("There is already a group with this name.");
    if (!QDir().mkpath(groupFolder())) return tr("The folder for process groups cannot be made: %1").arg(groupFolder());
    return writeProcesses(groupFolder() + "/" + name + ".ncamproc");
}
QString MainWindow::insertGroup(const QString& name, int tile) {
    commitForms();
    Document d;
    if (const QString e = d.load(groupFolder() + "/" + name + ".ncamproc"); !e.isEmpty()) return e;
    std::vector<ProcessTile> list = d.state().processes;
    if (list.empty()) return tr("The group is empty.");
    const int count = static_cast<int>(list.size());
    int next = tile + count;
    std::vector<int> moved; // the processes in the way go down; what lies after a gap can stay
    for (const ProcessTile& p : doc_.state().processes) { moved.push_back(p.tile >= tile ? std::max(p.tile, next) : p.tile); if (p.tile >= tile) next = moved.back() + 1; }
    if (tile < 1 || tile + count - 1 > 99 || (!moved.empty() && moved.back() > 99)) return tr("There is no room for the group in the process list.");
    std::set<int> tiles;
    std::vector<NewNumber> changed;
    doc_.edit(name, [&](State& s) {
        for (std::size_t i = 0; i < s.processes.size(); ++i) s.processes[i].tile = moved[i];
        ToolsAlong tool(s, d.state().tools);
        for (int i = 0; i < count; ++i) { ProcessTile& p = list[static_cast<std::size_t>(i)]; p.tile = tile + i; tiles.insert(tile + i); settleAim(s, p.op); addProcess(s, tool, p); }
        changed = tool.changed;
    });
    processes_->select(tiles);
    tellNumbers(changed);
    return {};
}
// A tool that came with another T number than it has in its file. It is said on its tile too, until it is opened.
void MainWindow::tellNumbers(const std::vector<NewNumber>& changed) {
    if (changed.empty()) return;
    for (const NewNumber& n : changed) renumbered_[{n.to, n.suffix}] = n;
    refreshTiles();
    statusBar()->showMessage(numbersText(changed), 30000);
}
void MainWindow::groupMenu(const QString& name, int tile, QPoint at) {
    QMenu m;
    const auto again = [this, tile] { if (new_->isVisible()) newProcess(tile); };
    const QString file = groupFolder() + "/" + name + ".ncamproc";
    m.addAction(tr("Replace with the process list"), this, [=, this] { error(saveGroup(name, true)); again(); })->setEnabled(std::ranges::any_of(doc_.state().processes, &ProcessTile::hasProcess));
    m.addAction(tr("Rename…"), this, [=, this] {
        ask(tr("Rename the process group"), {{Field::Text, "name", tr("Name"), 0, {}, name}}, [=, this](const Input& in) {
            const QString to = in.text("name").trimmed();
            if (to == name) return QString();
            if (to.isEmpty() || to.startsWith('.') || to.endsWith('.') || to.contains(QRegularExpression(R"([/\\:*?"<>|])")) || !QFile::rename(file, groupFolder() + "/" + to + ".ncamproc")) return tr("The group cannot have this name.");
            QMetaObject::invokeMethod(this, again, Qt::QueuedConnection);
            return QString();
        });
    });
    m.addAction(tr("Delete"), this, [=, this] {
        if (QMessageBox::question(this, "NordCAM", tr("Delete the process group \"%1\"?").arg(name)) != QMessageBox::Yes) return;
        if (!QFile::moveToTrash(file)) error(tr("The group could not be deleted."));
        again();
    });
    m.exec(at);
}

// ---- What the processes are applied to -------------------------------------------------------
bool MainWindow::Cut::same(const Cut& o) const {
    // A shape is the same whichever of its lines was clicked first.
    if (outline || o.outline) return outline && o.outline && outline->line == o.outline->line;
    return std::ranges::is_permutation(features, o.features) && model == o.model && std::ranges::equal(faces, o.faces, [](const TopoDS_Shape& a, const TopoDS_Shape& b) { return a.IsSame(b); });
}
std::vector<MainWindow::Cut> MainWindow::cuts() const {
    const State& s = doc_.state();
    const auto sel = viewer_->selection();
    std::vector<Cut> out;
    for (int id : sel.geometry) {
        const Element* e = s.sketch.find(id);
        if (!e) continue;
        if (!e->feature()) id = e->links[0];
        if (!id || std::ranges::any_of(out, [id](const Cut& c) { return std::ranges::find(c.features, id) != c.features.end(); })) continue;
        if (auto f = s.sketch.connected(id).features; !f.empty()) out.push_back({std::move(f), 0, {}});
    }
    if (sel.geometry.empty() && sel.bodies.size() == 1 && std::ranges::none_of(std::array{false, true}, [&](bool k) { return s.work(k).stockFrom == Source::Model && s.work(k).stockId == sel.bodies[0]; })) {
        Cut c;
        c.model = sel.bodies[0];
        for (const TopoDS_Shape& p : sel.shapes) if (p.ShapeType() >= TopAbs_FACE) c.faces.push_back(p);
        out.push_back(std::move(c));
    }
    return out;
}
cad::Result<std::vector<MainWindow::Cut>> MainWindow::millCuts(const Operation& process) const {
    const State& s = doc_.state();
    const auto sel = viewer_->selection();
    std::vector<Cut> out;
    for (Cut& c : cuts()) if (!c.features.empty()) out.push_back(std::move(c));
    const auto lock = lockOf(process);
    if (sel.empty()) {
        if (lock) for (const Cut& c : reopened_) if (c.outline && !liesIn(*lock, *c.outline)) return std::unexpected("The shape lies in another plane than the one the operation is locked to.");
        return reopened_;
    }
    if (!out.empty() || sel.shapes.empty()) return out;
    const bool second = !sel.bodies.empty() && s.shapeAtSecond({}, sel.bodies[0]);
    auto lines = millOutlines(s, sel.shapes, second ? Side::Sub : process.side, lock);
    if (!lines) return std::unexpected(lines.error());
    if (const Body* b = lock && !sel.bodies.empty() ? s.body(sel.bodies[0]) : nullptr) for (MillOutline& m : *lines) besideTheWall(s, b->shape, second ? Side::Sub : process.side, m);
    for (MillOutline& m : *lines) { Cut c; c.model = c.on = sel.bodies.empty() ? 0 : sel.bodies[0]; c.outline = std::move(m); out.push_back(std::move(c)); }
    return out;
}
void MainWindow::findWalls(std::vector<Cut>& cuts, Side side) const {
    const State& s = doc_.state();
    std::set<Uid> models;
    for (const Cut& c : cuts) if (c.outline && c.on) models.insert(c.on);
    for (const Uid id : models) {
        const Body* b = s.body(id);
        if (!b) continue;
        std::vector<MillOutline> lines;
        std::vector<Cut*> of;
        for (Cut& c : cuts) if (c.outline && c.on == id) { lines.push_back(*c.outline); of.push_back(&c); }
        const auto walls = wallsAt(s, b->shape, b->second ? Side::Sub : side, lines);
        for (std::size_t i = 0; i < of.size(); ++i) of[i]->wall = walls[i];
    }
}
cad::Result<MainWindow::Marked> MainWindow::markMill(const State& s, const Cut& cut, const Operation& process) const {
    const bool second = s.shapeAtSecond(cut.features, cut.model);
    const Side side = second ? Side::Sub : process.side;
    auto o = cut.outline ? cad::Result<MillOutline>(*cut.outline) : millOutline(s, cut.features, side, lockOf(process));
    if (!o) return std::unexpected(o.error());
    Marked m{cut, side, o->line, {}, second, millPlane(s, side, *o), o->plane == MillPlane::Around};
    const bool closed = isClosed(m.line, 1e-3);
    if (const auto& was = marked_[4]; was && was->side == m.side && was->cut.same(cut)) {
        const bool all = wholeWay(was->line, was->at);
        const Point a = nearest(m.line, was->at.a).p;
        m.at = {a, all ? a : nearest(m.line, was->at.b).p, was->at.beyondA, was->at.beyondB};
    } else if (!closed) m.at = {m.line.front().a, m.line.back().b, 0, 0};
    else { // in the middle of the longest line, where the mark of the entry is easiest to get away
        const Segment* best = &m.line[0];
        for (const Segment& g : m.line) if (!g.center && (best->center || distance(g.a, g.b) > distance(best->a, best->b) + 1e-6)) best = &g;
        m.at.a = m.at.b = best->center ? best->a : lerp(best->a, best->b, 0.5);
    }
    if (closed) { const bool all = wholeWay(m.line, m.at); m.line = startingAt(m.line, m.at.a); m.at.a = m.line.front().a; if (all) m.at.b = m.at.a; }
    return m;
}
cad::Result<MainWindow::Marked> MainWindow::mark(const State& s, const Cut& cut, const Operation& process) const {
    if (followsShape(process.process)) return markMill(s, cut, process);
    Operation o = process;
    o.features = cut.features;
    o.model = cut.model;
    const bool second = s.shapeAtSecond(cut.features, cut.model);
    if (second) o.side = Side::Sub; // what is drawn there is cut there
    auto line = cuttingProfile(s, o);
    if (!line) return std::unexpected(line.error());
    if (line->empty()) return std::unexpected("Select the shape to machine.");
    Marked m{cut, o.side, std::move(*line), {}, second};
    m.round = goesRound(s, o);
    if (const auto& was = marked_[markedSlot(s, o)]; was && was->own && was->side == m.side && was->cut.same(cut)) {
        m.own = true;
        m.at = markersOn(m.line, was->at);
        m.at.a = nearest(m.line, m.at.a).p;
        m.at.b = nearest(m.line, m.at.b).p;
        return m;
    }
    const bool grooving = o.process == Process::Groove || (process.toolId >= 0 && process.toolId < static_cast<int>(s.tools.size()) && s.tools[static_cast<std::size_t>(process.toolId)].groove());
    m.at = defaultMarkers(m.line, o.approach, o.approach == Approach::Face ? faceGroove(s.tools, o) : grooving, m.round);
    // Picked faces set the markers. Facing only looks at flat ones, and else takes the front face.
    bool asked = false;
    std::optional<OnProfile> first, last;
    const auto place = [](const OnProfile& p) { return static_cast<double>(p.segment) + p.t; };
    for (const TopoDS_Shape& f : cut.faces) {
        const cad::Touched t = cad::touched(f);
        if (o.approach == Approach::Face && !t.flat && !faceGroove(s.tools, o)) continue;
        asked = true;
        for (Point p : t.points) {
            if (o.side == Side::Sub) p.z = -(p.z + s.turnLength(second));
            const OnProfile on = nearest(m.line, p);
            if (distance(on.p, p) > 0.05) continue;
            if (!first || place(on) < place(*first)) first = on;
            if (!last || place(on) > place(*last)) last = on;
        }
    }
    if (asked) {
        if (!first || distance(first->p, last->p) < 1e-3) return std::unexpected(o.approach == Approach::Inside ? "The picked faces are not in the hole that an inside tool turns." : "The picked faces are not on the outside that an outside tool turns.");
        m.at = {first->p, last->p, 0, 0};
    }
    return m;
}
void MainWindow::setMarked(std::size_t which, const Markers& at) {
    auto& m = marked_[which];
    if (!m) return;
    markersMoved_ = true;
    if (which == 4 && isClosed(m->line, 1e-3)) { m->at = at; m->line = startingAt(m->line, at.a); return; } // the end can be anywhere round it
    m->at = inOrder(m->line, at);
    m->own = true; // until then each process has its own first markers: a groove in a hole is looked for further in than roughing goes
    // Outside and inside follow the same open line, but not the same part of one that goes round the material.
    if (which < 2 && !m->round) marked_[1 - which] = *m;
}
// The end of the line where the start or the end of the cut is. Turned around, the cut starts at the end of the line.
bool MainWindow::markerAtEnd(bool end) const { return end != shownReverse_; }
void MainWindow::placeMarker(bool end, Point at) {
    if (!shown_) return;
    Markers m = marked_[shownSlot_]->at;
    if (shownSlot_ != 4) {
        setMarked(shownSlot_, nc::placeMarker(marked_[shownSlot_]->line, m, end, at));
        updateMarkers();
        return;
    }
    if (end == shownReverse_ && wholeWay(marked_[4]->line, m)) m.a = m.b = at; // the start of the cut: still all the way round
    (end ? m.b : m.a) = at;
    (end ? m.beyondB : m.beyondA) = 0;
    setMarked(shownSlot_, m);
    updateMarkers();
}
QString MainWindow::moveMarker(bool end, double number) {
    if (!shown_) return tr("Select the shape to machine first.");
    const Marked& now = *marked_[shownSlot_];
    const auto m = nc::moveMarker(now.line, now.at, end, number);
    if (!m) return coreText(m.error());
    setMarked(shownSlot_, *m);
    updateMarkers();
    return {};
}
void MainWindow::askMarker(bool end) {
    if (!shown_) return;
    const Marked& now = *marked_[shownSlot_];
    const bool there = markerAtEnd(end);
    geometry_->openForm({end ? tr("Move the end point to") : tr("Move the start point to"), {}, false, {{Field::Number, "past", tr("Past the end of the line"), markerNumber(now.line, now.at, there)}},
        [this, there](const Input& in) { return moveMarker(there, in["past"]); }, tr("A positive number continues the line or arc past its end. A negative number stops before the end. 0 is the end itself."), false});
}
void MainWindow::moveWay(bool out, int index, Point from, Point to) {
    commitForms();
    const ProcessTile* p = markerProcess();
    // The form can have taken away a point before this one, and has fewer decimals.
    const auto all = !p ? std::vector<Point>{} : out ? p->op.wayOut.points : p->op.wayIn.points;
    const auto same = [&](Point q) { return distance(q, from) < 2e-3; };
    if (index >= static_cast<int>(all.size()) || !same(all[static_cast<std::size_t>(index)])) index = static_cast<int>(std::ranges::find_if(all, same) - all.begin());
    if (index == static_cast<int>(all.size())) { showWays(); return; }
    const int open = process_.palette->isVisible() && process_.tile == p->tile ? p->tile : 0;
    doc_.edit(out ? tr("Way out") : tr("Way in"), [&, tile = p->tile](State& n) {
        for (ProcessTile& t : n.processes) if (auto& points = (out ? t.op.wayOut : t.op.wayIn).points; t.tile == tile && index < static_cast<int>(points.size())) points[static_cast<std::size_t>(index)] = to;
    });
    statusBar()->showMessage(tr("X %1, Z %2. Press Redo to use the point.").arg((doc_.state().setup.diameters ? "⌀" : "R") + len(to.x * (doc_.state().setup.diameters ? 2 : 1)), len(to.z)), 8000);
    if (open) openProcess(open); // the form that was open shows the new place
}
void MainWindow::showWays() {
    const State& s = doc_.state();
    const ProcessTile* p = markerProcess();
    std::array<std::vector<Point>, 2> ways;
    if (p && choosesWay(p->op.process)) for (const bool out : {false, true}) if (const Way& w = out ? p->op.wayOut : p->op.wayIn; w.kind == WayKind::Points) ways[out] = w.points;
    viewer_->setWays(ways, waySide_ == Side::Sub, s.secondZ);
}
// The way that the toolpath of the process in the form has now.
std::array<std::vector<Point>, 2> MainWindow::waysNow() const {
    const State& s = doc_.state();
    const int i = processAt(process_.tile);
    if (waiting_ || i < 0 || !madeFrom_) return {};
    const Operation& o = s.processes[static_cast<std::size_t>(i)].op;
    std::optional<std::size_t> from;
    for (std::size_t k = 0; k < std::min(s.operations.size(), results_.size()); ++k) {
        const Operation& made = s.operations[k];
        if (made.step != o.step) continue; // another process can be of the same kind
        if (madeThese(made) && made.process == o.process && made.approach == o.approach && (!from || made.tile == madeFrom_->tile)) from = k;
    }
    if (!from) return {};
    auto ways = waysOf(results_[*from].path);
    for (auto& w : ways) for (Point& p : w) p = {std::round(p.z * 1000) / 1000, std::round(p.x * 1000) / 1000};
    return ways;
}
void MainWindow::turnDirection() {
    if (!shown_) return;
    commitForms();
    const ProcessTile* p = shown_ ? markerProcess() : nullptr;
    if (!p) return;
    doc_.edit(tr("Direction of the cut"), [tile = p->tile](State& n) { for (ProcessTile& t : n.processes) if (t.tile == tile) { if (followsShape(t.op.process) && !t.op.onLine) t.op.mill.climb = !t.op.mill.climb; else t.op.reverse = t.op.grooveReverse = !backwards(n.tools, t.op); } });
}
void MainWindow::chooseOffset(Offset o) {
    if (!shown_) return;
    commitForms();
    if (!shown_) return;
    if (shownSlot_ == 4) {
        const ProcessTile* p = markerProcess();
        if (p) doc_.edit(tr("Side of the shape"), [&](State& n) { for (ProcessTile& t : n.processes) if (t.tile == p->tile) { t.op.onLine = o == Offset::On; t.op.within = o == Offset::Inner; } });
        return;
    }
    const Approach was = *shown_, now = was == Approach::Face ? was : o == Offset::Inner ? Approach::Inside : o == Offset::Outer ? Approach::Outside : was;
    const ProcessTile* p = markerProcess();
    if (!p) return;
    const int tile = p->tile;
    const auto within = [&](const Operation& op) { return was == Approach::Face && op.within; };
    if (o == Offset::On ? p->op.onLine : now == was && !p->op.onLine && within(p->op) == (was == Approach::Face && o == Offset::Inner)) return;
    bool missing = false;
    doc_.edit(tr("Side of the shape"), [&](State& n) {
        for (ProcessTile& t : n.processes) {
            if (!t.hasProcess || !cutsShape(t.op.process) || t.op.approach != was) continue;
            if (t.tile == tile) { t.op.onLine = o == Offset::On; t.op.within = was == Approach::Face && o == Offset::Inner; }
            if (now == was) continue;
            t.op.approach = now; // the processes for this shape change side together
            const bool in = now == Approach::Inside;
            if (!t.hasTool || n.tools[static_cast<std::size_t>(t.op.toolId)].inside() == in) continue;
            const bool groove = n.tools[static_cast<std::size_t>(t.op.toolId)].groove();
            int best = -1;
            for (int i = 0; i < static_cast<int>(n.tools.size()); ++i) {
                const Tool& k = n.tools[static_cast<std::size_t>(i)];
                if (k.inside() == in && k.groove() == groove && !k.facing() && toolFits(t.op.process, k) && (best < 0 || k.tile < n.tools[static_cast<std::size_t>(best)].tile)) best = i;
            }
            t.hasTool = best >= 0;
            if (best >= 0) t.op.toolId = best; else missing = true;
        }
    });
    if (missing) statusBar()->showMessage(now == Approach::Inside ? tr("This side needs an inside tool, and there is none in the tool list.") : tr("This side needs an outside tool, and there is none in the tool list."), 10000);
}
// The process whose markers are shown: the selected one, else the first that cuts a shape.
const ProcessTile* MainWindow::markerProcess() const {
    const ProcessTile* p = nullptr;
    for (const ProcessTile& t : doc_.state().processes) if (t.hasProcess && (cutsShape(t.op.process) || followsShape(t.op.process) || t.op.process == Process::Thread) && (!p || processes_->selection().contains(t.tile))) p = &t;
    return p;
}
void MainWindow::followProcess() {
    const ProcessTile* p = nullptr;
    for (const ProcessTile& t : doc_.state().processes) if (t.hasProcess && (!p || processes_->selection().contains(t.tile))) p = &t;
    const Process k = p ? p->op.process : Process::Code;
    const bool faces = p && (cutsShape(k) || k == Process::Thread || onModel(p->op));
    viewer_->setPickFor(!p ? PickFor::Anything : atPlaces(k) ? PickFor::Holes : faces ? PickFor::Faces : followsShape(k) || clearsArea(k) ? PickFor::Outlines : PickFor::Anything);
}
// What the shape between the markers gives an operation that is made of it now.
std::optional<ShapeFacts> MainWindow::shapeFacts(const Operation& of) const {
    const State& s = doc_.state();
    if (of.process == Process::CutOff) { // the back of the finished part
        const auto b = bounds(s.part);
        return b && of.side == Side::Main ? std::optional(ShapeFacts{{{}, b->zMin, {}, {}}, {}, s.setup.stockDiameter / 2}) : std::nullopt;
    }
    if (!shown_ || shownSlot_ == 4 || !marked_[shownSlot_] || (!cutsShape(of.process) && of.process != Process::Thread)) return {};
    const Marked& m = *marked_[shownSlot_];
    Operation o = of;
    o.features = m.cut.features;
    o.model = m.cut.model;
    o.side = m.side;
    if (o.approach != *shown_ || markedSlot(s, o) != shownSlot_) return {};
    std::tie(o.markerA, o.markerB, o.beyondA, o.beyondB) = std::tie(m.at.a, m.at.b, m.at.beyondA, m.at.beyondB);
    if (cutsShape(o.process)) {
        double widest = 0;
        for (const Point& p : toPolyline(markedLine(m.line, m.at), 0.05)) widest = std::max(widest, p.x);
        if (o.process != Process::Contour && o.approach != Approach::Inside) widest = std::max(widest, s.setup.stockDiameter / 2); // it starts on the stock
        return ShapeFacts{markerLimits(m.line, o, faceGroove(s.tools, o), m.round), {}, widest};
    }
    const auto b = threadSpan(markedLine(m.line, m.at), o);
    if (!b) return {};
    return ShapeFacts{{b->zMax, b->zMin, {}, {}}, 2 * (o.approach == Approach::Inside ? b->xMin : b->xMax)};
}
// The milling operation that the selection gives now. Its heights come from the shape and the stock.
std::optional<Operation> MainWindow::madeNow(const Operation& of) const {
    const State& s = doc_.state();
    if (onModel(of) || loading_) return {};
    for (const Uid b : viewer_->selection().bodies) if (const Body* body = s.body(b); !body || cad::corners(body->shape) > 1500) return {}; // it takes a while, so only Do It does it
    if (clearsArea(of.process)) { const auto all = roughOperations(s, of); return all && !all->empty() ? std::optional(all->front()) : std::nullopt; }
    if (!followsShape(of.process)) return {};
    const auto cuts = millCuts(of);
    if (!cuts || cuts->empty() || cuts->size() > 40) return {};
    std::optional<Operation> made;
    for (const Cut& c : *cuts) {
        Operation o = of;
        o.features = c.features;
        o.model = 0;
        o.mill.outline.clear();
        if (const auto& l = c.outline) { o.mill.outline = l->line; o.mill.plane = l->plane; o.mill.tilt = l->tilt; o.mill.shapeAngle = l->angle; o.mill.shapeHeight = l->height; o.mill.onCylinder = l->rolled; }
        if (!refreshMill(s, o).empty()) return {};
        if (made && (std::abs(made->depth - o.depth) > 1e-6 || std::abs(made->mill.top - o.mill.top) > 1e-6)) return {}; // they get a depth each
        if (!made) made = std::move(o);
    }
    return made;
}
// The markers show while a process is waiting and one shape or model is selected.
void MainWindow::updateMarkers() {
    if (loading_) return;
    showMarkers();
    if (process_.palette->isVisible() && !otherInProcess()) process_.sheet.again(); // the limits and the depth that it shows
}
void MainWindow::showMarkers() {
    followProcess();
    const State& s = doc_.state();
    const ProcessTile* p = markerProcess();
    shown_.reset();
    const bool milled = p && followsShape(p->op.process);
    auto all = !p ? std::vector<Cut>{} : milled ? millCuts(p->op).value_or(std::vector<Cut>{}) : cuts();
    // A very detailed model is not calculated for a click, only by Do It.
    const auto ready = [&](const Cut& c) { const TopoDS_Shape& b = s.body(c.model)->shape; return turnedModelReady(b) || cad::corners(b) < 1500; };
    if (all.size() == 1 && (milled || !all[0].model || ready(all[0]))) {
        const Wait wait;
        if (const Body* b = milled ? s.body(all[0].on) : nullptr; b && cad::corners(b->shape) < 1500) findWalls(all, p->op.side);
        if (auto m = mark(s, all[0], p->op)) {
            shown_ = p->op.approach;
            shownSlot_ = markedSlot(s, p->op);
            marked_[shownSlot_] = std::move(*m);
        } else if (all[0].model) statusBar()->showMessage(coreText(m.error()), 8000);
    }
    showChanged();
    // A shape that is drawn at the second spindle is cut there, whatever the process says.
    waySide_ = !p ? Side::Main : shown_ ? marked_[shownSlot_]->side : std::ranges::any_of(all, [&](const Cut& c) { return s.shapeAtSecond(c.features, c.model); }) ? Side::Sub : p->op.side;
    showWays();
    if (!shown_) { viewer_->setMarkers({}, {}, false, 0); return; }
    const Marked& m = *marked_[shownSlot_];
    OffsetChoice offset;
    if (!milled) offset.turning = *shown_;
    if (cutsShape(p->op.process)) { // an open line can be cut from both sides; a model or a closed shape is solid behind its surface
        const bool in = *shown_ == Approach::Inside, both = *shown_ == Approach::Face ? !m.cut.model : !m.round;
        if (!in || both) offset.can.push_back(Offset::Outer);
        offset.can.push_back(Offset::On);
        if (in || both) offset.can.push_back(Offset::Inner);
        offset.now = p->op.onLine ? Offset::On : in || (*shown_ == Approach::Face && p->op.within) ? Offset::Inner : Offset::Outer;
    }
    offset.turns = cutsShape(p->op.process) || milled;
    offset.reverse = offset.turns && backwards(s.tools, p->op);
    if (milled) {
        Operation o = p->op;
        offset.can = {Offset::Outer, Offset::On, Offset::Inner};
        if (m.cut.wall && m.cut.wall->rises) { // there is room on one side only
            o.within = m.cut.wall->inside;
            offset.can = o.within ? std::vector{Offset::On, Offset::Inner} : std::vector{Offset::Outer, Offset::On};
        }
        offset.now = o.onLine ? Offset::On : o.within ? Offset::Inner : Offset::Outer;
        offset.reverse = o.onLine ? o.reverse : p->hasTool && runsBackwards(o, s.tools[static_cast<std::size_t>(p->op.toolId)]);
    }
    shownReverse_ = offset.reverse;
    viewer_->setMarkers(m.line, m.at, m.side == Side::Sub, s.turnLength(m.second), offset, m.plane);
}
void MainWindow::resetMarkers() {
    if (!shown_) return;
    markersMoved_ = true;
    if (shownSlot_ < 2 && !marked_[shownSlot_]->round) marked_[1 - shownSlot_].reset();
    marked_[shownSlot_].reset();
    updateMarkers();
}
// Everything that is selected in one plane is one operation. A shape inside another is an island.
std::expected<std::vector<Operation>, std::string> MainWindow::roughOperations(const State& s, const Operation& process) const {
    Operation base = process;
    base.link = base.step = base.model = 0;
    base.features.clear();
    base.shape.clear();
    base.shapeArcs.clear();
    base.line.clear();
    base.mill.shapes.clear();
    base.mill.open.clear();
    const auto cuts = millCuts(process);
    if (!cuts) return std::unexpected(cuts.error());
    if (cuts->empty()) {
        if (base.mill.area != RoughArea::Face || !viewer_->selection().empty()) return std::unexpected("Select closed shapes: connected geometry, or faces and edges on a model.");
        if (base.mill.ownAim && base.mill.aimPlane != MillPlane::Front) return std::unexpected("Select the shape or the face to clear down to. Only the front can be faced with nothing selected.");
        base.mill.plane = MillPlane::Front;
        base.mill.onCylinder = false;
        base.mill.shapeAngle = base.mill.shapeHeight = 0;
        refreshArea(s, base);
        return std::vector{base};
    }
    struct Group { std::vector<MillOutline> shapes; std::vector<int> features; Side side; const Body* body{nullptr}; };
    std::vector<Group> groups;
    for (const Cut& c : *cuts) {
        const Side side = s.shapeAtSecond(c.features, c.model) ? Side::Sub : process.side;
        auto o = c.outline ? cad::Result<MillOutline>(*c.outline) : millOutline(s, {c.features.front()}, side, lockOf(process));
        if (!o) return std::unexpected(o.error());
        if (!isClosed(o->line, 1e-3)) return std::unexpected("The shape has to be closed to clear an area.");
        auto g = std::ranges::find_if(groups, [&](const Group& k) { return k.side == side && samePlane(k.shapes[0], *o) && k.features.empty() == c.features.empty(); });
        if (g == groups.end()) g = groups.insert(groups.end(), Group{{}, {}, side});
        g->features.insert(g->features.end(), c.features.begin(), c.features.end());
        const Body* b = c.model && c.outline ? s.body(c.model) : nullptr; // a shape that came back with an operation has its open sides
        if (b) {
            const bool hole = std::ranges::any_of(g->shapes, [&](const MillOutline& k) { return strictlyInside({toPolyline(k.line, 0.02)}, o->line[0].a); });
            if (base.mill.area != RoughArea::Outside) findOpenSides(s, b->shape, side, hole, *o); // around a shape, all of it stands
            g->body = b;
        }
        g->shapes.push_back(std::move(*o));
    }
    std::vector<Operation> out;
    for (Group& g : groups) {
        if (g.body && base.mill.area != RoughArea::Outside) withoutHoles(s, *g.body, g.side, g.shapes);
        Operation o = base;
        o.side = g.side;
        o.features = g.features;
        if (g.features.empty()) setArea(o, g.shapes);
        if (const auto e = refreshArea(s, o); !e.empty()) return std::unexpected(e);
        out.push_back(std::move(o));
    }
    return out;
}
// The selected models, or else the finished part, or the only model that is seen.
std::vector<Uid> MainWindow::milledModels(const State& s, Side side) const {
    std::vector<Uid> models = viewer_->selection().bodies;
    if (!models.empty()) return models;
    if (const Work& w = s.work(side == Side::Sub); w.partFrom == Source::Model && s.body(w.partId)) return {w.partId};
    for (const Body& b : s.bodies) if (b.visible) models.push_back(b.uid);
    if (models.size() > 1) models.clear();
    return models;
}
// Milling on the selected models, or on the faces that are picked on them. Geometry and edges are the border around the work.
std::expected<std::vector<Operation>, std::string> MainWindow::surfaceOperations(const State& s, const Operation& process) const {
    Operation base = process;
    base.link = base.step = base.model = 0;
    base.features.clear();
    base.shape.clear();
    base.shapeArcs.clear();
    base.line.clear();
    Milling& m = base.mill;
    m.faces.clear();
    m.shapes.clear();
    m.open.clear();
    m.faceCount = 0;
    m.turning = m.onCylinder = false;
    m.shapeHeight = 0;
    const auto sel = viewer_->selection();
    if (sel.empty() && reopenedSurface_) {
        const Operation& was = *reopenedSurface_;
        base.model = was.model;
        base.side = was.side;
        base.features = was.features;
        m.faces = was.mill.faces; m.faceCount = was.mill.faceCount; m.shapes = was.mill.shapes;
        if (const auto lock = lockOf(base); lock && !m.shapes.empty() && base.features.empty() && !liesIn(*lock, {{}, was.mill.plane, was.mill.shapeAngle, 0, {}, was.mill.tilt})) return std::unexpected("The shape lies in another plane than the one the operation is locked to.");
        if (!m.ownAim || !m.shapes.empty()) { m.plane = was.mill.plane; m.tilt = was.mill.tilt; m.shapeAngle = was.mill.shapeAngle; m.shapeHeight = was.mill.shapeHeight; }
        if (const auto e = refreshSurface(s, base); !e.empty()) return std::unexpected(e);
        return std::vector{base};
    }
    if (sel.empty() && !process.mill.faces.empty()) return std::unexpected("This was made on faces that are no longer selected. Select the faces, or the whole model.");
    const std::vector<Uid> models = milledModels(s, process.side);
    if (models.empty()) return std::unexpected("Select a model, or the faces on it that are to be milled.");
    std::vector<TopoDS_Shape> faces, edges;
    for (const TopoDS_Shape& p : sel.shapes) if (p.ShapeType() == TopAbs_FACE) faces.push_back(p); else if (p.ShapeType() == TopAbs_EDGE) edges.push_back(p);
    for (const Cut& c : cuts()) base.features.insert(base.features.end(), c.features.begin(), c.features.end());
    if (!base.features.empty() && !edges.empty()) return std::unexpected("Select either geometry or edges as the border around the work, not both.");
    std::vector<Operation> out;
    for (const Uid uid : models) {
        const Body* b = s.body(uid);
        if (!b) continue;
        Operation o = base;
        o.model = uid;
        if (b->second) o.side = Side::Sub;
        o.mill.faces = cad::faceNumbers(b->shape, faces);
        if (!faces.empty() && o.mill.faces.empty()) continue; // they are on another model
        const auto mesh = milledModel(s, *b, o.side);
        if (!mesh) return std::unexpected("The model could not be made into triangles.");
        o.mill.faceCount = mesh->faceCount;
        if (!edges.empty()) {
            const auto border = millOutlines(s, edges, o.side, lockOf(o));
            if (!border) return std::unexpected(border.error());
            for (const MillOutline& k : *border) if (!isClosed(k.line, 1e-3)) return std::unexpected("The shape around the work has to be closed.");
            setArea(o, *border);
        } else if (const auto e = refreshSurface(s, o); !e.empty()) return std::unexpected(e);
        if (o.mill.onCylinder) return std::unexpected("The shape around the work has to be flat.");
        if (o.mill.shapes.empty() && !o.mill.ownAim) { const Aim a = aimAt(*mesh, o.mill.faces, machine_); o.mill.plane = a.plane; o.mill.shapeAngle = a.angle; }
        out.push_back(std::move(o));
    }
    if (out.empty()) return std::unexpected("Select a model, or the faces on it that are to be milled.");
    return out;
}
bool MainWindow::doIt(bool redo) {
    commitForms();
    updateMarkers();
    { // what takes time is read first, before anything here depends on how the document is
        std::vector<Uid> turning;
        std::vector<std::pair<Uid, Side>> milling;
        for (const ProcessTile& p : doc_.state().processes) {
            if (!p.hasProcess || !p.hasTool) continue;
            if (cutsShape(p.op.process) || p.op.process == Process::Thread) { if (turning.empty()) for (const Cut& c : cuts()) if (c.model) turning.push_back(c.model); }
            else if (onModel(p.op)) for (const Uid id : milledModels(doc_.state(), p.op.side)) if (const Body* b = doc_.state().body(id)) milling.emplace_back(id, b->second ? Side::Sub : p.op.side);
        }
        readModels(turning, milling);
    }
    State n = doc_.state();
    const auto works = [&](auto what) { return std::ranges::any_of(n.processes, [&](const ProcessTile& p) { return p.hasProcess && what(p.op.process); }); };
    const auto shapes = works([](Process p) { return cutsShape(p) || p == Process::Thread; }) || !works([](Process p) { return followsShape(p) || clearsArea(p) || followsModel(p); }) ? cuts() : std::vector<Cut>{};
    const auto sel = viewer_->selection();
    if (!sel.geometry.empty() && shapes.empty() && std::ranges::any_of(n.processes, [](const ProcessTile& p) { return p.hasProcess && cutsShape(p.op.process); })) { error(tr("Select a connected shape. Connect its features first.")); return false; }
    const Wait wait;
    auto back = qScopeGuard([this, was = marked_]() mutable { marked_ = std::move(was); }); // the markers stay where they were when nothing comes of it
    if (const bool k = shapes.size() == 1 && n.shapeAtSecond({}, shapes[0].model); shapes.size() == 1 && shapes[0].model && !(n.work(k).partFrom == Source::Model && n.work(k).partId == shapes[0].model)) {
        n.work(k).partFrom = Source::Model;
        n.work(k).partId = shapes[0].model;
        if (const auto e = n.refreshPart(k); !e.empty()) { error(e); return false; }
        // The second spindle measures from the back of the part, which may have moved.
        const double moved = doc_.state().setup.partLength - n.setup.partLength;
        for (auto& m : marked_) if (m && m->side == Side::Sub && !m->second) { m->at.a.z += moved; m->at.b.z += moved; }
    }
    // Work that is drawn at the second spindle is on its own, unless the part comes from the main spindle.
    const auto transfer = [](const Operation& o) { return o.process == Process::Transfer; };
    bool ownStock = false;
    if (!n.setup.second.on && n.second.stock.empty() && std::ranges::none_of(n.operations, transfer) && std::ranges::none_of(n.processes, transfer, &ProcessTile::op))
        for (const Cut& c : shapes) if (n.shapeAtSecond(c.features, c.model)) {
            Operation look;
            look.features = c.features;
            look.model = c.model;
            look.side = Side::Sub;
            const auto line = cuttingProfile(n, look);
            const auto box = line ? bounds({toPolyline(*line, 0.05)}) : std::nullopt;
            SecondStock& own = n.setup.second;
            if (!own.on) own = {true, n.setup.stockDiameter, 0, n.setup.faceAllowance, n.setup.backAllowance, n.second.part.empty() ? 0.1 : own.length, own.ownLength, n.setup.block};
            if (box) { own.diameter = std::max(own.diameter, std::ceil(2 * box->xMax)); if (n.second.part.empty()) own.length = std::max(own.length, -box->zMin); }
            ownStock = true;
        }
    std::vector<Operation> made;
    int link = 0;
    for (const Operation& o : n.operations) link = std::max(link, o.link);
    ++link;
    int step = 0;
    bool standing = false, footed = false, floored = false;
    std::size_t leftOut = 0;
    std::array<std::optional<std::vector<HoleGroup>>, 2> holes; // in the selection, seen from each spindle
    std::vector<Operation> all;
    for (const ProcessTile& p : n.processes) if (p.hasProcess && (p.hasTool || !usesTool(p.op.process))) all.push_back(p.op);
    QStringList drilled, others; // holes that are told about afterwards; what is done to them before and after only when it is all there is
    // What the shape of an operation was taken from: the faces that are milled first, and then the lines around the work.
    const auto fromModel = [&](Operation& o, std::vector<TopoDS_Shape> faces, bool lines) {
        if (lines) std::ranges::copy_if(sel.shapes, std::back_inserter(faces), [&](const TopoDS_Shape& p) { return !onModel(o) || p.ShapeType() == TopAbs_EDGE; });
        o.mill.from = n.partsOf(faces);
        o.mill.modelChanged = false;
    };
    for (const ProcessTile& p : n.processes) {
        if (!p.hasProcess || (!p.hasTool && usesTool(p.op.process))) continue;
        ++step;
        const bool milled = followsShape(p.op.process), follows = milled || cutsShape(p.op.process) || p.op.process == Process::Thread;
        std::vector<Cut> mine;
        const auto stands = [&](const Operation& o) { const auto lock = lockOf(o); return lock && standsInPlane(n, sel.shapes, !sel.bodies.empty() && n.shapeAtSecond({}, sel.bodies[0]) ? Side::Sub : o.side, *lock); };
        if (milled) {
            auto c = millCuts(p.op);
            if (!c) { error(c.error()); return false; }
            if (c->empty()) { error(tr("Select the shape to mill along: connected geometry, or faces and edges on a model.")); return false; }
            mine = std::move(*c);
            if (!p.op.onLine) {
                findWalls(mine, p.op.side);
                // Around a floor the holes in it are no walls, and are not followed down there.
                if (std::ranges::any_of(mine, [](const Cut& m) { return m.wall && m.wall->rises; })) leftOut += std::erase_if(mine, [](const Cut& m) { return m.wall && !m.wall->rises && m.wall->inside; });
                const Tool& t = n.tools[static_cast<std::size_t>(p.op.toolId)];
                const double off = t.diameter / 2 + p.op.finishStock;
                const auto inside = [&](const Cut& m) { return m.wall && m.wall->inside && (m.wall->rises || mine.size() > 1); };
                const auto tight = [&](const Cut& m) {
                    if (p.op.mill.chamfer > 0 || !inside(m)) return false;
                    Polyline l = toPolyline(m.outline->line, 0.01);
                    if (area({l}) < 0) std::ranges::reverse(l);
                    return area(grown({l}, -off)) < 1e-4;
                };
                if (!std::ranges::all_of(mine, tight)) leftOut += std::erase_if(mine, tight);
            }
        }
        if (clearsArea(p.op.process) || onModel(p.op)) {
            Operation what = p.op;
            // Faces that stand on the plane it is locked to have no outline to clear, but the model tells what to leave.
            if (!onModel(what) && stands(what)) {
                what.mill.area = RoughArea::Model;
                what.mill.height = MillTop::Auto;
                standing = true;
            }
            const auto areas = onModel(what) ? surfaceOperations(n, what) : roughOperations(n, what);
            if (!areas) { error(areas.error()); return false; }
            for (Operation o : *areas) {
                o.link = link;
                o.step = step;
                if (!sel.empty()) fromModel(o, onModel(o) ? cad::facesOf(n.body(o.model)->shape, o.mill.faces) : std::vector<TopoDS_Shape>{}, o.features.empty());
                else if (o.mill.faces.empty() && o.mill.shapes.empty()) { o.mill.from.clear(); o.mill.modelChanged = false; }
                made.push_back(std::move(o));
            }
            continue;
        }
        const std::vector<Cut>& todo = milled ? mine : shapes;
        if (cutsShape(p.op.process) && shapes.empty() && n.part.empty() && (p.op.side == Side::Main || n.second.part.empty())) { error(tr("Select the shape to machine, or choose a finished part first.")); return false; }
        const std::size_t first = made.size();
        // With several shapes the same tool does all of them before the next process.
        for (std::size_t k = 0; k < (follows ? std::max<std::size_t>(1, todo.size()) : 1); ++k) {
            Operation o = p.op;
            o.mayCutPart = false; // it is for one operation, and the form of a process does not show it
            o.link = link;
            o.step = step;
            o.part = 0;
            o.features.clear();
            o.model = 0;
            o.shape.clear();
            o.shapeArcs.clear();
            o.endByMarker = false;
            o.beyondA = o.beyondB = 0;
            o.line.clear();
            if (follows && !todo.empty()) {
                const auto m = mark(n, todo[k], o);
                if (!m) { error(m.error()); return false; }
                std::tie(o.markerA, o.markerB, o.beyondA, o.beyondB) = std::tie(m->at.a, m->at.b, m->at.beyondA, m->at.beyondB);
                o.side = m->side;
                o.features = todo[k].features;
                o.model = milled ? 0 : todo[k].model;
                if (milled) {
                    if (!sel.empty()) fromModel(o, {}, todo[k].outline.has_value());
                    if (todo[k].outline && o.mill.height == MillTop::Shape && stands(o)) { o.mill.height = MillTop::Auto; footed = true; } // the line is at the foot of the faces, so nothing is below it
                    if (const auto& wall = todo[k].wall; wall && !o.onLine) {
                        if (wall->rises || (wall->inside && todo.size() > 1)) { floored = floored || o.within != wall->inside; o.within = wall->inside; }
                        if (wall->rises && !sel.empty() && o.mill.height == MillTop::Shape) { o.mill.height = MillTop::Auto; floored = true; } // the line is the bottom
                    }
                    o.mill.outline.clear();
                    if (todo[k].outline) { o.mill.outline = todo[k].outline->line; o.mill.plane = todo[k].outline->plane; o.mill.tilt = todo[k].outline->tilt; o.mill.shapeAngle = todo[k].outline->angle; o.mill.onCylinder = todo[k].outline->rolled; o.mill.shapeHeight = todo[k].outline->height; }
                    if (const auto e = refreshMill(n, o); !e.empty()) { error(e); return false; }
                } else if (cutsShape(o.process)) {
                    if (const auto e = refreshShape(n, o); !e.empty()) { error(e); return false; }
                    const Limits l = markerLimits(m->line, o, faceGroove(n.tools, o), m->round);
                    // Limits typed in the process come before the markers.
                    if (!o.limits.zStart) o.limits.zStart = l.zStart;
                    o.endByMarker = !o.limits.zEnd;
                    if (!o.limits.zEnd) o.limits.zEnd = l.zEnd;
                    if (!o.limits.xMin) o.limits.xMin = l.xMin;
                    if (!o.limits.xMax) o.limits.xMax = l.xMax;
                } else if (const auto b = threadSpan(markedLine(m->line, m->at), o)) {
                    if (!o.limits.zStart) o.limits.zStart = b->zMax;
                    o.endByMarker = !o.limits.zEnd; // the thread then stops clear of a shoulder
                    if (!o.limits.zEnd) o.limits.zEnd = b->zMin;
                    if (o.threadFromShape) {
                        const double was = o.threadDiameter;
                        o.threadDiameter = 2 * (o.approach == Approach::Inside ? b->xMin : b->xMax);
                        // A speed that nobody has typed was worked out before the diameter was known.
                        if (const RpmLimit limit = limitOn(o.side); o.rpm == limit.held(clearRpm(o.cuttingSpeed, was))) o.rpm = limit.held(clearRpm(o.cuttingSpeed, o.threadDiameter));
                    }
                }
            }
            // Without places in the process, they are what is selected in the workspace.
            const bool threads = o.process == Process::MillThread;
            if (atPlaces(o.process)) followAim(n, o);
            if (threads && o.mill.threadOutside && o.mill.holes.empty() && sel.empty() && (!o.mill.ownAim || o.mill.aimPlane == MillPlane::Front)) { o.mill.holes = {{}}; if (o.mill.ownAim) o.mill.plane = MillPlane::Front; } // around the centre line
            if (atPlaces(o.process) && o.mill.holes.empty()) {
                auto& found = holes[o.side == Side::Sub ? 1 : 0];
                if (!found) {
                    auto those = holesFrom(n, sel.geometry, sel.shapes, sel.bodies, o.side);
                    if (!those) { error(those.error()); return false; }
                    found = std::move(*those);
                }
                auto groups = *found;
                if (const QString e = keepLocked(groups, lockOf(o)); !e.isEmpty()) { error(e); return false; }
                const bool deep = takesDepth(o, n.tools[static_cast<std::size_t>(o.toolId)]);
                const auto radius = bounds(n.stockSeen(o.side));
                const auto chosen = holesOf(o, all, groups, n.tools);
                if (chosen.empty()) { error(tr("The tool %1 is wider than the holes that are selected.").arg(QString::fromStdString(n.tools[static_cast<std::size_t>(o.toolId)].name))); return false; }
                for (const HoleGroup& g : chosen) {
                    Operation one = o;
                    one.mill.plane = g.plane; one.mill.tilt = g.tilt; one.mill.holes = g.holes; one.mill.typedPlaces = false;
                    one.mill.from = std::ranges::any_of(g.from, [](const ModelPart& q) { return q.model > 0; }) ? g.from : std::vector<ModelPart>{}; one.mill.modelChanged = false;
                    one.mill.top = g.plane == MillPlane::Around && g.top <= 0 && radius ? radius->xMax : g.top;
                    if (deep) setDepth(one, g);
                    if (const std::string e = lockProblem(one); !e.empty()) { error(e); return false; }
                    HoleGroup told = g;
                    if (!deep || !one.mill.depthOfHole) told.depth = 0;
                    if (QStringList& names = deep ? drilled : others; !names.contains(holeGroupName(told))) names << holeGroupName(told);
                    made.push_back(std::move(one));
                }
                continue;
            }
            if (atPlaces(o.process)) if (const std::string e = lockProblem(o); !e.empty()) { error(e); return false; }
            made.push_back(std::move(o));
        }
        // The last cut is an operation of its own, after a stop to measure. Several shapes have one stop.
        if (p.op.process == Process::Contour && p.op.measure && !p.op.onLine) stopToMeasure(made, first);
    }
    if (footed) statusBar()->showMessage(tr("The faces stand on the coordinate plane, so the contour is milled from the surface of the stock and down to their foot."), 12000);
    if (floored || leftOut) {
        QStringList say;
        if (floored) say << tr("The contour is milled on the free side of the wall, down to its foot.");
        if (leftOut) say << tr("Shapes left out, because they are holes in the floor or too small for the tool: %1.").arg(leftOut);
        statusBar()->showMessage(say.join(" "), 12000);
    }
    if (standing) statusBar()->showMessage(tr("The faces stand on the coordinate plane, so they are milled directly on the model, with the side of the tool."), 12000);
    if (drilled.isEmpty()) drilled = others;
    if (!drilled.isEmpty()) statusBar()->showMessage(tr("Holes: %1").arg(drilled.join("; ")), 12000);
    if (made.empty()) { error(tr("Put a tool and a machining function on the same place in the process list first.")); return false; }
    std::set<int> tiles;
    QStringList kept; // locked, and other numbers were asked for
    int after = 0;    // the next ones follow these
    if (redo) {
        const std::set<int> old = operations_->selection();
        if (std::ranges::none_of(n.operations, [&](const Operation& o) { return old.contains(o.tile); })) { error(tr("Select the operations to replace first.")); return false; }
        for (const int t : replaceOperations(n, old, made)) kept << QString::number(t);
    } else {
        int last = 0;
        for (const Operation& o : n.operations) last = std::max(last, o.tile);
        if (const int at = operations_->insertAt(); at > 0 && at <= last) {
            last = at - 1;
            after = at + static_cast<int>(made.size());
            int next = after; // tiles after a gap can stay
            for (Operation& o : n.operations) if (o.tile >= at) { o.tile = std::max(o.tile, next); next = o.tile + 1; }
        }
        for (Operation& o : made) o.tile = ++last;
    }
    const auto plain = [](Operation o) { o.tile = o.id = o.link = o.step = 0; o.simulationStop = o.mayCutPart = false; return o; };
    const bool twice = !redo && std::ranges::all_of(made, [&](const Operation& o) { return std::ranges::any_of(n.operations, [&](const Operation& p) { return plain(p) == plain(o); }); });
    for (Operation& o : made) { tiles.insert(o.tile); o.id = o.tile; n.operations.push_back(o); }
    for (int k = 0; ProcessTile& p : n.processes) p.op.step = p.hasProcess && (p.hasTool || !usesTool(p.op.process)) ? ++k : 0; // it knows its own operations, also when it is moved
    n.sortOperations();
    back.dismiss();
    doc_.edit(redo ? tr("Redo") : tr("Do It"), [&](State& s) { s = std::move(n); });
    if (after) operations_->setInsertAt(after);
    operations_->select(tiles);
    remember(link, *tiles.begin(), {});
    if (twice) {
        QStringList now;
        for (const int t : tiles) now << QString::number(t);
        statusBar()->showMessage(tr("The same operations were there already. They are made once more, as %1. Ctrl+Z takes it back.").arg(now.join(", ")), 12000);
    }
    if (!kept.empty()) statusBar()->showMessage(tr("Locked, and keeps its speed, feed, coolant and comment: %1").arg(kept.join(", ")), 12000);
    if (ownStock) statusBar()->showMessage(tr("The second spindle got a stock of its own. Its measures are in document control."), 12000);
    return true;
}
void MainWindow::clearProcesses() {
    commitForms();
    if (doc_.state().processes.empty()) return;
    doc_.edit(tr("Clear the process list"), [](State& s) { s.processes.clear(); });
    operations_->select({});
}
// A process for the corners and the narrow places that an operation leaves, with the next smaller tool there is.
void MainWindow::restAfter(int tile) {
    const int i = operationAt(tile);
    if (i < 0) return;
    const Operation o = doc_.state().operations[static_cast<std::size_t>(i)];
    const Tool& was = doc_.state().tools[static_cast<std::size_t>(o.toolId)];
    int best = -1;
    const auto good = [&](double d) { return d <= 0.61 * was.largest(); }; // not much smaller is not worth a tool change
    const auto& tools = doc_.state().tools;
    for (int k = 0; k < static_cast<int>(tools.size()); ++k) {
        const Tool& t = tools[static_cast<std::size_t>(k)];
        if (!t.milling() || !toolFits(o.process, t) || t.mill.form == MillForm::Ball || t.mill.form == MillForm::Lollipop || t.largest() > was.largest() - 0.01) continue;
        if (best < 0) { best = k; continue; }
        const double d = t.largest(), b = tools[static_cast<std::size_t>(best)].largest();
        if (good(d) != good(b) ? good(d) : good(d) ? d > b : d < b) best = k;
    }
    if (best < 0) return error(tr("There is no milling tool smaller than ⌀%1 in the part. Make one first.").arg(len(was.largest())));
    openOperation(tile);
    int first = 0;
    doc_.edit(tr("Mill what is left"), [&](State& s) {
        for (ProcessTile& p : s.processes) if (p.hasProcess && p.op.process == o.process && p.op.toolId == o.toolId) {
            p.op.toolId = best;
            p.op.comment.clear();
            fitMillTool(p.op, s.tools[static_cast<std::size_t>(best)], machine_, s.setup.material);
            if (p.op.mill.area != RoughArea::Model) { p.op.mill.before = was.largest(); p.op.mill.beforeStock = o.finishStock; p.op.mill.onlyLeft = false; if (p.op.mill.sideStep > s.tools[static_cast<std::size_t>(best)].largest() / 2) p.op.mill.sideStep = s.tools[static_cast<std::size_t>(best)].largest() / 2; }
            if (!first) first = p.tile;
        }
    });
    operations_->select({}); // it is not to replace the one it comes after
    if (first) openProcess(first);
    statusBar()->showMessage(tr("This mills only what ⌀%1 leaves. Press Do It to make it as an operation of its own.").arg(len(was.largest())), 12000);
}
void MainWindow::openOperation(int tile) {
    commitForms();
    const int i = operationAt(tile);
    if (i < 0) return;
    const State& s = doc_.state();
    const Operation clicked = s.operations[static_cast<std::size_t>(i)];
    const bool stale = madeThese(clicked) && differs(false); // going back to those processes does not take the change back
    std::set<int> tiles;
    std::vector<ProcessTile> list;
    std::vector<Cut> shapes;
    std::map<int, int> steps; // the process that made several operations comes back once
    int open = 1;
    const Wait wait;
    for (auto& m : marked_) m.reset();
    reopened_.clear();
    reopenedSurface_.reset();
    std::optional<Operation> surface;
    for (const Operation& o : s.operations) {
        if (o.tile != tile && (clicked.link == 0 || o.link != clicked.link)) continue;
        tiles.insert(o.tile);
        if (onModel(o) && (!surface || o.tile == tile)) surface = o;
        Cut cut{o.features, o.features.empty() ? o.model : 0, {}, {}};
        if (followsShape(o.process)) {
            if (o.features.empty()) { cut.outline = MillOutline{o.mill.outline, o.mill.plane, o.mill.shapeAngle, o.mill.shapeHeight, {}, o.mill.tilt, o.mill.onCylinder}; for (const ModelPart& q : o.mill.from) if (q.model > 0) { cut.on = q.model; break; } if (std::ranges::none_of(reopened_, [&](const Cut& c) { return c.same(cut); })) reopened_.push_back(cut); }
            else if (std::ranges::none_of(shapes, [&](const Cut& c) { return c.same(cut); })) shapes.push_back(cut);
            if (auto line = cut.outline ? cad::Result<MillOutline>(*cut.outline) : millOutline(s, o.features, o.side, lockOf(o))) {
                const bool closed = isClosed(line->line, 1e-3);
                if (!marked_[4] || o.tile == tile) marked_[4] = Marked{cut, o.side, closed ? startingAt(line->line, o.markerA) : line->line, markersOf(o), s.shapeAtSecond(cut.features, cut.model), millPlane(s, o.side, *line), line->plane == MillPlane::Around};
            }
        }
        if (clearsArea(o.process) && !onModel(o) && o.features.empty()) {
            for (std::size_t j = 0; j < o.mill.shapes.size(); ++j) {
                Cut one;
                one.outline = MillOutline{o.mill.shapes[j], o.mill.plane, o.mill.shapeAngle, o.mill.shapeHeight, j ? Profile{} : o.mill.open, o.mill.tilt, o.mill.onCylinder};
                if (std::ranges::none_of(reopened_, [&](const Cut& c) { return c.same(one); })) reopened_.push_back(std::move(one));
            }
        } else if (clearsArea(o.process) && !onModel(o) && std::ranges::none_of(shapes, [&](const Cut& c) { return c.same(cut); })) shapes.push_back(cut);
        const bool shaped = !followsShape(o.process) && !clearsArea(o.process) && !onModel(o) && (!cut.features.empty() || cut.model);
        if (shaped && std::ranges::none_of(shapes, [&](const Cut& c) { return c.same(cut); })) shapes.push_back(cut);
        if (const auto known = steps.find(o.step); o.step > 0 && known != steps.end() && !atPlaces(o.process)) { // but holes of another depth have a process of their own
            if (o.tile == tile) open = known->second;
            continue;
        }
        ProcessTile p{static_cast<int>(list.size()) + 1, true, usesTool(o.process), o};
        if (o.tile == tile) open = p.tile;
        if (o.step > 0) steps[o.step] = p.tile;
        // Limits that came from the markers follow the markers again.
        if (const auto line = shaped ? cuttingProfile(s, o) : std::unexpected(std::string())) {
            const auto same = [](std::optional<double>& a, const std::optional<double>& b) { if (a && b && std::abs(*a - *b) < 1e-6) a.reset(); };
            const bool round = goesRound(s, o);
            Markers at = markersOf(o, *line);
            if (round && o.approach == Approach::Face && distance(at.a, at.b) < 1e-9) at = defaultMarkers(*line, o.approach, faceGroove(s.tools, o), round); // older files could have both at one place
            Limits l = markerLimits(*line, o, faceGroove(s.tools, o), round);
            if (o.process == Process::Thread) if (const auto b = threadSpan(markedLine(*line, at), o)) { l.zStart = b->zMax; l.zEnd = b->zMin; }
            same(p.op.limits.zStart, l.zStart); same(p.op.limits.zEnd, l.zEnd); same(p.op.limits.xMin, l.xMin); same(p.op.limits.xMax, l.xMax);
            if (o.endByMarker) p.op.limits.zEnd.reset();
            // Older versions followed a closed shape the way it was drawn.
            if (round && !o.features.empty() && o.process != Process::Thread) if (const auto drawn = latheProfile(s, o.features, o.side)) {
                const Limits was = limitsBetween(*drawn, markersOf(o), o.approach);
                same(p.op.limits.zStart, was.zStart); same(p.op.limits.xMin, was.xMin);
            }
            auto& m = marked_[markedSlot(s, o)];
            if (!m || o.tile == tile) { m = Marked{cut, o.side, *line, at, s.shapeAtSecond(cut.features, cut.model)}; m->round = round; m->own = true; }
        }
        p.op.features.clear(); p.op.shape.clear(); p.op.shapeArcs.clear();
        p.op.model = 0;
        asOneCut(p.op);
        p.op.line.clear();
        p.op.beyondA = p.op.beyondB = 0; // the markers have them
        p.op.off = p.op.mayCutPart = p.op.offShape = false; // Redo asks the operation itself
        list.push_back(std::move(p));
    }
    std::vector<ProcessTile> before = stale ? std::vector<ProcessTile>{} : s.processes;
    const Uid model = surface ? surface->model : shapes.size() == 1 ? shapes[0].model : 0;
    std::vector<int> features;
    if (!surface) for (const Cut& c : shapes) features.insert(features.end(), c.features.begin(), c.features.end());
    const bool gone = std::ranges::any_of(surface ? surface->features : features, [&](int id) { return !doc_.state().sketch.find(id); });
    loading_ = true;
    doc_.edit(tr("Open operation"), [&](State& n) {
        n.processes = std::move(list);
        for (Body& b : n.bodies) if (b.uid == model) b.visible = true; // it has to be seen to be selected
    });
    if (surface) {
        // The faces and the geometry are selected again. A border from edges comes back as it was, until something else is selected.
        const Body* b = doc_.state().body(model);
        const auto mesh = b ? milledModel(doc_.state(), *b, surface->side) : nullptr;
        if (mesh && (surface->mill.faces.empty() || mesh->faceCount == surface->mill.faceCount) && surface->mill.shapes.empty() == surface->features.empty()) {
            viewer_->choose({Target{model, cad::facesOf(b->shape, surface->mill.faces)}}, Choose::Replace);
            if (!surface->features.empty()) viewer_->select(surface->features, true);
        } else { viewer_->clearSelection(); reopenedSurface_ = std::move(surface); }
    } else if (doc_.state().body(model)) viewer_->selectBodies({model}); else if (features.empty()) viewer_->clearSelection(); else viewer_->select(features);
    loading_ = false;
    processes_->select({open});
    updateMarkers();
    openProcess(open);
    operations_->select(tiles);
    remember(clicked.link, tile, std::move(before));
    if (model && !doc_.state().body(model)) error(tr("The model this operation was made on is gone. Select another shape or model before Redo."));
    else if (gone) error(tr("The geometry this operation was made on is gone. Select other geometry or a model before Redo."));
}
void MainWindow::operationToGeometry(int tile) {
    waitForCalculation();
    const int i = operationAt(tile);
    if (i < 0 || i >= static_cast<int>(results_.size())) return;
    const Operation& o = doc_.state().operations[static_cast<std::size_t>(i)];
    if (mills(o.process)) return error(tr("Only the toolpaths of turning can be made into geometry."));
    std::vector<Profile> cuts(1);
    Point at;
    bool first = true;
    for (const Move& m : results_[static_cast<std::size_t>(i)].path.moves) {
        const Point& to = m.to;
        if (m.kind == MoveKind::Rapid || first) { if (!cuts.back().empty()) cuts.emplace_back(); }
        else if (distance(at, to) > 1e-6) cuts.back().push_back({at, to, m.center, m.ccw});
        at = to;
        first = false;
    }
    doc_.edit(tr("Toolpath to geometry"), [&](State& s) {
        s.addGroup(tr("Toolpath %1").arg(tile));
        s.activePlane = o.side == Side::Sub ? kSecondPlane : 0;
        for (const Profile& p : cuts) if (!p.empty()) s.pen().shape(p, false);
    });
}

// ---- Workspace menu and properties --------------------------------------------------------
void MainWindow::workspaceMenu(QPoint at) {
    QMenu m;
    const auto sel = viewer_->selection();
    addPickMenus(m, viewer_, doc_.state());
    m.addAction(tr("Do It"), this, [this] { doIt(); })->setEnabled(doIt_->isEnabled());
    m.addAction(tr("Redo the selected operations"), this, [this] { doIt(true); })->setEnabled(redoIt_->isEnabled());
    m.addSeparator();
    if (const auto p = viewer_->markerPlace(); p && shown_) {
        m.addAction(tr("Start marker here"), this, [this, p] { placeMarker(markerAtEnd(false), *p); });
        m.addAction(tr("End marker here"), this, [this, p] { placeMarker(markerAtEnd(true), *p); });
        m.addAction(tr("Move the start point to…"), this, [this] { askMarker(false); });
        m.addAction(tr("Move the end point to…"), this, [this] { askMarker(true); });
        m.addAction(tr("Markers around the whole shape"), this, [this] { const Profile& l = marked_[shownSlot_]->line; placeMarker(false, l.front().a); placeMarker(true, l.back().b); });
        m.addAction(tr("Put the markers back"), this, &MainWindow::resetMarkers);
        m.addSeparator();
    }
    if (!sel.geometry.empty()) {
        m.addAction(tr("Connect / disconnect"), this, [this] { geometry_->connectSelected(); });
        m.addAction(tr("Select the whole shape"), this, [this, id = sel.geometry.front()] { geometry_->selectShape(id); });
        auto* cs = m.addMenu(tr("Change CS to"));
        for (int i = 0; i < static_cast<int>(doc_.state().planes.size()); ++i)
            cs->addAction(QString::fromStdString(doc_.state().planes[static_cast<std::size_t>(i)].name), this, [=, this] { doc_.edit(tr("Change CS"), [&](State& s) { const auto ids = s.sketch.withPoints(sel.geometry); s.sketch.detach(ids); for (const int id : ids) s.sketch.find(id)->plane = i; }); });
        m.addAction(tr("Wall"), this, [this] { geometry_->change(tr("Wall"), [](Element& e) { e.air = false; }); });
        m.addAction(tr("Air"), this, [this] { geometry_->change(tr("Air"), [](Element& e) { e.air = true; }); });
        m.addAction(tr("Feed"), this, [this] { geometry_->change(tr("Feed"), [](Element& e) { e.rapid = false; }); });
        m.addAction(tr("Rapid"), this, [this] { geometry_->change(tr("Rapid"), [](Element& e) { e.rapid = true; }); });
        m.addAction(tr("Reverse arc"), geometry_, &GeometryUi::reverseArcs);
        m.addAction(tr("Properties…"), this, &MainWindow::properties);
    } else if (!sel.bodies.empty()) {
        m.addAction(uiIcon("part"), tr("Use as finished part"), this, &MainWindow::usePart);
        m.addAction(uiIcon("stock"), tr("Use as stock"), this, &MainWindow::useStock);
        if (machine_.spindles > 1) m.addAction(tr("Copy to the other spindle"), this, [this, ids = sel.bodies] { copyToOther(ids); });
        m.addAction(tr("Turned outline to geometry"), this, [this] { takeGeometry(Take::Spun); });
        if (!sel.shapes.empty()) m.addAction(tr("Selection to geometry"), this, [this] { takeGeometry(Take::Picked); });
        m.addAction(tr("Put in the bag"), this, [=, this] { doc_.edit(tr("Put in the bag"), [&](State& s) { for (Body& b : s.bodies) if (std::ranges::find(sel.bodies, b.uid) != sel.bodies.end()) b.visible = false; }); });
        m.addAction(tr("Export model…"), this, [this] { if (const QString f = askFile(true, tr("Export model"), "STEP (*.step);;STL (*.stl);;BREP (*.brep)", doc_.state().setup.name + ".step"); !f.isEmpty()) exportModel(f); });
        m.addAction(tr("Properties…"), this, &MainWindow::properties);
    } else {
        m.addAction(tr("Show everything"), viewer_, &Viewer::fitBoth);
        m.addAction(tr("Straight at the coordinate system"), this, [this] { viewer_->lookAt(doc_.state().plane()); });
        m.addAction(tr("Document control…"), this, &MainWindow::openSetup);
    }
    if (!sel.empty()) { m.addSeparator(); if (!sel.geometry.empty() || !sel.bodies.empty()) m.addAction(tr("Move and turn…"), this, [this] { solids_->press("move"); }); m.addAction(tr("Delete"), this, [this] { viewer_->setFocus(); deleteSelected(); }); }
    m.exec(at);
}
void MainWindow::properties() {
    const auto sel = viewer_->selection();
    if (sel.geometry.empty()) {
        if (sel.bodies.size() != 1) return error(tr("Select geometry or one model first."));
        model_->show(sel.bodies[0]);
        return;
    }
    const Element e = *doc_.state().sketch.find(sel.geometry[0]);
    const double k = doc_.state().vScale();
    const QString h = doc_.state().lathe() ? "Z" : "H", v = !doc_.state().lathe() ? "V" : k > 1 ? "X⌀" : "X R";
    const bool free = !e.feature() || doc_.state().sketch.pointsOn(e.id).empty();
    std::vector<Field> f;
    if (free) { f.push_back({Field::Number, "h", h, e.p.z}); f.push_back({Field::Number, "v", v, e.p.x * k}); }
    if (free && e.kind == Kind::Line) f.push_back({Field::Number, "a", tr("Angle"), std::remainder(e.angle * 180 / std::numbers::pi, 360.0)});
    if (free && e.kind == Kind::Circle) f.push_back({Field::Number, "r", tr("Radius"), e.radius});
    f.push_back({Field::Number, "d", tr("Depth"), e.depth});
    f.push_back({Field::Choice, "air", tr("Side"), e.air ? 1.0 : 0.0, {tr("Wall"), tr("Air")}});
    f.push_back({Field::Choice, "rapid", tr("Motion"), e.rapid ? 1.0 : 0.0, {tr("Feed"), tr("Rapid")}});
    f.push_back({Field::Check, "all", tr("Depth, side and motion for everything selected")});
    geometry_->openForm({QString::fromStdString(e.label()), {}, false, f, [=, this](const Input& in) {
        return geometry_->edit(tr("Properties"), [&](State& s) {
            if (free) {
                const Point move = Point{in["h"], in["v"] / k} - e.p;
                if (length(move) > 1e-9) s.sketch.apply({e.id}, [move](Point p) { return p + move; });
                Element* o = s.sketch.find(e.id);
                if (!o) return tr("The geometry is not there any more.");
                if (e.kind == Kind::Line) o->angle = radians(in["a"]);
                if (e.kind == Kind::Circle) { if (in["r"] <= 0) return tr("The radius must be positive."); o->radius = in["r"]; }
            }
            for (const int id : in["all"] != 0 ? sel.geometry : std::vector<int>{e.id}) if (Element* o = s.sketch.find(id)) { o->depth = in["d"]; o->air = in["air"] != 0; o->rapid = in["rapid"] != 0; }
            return QString();
        });
    }, free ? QString() : tr("Connected features are changed in Geometry Expert, or after they are disconnected."), false});
}

// ---- Part, stock and selection ----------------------------------------------------------------
void MainWindow::newGroup(const QString& name) { doc_.edit(tr("New workgroup"), [&](State& s) { s.addGroup(name); }); }
void MainWindow::selectGroup(int number) {
    if (!doc_.state().group(number)) return;
    groups_->makeCurrent(number);
    std::vector<int> ids;
    for (const Element& e : doc_.state().sketch.items) if (e.group == number) ids.push_back(e.id);
    viewer_->select(ids);
}
std::pair<Source, int> MainWindow::source() const {
    const auto b = viewer_->selection().bodies;
    if (b.size() == 1) return {Source::Model, b[0]};
    const State& s = doc_.state();
    if (b.empty() && std::ranges::any_of(s.sketch.items, [&](const Element& e) { return e.group == s.activeGroup && e.feature(); })) return {Source::Workgroup, s.activeGroup};
    if (const auto only = solids_->selectedBodies(); only.size() == 1) return {Source::Model, only[0]};
    return {Source::None, 0};
}
bool MainWindow::sourceAtSecond(Source from, int id) const {
    const State& s = doc_.state();
    if (from == Source::Model) return s.shapeAtSecond({}, id);
    const auto e = std::ranges::find_if(s.sketch.items, [id](const Element& x) { return x.group == id && x.feature(); });
    return e != s.sketch.items.end() && s.planeOf(*e).second;
}
// The part moves along the spindle axis, exactly as Utility does it.
void MainWindow::copyToOther(const std::vector<Uid>& ids) {
    doc_.edit(tr("Copy to the other spindle"), [&](State& s) {
        for (const Uid id : ids) {
            const Body b = *s.body(id);
            gp_Trsf t;
            t.SetTranslation(gp_Vec(0, 0, b.second ? -(s.secondZ + s.setup.second.length) : s.secondZ + s.setup.partLength));
            if (const auto r = cad::transform(b.shape, t)) s.addBody(b.name, *r, !b.second);
        }
    });
}
void MainWindow::applyState(const QString& what, State n, const std::string& e) {
    if (!e.empty()) return error(e);
    doc_.edit(what, [&](State& s) { s = std::move(n); });
}
bool MainWindow::usePart() {
    const Wait wait;
    const auto [from, id] = source();
    if (from == Source::None) { error(tr("Select one model or one workgroup first.")); return false; }
    if (from == Source::Model) readModels({id});
    State n = doc_.state();
    const bool second = sourceAtSecond(from, id);
    n.work(second).partFrom = from;
    n.work(second).partId = id;
    std::string e = n.refreshPart(second);
    const auto b = bounds(n.work(second).part);
    if (e.empty() && b && std::abs(b->zMax) > 0.01) e = "The front face of the part must be at Z0. Use Align to spindle, or move the model.";
    applyState(tr("Use as finished part"), std::move(n), e);
    viewer_->fitAll();
    return e.empty();
}
bool MainWindow::useStock() {
    const Wait wait;
    const auto [from, id] = source();
    if (from == Source::None) { error(tr("Select one model or one workgroup first.")); return false; }
    if (from == Source::Model) readModels({id});
    State n = doc_.state();
    const bool second = sourceAtSecond(from, id);
    n.work(second).stockFrom = from;
    n.work(second).stockId = id;
    const std::string e = n.refreshStock(second);
    if (from == Source::Workgroup && e.empty()) n.group(id)->stock = true;
    applyState(tr("Use as stock"), std::move(n), e);
    return e.empty();
}
QDoubleSpinBox* MainWindow::fieldToFill() const {
    return field_ && field_->isVisible() && field_->isEnabled() && whatItTakes(field_) != Takes::Nothing ? field_.data() : nullptr;
}
std::optional<double> MainWindow::valueFor(const QDoubleSpinBox* field, const cad::Reading& r, bool second) const {
    const State& s = doc_.state();
    // Z is seen from the spindle that the form is about.
    bool sub = second;
    if (process_.palette->isAncestorOf(field)) sub = process_.sheet.read().side == Side::Sub;
    for (const QWidget* w = field; w; w = w->parentWidget()) if (const QVariant k = w->property("spindle"); k.isValid()) sub = k.toInt() == 1;
    const double x = std::hypot(r.at.X(), r.at.Y()), z = sub ? -(r.at.Z() + s.turnLength(second)) : r.at.Z();
    const Point here = s.plane().local(r.at);
    const double scale = field->property("scale").isValid() ? field->property("scale").toDouble() : 1;
    std::optional<double> v;
    switch (whatItTakes(field)) {
    case Takes::Nothing: break;
    case Takes::Length: v = r.length ? r.length : r.radius && !r.diameter ? r.radius : std::optional(std::abs(z)); break;
    case Takes::Diameter: v = r.diameter.value_or(2 * x); break;
    case Takes::Radius: v = r.radius ? r.radius : r.diameter ? std::optional(*r.diameter / 2) : std::optional(x); break;
    case Takes::Z: v = z; break;
    case Takes::H: v = here.z; break;
    // In the lathe plane a circle around the axis stands for its radius, and a point beside the plane is turned into it.
    case Takes::V: v = (s.lathe() ? r.diameter && std::hypot(r.at.X(), r.at.Y()) < 1e-6 ? *r.diameter / 2 : x : here.x) * scale; break;
    case Takes::Angle: v = r.angle; break;
    }
    if (v) v = std::round(*v * 1e5) / 1e5 + 0.0;
    return v;
}
void MainWindow::fillField(const cad::Reading& r, bool second) {
    QDoubleSpinBox* b = fieldToFill();
    if (!b) return;
    const auto v = valueFor(b, r, second);
    if (v) b->setValue(*v);
    else hint_->setText(tr("There is no angle there. Click a straight edge or a cone."));
    b->window()->activateWindow();
    b->setFocus();
    b->selectAll();
}

// The selected shape as half of a milling tool: the axis lies along H, with V as the radius and the tip to the left.
std::vector<Point> MainWindow::profileFromSelection() const {
    const auto sel = viewer_->selection();
    const State& s = doc_.state();
    for (const int id : sel.geometry) {
        if (!s.sketch.find(id)->feature()) continue;
        Polyline p = toPolyline(s.sketch.connected(id).profile(), 0.002);
        if (p.size() < 2) return {};
        if (p.back().z < p.front().z) std::ranges::reverse(p);
        const double tip = p.front().z;
        for (Point& q : p) q = {std::round((q.z - tip) * 1e4) / 1e4, std::round(std::abs(q.x) * 1e4) / 1e4};
        return p;
    }
    return {};
}
std::optional<Box> MainWindow::limitsFromSelection(Side side) const {
    const auto sel = viewer_->selection();
    std::optional<Box> b;
    const State& s = doc_.state();
    const auto add = [&](const gp_Pnt& p, bool second) {
        const double x = std::hypot(p.X(), p.Y()), z = side == Side::Sub ? -(p.Z() + s.turnLength(second)) : p.Z();
        if (!b) b = Box{z, z, x, x};
        *b = {std::min(b->zMin, z), std::max(b->zMax, z), std::min(b->xMin, x), std::max(b->xMax, x)};
    };
    const bool atSecond = !sel.bodies.empty() && s.shapeAtSecond({}, sel.bodies[0]);
    for (const auto& shape : sel.shapes) {
        TopTools_IndexedMapOfShape v;
        TopExp::MapShapes(shape, TopAbs_VERTEX, v);
        for (int i = 1; i <= v.Extent(); ++i) add(BRep_Tool::Pnt(TopoDS::Vertex(v(i))), atSecond);
    }
    for (const int id : sel.geometry) {
        const Element& e = *s.sketch.find(id);
        const Cs& cs = s.planeOf(e);
        if (!e.feature()) add(cs.at(e.p), cs.second);
        for (const Segment& g : s.sketch.segments(id)) { add(cs.at(g.a), cs.second); add(cs.at(g.b), cs.second); }
    }
    return b;
}

// ---- Toolpaths and simulation ----------------------------------------------------------------------
// The sources that the paths come from and the machine: when one of them is another, the saved paths are not used.
QByteArray MainWindow::madeBy() const {
    QCryptographicHash sum(QCryptographicHash::Sha256);
    sum.addData(QByteArray(calculationSum()));
    sum.addData(machineText(machine_.forPaths()));
    return sum.result().toHex();
}
QString MainWindow::outdatedText() { return tr("Outdated: an operation before it, or something around it, has changed after it was calculated. Calculate it again before you trust it."); }
std::vector<int> MainWindow::outdated() const {
    std::vector<int> out;
    if (!waiting_) for (std::size_t i = 0; i < std::min(results_.size(), job_.operations.size()); ++i) if (results_[i].outdated && !job_.operations[i].off) out.push_back(job_.operations[i].tile);
    return out;
}
void MainWindow::recalculate(Calculate what) {
    Job next = doc_.state().job();
    next.machine = machine_;
    for (Operation& o : next.operations) o.simulationStop = false; // changes no toolpath
    if (calculated_ && next == job_ && (what == Calculate::Changed || (what == Calculate::Outdated && (waiting_ ? asked_ != Calculate::Changed : outdated().empty())))) { again_ = false; return; }
    asked_ = waiting_ ? std::max(asked_, what) : what;
    if (waiting_) { again_ = true; progress_->stop(); return; } // one at a time; the newest state wins
    settlePlayback();
    job_ = calculating_ = std::move(next);
    calculatedFor_ = opened_;
    calculated_ = waiting_ = true;
    showPostNotes(); // the old ones are not about this
    progress_ = std::make_shared<Progress>();
    for (const Operation& o : job_.operations) {
        const auto known = took_.find(o.tile);
        progress_->expected.push_back(!o.off && known != took_.end() && known->second.first == o.process ? known->second.second : Progress::Effort{});
    }
    auto earlier = std::make_shared<Earlier>();
    if (what != Calculate::All) *earlier = {resultsOf_, results_};
    if (what == Calculate::All) asked_ = Calculate::Outdated; // if it is stopped, what was done is new already
    watcher_.setFuture(QtConcurrent::run([job = job_, progress = progress_, earlier, all = what != Calculate::Changed] {
        try { return calculate(job, progress.get(), *earlier, all); }
        catch (const std::exception& e) { std::vector<OperationResult> r(job.operations.size()); for (auto& o : r) o.error = e.what(); return r; }
    }));
    progressWindow_->follow();
}
void MainWindow::waitForCalculation() {
    commitForms();
    do {
        while (waiting_) QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents | QEventLoop::WaitForMoreEvents);
        QCoreApplication::processEvents(); // what the user did meanwhile, and that can start it again
    } while (waiting_);
}
void MainWindow::waitForPaths() {
    waitForCalculation();
    while (!outdated().empty()) { calculateOutdated(); waitForCalculation(); }
}
Underway MainWindow::underway() const {
    if (reading_.progress || !waiting_) return reading_;
    Underway now{progress_, tr("Calculating"), {}, {}};
    if (const int i = progress_->operation(); i >= 0 && static_cast<std::size_t>(i) < job_.operations.size()) {
        now.what = operationTitle(static_cast<std::size_t>(i));
        now.detail = progress_->trying() ? tr("Trying the toolpath on the workpiece") : tr("Finding the toolpath");
        if (const std::size_t n = job_.operations.size(); n > 1) now.detail = tr("Operation %1 of %2").arg(i + 1).arg(n) + QStringLiteral("  ·  ") + now.detail;
    }
    return now;
}
// The window is alive meanwhile, but takes no clicks: they are for what comes after.
void MainWindow::beside(const QString& title, const QString& what, const std::function<void()>& work) {
    if (reading_.progress) return work();
    const Wait wait;
    const auto progress = std::make_shared<Progress>();
    reading_ = {progress, title, what, {}};
    QFutureWatcher<void> watcher;
    QEventLoop loop;
    connect(&watcher, &QFutureWatcherBase::finished, &loop, &QEventLoop::quit);
    watcher.setFuture(QtConcurrent::run([&] { const Telling all(Teller{progress.get()}); work(); }));
    progressWindow_->follow();
    if (!watcher.isFinished()) loop.exec(QEventLoop::ExcludeUserInputEvents);
    reading_ = {};
    progressWindow_->follow();
    watcher.waitForFinished(); // what went wrong there goes wrong here
}
// What the operations need to know about the models takes time for a detailed one, and is remembered.
void MainWindow::readModels(const std::vector<Uid>& turning, const std::vector<std::pair<Uid, Side>>& milling) {
    const State& s = doc_.state();
    std::vector<std::function<void()>> todo;
    QString name;
    const auto add = [&](const Body* b, bool known, std::function<void()> read) { if (b && !known) { todo.push_back(std::move(read)); name = b->name; } };
    for (const Uid id : turning) { const Body* b = s.body(id); add(b, b && turnedModelReady(b->shape), [shape = b ? b->shape : TopoDS_Shape()] { turnedModel(shape); }); }
    for (const auto& m : milling) { const Body* b = s.body(m.first); add(b, b && milledModelReady(s, *b, m.second), [s, m] { milledModel(s, *s.body(m.first), m.second); }); }
    if (todo.empty()) return;
    beside(tr("Reading the model"), name, [&todo] {
        for (std::size_t i = 0; i < todo.size(); ++i) {
            const auto n = static_cast<double>(todo.size());
            const Telling part(static_cast<double>(i) / n, static_cast<double>(i + 1) / n);
            todo[i]();
        }
    });
}
void MainWindow::showResults() {
    if (waiting_) return;
    refreshTiles();
    for (Manager* m : {operationManager_, toolManager_}) m->refresh();
    settlePlayback();
    playback_.forget();
    timesOf_ = -1;
    showRange();
    std::set<int> chosen;
    for (const int t : operations_->selection()) if (const int i = operationAt(t); i >= 0) chosen.insert(i);
    // Only the paths of the selected operations, so that nothing is in the way when none is.
    viewer_->showPaths(paths_->isChecked() && !chosen.empty() ? results_ : std::vector<OperationResult>{}, doc_.state(), chosen);
    if (sim_->isVisible()) showPlayback(); else showSetting();
    if (report_->isVisible()) report_->partSeen();
    checkAgain();
}
int MainWindow::playbackLength() const {
    std::size_t n = 0;
    for (std::size_t i = 0; i < results_.size(); ++i) n += steps(i);
    return static_cast<int>(n);
}
// A transfer is shown in two steps: the second spindle goes in, and home again.
std::size_t MainWindow::steps(std::size_t i) const {
    if (i < job_.operations.size() && job_.operations[i].off) return 0;
    if (i < job_.operations.size() && job_.operations[i].process == Process::Transfer) return results_[i].error.empty() ? 2 : 0;
    return results_[i].path.stations.empty() ? results_[i].path.moves.size() : static_cast<std::size_t>(millMoves(results_[i].path));
}
double MainWindow::playSpeed() const { return 0.2 * std::pow(2500.0, speed_->value() / 100.0); } // 0.2 to 500 times
std::pair<std::size_t, double> MainWindow::locate(double position) const {
    if (const int k = onlyTile_ ? operationAt(onlyTile_) : -1; k >= 0 && static_cast<std::size_t>(k) < results_.size()) {
        const auto i = static_cast<std::size_t>(k); // where it starts is part of this one, and not the end of the one before
        return {i, std::clamp(position - startOf(i), 0.0, static_cast<double>(steps(i)))};
    }
    double left = std::max(0.0, position);
    std::size_t last = 0;
    for (std::size_t i = 0; i < results_.size(); ++i) {
        const auto n = static_cast<double>(steps(i));
        if (n == 0) continue;
        if (left <= n) return {i, left};
        left -= n;
        last = i;
    }
    return {last, results_.empty() ? 0.0 : static_cast<double>(steps(last))};
}
int MainWindow::startOf(std::size_t operation) const {
    std::size_t n = 0;
    for (std::size_t i = 0; i < operation && i < results_.size(); ++i) n += steps(i);
    return static_cast<int>(n);
}
QString MainWindow::operationTitle(std::size_t i) const {
    const Operation& o = job_.operations[i];
    QString t = QStringLiteral("%1. %2").arg(o.tile).arg(operationName(o));
    if (const Tool* tool = usesTool(o.process) ? findTool(job_, o) : nullptr) t += QStringLiteral("  T%1 %2").arg(tool->number).arg(QString::fromStdString(tool->name));
    return o.side == Side::Sub ? t + ", " + tr("second spindle") : t;
}
bool MainWindow::stopsBefore(std::size_t i) const {
    if (!stops_->isChecked() || steps(i) == 0 || i >= job_.operations.size()) return false;
    const auto& all = doc_.state().operations;
    if (i < all.size() && all[i].simulationStop) return true;
    if (QSettings().value("simStopProblem", false).toBool() && !results_[i].problems.empty()) return true;
    if (!QSettings().value("simStopTool", false).toBool() || !usesTool(job_.operations[i].process)) return false;
    for (std::size_t k = i; k-- > 0;) if (usesTool(job_.operations[k].process) && !job_.operations[k].off) return job_.operations[k].toolId != job_.operations[i].toolId;
    return false;
}
void MainWindow::showRange() {
    int k = onlyTile_ ? operationAt(onlyTile_) : -1;
    if (k < 0 || static_cast<std::size_t>(k) >= results_.size() || steps(static_cast<std::size_t>(k)) == 0) { k = -1; onlyTile_ = 0; }
    only_->clear();
    only_->addItem(tr("All operations"), 0);
    for (std::size_t i = 0; i < results_.size() && i < job_.operations.size(); ++i) if (steps(i) > 0) only_->addItem(operationTitle(i), job_.operations[i].tile);
    only_->setCurrentIndex(std::max(0, only_->findData(onlyTile_)));
    const int from = k < 0 ? 0 : startOf(static_cast<std::size_t>(k)), to = k < 0 ? playbackLength() : from + static_cast<int>(steps(static_cast<std::size_t>(k)));
    const QSignalBlocker block(slider_);
    slider_->setRange(from, to);
    played_ = std::clamp(played_, static_cast<double>(from), static_cast<double>(to));
    slider_->setValue(static_cast<int>(played_));
    slider_->update();
}
void MainWindow::simulateOnly(int tile) {
    playButton_->setChecked(false);
    onlyTile_ = tile;
    showRange();
    if (onlyTile_) setPlayback(slider_->minimum()); else showPlayback();
}
void MainWindow::simulateTo(int tile) {
    const int k = operationAt(tile);
    if (k < 0 || static_cast<std::size_t>(k) >= results_.size()) return;
    simulateOnly(0);
    setPlayback(startOf(static_cast<std::size_t>(k)));
}
void MainWindow::stopBefore(const std::set<int>& tiles, bool on) {
    doc_.edit(tr("Optional stop"), [&](State& s) { for (Operation& o : s.operations) if (tiles.contains(o.tile)) o.simulationStop = on; });
    slider_->update();
}
void MainWindow::activate(const std::set<int>& tiles, bool on) {
    commitForms();
    const auto changes = [&](const Operation& o) { return tiles.contains(o.tile) && o.off == on; };
    if (std::ranges::none_of(doc_.state().operations, changes)) return;
    doc_.edit(on ? tr("Activate") : tr("Deactivate"), [&](State& s) { for (Operation& o : s.operations) if (changes(o)) o.off = !on; });
}
void MainWindow::activateSelected() {
    const std::set<int> sel = operations_->selection();
    if (sel.empty()) return error(tr("Select the operations in the operation list first."));
    activate(sel, std::ranges::none_of(doc_.state().operations, [&](const Operation& o) { return sel.contains(o.tile) && !o.off; }));
}
void MainWindow::fillStops() {
    stopMenu_->clear();
    stopMenu_->addSection(tr("Stop before"));
    const auto choice = [this](const QString& text, bool on, const auto& f) { QAction* a = stopMenu_->addAction(text); a->setCheckable(true); a->setChecked(on); connect(a, &QAction::toggled, this, f); };
    const auto& all = doc_.state().operations;
    for (std::size_t i = 0; i < all.size() && i < job_.operations.size() && i < results_.size(); ++i) if (steps(i) > 0)
        choice(operationTitle(i).replace('&', "&&"), all[i].simulationStop, [this, tile = all[i].tile](bool on) { stopBefore({tile}, on); });
    stopMenu_->addSeparator();
    for (const auto& [name, text] : {std::pair{"simStopTool", tr("Every tool change")}, {"simStopProblem", tr("Every operation with a warning in red")}})
        choice(text, QSettings().value(name, false).toBool(), [this, name](bool on) { QSettings().setValue(name, on); slider_->update(); });
}
void MainWindow::setPlayback(int position) {
    if (!sim_->isVisible()) sim_->open();
    { const QSignalBlocker block(slider_); slider_->setValue(position); }
    played_ = slider_->value();
    showPlayback();
}
// Where the problems are that happen at one place, in the order of the program. The start itself belongs to the operation before.
static MainWindow::ProblemPlace placeOf(std::size_t operation, const Problem& p, std::size_t steps) { return {operation, std::clamp(p.move, 0.001, static_cast<double>(steps))}; }
std::vector<MainWindow::ProblemPlace> MainWindow::problemPlaces() const {
    std::vector<ProblemPlace> at;
    for (std::size_t i = 0; i < results_.size() && i < job_.operations.size(); ++i) for (const Problem& p : results_[i].problems) if (p.move >= 0 && steps(i) > 0) at.push_back(placeOf(i, p, steps(i)));
    std::ranges::sort(at);
    return at;
}
void MainWindow::showProblem(ProblemPlace p) {
    if (waiting_ || p.operation >= results_.size()) return; // the places are from before the change
    playButton_->setChecked(false);
    if (onlyTile_ && operationAt(onlyTile_) != static_cast<int>(p.operation)) simulateOnly(0);
    const double place = startOf(p.operation) + p.move;
    setPlayback(static_cast<int>(place));
    played_ = place; // inside a move
    showPlayback();
}
// The chucks, and what is in them, while nothing is simulated.
void MainWindow::showSetting() {
    if (sim_->isVisible()) return;
    Job job = doc_.state().job();
    job.machine = machine_;
    std::array<Held, 2> held;
    std::array<Region, 2> stocks{job.work.stock, {}};
    if (job.chucking[0].on) held[0] = chuckOn(job, 0, job.work.stock);
    if (machine_.spindles > 1) {
        held[1] = chuckOn(job, 1, stockFor(1));
        stocks[1] = !job.second.stock.empty() ? job.second.stock : arrived();
    }
    viewer_->showChucks(held, doc_.state().turnLength(true), false, -1, true);
    viewer_->showStockOutlines(stocks, doc_.state().turnLength(true), {doc_.state().stockBox(false), machine_.spindles > 1 ? doc_.state().stockBox(true) : std::nullopt});
}
void MainWindow::settlePlayback() {
    if (cutting_) cutter_.waitForFinished();
    cutting_ = behind_ = false;
}
void MainWindow::showPlayback() {
    if (waiting_) return; // it is shown when the paths are there
    settlePlayback();
    const auto [i, n] = locate(played_);
    const bool cuts = playbackLength() > 0 && i < job_.operations.size() && job_.operations[i].process != Process::Transfer && findTool(job_, job_.operations[i]);
    showPicture(i, n, cuts ? playback_.at(job_, results_, i, n) : PlayPicture{});
}
// The picture is made beside the window, one at a time, and the next one is always for where the slider is by then.
void MainWindow::playOn() {
    if (waiting_) return;
    if (cutting_) { behind_ = true; return; }
    const auto [i, n] = locate(played_);
    if (playbackLength() == 0 || i >= job_.operations.size() || job_.operations[i].process == Process::Transfer || !findTool(job_, job_.operations[i])) { showPlayback(); return; }
    cutting_ = true;
    cuttingAt_ = {i, n};
    const std::size_t side = job_.operations[i].side == Side::Sub ? 1 : 0;
    // Nobody changes the job and the results before this is done; see settlePlayback().
    cutter_.setFuture(QtConcurrent::run([this, i = i, n = n, compared = compare_->isChecked(), drawn = viewer_->drawnBlocks(side, cut_->isChecked())] {
        PlayPicture p = playback_.at(job_, results_, i, n);
        if (p.solid && !compared) p.blocks = Viewer::newBlocks(*p.solid, drawn);
        return p;
    }));
}
void MainWindow::showPicture(std::size_t i, double n, PlayPicture picture) {
    showNumbers(i, n);
    const State& s = doc_.state();
    const double home = s.turnLength(true); // where the second spindle is
    std::array<Region, 2> stocks{job_.work.stock, job_.second.stock};
    std::array<Threads, 2> threads;
    std::array<std::shared_ptr<const Solid>, 2> solids;
    std::array<Held, 2> held;
    std::array<SolidBlocks, 2> made;
    const auto show = [&](double length, int hit) {
        if (!job_.chucking[0].on) held[0] = {};
        if (machine_.spindles < 2) held[1] = {};
        for (std::size_t k = 0; k < 2; ++k) if (!threads[k].cuts.empty()) stocks[k] = threads[k].solid;
        std::array<Region, 2> parts;
        if (compare_->isChecked()) {
            parts = {job_.work.part, job_.second.part};
            for (std::size_t k = 0; k < 2; ++k) if (parts[k].empty()) parts[k] = seenFromOther(k ? job_.work.part : job_.second.part, k ? job_.partLength : job_.secondLength);
            // An edge that an operation breaks is a part of the finished part, also after it has come over to the other spindle.
            for (std::size_t m = 0; m < results_.size() && m < job_.operations.size(); ++m) if (const Region& broken = results_[m].path.broken; !broken.empty()) {
                // One that leaves stock for the next has not made the corner. That is for the last one.
                if (const Operation& o = job_.operations[m]; (o.process == Process::Rough || o.process == Process::Contour) && (o.finishStock > 0 || o.xStock > 0 || o.zStock > 0 || o.part == 1)) continue;
                const std::size_t k = job_.operations[m].side == Side::Sub ? 1 : 0;
                if (!parts[k].empty()) parts[k] = subtract(parts[k], broken);
                if (!parts[1 - k].empty() && job_.second.stock.empty()) parts[1 - k] = subtract(parts[1 - k], seenFromOther(broken, k ? job_.secondLength : job_.partLength));
            }
        }
        viewer_->setFinished(parts);
        viewer_->showStock(stocks, {threads[0].cuts, threads[1].cuts}, length, cut_->isChecked(), glass_->isChecked(), solids, made);
        viewer_->showChucks(held, length, cut_->isChecked(), hit);
        difference_->setVisible(compare_->isChecked());
        if (!compare_->isChecked()) return;
        const std::size_t k = shownSub_ ? 1 : 0;
        if (parts[k].empty()) { difference_->setText(tr("There is no finished part to compare with. Choose one in View: Use as finished part.")); return; }
        const Comparison& c = viewer_->comparison(k);
        const auto place = [&](const char* which, Point p) { return QStringLiteral("<a href='%1' style='color:%2'>Z%3 ⌀%4</a>").arg(which, theme().accent.name(), len(p.z), len(2 * p.x)); }; // a click shows it
        QStringList bands;
        const double widest = (leftBands().end() - 2)->upTo; // the unit is written once, after the last number
        for (const auto& b : leftBands()) bands << QStringLiteral("<span style='color:%1'>■</span> %2").arg(b.colour.name(), b.upTo < 0 ? tr("too much is cut") : b.upTo <= kSame ? tr("finished") : b.upTo > 1e6 ? tr("more") : "≤ " + (b.upTo == widest ? lenUnit(b.upTo) : len(b.upTo)));
        difference_->setText(bands.join("&nbsp;&nbsp; ") + "<br>" + (c.most > kSame ? tr("Most left: %1 at %2").arg(lenUnit(c.most), place("most", c.mostAt)) : tr("Nothing is left.")) + (c.least < -kSame ? "&nbsp;&nbsp; " + tr("Deepest cut into the part: %1 at %2").arg(lenUnit(-c.least), place("least", c.leastAt)) : QString()));
    };
    if (playbackLength() == 0) {
        for (const int k : {0, 1}) held[static_cast<std::size_t>(k)] = chuckOn(job_, k, stockFor(k));
        shownStock_ = job_.work.stock;
        shownThreads_ = {};
        shownSub_ = shownSolid_ = false;
        for (const std::size_t k : {0u, 1u}) if (job_.blocks[k]) solids[k] = std::make_shared<const Solid>(stockSolid(job_, [&](int rays) { return Solid::block(*job_.blocks[k], rays); }));
        simText_->setText(tr("There are no toolpaths yet; this is the stock."));
        show(home, -1);
        viewer_->showTool(nullptr, {}, false, 0);
        return;
    }
    if (i >= job_.operations.size()) return;
    const Operation& op = job_.operations[i];
    const OperationResult& r = results_[i];
    const std::size_t side = op.side == Side::Sub ? 1 : 0, other = 1 - side;
    held = r.held;
    // Every message has a line of its own.
    const auto red = [](const QString& text) { return "<br><span style='color:" + theme().error.name() + "'>▲</span> " + text; };
    const auto yellow = [](const QString& text) { return "<br><span style='color:" + theme().warn.name() + "'>▲</span> " + text; };
    const auto link = [](ProblemPlace to, const QString& text) { return QStringLiteral("<a href='%1:%2' style='color:%3'>%4</a>").arg(to.operation).arg(to.move, 0, 'f', 6).arg(theme().accent.name(), text); };
    const auto wrong = [&] {
        QString t;
        for (const Problem& p : r.problems) t += red(coreText(p)) + (p.move >= 0 && steps(i) > 0 ? " " + link(placeOf(i, p, steps(i)), tr("Show")) : QString());
        return t;
    };
    const auto others = [&]() -> QString { // the way to them
        const std::vector<ProblemPlace> all = problemPlaces();
        const auto before = std::ranges::lower_bound(all, ProblemPlace{i, n - 1e-4}), after = std::ranges::upper_bound(all, ProblemPlace{i, n + 1e-4});
        QStringList ways;
        if (before != all.begin()) ways << link(*(before - 1), tr("Previous"));
        if (after != all.end()) ways << link(*after, tr("Next"));
        return ways.isEmpty() ? QString() : "<br>" + tr("%n place(s) with a problem:", nullptr, static_cast<int>(all.size())) + "&nbsp; " + ways.join("&nbsp; ");
    };
    viewer_->setMeeting(op.process == Process::Transfer || r.together);
    if (op.process == Process::Transfer) {
        const double length = r.lengths[other], in = n <= 1 ? n : op.keepHold ? 1 : 2 - n;
        const bool over = n > 1 && !op.keepHold;
        held[other] = chuckOn(job_, static_cast<int>(other), seenFromOther(r.before.stock, length));
        stocks = r.stocks;
        threads = r.threads;
        solids = r.solids;
        if (!over) { solids[side] = r.solidBefore; solids[other].reset(); stocks[side] = r.before.stock; threads[side] = r.threadsBefore; stocks[other].clear(); threads[other] = {}; }
        shownSub_ = (over ? other : side) == 1;
        shownStock_ = over ? r.stocks[other] : r.before.stock;
        shownThreads_ = over ? r.threads[other] : r.threadsBefore;
        shownSolid_ = solids[over ? other : side] != nullptr;
        show(home + (length - home) * in, -1);
        viewer_->showTool(nullptr, {}, false, 0);
        viewer_->lookAtSpindle(shownSub_ && in < 0.5); // where the second spindle is by then
        QString t = operationTitle(i).toHtmlEscaped() + wrong();
        for (const auto& p : r.path.notes) t += yellow(coreText(p));
        simText_->setText(t + others());
        return;
    }
    const Tool* tool = findTool(job_, op);
    if (!tool) return;
    solids = r.solids;
    shownStock_ = std::move(picture.stock);
    shownThreads_ = std::move(picture.threads);
    shownSolid_ = picture.solid != nullptr;
    shownSub_ = side == 1;
    if (solids[side] && picture.solid) { solids[side] = std::move(picture.solid); made[side] = std::move(picture.blocks); }
    stocks[side] = shownStock_;
    threads[side] = shownThreads_;
    stocks[other] = r.stocks[other];
    threads[other] = r.threads[other];
    const double apart = r.together ? r.lengths[other] : home; // both chucks on the part: the second spindle is close
    if (r.together) { stocks[other].clear(); threads[other] = {}; }
    show(apart, picture.chuckHit ? static_cast<int>(side) : picture.otherHit ? 1 - static_cast<int>(side) : -1);
    if (mills(op.process)) {
        const MillPlaceNow at = millPosition(r.path, n);
        viewer_->showMillingTool(*tool, millFrame(op.mill, at.angle), at.at, shownSub_, home, picture.holderHit);
    } else viewer_->showTool(tool, positionAt(r.path, n), shownSub_, apart, picture.holderHit);
    viewer_->lookAtSpindle(shownSub_ && !r.together); // together they are at the main spindle
    QString t = operationTitle(i).toHtmlEscaped();
    if (mills(op.process) && op.mill.plane == MillPlane::Tilted) t += "   B" + num(side ? 180 - op.mill.tilt : op.mill.tilt, 3) + "°";
    t += wrong();
    for (const auto& p : r.path.notes) t += yellow(coreText(p));
    if (tool->holderShape().empty()) t += yellow(tr("The holder is not checked; its measures are missing in the tool."));
    if (const QString reach = r.problems.empty() ? reachText(*tool, r.stickOut) : QString(); !reach.isEmpty()) t += "<br>" + reach;
    if (r.path.engagementLimit > 0) t += "<br>" + (r.path.engagement > 1.12 * r.path.engagementLimit ? tr("The cut takes %1° of the tool along a straight wall, and up to %2° in corners and tight curves. The feed is lower there, and the toolpath is orange.").arg(num(r.path.engagementLimit, 0), num(r.path.engagement, 0)) : tr("The cut takes %1° of the tool.").arg(num(r.path.engagement, 0)));
    if (mills(op.process) && compare_->isChecked()) t += yellow(tr("The comparison is only for what is turned."));
    if (r.outdated) t += yellow(outdatedText());
    simText_->setText(t + others());
}

bool MainWindow::stockToModel() {
    waitForPaths();
    if (shownStock_.empty()) setPlayback(playbackLength());
    else if (cutting_) showPlayback(); // where the slider is now
    if (shownStock_.empty()) { error(tr("Simulate the part first.")); return false; }
    if (shownSolid_) { error(tr("Only a turned workpiece can be made into a model. Stop the simulation before the milling.")); return false; }
    const Wait wait;
    Workpiece w;
    w.stock = shownThreads_.cuts.empty() ? shownStock_ : shownThreads_.solid; // a model gets the plain cylinder, not rings
    // Everything is seen from the spindle that has it.
    const Workpiece design = !shownSub_ ? job_.work : job_.second.part.empty() ? job_.work.flipped(job_.partLength) : job_.second;
    // Turn the many small steps back into lines and exact arcs.
    std::vector<Point> corners;
    for (const Polyline& p : design.part) corners.insert(corners.end(), p.begin(), p.end());
    std::vector<double> radii;
    for (const Tool& t : job_.tools) if (t.noseRadius > 0 && std::ranges::find(radii, t.noseRadius) == radii.end()) radii.push_back(t.noseRadius);
    if (corners.size() > 2000) corners.clear();
    std::vector<Profile> loops;
    for (Polyline p : w.stock) {
        if (p.size() < 3 || std::abs(area({p})) < 1e-3) continue;
        p.push_back(p.front());
        loops.push_back(fitArcs(p, design.arcs, corners, radii, 0.0025));
    }
    // Separate pieces, as after a cut-off, become separate models.
    std::vector<std::vector<Profile>> pieces;
    for (const Profile& loop : loops) {
        const Polyline line = toPolyline(loop, 0.01);
        if (area({line}) > 0 || pieces.empty()) { pieces.push_back({loop}); continue; }
        std::size_t owner = pieces.size() - 1;
        for (std::size_t k = 0; k < pieces.size(); ++k) if (strictlyInside({toPolyline(pieces[k][0], 0.01)}, line.front())) owner = k;
        pieces[owner].push_back(loop);
    }
    std::vector<TopoDS_Shape> made;
    for (const auto& piece : pieces) {
        auto s = cad::revolve(piece, 360.0, doc_.state().planes[shownSub_ ? kSecondPlane : 0]);
        if (!s) { error(s.error()); return false; }
        made.push_back(*s);
    }
    doc_.edit(tr("Make model"), [&](State& s) { for (const auto& m : made) s.addBody(tr("Simulated stock"), m, shownSub_); });
    sim_->close(); // the models are hidden while the simulation is shown
    return !made.empty();
}
