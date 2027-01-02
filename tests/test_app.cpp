// Drives the real window: import, workgroups, stock, moving, simulation, posting.
// Needs a display; run it with xvfb-run to keep it off the desktop.
#include "editor.hpp"
#include "posted.hpp"
#include "graphics_card.hpp"
#include "hole_recipe_ui.hpp"
#include "mainwindow.hpp"
#include "measure_picture.hpp"
#include "mill_form.hpp"
#include "own_start.hpp"
#include "part_files.hpp"
#include "theme.hpp"
#include "turn_picture.hpp"
#include "units.hpp"
#include "cad/triangles.hpp"
#include "core/offset.hpp"
#include "core/turning.hpp"
#include <QGroupBox>
#include <QClipboard>
#include <QHeaderView>
#include <QSizeGrip>
#include <QSplitter>
#include <QScreen>
#include <QWheelEvent>
#include <QTreeWidget>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonDocument>
#include <QCheckBox>
#include <QComboBox>
#include <QElapsedTimer>
#include <QSaveFile>
#include <QStatusBar>
#include <QDialogButtonBox>
#include <QHelpEvent>
#include <QInputDialog>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRep_Builder.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepPrimAPI_MakeSphere.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <QMenuBar>
#include <QScrollBar>
#include <QMessageBox>
#include <QMimeData>
#include <QDragEnterEvent>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QStatusBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextBrowser>
#include <QTextDocument>
#include <QToolTip>
#include <clocale>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QFormLayout>
#include <QSignalSpy>
#include <QTest>
#include <QTimer>
#include <QListWidget>
#include <QToolBar>
#include <QToolButton>
#include <QTranslator>

using namespace nc;

namespace {
// The program itself has no tools; these are the ones the tests work with.
std::vector<Tool> testTools() {
    const auto make = [](int n, ToolKind k, const char* code, double lead, const char* style, double b, Rotation r) {
        Tool t;
        t.number = n; t.name = code; t.kind = k; t.bAxis = b; t.rotation = r;
        applyInsertCode(t, code);
        if (lead > 0) { t.leadAngle = lead; t.style = style; }
        return t;
    };
    using enum ToolKind;
    std::vector<Tool> v{
        make(1, Outside, "CNMG 120412", 95, "L", 45, Rotation::Ccw),
        make(7, Outside, "CNMG 120404", 95, "L", 45, Rotation::Ccw),
        make(18, Outside, "VBMT 160404", 93, "J", 0, Rotation::Cw),
        make(12, Groove, "GROOVE 3 MM R0.2", 0, "", 0, Rotation::Ccw),
        make(17, Inside, "DCMT 11T308", 93, "J", 0, Rotation::Cw),
        make(16, Inside, "DCMT 11T304", 93, "J", 0, Rotation::Cw),
        make(20, Thread, "16ER AG60", 0, "", 0, Rotation::Cw),
        make(21, ThreadInside, "16IR AG60", 0, "", 0, Rotation::Cw),
        make(66, Drill, "D25 DRILL", 0, "", 0, Rotation::Cw),
    };
    v[3].noseRadius = 0.2; v[3].edgeLength = 20;
    v[8].diameter = 25; v[8].pointAngle = 140; v[8].noseRadius = 0; v[8].edgeLength = 60;
    for (Tool& t : v) { t.tile = t.number; t.fitHolder(); }
    std::ranges::sort(v, {}, &Tool::tile);
    return v;
}
} // namespace

class AppTest : public QObject {
    Q_OBJECT
    Document doc;
    std::unique_ptr<MainWindow> w;
    QTranslator nb;
    QTemporaryDir dir;

    void shot(const char* name) {
        const QByteArray to = qgetenv("NORDCAM_SHOTS");
        QTest::qWait(150);
        if (!to.isEmpty()) QProcess::execute("import", {"-window", "root", QString::fromUtf8(to) + "/" + name + ".png"});
    }
    // An unexpected message box would block the test for ever.
    void closeBoxes(QStringList* seen) {
        auto* t = new QTimer(this);
        connect(t, &QTimer::timeout, this, [this, seen] {
            if (auto* b = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                *seen << b->text();
                QAbstractButton* yes = b->button(answer);
                if (!press.isEmpty()) for (auto* one : b->buttons()) if (one->text() == press) yes = one;
                if (yes) yes->click(); else b->reject();
            }
        });
        t->start(50);
    }
    QStringList boxes;
    QMessageBox::StandardButton answer{QMessageBox::NoButton}; // what the boxes are answered with; else with escape
    QString press; // ... or the text of the button
    // The picture with measures that is seen in a window. It is no QObject class of its own.
    static MeasurePicture* pictureIn(QWidget* in) {
        for (auto* c : in->findChildren<QWidget*>()) if (auto* m = dynamic_cast<MeasurePicture*>(c); m && m->isVisible()) return m;
        return nullptr;
    }
    static Segment line(double z0, double d0, double z1, double d1) { return {{z0, d0 / 2}, {z1, d1 / 2}, {}, false}; }
    void draw(const Profile& p) { doc.edit("draw", [&](State& n) { n.pen().shape(p); }); }

    void hub() {
        // A hub in front of a flange, with a flat on its side that has holes in it. Only the flange stands beside it.
        doc.edit("part", [&](State& s) {
            s.setup.stockDiameter = 170; s.setup.partLength = 72; s.setup.faceAllowance = 0;
            Tool end; end.number = end.tile = 41; end.kind = ToolKind::Mill; end.setMillForm(MillForm::End); end.diameter = 16; end.name = "D16 END"; end.fitMill(); end.fitHolder();
            s.tools.push_back(end);
            const auto round = [](double r, double z0, double z1) { return BRepPrimAPI_MakeCylinder(gp_Ax2({0, 0, z0}, gp_Dir(0, 0, 1)), r, z1 - z0).Shape(); };
            const auto across = [](double y, double z, double r, double deep) { return BRepPrimAPI_MakeCylinder(gp_Ax2({-60, y, z}, gp_Dir(1, 0, 0)), r, deep).Shape(); };
            TopoDS_Shape b = BRepAlgoAPI_Fuse(round(70, -32, 0), round(85, -72, -32)).Shape();
            b = BRepAlgoAPI_Cut(b, round(30, -110, 10)).Shape();
            b = BRepAlgoAPI_Cut(b, BRepPrimAPI_MakeBox(gp_Pnt(-90, -100, -32), gp_Pnt(-55, 100, 10)).Shape()).Shape();
            b = BRepAlgoAPI_Cut(b, across(0, -14, 9, 40)).Shape();
            for (const double y : {-28.0, 28.0}) for (const double z : {-7.0, -25.0}) b = BRepAlgoAPI_Cut(b, across(y, z, 2.5, 20)).Shape();
            s.addBody("Hub", b);
        });
    }

private slots:
    void initTestCase() {
        for (const char* l : {"nb_NO.UTF-8", "de_DE.UTF-8", "Norwegian"}) if (std::setlocale(LC_NUMERIC, l)) break; // decimal comma, as on the user's desktop
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName("NordCAMTest");
        QCoreApplication::setApplicationName("NordCAMTest");
        QLocale::setDefault(QLocale::c());
        QVERIFY(nb.load(NORDCAM_QM));
        if (qgetenv("NORDCAM_LANG") != "en") qApp->installTranslator(&nb); // English for pictures to the wiki
        if (const int size = qEnvironmentVariableIntValue("NORDCAM_TEXT")) { QFont f = QApplication::font(); f.setPointSize(size); QApplication::setFont(f); } // what the desktop asks for
        applyTheme(*qApp, qEnvironmentVariable("NORDCAM_THEME", "dark"));
        QSettings().remove("window"); // the pictures have the same size every time
        for (const char* old : {"/recovery", "/versions"}) QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + old).removeRecursively(); // from a run that was stopped
        // The tests change the MDD, so they have a folder of their own.
        machineDir() = dir.filePath("mdd");
        QVERIFY(QDir().mkpath(machineDir()));
        jawDir() = dir.filePath("jaws");
        QVERIFY(QFile::copy(NORDCAM_MDD "/" + Setup{}.machine, machineFile(Setup{}.machine)));
        w = std::make_unique<MainWindow>(doc);
        w->show();
        QVERIFY(QTest::qWaitForWindowExposed(w.get()));
        closeBoxes(&boxes);
        // The 3D view must fill its widget, also after a resize.
        w->resize(1300, 820);
        QTest::qWait(400);
        const QString image = dir.filePath("view.png");
        if (!w->viewer()->saveImage(image)) return; // no image support in this Open CASCADE
        const QSize want = w->viewer()->size() * w->viewer()->devicePixelRatioF();
        QCOMPARE(QImage(image).size(), want);
        w->resize(1440, 900);
        QTest::qWait(300);
    }
    void init() {
        doc.reset();
        QVERIFY(doc.state().tools.empty());
        doc.edit("tools", [](State& s) { s.tools = testTools(); });
        if (w) {
            for (Palette* p : w->findChildren<Palette*>()) p->close();
            w->waitForPaths(); // the toolpaths of the last test are not to be seen in this one
        }
        boxes.clear();
        answer = QMessageBox::NoButton;
        press.clear();
    }
    void cleanup() { QVERIFY2(boxes.isEmpty(), qPrintable(boxes.join("; "))); }

    void workgroupsAsPartAndStock() {
        // Part in workgroup 1: a stepped shaft, open towards the centre line.
        draw({line(0, 40, -30, 40), line(-30, 40, -30, 70), line(-30, 70, -60, 70)});
        w->selectGroup(1);
        QVERIFY(w->usePart());
        QCOMPARE(doc.state().setup.partLength, 60.0);
        // Stock in workgroup 2: a forged blank, larger all round.
        w->newGroup("Smidd emne");
        draw({line(3, 48, -27, 48), line(-27, 48, -27, 78), line(-27, 78, -90, 78)});
        w->selectGroup(2);
        QVERIFY(w->useStock());
        const auto b = bounds(doc.state().job().work.stock);
        QCOMPARE(b->zMax, 3.0);
        QCOMPARE(b->xMax, 39.0);
        QCOMPARE(doc.state().stockFrom, Source::Workgroup);
        // Moving the stock geometry moves the stock.
        MoveValues v;
        v.offset[0] = 1;
        w->selectGroup(2);
        w->moveSelection(v);
        QCOMPARE(bounds(doc.state().job().work.stock)->zMax, 4.0);
        doc.undo();
        QCOMPARE(bounds(doc.state().job().work.stock)->zMax, 3.0);

        doc.edit("ops", [](State& s) {
            Operation face; face.approach = Approach::Face; face.finishStock = 0; face.limits.zEnd = 0; face.comment = "FACE";
            Operation od; od.finishStock = 0.2; od.limits.zEnd = -60; od.comment = "ROUGH";
            Operation fin; fin.process = Process::Contour; fin.toolId = 1; fin.feed = 0.12; fin.limits.zEnd = -60; fin.comment = "FINISH";
            s.operations = {face, od, fin};
            int n = 0;
            for (Operation& o : s.operations) { o.tile = ++n; o.coolants = {{"high", "10 bar"}}; }
        });
        w->waitForPaths();
        QCOMPARE(w->results().size(), 3u);
        for (const auto& r : w->results()) { QVERIFY2(r.error.empty(), r.error.c_str()); QVERIFY2(r.problems.empty(), r.problems.empty() ? "" : r.problems[0].c_str()); }
        shot("baner");
        w->setPlayback(w->playbackLength() / 2);
        w->viewer()->clearSelection();
        shot("simulering"); // in English it is the picture in the wiki

        // The simulated stock becomes a model, which can be stock for the next setup.
        w->setPlayback(w->playbackLength());
        QVERIFY(w->stockToModel());
        QCOMPARE(doc.state().bodies.size(), 1u);
        const auto e = cad::extents(doc.state().bodies[0].shape);
        QVERIFY2(std::abs(e.hi.Z()) < 0.01, qPrintable(QString::number(e.hi.Z())));
        const double turned = std::numbers::pi * (20 * 20 * 30 + 35 * 35 * 30) + std::numbers::pi * 39 * 39 * 30;
        const double got = cad::volume(doc.state().bodies[0].shape);
        QVERIFY2(std::abs(got - turned) / turned < 0.005, qPrintable(QString("%1 / %2").arg(got).arg(turned)));
        w->selectBody(doc.state().bodies[0].uid);
        QVERIFY(w->useStock());
        QVERIFY(std::abs(bounds(doc.state().job().work.stock)->zMax) < 0.01);

        // Post, save and open again.
        const QString nc = dir.filePath("test.EIA");
        doc.undo(); doc.undo();
        QVERIFY(w->post(nc));
        QFile f(nc);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray text = f.readAll();
        if (const QByteArray keep = qgetenv("NORDCAM_SHOTS"); !keep.isEmpty()) { QFile::remove(keep + "/test.EIA"); QFile::copy(nc, keep + "/test.EIA"); }
        QVERIFY2(!QString(text).contains(QRegularExpression("\\d,")), "decimal comma in the NC code");
        QVERIFY(text.contains("G96") && text.contains("M30") && text.contains("G53X0.Y0."));
        doc.redo();
        const QString project = dir.filePath("test.ncam");
        QCOMPARE(doc.save(project), QString());
        const State before = doc.state();
        QCOMPARE(doc.load(project), QString());
        const State& s = doc.state();
        QCOMPARE(s.sketch.items.size(), before.sketch.items.size());
        QCOMPARE(s.operations[0], before.operations[0]);
        QCOMPARE(s.groups[1].name, before.groups[1].name);
        QCOMPARE(s.stockFrom, before.stockFrom);
        QCOMPARE(s.operations.size(), 3u);
        QCOMPARE(s.bodies.size(), 1u);
        w->waitForPaths();
        QVERIFY(w->post(dir.filePath("again.EIA")));
        QFile g(dir.filePath("again.EIA"));
        QVERIFY(g.open(QIODevice::ReadOnly));
        QCOMPARE(withoutOrigin(g.readAll()), withoutOrigin(text));
    }

    void moveModelsAndGeometryInEveryAxis() {
        doc.edit("two", [](State& s) { s.addBody("A", *cad::box(10, 20, 30, {0, 0, 0})); s.addBody("B", *cad::cylinder(20, 40, -40)); });
        const Uid a = doc.state().bodies[0].uid;
        // H = Z, V = X, D = Y in the lathe plane.
        MoveValues v;
        v.offset = {5, 6, 7};
        w->selectBody(a);
        w->moveSelection(v);
        auto e = cad::extents(doc.state().body(a)->shape);
        QVERIFY(std::abs(e.lo.Z() - 5) < 1e-3 && std::abs(e.lo.X() - 6) < 1e-3 && std::abs(e.lo.Y() - 7) < 1e-3);
        v = {};
        v.angle[0] = 90; // around Z: the 10 x 20 section turns
        w->selectBody(a);
        w->moveSelection(v);
        e = cad::extents(doc.state().body(a)->shape);
        QVERIFY(std::abs(e.hi.X() - e.lo.X() - 20) < 1e-3 && std::abs(e.hi.Z() - e.lo.Z() - 30) < 1e-3);
        v = {};
        v.offset[0] = 50;
        v.copies = 3;
        w->selectBody(a);
        w->moveSelection(v);
        QCOMPARE(doc.state().bodies.size(), 5u);

        // Geometry: inside the plane it stays put in it, out of the plane it gets its own.
        draw({line(0, 20, -10, 20), Segment{{-10, 10}, {-15, 15}, Point{-10, 15}, false}});
        w->selectGroup(1);
        v = {};
        v.offset = {-5, 5, 0};
        w->moveSelection(v);
        QCOMPARE(doc.state().planes.size(), 6u);
        const auto shape = [&] { return doc.state().sketch.shapes(1).front(); };
        // A shape may be listed from either end; find the end that was drawn first.
        const auto last = [&](Point start) { const auto s = shape(); return distance(s.front().a, start) < 1e-6 ? s.back().b : s.front().a; };
        QVERIFY(std::min(distance(shape().front().a, {-5, 15}), distance(shape().back().b, {-5, 15})) < 1e-9);
        const State& s0 = doc.state();
        const gp_Pnt p0 = s0.planes[0].at(last({-5, 15}));
        v = {};
        v.offset[2] = 12;
        v.angle[1] = 30;
        w->selectGroup(1);
        w->moveSelection(v);
        QCOMPARE(doc.state().planes.size(), 7u);
        const State& s = doc.state();
        const gp_Pnt p1 = s.planes[6].at(last({-5, 15}));
        // Turned 30 degrees around X, then 12 along Y; H, V, D is right-handed.
        gp_Trsf t;
        t.SetRotation(gp_Ax1(gp_Pnt(0, 0, 0), gp_Dir(1, 0, 0)), radians(30));
        QVERIFY(p1.Distance(p0.Transformed(t).Translated(gp_Vec(0, 12, 0))) < 1e-6);
        shot("flytting");
    }

    void geometryOutOfModel() {
        doc.edit("shaft", [](State& s) { s.addBody("Aksel", *cad::revolve({{line(0, 0, 0, 40), line(0, 40, -30, 40), line(-30, 40, -30, 70), line(-30, 70, -60, 70), line(-60, 70, -60, 0), line(-60, 0, 0, 0)}})); });
        w->selectBody(doc.state().bodies[0].uid);
        w->takeGeometry(Take::Spun);
        QVERIFY(!doc.state().sketch.items.empty());
        const auto o = groupOutline(doc.state(), 1);
        QVERIFY(o.has_value());
        QVERIFY(std::abs(area(o->region) - (20 * 30 + 35 * 30)) < 0.01);
        w->selectGroup(1);
        QVERIFY(w->usePart());
        w->newGroup({});
        doc.edit("across", [](State& s) { Cs c; c.name = "XY"; c.origin = gp_Pnt(0, 0, -10); c.h = gp_Dir(1, 0, 0); c.v = gp_Dir(0, 1, 0); s.planes.push_back(c); s.activePlane = 6; });
        w->selectBody(doc.state().bodies[0].uid);
        w->takeGeometry(Take::Section);
        double r = 0;
        for (const auto& e : doc.state().sketch.items) if (e.group == 2 && e.kind == Kind::Circle) r = e.radius;
        QVERIFY(std::abs(r - 20) < 1e-6);
        shot("geometri");
    }

    void privatePart() {
        const QString step = QStringLiteral(NORDCAM_PRIVATE "/Test.STEP");
        if (!QFile::exists(step)) QSKIP("private model not present");
        QVERIFY(w->importModel(step));
        w->selectBody(doc.state().bodies[0].uid);
        QVERIFY(w->usePart());
        doc.edit("ops", [](State& s) {
            s.setup.stockDiameter = 172; s.setup.faceAllowance = 4;
            Operation face; face.approach = Approach::Face; face.limits.zEnd = 0; face.comment = "PLAN";
            Operation od; od.finishStock = 0.2; od.depthOfCut = 2.4; od.limits.zEnd = -40; od.limits.xMin = 62.5; od.comment = "GROV";
            Operation fin; fin.process = Process::Contour; fin.toolId = 1; fin.feed = 0.12; fin.limits.zEnd = -39; fin.comment = "SLETT";
            s.operations = {face, od, fin};
            int n = 0;
            for (Operation& o : s.operations) { o.tile = ++n; o.coolants = {{"high", "10 bar"}}; }
        });
        w->waitForPaths();
        for (const auto& r : w->results()) { QVERIFY2(r.error.empty(), r.error.c_str()); QVERIFY(r.problems.empty()); }
        shot("ekte_del");
        w->setPlayback(w->playbackLength());
        shot("ekte_del_simulert");
    }

    void editorChoiceIsUsed() {
#ifndef _WIN32
        // A stand-in editor that writes down the arguments it was given.
        QFile script(dir.filePath("my editor.sh"));
        QVERIFY(script.open(QIODevice::WriteOnly));
        script.write("#!/bin/sh\nprintf '%s|' \"$@\" > \"$(dirname \"$0\")/args\"\n");
        script.close();
        script.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        const QString nc = dir.filePath("a part.EIA");
        const auto args = [&] { QFile f(dir.filePath("args")); return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString(); };
        QSettings().setValue("editor", "chiphappens");
        QSettings().setValue("chiphappens", script.fileName());
        QCOMPARE(openInEditor(nc, w.get()), QString());
        QTRY_COMPARE(args(), nc + "|");
        QSettings().setValue("editor", "custom");
        QSettings().setValue("customEditor", "\"" + script.fileName() + "\" --line 1 {file} -x");
        QCOMPARE(openInEditor(nc, w.get()), QString());
        QTRY_COMPARE(args(), "--line|1|" + nc + "|-x|");
        QSettings().setValue("customEditor", "");
        QVERIFY(!openInEditor(nc, w.get()).isEmpty());
        QSettings().clear();
#endif
    }

    // From an empty part to a program, the way it is done by hand.
    void drawConnectDoItRedo() {
        GeometryUi* g = w->geometry();
        g->palette()->open();
        // Three endless lines, connected into a stepped shaft.
        g->press("line");
        shot("geometripalett");
        g->press("l_axis");
        g->form()->set("way", 0);
        g->form()->set("at", 40);
        QVERIFY(g->form()->apply(true));
        g->form()->set("at", 70);
        QVERIFY(g->form()->apply(true));
        g->form()->set("way", 1);
        g->form()->set("at", 0);
        QVERIFY(g->form()->apply(true));
        g->form()->set("at", -30);
        QVERIFY(g->form()->apply(true));
        g->form()->set("at", -60);
        QVERIFY(g->form()->apply(false));
        QVERIFY(!g->form()->isVisible());
        QCOMPARE(doc.state().sketch.items.size(), 5u);
        const auto join = [&](int a, int b) { w->viewer()->select({a, b}); g->press("connect"); };
        join(3, 1); join(1, 4); join(4, 2); join(2, 5);
        QCOMPARE(doc.state().sketch.connected(1).features.size(), 5u);
        // The two outer lines get an end from the axis, and a corner gets a fillet.
        doc.edit("ends", [](State& s) { const int a = s.pen().line(Point{0, 0}, 0.0); QCOMPARE(s.sketch.connect({a, 3}).result, Connection::Done); QCOMPARE(s.sketch.connect({a, 5}).result, Connection::Done); });
        int corner = 0;
        for (const Element& e : doc.state().sketch.items) if (e.kind == Kind::Point && distance(e.p, {-30, 20}) < 1e-6) corner = e.id;
        w->viewer()->select({corner});
        g->press("corner");
        g->press("f_fillet");
        g->form()->set("size", 2);
        QVERIFY2(g->form()->apply(false), qPrintable(g->form()->problem()));
        shot("tegnet");

        // Two processes with their tools dropped on the process list, and Do It.
        doc.edit("stock", [](State& s) { s.setup.stockDiameter = 75; s.setup.partLength = 60; });
        w->camPalette()->open();
        w->placeTool(1, 1);
        QVERIFY(!doc.state().processes[0].hasProcess);
        w->placeProcess(Process::Rough, 1);
        QVERIFY(w->processPalette()->isVisible());
        w->placeProcess(Process::Contour, 2);
        w->viewer()->select({1});
        g->selectShape(1);
        shot("prosess");
        w->processPalette()->close();
        // The closed outline has its bottom on the axis; the cut goes along the rest of it.
        QVERIFY(w->doIt());
        QCOMPARE(doc.state().operations.size(), 2u);
        QCOMPARE(w->operationList()->selection().size(), 2u);
        QVERIFY(doc.state().operations[0].link == doc.state().operations[1].link);
        w->waitForPaths();
        for (const auto& r : w->results()) { QVERIFY2(r.error.empty(), r.error.c_str()); QVERIFY(!r.path.moves.empty()); }
        shot("do_it");

        // Back to the processes, another depth of cut, and Redo in the same places.
        w->clearProcesses();
        QVERIFY(doc.state().processes.empty());
        w->openOperation(1);
        QCOMPARE(doc.state().processes.size(), 2u);
        QVERIFY(!w->viewer()->selection().geometry.empty());
        const auto before = w->results()[0].path.moves.size();
        w->processPalette()->close();
        doc.edit("depth", [](State& s) { s.processes[0].op.depthOfCut = 5; });
        w->operationList()->select({1, 2});
        QVERIFY(w->doIt(true));
        QCOMPARE(doc.state().operations.size(), 2u);
        w->waitForPaths();
        QVERIFY(w->results()[0].path.moves.size() < before);

        // New operations go to the line that was clicked between two tiles, and the next ones after them.
        auto* list = w->operationList();
        const QPoint line = (list->centre(1) + list->centre(2)) / 2;
        QTest::mouseClick(list->canvas(), Qt::LeftButton, {}, line);
        QCOMPARE(list->insertAt(), 2);
        QTest::qWait(50);
        shot("legg_inn_her");
        const int first = doc.state().operations[0].id, link = doc.state().operations[0].link;
        QVERIFY(w->doIt());
        QCOMPARE(doc.state().operations.size(), 4u);
        QCOMPARE(doc.state().operations[0].id, first);
        QCOMPARE(doc.state().operations[0].link, link);
        QVERIFY(doc.state().operations[1].link != link && doc.state().operations[2].link != link);
        QCOMPARE(doc.state().operations[3].link, link);
        for (int i = 0; i < 4; ++i) QCOMPARE(doc.state().operations[static_cast<std::size_t>(i)].tile, i + 1);
        QCOMPARE(list->insertAt(), 4);
        w->waitForPaths();
        shot("lagt_inn");
        QTest::mouseClick(list->canvas(), Qt::LeftButton, {}, (list->centre(3) + list->centre(4)) / 2); // again: last
        QCOMPARE(list->insertAt(), 0);
        doc.undo();
        QCOMPARE(doc.state().operations.size(), 2u);
        // Only the selected operations show their paths.
        w->waitForPaths();
        list->select({1});
        QCOMPARE(w->viewer()->shownPaths(), 1u);
        list->select({});
        QCOMPARE(w->viewer()->shownPaths(), 0u);
        shot("ingen_baner");
        list->select({1, 2});

        // Tiles: moving pushes the others down, and the trash removes.
        emit w->operationList()->dropped("operation", {2}, 1, Qt::NoModifier);
        QCOMPARE(doc.state().operations[0].process, Process::Contour);
        emit w->toolList()->dropped("tool", {1}, 40, Qt::NoModifier);
        QCOMPARE(std::ranges::count(doc.state().tools, 40, &Tool::tile), 1);
        w->camPalette()->close();
    }

    // Selecting with real mouse clicks, as the user does it.
    void clicksSelectGeometry() {
        Viewer* v = w->viewer();
        GeometryUi* g = w->geometry();
        const auto at = [&](Point p) { return v->onScreen(doc.state().plane().at(p)); };
        const auto click = [&](Point p, Qt::KeyboardModifiers m = {}, Qt::MouseButton b = Qt::LeftButton) {
            QVERIFY(v->rect().contains(at(p)));
            QTest::mouseMove(v, at(p));
            QTest::mouseClick(v, b, m, at(p));
        };
        using Ids = std::vector<int>;
        const auto chosen = [&] { Ids i = v->selection().geometry; std::ranges::sort(i); return i; };
        for (const bool onModel : {false, true}) for (const bool straight : {false, true}) {
            doc.reset();
            int a = 0, b = 0, c = 0, p = 0;
            doc.edit("lines", [&](State& n) {
                if (onModel) n.addBody("bar", *cad::cylinder(90, 80, -80));
                a = n.pen().line({0, 20}, 0);
                b = n.pen().line({-30, 0}, std::acos(0.0));
                c = n.pen().circle({-30, 20}, 35);
                p = n.pen().point({-10, 5});
            });
            if (straight) v->lookAt(doc.state().plane()); else v->setView(gp_Dir(0.45, 1, 0.55), gp_Dir(1, 0, 0));
            QTest::qWait(50);
            click({-15, 20});
            QCOMPARE(chosen(), Ids{a});
            if (onModel) { click({-20, 13}); QCOMPARE(v->selection().bodies.size(), 1u); QCOMPARE(chosen(), Ids{}); }
            click({-30, 5});
            QCOMPARE(chosen(), Ids{b});
            click({-30 + 35 * std::sqrt(0.5), 20 + 35 * std::sqrt(0.5)});
            QCOMPARE(chosen(), Ids{c});
            click({-10, 5});
            QCOMPARE(chosen(), Ids{p});
            click({-15, 20});
            click({-30, 5}, Qt::ControlModifier);
            QCOMPARE(chosen(), (Ids{a, b}));
            g->press("connect");
            QVERIFY(doc.state().sketch.connected(a).features.size() == 2);
            QTest::qWait(50);
            // The corner itself, and what is left of a line, can be selected too.
            click({-30, 20});
            QCOMPARE(chosen().size(), 1u);
            QCOMPARE(doc.state().sketch.find(chosen()[0])->state(), PointState::Connector);
        }
        // Lines drawn with the mouse: right-click ends, and then clicks select.
        doc.reset();
        doc.edit("frame", [](State& n) { n.pen().circle({-30, 20}, 35); });
        v->lookAt(doc.state().plane());
        g->palette()->open();
        g->press("line");
        g->press("mouse_line");
        click({-40, 10});
        click({-20, 10});
        click({-20, 30});
        click({-20, 30}, {}, Qt::RightButton);
        QCOMPARE(doc.state().sketch.shapes(1).size(), 2u);
        const auto items = doc.state().sketch.items.size();
        click({-30, 10});
        QCOMPARE(doc.state().sketch.items.size(), items);
        QCOMPARE(chosen().size(), 1u);
    }
    void measuringWithTheMouse() {
        Viewer* v = w->viewer();
        GeometryUi* g = w->geometry();
        const auto at = [&](Point p) { return v->onScreen(doc.state().plane().at(p)); };
        const auto click = [&](QPoint p, Qt::MouseButton b = Qt::LeftButton, Qt::KeyboardModifiers m = {}) { QTest::mouseMove(v, p); QTest::mouseClick(v, b, m, p); };
        const auto dims = [&]() -> const std::vector<Dimension>& { return doc.state().dimensions; };
        const auto text = [&](std::size_t i) { return measure(doc.state(), dims()[i])->text; };
        draw({line(0, 0, 0, 40), line(0, 40, -30, 40), line(-30, 40, -30, 70), line(-30, 70, -60, 70)});
        v->lookAt(doc.state().plane());
        v->zoom(0.6);
        QTest::qWait(100);
        g->dimensions()->open();
        // The function first, then the point, then the place.
        g->press("dim_point");
        QTest::mouseMove(v, at({0, 20}));
        shot("maal_peker");
        click(at({0, 20}));
        QVERIFY(dims().empty());
        QTest::mouseMove(v, at({12, 30}));
        shot("maal_plasseres");
        click(at({12, 30}));
        QCOMPARE(dims().size(), 1u);
        QVERIFY(distance(dims()[0].at, {12, 30}) < 1);
        QCOMPARE(text(0), QString("Z0  X⌀40"));
        // It stays on for the next point.
        click(at({-30, 35}));
        click(at({-20, 50}));
        QCOMPARE(dims().size(), 2u);
        g->press("dim_h"); // two points
        click(at({0, 20}));
        QCOMPARE(dims().size(), 2u);
        click(at({-30, 35}));
        click(at({-15, -8}));
        QCOMPARE(dims().size(), 3u);
        QCOMPARE(text(2), QString("30"));
        click(at({-45, 35})); // a line with two ends is enough
        click(at({-45, 48}));
        QCOMPARE(dims().size(), 4u);
        click(at({30, -15}), Qt::RightButton);
        // The function is off: a click selects, a drag moves.
        const auto label = [&](std::size_t i) { return at(dims()[i].at) + QPoint(6, -4); };
        click(label(2));
        QCOMPARE(v->selection().dimensions, std::vector<int>{dims()[2].id});
        w->selectGroup(1); // that is about the geometry
        QVERIFY(v->selection().dimensions.empty());
        v->clearSelection();
        click(label(2));
        QCOMPARE(v->selection().dimensions, std::vector<int>{dims()[2].id});
        const auto drag = [&](QPoint from, QPoint to) {
            QTest::mousePress(v, Qt::LeftButton, {}, from);
            for (int i = 1; i <= 5; ++i) QTest::mouseMove(v, from + (to - from) * i / 5);
        };
        drag(label(2), at({-15, -20}));
        // The window system may deliver an older move, from before the button was pressed. It is not a part of the drag.
        QCursor::setPos(v->mapToGlobal(label(2) + QPoint(3, 3)));
        shot("maal_flyttes");
        QTest::mouseRelease(v, Qt::LeftButton, {}, at({-15, -20}));
        QVERIFY(std::abs(dims()[2].at.x + 20) < 1.5);
        shot("maal");
        // Delete key, and undo.
        click(label(2));
        click(label(3), Qt::LeftButton, Qt::ControlModifier);
        QCOMPARE(v->selection().dimensions.size(), 2u);
        QTest::keyClick(v, Qt::Key_Delete);
        QTRY_COMPARE(dims().size(), 2u);
        QCOMPARE(dims().size(), 2u);
        QCOMPARE(doc.state().sketch.shapes(1).size(), 1u); // the geometry is still there
        doc.undo();
        QCOMPARE(dims().size(), 4u);
        // Onto the trash.
        auto* trash = w->findChild<Trash*>();
        const QPoint bin = v->mapFromGlobal(trash->mapToGlobal(trash->rect().center()));
        const int gone = dims()[1].id;
        drag(label(1), bin);
        QTest::mouseRelease(v, Qt::LeftButton, {}, bin);
        QCOMPARE(dims().size(), 3u);
        QVERIFY(std::ranges::none_of(dims(), [&](const Dimension& d) { return d.id == gone; }));
        // Selecting first still works.
        v->clearSelection();
        click(at({-30, 20}));
        g->press("dim_ov");
        QCOMPARE(dims().size(), 4u);
        QCOMPARE(text(3), QString("⌀40"));
    }
    // Turning and facing in the same process list, on the whole shape.
    void facingStopsAtTheFrontFace() {
        draw({line(0, 0, 0, 40), line(0, 40, -30, 40), line(-30, 40, -30, 70), line(-30, 70, -60, 70)});
        doc.edit("processes", [](State& s) {
            s.setup.stockDiameter = 80; s.setup.partLength = 60;
            ProcessTile a{1, true, true, {}}, b{2, true, true, {}};
            a.op.approach = Approach::Face; b.op.approach = Approach::Outside;
            s.processes = {a, b};
        });
        w->viewer()->select(doc.state().sketch.connected(1).features);
        QVERIFY(w->doIt());
        w->waitForPaths();
        const auto lowest = [&](std::size_t i) { double z = 1e9; for (const Move& m : w->results()[i].path.moves) z = std::min(z, m.to.z); return z; };
        QCOMPARE(doc.state().operations.size(), 2u);
        QVERIFY2(std::abs(lowest(0)) < 1e-3, qPrintable(QString::number(lowest(0))));
        QVERIFY(lowest(1) < -50);
    }
    // A model with a bore, a groove and an undercut-free outside: no geometry is drawn.
    static TopoDS_Shape bushing() {
        const Profile p{line(0, 20, 0, 40), line(0, 40, -30, 40), line(-30, 40, -30, 70), line(-30, 70, -40, 70), line(-40, 70, -40, 60), line(-40, 60, -45, 60), line(-45, 60, -45, 70),
                        line(-45, 70, -60, 70), line(-60, 70, -60, 20), line(-60, 20, 0, 20)};
        return *cad::revolve({p});
    }
    static TopoDS_Shape faceAt(const TopoDS_Shape& s, double z, double r) { // the face with this point in the half section
        for (TopExp_Explorer e(s, TopAbs_FACE); e.More(); e.Next()) {
            const auto t = cad::touched(e.Current());
            double z0 = 1e9, z1 = -1e9, r0 = 1e9, r1 = -1e9;
            for (const Point p : t.points) { z0 = std::min(z0, p.z); z1 = std::max(z1, p.z); r0 = std::min(r0, p.x); r1 = std::max(r1, p.x); }
            if (z > z0 - 1e-6 && z < z1 + 1e-6 && r > r0 - 1e-6 && r < r1 + 1e-6) return e.Current();
        }
        return {};
    }
    // A block with a pocket, four holes that are alike and a wider one, with its top at Z0.
    static TopoDS_Shape block() {
        const auto away = [](const TopoDS_Shape& a, const TopoDS_Shape& b) { return BRepAlgoAPI_Cut(a, b).Shape(); };
        const auto bar = [](double x, double y, double r, double deep) { return BRepPrimAPI_MakeCylinder(gp_Ax2({x, y, 1.0 - deep}, gp_Dir(0, 0, 1)), r, deep).Shape(); };
        TopoDS_Shape s = BRepPrimAPI_MakeBox(gp_Pnt(-50, -40, -30), 100, 80, 30).Shape();
        s = away(s, *cad::extrude({rectangleShape({0, 0}, 40, 30, 5)}, 20, cad::Plane{"XY", {0, 0, -10}, {1, 0, 0}, {0, 1, 0}}));
        for (const double x : {-40.0, 40.0}) for (const double y : {-30.0, 30.0}) s = away(s, bar(x, y, 4, 16));
        return away(s, bar(0, 28, 6, 40));
    }
    void pickingOnAModel() {
        doc.edit("model", [](State& s) { s.setup.stockDiameter = 130; s.addBody("Block", block()); });
        const Uid uid = doc.state().bodies[0].uid;
        auto* v = w->viewer();
        v->clearSelection();
        v->setPickMode(PickMode::Auto);
        v->setView(gp_Dir(0.3, -0.25, 1), gp_Dir(0, 1, 0));
        v->fitAll();
        QTest::qWait(200);
        const auto move = [&](const gp_Pnt& p) { QTest::mouseMove(v, v->onScreen(p) + QPoint(3, 0)); QTest::mouseMove(v, v->onScreen(p)); QTest::qWait(20); };
        const auto click = [&](const gp_Pnt& p, Qt::KeyboardModifiers m = {}) { move(p); QTest::mouseClick(v, Qt::LeftButton, m, v->onScreen(p)); };
        const auto twice = [&](const gp_Pnt& p) { click(p); QTest::mouseDClick(v, Qt::LeftButton, {}, v->onScreen(p)); };
        const auto shapes = [&] { return v->selection().shapes; };
        const auto text = [&] { return w->pickBar()->text(); };
        const gp_Pnt floor(5, 0, -10), wall(-43.8, 30, -3), top(30, 5, 0), nothing(0, 60, 0);

        // Before the click it tells what it is, and after a moment what more there is.
        move(floor);
        QVERIFY(v->hovered() && v->hovered()->shapes.size() == 1);
        QTest::qWait(300);
        shot("valg_mus");
        // One click is the face, two the pocket and three the model.
        click(floor);
        QCOMPARE(shapes().size(), 1u);
        QVERIFY2(text().contains("Z -10") || text().contains(QString::fromUtf8("Z −10")), qPrintable(text()));
        shot("valg_flate");
        twice(floor);
        QCOMPARE(shapes().size(), 9u);
        shot("valg_lomme");
        // The process gets the floor of the pocket, and nothing of its walls.
        for (const bool walls : {false, true}) {
            auto picked = shapes();
            if (walls) std::erase_if(picked, [](const TopoDS_Shape& f) { const auto p = cad::planeFrom(f); return p && p->normal().Z() > 0.9; });
            QCOMPARE(picked.size(), walls ? 8u : 9u);
            const auto lines = millOutlines(doc.state(), picked, Side::Main);
            QVERIFY(lines);
            QCOMPARE(lines->size(), 1u);
            QVERIFY2(isClosed((*lines)[0].line, 1e-3) && std::abs((*lines)[0].height + 10) < 1e-6, qPrintable(QString("%1 %2").arg((*lines)[0].line.size()).arg((*lines)[0].height)));
        }
        QTest::qWait(QApplication::doubleClickInterval() + 50);
        twice(floor);
        QTest::mouseClick(v, Qt::LeftButton, {}, v->onScreen(floor));
        QCOMPARE(v->selection().bodies, std::vector<Uid>{uid});
        QVERIFY(shapes().size() == 1 && shapes()[0].ShapeType() < TopAbs_FACE);

        // A whole hole, and then the ones that are like it.
        QTest::qWait(QApplication::doubleClickInterval() + 50);
        click(wall);
        QVERIFY2(text().contains(QString::fromUtf8("⌀8")), qPrintable(text()));
        const std::size_t one = shapes().size();
        twice(wall);
        QCOMPARE(shapes().size(), 4 * one);
        QVERIFY2(text().startsWith("4 "), qPrintable(text()));
        shot("valg_like_hull");
        const auto holes = millOutlines(doc.state(), shapes(), Side::Main);
        QVERIFY(holes);
        QCOMPARE(holes->size(), 4u);
        QTest::qWait(QApplication::doubleClickInterval() + 50);
        // Ctrl, or Add in the bar, puts one more to it and takes it away again.
        click(top, Qt::ControlModifier);
        QCOMPARE(shapes().size(), 4 * one + 1);
        w->pickBar()->adding()->setChecked(true);
        QTest::qWait(QApplication::doubleClickInterval() + 50);
        click(top);
        QCOMPARE(shapes().size(), 4 * one);
        w->pickBar()->adding()->setChecked(false);
        // A new mode keeps what is selected, and a face is not the model: Delete must leave it.
        w->pickBar()->action(PickMode::Edges)->trigger();
        QCOMPARE(v->pickMode(), PickMode::Edges);
        QCOMPARE(shapes().size(), 4 * one);
        QTest::keyClick(v, Qt::Key_Delete);
        QCOMPARE(doc.state().bodies.size(), 1u);
        w->pickBar()->action(PickMode::Auto)->trigger();
        click(nothing);
        QVERIFY(v->selection().empty());
        QCOMPARE(text(), QString());

        // Tab goes through what is behind, and the click takes that one.
        QTest::qWait(QApplication::doubleClickInterval() + 50);
        move(top);
        QVERIFY(v->manyUnder());
        const Target first = *v->hovered();
        QTest::keyClick(v, Qt::Key_Tab);
        QVERIFY(v->hovered() && !(*v->hovered() == first));
        QTest::qWait(250);
        shot("valg_bak");
        const Target behind = *v->hovered();
        QTest::mouseClick(v, Qt::LeftButton, {}, v->onScreen(top));
        QVERIFY(shapes().size() == behind.shapes.size() && shapes()[0].IsSame(behind.shapes[0]));

        // What waits decides what a click takes: the outline of the pocket for milling, only holes for drilling.
        w->placeProcess(Process::MillContour, 1);
        for (Palette* p : w->findChildren<Palette*>()) p->close();
        QTest::qWait(QApplication::doubleClickInterval() + 50);
        click(gp_Pnt(0, -15, 0));
        QCOMPARE(shapes().size(), 8u);
        for (const TopoDS_Shape& e : shapes()) QCOMPARE(e.ShapeType(), TopAbs_EDGE);
        shot("valg_kontur");
        w->clearProcesses();

        // A box to the right takes what is all inside it, and to the left also what it touches.
        v->setView(gp_Dir(0, 0, 1), gp_Dir(0, 1, 0));
        v->fitAll();
        QTest::qWait(200);
        w->pickBar()->action(PickMode::Holes)->trigger();
        const auto box = [&](const gp_Pnt& a, const gp_Pnt& b) {
            const QPoint from = v->onScreen(a), to = v->onScreen(b);
            QTest::mousePress(v, Qt::LeftButton, {}, from);
            QTest::mouseMove(v, (from + to) / 2);
            QTest::mouseMove(v, to);
            shot("valg_boks");
            QTest::mouseRelease(v, Qt::LeftButton, {}, to);
        };
        box({-47, 37, 0}, {-33, -37, 0});
        QCOMPARE(shapes().size(), 2 * one);
        box({-38, 37, 0}, {-49, -37, 0});
        QCOMPARE(shapes().size(), 2 * one);
        box({-49, 37, 0}, {-38, -37, 0});
        QCOMPARE(shapes().size(), 0u);

        // The list of what the model has.
        w->pickBar()->findChild<QToolBar*>()->actions().last()->trigger();
        auto* tree = w->partList()->tree();
        QVERIFY(w->partList()->isVisible());
        QTreeWidgetItem* line = nullptr;
        for (QTreeWidgetItemIterator i(tree); *i; ++i) if ((*i)->text(0).contains(QString::fromUtf8("⌀8"))) { line = *i; break; }
        QVERIFY(line);
        QCOMPARE(line->text(1), QString("4"));
        QCOMPARE(line->childCount(), 4);
        line->setExpanded(true);
        v->setView(gp_Dir(0.3, -0.25, 1), gp_Dir(0, 1, 0));
        v->fitAll();
        tree->setCurrentItem(line);
        QCOMPARE(shapes().size(), 4 * one);
        shot("valg_liste");
        tree->setCurrentItem(line->child(1));
        QCOMPARE(shapes().size(), one);
        // The list follows a model that is moved while it is open.
        const auto moved = [&](double z) { doc.edit("move", [&](State& s) { gp_Trsf t; t.SetTranslation(gp_Vec(0, 0, z)); s.bodies[0].shape = BRepBuilderAPI_Transform(s.bodies[0].shape, t, true).Shape(); }); };
        for (const double z : {10.0, -10.0}) {
            moved(z);
            line = nullptr;
            for (QTreeWidgetItemIterator i(tree); *i; ++i) if ((*i)->text(0).contains(QString::fromUtf8("⌀8"))) { line = *i; break; }
            QVERIFY(line);
            tree->setCurrentItem(line);
            QCOMPARE(shapes().size(), 4 * one);
        }
        w->partList()->close();
        w->pickBar()->action(PickMode::Auto)->trigger();

        // A right click offers what is under the mouse, and what belongs together with it.
        v->clearSelection();
        QStringList with;
        QTimer wait; // the menu can be slow to come on a busy computer
        wait.callOnTimeout(w.get(), [&] {
            auto* m = qobject_cast<QMenu*>(QApplication::activePopupWidget());
            if (!m) return;
            wait.stop();
            if (auto* many = m->findChild<QMenu*>("selectWith")) {
                for (const QAction* a : many->actions()) with << a->text();
                m->setActiveAction(many->menuAction());
                QTest::qWait(300);
                many->setActiveAction(many->actions().first());
                shot("valg_meny");
                many->actions().first()->trigger();
            }
            m->close();
        });
        wait.start(200);
        move(floor);
        QTest::mouseClick(v, Qt::RightButton, {}, v->onScreen(floor));
        QVERIFY(with.size() >= 2);
        QCOMPARE(shapes().size(), 9u);
        v->clearSelection();
    }
    void geometryInAnotherWorkgroup() {
        w->newGroup("Next setup");
        draw({line(0, 40, -30, 40), line(-30, 40, -30, 60)});
        doc.edit("eye", [](State& s) { s.group(2)->visible = true; });
        w->selectGroup(1);
        auto* v = w->viewer();
        v->setPickMode(PickMode::Auto);
        v->setView(gp_Dir(0, 1, 0), gp_Dir(1, 0, 0));
        v->fitAll();
        QTest::qWait(200);
        const QPoint at = v->onScreen(gp_Pnt(20, 0, -15));
        // The first picture can be late when the computer has much to do, so the mouse moves until it is there.
        const auto over = [&] { QTest::mouseMove(v, at + QPoint(2, 0)); QTest::mouseMove(v, at); return v->hovered() && v->hovered()->elsewhere; };
        QTRY_VERIFY(over());
        shot("valg_annen_gruppe");
        QTest::mouseClick(v, Qt::LeftButton, {}, at);
        QTest::qWait(50);
        QCOMPARE(doc.state().activeGroup, 1);
        QVERIFY(v->selection().empty());
        QTest::mouseDClick(v, Qt::LeftButton, {}, at);
        QTest::qWait(100);
        QCOMPARE(doc.state().activeGroup, 2);
        QCOMPARE(v->selection().geometry.size(), 2u);
        w->selectGroup(1);
    }
    void turningDirectlyOnAModel() {
        doc.edit("model", [](State& s) { s.setup.stockDiameter = 75; s.setup.stockBore = 18; s.addBody("Bushing", bushing()); });
        const Uid uid = doc.state().bodies[0].uid;
        w->viewer()->setPickMode(PickMode::Bodies);
        w->viewer()->setView(gp_Dir(0.45, 1, 0.55), gp_Dir(1, 0, 0));
        w->placeProcess(Process::Rough, 1);
        w->processPalette()->close();
        doc.edit("face", [](State& s) { s.processes[0].op.approach = Approach::Face; });
        w->placeProcess(Process::Rough, 2);
        w->placeProcess(Process::Contour, 3);
        w->placeTool(17, 4);
        w->placeProcess(Process::Contour, 4); // the boring bar takes the hole
        w->processPalette()->close();
        w->selectBody(uid);
        w->processList()->select({2});
        shot("modell_markorer");
        QVERIFY(w->doIt());
        w->waitForPaths();
        QCOMPARE(doc.state().sketch.items.size(), 0u);
        QCOMPARE(doc.state().partFrom, Source::Model);
        QCOMPARE(doc.state().operations.size(), 4u);
        for (const auto& r : w->results()) QVERIFY2(r.error.empty(), r.error.c_str());
        const auto reach = [&](std::size_t i) { Box b{1e9, -1e9, 1e9, -1e9}; for (const Move& m : w->results()[i].path.moves) if (m.kind != MoveKind::Rapid) b = {std::min(b.zMin, m.to.z), std::max(b.zMax, m.to.z), std::min(b.xMin, m.to.x), std::max(b.xMax, m.to.x)}; return b; };
        for (const Operation& o : doc.state().operations) QCOMPARE(o.model, uid);
        QVERIFY2(std::abs(reach(0).zMin - 0.2) < 1e-3, qPrintable(QString::number(reach(0).zMin))); // facing leaves its finish stock
        QVERIFY2(reach(2).xMin < 20 && reach(2).xMax > 34.9, qPrintable(QString("%1 %2").arg(reach(2).xMin).arg(reach(2).xMax))); // the outside
        QVERIFY2(reach(3).xMin > 7.0 && reach(3).xMax < 11.5, qPrintable(QString("%1 %2").arg(reach(3).xMin).arg(reach(3).xMax))); // the hole
        shot("modell_do_it");

        // Only the picked faces: the thin end, for the outside tool.
        w->clearProcesses();
        w->placeProcess(Process::Contour, 1);
        w->processPalette()->close();
        w->viewer()->setPickMode(PickMode::Faces);
        w->viewer()->setView(gp_Dir(0, 1, 0), gp_Dir(1, 0, 0));
        QTest::qWait(200);
        QTest::mouseClick(w->viewer(), Qt::LeftButton, Qt::NoModifier, w->viewer()->onScreen(gp_Pnt(0, 20, -15)));
        QCOMPARE(w->viewer()->selection().shapes.size(), 1u);
        shot("modell_flate");
        QVERIFY(w->doIt());
        const Operation picked = doc.state().operations.back();
        QVERIFY2(std::abs(picked.markerA.z) < 1e-3 && std::abs(picked.markerB.z + 30) < 1e-3, qPrintable(QString("%1 %2").arg(picked.markerA.z).arg(picked.markerB.z)));
        QCOMPARE(*picked.limits.zEnd, picked.markerB.z);
        w->waitForPaths();
        QVERIFY2(w->results().back().error.empty(), w->results().back().error.c_str());
        QVERIFY2(reach(4).zMin > -30.01 && w->results()[4].path.moves.size() > 4, qPrintable(QString::number(reach(4).zMin)));

        // A right click on the surface of the model sets the marker there.
        const auto fromMenu = [&](const gp_Pnt& at, const QString& action) {
            bool found = false;
            QTimer::singleShot(400, w.get(), [&] {
                auto* m = qobject_cast<QMenu*>(QApplication::activePopupWidget());
                if (!m) return;
                shot("marker_meny");
                for (QAction* a : m->actions()) if (a->text() == action) { found = true; a->trigger(); }
                m->close();
            });
            QTest::mouseClick(w->viewer(), Qt::RightButton, Qt::NoModifier, w->viewer()->onScreen(at));
            return found;
        };
        w->clearProcesses();
        w->placeProcess(Process::Contour, 1);
        w->processPalette()->close();
        QVERIFY(fromMenu(gp_Pnt(0, 20, -12), MainWindow::tr("End marker here")));
        QVERIFY(w->viewer()->markerPlace() && std::abs(w->viewer()->markerPlace()->z + 12) < 0.3 && std::abs(w->viewer()->markerPlace()->x - 20) < 1e-3);

        // The end marker is moved; then everything comes back from the operation, also after saving.
        w->placeMarker(true, {-20, 20});
        QVERIFY(w->doIt());
        QVERIFY(std::abs(*doc.state().operations.back().limits.zEnd + 20) < 1e-6);
        const QString f = dir.filePath("modell.ncam");
        QCOMPARE(doc.save(f), QString());
        const auto before = doc.state().operations;
        QCOMPARE(doc.load(f), QString());
        QCOMPARE(doc.state().operations, before);
        w->clearProcesses();
        w->openOperation(6);
        QCOMPARE(w->viewer()->selection().bodies, std::vector<Uid>{uid});
        QVERIFY(!doc.state().processes[0].op.limits.zEnd); // it follows the marker again
        w->processPalette()->close();
        QVERIFY(w->doIt(true));
        QCOMPARE(doc.state().operations.size(), 6u);
        QVERIFY(std::abs(*doc.state().operations.back().limits.zEnd + 20) < 1e-6);
        w->openOperation(1); // four processes from one Do It
        QCOMPARE(doc.state().processes.size(), 4u);
        w->processPalette()->close();
        // Redo while the simulation is open, of an operation on a model that is in the bag.
        doc.edit("bag", [&](State& s) { s.bodies[0].visible = false; });
        w->waitForPaths();
        w->setPlayback(0);
        w->openOperation(6);
        QCOMPARE(w->viewer()->selection().bodies, std::vector<Uid>{uid});
        w->processPalette()->close();
        QVERIFY(w->doIt(true));
        QCOMPARE(doc.state().operations.back().model, uid);
        w->simPalette()->close();
        w->viewer()->setPickMode(PickMode::Bodies);
    }
    void secondSpindleOnAModel() {
        doc.edit("model", [](State& s) { s.setup.stockDiameter = 75; s.addBody("Bushing", bushing()); });
        w->placeProcess(Process::Contour, 1);
        w->processPalette()->close();
        doc.edit("side", [](State& s) { s.processes[0].op.side = Side::Sub; });
        w->selectBody(doc.state().bodies[0].uid);
        QVERIFY(w->doIt());
        const Operation o = doc.state().operations[0];
        // Seen from the back, the thick end is in front, and the part is 60 long, not the 100 it was before.
        QVERIFY2(std::abs(o.markerA.z) < 1e-3 && std::abs(o.markerB.z + 60) < 1e-3 && std::abs(o.markerB.x - 20) < 1e-3, qPrintable(QString("%1 %2 %3").arg(o.markerA.z).arg(o.markerB.z).arg(o.markerB.x)));
        // A Do It that comes to nothing leaves the markers where they were.
        doc.undo();
        QVERIFY(std::abs(doc.state().setup.partLength - 60) > 1);
        w->processList()->select({1});
        QVERIFY(w->markers());
        w->placeMarker(true, {-40, 20});
        const Markers was = *w->markers();
        QVERIFY(!w->doIt(true)); // no operation is selected
        QTRY_COMPARE(boxes.size(), 1);
        boxes.clear();
        QVERIFY(distance(w->markers()->a, was.a) < 1e-6 && distance(w->markers()->b, was.b) < 1e-6);
    }
    // A shaft with a chamfer, cut from outside the shape and past its end.
    void markersOutsideTheShape() {
        draw({line(0, 36, -2, 40), line(-2, 40, -30, 40), line(-30, 40, -30, 60)});
        doc.edit("processes", [](State& s) {
            s.setup.stockDiameter = 70; s.setup.partLength = 60;
            ProcessTile a{1, true, true, {}};
            a.op.process = Process::Contour; a.op.toolId = 1;
            s.processes = {a};
        });
        Viewer* v = w->viewer();
        v->lookAt(doc.state().plane());
        v->zoom(0.6);
        v->select(doc.state().sketch.connected(1).features);
        QVERIFY(w->markers());
        // The start marker is dragged off the part, along the chamfer; the end point gets a number.
        const Point u = (Point{0, 18} - Point{-2, 20}) * (1 / distance(Point{0, 18}, Point{-2, 20})), to = Point{0, 18} + u * 6;
        const auto at = [&](Point p) { return v->onScreen(gp_Pnt(p.x, 0, p.z)); };
        QTest::mousePress(v, Qt::LeftButton, {}, at({0, 18}));
        QTest::mouseMove(v, at(to + Point{0, 0.3}));
        QTest::mouseRelease(v, Qt::LeftButton, {}, at(to + Point{0, 0.3}));
        QTest::qWait(50);
        QVERIFY2(std::abs(w->markers()->beyondA - 6) < 0.6, qPrintable(QString::number(w->markers()->beyondA)));
        QCOMPARE(w->moveMarker(false, 3), QString());
        QCOMPARE(w->moveMarker(true, 5), QString());
        QVERIFY(!w->moveMarker(true, -11).isEmpty()); // the shoulder is only 10 high
        shot("markorer_utenfor");
        QVERIFY(w->doIt());
        w->waitForPaths();
        const Operation o = doc.state().operations.back();
        QCOMPARE(o.beyondA, 3.0);
        QCOMPARE(o.beyondB, 5.0);
        const auto& r = w->results().back();
        QVERIFY2(r.error.empty(), r.error.c_str());
        double z = -1e9, x = 0;
        for (const Move& m : r.path.moves) if (m.kind != MoveKind::Rapid) { z = std::max(z, m.to.z); x = std::max(x, m.to.x); }
        QVERIFY2(z > 2.1 && x > 34.9 && x < 38, qPrintable(QString("%1 %2").arg(z).arg(x)));
        shot("markorer_utenfor_bane");
        // It comes back from the operation, also after saving.
        const QString f = dir.filePath("utenfor.ncam");
        QCOMPARE(doc.save(f), QString());
        const auto before = doc.state().operations;
        QCOMPARE(doc.load(f), QString());
        QCOMPARE(doc.state().operations, before);
        w->openOperation(1);
        QVERIFY(distance(w->markers()->a, o.markerA) < 1e-9 && distance(w->markers()->b, o.markerB) < 1e-9);
        QVERIFY2(w->markers()->beyondA == 3.0, qPrintable(QString("%1 %2 %3 %4").arg(doc.state().operations[0].beyondA).arg(o.features.size()).arg(w->viewer()->selection().geometry.size()).arg(w->markers()->beyondB)));
        QCOMPARE(w->markers()->beyondB, 5.0);
        QVERIFY(!doc.state().processes[0].op.limits.zEnd && !doc.state().processes[0].op.limits.zStart);
        w->processPalette()->close();
        QCOMPARE(w->moveMarker(true, -4), QString());
        QVERIFY(w->doIt(true));
        QVERIFY(distance(doc.state().operations[0].markerB, {-30, 26}) < 1e-9);
        QCOMPARE(doc.state().operations[0].beyondB, 0.0);

        // Facing past the centre.
        w->clearProcesses();
        draw({line(0, 0, 0, 30), line(0, 30, -20, 30)});
        doc.edit("face", [](State& s) { ProcessTile a{1, true, true, {}}; a.op.approach = Approach::Face; a.op.process = Process::Contour; s.processes = {a}; });
        std::vector<int> face;
        for (const Element& e : doc.state().sketch.items) if (e.kind == Kind::Line) if (const auto g = doc.state().sketch.segments(e.id); !g.empty() && std::min(g[0].a.x, g[0].b.x) < 1e-6) face = doc.state().sketch.connected(e.id).features;
        v->select(face);
        QVERIFY(w->markers());
        QVERIFY(w->markers()->a == (Point{0, 15}) && w->markers()->b == (Point{0, 0})); // from the outside in, as the tool goes
        QCOMPARE(w->moveMarker(true, 1), QString());
        QVERIFY(w->doIt());
        w->waitForPaths();
        QCOMPARE(doc.state().operations.back().limits.xMin, std::optional(-1.0));
        double low = 1e9;
        for (const Move& m : w->results().back().path.moves) low = std::min(low, m.to.x);
        QVERIFY2(w->results().back().error.empty() && low < -0.9, qPrintable(QString::number(low)));
    }
    // Squares go to other lines, circles to exact points, and the arrows turn the cut.
    void markersAreEasyToMove() {
        draw({line(0, 36, -2, 40), line(-2, 40, -30, 40), line(-30, 40, -40, 60), line(-40, 60, -60, 60)});
        doc.edit("processes", [](State& s) {
            s.setup.stockDiameter = 70; s.setup.partLength = 60;
            ProcessTile a{1, true, true, {}};
            a.op.process = Process::Contour; a.op.toolId = 1;
            s.processes = {a};
        });
        Viewer* v = w->viewer();
        v->lookAt(doc.state().plane());
        v->select(doc.state().sketch.connected(1).features);
        QTest::qWait(50);
        shot("banevelger");
        const auto drag = [&](QPoint from, QPoint to) { QTest::mousePress(v, Qt::LeftButton, {}, from); QTest::mouseMove(v, (from + to) / 2); QTest::mouseMove(v, to); QTest::mouseRelease(v, Qt::LeftButton, {}, to); QTest::qWait(50); };
        const auto at = [&](Point p) { return v->onScreen(gp_Pnt(p.x, 0, p.z)); };
        drag(v->markerHandle(true, MarkerGrip::Square), at({-16, 20.2}));
        QVERIFY2(distance(w->markers()->b, {-30, 20}) < 1e-6, qPrintable(QString::number(w->markers()->b.z)));
        const QPoint c = v->markerHandle(true, MarkerGrip::Circle), tenth = at({-20, 20}) - at({-30, 20});
        drag(c, c + tenth);
        QVERIFY2(std::abs(w->markers()->b.z + 20) < 0.5 && w->markers()->b.x == 20, qPrintable(QString::number(w->markers()->b.z)));
        const QPoint e = v->markerHandle(true, MarkerGrip::Circle);
        drag(e, e - tenth * 1.5); // out past the end of its line, though the shape goes another way there
        QVERIFY2(std::abs(w->markers()->beyondB - 5) < 0.7, qPrintable(QString::number(w->markers()->beyondB)));
        drag(v->markerHandle(true, MarkerGrip::Square), at({-50, 30.2}));
        QVERIFY(distance(w->markers()->b, {-60, 30}) < 1e-6 && w->markers()->beyondB == 0);
        QVERIFY(v->otherArrow() && !v->markerHint(*v->otherArrow()).isEmpty());
        QTest::mouseClick(v, Qt::LeftButton, {}, *v->otherArrow());
        QTest::qWait(50);
        QVERIFY(doc.state().processes[0].op.reverse);
        QVERIFY(w->markers());
        shot("banevelger_andre_veien");
        w->openProcess(1);
        QCOMPARE(w->processPalette()->findChild<QComboBox*>("reverse")->currentIndex(), 1);
        w->processPalette()->close();
        QVERIFY(w->doIt());
        w->waitForPaths();
        const auto& r = w->results().back();
        QVERIFY2(r.error.empty(), r.error.c_str());
        shot("banevelger_bane");
        w->openOperation(1);
        QVERIFY(doc.state().processes[0].op.reverse);
        w->processPalette()->close();
    }
    void entryAndExit() {
        draw({line(0, 40, -30, 40), line(-30, 40, -40, 60)});
        doc.edit("stock", [](State& s) { s.setup.stockDiameter = 62; s.setup.partLength = 60; });
        w->placeProcess(Process::Contour, 1);
        auto* p = w->processPalette();
        const auto set = [&](const char* name, double v) { p->findChild<QDoubleSpinBox*>(name)->setValue(v); };
        p->findChild<QCheckBox*>("entry")->setChecked(true);
        p->findChild<QCheckBox*>("exit")->setChecked(true);
        set("entryRadius", 6); set("entryAngle", 90); set("entryLine", 8);
        set("exitRadius", 4); set("exitAngle", 45); set("exitLine", 5);
        QTest::qWait(100);
        shot("inngang_utgang");
        p->close();
        w->viewer()->select(doc.state().sketch.connected(1).features);
        w->viewer()->lookAt(doc.state().plane());
        QVERIFY(w->doIt());
        w->waitForPaths();
        const auto& r = w->results().back();
        QVERIFY2(r.error.empty(), r.error.c_str());
        QVERIFY(std::ranges::all_of(r.problems, [](const Problem& p) { return p.starts_with("The cut is deeper than two thirds"); })); // nothing has roughed it
        shot("inngang_utgang_bane");
        const QString f = dir.filePath("inngang.EIA");
        answer = QMessageBox::Yes;
        QVERIFY(w->post(f));
        boxes.clear();
        QFile t(f);
        QVERIFY(t.open(QIODevice::ReadOnly));
        const QString text = QString::fromUtf8(t.readAll());
        QVERIFY2(text.contains("G2") && text.count(QRegularExpression("G0?[23](?!\\d)")) >= 2, qPrintable(text));
        if (const QByteArray keep = qgetenv("NORDCAM_SHOTS"); !keep.isEmpty()) { QFile::remove(keep + "/inngang.EIA"); QFile::copy(f, keep + "/inngang.EIA"); }
    }
    // A groove in the face at the bottom of a hole. The way there is found, and can be chosen, typed and dragged.
    void waysInAndOut() {
        doc.edit("groove", [](State& s) {
            s.setup.stockDiameter = 200; s.setup.partLength = 70; s.setup.faceAllowance = 0;
            s.part = {{{-70, 0}, {0, 0}, {0, 10}, {-30, 10}, {-30, 38}, {-38, 38}, {-38, 52}, {-30, 52}, {-30, 60}, {0, 60}, {0, 99.5}, {-70, 99.5}}};
            s.stockFrom = Source::Workgroup;
            s.stock = {{{-70, 0}, {0, 0}, {0, 9.5}, {-29.8, 9.5}, {-29.8, 59.8}, {0, 59.8}, {0, 100}, {-70, 100}}};
            Tool face = newTool(ToolKind::GrooveFace);
            face.number = face.tile = 30; face.width = 4; face.noseRadius = 0.4; face.edgeLength = 20; face.holderWidth = 25; face.holderOffset = -10; face.holderLength = 150;
            s.tools.push_back(face);
            ProcessTile a{1, true, true, {}};
            a.op.process = Process::Groove; a.op.approach = Approach::Face; a.op.toolId = static_cast<int>(s.tools.size()) - 1; a.op.grooveRough = GrooveRough::Dynamic; a.op.depthOfCut = 0.6;
            a.op.limits.zEnd = -38; a.op.limits.xMin = 38; a.op.limits.xMax = 52;
            s.processes = {a};
        });
        Viewer* v = w->viewer();
        v->lookAt(doc.state().plane());
        QVERIFY(w->doIt());
        w->waitForPaths();
        const auto good = [&] { const auto& r = w->results().back(); QVERIFY2(r.error.empty(), r.error.c_str()); for (const auto& x : r.problems) QVERIFY2(false, x.c_str()); };
        good();
        w->operationList()->select({1});
        v->fitAll();
        shot("vei_automatisk");
        w->openOperation(1);
        auto* p = w->processPalette();
        auto *in = p->findChild<QComboBox*>("wayIn"), *out = p->findChild<QComboBox*>("wayOut");
        QVERIFY(in && out && in->currentIndex() == 0 && out->currentIndex() == 0 && p->findChild<QCheckBox*>("entry")->isEnabled());
        QTest::qWait(100);
        shot("vei_valg");
        // Own points begin with the automatic way, so there is something to change.
        in->setCurrentIndex(4); emit in->activated(4);
        out->setCurrentIndex(4); emit out->activated(4);
        const auto box = [&](const char* name) { return p->findChild<QDoubleSpinBox*>(name); };
        QVERIFY(box("wayInPointX1") && box("wayInPointZ1") && box("wayOutPointX1"));
        QVERIFY(box("wayInPointZ1")->value() > 0);
        box("wayInPointZ1")->setValue(5);
        w->commitForms();
        QCOMPARE(doc.state().processes[0].op.wayIn.kind, WayKind::Points);
        QCOMPARE(doc.state().processes[0].op.wayIn.points.at(0).z, 5.0);
        QTest::qWait(100);
        shot("vei_egne_punkter");
        const std::size_t count = doc.state().processes[0].op.wayIn.points.size();
        p->findChild<QToolButton*>("wayInPointAdd")->click();
        w->commitForms();
        QCOMPARE(doc.state().processes[0].op.wayIn.points.size(), count + 1);
        doc.undo();
        QCOMPARE(doc.state().processes[0].op.wayIn.points.size(), count);
        // The point is dragged in the picture, and the form that is open follows.
        p->close();
        const auto at = [&](Point q) { return v->onScreen(gp_Pnt(q.x, 0, q.z)); };
        const QPoint from = v->wayHandle(false, 0), to = from + at({20, 50}) - at({5, 50});
        QVERIFY(!v->markerHint(from).isEmpty());
        QTest::mousePress(v, Qt::LeftButton, {}, from); QTest::mouseMove(v, (from + to) / 2); QTest::mouseMove(v, to); QTest::mouseRelease(v, Qt::LeftButton, {}, to);
        QTest::qWait(50);
        const double z = doc.state().processes[0].op.wayIn.points.at(0).z;
        QVERIFY2(std::abs(z - 20) < 1, qPrintable(QString::number(z)));
        shot("vei_dratt");
        w->openProcess(1);
        QCOMPARE(p->findChild<QDoubleSpinBox*>("wayInPointZ1")->value(), z);
        p->close();
        QVERIFY(w->doIt(true));
        w->waitForPaths();
        good();
        QVERIFY(std::abs(w->results().back().path.moves.at(0).to.z - z) < 1e-6);
        // It is saved with the part.
        const QString f = dir.filePath("vei.ncam");
        QVERIFY2(doc.save(f).isEmpty(), "save");
        Document other;
        QVERIFY(other.load(f).isEmpty());
        QCOMPARE(other.state().operations.at(0).wayIn.points, doc.state().operations.at(0).wayIn.points);
        QVERIFY(other.state().operations.at(0).wayOut == doc.state().operations.at(0).wayOut && other.state().operations.at(0).wayOut.kind == WayKind::Points);
        // A way through the part is told.
        w->openOperation(1);
        p->findChild<QComboBox*>("wayIn")->setCurrentIndex(static_cast<int>(WayKind::ZFirst));
        p->close();
        QVERIFY(w->doIt(true));
        w->waitForPaths();
        const auto& problems = w->results().back().problems;
        QVERIFY(std::ranges::any_of(problems, [](const Problem& x) { return x.contains("The way in that is chosen goes through"); }));
        w->operationList()->select({1});
        shot("vei_gjennom_delen");
        // The same choices are there for roughing and a contour, and the dialogs still have room on the screen.
        for (const auto& [kind, name] : {std::pair{Process::Rough, "vei_grov"}, {Process::Contour, "vei_kontur"}}) {
            doc.edit("one", [kind](State& s) { ProcessTile a{1, true, true, {}}; a.op.process = kind; a.op.wayIn = {WayKind::Points, {{5, 60}, {5, 40}}}; s.processes = {a}; });
            w->openProcess(1);
            QVERIFY(p->findChild<QComboBox*>("wayIn") && p->findChild<QDoubleSpinBox*>("wayInPointX2"));
            QTest::qWait(100);
            shot(name);
            p->close();
        }
    }
    // The points of a way while something else happens to them.
    void waysDragged() {
        const auto start = [&](std::vector<Point> in) {
            doc.edit("part", [&](State& s) {
                s.setup.stockDiameter = 100; s.setup.partLength = 60;
                s.part = {{{-60, 0}, {0, 0}, {0, 30}, {-30, 30}, {-30, 45}, {-60, 45}}};
                ProcessTile a{1, true, true, {}};
                a.op.process = Process::Contour; a.op.wayIn = {WayKind::Points, in};
                s.processes = {a};
            });
        };
        Viewer* v = w->viewer();
        v->lookAt(doc.state().plane());
        start({{20, 70}, {20, 62}, {8, 62}});
        v->fitAll(); v->zoom(0.6);
        QTest::qWait(50);
        const auto points = [&] { return doc.state().processes.at(0).op.wayIn.points; };
        const auto drag = [&](QPoint a, QPoint b) { QTest::mousePress(v, Qt::LeftButton, {}, a); QTest::mouseMove(v, (a + b) / 2); QTest::mouseMove(v, b); QTest::mouseRelease(v, Qt::LeftButton, {}, b); QTest::qWait(50); };
        // A little is a click, and changes nothing. So does a drag that ends where it began.
        const auto was = points();
        const QString before = doc.undoText();
        QPoint h = v->wayHandle(false, 0);
        drag(h, h + QPoint(4, 0));
        QCOMPARE(v->wayHandle(false, 0), h);
        drag(h, h);
        QCOMPARE(points(), was);
        QCOMPARE(doc.undoText(), before);
        // The form takes the first point away, and then the second one is dragged: it is that one that moves.
        w->openProcess(1);
        auto* p = w->processPalette();
        const auto remove = [&](int row) { int k = 0; for (auto* b : p->findChildren<QToolButton*>()) if (b->text() == QStringLiteral("×") && b->isVisibleTo(p) && k++ == row) { b->click(); return; } QFAIL("no button"); };
        remove(0);
        h = v->wayHandle(false, 1);
        drag(h, h + QPoint(0, -40));
        QCOMPARE(points().size(), std::size_t{2});
        QVERIFY(points()[0].x > 63 && std::abs(points()[1].x - 62) < 1e-6);
        QVERIFY(p->isVisible() && std::abs(p->findChild<QDoubleSpinBox*>("wayInPointX1")->value() - 2 * points()[0].x) < 2e-3); // and the form follows
        // A point that was just added lies on the one before it, and it is the new one that is taken.
        const Point last = points()[1];
        p->findChild<QToolButton*>("wayInPointAdd")->click();
        h = v->wayHandle(false, 1);
        drag(h, h + QPoint(0, -40));
        QCOMPARE(points().size(), std::size_t{3});
        QVERIFY(distance(points()[1], last) < 1e-6 && points()[2].x > 63);
        // What is typed in the form just before counts too, and the drag goes on.
        p->findChild<QDoubleSpinBox*>("wayInPointZ1")->setValue(30);
        h = v->wayHandle(false, 2);
        drag(h, h + QPoint(0, 80));
        QCOMPARE(points()[0].z, 30.0);
        QVERIFY(points()[2].x < last.x);
        p->close();
        // The list gets shorter while the last point is held.
        start({{20, 70}, {20, 62}, {8, 62}});
        QTest::qWait(50);
        h = v->wayHandle(false, 2);
        QTest::mousePress(v, Qt::LeftButton, {}, h);
        QTest::mouseMove(v, h + QPoint(20, 10));
        doc.edit("shorter", [](State& s) { s.processes[0].op.wayIn.points.resize(1); });
        QTest::qWait(50);
        QTest::mouseMove(v, h + QPoint(40, 20));
        QTest::mouseRelease(v, Qt::LeftButton, {}, h + QPoint(40, 20));
        QTest::qWait(50);
        QCOMPARE(points(), (std::vector<Point>{{20, 70}}));
        QCOMPARE(doc.undoText(), QString("shorter"));
        QVERIFY(v->selection().empty());
        // A double click on the point does not select what is behind it.
        doc.edit("draw", [](State& s) { s.pen().shape({{{40, 70}, {-20, 70}, {}, false}}); });
        QTest::qWait(50);
        QTest::mouseDClick(v, Qt::LeftButton, {}, v->wayHandle(false, 0));
        QVERIFY(v->selection().empty());
    }
    // Two processes of the same kind: each form takes the way of its own operation. And a shape that is drawn at the second
    // spindle has its points there.
    void waysOfTheRightProcess() {
        doc.edit("part", [](State& s) {
            s.setup.stockDiameter = 100; s.setup.partLength = 60;
            s.part = {{{-60, 0}, {0, 0}, {0, 30}, {-30, 30}, {-30, 45}, {-60, 45}}};
            ProcessTile a{1, true, true, {}};
            a.op.process = Process::Contour; a.op.clearance = 2;
            ProcessTile b = a;
            b.tile = 2; b.op.clearance = 7;
            s.processes = {a, b};
        });
        auto* p = w->processPalette();
        w->openProcess(1);
        QVERIFY(w->doIt());
        QVERIFY(p->isVisible()); // the form stays, though the process now knows its operations
        p->findChild<QComboBox*>("wayOut")->setCurrentIndex(1);
        w->commitForms();
        QVERIFY(p->isVisible() && doc.state().processes[0].op.wayOut.kind == WayKind::XFirst && doc.state().processes[0].op.step == 1);
        p->findChild<QComboBox*>("wayOut")->setCurrentIndex(0);
        p->close();
        w->waitForPaths();
        const auto second = waysOf(w->results().at(1).path);
        QVERIFY(!second[0].empty() && std::abs(second[0][0].z - waysOf(w->results().at(0).path)[0][0].z) > 1);
        for (const bool opened : {false, true}) {
            if (opened) w->openOperation(2); else w->openProcess(2);
            auto* in = p->findChild<QComboBox*>("wayIn");
            in->setCurrentIndex(0);
            w->commitForms();
            in->setCurrentIndex(4); emit in->activated(4);
            QVERIFY(p->findChild<QDoubleSpinBox*>("wayInPointZ1"));
            QVERIFY(std::abs(p->findChild<QDoubleSpinBox*>("wayInPointZ1")->value() - second[0][0].z) < 1e-3);
            in->setCurrentIndex(0);
            p->close();
        }
        // It knows its own operation when it gets another place, and when that is taken back. A new one has none.
        const auto first = waysOf(w->results().at(0).path);
        const auto ownOf = [&](int tile) { w->openProcess(tile); const auto ways = w->waysNow(); p->close(); return ways[0]; };
        const auto like = [](const std::vector<Point>& a, const std::vector<Point>& b) { return a.size() == b.size() && std::ranges::equal(a, b, [](Point x, Point y) { return distance(x, y) < 2e-3; }); };
        doc.edit("the other way around", [](State& s) { s.processes[0].tile = 2; s.processes[1].tile = 1; std::ranges::sort(s.processes, {}, &ProcessTile::tile); });
        QVERIFY(like(ownOf(1), second[0]) && like(ownOf(2), first[0]));
        doc.undo();
        QVERIFY(like(ownOf(1), first[0]) && like(ownOf(2), second[0]));
        doc.edit("one more", [](State& s) { ProcessTile c{3, true, true, {}}; c.op.process = Process::Contour; s.processes.push_back(c); });
        QVERIFY(ownOf(3).empty());
        doc.edit("at the second", [](State& s) {
            ProcessTile a{1, true, true, {}};
            a.op.process = Process::Contour; a.op.wayIn = {WayKind::Points, {{5, 40}}};
            s.processes = {a}; s.operations.clear();
            s.activePlane = 3;
            s.pen().shape({{{0, 20}, {-20, 20}, {}, false}, {{-20, 20}, {-20, 30}, {}, false}, {{-20, 30}, {-40, 30}, {}, false}});
        });
        w->selectGroup(1);
        QTest::qWait(50);
        QVERIFY(w->markers().has_value());
        Viewer* v = w->viewer();
        QVERIFY((v->wayHandle(false, 0) - v->onScreen(gp_Pnt(40, 0, doc.state().secondZ - 5))).manhattanLength() < 3);
    }
    // The circles beside the shape choose the side with a click.
    // A touchpad and a fine wheel turn a little at a time.
    void slowScrollingZooms() {
        draw({line(0, 40, -30, 40), line(-30, 40, -30, 60)});
        Viewer* v = w->viewer();
        v->lookAt(doc.state().plane());
        v->fitAll();
        const auto apart = [&] { const QPoint d = v->onScreen(gp_Pnt(0, 0, 0)) - v->onScreen(gp_Pnt(0, 0, -30)); return std::hypot(d.x(), d.y()); };
        const double was = apart();
        const QPointF at(v->width() / 2.0, v->height() / 2.0);
        for (int i = 0; i < 30; ++i) { QWheelEvent e(at, v->mapToGlobal(at), {}, {0, 4}, Qt::NoButton, {}, Qt::NoScrollPhase, false); QApplication::sendEvent(v, &e); }
        QVERIFY2(std::abs(apart() / was - 1) > 0.15, qPrintable(QString("%1 %2").arg(was).arg(apart())));
        // Another scale on the screen is drawn again.
        const int n = v->drawings();
        QEvent e(QEvent::DevicePixelRatioChange);
        QApplication::sendEvent(v, &e);
        QTRY_VERIFY(v->drawings() > n);
        v->fitAll();
    }
    void offsetCircles() {
        draw({line(0, 40, -30, 40), line(-30, 40, -30, 60)});
        doc.edit("processes", [](State& s) {
            s.setup.stockDiameter = 70; s.setup.stockBore = 30; s.setup.partLength = 60;
            ProcessTile a{1, true, true, {}}, b{2, true, true, {}};
            b.op.process = Process::Contour; b.op.toolId = 1;
            s.processes = {a, b};
        });
        Viewer* v = w->viewer();
        v->lookAt(doc.state().plane());
        v->select(doc.state().sketch.connected(1).features);
        w->processList()->select({1});
        QVERIFY(v->offsetCircle(Offset::Outer) && v->offsetCircle(Offset::Inner) && v->offsetCircle(Offset::On));
        w->processList()->select({2});
        QVERIFY(v->offsetCircle(Offset::On));
        shot("offsetsirkler");
        const auto click = [&](Offset o) { QTest::mouseClick(v, Qt::LeftButton, {}, *v->offsetCircle(o)); QTest::qWait(50); };
        const auto chosen = v->selection().geometry;
        click(Offset::On);
        QCOMPARE(v->selection().geometry, chosen); // the shape is still selected
        QVERIFY(doc.state().processes[1].op.onLine && !doc.state().processes[0].op.onLine);
        shot("offset_paa");
        QVERIFY(w->doIt());
        w->waitForPaths();
        const auto& r = w->results().back();
        QVERIFY2(r.error.empty(), r.error.c_str());
        QVERIFY2(r.problems.empty(), r.problems.empty() ? "" : r.problems[0].c_str());
        QCOMPARE(r.path.notes.size(), 1u);
        const Tool t = doc.state().tools[1];
        int on = 0;
        for (const Move& m : r.path.moves) if (m.kind == MoveKind::Feed && std::abs((m.to - t.tipOffset()).x - 20) < 1e-6 && (m.to - t.tipOffset()).z <= 1e-6) ++on;
        QVERIFY2(on >= 2, qPrintable(QString::number(on)));
        // The other side: both processes change, and get inside tools.
        click(Offset::Inner);
        for (const ProcessTile& p : doc.state().processes) {
            QCOMPARE(p.op.approach, Approach::Inside);
            QVERIFY(p.hasTool && !p.op.onLine && doc.state().tools[static_cast<std::size_t>(p.op.toolId)].inside());
        }
        shot("offset_inne");
        click(Offset::Outer);
        QCOMPARE(doc.state().processes[0].op.approach, Approach::Outside);
        // A model has material behind its surface, so it has one side.
        doc.edit("model", [](State& s) { s.addBody("Bushing", bushing()); });
        w->selectBody(doc.state().bodies[0].uid);
        QVERIFY(v->offsetCircle(Offset::Outer) && !v->offsetCircle(Offset::Inner));
        // Two quick clicks on a circle over a model are about the circle.
        doc.edit("only", [](State& s) { s.bodies.clear(); s.addBody("Block", BRepPrimAPI_MakeBox(gp_Pnt(-100, -5, -100), 200, 1, 200).Shape()); });
        v->select(chosen);
        w->processList()->select({2});
        QVERIFY(v->offsetCircle(Offset::Inner));
        const QPoint inner = *v->offsetCircle(Offset::Inner);
        QTest::mouseClick(v, Qt::LeftButton, {}, inner);
        QTest::mouseDClick(v, Qt::LeftButton, {}, inner);
        QTest::qWait(50);
        QCOMPARE(v->selection().geometry, chosen);
        QVERIFY(v->selection().bodies.empty());
    }
    // A ring that is drawn as a closed shape: outside is away from it, whatever way it was drawn.
    void sidesOfAClosedShape() {
        for (const bool turned : {false, true}) {
            doc.reset();
            Profile ring{line(0, 120, 0, 80), line(0, 80, -20, 80), line(-20, 80, -20, 120), line(-20, 120, 0, 120)};
            if (turned) { std::ranges::reverse(ring); for (Segment& s : ring) std::swap(s.a, s.b); }
            draw(ring);
            doc.edit("processes", [](State& s) {
                s.tools = testTools();
                s.setup.stockDiameter = 126; s.setup.stockBore = 70; s.setup.partLength = 20; s.setup.faceAllowance = 3;
                ProcessTile a{1, true, true, {}};
                a.op.approach = Approach::Face;
                s.processes = {a};
            });
            Viewer* v = w->viewer();
            v->lookAt(doc.state().plane());
            v->select(doc.state().sketch.connected(1).features);
            w->processList()->select({1});
            QTest::qWait(50);
            QVERIFY(w->markers() && distance(w->markers()->a, {0, 60}) < 1e-6 && distance(w->markers()->b, {0, 40}) < 1e-6);
            v->fitAll();
            QTest::qWait(50);
            QVERIFY(v->offsetCircle(Offset::Outer) && v->offsetCircle(Offset::On) && v->offsetCircle(Offset::Inner));
            QVERIFY((*v->offsetCircle(Offset::Outer) - v->markerHandle(false, MarkerGrip::Circle)).manhattanLength() > 30); // not under the marker
            shot(turned ? "side_ring_motsatt" : "side_ring");
            const QPoint outer = *v->offsetCircle(Offset::Outer), on = *v->offsetCircle(Offset::On), inner = *v->offsetCircle(Offset::Inner);
            QVERIFY2(outer.x() > on.x() + 20 && on.x() > inner.x() + 20, qPrintable(QString("%1 %2 %3").arg(outer.x()).arg(on.x()).arg(inner.x()))); // the front is to the right
            QTest::mouseClick(v, Qt::LeftButton, {}, inner);
            QTest::qWait(50);
            QVERIFY(doc.state().processes[0].op.within);
            QTest::mouseClick(v, Qt::LeftButton, {}, *v->offsetCircle(Offset::On));
            QTest::qWait(50);
            QVERIFY(doc.state().processes[0].op.onLine && !doc.state().processes[0].op.within);
            QTest::mouseClick(v, Qt::LeftButton, {}, *v->offsetCircle(Offset::Outer));
            QTest::qWait(50);
            QVERIFY(!doc.state().processes[0].op.onLine && !doc.state().processes[0].op.within);
        }
    }
    // A ring with a step in front, a bore and a smaller hole at the back. The markers follow the tool, not the way it was drawn.
    void markersFollowTheTool() {
        for (const bool turned : {false, true}) {
            doc.reset();
            Profile ring{line(0, 100, -5, 100), line(-5, 100, -5, 80), line(-5, 80, -35, 80), line(-35, 80, -42, 66), line(-42, 66, -42, 56), line(-42, 56, -52, 56), line(-52, 56, -52, 90),
                         line(-52, 90, -48, 90), line(-48, 90, -48, 130), line(-48, 130, -54, 130), line(-54, 130, -54, 160), line(-54, 160, -40, 160), line(-40, 160, -40, 124), line(-40, 124, 0, 124), line(0, 124, 0, 100)};
            if (turned) { std::ranges::reverse(ring); for (Segment& s : ring) std::swap(s.a, s.b); }
            draw(ring);
            doc.edit("processes", [](State& s) {
                s.tools = testTools();
                s.setup.stockDiameter = 166; s.setup.stockBore = 52; s.setup.partLength = 56; s.setup.faceAllowance = 2;
                ProcessTile face{1, true, true, {}}, bore{2, true, true, {}}, outside{3, true, true, {}};
                face.op.approach = Approach::Face;
                bore.op.approach = Approach::Inside; bore.op.toolId = 3;
                s.processes = {face, bore, outside};
            });
            Viewer* v = w->viewer();
            v->lookAt(doc.state().plane());
            v->fitAll();
            v->select(doc.state().sketch.connected(1).features);
            const auto at = [&](Point a, Point b) { return w->markers() && distance(w->markers()->a, a) < 1e-6 && distance(w->markers()->b, b) < 1e-6; };
            const auto text = [&] { const Markers m = w->markers().value_or(Markers{}); return QString("%1 %2 - %3 %4").arg(m.a.z).arg(m.a.x).arg(m.b.z).arg(m.b.x); };
            const auto drag = [&](QPoint from, QPoint to) { QTest::mousePress(v, Qt::LeftButton, {}, from); QTest::mouseMove(v, (from + to) / 2); QTest::mouseMove(v, to); QTest::mouseRelease(v, Qt::LeftButton, {}, to); QTest::qWait(50); };
            const auto on = [&](Point p) { return v->onScreen(gp_Pnt(p.x, 0, p.z)); };
            // Across the front from the outside in; the circle of the marker is in front of the part, where the tool is.
            w->processList()->select({1});
            QVERIFY2(at({0, 62}, {0, 50}), qPrintable(text()));
            QVERIFY(v->markerHandle(false, MarkerGrip::Circle).x() > on({0, 62}).x() + 20 && v->markerHandle(false, MarkerGrip::Square).x() < on({0, 62}).x() - 20);
            shot(turned ? "markor_plan_motsatt" : "markor_plan");
            // Into the hole from the front, and through the smallest diameter. The tool is on the side of the centre line.
            w->processList()->select({2});
            QVERIFY2(at({0, 50}, {-52, 28}), qPrintable(text()));
            QVERIFY(v->offsetCircle(Offset::Inner) && v->offsetCircle(Offset::On) && !v->offsetCircle(Offset::Outer));
            QVERIFY(v->offsetCircle(Offset::Inner)->y() > v->offsetCircle(Offset::On)->y() + 20);
            shot(turned ? "markor_innvendig_motsatt" : "markor_innvendig");
            // The black square goes to the bore, and the white one to it as well, past the black one if it has to.
            drag(v->markerHandle(true, MarkerGrip::Square), on({-20, 40.5}));
            QVERIFY2(at({0, 50}, {-35, 40}), qPrintable(text()));
            drag(v->markerHandle(true, MarkerGrip::Square), on({-2.5, 50.5}));
            QVERIFY2(at({0, 50}, {-5, 50}), qPrintable(text()));
            drag(v->markerHandle(false, MarkerGrip::Square), on({-20, 40.5}));
            QVERIFY2(at({-5, 40}, {-35, 40}), qPrintable(text()));
            shot(turned ? "markor_boring_motsatt" : "markor_boring");
            // The outside has not been touched by it.
            w->processList()->select({3});
            QVERIFY2(at({0, 50}, {-54, 80}), qPrintable(text()));
            QVERIFY(v->offsetCircle(Offset::Outer) && !v->offsetCircle(Offset::Inner));
            shot(turned ? "markor_utvendig_motsatt" : "markor_utvendig");
            w->placeMarker(true, {-40, 80});
            w->processList()->select({2});
            QVERIFY2(at({-5, 40}, {-35, 40}), qPrintable(text()));
            w->resetMarkers();
            QVERIFY2(at({0, 50}, {-52, 28}), qPrintable(text()));
            QVERIFY(w->doIt());
            w->waitForPaths();
            QCOMPARE(w->results().size(), 3u);
            for (std::size_t i = 0; i < 3; ++i) { const auto& r = w->results()[i]; QVERIFY2(r.error.empty(), r.error.c_str()); for (const auto& x : r.problems) QVERIFY2(false, qPrintable(QString("%1: %2").arg(i).arg(x.c_str()))); }
            const auto firstCut = [&](std::size_t i) { const auto& m = w->results()[i].path.moves; for (std::size_t k = 1; k < m.size(); ++k) if (m[k].kind == MoveKind::Feed && distance(m[k].to, m[k - 1].to) > 5) return m[k].to - m[k - 1].to; return Point{}; };
            QVERIFY(firstCut(0).x < -5 && std::abs(firstCut(0).z) < 1e-6); // what the markers show is what is cut
            QVERIFY(firstCut(1).z < -5 && std::abs(firstCut(1).x) < 1e-6);
            QVERIFY(firstCut(2).z < -5 && std::abs(firstCut(2).x) < 1e-6);
            QCOMPARE(doc.state().operations[1].limits.zEnd, std::optional(-52.0));
            QVERIFY(!strictlyInside(w->results()[1].stockAfter, {-20, 39}) && strictlyInside(w->results()[1].stockAfter, {-20, 41}));
            shot(turned ? "markor_baner_motsatt" : "markor_baner");
            // From outside the stock and into the hole, the bore on its own from in front of the step, and the step on its own.
            doc.edit("again", [](State& s) { s.operations.clear(); s.processes[2] = s.processes[1]; s.processes[2].tile = 3; });
            w->processList()->select({1});
            QCOMPARE(w->moveMarker(false, 25), QString());
            QCOMPARE(w->moveMarker(true, 15), QString());
            shot(turned ? "markor_plan_forbi_motsatt" : "markor_plan_forbi");
            doc.edit("one", [](State& s) { s.processes = {s.processes[0]}; });
            QVERIFY(w->doIt());
            doc.edit("bore", [](State& s) { ProcessTile t{1, true, true, {}}; t.op.approach = Approach::Inside; t.op.toolId = 3; s.processes = {t}; });
            QVERIFY2(at({0, 50}, {-52, 28}), qPrintable(text()));
            w->placeMarker(false, {-20, 40});
            QCOMPARE(w->moveMarker(false, 7), QString());
            QCOMPARE(w->moveMarker(true, 1), QString());
            shot(turned ? "markor_boring_forbi_motsatt" : "markor_boring_forbi");
            QVERIFY(w->doIt());
            w->resetMarkers();
            w->placeMarker(true, {-5, 41});
            QCOMPARE(w->moveMarker(true, 0), QString());
            QCOMPARE(w->moveMarker(false, 2), QString());
            QVERIFY2(at({0, 50}, {-5, 40}), qPrintable(text()));
            QVERIFY(w->doIt());
            w->waitForPaths();
            QCOMPARE(w->results().size(), 3u);
            for (std::size_t i = 0; i < 3; ++i) { const auto& r = w->results()[i]; QVERIFY2(r.error.empty(), r.error.c_str()); for (const auto& x : r.problems) QVERIFY2(false, qPrintable(QString("%1: %2").arg(i).arg(x.c_str()))); }
            QCOMPARE(doc.state().operations[0].limits.xMin, std::optional(35.0));
            const auto full = [&](std::size_t i, Point p) { return strictlyInside(w->results()[i].stockAfter, p); };
            QVERIFY(!full(0, {1, 60}) && !full(0, {1, 82}) && full(0, {-1, 60}));
            QVERIFY(!full(1, {-20, 39}) && !full(1, {-2, 39}) && full(1, {-2, 42})); // the step is left for the next one
            QVERIFY(!full(2, {-2, 42}) && !full(2, {-4, 49}) && full(2, {-6, 42}));
            QCOMPARE(doc.state().operations[1].limits.zEnd, std::optional(-53.0));
            shot(turned ? "markor_forbi_baner_motsatt" : "markor_forbi_baner");
            // It is the same after saving, and it comes back from the operation.
            const auto before = doc.state().operations;
            const QString f = dir.filePath("ring.ncam");
            QCOMPARE(doc.save(f), QString());
            QCOMPARE(doc.load(f), QString());
            QCOMPARE(doc.state().operations, before);
            w->openOperation(2);
            QVERIFY(w->markers() && distance(w->markers()->a, {-5, 40}) < 1e-6 && distance(w->markers()->b, {-52, 28}) < 1e-6);
            QVERIFY(w->markers()->beyondA == 7 && w->markers()->beyondB == 1);
            QVERIFY(!doc.state().processes[0].op.limits.zEnd && !doc.state().processes[0].op.limits.zStart);
            w->processPalette()->close();
        }
    }
    // Files from before the markers followed the tool have some of them the other way round.
    void markersFromOlderFiles() {
        draw({line(0, 80, -40, 80), line(-40, 80, -40, 40), line(-40, 40, 0, 40), line(0, 40, 0, 80)});
        doc.edit("operations", [](State& s) {
            s.setup.stockDiameter = 84; s.setup.stockBore = 30; s.setup.partLength = 40;
            Operation bore, face;
            bore.id = 1; bore.tile = 1; bore.process = Process::Contour; bore.approach = Approach::Inside; bore.toolId = 3; bore.features = s.sketch.connected(1).features;
            bore.markerA = {-40, 20}; bore.markerB = {0, 20}; bore.beyondA = 1; bore.beyondB = 2; bore.limits.zEnd = -41; bore.endByMarker = true;
            face = bore;
            face.id = 2; face.tile = 2; face.process = Process::Rough; face.approach = Approach::Face; face.toolId = 0;
            face.markerA = {0, 20}; face.markerB = {0, 40}; face.beyondA = 5; face.beyondB = 0; face.limits = {}; face.limits.zEnd = 0; face.limits.xMin = 15;
            s.operations = {face, bore};
            s.refresh();
        });
        w->waitForPaths();
        const auto& ops = doc.state().operations;
        QVERIFY(ops[0].markerA == (Point{0, 40}) && ops[0].markerB == (Point{0, 20}) && ops[0].beyondA == 0 && ops[0].beyondB == 5);
        QVERIFY(ops[1].markerA == (Point{0, 20}) && ops[1].markerB == (Point{-40, 20}) && ops[1].beyondA == 2 && ops[1].beyondB == 1);
        for (const auto& r : w->results()) { QVERIFY2(r.error.empty(), r.error.c_str()); for (const auto& x : r.problems) QVERIFY2(false, x.c_str()); }
        double back = 0;
        for (const Move& m : w->results()[1].path.moves) if (m.kind == MoveKind::Feed) back = std::min(back, m.to.z);
        QVERIFY2(back < -40.5, qPrintable(QString::number(back)));
        w->openOperation(1);
        QVERIFY(!doc.state().processes[0].op.limits.zEnd && !doc.state().processes[0].op.limits.xMin); // they follow the markers again
        w->processPalette()->close();
    }
    // A file as an older version wrote it: the tool goes as it did, before and after the first change.
    void operationsFromOlderFiles() {
        const QString f = dir.filePath("older.ncam");
        const auto open = [&](const std::function<void(QJsonObject&)>& older) {
            QCOMPARE(doc.save(f), QString());
            QFile file(f);
            QVERIFY(file.open(QIODevice::ReadOnly));
            QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
            file.close();
            QJsonArray operations = root["operations"].toArray();
            QJsonObject o = operations[0].toObject();
            older(o);
            operations[0] = o;
            root["operations"] = operations;
            QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
            file.write(QJsonDocument(root).toJson());
            file.close();
            QCOMPARE(doc.load(f), QString());
            w->waitForPaths();
        };
        const auto start = [&](const Profile& shape, const std::function<void(Operation&)>& set) {
            doc.reset();
            draw(shape);
            doc.edit("process", [&](State& s) {
                s.tools = testTools();
                s.setup.stockDiameter = 84; s.setup.stockBore = 30; s.setup.partLength = 40; s.setup.faceAllowance = 1;
                ProcessTile p{1, true, true, {}};
                set(p.op);
                s.processes = {p};
            });
            w->viewer()->select(doc.state().sketch.connected(1).features);
            QVERIFY(w->doIt());
            w->waitForPaths();
        };
        const auto cut = [&] { Polyline p; for (const Move& m : w->results().back().path.moves) if (m.kind != MoveKind::Rapid) p.push_back(m.to); return p; };
        // On the line across the front: it ran from the centre out, so one from the outside in had been turned around.
        for (const bool in : {true, false}) {
            start({line(0, 30, 0, 80)}, [&](Operation& o) { o.process = Process::Contour; o.approach = Approach::Face; o.toolId = 1; o.onLine = true; o.reverse = !in; });
            if (QTest::currentTestFailed()) return;
            const Polyline before = cut();
            QVERIFY(before.size() >= 2 && (before.front().x > before.back().x) == in);
            open([&](QJsonObject& o) {
                const QJsonObject l = o["line"].toArray()[0].toObject();
                o["line"] = QJsonArray{QJsonObject{{"a", l["b"]}, {"b", l["a"]}}};
                o["reverse"] = in;
                o["ax"] = 15.0; o["bx"] = 40.0;
            });
            if (QTest::currentTestFailed()) return;
            QCOMPARE(cut(), before);
            QCOMPARE(doc.state().operations[0].reverse, !in);
            QCOMPARE(doc.state().operations[0].markerA, (Point{0, 40}));
            QVERIFY(!doc.modified());
            doc.edit("comment", [](State& s) { s.setup.comment = "x"; });
            w->waitForPaths();
            QCOMPARE(cut(), before);
        }
        // All the way round a closed shape was where both markers stood at one place. A thread stays on its own side of it.
        const Profile tube{line(0, 80, -40, 80), line(-40, 80, -40, 40), line(-40, 40, 0, 40), line(0, 40, 0, 80)};
        const auto both = [](QJsonObject& o) { o["az"] = o["bz"] = 0.0; o["ax"] = o["bx"] = 40.0; };
        for (const Profile& shape : {tube, reversed(tube)}) for (const bool inside : {false, true}) {
            start(shape, [&](Operation& o) { o.process = Process::Thread; o.approach = inside ? Approach::Inside : Approach::Outside; o.toolId = inside ? 7 : 6; });
            if (QTest::currentTestFailed()) return;
            const double d = inside ? 40 : 80;
            QCOMPARE(doc.state().operations[0].threadDiameter, d);
            open(both);
            w->openOperation(1);
            QVERIFY(w->doIt(true));
            QCOMPARE(doc.state().operations[0].threadDiameter, d);
        }
        // That was no way to face a shape along its line, so the front face is taken.
        for (const Profile& shape : {tube, reversed(tube)}) {
            start(shape, [](Operation& o) { o.process = Process::Contour; o.approach = Approach::Face; o.toolId = 1; o.onLine = true; });
            if (QTest::currentTestFailed()) return;
            const Polyline front = cut();
            open(both);
            QCOMPARE(cut(), front);
        }
        // Limits that came from the markers are not limits that were typed, whatever way the shape was drawn.
        start(tube, [](Operation& o) { o.approach = Approach::Face; });
        if (QTest::currentTestFailed()) return;
        open([&](QJsonObject& o) { both(o); o["zEnd"] = -40.0; o["xMin"] = 20.0; o["endByMarker"] = true; });
        w->openOperation(1);
        const Limits& l = doc.state().processes[0].op.limits;
        QVERIFY(!l.zEnd && !l.xMin && !l.zStart && !l.xMax);
        QVERIFY(w->markers() && distance(w->markers()->a, {0, 40}) < 1e-6 && distance(w->markers()->b, {0, 20}) < 1e-6);
        w->processPalette()->close();
    }
    // Facing with the markers where they are at first, on shapes drawn in many ways: never further back than the front face.
    void facingWhatIsDrawn() {
        struct Case { const char* name; Profile shape; std::vector<Point> left, gone; };
        const Profile hub{line(-20, 40, -20, 120), line(-20, 120, -40, 120), line(-40, 120, -40, 40), line(-40, 40, -20, 40)};
        const std::vector<Case> cases{
            {"outside with a groove", {line(0, 40, -20, 40), line(-20, 40, -20, 36), line(-20, 36, -23, 36), line(-23, 36, -23, 40), line(-23, 40, -40, 40)}, {{-0.5, 15}, {-0.5, 50}}, {{0.5, 15}, {0.5, 50}}},
            {"outside that gets smaller", {line(0, 60, -20, 60), line(-20, 60, -20, 40), line(-20, 40, -40, 40)}, {{-0.5, 15}, {-0.5, 50}}, {{0.5, 15}, {0.5, 50}}},
            {"bore with a step", {line(0, 80, -20, 80), line(-20, 80, -20, 60), line(-20, 60, -40, 60)}, {{-0.5, 15}, {-0.5, 50}}, {{0.5, 15}, {0.5, 50}}},
            {"blind hole", {line(0, 60, -30, 60), line(-30, 60, -30, 0)}, {{-0.5, 50}}, {{0.5, 50}}},
            {"half a ring, open at the back", {line(-40, 36, 0, 36), line(0, 36, 0, 70), line(0, 70, -40, 70)}, {{-0.5, 5}, {-0.5, 30}}, {{0.5, 5}, {0.5, 30}, {0.5, 50}}},
            {"front face and bore", {line(0, 100, 0, 36), line(0, 36, -40, 36)}, {{-0.5, 5}, {-0.5, 30}}, {{0.5, 5}, {0.5, 30}, {0.5, 50}}},
            {"ring", {line(0, 36, 0, 70), line(0, 70, -40, 70), line(-40, 70, -40, 36), line(-40, 36, 0, 36)}, {{-0.5, 5}, {-0.5, 30}}, {{0.5, 5}, {0.5, 30}, {0.5, 50}}},
            {"flange behind a hub", hub, {{-10, 15}, {-19, 15}, {-20.5, 50}}, {{-10, 50}, {-19, 30}}},
        };
        for (const Case& c : cases) for (const bool turned : {false, true}) for (std::size_t from = 0; from < (isClosed(c.shape) ? c.shape.size() : 1); from += 2) {
            doc.reset();
            Profile shape = c.shape;
            std::ranges::rotate(shape, shape.begin() + static_cast<std::ptrdiff_t>(from + (turned && isClosed(shape) ? 1 : 0)));
            draw(turned ? reversed(shape) : shape);
            doc.edit("process", [](State& s) {
                s.tools = testTools();
                s.setup.stockDiameter = 130; s.setup.partLength = 40; s.setup.faceAllowance = 1;
                ProcessTile a{1, true, true, {}};
                a.op.approach = Approach::Face;
                s.processes = {a};
            });
            w->viewer()->select(doc.state().sketch.connected(1).features);
            QVERIFY(w->markers());
            const auto says = [&](Point p) { return qPrintable(QString("%1, %2 %3: Z%4 X%5").arg(c.name).arg(turned).arg(from).arg(p.z).arg(p.x)); };
            for (const bool edited : {false, true}) {
                if (edited) doc.edit("comment", [](State& s) { s.setup.comment = "x"; }); else QVERIFY(w->doIt());
                w->waitForPaths();
                const auto& r = w->results().back();
                QVERIFY2(r.error.empty() && r.problems.empty(), c.name);
                for (const Point p : c.left) QVERIFY2(strictlyInside(r.stockAfter, p), says(p));
                for (const Point p : c.gone) QVERIFY2(!strictlyInside(r.stockAfter, p), says(p));
            }
        }
    }
    // The first markers, and what they cut, on shapes with small chamfers, round ends and clearance.
    void firstMarkersOnDrawnShapes() {
        const auto start = [&](const Profile& shape, Process what, Approach way, int tool, double dia, double bore, double length) {
            doc.reset();
            draw(shape);
            doc.edit("process", [&](State& s) {
                s.tools = testTools();
                s.setup.stockDiameter = dia; s.setup.stockBore = bore; s.setup.partLength = length; s.setup.faceAllowance = 1;
                ProcessTile a{1, true, true, {}};
                a.op.process = what; a.op.approach = way; a.op.toolId = tool;
                s.processes = {a};
            });
            w->viewer()->select(doc.state().sketch.connected(1).features);
        };
        const auto at = [&](Point a, Point b) { return w->markers() && distance(w->markers()->a, a) < 1e-3 && distance(w->markers()->b, b) < 1e-3; };
        const auto text = [&] { const Markers m = w->markers().value_or(Markers{}); return QString("%1 %2 - %3 %4").arg(m.a.z).arg(m.a.x).arg(m.b.z).arg(m.b.x); };
        const auto cut = [&] { if (!w->doIt()) return Box{1, 1, 1, 1}; w->waitForPaths(); const auto& r = w->results().back(); if (!r.error.empty() || !r.problems.empty()) qWarning() << r.error.c_str() << (r.problems.empty() ? "" : r.problems[0].c_str()); Polyline p; for (const Move& m : r.path.moves) if (m.kind != MoveKind::Rapid) p.push_back(m.to); return p.empty() ? Box{1, 1, 1, 1} : *bounds({p}); };
        const auto full = [&](Point p) { return strictlyInside(w->results().back().stockAfter, p); };
        const Profile ring{line(0, 37, 0, 69), line(0, 69, -0.5, 70), line(-0.5, 70, -59.5, 70), line(-59.5, 70, -60, 69), line(-60, 69, -60, 37), line(-60, 37, -59.5, 36), line(-59.5, 36, -0.5, 36), line(-0.5, 36, 0, 37)};
        // Chamfers smaller than the nose: the whole outside and the whole hole are still finished.
        start(ring, Process::Contour, Approach::Outside, 0, 74, 30, 60);
        QVERIFY2(at({0, 18.5}, {-60, 34.5}), qPrintable(text()));
        QVERIFY(cut().zMin < -60 && !full({-55, 35.5}));
        start(ring, Process::Contour, Approach::Inside, 3, 74, 34, 60);
        QVERIFY2(at({0, 18.5}, {-60, 18.5}), qPrintable(text()));
        QVERIFY(cut().zMin < -60 && !full({-55, 17.5}));
        // Clearance behind a seat is bored as well. A wide room behind it is for the other side, but a groove there is found.
        const auto seat = [&](double d) { return Profile{line(0, 40, 0, 80), line(0, 80, -60, 80), line(-60, 80, -60, d), line(-60, d, -20, d), line(-20, d, -20, 40), line(-20, 40, 0, 40)}; };
        start(seat(40.5), Process::Rough, Approach::Inside, 3, 84, 38, 60);
        QVERIFY2(at({0, 20}, {-60, 20.25}), qPrintable(text()));
        QVERIFY(cut().zMin < -60);
        start(seat(70), Process::Rough, Approach::Inside, 3, 84, 38, 60);
        QVERIFY2(at({0, 20}, {-20, 20}), qPrintable(text()));
        start(seat(70), Process::Groove, Approach::Inside, 3, 84, 38, 60);
        QVERIFY2(at({0, 20}, {-60, 35}), qPrintable(text()));
        // Each process has its own, until they are moved. The shape is still selected.
        const auto change = [&](Process to) { doc.edit("process", [&](State& s) { s.processes[0].op.process = to; }); };
        change(Process::Rough);
        QVERIFY2(at({0, 20}, {-20, 20}), qPrintable(text()));
        change(Process::Groove);
        QVERIFY2(at({0, 20}, {-60, 35}), qPrintable(text()));
        w->placeMarker(true, {-40, 35});
        change(Process::Rough);
        QVERIFY2(at({0, 20}, {-40, 35}), qPrintable(text()));
        // An open line with no more of the outside than its chamfer is a hole alone.
        start({line(-1, 80, 0, 78), line(0, 78, 0, 40), line(0, 40, -25, 40), line(-25, 40, -35, 48), line(-35, 48, -60, 48)}, Process::Rough, Approach::Inside, 3, 84, 38, 60);
        QVERIFY2(at({0, 20}, {-60, 24}), qPrintable(text()));
        // A round lip in front begins at its top, and a circle is cut all the way back.
        const Profile lip{{{-1, 30}, {-1, 20}, Point{-13, 25}, false}, line(-1, 40, -40, 40), line(-40, 40, -40, 60), line(-40, 60, -1, 60)};
        for (const Profile& p : {lip, reversed(lip)}) {
            start(p, Process::Contour, Approach::Inside, 3, 64, 36, 40);
            QVERIFY2(at({0, 25}, {-40, 20}), qPrintable(text()));
            start(p, Process::Contour, Approach::Face, 0, 64, 36, 40);
            QVERIFY2(at({-1, 30}, {-1, 20}), qPrintable(text())); // there is no flat front, so all that is seen from there
            QVERIFY(w->viewer()->offsetCircle(Offset::On));
            QVERIFY(std::abs(cut().zMax) < 1.5);
        }
        const Profile bead{{{0, 40}, {-40, 40}, Point{-20, 40}, true}, {{-40, 40}, {0, 40}, Point{-20, 40}, true}};
        start(bead, Process::Rough, Approach::Outside, 0, 126, 30, 40);
        QVERIFY2(at({0, 40}, {-40, 40}), qPrintable(text()));
        // Drawn open at the back, with the hole longer than the outside: each has its own side of the ring.
        const Profile open{line(-50, 80, -20, 80), line(-20, 80, -20, 60), line(-20, 60, 0, 60), line(0, 60, 0, 20), line(0, 20, -60, 20)};
        for (const Profile& p : {open, reversed(open)}) {
            start(p, Process::Contour, Approach::Outside, 0, 90, 0, 60);
            QVERIFY2(at({0, 10}, {-50, 40}), qPrintable(text()));
            QVERIFY(cut().zMin < -49);
            start(p, Process::Contour, Approach::Inside, 3, 90, 0, 60);
            QVERIFY2(at({0, 10}, {-60, 10}), qPrintable(text()));
        }
    }
    // Facing with the markers on more or less than the front face.
    void facingBetweenTheMarkers() {
        const auto start = [&](const Profile& shape, Process what, Point a, double past, Point b) {
            doc.reset();
            draw(shape);
            doc.edit("process", [&](State& s) {
                s.tools = testTools();
                s.setup.stockDiameter = 84; s.setup.partLength = 60; s.setup.faceAllowance = 1;
                ProcessTile p{1, true, true, {}};
                p.op.process = what; p.op.approach = Approach::Face; p.op.toolId = what == Process::Contour ? 1 : 0; p.op.undercuts = true;
                s.processes = {p};
            });
            w->viewer()->select(doc.state().sketch.connected(1).features);
            w->placeMarker(true, b);
            w->placeMarker(false, a);
            if (past > 0) QCOMPARE(w->moveMarker(false, past), QString());
            QVERIFY(w->doIt());
            w->waitForPaths();
        };
        // The chamfer and the face of a ring in one cut, on solid stock: straight on to the centre, and not down into the hole.
        const Profile ring{line(0, 30, 0, 76), line(0, 76, -2, 80), line(-2, 80, -40, 80), line(-40, 80, -40, 30), line(-40, 30, 0, 30)};
        for (const Profile& p : {ring, reversed(ring)}) {
            start(p, Process::Contour, {-2, 40}, 0, {0, 15});
            if (QTest::currentTestFailed()) return;
            QVERIFY(w->results().back().error.empty() && w->results().back().problems.empty());
            Polyline cut;
            for (const Move& m : w->results().back().path.moves) if (m.kind != MoveKind::Rapid) cut.push_back(m.to - doc.state().tools[1].tipOffset());
            for (const Point q : cut) if (q.x < 30) QVERIFY2(q.z > -0.01, qPrintable(QString("Z%1 X%2").arg(q.z).arg(q.x)));
            QVERIFY(bounds({cut})->xMin < 0.1);
            shot("markor_plan_fas");
        }
        // The floor of a recess in the front, and a dish, a little past their edges: only that much of the rim is cut.
        const Profile recess{line(0, 60, 0, 80), line(0, 80, -60, 80), line(-60, 80, -60, 24), line(-60, 24, -5, 24), line(-5, 24, -5, 60), line(-5, 60, 0, 60)};
        const Profile dish{line(0, 60, 0, 80), line(0, 80, -60, 80), line(-60, 80, -60, 24), line(-60, 24, -10, 24), line(-10, 24, 0, 60)};
        for (const Process what : {Process::Rough, Process::Contour}) for (const Profile& p : {recess, reversed(recess), dish, reversed(dish)}) {
            const bool flat = p.size() == recess.size();
            start(p, what, {flat ? -5.0 : 0.0, 30}, 3, {flat ? -5.0 : -10.0, 12});
            if (QTest::currentTestFailed()) return;
            const Region& left = w->results().back().stockAfter; // these inserts cannot cut the dish itself
            for (const Point q : {Point{-0.5, 34.5}, Point{-1, 35}, Point{-4, 38}}) QVERIFY2(strictlyInside(left, q), qPrintable(QString("Z%1 X%2").arg(q.z).arg(q.x)));
            if (flat) QVERIFY(!strictlyInside(left, {-3, 20}) && !strictlyInside(left, {-3, 32}) && strictlyInside(left, {-6, 20}));
        }
    }
    // A finishing cut across a front with a groove, over stock with a hole, and with only the hole drawn.
    void finishingTheFront() {
        const auto run = [&](const Profile& shape, double dia, double bore, bool reverse) {
            doc.reset();
            draw(shape);
            doc.edit("process", [&](State& s) {
                s.tools = testTools();
                s.setup.stockDiameter = dia; s.setup.stockBore = bore; s.setup.partLength = 60; s.setup.faceAllowance = 1;
                ProcessTile p{1, true, true, {}};
                p.op.process = Process::Contour; p.op.approach = Approach::Face; p.op.toolId = 1; p.op.reverse = reverse;
                s.processes = {p};
            });
            w->viewer()->select(doc.state().sketch.connected(1).features);
            if (!w->doIt()) return Region{};
            w->waitForPaths();
            return w->results().back().error.empty() && w->results().back().problems.empty() ? w->results().back().stockAfter : Region{};
        };
        const auto full = [](const Region& left, double x) { return strictlyInside(left, {0.5, x}); };
        // The land with the markers is cut, also when the one outside the groove is wider.
        const auto grooved = [](double outside, double a, double b) { return Profile{line(0, 30, 0, a), line(0, a, -3, a), line(-3, a, -3, b), line(-3, b, 0, b), line(0, b, 0, outside), line(0, outside, -60, outside), line(-60, outside, -60, 30), line(-60, 30, 0, 30)}; };
        for (const Profile& p : {grooved(80, 50, 58), reversed(grooved(80, 50, 58)), grooved(100, 44, 52)}) for (const double bore : {0.0, 28.0}) {
            const Region left = run(p, 104, bore, false);
            QVERIFY(w->markers() && distance(w->markers()->b, {0, 15}) < 1e-3);
            QVERIFY2(!left.empty() && !full(left, 15.5) && !full(left, 21.5) && full(left, 38), qPrintable(QString::number(bore)));
        }
        // With a hole in the stock the cut stops there, and from the hole out it comes in through it.
        const Profile ring{line(0, 30, 0, 80), line(0, 80, -60, 80), line(-60, 80, -60, 30), line(-60, 30, 0, 30)};
        for (const bool reverse : {false, true}) {
            const Region left = run(ring, 84, 28, reverse);
            QVERIFY(!left.empty() && !full(left, 15) && !full(left, 38));
            Polyline cut;
            for (const Move& m : w->results().back().path.moves) if (m.kind != MoveKind::Rapid) cut.push_back(m.to - doc.state().tools[1].tipOffset());
            QVERIFY2(reverse ? bounds({cut})->xMin < 14 : bounds({cut})->xMin > 12, qPrintable(QString::number(bounds({cut})->xMin)));
            if (reverse) for (std::size_t i = 1; i < cut.size(); ++i) QVERIFY(cut[i].z > cut[i - 1].z - 1e-3 || cut[i].x < 14); // not straight down into the face
        }
        // Only a countersink is drawn: the whole front is cut, from just outside the stock.
        const Region left = run({line(0, 40, -10, 10)}, 64, 0, false);
        QVERIFY(!left.empty() && !full(left, 0.5) && !full(left, 15) && !full(left, 31));
    }
    // What is taken with the mouse is what is under it, and it stays there.
    void handlesUnderTheMouse() {
        Viewer* v = w->viewer();
        const auto start = [&](const Profile& shape, Approach way, double dia) {
            doc.reset();
            draw(shape);
            doc.edit("process", [&](State& s) {
                s.tools = testTools();
                s.setup.stockDiameter = dia; s.setup.partLength = 40; s.setup.faceAllowance = 1;
                ProcessTile p{1, true, true, {}};
                p.op.approach = way; p.op.toolId = 0;
                s.processes = {p};
            });
            v->lookAt(doc.state().plane());
            v->fitAll();
            v->select(doc.state().sketch.connected(1).features);
            QTest::qWait(50);
        };
        const auto on = [&](Point p) { return v->onScreen(gp_Pnt(p.x, 0, p.z)); };
        const auto off = [](QPoint a, QPoint b) { return (a - b).manhattanLength(); };
        // The black circle follows the mouse all the way to the white one.
        start({line(0, 60, -40, 60)}, Approach::Outside, 66);
        QPoint at = v->markerHandle(true, MarkerGrip::Circle);
        const int way = on({-3, 30}).x() - at.x();
        QTest::mousePress(v, Qt::LeftButton, {}, at);
        for (int i = 1; i <= way; i += 3) {
            QTest::mouseMove(v, at + QPoint(i, 0));
            QVERIFY2(off(v->markerHandle(true, MarkerGrip::Circle), at + QPoint(i, 0)) < 5, qPrintable(QString::number(i)));
        }
        QTest::mouseRelease(v, Qt::LeftButton, {}, at + QPoint(way, 0));
        QTest::qWait(50);
        QVERIFY(w->markers()->a == (Point{0, 30}) && w->markers()->b.z > -4 && w->markers()->b.z < -2);
        // The black point is right behind the white one, and it is the black one that is pressed.
        const double apart = 12.0 * 40 / (on({0, 30}).x() - on({-40, 30}).x());
        w->placeMarker(true, {-apart, 30});
        QTest::qWait(50);
        const QPoint dot = v->markerHandle(true, MarkerGrip::Free), to = on({-20, 30});
        QTest::mousePress(v, Qt::LeftButton, {}, dot);
        QTest::mouseMove(v, (dot + to) / 2);
        QTest::mouseMove(v, to);
        QTest::mouseRelease(v, Qt::LeftButton, {}, to);
        QTest::qWait(50);
        QVERIFY(w->markers()->a == (Point{0, 30}));
        QVERIFY2(std::abs(w->markers()->b.z + 20) < 1, qPrintable(QString::number(w->markers()->b.z)));
        // On a thin wall, the circle in the middle lies between the two markers.
        for (const double wall : {2.5, 4.0}) {
            start({line(0, 60 - 2 * wall, 0, 60), line(0, 60, -40, 60), line(-40, 60, -40, 60 - 2 * wall), line(-40, 60 - 2 * wall, 0, 60 - 2 * wall)}, Approach::Face, 62);
            QVERIFY(v->offsetCircle(Offset::On));
            QTest::mouseClick(v, Qt::LeftButton, {}, *v->offsetCircle(Offset::On));
            QTest::qWait(50);
            QVERIFY(doc.state().processes[0].op.onLine);
        }
        // The arrow that turns the cut is in the picture, also when there is little stock outside the start.
        for (const double stock : {101.0, 104.0, 110.0}) {
            start({line(0, 60, 0, 100), line(0, 100, -40, 100), line(-40, 100, -40, 60), line(-40, 60, 0, 60)}, Approach::Face, stock);
            QVERIFY(v->otherArrow() && v->rect().adjusted(10, 10, -10, -10).contains(*v->otherArrow()));
            if (stock == 101.0) shot("markor_pil");
            QTest::mouseClick(v, Qt::LeftButton, {}, *v->otherArrow());
            QTest::qWait(50);
            QVERIFY(w->markerAtEnd(false));
        }
    }
    // A ring is faced to the centre when the stock is solid, and to its hole when there is one. Drawn or as a model it is the same.
    void facingARing() {
        for (const Process what : {Process::Rough, Process::Contour}) for (const double bore : {0.0, 28.0}) for (const bool model : {false, true}) {
            doc.reset();
            if (!model) draw({line(0, 30, 0, 80), line(0, 80, -40, 80), line(-40, 80, -40, 30), line(-40, 30, 0, 30)});
            doc.edit("process", [&](State& s) {
                s.tools = testTools();
                if (model) s.addBody("Ring", BRepAlgoAPI_Cut(BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0, 0, -40), gp_Dir(0, 0, 1)), 40, 40).Shape(), BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0, 0, -50), gp_Dir(0, 0, 1)), 15, 60).Shape()).Shape());
                s.setup.stockDiameter = 84; s.setup.partLength = 40; s.setup.faceAllowance = 1; s.setup.stockBore = bore;
                ProcessTile p{1, true, true, {}};
                p.op.process = what; p.op.approach = Approach::Face; p.op.toolId = what == Process::Contour ? 1 : 0;
                s.processes = {p};
            });
            if (model) w->selectBody(doc.state().bodies[0].uid); else w->viewer()->select(doc.state().sketch.connected(1).features);
            QVERIFY(w->markers() && distance(w->markers()->a, {0, 40}) < 1e-6 && distance(w->markers()->b, {0, 15}) < 1e-6);
            QVERIFY(w->doIt());
            w->waitForPaths();
            const auto& r = w->results().back();
            QVERIFY(r.error.empty() && r.problems.empty() && !r.path.moves.empty());
            double low = 1e9;
            for (const Move& m : r.path.moves) low = std::min(low, m.to.x);
            QVERIFY2(bore > 0 ? low > 11 && low < 14 : low < 0, qPrintable(QString::number(low)));
            QVERIFY(!strictlyInside(r.stockAfter, {0.5, bore > 0 ? 14.5 : 5}));
        }
    }
    // Turned around, white is where the cut starts, and the menu means the same.
    void markersWhenTheCutIsTurned() {
        draw({line(0, 40, -30, 40), line(-30, 40, -30, 60)});
        doc.edit("processes", [](State& s) { ProcessTile a{1, true, true, {}}; a.op.process = Process::Contour; a.op.toolId = 1; a.op.reverse = true; s.processes = {a}; });
        w->viewer()->select(doc.state().sketch.connected(1).features);
        QVERIFY(w->markers());
        QVERIFY(w->markerAtEnd(false) && !w->markerAtEnd(true));
        doc.edit("way", [](State& s) { s.processes[0].op.reverse = false; });
        QVERIFY(!w->markerAtEnd(false) && w->markerAtEnd(true));
    }
    void centreDrill() {
        w->openTool(50);
        Palette* p = w->toolPalette();
        const auto tool = [&] { for (const Tool& t : doc.state().tools) if (t.tile == 50) return t; return Tool{}; };
        QTest::mouseClick(p->findChild<QToolButton*>("kind_centre"), Qt::LeftButton);
        w->commitForms();
        QCOMPARE(tool().centre, std::string("A"));
        QVERIFY2(tool().problem().empty(), tool().problem().c_str());
        auto *form = p->findChild<QComboBox*>("centreForm"), *size = p->findChild<QComboBox*>("centreSize");
        QCOMPARE(size->count(), 15); // 14 sizes, and own measures
        for (const int k : {1, 2, 0}) {
            form->setCurrentIndex(k);
            emit form->activated(k);
            for (int i = 0; i + 1 < size->count(); ++i) {
                size->setCurrentIndex(i);
                emit size->activated(i);
                w->commitForms();
                QVERIFY2(tool().problem().empty(), tool().problem().c_str());
                QCOMPARE(size->currentIndex(), i);
            }
            shot(k == 1 ? "senterbor_b" : k == 2 ? "senterbor_r" : "senterbor_a");
        }
        const int at = size->findText("A 4 / 10");
        QVERIFY(at >= 0);
        size->setCurrentIndex(at);
        emit size->activated(at);
        w->commitForms();
        QCOMPARE(tool().diameter, 4.0);
        QCOMPARE(tool().bodyDiameter, 10.0);
        p->close();
        // The depth and the diameter at the front follow each other.
        doc.edit("process", [](State& s) {
            s.setup.stockDiameter = 50; s.setup.partLength = 60; s.setup.faceAllowance = 0;
            ProcessTile a{1, true, true, {}};
            a.op.process = Process::Drill;
            for (std::size_t i = 0; i < s.tools.size(); ++i) if (s.tools[i].tile == 50) a.op.toolId = static_cast<int>(i);
            s.processes = {a};
        });
        w->openProcess(1);
        auto *depth = w->processPalette()->findChild<QDoubleSpinBox*>("holeDepth"), *mouth = w->processPalette()->findChild<QDoubleSpinBox*>("mouth");
        QVERIFY(depth && mouth && !mouth->isHidden());
        mouth->setValue(8.5);
        QVERIFY(std::abs(tool().centreMouth(depth->value()) - 8.5) < 0.01);
        shot("senterbor_prosess");
        w->processPalette()->close();
        QVERIFY(w->doIt());
        w->waitForPaths();
        const auto& r = w->results().back();
        QVERIFY2(r.error.empty() && r.problems.empty(), (r.error + (r.problems.empty() ? "" : r.problems[0])).c_str());
        const Region cone = r.stockAfter;
        double wide = 1e9;
        for (const Polyline& l : cone) for (const Point q : l) if (std::abs(q.z) < 1e-3) wide = std::min(wide, q.x);
        QVERIFY2(std::abs(wide - 4.25) < 0.02, qPrintable(QString::number(wide)));
        w->setPlayback(w->playbackLength() - 1);
        w->viewer()->fitAll();
        shot("senterbor_simulering");
    }
    void dynamicGroove() {
        doc.edit("groove", [](State& s) {
            s.setup.stockDiameter = 120; s.setup.partLength = 100; s.setup.faceAllowance = 0;
            s.part = subtract(cylinderStock(100, 120, 0, 0, 0), {{{-60, 30}, {-20, 30}, {-20, 70}, {-60, 70}}});
            ProcessTile a{1, true, true, {}};
            a.op.process = Process::Groove; a.op.limits.zStart = -20; a.op.limits.zEnd = -60;
            for (std::size_t i = 0; i < s.tools.size(); ++i) if (s.tools[i].kind == ToolKind::Groove) {
                a.op.toolId = static_cast<int>(i);
                s.tools[i].width = 6; s.tools[i].noseRadius = 3; s.tools[i].edgeLength = 40;
                s.tools[i].fitHolder();
            }
            s.processes = {a};
        });
        w->openProcess(1);
        Palette* p = w->processPalette();
        QComboBox* how = nullptr;
        for (auto* c : p->findChildren<QComboBox*>()) if (c->count() == kGrooveRoughs) how = c;
        QVERIFY(how);
        how->setCurrentIndex(static_cast<int>(GrooveRough::Dynamic));
        emit how->activated(static_cast<int>(GrooveRough::Dynamic));
        QVERIFY(!p->findChild<QDoubleSpinBox*>("rollRadius")->isHidden() && !p->findChild<QCheckBox*>("thinChips")->isHidden());
        shot("dynamisk_prosess");
        p->close();
        QCOMPARE(doc.state().processes[0].op.grooveRough, GrooveRough::Dynamic);
        QVERIFY(std::abs(doc.state().processes[0].op.depthOfCut - 0.9) < 1e-9);
        QVERIFY(w->doIt());
        w->waitForPaths();
        const auto& r = w->results()[0];
        QVERIFY2(r.error.empty(), r.error.c_str());
        QVERIFY2(r.problems.empty(), r.problems.empty() ? "" : r.problems[0].c_str());
        w->operationList()->select({1});
        w->viewer()->lookAt(doc.state().plane());
        w->viewer()->fitAll();
        shot("dynamisk_baner");
        w->setPlayback(w->playbackLength() / 3);
        shot("dynamisk_simulering");
    }
    // The other ways to rough, with a round insert, and the stop for a new one.
    void waysToRough() {
        doc.edit("shaft", [](State& s) {
            s.setup.stockDiameter = 90; s.setup.partLength = 90; s.setup.faceAllowance = 0;
            s.part = normalized({{{0, 0}, {0, 20}, {-30, 20}, {-45, 30}, {-60, 30}, {-60, 40}, {-90, 40}, {-90, 0}}});
            Tool& t = s.tools[0];
            t.insert = "R"; t.inscribed = 8; t.noseRadius = 4; t.name = "RCMT 0803"; t.fitHolder();
            ProcessTile a{1, true, true, {}};
            a.op.process = Process::Rough; a.op.toolId = 0; a.op.limits.zEnd = -60; a.op.depthOfCut = 2;
            s.processes = {a};
        });
        w->openProcess(1);
        Palette* p = w->processPalette();
        auto *style = p->findChild<QComboBox*>("roughStyle"), *stop = p->findChild<QComboBox*>("insertChange");
        QVERIFY(style && stop);
        QCOMPARE(style->count(), kRoughStyles);
        QVERIFY(p->findChild<QDoubleSpinBox*>("rollRadius")->isHidden() && p->findChild<QDoubleSpinBox*>("insertLength")->isHidden() && p->findChild<QDoubleSpinBox*>("insertTime")->isHidden());
        QVERIFY(!p->findChild<QCheckBox*>("roundFeed")->isHidden() && p->findChild<QLabel*>("roundFeedText")->text().contains("87"));
        p->findChild<QCheckBox*>("rampLayers")->setChecked(true);
        p->findChild<QCheckBox*>("roundFeed")->setChecked(true);
        stop->setCurrentIndex(1);
        QVERIFY(!p->findChild<QDoubleSpinBox*>("insertLength")->isHidden());
        p->findChild<QDoubleSpinBox*>("insertLength")->setValue(60);
        shot("grovdreiing_lag");
        const auto made = [&] {
            [&] { QVERIFY(w->doIt(!doc.state().operations.empty())); }();
            w->waitForPaths();
            const auto& r = w->results()[0];
            return r.error.empty() && r.problems.empty() ? QString() : QString::fromStdString(r.error + (r.problems.empty() ? "" : r.problems[0]));
        };
        p->close();
        QCOMPARE(made(), QString());
        QVERIFY(std::ranges::any_of(w->results()[0].path.moves, &Move::newInsert));
        const auto kept = doc.state().operations;
        QVERIFY(kept[0].rampLayers && kept[0].roundFeed && kept[0].insertChange == InsertChange::Length && kept[0].insertLength == 60);
        const QString file = dir.filePath("grov.ncam");
        QCOMPARE(doc.save(file), QString());
        QCOMPARE(doc.load(file), QString());
        QCOMPARE(doc.state().operations, kept);
        w->viewer()->lookAt(doc.state().plane());
        for (const RoughStyle s : {RoughStyle::Dynamic, RoughStyle::Follow}) {
            w->openOperation(1);
            style = p->findChild<QComboBox*>("roughStyle");
            style->setCurrentIndex(static_cast<int>(s));
            emit style->activated(static_cast<int>(s));
            QVERIFY(p->findChild<QDoubleSpinBox*>("rollRadius")->isHidden() == (s != RoughStyle::Dynamic));
            p->findChild<QCheckBox*>("bothWays")->setChecked(true);
            p->findChild<QComboBox*>("insertChange")->setCurrentIndex(0);
            shot(s == RoughStyle::Dynamic ? "grovdreiing_dynamisk" : "grovdreiing_form");
            p->close();
            if (s == RoughStyle::Dynamic) QVERIFY(std::abs(doc.state().processes[0].op.depthOfCut - 0.8) < 1e-9);
            QCOMPARE(made(), QString());
            w->viewer()->fitAll();
            shot(s == RoughStyle::Dynamic ? "grovdreiing_dynamisk_baner" : "grovdreiing_form_baner");
        }
    }
    // One operation by itself, and stops that are chosen before operations.
    void simulateOneAndStop() {
        draw({line(0, 40, -30, 40), line(-30, 40, -30, 60), line(-30, 60, -60, 60)});
        doc.edit("ops", [](State& s) {
            s.setup.stockDiameter = 64; s.setup.partLength = 60; s.setup.faceAllowance = 1;
            s.part = {{{0, 0}, {0, 20}, {-30, 20}, {-30, 30}, {-60, 30}, {-60, 0}}};
            Operation a; a.tile = 1; a.limits.zEnd = -50;
            Operation b = a; b.tile = 2; b.process = Process::Contour; b.toolId = 1;
            Operation c = b; c.tile = 3;
            s.operations = {a, b, c};
        });
        w->waitForPaths();
        for (const auto& r : w->results()) QVERIFY2(r.error.empty(), r.error.c_str());
        const int one = static_cast<int>(w->results()[0].path.moves.size()), two = static_cast<int>(w->results()[1].path.moves.size());
        auto *only = w->simPalette()->findChild<QComboBox*>("simOnly");
        auto *slider = w->simPalette()->findChild<QSlider*>("simWhere"), *speed = w->simPalette()->findChild<QSlider*>("speed");
        auto *play = w->findChild<QToolButton*>("play"), *stops = w->findChild<QToolButton*>("simStops");
        w->simPalette()->open();
        QCOMPARE(only->count(), 4);
        only->setCurrentIndex(2);
        emit only->activated(2);
        QCOMPARE(slider->minimum(), one);
        QCOMPARE(slider->maximum(), one + two);
        QCOMPARE(w->played(), static_cast<double>(one));
        QCOMPARE(w->shownStock(), w->results()[1].before.stock); // drawn to where it starts
        shot("simuler_en");
        const auto stockAt = [&](std::size_t k, double n) { return Playback().at(doc.state().job(), w->results(), k, n).stock; };
        for (const int v : {one + 2, one + two, one + 1, one + two - 2}) slider->setValue(v); // it does not wait for the pictures
        QTRY_VERIFY(w->pictureIsShown());
        QCOMPARE(w->shownStock(), stockAt(1, two - 2));
        w->setPlayback(one);
        speed->setValue(100);
        const auto run = [&] { play->setChecked(true); return QTest::qWaitFor([&] { return !play->isChecked(); }, 20000); };
        QVERIFY(run());
        QCOMPARE(w->played(), static_cast<double>(one + two));
        w->setPlayback(0);
        QCOMPARE(w->played(), static_cast<double>(one)); // stays inside
        w->simulateOnly(0);
        QCOMPARE(slider->minimum(), 0);
        QCOMPARE(slider->maximum(), w->playbackLength());
        // Stops. They are saved with the operation, and change no toolpath.
        const auto* const before = w->results().data(); // the same results all the time
        w->stopBefore({2}, true);
        QVERIFY(doc.state().operations[1].simulationStop);
        const QString file = dir.filePath("stopp.ncam");
        QVERIFY(doc.save(file).isEmpty());
        w->setPlayback(0);
        QVERIFY(run());
        QCOMPARE(w->played(), static_cast<double>(one));
        shot("simuler_stopp");
        QVERIFY(run()); // goes on
        QCOMPARE(w->played(), static_cast<double>(w->playbackLength()));
        stops->setChecked(false);
        w->setPlayback(0);
        QVERIFY(run());
        QCOMPARE(w->played(), static_cast<double>(w->playbackLength()));
        stops->setChecked(true);
        emit stops->menu()->aboutToShow();
        QStringList names;
        for (const QAction* a : stops->menu()->actions()) if (a->isCheckable()) names << a->text() + (a->isChecked() ? " *" : "");
        QCOMPARE(names.size(), 5);
        QVERIFY(!names[0].endsWith('*') && names[1].endsWith('*') && !names[2].endsWith('*'));
        for (QAction* a : stops->menu()->actions()) if (a->text() == names[3]) a->setChecked(true); // every tool change
        w->stopBefore({2}, false);
        w->setPlayback(0);
        QVERIFY(run());
        QCOMPARE(w->played(), static_cast<double>(one));
        QSettings().setValue("simStopTool", false);
        w->simulateTo(3);
        QCOMPARE(w->played(), static_cast<double>(one + two));
        QCOMPARE(w->results().data(), before);
        // The operation that was chosen is gone.
        w->simulateOnly(3);
        doc.edit("fewer", [](State& s) { s.operations.pop_back(); });
        w->waitForPaths();
        QCOMPARE(slider->minimum(), 0);
        QCOMPARE(slider->maximum(), one + two);
        speed->setValue(48);
        w->simPalette()->close();
    }
    void aDeactivatedTransferIsNotSimulated() {
        doc.edit("ops", [](State& s) {
            s.setup.stockDiameter = 64; s.setup.partLength = 60;
            s.part = {{{0, 0}, {0, 20}, {-30, 20}, {-30, 30}, {-60, 30}, {-60, 0}}};
            Operation a; a.tile = 1; a.limits.zEnd = -50;
            Operation b; b.tile = 2; b.process = Process::Transfer; b.transferW = -500;
            s.operations = {a, b};
        });
        w->waitForPaths();
        const int turning = static_cast<int>(w->results()[0].path.moves.size());
        QVERIFY(w->results()[1].error.empty());
        QCOMPARE(w->playbackLength(), turning + 2);
        doc.edit("off", [](State& s) { s.operations[1].off = true; });
        w->waitForPaths();
        QCOMPARE(w->playbackLength(), turning);
        w->setPlayback(w->playbackLength());
        QVERIFY(!w->shownStock().empty());
        QVERIFY(!w->viewer()->atSecond());
    }
    void aComputerWithTwoGraphicsCards() {
#if defined(__linux__)
        const auto put = [&](const QString& name, const char* text) {
            QDir().mkpath(QFileInfo(dir.filePath(name)).path());
            QFile f(dir.filePath(name));
            QVERIFY(f.open(QIODevice::WriteOnly) && f.write(text) > 0);
        };
        const auto has = [&](const char* driver) { return hasFastGraphicsCard(dir.filePath(driver).toStdString(), dir.filePath("pci").toStdString()); };
        put("version", "NVRM version\n");
        QVERIFY(!has("version")); // no devices at all
        put("pci/0000:01:00.0/class", "0x030000\n"); put("pci/0000:01:00.0/vendor", "0x10de\n");
        put("pci/0000:02:00.0/class", "0x020000\n"); put("pci/0000:02:00.0/vendor", "0x8086\n");
        QVERIFY(!has("version")); // only that one draws
        put("pci/0000:05:00.0/class", "0x038000\n"); put("pci/0000:05:00.0/vendor", "0x1002\n");
        QVERIFY(has("version"));
        QVERIFY(!has("no driver"));
#endif
        QVERIFY(fastCardVariables().empty()); // the tests draw with what there is
        QVERIFY(startOutside(QCoreApplication::applicationFilePath(), {"-functions"}));
        QVERIFY(!startOutside(dir.filePath("nothing here"), {}));
    }
    void deactivateOperations() {
        draw({line(0, 40, -30, 40), line(-30, 40, -30, 60), line(-30, 60, -60, 60)});
        doc.edit("ops", [](State& s) {
            s.setup.stockDiameter = 64; s.setup.partLength = 60; s.setup.faceAllowance = 1;
            s.part = {{{0, 0}, {0, 20}, {-30, 20}, {-30, 30}, {-60, 30}, {-60, 0}}};
            Operation a; a.tile = 1; a.limits.zEnd = -50; a.comment = "GROV";
            Operation b = a; b.tile = 2; b.process = Process::Contour; b.toolId = 1; b.comment = "FERDIG";
            Operation c = b; c.tile = 3; c.comment = "EN GANG TIL";
            s.operations = {a, b, c};
        });
        w->waitForPaths();
        const auto steps = [&](std::size_t i) { return static_cast<int>(w->results()[i].path.moves.size()); };
        const int one = steps(0), two = steps(1), three = steps(2);
        const QString file = dir.filePath("av.nc"), all = dir.filePath("alle.nc");
        const auto read = [](const QString& f) { QFile in(f); return in.open(QIODevice::ReadOnly) ? in.readAll() : QByteArray(); };
        QVERIFY(w->post(all));
        QVERIFY(read(all).contains("FERDIG"));
        auto* list = w->operationList();
        auto* off = w->postPalette()->findChild<QLabel*>("postOff");
        auto* only = w->simPalette()->findChild<QComboBox*>("simOnly");
        QVERIFY(off->isHidden());
        const auto entry = [&](const QString& text, int tile) { // presses it in the right-click menu; the others that cannot be used come back
            QStringList dead;
            bool pressed = false;
            QTimer::singleShot(200, this, [&] {
                auto* m = qobject_cast<QMenu*>(QApplication::activePopupWidget());
                if (!m) return;
                for (QAction* a : m->actions()) if (!a->isEnabled()) dead << a->text();
                if (text == "Aktiver") shot("deaktivert_meny");
                for (QAction* a : m->actions()) if (a->text().section('\t', 0, 0) == text) { pressed = true; a->trigger(); break; }
                m->close();
            });
            QTest::mouseClick(list->canvas(), Qt::RightButton, {}, list->centre(tile));
            w->waitForPaths();
            return std::pair{pressed, dead};
        };

        // One operation, from the right-click menu.
        QVERIFY(entry("Deaktiver", 2).first);
        QVERIFY(doc.state().operations[1].off && !doc.state().operations[0].off && !doc.state().operations[2].off);
        QCOMPARE(w->results().size(), 3u);
        QCOMPARE(steps(1), 0);
        QCOMPARE(w->playbackLength(), one + steps(2));
        QCOMPARE(only->count(), 3); // all of them, and the two that are left
        QVERIFY(!off->isHidden() && off->text().endsWith(": 2"));
        QCOMPARE(w->viewer()->shownPaths(), 0u); // it is the selected one
        QVERIFY(w->post(file));
        QVERIFY(!read(file).contains("FERDIG") && read(file).contains("GROV") && read(file).contains("EN GANG TIL"));
        ReportData d;
        d.job = doc.state().job();
        d.results = w->results();
        const QString page = reportHtml(doc.state(), d); // the operator gets what is in the program
        QVERIFY(!page.contains("FERDIG") && page.contains("GROV") && page.contains("EN GANG TIL"));
        w->postPalette()->open();
        shot("deaktivert");
        w->postPalette()->close();
        list->select({1});
        shot("deaktivert_ikke_valgt");
        list->setLarge(false);
        shot("deaktivert_smaa");
        list->setLarge(true);

        // It is saved, also in the file.
        const QString part = dir.filePath("av.ncam");
        QVERIFY(doc.save(part).isEmpty());
        Document again;
        QVERIFY(again.load(part).isEmpty());
        QVERIFY(again.state().operations[1].off && !again.state().operations[0].off);

        // Opened, it can be changed and made again, and is still off. A new one from the same process is on.
        w->openOperation(2);
        QVERIFY(!doc.state().processes[0].op.off);
        w->processPalette()->close();
        list->select({2});
        QVERIFY(w->doIt(true));
        QVERIFY(doc.state().operations[1].off);
        QVERIFY(w->doIt());
        QCOMPARE(doc.state().operations.size(), 4u);
        QVERIFY(!doc.state().operations[3].off);
        doc.undo();
        doc.undo();

        // Back on, from the menu. What needs a toolpath cannot be chosen until then.
        const auto [pressed, dead] = entry("Aktiver", 2);
        QVERIFY(pressed);
        QVERIFY(dead.contains("Simuler bare denne operasjonen") && dead.contains("Simuler fram til denne operasjonen"));
        QVERIFY(!doc.state().operations[1].off);
        QCOMPARE(w->playbackLength(), one + two + three);
        QVERIFY(off->isHidden());
        QVERIFY(w->post(file));
        QCOMPARE(withoutOrigin(read(file)), withoutOrigin(read(all)));

        // The tool of an operation that is off is not changed to, so the simulation does not stop there.
        doc.edit("same tool", [](State& n) { n.operations[2].toolId = 0; });
        w->waitForPaths();
        auto *speed = w->simPalette()->findChild<QSlider*>("speed");
        auto *play = w->findChild<QToolButton*>("play"), *stops = w->findChild<QToolButton*>("simStops");
        QSettings().setValue("simStopTool", true);
        stops->setChecked(true);
        speed->setValue(100);
        const auto run = [&] { w->setPlayback(0); play->setChecked(true); return QTest::qWaitFor([&] { return !play->isChecked(); }, 20000); };
        QVERIFY(run());
        QCOMPARE(w->played(), static_cast<double>(one)); // the contour in the middle has another tool
        w->activate({2}, false);
        w->waitForPaths();
        QVERIFY(run());
        QCOMPARE(w->played(), static_cast<double>(w->playbackLength()));
        QSettings().setValue("simStopTool", false);
        speed->setValue(48);
        w->simPalette()->close();
        doc.undo();
        doc.undo();
        w->waitForPaths();

        // Several at once with the keyboard: one that is on turns all of them off, and then all of them on.
        w->activate({1}, false);
        list->select({1, 2, 3});
        w->activateSelected();
        QVERIFY(std::ranges::all_of(doc.state().operations, &Operation::off));
        w->waitForPaths();
        QCOMPARE(w->playbackLength(), 0);
        w->setPlayback(0); // only the stock is left to see
        QCOMPARE(w->shownStock(), doc.state().job().work.stock);
        shot("deaktivert_alle");
        w->simPalette()->close();
        QVERIFY(!w->post(file)); // nothing to write
        QCOMPARE(boxes.size(), 1);
        boxes.clear();
        list->select({3});
        QVERIFY(entry("Aktiver alle", 3).first);
        QVERIFY(std::ranges::none_of(doc.state().operations, &Operation::off));
        doc.undo();
        QVERIFY(std::ranges::all_of(doc.state().operations, &Operation::off));
        w->waitForPaths();
    }
    void drawnJaws() {
        // The files that come with the program can all be used.
        const QString mine = jawDir();
        jawDir() = NORDCAM_JAWS;
        const QStringList examples = jawFiles();
        QVERIFY(examples.size() >= 4);
        for (const QString& f : examples) QVERIFY2(loadJaw(f), qPrintable(f));
        jawDir() = mine;
        QVERIFY(QDir().mkpath(mine));
        for (const QString& f : examples) QVERIFY(QFile::copy(QString(NORDCAM_JAWS) + "/" + f, mine + "/" + f) || QFile::exists(mine + "/" + f));
        { QFile f(mine + "/broken.ncamjaw"); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("{}"); }
        QVERIFY(!loadJaw("broken.ncamjaw"));
        QVERIFY(QFile::remove(mine + "/broken.ncamjaw"));

        doc.edit("part", [](State& s) {
            s.setup.partLength = 80; s.setup.stockDiameter = 120; s.setup.faceAllowance = 0; s.setup.backAllowance = 35;
            s.part = cylinderStock(80, 110, 0, 0, 0);
            Operation o; o.process = Process::Contour; o.tile = 1; o.limits.zEnd = -60;
            s.operations = {o};
        });
        w->openSetup();
        auto* tabs = w->setupPalette()->findChild<QTabWidget*>("setupTabs");
        tabs->setCurrentIndex(1);
        auto* page = tabs->findChild<QWidget*>("chuckPage0");
        page->findChild<QCheckBox*>("on")->setChecked(true);
        QString trouble;
        QTimer::singleShot(300, w.get(), [&] {
            auto* d = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (!d || d->objectName() != "jawDialog") { trouble = "no window"; if (d) d->reject(); return; }
            auto* list = d->findChild<QListWidget*>("jawFiles");
            const auto found = list->findItems("three steps", Qt::MatchContains);
            if (list->count() < 4 || found.isEmpty()) { trouble = "no files"; d->reject(); return; }
            for (int i = 0; i < list->count(); ++i) {
                emit list->itemClicked(list->item(i));
                QTest::qWait(60);
                if (const QString folder = qEnvironmentVariable("NORDCAM_SHOTS"); !folder.isEmpty()) d->grab().save(folder + QString("/bakker_eksempel%1.png").arg(i));
            }
            emit list->itemClicked(list->findItems("three steps", Qt::MatchContains)[0]);
            auto* table = d->findChild<QTableWidget*>("jawSteps");
            if (table->rowCount() != 3) trouble = "steps";
            table->item(1, 1)->setText("124,5");
            QTest::qWait(20);
            table->item(1, 2)->setText("5");
            QTest::qWait(20);
            table->selectRow(1);
            auto *nose = d->findChild<QDoubleSpinBox*>("shapeNose"), *sides = d->findChild<QDoubleSpinBox*>("shapeNoseAngle");
            if (sides->isEnabled()) trouble = "an angle that does nothing"; // the inner end is as wide as the jaw
            nose->setValue(20);
            if (!sides->isEnabled()) trouble = "the angle cannot be used";
            nose->setValue(0);
            for (int c = 0; c < 4; ++c) if (helpFor(table->horizontalHeader()->viewport(), {table->horizontalHeader()->sectionViewportPosition(c) + 5, 5}, true).isEmpty()) trouble = "a column without a balloon";
            auto* use = d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
            if (!use->isEnabled()) trouble = "problem: " + d->findChild<QLabel*>("jawProblem")->text();
            table->item(0, 0)->setText("30"); // deeper than the next one
            QTest::qWait(20);
            if (use->isEnabled()) trouble = "wrong measures were taken";
            table->item(0, 0)->setText("12");
            QTest::qWait(20);
            QTimer::singleShot(200, d, [&] {
                auto* n = qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
                if (!n) { trouble = "no name"; return; }
                n->setTextValue("Mine & 124");
                n->accept();
            });
            d->findChild<QPushButton*>("jawSaveAs")->click();
            if (const QString folder = qEnvironmentVariable("NORDCAM_SHOTS"); !folder.isEmpty()) d->grab().save(folder + "/bakker_tegne.png");
            for (auto* b : d->findChildren<QWidget*>()) if ((qobject_cast<QAbstractSpinBox*>(b) || qobject_cast<QPushButton*>(b)) && b->objectName() != "" && helpFor(b, {}, true).isEmpty()) trouble = "no balloon: " + b->objectName();
            d->accept();
        });
        page->findChild<QPushButton*>("drawJaws")->click();
        QVERIFY2(trouble.isEmpty(), qPrintable(trouble));
        const auto saved = loadJaw("Mine & 124.ncamjaw");
        QVERIFY(saved);
        QCOMPARE(saved->steps[1].diameter, 124.5);
        QCOMPARE(saved->steps[1].angle, 5.0);
        QCOMPARE(page->findChild<QComboBox*>("jaws")->currentIndex(), static_cast<int>(JawKind::Drawn));
        QCOMPARE(page->findChild<QComboBox*>("holdStep")->count(), 3);
        QCOMPARE(page->findChild<QComboBox*>("holdStep")->currentIndex(), 1);
        QCOMPARE(page->findChild<QDoubleSpinBox*>("grip")->value(), 26.0);
        shot("bakker_dokument");
        w->setupPalette()->close();
        const Chucking& c = doc.state().setup.chucking[0];
        QVERIFY(c.shape() && *c.drawn == *saved && c.holdStep == 1);
        // A file that was changed meanwhile is not written over without asking.
        JawShape other = *saved;
        other.length += 7;
        QCOMPARE(saveJaw("Mine & 124.ncamjaw", other), QString());
        w->openSetup();
        answer = QMessageBox::No;
        QTimer::singleShot(300, w.get(), [&] {
            auto* d = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (!d || d->objectName() != "jawDialog") { trouble = "no window"; if (d) d->reject(); return; }
            auto* name = d->findChild<QLabel*>("jawName");
            if (name->text() != "Mine & 124" || name->textFormat() != Qt::PlainText) trouble = "name: " + name->text();
            d->findChild<QPushButton*>("jawSave")->click();
            d->reject();
        });
        page = w->setupPalette()->findChild<QTabWidget*>("setupTabs")->findChild<QWidget*>("chuckPage0");
        page->findChild<QPushButton*>("drawJaws")->click();
        QVERIFY2(trouble.isEmpty(), qPrintable(trouble));
        QCOMPARE(boxes.size(), 1);
        boxes.clear();
        answer = QMessageBox::NoButton;
        QCOMPARE(loadJaw("Mine & 124.ncamjaw")->length, other.length);
        w->setupPalette()->close();
        // The jaw is in the part, so it is there without the file.
        const QString file = dir.filePath("bakker.ncam");
        QVERIFY(doc.save(file).isEmpty());
        Document reader;
        QVERIFY(reader.load(file).isEmpty());
        QCOMPARE(reader.state().setup.chucking[0], c);
        w->waitForPaths();
        QVERIFY2(w->results()[0].error.empty(), w->results()[0].error.c_str());
        w->setPlayback(w->playbackLength() / 2);
        w->viewer()->fitAll();
        shot("bakker_simulering");
        w->findChild<QToolButton*>("play");
        w->simPalette()->close();
        w->viewer()->fitAll();
        shot("bakker_3d");
    }
    // New processes start with the settings that the user wants, and not with what belongs to the part, the tool and the material.
    void ownStartValues() {
        const QString folder = dir.filePath("startverdier");
        QSettings().setValue("processGroups", folder);
        doc.edit("tools", [](State& s) {
            s.setup.clearance = 3;
            Tool bar; bar.number = 40; bar.tile = 40; bar.kind = ToolKind::Inside; bar.name = "BAR"; bar.fitHolder();
            Tool centre; centre.number = 41; centre.tile = 41; centre.kind = ToolKind::Drill; centre.name = "CENTRE"; centre.centre = "A"; centre.diameter = 4; centre.pilotLength = 5; centre.bodyDiameter = 10; centre.fitHolder();
            Tool drill; drill.number = 42; drill.tile = 42; drill.kind = ToolKind::Drill; drill.name = "D8"; drill.diameter = 8; drill.pointAngle = 140; drill.edgeLength = 60; drill.fitHolder();
            Tool end; end.number = 43; end.tile = 43; end.kind = ToolKind::Mill; end.diameter = 10; end.setMillForm(MillForm::End); end.diameter = 10; end.name = "D10"; end.fitMill(); end.fitHolder();
            for (const Tool& t : {bar, centre, drill, end}) s.tools.push_back(t);
        });
        const auto at = [&](int tile) { for (const ProcessTile& p : doc.state().processes) if (p.tile == tile) return p.op; return Operation{}; };
        const auto place = [&](Process p, int tile, int tool) { w->placeProcess(p, tile, tool); const QString title = w->processPalette()->windowTitle(); w->processPalette()->close(); return title; };
        const auto change = [&](int tile, const std::function<void(Operation&)>& what) { doc.edit("change", [&](State& s) { what(std::ranges::find(s.processes, tile, &ProcessTile::tile)->op); }); };
        const QString usual = place(Process::Rough, 1, 1);
        const Operation first = at(1);
        QCOMPARE(first.clearance, 3.0);
        change(1, [](Operation& o) { o.finishStock = 0.3; o.depthOfCut = 1.25; o.pullOff = 1; o.undercuts = true; o.corners = Corners::Chamfer; o.cuttingSpeed = 77; o.feed = 0.05; o.css = false; o.maxRpm = 500; o.limits.zEnd = -12; o.comment = "FIRST"; o.coolants.clear(); });
        w->startLike(1);
        QVERIFY(w->statusBar()->currentMessage().contains(processName(Process::Rough)));
        // In another part, with another clearance.
        doc.edit("clearance", [](State& s) { s.setup.clearance = 5; });
        const QString title = place(Process::Rough, 2, 1);
        QVERIFY(title != QString(usual).replace("1", "2"));
        Operation want = first;
        want.finishStock = 0.3; want.depthOfCut = 1.25; want.pullOff = 1; want.undercuts = true; want.corners = Corners::Chamfer; want.coolants.clear(); want.clearance = 5;
        QVERIFY(at(2) == want);
        w->openProcess(2);
        QCOMPARE(w->processPalette()->windowTitle(), QString(usual).replace("1", "2")); // it is told when the process is new
        shot("startverdier_prosess");
        w->processPalette()->close();
        // Inside is for itself, and so is a contour.
        place(Process::Rough, 3, 40);
        QVERIFY(at(3).approach == Approach::Inside && at(3).finishStock == first.finishStock && !at(3).undercuts && !at(3).coolants.empty());
        place(Process::Contour, 4, 1);
        QVERIFY(!at(4).undercuts && at(4).corners == Corners::Sharp);
        // What follows from the tool comes after them.
        place(Process::Drill, 5, 42);
        change(5, [](Operation& o) { o.peck = 4; o.peckShort = true; o.depth = 99; });
        w->startLike(5);
        place(Process::Drill, 6, 42);
        QVERIFY(at(6).peck == 4 && at(6).peckShort && at(6).depth != 99);
        place(Process::Drill, 7, 41);
        QCOMPARE(at(7).peck, 0.0);
        // Milling.
        place(Process::Holes, 8, 42);
        change(8, [](Operation& o) { o.mill.work = HoleWork::Peck; o.peck = 2; o.mill.pastHole = 2; o.mill.holes = {{10, 0}}; o.depth = 44; o.clearance = 8; });
        w->startLike(8);
        place(Process::Holes, 9, 42);
        QVERIFY(at(9).mill.work == HoleWork::Peck && at(9).peck == 2 && at(9).mill.pastHole == 2 && at(9).mill.holes.empty() && at(9).depth == 10 && at(9).clearance == 8);
        place(Process::MillDynamic, 10, 43);
        change(10, [](Operation& o) { o.thinChips = false; o.mill.climb = false; o.mill.floorStock = 0.2; });
        const Operation dynamic = at(10);
        w->startLike(10);
        place(Process::MillDynamic, 11, 43);
        QVERIFY(at(11) == dynamic);
        // What follows from the tool or the part is not taken along.
        doc.edit("more tools", [](State& s) {
            const auto mill = [&](int n, MillForm form, double d) { Tool t; t.number = n; t.tile = n; t.kind = ToolKind::Mill; t.diameter = d; t.setMillForm(form); t.diameter = d; t.name = "M" + std::to_string(n); t.fitMill(); t.fitHolder(); s.tools.push_back(t); };
            mill(44, MillForm::Chamfer, 16); mill(45, MillForm::End, 6); mill(46, MillForm::Face, 50); mill(47, MillForm::Ball, 10);
        });
        place(Process::Groove, 13, 12);
        change(13, [](Operation& o) { o.grooveRough = GrooveRough::Dynamic; o.depthOfCut = 0.45; });
        w->startLike(13);
        place(Process::Groove, 14, 12);
        QVERIFY(at(14).grooveRough == GrooveRough::Dynamic && std::abs(at(14).depthOfCut - 0.45) < 1e-9);
        place(Process::MillContour, 15, 43);
        change(15, [](Operation& o) { o.finishStock = 0.3; o.mill.floorStock = 0.2; o.mill.sideCuts = 3; o.mill.sideStep = 8; });
        w->startLike(15);
        place(Process::MillContour, 16, 44);
        QVERIFY(at(16).finishStock == 0 && at(16).mill.floorStock == 0 && at(16).mill.sideCuts == 1);
        place(Process::MillContour, 17, 45);
        QVERIFY(at(17).finishStock == 0.3 && at(17).mill.sideCuts == 3 && at(17).mill.sideStep == 3);
        place(Process::MillRough, 18, 46);
        change(18, [](Operation& o) { o.mill.way = RoughWay::OneWay; o.mill.entry = RoughEntry::Hole; o.mill.holeX = 25; o.entry = {true, 3, 90, 0}; });
        w->startLike(18);
        place(Process::MillRough, 19, 46);
        QVERIFY(at(19).mill.way == RoughWay::OneWay && at(19).mill.entry == RoughEntry::Auto && at(19).entry.on && at(19).entry.radius == 3);
        place(Process::Mill3D, 20, 47);
        change(20, [](Operation& o) { o.entry.radius = o.exit.radius = 3; });
        w->startLike(20);
        place(Process::Mill3D, 21, 47);
        QVERIFY(at(21).entry.radius == 3 && at(21).exit.radius == 3);
        change(8, [](Operation& o) { o.mill.work = HoleWork::Spiral; });
        place(Process::Holes, 22, 41); // a centre drill does not peck
        QVERIFY(at(22).mill.work == HoleWork::Drill);
        w->startLike(8);
        place(Process::Holes, 23, 43);
        QVERIFY(at(23).mill.work == HoleWork::Spiral);
        // They are in a file, and can be taken back.
        QVERIFY(QFileInfo::exists(folder + "/own-start.ncamstart"));
        QVERIFY(MainWindow::processGroups().isEmpty()); // it is no group
        QCOMPARE(forgetStart(folder, Process::Rough, Approach::Inside), QString());
        QVERIFY(ownStart(folder, Process::Rough, Approach::Outside).value().has_value());
        QCOMPARE(forgetStart(folder, Process::Rough, Approach::Outside), QString());
        QCOMPARE(place(Process::Rough, 12, 1), QString(usual).replace("1:", "12:"));
        want = first;
        want.clearance = 5;
        QVERIFY(at(12) == want);
        QVERIFY(ownStart(folder, Process::Holes, Approach::Outside).value().has_value());
        // A file that cannot be read is told about, and not written over.
        { QFile f(folder + "/own-start.ncamstart"); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("no"); }
        place(Process::Holes, 13, 42);
        QVERIFY(at(13).mill.work == HoleWork::Drill && !w->statusBar()->currentMessage().isEmpty());
        QVERIFY(!keepStart(folder, at(13), 2).isEmpty());
        QSettings().remove("processGroups");
    }
    void processGroupsInTheChoice() {
        QSettings().setValue("processGroups", dir.filePath("grupper"));
        doc.edit("processes", [](State& s) {
            ProcessTile a{1, true, true, {}}, b{2, true, true, {}};
            a.op.depthOfCut = 3.5;
            b.op.process = Process::Contour; b.op.toolId = 1; b.op.feed = 0.11;
            s.processes = {a, b};
        });
        QCOMPARE(w->saveGroup("Grov og slett"), QString());
        QVERIFY(!w->saveGroup("Grov og slett").isEmpty());
        QVERIFY(!w->saveGroup("../ute").isEmpty());
        QCOMPARE(MainWindow::processGroups(), QStringList{"Grov og slett"});
        // In a part without tools the group brings its own two.
        doc.reset();
        w->newProcess(1);
        auto* b = w->newPalette()->findChild<QToolButton*>("group_Grov og slett");
        QVERIFY(b);
        shot("prosessgrupper");
        QTest::mouseClick(b, Qt::LeftButton);
        QTRY_COMPARE(doc.state().processes.size(), 2u);
        QCOMPARE(doc.state().tools.size(), 2u);
        QCOMPARE(doc.state().processes[0].op.depthOfCut, 3.5);
        QCOMPARE(doc.state().processes[1].op.feed, 0.11);
        QVERIFY(!w->newPalette()->isVisible());
        // Once more, in front of the first: room is made, and the tools are found again.
        QCOMPARE(w->insertGroup("Grov og slett", 1), QString());
        QCOMPARE(doc.state().processes.size(), 4u);
        QCOMPARE(doc.state().processes[3].tile, 4);
        QCOMPARE(doc.state().tools.size(), 2u);
        QVERIFY(!w->insertGroup("Grov og slett", 99).isEmpty());
        { // from a newer program: it says so, and does not look empty
            QFile bad(QFileInfo(w->groupFolder()).filePath() + "/Ny.ncamproc");
            QVERIFY(bad.open(QIODevice::WriteOnly) && bad.write(R"({"format":"nordcam","version":99})") > 0);
            bad.close();
            w->newProcess(1);
            auto* b = w->findChild<QToolButton*>("group_Ny");
            QVERIFY(b && b->isEnabled() && b->toolTip().contains("nyere"));
            QVERIFY(w->insertGroup("Ny", 1).contains("nyere"));
            QVERIFY(bad.remove());
            w->newPalette()->close();
        }
        QSettings().remove("processGroups");
    }
    // A new part has no tools; the first process leads to one.
    void firstToolFromTheProcess() {
        doc.reset();
        w->placeProcess(Process::Drill, 1);
        QVERIFY(w->newPalette()->isVisible() && !doc.state().processes[0].hasTool);
        QVERIFY(!w->newPalette()->findChild<QListWidget*>("tools")->isVisible()); // an empty box says nothing
        QVERIFY2(w->newPalette()->findChild<QLabel*>("chooseTool")->text().contains("Hull trenger et bor."), qPrintable(w->newPalette()->findChild<QLabel*>("chooseTool")->text()));
        QCOMPARE(w->newPalette()->findChild<QPushButton*>("newTool")->property("look").toString(), QString("go"));
        shot("uten_verktoy");
        QTest::mouseClick(w->newPalette()->findChild<QPushButton*>("newTool"), Qt::LeftButton);
        QTRY_COMPARE(doc.state().tools.size(), 1u);
        QCOMPARE(doc.state().tools[0].kind, ToolKind::Drill);
        QVERIFY(doc.state().tools[0].problem().empty());
        QVERIFY(w->toolPalette()->isVisible() && !w->processPalette()->isVisible());
        QVERIFY(doc.state().processes[0].hasTool);
        w->toolPalette()->close();
        QTRY_VERIFY(w->processPalette()->isVisible());
        w->processPalette()->close();
        // One that comes from the library is in the list at once.
        QSettings().setValue("library", dir.filePath("bibliotek_bor"));
        QCOMPARE(w->library()->saveTools("Bor", {1}), QString());
        doc.reset();
        w->placeProcess(Process::Drill, 1);
        QCOMPARE(w->library()->takeTools("Bor", {}), QString());
        const auto shownList = [&] { const auto lists = w->newPalette()->findChildren<QListWidget*>("tools"); return !lists.empty() && lists.back()->isVisible() && lists.back()->count() == 1; };
        QTRY_VERIFY(shownList());
        QVERIFY(w->newPalette()->isVisible());
        w->newPalette()->close();
        // Another part that is opened meanwhile is not about that process.
        const QString part = dir.filePath("annen.ncam");
        {
            Document other;
            other.edit("part", [](State& s) { s.tools = testTools(); ProcessTile p; p.tile = 1; p.hasProcess = p.hasTool = true; s.processes = {p}; });
            QCOMPARE(other.save(part), QString());
        }
        doc.reset();
        w->placeProcess(Process::Drill, 1);
        QTest::mouseClick(w->newPalette()->findChild<QPushButton*>("newTool"), Qt::LeftButton);
        QTRY_VERIFY(w->toolPalette()->isVisible());
        QCOMPARE(doc.load(part), QString());
        QTest::qWait(100);
        QVERIFY(!w->toolPalette()->isVisible() && !w->processPalette()->isVisible());
        for (int k = 0; k < 9; ++k) { const Tool t = newTool(static_cast<ToolKind>(k)); QCOMPARE(t.kind, static_cast<ToolKind>(k)); QVERIFY2(t.problem().empty() && !t.name.empty() && t.holderWidth > 0, t.name.c_str()); }
    }
    // Double-click an empty place, choose the function, choose the tool, and the dialog opens.
    void newProcessStepByStep() {
        TileList* l = w->processList();
        QTest::mouseDClick(l->canvas(), Qt::LeftButton, Qt::NoModifier, l->centre(1));
        QTRY_VERIFY(w->newPalette()->isVisible());
        shot("ny_prosess_1");
        QTest::mouseClick(w->newPalette()->findChild<QToolButton*>("type0"), Qt::LeftButton);
        QTRY_VERIFY(w->newPalette()->findChild<QListWidget*>("tools"));
        auto* tools = w->newPalette()->findChild<QListWidget*>("tools");
        for (int i = 0; i < tools->count(); ++i) QVERIFY(toolFits(Process::Rough, doc.state().tools[static_cast<std::size_t>(std::ranges::find(doc.state().tools, tools->item(i)->data(Qt::UserRole).toInt(), &Tool::tile) - doc.state().tools.begin())]));
        QCOMPARE(tools->item(0)->text(), QString("T1.01   CNMG 120412"));
        QCOMPARE(tools->item(0)->data(kSecondLine).toString(), QString("Utvendig dreiing  ·  R 1.2 mm, κ 95°  ·  B45°  ·  M204"));
        shot("ny_prosess_2");
        QListWidgetItem* t7 = nullptr;
        for (int i = 0; i < tools->count(); ++i) if (tools->item(i)->data(Qt::UserRole).toInt() == 7) t7 = tools->item(i);
        QVERIFY(t7);
        QTest::mouseClick(tools->viewport(), Qt::LeftButton, Qt::NoModifier, tools->visualItemRect(t7).center());
        QTRY_VERIFY(w->processPalette()->isVisible());
        QVERIFY(!w->newPalette()->isVisible());
        QCOMPARE(doc.state().processes.size(), 1u);
        QCOMPARE(doc.state().tools[static_cast<std::size_t>(doc.state().processes[0].op.toolId)].number, 7);
        w->processPalette()->close();
        // A tool that is already there is only asked what it should do.
        w->placeTool(20, 2);
        w->newProcess(2);
        QVERIFY(!w->newPalette()->findChild<QToolButton*>("type0", Qt::FindChildrenRecursively)->isEnabled() || !w->newPalette()->findChildren<QToolButton*>("type0").last()->isEnabled());
        QTest::mouseClick(w->newPalette()->findChildren<QToolButton*>("type3").last(), Qt::LeftButton);
        QTRY_COMPARE(doc.state().processes[1].op.process, Process::Thread);
        QCOMPARE(doc.state().tools[static_cast<std::size_t>(doc.state().processes[1].op.toolId)].number, 20);
        w->processPalette()->close();
        // Room between two tiles; what lies after a gap stays.
        w->makeRoom(2, 1);
        QCOMPARE(doc.state().processes[0].tile, 1);
        QCOMPARE(doc.state().processes[1].tile, 3);
    }
    void severalShapesInOneDoIt() {
        draw({line(0, 30, -20, 30)});
        draw({line(-25, 50, -45, 50)});
        doc.edit("processes", [](State& s) {
            s.setup.stockDiameter = 60; s.setup.partLength = 60;
            ProcessTile a{1, true, true, {}}, b{2, true, true, {}};
            b.op.process = Process::Contour; b.op.toolId = 1;
            s.processes = {a, b};
        });
        std::vector<int> all;
        for (const Element& e : doc.state().sketch.items) if (e.feature()) all.push_back(e.id);
        w->viewer()->select(all);
        QVERIFY(w->doIt());
        w->waitForPaths();
        QCOMPARE(doc.state().operations.size(), 4u);
        for (const auto& r : w->results()) QVERIFY2(r.error.empty(), r.error.c_str());
        QCOMPARE(doc.state().operations[1].process, Process::Rough); // one tool does both shapes first
        QVERIFY(doc.state().operations[0].features != doc.state().operations[1].features);
        QCOMPARE(doc.state().operations[1].limits.zStart, std::optional(-25.0)); // what is in front of the second shape is left alone
        for (const Move& m : w->results()[1].path.moves) QVERIFY(m.kind == MoveKind::Rapid || m.to.x > 24.9);
        shot("flere_former");
        w->clearProcesses();
        w->openOperation(3);
        QCOMPARE(doc.state().processes.size(), 2u);
        QCOMPARE(w->viewer()->selection().geometry.size(), 2u);
        QCOMPARE(w->operationList()->selection().size(), 4u);
        w->processPalette()->close();
        QVERIFY(w->doIt(true));
        QCOMPARE(doc.state().operations.size(), 4u);
    }
    // The whole dialog with real clicks: every kind, shape and holder gives a tool that works.
    void toolDialog() {
        const auto tool = [&](int tile) { for (const Tool& t : doc.state().tools) if (t.tile == tile) return t; return Tool{}; };
        w->openTool(50);
        Palette* p = w->toolPalette();
        const auto click = [&](const QString& name) { auto* b = p->findChild<QToolButton*>(name); if (!b) { QFAIL(qPrintable(name)); } QTest::mouseClick(b, Qt::LeftButton); };
        const auto problem = [&] { return p->findChild<QLabel*>("toolProblem"); };
        QTest::qWait(100);
        shot("verktoy_platte");
        for (const InsertShape& s : insertShapes()) {
            click(QStringLiteral("shape_") + QLatin1Char(s.letter));
            w->commitForms();
            const Tool t = tool(50);
            QCOMPARE(t.insert, std::string(1, s.letter));
            QVERIFY2(t.problem().empty(), t.problem().c_str());
            QVERIFY2(QString::fromStdString(t.name).startsWith(QLatin1Char(s.letter)), t.name.c_str());
            QVERIFY2(problem()->text().isEmpty(), qPrintable(QString(QLatin1Char(s.letter)) + problem()->text()));
        }
        click("shape_D");
        click("style_J");
        w->commitForms();
        QCOMPARE(tool(50).leadAngle, 93.0);
        QCOMPARE(tool(50).tipAngle, 55.0);
        QCOMPARE(p->findChild<QLineEdit*>("insertCode")->text(), QString("DNMG 150408"));
        auto* code = p->findChild<QLineEdit*>("insertCode");
        code->setFocus();
        code->selectAll();
        QTest::keyClicks(code, "WNMG 080408");
        w->commitForms();
        QCOMPARE(tool(50).name, std::string("WNMG 080408"));
        QCOMPARE(tool(50).tipAngle, 80.0);
        QCOMPARE(tool(50).noseRadius, 0.8);
        shot("verktoy_wnmg");
        // DCKNR and DCRNR: the 100 degree corner follows the holder, also when the code is typed again.
        code->selectAll();
        QTest::keyClicks(code, "CNMG 120408");
        click("style_K");
        w->commitForms();
        QCOMPARE(tool(50).tipAngle, 100.0);
        QCOMPARE(tool(50).leadAngle, 95.0);
        shot("verktoy_dcknr");
        code->selectAll();
        QTest::keyClicks(code, "CNMG 160612");
        w->commitForms();
        QCOMPARE(tool(50).style, std::string("K"));
        QCOMPARE(tool(50).tipAngle, 100.0);
        click("style_R");
        w->commitForms();
        QCOMPARE(tool(50).tipAngle, 100.0);
        QCOMPARE(tool(50).leadAngle, 75.0);
        QVERIFY(problem()->text().isEmpty());
        shot("verktoy_dcrnr");
        click("kind_1");
        w->commitForms();
        QCOMPARE(tool(50).kind, ToolKind::Inside);
        QCOMPARE(tool(50).tipAngle, 100.0);
        shot("verktoy_75_innvendig");
        click("kind_0");
        click("kind_4"); // outside thread
        w->commitForms();
        QCOMPARE(tool(50).kind, ToolKind::Thread);
        QCOMPARE(tool(50).name, std::string("16ER AG60"));
        shot("verktoy_gjenge");
        auto* form = p->findChild<QComboBox*>("threadForm");
        for (int i = 0; i < form->count(); ++i) {
            form->setCurrentIndex(i);
            emit form->activated(i);
            w->commitForms();
            QCOMPARE(static_cast<int>(tool(50).threadForm), i);
            QVERIFY(tool(50).problem().empty());
            QVERIFY(tool(50).toothHeight > 0.5 && tool(50).edgeOffset > 0.5);
            if (static_cast<ThreadForm>(i) == ThreadForm::Trapezoidal) shot("verktoy_trapes");
        }
        click("kind_5");
        w->commitForms();
        QCOMPARE(tool(50).kind, ToolKind::ThreadInside);
        QVERIFY(tool(50).name.contains("IR"));
        click("kind_2"); // groove, with a full radius
        QTest::mouseClick(p->findChild<QCheckBox*>("fullRadius"), Qt::LeftButton, {}, QPoint(8, 8));
        w->commitForms();
        QCOMPARE(tool(50).noseRadius, 1.5);
        QVERIFY(tool(50).problem().empty());
        shot("verktoy_spor");
        click("kind_6");
        w->commitForms();
        QCOMPARE(tool(50).kind, ToolKind::Drill);
        shot("verktoy_bor");
        // The holder follows the tool until it is typed, and is saved with the part.
        click("kind_0");
        w->commitForms();
        QCOMPARE(tool(50).name, std::string("CNMG 160612")); // the one from before the other kinds
        QCOMPARE(tool(50).leadAngle, 75.0);
        code->selectAll();
        QTest::keyClicks(code, "CNMG 120408");
        click("style_L");
        w->commitForms();
        QCOMPARE(tool(50).holderWidth, 25.0);
        QCOMPARE(tool(50).holderOffset, 19.5);
        auto* shank = p->findChild<QDoubleSpinBox*>("shank");
        shank->setValue(32);
        click("shape_D");
        w->commitForms();
        QCOMPARE(tool(50).holderWidth, 32.0);
        QVERIFY(p->findChild<QLabel*>("holderHint")->text().isEmpty());
        shank->setValue(0);
        w->commitForms();
        QVERIFY(tool(50).holderShape().empty());
        QVERIFY(!p->findChild<QLabel*>("holderHint")->text().isEmpty());
        QTest::mouseClick(p->findChild<QPushButton*>("typicalHolder"), Qt::LeftButton);
        w->commitForms();
        QCOMPARE(tool(50).holderWidth, 25.0);
        shot("verktoy_holder");
        // Everything survives a save.
        const Tool before = tool(20);
        const QString f = dir.filePath("verktoy.ncam");
        QVERIFY(doc.save(f).isEmpty());
        QVERIFY(doc.load(f).isEmpty());
        QCOMPARE(tool(20), before);
    }
    void groovingToolHasOneKind() {
        w->openTool(12);
        auto* p = w->toolPalette();
        const auto tool = [&]() -> const Tool& { return *std::ranges::find(doc.state().tools, 12, &Tool::number); };
        const auto click = [&](const char* name) { QTest::mouseClick(p->findChild<QToolButton*>(name), Qt::LeftButton); w->commitForms(); };
        QVERIFY(!p->findChild<QToolButton*>("kind_3") && !p->findChild<QToolButton*>("kind_7"));
        QVERIFY(!p->findChild<QDoubleSpinBox*>("faceMin")->isVisible());
        shot("stikkstal_utvendig");
        click("side_7");
        QCOMPARE(tool().kind, ToolKind::GrooveFace);
        QCOMPARE(tool().name, std::string("FACE GROOVE 3 MM R0.2"));
        QVERIFY(p->findChild<QToolButton*>("kind_2")->isChecked());
        QVERIFY(p->findChild<QDoubleSpinBox*>("faceMin")->isVisible());
        p->findChild<QDoubleSpinBox*>("faceMin")->setValue(60);
        p->findChild<QDoubleSpinBox*>("faceMax")->setValue(95);
        auto* corner = p->findChild<QComboBox*>("measuredCorner");
        corner->setCurrentIndex(1);
        emit corner->activated(1);
        w->commitForms();
        QVERIFY(tool().otherCorner);
        QCOMPARE(tool().faceMax, 95.0);
        shot("stikkstal_plan");
        click("kind_2"); // the kind is the same, so the side is kept
        QCOMPARE(tool().kind, ToolKind::GrooveFace);
        const Tool before = tool();
        const QString f = dir.filePath("stikk.ncam");
        QVERIFY(doc.save(f).isEmpty());
        QVERIFY(doc.load(f).isEmpty());
        QCOMPARE(tool(), before);
        w->openTool(12);
        click("side_3");
        QCOMPARE(tool().kind, ToolKind::GrooveInside);
        shot("stikkstal_innvendig");
        p->close();
    }
    // Only the groove is drawn. What is beside it has to be left alone, also when nothing says that it is there.
    void groovesOnDrawnShapes() {
        doc.edit("tools", [](State& s) {
            s.setup.stockDiameter = 100; s.setup.partLength = 60; s.setup.faceAllowance = 0;
            Tool face = newTool(ToolKind::GrooveFace), in = newTool(ToolKind::GrooveInside);
            face.number = face.tile = 30; in.number = in.tile = 31;
            s.tools.push_back(face); s.tools.push_back(in);
        });
        w->placeProcess(Process::Groove, 1);
        auto* p = w->processPalette();
        auto* approach = p->findChild<QComboBox*>("approach");
        approach->setCurrentIndex(static_cast<int>(Approach::Face));
        const auto now = [&] { w->commitForms(); const Operation& o = doc.state().processes[0].op; return std::pair{doc.state().tools[static_cast<std::size_t>(o.toolId)].number, o}; };
        QCOMPARE(now().first, 30); // the tool follows the side
        QVERIFY(!p->findChild<QLabel*>("noTool")->isVisible());
        p->findChild<QComboBox*>("grooveRough")->setCurrentIndex(static_cast<int>(GrooveRough::Turn));
        p->findChild<QDoubleSpinBox*>("layer")->setValue(2);
        QVERIFY(!p->findChild<QDoubleSpinBox*>("peck")->isVisible());
        QTest::qWait(100);
        shot("stikk_prosess_lag");
        QCOMPARE(now().second.grooveRough, GrooveRough::Turn);
        p->findChild<QComboBox*>("grooveRough")->setCurrentIndex(static_cast<int>(GrooveRough::Side));
        p->findChild<QDoubleSpinBox*>("peck")->setValue(3);
        QTest::qWait(100);
        shot("stikk_prosess");
        QCOMPARE(now().second.peck, 3.0);
        // What is left for the finish pass counts also when another operation takes it.
        p->findChild<QComboBox*>("grooveFinish")->setCurrentIndex(3);
        QVERIFY(p->findChild<QDoubleSpinBox*>("grooveStock")->isVisible());
        QTest::qWait(100);
        shot("stikk_prosess_uten_fin");
        p->findChild<QComboBox*>("grooveFinish")->setCurrentIndex(0);
        QVERIFY(now().second.finishPass);
        p->close();
        const auto cut = [&](const Profile& shape, Approach a, const Box& groove, const char* name) {
            const std::size_t from = doc.state().sketch.items.size();
            draw(shape);
            doc.edit("side", [&](State& s) { Operation& o = s.processes[0].op; o.approach = a; for (int i = 0; i < static_cast<int>(s.tools.size()); ++i) if (s.tools[static_cast<std::size_t>(i)].groove() && approachFor(s.tools[static_cast<std::size_t>(i)], Process::Groove, a) == a) o.toolId = i; });
            int id = 0;
            for (std::size_t i = from; i < doc.state().sketch.items.size() && !id; ++i) if (doc.state().sketch.items[i].feature()) id = doc.state().sketch.items[i].id;
            w->viewer()->select(doc.state().sketch.connected(id).features);
            w->viewer()->lookAt(doc.state().plane());
            for (int rough = 0; rough < 5; ++rough) {
                    const int finish = rough % 3;
                    doc.edit("way", [&](State& s) { s.operations.clear(); s.processes[0].op.grooveRough = static_cast<GrooveRough>(rough); s.processes[0].op.grooveFinish = static_cast<GrooveFinish>(finish); });
                    w->viewer()->select(doc.state().sketch.connected(id).features);
                    if (rough == 0) shot((std::string(name) + "_markorer").c_str());
                    QVERIFY(w->doIt());
                    w->waitForPaths();
                    const auto& r = w->results().back();
                    QVERIFY2(r.error.empty(), r.error.c_str());
                    for (const auto& x : r.problems) QVERIFY2(false, x.c_str());
                    const auto gone = bounds(subtract(r.before.stock, r.stockAfter));
                    QVERIFY(gone);
                    const QString text = QString("%1/%2: Z %3 %4 X %5 %6").arg(rough).arg(finish).arg(gone->zMin).arg(gone->zMax).arg(gone->xMin).arg(gone->xMax);
                    QVERIFY2(std::abs(gone->zMin - groove.zMin) < 0.01 && std::abs(gone->zMax - groove.zMax) < 0.01 && std::abs(gone->xMin - groove.xMin) < 0.01 && std::abs(gone->xMax - groove.xMax) < 0.01, qPrintable(text));
                    w->setPlayback(static_cast<int>(w->playbackLength() * 0.6));
                    shot((std::string(name) + "_" + std::to_string(rough)).c_str());
                }
        };
        cut({line(0, 60, -8, 60), line(-8, 60, -8, 80), line(-8, 80, 0, 80)}, Approach::Face, {-8, 0, 30, 40}, "plan");
        if (QTest::currentTestFailed()) return;
        cut({line(-20, 100, -20, 80), line(-20, 80, -32, 80), line(-32, 80, -32, 100)}, Approach::Outside, {-32, -20, 40, 50}, "utvendig");
        if (QTest::currentTestFailed()) return;
        doc.edit("bore", [](State& s) { s.setup.stockBore = 60; });
        cut({line(-20, 60, -20, 68), line(-20, 68, -32, 68), line(-32, 68, -32, 60)}, Approach::Inside, {-32, -20, 30, 34}, "innvendig");
    }
    void faceGrooveOnAModel() {
        const Profile part{line(0, 0, 0, 50), line(0, 50, -6, 50), line(-6, 50, -6, 70), line(-6, 70, 0, 70), line(0, 70, 0, 90), line(0, 90, -40, 90), line(-40, 90, -40, 0), line(-40, 0, 0, 0)};
        doc.edit("model", [&](State& s) {
            s.setup.stockDiameter = 95; s.setup.faceAllowance = 1;
            Tool face = newTool(ToolKind::GrooveFace);
            face.number = face.tile = 30;
            s.tools.push_back(face);
            s.addBody("Plate", *cad::revolve({part}));
        });
        const Uid uid = doc.state().bodies[0].uid;
        w->placeProcess(Process::Rough, 1);
        w->processPalette()->close();
        doc.edit("face", [](State& s) { s.processes[0].op.approach = Approach::Face; s.processes[0].op.finishStock = 0; });
        w->placeTool(30, 2);
        w->placeProcess(Process::Groove, 2);
        w->processPalette()->close();
        QCOMPARE(doc.state().processes[1].op.approach, Approach::Face);
        w->selectBody(uid);
        QVERIFY(w->doIt());
        w->waitForPaths();
        for (const auto& r : w->results()) { QVERIFY2(r.error.empty(), r.error.c_str()); for (const auto& x : r.problems) QVERIFY2(false, x.c_str()); }
        const auto& r = w->results().back();
        const double left = area(subtract(intersect(r.stockAfter, rectangle({-6, 0, 25, 35})), r.before.part));
        QVERIFY2(left < 0.1, qPrintable(QString::number(left)));
        shot("plan_modell");
        // Opened again, the markers are not limits that were typed.
        w->openOperation(2);
        for (const ProcessTile& t : doc.state().processes) QVERIFY(!t.op.limits.xMin && !t.op.limits.xMax && !t.op.limits.zEnd);
        w->processPalette()->close();
    }
    void commaIsADecimalPoint() {
        w->placeTool(1, 1);
        w->placeProcess(Process::Rough, 1);
        QTest::qWait(100);
        auto* p = w->processPalette();
        for (auto* box : p->findChildren<QDoubleSpinBox*>()) if (box->isVisible() && box->isEnabled() && box->decimals() == 3 && box->maximum() > 2) {
            for (const auto pad : {Qt::KeyboardModifiers(Qt::KeypadModifier), Qt::KeyboardModifiers()}) {
                box->setFocus();
                box->selectAll();
                QTest::keyClick(box, Qt::Key_1);
                QTest::keyClick(box, Qt::Key_Comma, pad);
                QTest::keyClick(box, Qt::Key_5);
                box->interpretText();
                QCOMPARE(box->value(), 1.5);
            }
            p->close();
            return;
        }
        QFAIL("no number field");
    }
    void faceGrooveInARing() {
        // A hole through the part, and a groove on the front with room for the insert.
        const Profile ring{line(0, 20, 0, 60), line(0, 60, -3, 60), line(-3, 60, -3, 66), line(-3, 66, 0, 66), line(0, 66, 0, 80), line(0, 80, -40, 80), line(-40, 80, -40, 20), line(-40, 20, 0, 20)};
        doc.edit("tools", [](State& s) {
            s.setup.stockDiameter = 80; s.setup.stockBore = 20; s.setup.partLength = 40; s.setup.faceAllowance = 0;
            Tool face = newTool(ToolKind::GrooveFace);
            face.number = face.tile = 30; face.width = 2; face.noseRadius = 0.2;
            s.tools.push_back(face);
        });
        draw(ring);
        w->placeTool(30, 1);
        w->placeProcess(Process::Groove, 1);
        auto* p = w->processPalette();
        const auto feature = [&](double x0, double x1) { for (const Element& e : doc.state().sketch.items) if (e.feature()) for (const Segment& g : doc.state().sketch.segments(e.id)) if (std::abs(std::min(g.a.x, g.b.x) - x0) < 1e-6 && std::abs(std::max(g.a.x, g.b.x) - x1) < 1e-6) return e.id; return 0; };
        // One wall is no place for the insert, so it does not become the limits.
        w->viewer()->select({feature(30, 30)});
        p->findChild<QPushButton*>("fromModel")->click();
        w->commitForms();
        QVERIFY(!doc.state().processes[0].op.limits.xMax && !doc.state().processes[0].op.limits.zStart);
        QTest::qWait(100);
        shot("stikk_smalt_utvalg");
        p->close();
        doc.edit("finish", [](State& s) { ProcessTile t = s.processes[0]; s.processes[0].op.finishPass = false; t.tile = 2; t.op.grooveRough = GrooveRough::None; s.processes.push_back(t); });
        w->viewer()->select(doc.state().sketch.connected(feature(30, 30)).features);
        QVERIFY(w->doIt());
        w->waitForPaths();
        QCOMPARE(w->results().size(), 2u);
        for (const auto& r : w->results()) { QVERIFY2(r.error.empty(), r.error.c_str()); for (const auto& x : r.problems) QVERIFY2(false, x.c_str()); }
        const auto left = [&](std::size_t i) { return area(subtract(intersect(w->results()[i].stockAfter, rectangle({-3, 0, 30, 33})), w->results()[i].before.part)); };
        QVERIFY2(left(0) > 0.5 && left(1) < 0.05, qPrintable(QString("%1 %2").arg(left(0)).arg(left(1))));
        w->setPlayback(w->playbackLength());
        shot("stikk_ring");
        // The markers around the groove are its limits, also in a closed shape.
        Operation o = doc.state().operations[1];
        o.markerA = {0, 29.8}; o.markerB = {0, 33.2};
        const Limits l = markerLimits(*cuttingProfile(doc.state(), o), o, true);
        QVERIFY(l.xMin && l.xMax);
        QVERIFY2(std::abs(*l.xMin - 29.8) < 1e-6 && std::abs(*l.xMax - 33.2) < 1e-6, qPrintable(QString("%1 %2").arg(*l.xMin).arg(*l.xMax)));
    }
    void threadFromTileToProgram() {
        // A shaft with a thread up to a shoulder.
        draw({line(0, 0, 0, 30), line(0, 30, -30, 30), line(-30, 30, -30, 50), line(-30, 50, -60, 50)});
        doc.edit("stock", [](State& s) { s.setup.stockDiameter = 50; s.setup.partLength = 60; });
        w->placeTool(1, 1); // a turning tool first: it cannot make threads, so a threading tool takes over
        w->placeProcess(Process::Thread, 1);
        QCOMPARE(doc.state().tools[static_cast<std::size_t>(doc.state().processes[0].op.toolId)].kind, ToolKind::Thread);
        auto* standard = w->processPalette()->findChild<QComboBox*>("standard");
        QVERIFY(standard);
        QTest::qWait(100);
        shot("gjenge_prosess");
        const int m30 = standard->findText("M30x1.5");
        QVERIFY(m30 > 0);
        standard->setCurrentIndex(m30);
        emit standard->activated(m30);
        QCOMPARE(standard->currentText(), QString("M30x1.5"));
        w->commitForms();
        const Operation& o = doc.state().processes[0].op;
        QCOMPARE(o.pitch, 1.5);
        QCOMPARE(o.threadDiameter, 30.0);
        QVERIFY2(std::abs(o.threadDepth - 1.057) < 0.002, qPrintable(QString::number(o.threadDepth)));
        w->processPalette()->close();
        // Rough the seat first, then the thread on what is left.
        ProcessTile rough{2, true, true, {}};
        doc.edit("rough", [&](State& s) { s.processes.push_back(rough); std::swap(s.processes[0].op, s.processes[1].op); });
        const auto features = doc.state().sketch.connected(1).features;
        w->viewer()->select(features);
        QVERIFY(w->doIt());
        w->waitForPaths();
        QCOMPARE(w->results().size(), 2u);
        for (const auto& r : w->results()) QVERIFY2(r.error.empty(), r.error.c_str());
        const auto& th = w->results()[1];
        QVERIFY2(th.problems.empty(), th.problems.empty() ? "" : th.problems[0].c_str());
        QCOMPARE(th.path.notes.size(), 1u); // it says that the thread ends before the shoulder
        QCOMPARE(th.threadsAfter.cuts.size(), 1u);
        QVERIFY(th.threadsAfter.cuts[0].low.z > -29);
        w->setPlayback(w->playbackLength());
        shot("gjenge_ferdig");
        w->viewer()->setView(gp_Dir(-1, -1.6, 0.9), gp_Dir(1, 0, 0));
        shot("gjenge_skraa");
        const QString f = dir.filePath("gjenge.EIA");
        QVERIFY(w->post(f));
        QFile r(f);
        QVERIFY(r.open(QIODevice::ReadOnly));
        const QString text = QString::fromUtf8(r.readAll());
        QVERIFY2(text.contains("G276"), qPrintable(text));
        QVERIFY2(text.contains(QRegularExpression("X(3[1-9]|[45]\\d)[.\\d]*\\s+(M\\S+\\s+)*G276P010060")), qPrintable(text));
    }
    void speedSliderPlaysMoves() {
        draw({line(0, 30, -30, 30)});
        doc.edit("ops", [](State& s) {
            s.setup.stockDiameter = 30; s.setup.partLength = 30;
            Operation o; o.process = Process::Thread; o.css = false; o.rpm = 500; o.tile = 1;
            for (int i = 0; i < static_cast<int>(s.tools.size()); ++i) if (s.tools[static_cast<std::size_t>(i)].kind == ToolKind::Thread) o.toolId = i;
            o.limits.zStart = 0; o.limits.zEnd = -20;
            s.operations = {o};
        });
        w->waitForPaths();
        auto* speed = w->simPalette()->findChild<QSlider*>("speed");
        QVERIFY(speed);
        w->setPlayback(0);
        speed->setValue(0);
        auto* play = w->findChild<QToolButton*>("play");
        QVERIFY(play);
        const auto run = [&](int value) { w->setPlayback(0); speed->setValue(value); play->setChecked(true); QTest::qWait(700); play->setChecked(false); return w->played(); };
        const double slow = run(20), fast = run(65);
        QVERIFY2(fast > slow * 3, qPrintable(QString("%1 %2").arg(slow).arg(fast)));
        QVERIFY(slow > 0);
        shot("fart");
        // One picture of a running thread has to be quick enough to look smooth. A machine without a graphics card gets more time.
        bool given = false;
        const int asked = qEnvironmentVariableIntValue("NORDCAM_PICTURE_MS", &given), limit = given ? asked : 150;
        w->setPlayback(w->playbackLength());
        QElapsedTimer t;
        t.start();
        for (int i = 0; i < 10; ++i) w->setPlayback(w->playbackLength() - (i % 2));
        const qint64 each = t.elapsed() / 10;
        qInfo("%lld ms per picture", each);
        QVERIFY2(each < limit, qPrintable(QString("%1 ms per picture, and the limit is %2").arg(each).arg(limit)));
    }
    // A solid is drawn as its own spindle sees it, and the graphics card turns the one on the second spindle around.
    void milledOnTheSecondSpindle() {
        doc.edit("part", [](State& s) {
            s.setup.stockDiameter = 80; s.setup.partLength = 60;
            s.setup.second = {.on = true, .diameter = 80, .length = 60, .ownLength = true}; // a stock of its own, with the front faced
            Tool drill; drill.number = 40; drill.tile = 40; drill.kind = ToolKind::Drill; drill.name = "D12"; drill.diameter = 12; drill.pointAngle = 140; drill.edgeLength = 45; drill.fitHolder();
            s.tools.push_back(drill);
            for (const Side side : {Side::Main, Side::Sub}) {
                Operation o; o.process = Process::Holes; o.toolId = static_cast<int>(s.tools.size()) - 1; o.tile = static_cast<int>(s.operations.size()) + 1; o.side = side;
                o.depth = 15; o.clearance = 5; o.css = false; o.rpm = 2000; o.mill.feed = 200;
                o.mill.holes = side == Side::Main ? std::vector<Hole>{{28, 0, 0}} : std::vector<Hole>{{28, 0, 0}, {-28, 0, 0}, {0, 28, 0}};
                s.operations.push_back(o);
            }
        });
        w->waitForPaths();
        const auto& r = w->results();
        for (const auto& o : r) QVERIFY2(o.error.empty() && o.problems.empty(), qPrintable(QString::fromStdString(o.problems.empty() ? o.error : o.problems[0])));
        w->setPlayback(w->playbackLength());
        QVERIFY(w->viewer()->atSecond());
        QVERIFY(r[1].solids[0] && r[1].solids[1]);
        const auto faces = [&](Solid::Open main, Solid::Open second) { return r[1].solids[0]->mesh(-1, main).faces() + r[1].solids[1]->mesh(-1, second).faces(); };
        QCOMPARE(w->viewer()->solidFaces(), faces(Solid::Open::Above, Solid::Open::Below));
        w->viewer()->setView(gp_Dir(-1, -1.6, -0.9), gp_Dir(1, 0, 0));
        w->viewer()->fitAll();
        shot("andre_spindel_frest");
        w->findChild<QToolButton*>("cutOpen")->click();
        QCOMPARE(w->viewer()->solidFaces(), faces(Solid::Open::No, Solid::Open::No));
        shot("andre_spindel_frest_hel");
        w->findChild<QToolButton*>("cutOpen")->click();
        w->simPalette()->close();
    }
    // A drill that follows another one in the same hole starts to feed down in the hole, turned and milled.
    void drillStartsInAHole() {
        doc.edit("tools", [](State& s) {
            s.setup.stockDiameter = 80; s.setup.partLength = 90; s.setup.faceAllowance = 0;
            const auto add = [&](int number, double d, double angle) {
                Tool t; t.number = t.tile = number; t.kind = ToolKind::Drill; t.name = "D" + std::to_string(static_cast<int>(d)); t.diameter = d; t.pointAngle = angle; t.edgeLength = 100; t.fitHolder();
                s.tools.push_back(t);
            };
            add(60, 20, 118); add(61, 16, 140);
            s.processes.clear();
        });
        const auto run = [&](Process process, const char* name) {
            const bool turned = process == Process::Drill;
            doc.edit("next", [](State& s) { s.operations.clear(); s.processes.clear(); });
            for (const int tile : {60, 61}) {
                doc.edit("next", [](State& s) { s.processes.clear(); });
                w->placeProcess(process, 1, tile);
                auto* form = w->processPalette();
                const auto box = [&](const char* n) { return form->findChild<QDoubleSpinBox*>(n); };
                auto* way = form->findChild<QComboBox*>("drillStart");
                QVERIFY(way && box("startDepth"));
                QVERIFY(way->isVisible() && !box("startDepth")->isVisible());
                QCOMPARE(way->count(), kDrillStarts);
                box("holeDepth")->setValue(tile == 60 ? 30 : 60);
                if (!turned && tile == 61) {
                    auto* work = form->findChild<QComboBox*>("work");
                    for (const HoleWork k : {HoleWork::Ream, HoleWork::Spiral, HoleWork::Drill}) {
                        work->setCurrentIndex(static_cast<int>(k));
                        QCOMPARE(way->isVisible(), startsInHole(k));
                    }
                }
                if (!turned) { form->findChild<QTableWidget*>("holes")->item(0, 0)->setText("0"); QCoreApplication::processEvents(); }
                if (tile == 61) {
                    way->setCurrentIndex(static_cast<int>(DrillStart::Depth));
                    QVERIFY(box("startDepth")->isVisible());
                    box("startDepth")->setValue(25);
                    QTest::qWait(100);
                    shot((std::string(name) + "_dybde").c_str());
                    w->commitForms();
                    QCOMPARE(doc.state().processes[0].op.startDepth, 25.0);
                    way->setCurrentIndex(static_cast<int>(DrillStart::Hole));
                    QVERIFY(!box("startDepth")->isVisible());
                }
                w->commitForms();
                w->processPalette()->close();
                QVERIFY(w->doIt());
                w->waitForPaths();
            }
            QCOMPARE(doc.state().operations.size(), 2u);
            QCOMPARE(doc.state().operations[1].drillStart, DrillStart::Hole);
            for (const auto& r : w->results()) QVERIFY2(r.error.empty() && r.problems.empty(), (r.error + (r.problems.empty() ? "" : r.problems[0])).c_str());
            const std::string file = dir.filePath("start.ncam").toStdString();
            const auto operations = doc.state().operations;
            QCOMPARE(doc.save(QString::fromStdString(file)), QString());
            QCOMPARE(doc.load(QString::fromStdString(file)), QString());
            QCOMPARE(doc.state().operations, operations);
            w->waitForPaths();
            w->viewer()->setView(gp_Dir(0, -1, 0), gp_Dir(1, 0, 0));
            w->viewer()->fitAll();
            shot((std::string(name) + "_baner").c_str());
            // Too deep for the hole that is there: the drill goes with rapid into the stock.
            doc.edit("deep", [](State& s) { s.operations[1].drillStart = DrillStart::Depth; s.operations[1].startDepth = 50; });
            w->waitForPaths();
            QVERIFY(!w->results()[1].problems.empty());
            QVERIFY(w->results()[0].problems.empty());
            shot((std::string(name) + "_for_dypt").c_str());
        };
        run(Process::Drill, "borstart_dreid");
        if (QTest::currentTestFailed()) return;
        run(Process::Holes, "borstart_frest");
        if (QTest::currentTestFailed()) return;
        // A centre drill makes its own hole, also when it takes the place of another drill.
        for (const Process process : {Process::Drill, Process::Holes}) {
            doc.edit("centre", [&](State& s) {
                s.operations.clear(); s.processes.clear();
                ProcessTile a{1, true, true, {}};
                a.op.process = process; a.op.drillStart = DrillStart::Depth; a.op.startDepth = 25;
                for (std::size_t i = 0; i < s.tools.size(); ++i) {
                    if (s.tools[i].tile == 61) a.op.toolId = static_cast<int>(i);
                    if (s.tools[i].tile == 60) { s.tools[i].centre = "A"; s.tools[i].diameter = 4; s.tools[i].bodyDiameter = 10; }
                }
                s.processes = {a};
            });
            w->placeTool(60, 1);
            QCOMPARE(doc.state().processes[0].op.drillStart, DrillStart::Surface);
            w->openProcess(1);
            QVERIFY(!w->processPalette()->findChild<QComboBox*>("drillStart")->isVisible());
            w->processPalette()->close();
        }
    }
    // The depth of each hole comes from the model, and the tools that follow each other go in the same holes.
    void holesAsDeepAsInTheModel() {
        const auto bore = [](gp_Pnt at, gp_Dir way, double d, double l) { return BRepPrimAPI_MakeCylinder(gp_Ax2(at, way), d / 2, l).Shape(); };
        TopoDS_Shape part = BRepPrimAPI_MakeCylinder(gp_Ax2({0, 0, -40}, gp_Dir(0, 0, 1)), 40, 40).Shape();
        for (int i = 0; i < 4; ++i) { const double a = i * std::numbers::pi / 2; part = BRepAlgoAPI_Cut(part, bore({28 * std::cos(a), 28 * std::sin(a), 1}, {0, 0, -1}, 8, 21)).Shape(); }
        for (int i = 0; i < 2; ++i) { const double a = (i + 0.25) * std::numbers::pi; part = BRepAlgoAPI_Cut(part, bore({28 * std::cos(a), 28 * std::sin(a), 1}, {0, 0, -1}, 8, 60)).Shape(); }
        part = BRepAlgoAPI_Cut(part, bore({10, 0, 1}, {0, 0, -1}, 12, 16)).Shape();
        doc.edit("part", [&](State& s) {
            s.setup.stockDiameter = 80; s.setup.partLength = 40; s.setup.faceAllowance = 0;
            s.addBody("Flange", part); s.partFrom = Source::Model; s.partId = s.bodies[0].uid; s.refreshPart();
            Tool centre; centre.number = 40; centre.tile = 40; centre.kind = ToolKind::Drill; centre.name = "CENTRE"; centre.centre = "A"; centre.diameter = 4; centre.pilotLength = 5; centre.bodyDiameter = 10; centre.fitHolder();
            Tool drill; drill.number = 41; drill.tile = 41; drill.kind = ToolKind::Drill; drill.name = "D8"; drill.diameter = 8; drill.pointAngle = 140; drill.edgeLength = 60; drill.fitHolder();
            s.tools.push_back(centre); s.tools.push_back(drill);
        });
        QWidget* form = w->processPalette();
        const auto depth = [&] { return form->findChild<QDoubleSpinBox*>("holeDepth"); };
        const auto follows = [&] { return form->findChild<QCheckBox*>("depthOfHole"); };
        w->placeProcess(Process::Holes, 1, 40);
        QVERIFY(!follows()->isVisibleTo(form)); // it goes as deep as its diameter tells
        form->close();
        w->placeProcess(Process::Holes, 2, 41);
        QVERIFY(follows()->isVisibleTo(form) && follows()->isChecked());
        QCOMPARE(form->findChild<QDoubleSpinBox*>("pastHole")->value(), 1.0);
        shot("hull_dybde_fra_modellen");
        form->close();
        w->viewer()->selectBodies({doc.state().bodies[0].uid});
        QVERIFY(w->doIt());
        w->waitForPaths();
        const auto all = [&] { QStringList out; for (const Operation& o : doc.state().operations) out << QString("%1: %2 x %3").arg(o.toolId).arg(o.mill.holes.size()).arg(o.depth); return out.join(", "); };
        const int centre = static_cast<int>(doc.state().tools.size()) - 2, drill = centre + 1;
        const QString deep = QString::number(doc.state().processes[0].op.depth);
        QCOMPARE(all(), QString("%1: 6 x %2, %3: 4 x 20, %3: 2 x 41").arg(centre).arg(deep).arg(drill));
        QVERIFY2(w->statusBar()->currentMessage().contains("4 × ⌀8") && w->statusBar()->currentMessage().contains("2 × ⌀8") && !w->statusBar()->currentMessage().contains("⌀12"), qPrintable(w->statusBar()->currentMessage()));
        for (const auto& r : w->results()) QVERIFY2(r.error.empty() && r.problems.empty(), r.problems.empty() ? r.error.c_str() : r.problems[0].c_str());
        // A number that is typed counts for all of them.
        w->openProcess(2);
        depth()->setValue(12);
        QVERIFY(!follows()->isChecked() && !form->findChild<QDoubleSpinBox*>("pastHole")->isVisibleTo(form));
        form->close();
        QVERIFY(w->doIt(true));
        QCOMPARE(all(), QString("%1: 6 x %2, %3: 6 x 12").arg(centre).arg(deep).arg(drill));
        // The places are in the form, with the depth of the hole that is chosen there.
        w->openProcess(2);
        follows()->setChecked(true);
        form->findChild<QPushButton*>("pickHoles")->click();
        auto* found = form->findChild<QComboBox*>("foundHoles");
        QCOMPARE(found->count(), 3);
        for (int i = 0; i < 3; ++i) if (found->itemText(i).startsWith("2 ")) found->setCurrentIndex(i);
        QCOMPARE(depth()->value(), 41.0);
        form->findChild<QDoubleSpinBox*>("pastHole")->setValue(2.5);
        QCOMPARE(depth()->value(), 42.5);
        QVERIFY(follows()->isChecked());
        form->close();
        const QString file = dir.filePath("hulldybde.ncam");
        const auto before = doc.state().processes;
        QCOMPARE(doc.save(file), QString());
        QCOMPARE(doc.load(file), QString());
        QVERIFY(doc.state().processes[1].op == before[1].op && doc.state().processes[1].op.mill.depthOfHole);
    }
    // All the tools for the holes at once: what is suggested for each, the order, the depths, and what is missing.
    void holeRecipe() {
        const auto bore = [](double x, double y, double d, double l) { return BRepPrimAPI_MakeCylinder(gp_Ax2({x, y, 1}, gp_Dir(0, 0, -1)), d / 2, l + 1).Shape(); };
        TopoDS_Shape part = BRepPrimAPI_MakeCylinder(gp_Ax2({0, 0, -40}, gp_Dir(0, 0, 1)), 40, 40).Shape();
        const auto cut = [&](double r, double a, double d, double l) { part = BRepAlgoAPI_Cut(part, bore(r * std::cos(a * std::numbers::pi / 180), r * std::sin(a * std::numbers::pi / 180), d, l)).Shape(); };
        for (const int a : {0, 90, 180, 270}) cut(28, a, 6.647, 18);      // M8
        for (const int a : {45, 225}) cut(28, a, 6.647, 41);              // and all the way through
        for (const int a : {135, 315}) { cut(28, a, 6.6, 41); cut(28, a, 11, 6.5); } // for a screw with a round head
        cut(16, 20, 10, 15);                                              // for a pin
        cut(0, 0, 12, 41);                                                // turned
        QSettings().remove("holeRecipe");
        doc.edit("part", [&](State& s) {
            s.setup.stockDiameter = 80; s.setup.partLength = 40; s.setup.faceAllowance = 0;
            s.addBody("Flange", part); s.partFrom = Source::Model; s.partId = s.bodies[0].uid; s.refreshPart();
            s.tools.clear();
            const auto add = [&](ToolKind kind, double d, const char* name, MillForm form = MillForm::End) -> Tool& {
                Tool t; t.kind = kind; t.diameter = d; t.pointAngle = 140; t.edgeLength = 50;
                if (kind == ToolKind::Mill) { t.setMillForm(form); t.diameter = d; }
                t.name = name; t.number = t.tile = static_cast<int>(s.tools.size()) + 1;
                s.tools.push_back(t);
                return s.tools.back();
            };
            { Tool& t = add(ToolKind::Drill, 4, "CENTRE"); t.centre = "A"; t.pilotLength = 5; t.bodyDiameter = 10; }
            add(ToolKind::Drill, 6.6, "D6.6"); add(ToolKind::Drill, 6.8, "D6.8"); add(ToolKind::Drill, 9.8, "D9.8");
            { Tool& t = add(ToolKind::Mill, 8, "M8", MillForm::Tap); t.pitchMin = t.pitchMax = 1.25; }
            add(ToolKind::Mill, 10, "R10", MillForm::Reamer);
            { Tool& t = add(ToolKind::Mill, 16, "CHAMFER", MillForm::Chamfer); t.mill.tip = 2; }
            add(ToolKind::Mill, 8, "D8 END", MillForm::End);
            for (Tool& t : s.tools) { if (t.milling()) { t.fitMill(); t.edgeLength = std::max(t.edgeLength, 45.0); } t.fitHolder(); }
        });
        HoleRecipeUi* r = w->recipe();
        r->open();
        QVERIFY(r->wishes().empty() && !r->findChild<QPushButton*>("recipeDoIt")->isEnabled());
        r->close();
        w->viewer()->selectBodies({doc.state().bodies[0].uid});
        r->open();
        const auto kinds = [&] { QStringList out; for (const HoleWish& h : r->wishes()) out << QString("%1 x %2 %3: %4%5").arg(h.holes.holes.size()).arg(h.holes.diameter).arg(h.holes.through ? "through" : "blind").arg(static_cast<int>(h.kind)).arg(h.kind == HoleKind::Tap ? " " + QString::fromStdString(threadSizes()[static_cast<std::size_t>(h.thread)].name) : QString()); out.sort(); return out.join(", "); };
        QCOMPARE(kinds(), QString("1 x 10 blind: 2, 1 x 12 through: 0, 2 x 11 blind: 5, 2 x 6.6 through: 1, 2 x 6.647 through: 3 M8, 4 x 6.647 blind: 3 M8"));
        shot("hulloppskrift");
        r->findChild<QPushButton*>("recipeDoIt")->click();
        QVERIFY2(boxes.isEmpty(), qPrintable(boxes.join("; ")));
        QVERIFY(!r->isVisible());
        const auto all = [&] { QStringList out; for (const Operation& o : doc.state().operations) out << QString("%1 %2 x %3 from %4").arg(QString::fromStdString(doc.state().tools[static_cast<std::size_t>(o.toolId)].name)).arg(o.mill.holes.size()).arg(o.depth).arg(o.mill.top); return out.join(", "); };
        QCOMPARE(all().split(", "), (QStringList{"CENTRE 9 x 5.09 from 0", "D6.8 4 x 18 from 0", "D6.8 2 x 43.5 from 0", "D6.6 2 x 41 from 0", "D9.8 1 x 15 from 0", "D8 END 2 x 6.5 from 0", "CHAMFER 6 x 3.25 from 0", "CHAMFER 2 x 4.75 from 0", "CHAMFER 1 x 4.25 from 0", "M8 4 x 14.5 from 0", "M8 2 x 40 from 0", "R10 1 x 13.5 from 0"}));
        w->waitForPaths();
        for (const auto& k : w->results()) QVERIFY2(k.error.empty() && k.problems.empty(), k.problems.empty() ? k.error.c_str() : k.problems[0].c_str());
    }
    // The rules behind it, for holes that lie over and under each other, and for diameters that can be several things.
    void holeRecipeRules() {
        std::vector<Tool> tools;
        const auto add = [&](ToolKind kind, double d, MillForm form = MillForm::End) -> Tool& {
            Tool t; t.kind = kind; t.diameter = d; t.pointAngle = 140; t.edgeLength = 60;
            if (kind == ToolKind::Mill) { t.setMillForm(form); t.diameter = d; }
            t.name = (kind == ToolKind::Drill ? "D" : form == MillForm::Tap ? "TAP" : form == MillForm::Chamfer ? "CHAMFER" : form == MillForm::ThreadSingle ? "THREAD" : form == MillForm::Reamer ? "REAMER" : "END") + std::to_string(std::lround(10 * d));
            t.number = t.tile = static_cast<int>(tools.size()) + 1;
            tools.push_back(t);
            return tools.back();
        };
        const auto tap = [&](double d, double pitch) -> Tool& { Tool& t = add(ToolKind::Mill, d, MillForm::Tap); t.pitchMin = t.pitchMax = pitch; return t; };
        const auto group = [](double d, double top, double depth, bool through, std::vector<Hole> at = {{20, 0, 0}}, MillPlane plane = MillPlane::Front) { HoleGroup g; g.plane = plane; g.diameter = d; g.top = top; g.depth = depth; g.through = through; g.from.resize(at.size()); g.holes = std::move(at); return g; };
        const auto wishes = [&](std::vector<HoleGroup> holes, std::vector<HoleGroup> others = {}) { return wishesFor({std::move(holes), std::move(others)}, tools, true); };
        const auto kind = [&](double d, double depth = 15) {
            const HoleWish h = wishes({group(d, 0, depth, false)})[0];
            return QString::number(static_cast<int>(h.kind)) + (h.kind == HoleKind::Tap || h.kind == HoleKind::MillThread ? " " + QString::fromStdString(threadSizes()[static_cast<std::size_t>(h.thread)].name) : QString());
        };
        const HoleRules rules;
        const auto steps = [&](const std::vector<HoleWish>& h) { // tool, top and depth
            QStringList out;
            for (const auto& of : holeSteps(h, rules, tools, [&](Process p, int tool) { return w->recipe()->fresh(p, tool, Side::Main); })) {
                QStringList line;
                for (const HoleStep& s : of) line << (s.tool < 0 ? QString(s.needed ? "MISSING" : "without") : QString("%1 %2 %3").arg(QString::fromStdString(tools[static_cast<std::size_t>(s.tool)].name)).arg(s.op.mill.top).arg(s.op.depth));
                out << line.join(", ");
            }
            return out.join(" | ");
        };
        doc.edit("tools", [&](State& s) { s.tools.clear(); });
        const auto use = [&] { for (Tool& t : tools) { if (t.milling()) { const double reach = t.edgeLength; t.fitMill(); t.edgeLength = std::max(t.edgeLength, reach); } t.fitHolder(); } doc.edit("tools", [&](State& s) { s.tools = tools; }); };
        // The diameter tells what it is for only when it is just as the tables say, and there is a tap for it.
        add(ToolKind::Drill, 6.8); add(ToolKind::Drill, 9); tap(8, 1.25); tap(12, 1.75);
        { Tool& t = add(ToolKind::Mill, 6, MillForm::ThreadSingle); t.pitchMin = 0.625; t.pitchMax = 1.25; }
        use();
        QCOMPARE(kind(6.8), QString("3 M8"));
        QCOMPARE(kind(6.647), QString("3 M8"));
        QCOMPARE(kind(6.6), QString("1")); // for an M6 screw, and the drill is missing
        QCOMPARE(kind(10), QString("1"));
        QCOMPARE(kind(9), QString("1"));   // and not M10 x 1, which the thread mill can make
        QCOMPARE(kind(8.917), QString("4 M10x1"));
        tools[2].rotation = Rotation::Ccw;
        use();
        QCOMPARE(kind(6.8), QString("1")); // the only tap is left-handed
        tools[2].rotation = Rotation::Cw;
        // A reamer needs a drill before it, or the hole is as good as drilled.
        add(ToolKind::Mill, 9, MillForm::Reamer); use();
        QCOMPARE(kind(9), QString("1"));
        add(ToolKind::Drill, 8.8); use();
        QCOMPARE(kind(9), QString("2"));
        // The head of a screw, and a wide hole that is deeper than wide.
        { const auto h = wishes({group(9, 0, 30, false), group(5, -30, 10, true), group(18, 0, 2, false, {{-20, 0, 0}}), group(9, -2, 38, true, {{-20, 0, 0}})});
          QCOMPARE(h.size(), 4u);
          QVERIFY(h[0].kind == HoleKind::Ream && h[2].kind == HoleKind::Round && h[2].inner == 9 && h[3].under == 18 && h[3].above == std::vector<int>{2}); }
        // The chamfer does not go through the seat under a shallow head, and there is none under it, also when the head is left out.
        tools.clear();
        add(ToolKind::Drill, 9); add(ToolKind::Mill, 12); { Tool& t = add(ToolKind::Mill, 20, MillForm::Chamfer); t.mill.tip = 4; } { Tool& t = add(ToolKind::Drill, 4); t.centre = "A"; t.pilotLength = 5; t.bodyDiameter = 10; t.name = "CENTRE"; }
        use();
        auto screw = wishes({group(18, 0, 2, false), group(9, -2, 38, true)});
        QCOMPARE(steps(screw), QString("END120 0 2, without | CENTRE 0 5.09, D90 0 41"));
        screw[0].kind = HoleKind::Skip;
        QCOMPARE(steps(screw), QString(" | D90 -2 39"));
        QCOMPARE(steps(wishes({group(9, -2, 38, true)}, {group(18, 0, 2, false), group(9, -2, 38, true)})), QString("D90 -2 39")); // and when it was not selected
        screw = wishes({group(18, 0, 8, false), group(9, -8, 32, true)});
        QCOMPARE(steps(screw), QString("END120 0 8, CHAMFER200 0 7.25 | CENTRE 0 5.09, D90 0 41")); // room for the tip in the hole under it
        // The same hole through two flanges: all of it from the first one.
        QCOMPARE(steps(wishes({group(9, 0, 10, true), group(9, -18, 10, true)})), QString("CENTRE 0 5.09, D90 0 11, CHAMFER200 0 2.75 | CENTRE 0 5.09, D90 0 29"));
        // A groove in a hole.
        { const auto h = wishes({group(20, 0, 5, true), group(21, -5, 1.1, true), group(20, -6.1, 20, true)});
          QVERIFY(h[1].behind && h[1].kind == HoleKind::Skip && !h[0].behind && !h[2].behind);
          QVERIFY(steps(h).contains("| without |")); }
        // Holes that are alike, but lie in different ways.
        { const auto h = wishes({group(9, -2, 38, true, {{20, 0, 0}, {-20, 0, 0}, {0, 0, 0}}), group(18, 0, 2, false)});
          QCOMPARE(h.size(), 4u);
          QVERIFY(h[0].under == 18 && h[0].above == std::vector<int>{3} && h[1].under == 0 && h[1].kind == HoleKind::Drill && h[2].middle && h[2].kind == HoleKind::Skip); }
        // Through a shaft: from the side with the head.
        { const auto h = wishes({group(9, 20, 34, true, {{15, 2, 180}}, MillPlane::Around), group(18, 20, 6, false, {{15, -2, 0}}, MillPlane::Around)});
          QVERIFY(h[0].holes.holes[0] == (Hole{15, -2, 0}) && h[0].holes.top == 14 && h[0].under == 18 && h[1].kind == HoleKind::Round); }
        // A chamfer that is drawn is made as it is drawn, with a tool that has its angle.
        { HoleGroup g = group(9, -1, 20, false);
          g.rim = 1; g.rimDiameter = 11;
          QCOMPARE(steps(wishes({g})), QString("CENTRE 0 5.09, D90 -1 20, CHAMFER200 0 3.5"));
          g.rimDiameter = 12;
          QCOMPARE(steps(wishes({g})), QString("CENTRE 0 5.09, D90 -1 20, without"));
          g.rounded = true;
          QCOMPARE(steps(wishes({g})), QString("CENTRE 0 5.09, D90 -1 20, without")); }
        // A centre drill is not deeper than the hole, and a thread mill has room for its tip.
        QVERIFY(steps(wishes({group(9, 0, 3, false)})).startsWith("CENTRE 0 3, "));
        { Tool& t = add(ToolKind::Mill, 16, MillForm::ThreadSingle); t.pitchMin = 0.75; t.pitchMax = 3; }
        use();
        { auto h = wishes({group(17.294, 0, 40, false)});
          QVERIFY(h[0].kind == HoleKind::MillThread && threadSizes()[static_cast<std::size_t>(h[0].thread)].name == std::string("M20"));
          const Tool& t = tools.back();
          const auto all = holeSteps(h, rules, tools, [&](Process p, int tool) { return w->recipe()->fresh(p, tool, Side::Main); });
          const Operation& o = all[0].back().op;
          QVERIFY2(o.depth + threadMillTip(t, 2.5) <= 39.001 && o.depth > 37 && o.mill.sideCuts == 3, qPrintable(QString("%1 %2").arg(o.depth).arg(o.mill.sideCuts))); }
    }
    void holesOfTwoDepthsAreOpenedAgain() {
        const auto bore = [](double x, double y, double d, double l) { return BRepPrimAPI_MakeCylinder(gp_Ax2({x, y, 1}, gp_Dir(0, 0, -1)), d / 2, l + 1).Shape(); };
        TopoDS_Shape part = BRepPrimAPI_MakeCylinder(gp_Ax2({0, 0, -40}, gp_Dir(0, 0, 1)), 40, 40).Shape();
        for (const Point p : {Point{28, 0}, Point{0, 28}, Point{-28, 0}, Point{0, -28}}) part = BRepAlgoAPI_Cut(part, bore(p.z, p.x, 8, 20)).Shape();
        for (const Point p : {Point{20, 20}, Point{-20, -20}}) part = BRepAlgoAPI_Cut(part, bore(p.z, p.x, 8, 60)).Shape();
        part = BRepAlgoAPI_Cut(part, bore(20, 20, 14, 8)).Shape(); // the head of a screw in one of them
        doc.edit("part", [&](State& s) {
            s.setup.stockDiameter = 80; s.setup.partLength = 40; s.setup.faceAllowance = 0;
            s.addBody("Flange", part); s.partFrom = Source::Model; s.partId = s.bodies[0].uid; s.refreshPart();
            Tool centre; centre.number = 40; centre.tile = 40; centre.kind = ToolKind::Drill; centre.name = "CENTRE"; centre.centre = "A"; centre.diameter = 4; centre.pilotLength = 5; centre.bodyDiameter = 10; centre.fitHolder();
            Tool drill; drill.number = 41; drill.tile = 41; drill.kind = ToolKind::Drill; drill.name = "D8"; drill.diameter = 8; drill.pointAngle = 140; drill.edgeLength = 60; drill.fitHolder();
            Tool wide = drill; wide.number = 42; wide.tile = 42; wide.name = "D20"; wide.diameter = 20;
            s.tools.push_back(centre); s.tools.push_back(drill); s.tools.push_back(wide);
        });
        QWidget* form = w->processPalette();
        const auto depth = [&] { return form->findChild<QDoubleSpinBox*>("holeDepth"); };
        const auto past = [&] { return form->findChild<QDoubleSpinBox*>("pastHole"); };
        const auto follows = [&] { return form->findChild<QCheckBox*>("depthOfHole"); };
        const auto all = [&] { QStringList out; for (const Operation& o : doc.state().operations) out << QString("%1 x %2 from %3").arg(o.mill.holes.size()).arg(o.depth).arg(o.mill.top); return out.join(", "); };
        w->placeProcess(Process::Holes, 1, 40);
        form->close();
        w->placeProcess(Process::Holes, 2, 41);
        form->close();
        w->viewer()->selectBodies({doc.state().bodies[0].uid});
        QVERIFY(w->doIt());
        w->waitForPaths();
        // The centre drill starts where the stock is, and the drill where its own hole does.
        const QString wanted = QString("6 x %1 from 0, 4 x 20 from 0, 1 x 41 from 0, 1 x 33 from -8").arg(doc.state().operations[0].depth);
        QCOMPARE(all(), wanted);
        for (const Operation& o : doc.state().operations) QCOMPARE(o.mill.from.size(), o.mill.holes.size());
        // Each depth has its own process when they are opened again, so that Redo makes all of them.
        const auto made = doc.state().operations;
        w->openOperation(made[2].tile);
        QCOMPARE(doc.state().processes.size(), 4u);
        form->close();
        QVERIFY(w->doIt(true));
        QCOMPARE(all(), wanted);
        for (std::size_t i = 0; i < made.size(); ++i) { QCOMPARE(doc.state().operations[i].mill, made[i].mill); QCOMPARE(doc.state().operations[i].tile, made[i].tile); }
        // And the depth is still the one of the holes.
        w->openProcess(3);
        QVERIFY(follows()->isVisibleTo(form) && follows()->isChecked());
        past()->setValue(3);
        QCOMPARE(depth()->value(), 43.0);
        past()->setValue(1);
        QCOMPARE(depth()->value(), 41.0);
        // Holes with another depth are added, and the depth stays as it was.
        w->viewer()->selectBodies({doc.state().bodies[0].uid});
        form->findChild<QPushButton*>("addHoles")->click();
        QCOMPARE(depth()->value(), 41.0);
        QCOMPARE(form->findChild<QTableWidget*>("holes")->rowCount(), 6); // five holes and an empty row
        QVERIFY(!follows()->isChecked());
        QVERIFY(std::ranges::any_of(form->findChildren<QLabel*>(), [](QLabel* l) { return l->text().startsWith("One depth and one surface") || l->text().startsWith("Dybden og overflaten"); }));
        shot("hull_lagt_til");
        form->close();
        // None of the holes has room for this one.
        doc.edit("next", [](State& s) { s.processes.clear(); });
        w->placeProcess(Process::Holes, 1, 42);
        form->close();
        w->viewer()->selectBodies({doc.state().bodies[0].uid});
        QVERIFY(!w->doIt());
        QVERIFY(boxes.size() == 1 && boxes[0].contains("D20"));
        boxes.clear();
        QCOMPARE(all(), wanted);
    }
    void theHolesThatEachToolTakes() {
        std::vector<Tool> tools;
        const auto add = [&](ToolKind kind, double d) -> Tool& { Tool t; t.kind = kind; t.diameter = d; if (kind == ToolKind::Drill) t.pointAngle = 140; tools.push_back(t); return tools.back(); };
        { Tool& t = add(ToolKind::Drill, 4); t.centre = "A"; t.pilotLength = 5; t.bodyDiameter = 10; }
        add(ToolKind::Drill, 6.8);
        { Tool& t = add(ToolKind::Mill, 8); t.setMillForm(MillForm::Tap); t.diameter = 8; t.pitchMin = t.pitchMax = 1.25; t.fitMill(); }
        add(ToolKind::Drill, 8);
        add(ToolKind::Drill, 20);
        { Tool& t = add(ToolKind::Mill, 5); t.setMillForm(MillForm::End); t.diameter = 5; t.fitMill(); }
        const auto op = [](int tool) { Operation o; o.process = Process::Holes; o.toolId = tool; o.mill.depthOfHole = true; if (tool == 2) o.mill.work = HoleWork::Tap; return o; };
        Operation thread = op(5);
        thread.process = Process::MillThread; thread.pitch = 1.25; thread.threadDiameter = 6.647;
        const auto group = [](double d, double top, double depth, bool through, std::vector<Hole> at) { HoleGroup g; g.diameter = d; g.top = top; g.depth = depth; g.through = through; g.from.resize(at.size()); g.holes = std::move(at); return g; };
        const auto takes = [&](const Operation& o, const std::vector<Operation>& work, const std::vector<HoleGroup>& all) {
            QStringList out;
            for (const HoleGroup& g : holesOf(o, work, all, tools)) { if (g.from.size() != g.holes.size()) return QString("from"); out << QString("%1 x %2, %3 / %4").arg(g.holes.size()).arg(g.diameter).arg(g.top).arg(g.depth); }
            return out.join("; ");
        };
        // Threads drawn to the teeth, as deep as they are, beside a hole for a screw.
        const std::vector<HoleGroup> threads{group(8, 0, 40, true, {{0, 30}}), group(6.647, 0, 15, false, {{10, 0}, {20, 0}}), group(6.647, 0, 25, false, {{30, 0}}), group(20, 0, 40, true, {{-20, 0}})};
        const std::vector<Operation> three{op(0), op(1), op(2)};
        QCOMPARE(takes(op(1), three, threads), QString("2 x 6.647, 0 / 15; 1 x 6.647, 0 / 25"));
        QCOMPARE(takes(op(2), three, threads), QString("2 x 6.647, 0 / 15; 1 x 6.647, 0 / 25"));
        QCOMPARE(takes(op(0), three, threads), QString("3 x 6.647, 0 / 15")); // the mouths are alike
        QCOMPARE(takes(thread, {op(0), op(1), thread}, threads), QString("2 x 6.647, 0 / 15; 1 x 6.647, 0 / 25"));
        QCOMPARE(takes(op(1), {op(0), op(1), thread}, threads), QString("2 x 6.647, 0 / 15; 1 x 6.647, 0 / 25"));
        QCOMPARE(takes(op(4), {op(4)}, threads), QString("1 x 20, 0 / 40"));
        Operation typed = op(1);
        typed.mill.depthOfHole = false;
        QCOMPARE(takes(typed, {op(0), typed, op(2)}, threads), QString("3 x 6.647, 0 / 15"));
        // Drawn with the outside of the thread, the drill before it goes in there too.
        const std::vector<HoleGroup> nominal{group(8, 0, 15, false, {{10, 0}}), group(5, 0, 15, false, {{20, 0}})};
        for (const int tool : {0, 1, 2}) QCOMPARE(takes(op(tool), three, nominal), QString("1 x 8, 0 / 15"));
        // A hole with a step is one hole for the centre drill, and it starts at the top of it.
        const std::vector<HoleGroup> steps{group(8, -8, 32, true, {{10, 0}, {20, 0}}), group(14, 0, 8, false, {{10, 0}, {20, 0}})};
        QCOMPARE(takes(op(0), {op(0), op(3)}, steps), QString("2 x 14, 0 / 8"));
        QCOMPARE(takes(op(3), {op(0), op(3)}, steps), QString("2 x 8, -8 / 32"));
        // A drill does not go in a hole that is narrower, apart from the little that a thread can be drawn with.
        QCOMPARE(takes(op(4), {op(4)}, steps), QString());
        QCOMPARE(takes(op(1), {op(1)}, {group(6.647, 0, 15, false, {{10, 0}})}), QString("1 x 6.647, 0 / 15"));
        QCOMPARE(takes(op(1), {op(1)}, {group(0, 0, 0, false, {{10, 0}})}), QString("1 x 0, 0 / 0")); // a point
    }
    // The faces, the edges and the holes that something was made from are looked for when the model is changed.
    void theModelWasChangedAfterwards() {
        const auto box = [](double x, double y, double z, double dx, double dy, double dz) { return BRepPrimAPI_MakeBox(gp_Pnt(x, y, z), dx, dy, dz).Shape(); };
        const auto bore = [](double x, double y, double d, double l) { return BRepPrimAPI_MakeCylinder(gp_Ax2({x, y, 1}, gp_Dir(0, 0, -1)), d / 2, l + 1).Shape(); };
        const TopoDS_Shape bar = BRepPrimAPI_MakeCylinder(gp_Ax2({0, 0, -40}, gp_Dir(0, 0, 1)), 40, 40).Shape();
        const auto pocket = [&](double l) { return BRepAlgoAPI_Cut(BRepAlgoAPI_Cut(bar, box(-10, -15, -5, 20, l, 6)).Shape(), bore(25, 0, 8, 12)).Shape(); };
        const TopoDS_Shape part = pocket(30);
        doc.edit("part", [&](State& s) {
            s.setup.stockDiameter = 80; s.setup.partLength = 40; s.setup.faceAllowance = 0;
            s.addBody("Part", part); s.partFrom = Source::Model; s.partId = s.bodies[0].uid; s.refreshPart();
            Tool drill; drill.number = 40; drill.tile = 40; drill.kind = ToolKind::Drill; drill.name = "D8"; drill.diameter = 8; drill.pointAngle = 140; drill.edgeLength = 45; drill.fitHolder();
            Tool end; end.number = 41; end.tile = 41; end.kind = ToolKind::Mill; end.diameter = 8; end.setMillForm(MillForm::End); end.diameter = 8; end.name = "D8 END"; end.fitMill(); end.fitHolder();
            s.tools.push_back(drill); s.tools.push_back(end);
        });
        const Uid uid = doc.state().bodies[0].uid;
        auto* v = w->viewer();
        const auto floor = [&] { // of the pocket
            std::vector<TopoDS_Shape> out;
            const auto& shape = doc.state().bodies[0].shape;
            for (TopExp_Explorer e(shape, TopAbs_FACE); e.More(); e.Next()) { GProp_GProps g; BRepGProp::SurfaceProperties(e.Current(), g); if (std::abs(g.CentreOfMass().Z() + 5) < 1e-6 && std::abs(g.Mass() - 600) < 1e-3) out.push_back(e.Current()); }
            return out;
        };
        QCOMPARE(floor().size(), 1u);
        // The simulation shows other things, and what was selected is still selected after it.
        w->placeProcess(Process::Mill3D, 1, 41);
        w->processPalette()->close();
        v->choose({Target{uid, floor()}}, Choose::Replace);
        QVERIFY(w->doIt());
        w->waitForPaths();
        v->choose({Target{uid, floor()}}, Choose::Replace);
        w->setPlayback(0);
        QCOMPARE(v->selection().shapes.size(), 1u);
        w->simPalette()->close();
        QCOMPARE(v->selection().shapes.size(), 1u);
        QVERIFY(w->doIt());
        QCOMPARE(doc.state().operations.back().mill.faces.size(), 1u);
        doc.edit("again", [](State& s) { s.operations.clear(); s.processes.clear(); });
        const auto make = [&](Process p, int tool) {
            doc.edit("next", [](State& s) { s.processes.clear(); });
            w->placeProcess(p, 1, tool);
            w->processPalette()->close();
            if (p == Process::Holes) v->selectBodies({uid}); else v->choose({Target{uid, floor()}}, Choose::Replace);
            return w->doIt();
        };
        QVERIFY(make(Process::MillContour, 41) && make(Process::MillRough, 41) && make(Process::Mill3D, 41) && make(Process::Holes, 40));
        const auto yellow = [&] {
            w->waitForPaths();
            QString out;
            for (const auto& r : w->results()) out += r.error.starts_with("The model has changed") ? "!" : !r.error.empty() ? "?" : std::ranges::any_of(r.path.notes, [](const std::string& n) { return n.starts_with("The model was changed"); }) ? "x" : "-";
            return out;
        };
        QCOMPARE(doc.state().operations.size(), 4u);
        for (const Operation& o : doc.state().operations) QVERIFY(!o.mill.from.empty());
        QCOMPARE(yellow(), QString("----"));
        const auto change = [&](const TopoDS_Shape& to) { doc.edit("change", [&](State& s) { s.bodies[0].shape = to; s.refreshModel(uid); }); };
        // Something else on the model: nothing that was picked is different, but the faces may have other numbers.
        const auto cut = [](const TopoDS_Shape& a, const TopoDS_Shape& b) { return BRepAlgoAPI_Cut(a, b).Shape(); };
        change(cut(part, bore(-25, 0, 10, 8)));
        QCOMPARE(yellow(), QString("----"));
        const Operation& on = doc.state().operations[2];
        QCOMPARE(on.mill.faces.size(), 1u);
        QVERIFY(cad::facesOf(doc.state().bodies[0].shape, on.mill.faces)[0].IsSame(floor()[0]));
        // The hole gets deeper.
        change(cut(part, bore(25, 0, 8, 20)));
        QCOMPARE(yellow(), QString("---x"));
        doc.undo();
        QCOMPARE(yellow(), QString("----"));
        // The pocket becomes longer, also after the part is saved and opened.
        change(pocket(32));
        QCOMPARE(yellow(), QString("xx!-")); // the number of the face can be another face now
        const QString file = dir.filePath("endret.ncam");
        const auto before = doc.state().operations;
        QCOMPARE(doc.save(file), QString());
        QCOMPARE(doc.load(file), QString());
        QCOMPARE(doc.state().operations, before);
        QCOMPARE(yellow(), QString("xx!-"));
        shot("modell_endret");
        // The work on the faces goes with a model that is moved, and the shapes do not.
        change(part);
        QCOMPARE(yellow(), QString("----"));
        gp_Trsf t;
        t.SetTranslation(gp_Vec(3, 0, 0));
        change(BRepBuilderAPI_Transform(part, t, true).Shape());
        QCOMPARE(yellow(), QString("xx-x"));
        // Without the model there is nothing to compare with.
        change(part);
        doc.edit("gone", [&](State& s) { s.removeBody(uid); });
        QVERIFY2(yellow().startsWith("xx") && yellow().endsWith("x"), qPrintable(yellow()));
        // The same part is read again, and what was picked is there.
        doc.edit("again", [&](State& s) { s.addBody("Again", part); });
        QVERIFY2(yellow().startsWith("--") && yellow().endsWith("-"), qPrintable(yellow()));
    }
    // A line that is drawn again, so that the marker at its end hangs in the air.
    void theMarkerIsNoLongerOnTheShape() {
        draw({line(0, 40, -30, 40), line(-30, 40, -30, 60), line(-30, 60, -60, 60)});
        doc.edit("stock", [](State& s) { s.setup.stockDiameter = 64; s.setup.partLength = 60; s.setup.faceAllowance = 0; s.setup.backAllowance = 40; });
        w->viewer()->select(doc.state().sketch.connected(doc.state().sketch.items.front().id).features);
        w->placeProcess(Process::Contour, 1, 1);
        w->processPalette()->close();
        QVERIFY(w->doIt());
        const auto says = [&] { w->waitForPaths(); return std::ranges::any_of(w->results()[0].path.notes, [](const std::string& n) { return n.starts_with("The shape was changed"); }); };
        QVERIFY(!says());
        doc.edit("longer", [](State& s) { for (Element& e : s.sketch.items) if (e.kind == Kind::Point && std::abs(e.p.z + 30) < 1e-6) e.p.z = -35; }); // the shoulder, with both its points
        QVERIFY(!says());
        doc.edit("wider", [](State& s) { for (Element& e : s.sketch.items) if (e.kind == Kind::Point && std::abs(e.p.x - 30) < 1e-6) e.p.x = 31; });
        QVERIFY(says());
        const QString file = dir.filePath("merke.ncam");
        QCOMPARE(doc.save(file), QString());
        QCOMPARE(doc.load(file), QString());
        QVERIFY(says());
        doc.edit("back", [](State& s) { for (Element& e : s.sketch.items) if (e.kind == Kind::Point && std::abs(e.p.x - 31) < 1e-6) e.p.x = 30; });
        QVERIFY(!says());
        doc.edit("gone", [](State& s) { s.sketch.items.clear(); });
        QVERIFY(says());
        // Opening it says so, and selects nothing that is not there.
        w->openOperation(1);
        QTRY_COMPARE(boxes.size(), 1);
        QVERIFY2(boxes[0].startsWith("Geometrien"), qPrintable(boxes[0]));
        boxes.clear();
        QVERIFY(w->viewer()->selection().geometry.empty());
        QTest::mouseClick(w->processPalette()->findChild<QPushButton*>("fromModel"), Qt::LeftButton);
        QTest::qWait(50);
        boxes.clear();
    }
    void holesWithTheMillingSpindle() {
        // A shaft with four holes in the front and three from the side.
        const auto bore = [](gp_Pnt at, gp_Dir way, double d, double l) { return BRepPrimAPI_MakeCylinder(gp_Ax2(at, way), d / 2, l).Shape(); };
        TopoDS_Shape part = BRepPrimAPI_MakeCylinder(gp_Ax2({0, 0, -60}, gp_Dir(0, 0, 1)), 40, 60).Shape();
        for (int i = 0; i < 4; ++i) { const double a = i * std::numbers::pi / 2; part = BRepAlgoAPI_Cut(part, bore({28 * std::cos(a), 28 * std::sin(a), 1}, {0, 0, -1}, 8, 21)).Shape(); }
        for (int i = 0; i < 3; ++i) { const double a = i * 2 * std::numbers::pi / 3; part = BRepAlgoAPI_Cut(part, bore({41 * std::cos(a), 41 * std::sin(a), -30}, {-std::cos(a), -std::sin(a), 0}, 12, 13)).Shape(); }
        doc.edit("part", [&](State& s) {
            s.setup.stockDiameter = 80; s.setup.partLength = 60;
            s.addBody("Shaft", part); s.partFrom = Source::Model; s.partId = s.bodies[0].uid; s.refreshPart();
            Tool drill; drill.number = 40; drill.tile = 40; drill.kind = ToolKind::Drill; drill.name = "D8"; drill.diameter = 8; drill.pointAngle = 140; drill.edgeLength = 45; drill.fitHolder();
            Tool end; end.number = 41; end.tile = 41; end.kind = ToolKind::Mill; end.diameter = 8; end.setMillForm(MillForm::End); end.diameter = 8; end.name = "D8 END"; end.fitMill(); end.fitHolder();
            s.tools.push_back(drill); s.tools.push_back(end);
        });
        w->viewer()->selectBodies({doc.state().bodies[0].uid});
        w->placeProcess(Process::Holes, 1, 40);
        QWidget* form = w->processPalette();
        const auto box = [&](const char* n) { return form->findChild<QDoubleSpinBox*>(n); };
        const auto list = [&](const char* n) { return form->findChild<QComboBox*>(n); };
        QVERIFY(form->findChild<QTableWidget*>("holes"));
        form->findChild<QPushButton*>("pickHoles")->click();
        QCOMPARE(list("foundHoles")->count(), 2);
        QCOMPARE(form->findChild<QTableWidget*>("holes")->rowCount(), 5); // the four that the drill fits, and an empty row
        QCOMPARE(box("holeDepth")->value(), 20.0);
        QTest::qWait(100);
        shot("hull_prosess");
        form->findChild<QTabWidget*>("millTabs")->setCurrentIndex(2);
        shot("hull_fart");
        w->commitForms();
        QCOMPARE(doc.state().processes[0].op.mill.holes.size(), 4u);
        form = w->processPalette();
        QVERIFY(w->doIt());
        w->waitForPaths();
        QCOMPARE(w->results().size(), 1u);
        QVERIFY2(w->results()[0].error.empty(), w->results()[0].error.c_str());
        QVERIFY2(w->results()[0].problems.empty(), w->results()[0].problems.empty() ? "" : w->results()[0].problems[0].c_str());

        // One hole from the side, made at three places, with an end mill in a spiral.
        doc.edit("next", [](State& s) { s.processes.clear(); });
        w->placeProcess(Process::Holes, 1, 41);
        form = w->processPalette();
        list("work")->setCurrentIndex(static_cast<int>(HoleWork::Spiral));
        list("plane")->setCurrentIndex(1);
        emit list("plane")->activated(1);
        QCOMPARE(box("topDiameter")->value(), 80.0);
        auto* holes = form->findChild<QTableWidget*>("holes");
        holes->item(0, 0)->setText("30");
        QCoreApplication::processEvents();
        QCOMPARE(holes->rowCount(), 2);
        box("holeDiameter")->setValue(12);
        box("holeDepth")->setValue(12);
        form->findChild<QTabWidget*>("millTabs")->setCurrentIndex(1);
        form->findChild<QSpinBox*>("count")->setValue(3);
        QCOMPARE(box("stepAngle")->value(), 120.0);
        QVERIFY(!box("stepAngle")->isEnabled());
        shot("hull_rotasjon");
        w->commitForms();
        const Milling& m = doc.state().processes[0].op.mill;
        QCOMPARE(m.count, 3);
        QCOMPARE(m.holes, std::vector<Hole>({{30, 0, 0}}));
        QVERIFY(w->doIt());
        w->waitForPaths();
        QCOMPARE(w->results().size(), 2u);
        for (const auto& r : w->results()) { QVERIFY2(r.error.empty(), r.error.c_str()); QVERIFY2(r.problems.empty(), r.problems.empty() ? "" : r.problems[0].c_str()); }
        QCOMPARE(w->results()[1].path.stations.size(), 3u);
        w->processPalette()->close();
        const std::string file = dir.filePath("holes.ncam").toStdString();
        const auto operations = doc.state().operations;
        QCOMPARE(doc.save(QString::fromStdString(file)), QString());
        QCOMPARE(doc.load(QString::fromStdString(file)), QString());
        QCOMPARE(doc.state().operations, operations);
        w->waitForPaths();
        w->viewer()->setView(gp_Dir(1, -1.6, 0.9), gp_Dir(1, 0, 0));
        w->viewer()->fitAll();
        shot("hull_baner");
        // Every step is drawn from the workpiece as it is then, forwards and backwards.
        const int all = w->playbackLength(), first = static_cast<int>(millMoves(w->results()[0].path));
        w->setPlayback(first * 2 / 5);
        shot("hull_simulering_front");
        QVERIFY(w->viewer()->solidBlocks() > 0);
        w->setPlayback((first + all) / 2);
        shot("hull_simulering_side");
        w->setPlayback(first * 2 / 5);
        QElapsedTimer t;
        t.start();
        for (int i = 0; i < 10; ++i) w->setPlayback((first + all) / 2 + i);
        qInfo("%lld ms per picture of a milled workpiece", t.elapsed() / 10);
        w->setPlayback(all);
        shot("hull_ferdig");
        // The workpiece at a place is the same from every way there: on from where it was, back, and cut from the start.
        const Job job = doc.state().job();
        Playback along;
        for (const auto& [k, share] : std::vector<std::pair<std::size_t, double>>{{0, 0.31}, {0, 0.32}, {0, 0.9}, {0, 0.05}, {0, 1.0}, {1, 0.6}, {1, 0.2}, {1, 1.0}, {0, 0.5}}) {
            const double n = share * millMoves(w->results()[k].path);
            const PlayPicture a = along.at(job, w->results(), k, n), b = Playback().at(job, w->results(), k, n);
            QVERIFY(a.solid && b.solid);
            QVERIFY2(a.solid->mesh().nodes == b.solid->mesh().nodes, qPrintable(QString("%1 %2").arg(k).arg(share)));
        }
        // The slider does not wait for the pictures. The last one is for where it ends.
        auto* where = w->simPalette()->findChild<QSlider*>("simWhere");
        const auto drawn = w->viewer()->solidFaces();
        for (const int v : {first / 2, all / 2, 3, all}) where->setValue(v);
        QTRY_COMPARE(w->viewer()->solidFaces(), drawn);
        QTRY_VERIFY(w->pictureIsShown());
        // Another selection does not disturb the one that is being made.
        for (int i = 0; i < 12; ++i) {
            where->setValue(i % 2 ? all : first / 2);
            w->operationList()->select({1 + i % 2});
        }
        where->setValue(all);
        QTRY_COMPARE(w->viewer()->solidFaces(), drawn);
        // It is dropped when the operations change, and when the simulation is closed.
        where->setValue(first / 2);
        doc.edit("feed", [](State& s) { s.operations[0].mill.plungeFeed *= 2; });
        w->waitForPaths();
        QVERIFY(w->pictureIsShown());
        where->setValue(first / 3);
        w->simPalette()->close();
        QTRY_VERIFY(w->pictureIsShown());
        doc.undo();
        w->waitForPaths();
        const QString f = dir.filePath("hull.EIA");
        QVERIFY(w->post(f));
        QFile r(f);
        QVERIFY(r.open(QIODevice::ReadOnly));
        const QString text = QString::fromUtf8(r.readAll());
        QVERIFY2(text.contains("G81") && text.contains("M98H1") && text.contains("C120.") && text.contains("G68"), qPrintable(text));
        w->simPalette()->close();
    }
    void threadMilling() {
        // Four holes for M10 in the front, and a thread around the whole part.
        TopoDS_Shape part = BRepPrimAPI_MakeCylinder(gp_Ax2({0, 0, -40}, gp_Dir(0, 0, 1)), 30, 40).Shape();
        for (int i = 0; i < 4; ++i) { const double a = i * std::numbers::pi / 2; part = BRepAlgoAPI_Cut(part, BRepPrimAPI_MakeCylinder(gp_Ax2({18 * std::cos(a), 18 * std::sin(a), 1}, gp_Dir(0, 0, -1)), 4.25, 23).Shape()).Shape(); }
        doc.edit("part", [&](State& s) {
            s.setup.stockDiameter = 60; s.setup.partLength = 40; s.setup.faceAllowance = 0;
            s.addBody("Flange", part); s.partFrom = Source::Model; s.partId = s.bodies[0].uid; s.refreshPart();
            Tool drill; drill.number = drill.tile = 40; drill.kind = ToolKind::Drill; drill.name = "D8.5"; drill.diameter = 8.5; drill.edgeLength = 45; drill.fitHolder();
            Tool in; in.number = in.tile = 41; in.kind = ToolKind::Mill; in.diameter = 7; in.setMillForm(MillForm::ThreadMulti); in.pitchMin = in.pitchMax = 1.5; in.mill.rows = 10; in.fitThreadMill(); in.fitMill(); in.fitHolder(); in.name = "D7 P1.5";
            Tool out = in; out.number = out.tile = 42; out.diameter = 16; out.setMillForm(MillForm::ThreadSingle); out.mill.outside = true; out.pitchMin = 1; out.pitchMax = 4; out.fitThreadMill(); out.fitMill(); out.fitHolder(); out.name = "D16 P1-4";
            s.tools.push_back(drill); s.tools.push_back(in); s.tools.push_back(out);
        });
        w->viewer()->selectBodies({doc.state().bodies[0].uid});
        w->placeProcess(Process::Holes, 1, 40);
        w->processPalette()->findChild<QDoubleSpinBox*>("holeDepth")->setValue(22);
        w->processPalette()->close();
        w->placeProcess(Process::MillThread, 2, 41);
        QWidget* form = w->processPalette();
        const auto box = [&](const char* n) { return form->findChild<QDoubleSpinBox*>(n); };
        const auto list = [&](const char* n) { return form->findChild<QComboBox*>(n); };
        QCOMPARE(list("standard")->currentText(), QString("M10"));
        QVERIFY(std::abs(box("threadDepth")->value() - 0.812) < 1e-6);
        form->findChild<QPushButton*>("pickHoles")->click();
        QCOMPARE(form->findChild<QTableWidget*>("holes")->rowCount(), 5);
        QCOMPARE(list("standard")->currentText(), QString("M10")); // a hole of 8.5 is the one for M10
        QCOMPARE(box("holeDepth")->value(), 22.0);
        box("holeDepth")->setValue(12);
        shot("gjengefres_gjenge");
        // The other hand turns the way as well, so that it is still climb milling.
        list("threadHand")->setCurrentIndex(1);
        emit list("threadHand")->activated(1);
        QCOMPARE(list("threadUp")->currentIndex(), 1);
        list("threadHand")->setCurrentIndex(0);
        emit list("threadHand")->activated(0);
        form->findChild<QSpinBox*>("nullCuts")->setValue(1);
        form->findChild<QTabWidget*>("millTabs")->setCurrentIndex(1);
        shot("gjengefres_steder");
        w->processPalette()->close();
        QVERIFY(w->doIt());
        w->waitForPaths();
        doc.edit("next", [](State& s) { s.processes.clear(); });
        w->viewer()->clearSelection();
        w->placeProcess(Process::MillThread, 1, 42);
        form = w->processPalette();
        QCOMPARE(list("threadSide")->currentIndex(), 1);
        const int m60 = list("standard")->findText("M60x4");
        box("pitch")->setValue(4);
        box("threadDiameter")->setValue(60);
        box("threadDepth")->setValue(2.454);
        box("holeDepth")->setValue(20);
        QVERIFY(m60 < 0 || list("standard")->currentIndex() > 0);
        shot("gjengefres_utvendig");
        w->processPalette()->close();
        QVERIFY(w->doIt()); // nothing is selected: around the centre line
        w->waitForPaths();
        QCOMPARE(w->results().size(), 3u);
        for (const auto& r : w->results()) { QVERIFY2(r.error.empty(), r.error.c_str()); QVERIFY2(r.problems.empty(), r.problems.empty() ? "" : r.problems[0].c_str()); }
        const auto operations = doc.state().operations;
        QCOMPARE(operations[1].mill.holes.size(), 4u);
        QCOMPARE(operations[2].mill.holes, std::vector<Hole>({Hole{}}));
        const QString file = dir.filePath("thread.ncam");
        QCOMPARE(doc.save(file), QString());
        QCOMPARE(doc.load(file), QString());
        QCOMPARE(doc.state().operations, operations);
        w->waitForPaths();
        w->viewer()->setView(gp_Dir(0.6, -0.5, 1), gp_Dir(1, 0, 0));
        w->viewer()->fitAll();
        w->setPlayback(w->playbackLength());
        shot("gjengefres_ferdig");
        // The threads themselves, with a quarter of the part cut away.
        w->viewer()->setView(gp_Dir(0.5, -1, 0.55), gp_Dir(1, 0, 0));
        w->viewer()->fitAll();
        w->setPlayback(w->playbackLength() - 1);
        shot("gjengefres_naer");
        w->simPalette()->close();
    }
    // The order, the finishing cut, the corners and the walls of a milled contour, and G61.1.
    void contourOrderAndFinishing() {
        doc.edit("part", [&](State& s) {
            s.setup.stockDiameter = 90; s.setup.partLength = 60; s.setup.faceAllowance = 0;
            s.activePlane = 1;
            Profile p;
            const std::array<Point, 5> c{{{-20, -14}, {20, -14}, {20, 14}, {-20, 14}, {-20, -14}}};
            for (std::size_t i = 1; i < c.size(); ++i) p.push_back({c[i - 1], c[i], {}, false});
            s.pen().shape(p);
            Tool end; end.number = end.tile = 41; end.kind = ToolKind::Mill; end.setMillForm(MillForm::End); end.diameter = 10; end.name = "D10 END"; end.fitMill(); end.fitHolder();
            s.tools.push_back(end);
        });
        w->placeProcess(Process::MillContour, 1, 41);
        QWidget* form = w->processPalette();
        const auto box = [&](const char* n) { auto* b = form->findChild<QDoubleSpinBox*>(n); if (!b) qFatal("no field %s", n); return b; };
        auto* tabs = form->findChild<QTabWidget*>("millTabs");
        box("millDepth")->setValue(12);
        box("depthOfCut")->setValue(4);
        tabs->setCurrentIndex(1);
        form->findChild<QComboBox*>("corners")->setCurrentIndex(2);
        box("wallStock")->setValue(-0.02);
        box("entryFeed")->setValue(200);
        shot("freskontur_vegg");
        tabs->setCurrentIndex(2);
        QVERIFY(!form->findChild<QGroupBox*>("finishCut")->isChecked() && !form->findChild<QGroupBox*>("rest")->isChecked());
        form->findChild<QGroupBox*>("finishCut")->setChecked(true);
        box("finishStep")->setValue(0.15);
        box("finishFeed")->setValue(350);
        form->findChild<QComboBox*>("depthFirst")->setCurrentIndex(1);
        QVERIFY(form->findChild<QLabel*>("wallRidges")->isHidden());
        box("wallAngle")->setValue(5);
        QVERIFY(!form->findChild<QLabel*>("wallRidges")->isHidden());
        shot("freskontur_rekkefolge");
        box("wallAngle")->setValue(0);
        tabs->setCurrentIndex(tabs->count() - 1);
        auto* smooth = form->findChild<QCheckBox*>("smooth");
        QVERIFY(smooth && !smooth->isChecked() && !form->findChild<QGroupBox*>("smoothBox")->isHidden());
        smooth->setChecked(true);
        form->findChild<QSpinBox*>("smoothLevel")->setValue(3);
        shot("fres_styringen");
        w->processPalette()->close();
        w->viewer()->select(doc.state().sketch.connected(1).features);
        QVERIFY(w->doIt());
        w->waitForPaths();
        const auto made = doc.state().operations;
        const Operation& o = made[0];
        QVERIFY(o.finishStock == -0.02 && o.mill.loopCorners && o.mill.roundCorners && o.mill.finishCut && o.mill.finishStep == 0.15 && o.mill.finishFeed == 350 && o.mill.depthFirst && o.mill.entryFeed == 200 && o.mill.wallAngle == 0);
        const OperationResult& r = w->results()[0];
        QVERIFY2(r.error.empty(), r.error.c_str());
        QVERIFY2(r.problems.empty(), r.problems.empty() ? "" : r.problems[0].c_str());
        w->viewer()->clearSelection();
        w->viewer()->setView(gp_Dir(0, 0, 1), gp_Dir(1, 0, 0));
        w->viewer()->fitAll();
        shot("freskontur_slofyer");
        const QString nc = dir.filePath("glatt.EIA"), file = dir.filePath("glatt.ncam");
        QVERIFY(w->post(nc));
        QFile f(nc);
        QVERIFY(f.open(QIODevice::ReadOnly) && QString::fromUtf8(f.readAll()).contains("G61.1P3"));
        QCOMPARE(doc.save(file), QString());
        QCOMPARE(doc.load(file), QString());
        QCOMPARE(doc.state().operations, made);
    }
    // The corners, the feed and the holder in clearing, what the cut takes, and a smaller tool afterwards.
    void cornersAndFeedInClearing() {
        doc.edit("part", [&](State& s) {
            s.setup.stockDiameter = 90; s.setup.partLength = 60; s.setup.faceAllowance = 0;
            s.activePlane = 1;
            Profile p;
            const std::array<Point, 5> c{{{-25, -18}, {25, -18}, {25, 18}, {-25, 18}, {-25, -18}}};
            for (std::size_t i = 1; i < c.size(); ++i) p.push_back({c[i - 1], c[i], {}, false});
            s.pen().shape(p);
            int n = 40;
            for (const double d : {16.0, 8.0, 5.0}) { Tool end; end.number = end.tile = ++n; end.kind = ToolKind::Mill; end.setMillForm(MillForm::End); end.diameter = d; end.name = "END"; end.fitMill(); end.fitHolder(); s.tools.push_back(end); }
            Tool fast; fast.number = fast.tile = 44; fast.kind = ToolKind::Mill; fast.setMillForm(MillForm::HighFeed); fast.diameter = 32; fast.name = "HIGH FEED"; fast.fitMill(); fast.fitHolder(); s.tools.push_back(fast);
        });
        const auto pick = [&](QWidget* form, const char* tab) { auto* t = form->findChild<QTabWidget*>("millTabs"); for (int i = 0; i < t->count(); ++i) if (t->widget(i)->isAncestorOf(form->findChild<QWidget*>(tab))) t->setCurrentIndex(i); QTest::qWait(300); };
        w->placeProcess(Process::MillRough, 1, 44);
        pick(w->processPalette(), "feedBox");
        QVERIFY(w->processPalette()->findChild<QWidget*>("fastBox")->isVisible());
        w->processPalette()->findChild<QPushButton*>("useFast")->click();
        shot("grovfres_hoymating");
        w->placeProcess(Process::MillRough, 1, 41);
        QWidget* form = w->processPalette();
        const auto box = [&](const char* n) { auto* b = form->findChild<QDoubleSpinBox*>(n); if (!b) qFatal("no field %s", n); return b; };
        pick(form, "feedBox");
        QVERIFY(!form->findChild<QWidget*>("fastBox")->isVisible());
        box("slotFeed")->setValue(60);
        box("cornerFeed")->setValue(80);
        box("ringRadius")->setValue(2);
        form->findChild<QCheckBox*>("holderClear")->setChecked(true);
        QVERIFY(form->findChild<QLabel*>("cutSays")->text().contains("kW"));
        shot("grovfres_hjorner");
        form->findChild<QComboBox*>("way")->setCurrentIndex(static_cast<int>(RoughWay::Spiral));
        w->processPalette()->close();
        w->viewer()->select(doc.state().sketch.connected(1).features);
        QVERIFY(w->doIt());
        w->waitForPaths();
        const Operation o = doc.state().operations[0];
        QVERIFY(o.mill.slotFeed == 60 && o.mill.cornerFeed == 80 && o.mill.ringRadius == 2 && o.mill.holderClear && o.mill.way == RoughWay::Spiral);
        QVERIFY2(w->results()[0].error.empty(), w->results()[0].error.c_str());
        w->viewer()->clearSelection();
        w->viewer()->setView(gp_Dir(0, 0, 1), gp_Dir(1, 0, 0));
        w->viewer()->fitAll();
        shot("grovfres_spiral");
        // What it leaves, with the largest of the tools that are enough smaller.
        w->restAfter(o.tile);
        QCOMPARE(doc.state().processes[0].op.mill.before, 16.0);
        QCOMPARE(doc.state().tools[static_cast<std::size_t>(doc.state().processes[0].op.toolId)].tile, 42);
        w->processPalette()->close();
        QVERIFY(w->doIt());
        w->waitForPaths();
        QCOMPARE(doc.state().operations.size(), 2u);
        QVERIFY2(w->results()[1].error.empty(), w->results()[1].error.c_str());
        QVERIFY(w->results()[1].cuttingTime < w->results()[0].cuttingTime);
        shot("grovfres_rest");
        w->placeProcess(Process::MillDynamic, 2, 42);
        form = w->processPalette();
        pick(form, "feedBox");
        for (const char* n : {"evenFeed", "cutBothWays", "circles"}) form->findChild<QCheckBox*>(n)->setChecked(true);
        box("backFeed")->setValue(900);
        box("entryRpm")->setValue(3000);
        box("entryDwell")->setValue(1);
        box("firstMore")->setValue(1);
        box("stayDown")->setValue(60);
        QTest::qWait(300);
        shot("dynamisk_hjorner");
        w->commitForms();
        const QString file = dir.filePath("hjorner.ncam");
        const auto made = doc.state().operations;
        const auto asked = doc.state().processes;
        const Milling& m = asked.back().op.mill;
        QVERIFY(m.evenFeed && m.bothWays && m.circles && m.backFeed == 900 && m.entryRpm == 3000 && m.entryDwell == 1 && m.firstMore == 1 && m.stayDown == 60);
        QCOMPARE(doc.save(file), QString());
        QCOMPARE(doc.load(file), QString());
        QCOMPARE(doc.state().operations, made);
        QCOMPARE(doc.state().processes.back().op, asked.back().op);
    }
    void dynamicMilling() {
        doc.edit("part", [&](State& s) {
            s.setup.stockDiameter = 70; s.setup.partLength = 60; s.setup.faceAllowance = 0;
            s.activePlane = 1;
            Profile p;
            const std::array<Point, 5> c{{{-20, -14}, {20, -14}, {20, 14}, {-20, 14}, {-20, -14}}};
            for (std::size_t i = 1; i < c.size(); ++i) p.push_back({c[i - 1], c[i], {}, false});
            s.pen().shape(p);
            Tool end; end.number = end.tile = 41; end.kind = ToolKind::Mill; end.setMillForm(MillForm::End); end.diameter = 10; end.name = "D10 END"; end.fitMill(); end.fitHolder();
            s.tools.push_back(end);
        });
        w->placeProcess(Process::MillDynamic, 1, 41);
        QWidget* form = w->processPalette();
        const auto box = [&](const char* n) { return form->findChild<QDoubleSpinBox*>(n); };
        // A tenth of the tool to the side, and as deep as it cuts.
        QCOMPARE(box("sideStep")->value(), 1.0);
        QCOMPARE(box("depthOfCut")->value(), 20.0);
        QVERIFY(form->findChild<QCheckBox*>("thinChips")->isChecked());
        QVERIFY(form->findChild<QComboBox*>("way")->isHidden());
        box("millDepth")->setValue(12);
        box("wallStock")->setValue(0.2);
        form->findChild<QTabWidget*>("millTabs")->setCurrentIndex(1);
        box("lift")->setValue(0.3);
        box("minRadius")->setValue(2);
        auto* entry = form->findChild<QComboBox*>("entry");
        QCOMPARE(entry->count(), 3);
        entry->setCurrentIndex(2);
        QTest::qWait(1200); // the example is drawn when the typing has stopped
        shot("fresdyn_kutt");
        entry->setCurrentIndex(0);
        form->findChild<QTabWidget*>("millTabs")->setCurrentIndex(0);
        QTest::qWait(1200);
        QVERIFY(form->findChild<QLabel*>("millSays")->text().contains("37°"));
        shot("fresdyn_omraade");
        w->processPalette()->close();
        auto* v = w->viewer();
        v->setView(gp_Dir(0.6, -0.5, 1), gp_Dir(1, 0, 0));
        v->fitAll();
        v->select(doc.state().sketch.connected(1).features);
        QVERIFY(w->doIt());
        w->waitForPaths();
        const Operation o = doc.state().operations[0];
        QCOMPARE(o.mill.lift, 0.3);
        QCOMPARE(o.mill.minRadius, 2.0);
        QCOMPARE(o.mill.entry, RoughEntry::Auto);
        const OperationResult& r = w->results()[0];
        QVERIFY2(r.error.empty(), r.error.c_str());
        QVERIFY2(r.problems.empty(), r.problems.empty() ? "" : r.problems[0].c_str());
        QVERIFY(r.path.engagement > 80 && r.path.engagement < 100);
        v->clearSelection();
        shot("fresdyn_baner");
        w->setPlayback(w->playbackLength() * 6 / 10);
        shot("fresdyn_underveis");
        w->setPlayback(w->playbackLength());
        shot("fresdyn_ferdig");
        w->simPalette()->close();
        const auto operations = doc.state().operations;
        const QString file = dir.filePath("dynamic.ncam");
        QCOMPARE(doc.save(file), QString());
        QCOMPARE(doc.load(file), QString());
        QCOMPARE(doc.state().operations, operations);
    }
    void lockedToPlane() {
        hub();
        doc.edit("tools", [](State& s) {
            Tool t; t.number = t.tile = 42; t.kind = ToolKind::Mill; t.setMillForm(MillForm::ThreadSingle); t.diameter = 10; t.name = "THREAD"; t.fitMill(); t.fitHolder(); s.tools.push_back(t);
            Cs leaning; // 30 degrees from the front, over the hub
            leaning.name = "Leaning"; leaning.origin = gp_Pnt(60, 0, 0); leaning.h = gp_Dir(0, 1, 0); leaning.v = gp_Dir(-std::cos(radians(30)), 0, std::sin(radians(30)));
            s.planes.push_back(leaning);
        });
        auto* v = w->viewer();
        v->setView(gp_Dir(-1, 0.4, 0.6), gp_Dir(0, 0, 1));
        v->fitAll();
        QWidget* form = w->processPalette();
        const auto list = [&](const char* n) { return form->findChild<QComboBox*>(n); };
        const auto box = [&](const char* n) { return form->findChild<QDoubleSpinBox*>(n); };
        const auto lock = [&](const QString& name) { auto* b = list("aim"); for (int i = 0; i < b->count(); ++i) if (b->itemText(i).startsWith(name + ":")) { b->setCurrentIndex(i); return true; } return false; };
        const auto now = [&]() -> const Milling& { return doc.state().processes[0].op.mill; };
        const auto fine = [&] { w->waitForPaths(); const OperationResult& r = w->results().back(); return QString::fromStdString(r.error + (r.problems.empty() ? "" : r.problems[0])); };
        const auto pick = [&](const gp_Pnt& at) { v->setPickMode(PickMode::Faces); QTest::qWait(200); QTest::mouseClick(v, Qt::LeftButton, Qt::NoModifier, v->onScreen(at)); };
        const auto start = [&](Process p, int tool, const QString& name) { doc.edit("next", [](State& s) { s.processes.clear(); }); v->clearSelection(); w->placeProcess(p, 1, tool); return lock(name); };
        const gp_Pnt flat(-55, 18, -10);

        // Every kind of milling has it, and keeps what is chosen.
        for (const Process p : {Process::Holes, Process::MillContour, Process::MillRough, Process::MillDynamic, Process::MillThread, Process::Mill3D}) {
            const QByteArray which = QByteArray::number(static_cast<int>(p));
            QVERIFY2(start(p, p == Process::MillThread ? 42 : 41, "Leaning"), which);
            QVERIFY2(!list("aim")->isHidden() && box("aimTilt")->isHidden() && box("aimAngle")->isHidden(), which);
            w->openProcess(1);
            QVERIFY2(now().ownAim && now().aimPlane == MillPlane::Tilted && std::abs(now().aimTilt - 30) < 1e-6 && std::abs(now().aimAngle) < 1e-6 && now().aimName == "Leaning", which);
            QVERIFY2(list("aim")->currentText().startsWith("Leaning:"), which);
            list("aim")->setCurrentIndex(list("aim")->count() - 1);
            QVERIFY2(!box("aimTilt")->isHidden() && !box("aimAngle")->isHidden(), which);
            box("aimTilt")->setValue(20); box("aimAngle")->setValue(35);
            w->openProcess(1);
            QVERIFY2(now().ownAim && now().aimPlane == MillPlane::Tilted && now().aimTilt == 20 && now().aimAngle == 35 && now().aimName.empty() && box("aimAngle")->value() == 35, which);
            QVERIFY(lock("Main XY"));
            if (auto* works = list("plane")) QVERIFY2(works->isHidden() && works->currentIndex() == 0, which);
            shot("laas_" + which);
            list("aim")->setCurrentIndex(0);
            w->openProcess(1);
            QVERIFY2(!now().ownAim, which);
            form->close();
        }

        // The flat from the front: along the side of the tool, for clearing and for a contour.
        double all = 0;
        for (const Process p : {Process::MillRough, Process::MillDynamic}) {
            QVERIFY(start(p, 41, "Main XY"));
            form->close();
            pick(flat);
            QVERIFY(w->doIt());
            QCOMPARE(fine(), QString());
            const Operation& o = doc.state().operations.back();
            QVERIFY(onModel(o) && o.mill.plane == MillPlane::Front && o.mill.faces.size() == 1);
            const OperationResult& r = w->results().back();
            QVERIFY(std::abs(r.path.bottom + 32) < 0.01);
            if (all == 0) all = r.solidBefore->volume() - r.solidAfter->volume();
            QVERIFY(all > 40000);
            shot(p == Process::MillRough ? "laas_grov" : "laas_dynamisk");
            doc.edit("away", [](State& s) { s.operations.clear(); });
        }
        QVERIFY(start(Process::MillContour, 41, "Main XY"));
        form->close();
        pick(flat);
        QVERIFY(w->doIt());
        QCOMPARE(fine(), QString());
        {
            const Operation& o = doc.state().operations.back();
            QCOMPARE(o.mill.plane, MillPlane::Front);
            QCOMPARE(o.mill.outline.size(), 1u);
            QVERIFY(std::abs(o.mill.outline[0].a.z + 55) < 1e-6 && std::abs(o.mill.outline[0].b.z + 55) < 1e-6 && std::abs(std::abs(o.mill.outline[0].a.x) - 43.3) < 0.01);
            const Toolpath& path = w->results().back().path;
            QVERIFY2(std::abs(path.bottom + 32) < 1e-6, qPrintable(QString::number(path.bottom)));
            for (const MillMove& m : path.stations[0].moves) QVERIFY2(m.to.z > 0 || m.to.x < -55 - 8 + 1e-6, qPrintable(QString("%1 %2 %3").arg(m.to.x).arg(m.to.y).arg(m.to.z))); // on the free side
        }
        shot("laas_kontur");
        // From the side it is the flat itself, also when the plane is drawn with its back to it.
        w->openOperation(1);
        QVERIFY(list("aim")->currentText().startsWith("Main XY:"));
        QVERIFY(lock("Main YZ"));
        QVERIFY(!w->doIt(true)); // the line is still the one that was made from the front
        QTRY_COMPARE(boxes.size(), 1);
        boxes.clear();
        pick(flat);
        QVERIFY(w->doIt(true));
        form->close();
        w->waitForPaths();
        QCOMPARE(doc.state().operations.back().mill.plane, MillPlane::Around);
        QVERIFY(std::abs(doc.state().operations.back().mill.shapeAngle - 180) < 1e-6);
        QVERIFY(isClosed(doc.state().operations.back().mill.outline, 1e-3));
        doc.edit("away", [](State& s) { s.operations.clear(); });

        // Holes: only those that are made from the plane.
        QVERIFY(start(Process::Holes, 41, "Main XY"));
        v->selectBodies({doc.state().bodies[0].uid});
        form->findChild<QPushButton*>("pickHoles")->click();
        QCOMPARE(list("foundHoles")->count(), 1);
        QVERIFY(lock("Main YZ"));
        QVERIFY(box("topDiameter")->isVisible());
        form->findChild<QPushButton*>("pickHoles")->click();
        QCOMPARE(list("foundHoles")->count(), 2);
        w->openProcess(1);
        QCOMPARE(now().plane, MillPlane::Around);
        QVERIFY(!now().holes.empty() && std::ranges::all_of(now().holes, [](const Hole& h) { return std::abs(h.angle - 180) < 1e-6; }));
        QVERIFY(lock("Leaning"));
        form->findChild<QPushButton*>("pickHoles")->click();
        QCOMPARE(form->findChild<QTableWidget*>("holes")->rowCount(), 1); // none of them
        form->close();

        // What is drawn has to lie in the plane, and an operation follows its coordinate system when that is turned.
        doc.edit("square", [](State& s) {
            s.activePlane = static_cast<int>(s.planes.size()) - 1;
            Profile p;
            const std::vector<Point> c{{-8, -8}, {8, -8}, {8, 8}, {-8, 8}, {-8, -8}};
            for (std::size_t i = 1; i < c.size(); ++i) p.push_back({c[i - 1], c[i], {}, false});
            s.pen().shape(p);
        });
        const auto square = [&] { std::vector<int> ids; for (const Element& e : doc.state().sketch.items) if (e.feature()) ids.push_back(e.id); v->select(ids); };
        QVERIFY(start(Process::MillContour, 41, "Main XY"));
        form->close();
        square();
        QVERIFY(!w->doIt());
        QTRY_COMPARE(boxes.size(), 1);
        boxes.clear();
        w->openProcess(1);
        QVERIFY(lock("Leaning"));
        form->close();
        square();
        QVERIFY(w->doIt());
        QCOMPARE(fine(), QString());
        QVERIFY(std::abs(doc.state().operations.back().mill.tilt - 30) < 1e-6);
        doc.edit("turn", [](State& s) { s.planes.back().v = gp_Dir(-std::cos(radians(50)), 0, std::sin(radians(50))); });
        QCOMPARE(fine(), QString());
        QVERIFY(std::abs(doc.state().operations.back().mill.tilt - 50) < 1e-6 && std::abs(doc.state().operations.back().mill.aimTilt - 50) < 1e-6);
        doc.edit("name", [](State& s) { renamePlane(s, static_cast<int>(s.planes.size()) - 1, "Slope"); });
        doc.edit("turn", [](State& s) { s.planes.back().v = gp_Dir(-std::cos(radians(40)), 0, std::sin(radians(40))); });
        QCOMPARE(fine(), QString());
        QVERIFY(doc.state().operations.back().mill.aimName == "Slope" && std::abs(doc.state().operations.back().mill.tilt - 40) < 1e-6);
        // And it is kept in the file.
        const QString file = QDir::temp().filePath("laas.ncam");
        QCOMPARE(doc.save(file), QString());
        Document other;
        QCOMPARE(other.load(file), QString());
        QFile::remove(file);
        QCOMPARE(other.state().operations.back().mill.aimName, doc.state().operations.back().mill.aimName);
        QVERIFY(other.state().operations.back().mill == doc.state().operations.back().mill);
    }
    void drillingLockedToPlane() {
        hub();
        doc.edit("tools", [](State& s) {
            const auto add = [&](int tile, ToolKind kind, double d, const char* name) -> Tool& { Tool t; t.number = t.tile = tile; t.kind = kind; t.diameter = d; t.name = name; s.tools.push_back(t); return s.tools.back(); };
            add(42, ToolKind::Drill, 4.2, "D4.2").edgeLength = 40;
            Tool& tap = add(43, ToolKind::Mill, 5, "M5"); tap.setMillForm(MillForm::Tap); tap.pitchMin = tap.pitchMax = 0.8; tap.fitMill(); tap.edgeLength = 45; tap.fitHolder();
            Tool& thread = add(44, ToolKind::Mill, 10, "THREAD"); thread.setMillForm(MillForm::ThreadSingle); thread.pitchMin = 1; thread.pitchMax = 2; thread.fitThreadMill(); thread.fitMill(); thread.edgeLength = 45; thread.fitHolder();
            Cs side; // the flat, seen from outside
            side.name = "Side"; side.origin = gp_Pnt(-55, 0, -16); side.h = gp_Dir(0, 1, 0); side.v = gp_Dir(0, 0, 1);
            if (side.normal().X() > 0) side.h = gp_Dir(0, -1, 0);
            s.planes.push_back(side);
            Cs lean; // 30 degrees from the front
            lean.name = "Leaning"; lean.origin = gp_Pnt(60, 0, 0); lean.h = gp_Dir(0, 1, 0); lean.v = gp_Dir(-std::cos(radians(30)), 0, std::sin(radians(30)));
            s.planes.push_back(lean);
        });
        auto* v = w->viewer();
        QWidget* form = w->processPalette();
        const auto list = [&](const char* n) { return form->findChild<QComboBox*>(n); };
        const auto box = [&](const char* n) { return form->findChild<QDoubleSpinBox*>(n); };
        const auto table = [&] { return form->findChild<QTableWidget*>("holes"); };
        const auto type = [&](int r, int c, const char* text) { table()->item(r, c)->setText(text); QCoreApplication::processEvents(); };
        const auto lock = [&](const QString& name) { auto* b = list("aim"); for (int i = 0; i < b->count(); ++i) if (b->itemText(i).startsWith(name + ":")) { b->setCurrentIndex(i); return true; } return false; };
        const auto now = [&]() -> const Milling& { w->commitForms(); return doc.state().processes[0].op.mill; };
        const auto fine = [&] { w->waitForPaths(); const OperationResult& r = w->results().back(); return QString::fromStdString(r.error + (r.problems.empty() ? "" : r.problems[0])); };
        const auto start = [&](Process p, int tool, const QString& name) { doc.edit("next", [](State& s) { s.processes.clear(); }); v->clearSelection(); w->placeProcess(p, 1, tool); return lock(name); };
        const auto whole = [&] { v->selectBodies({doc.state().bodies[0].uid}); };

        // The flat first, so there is no stock above the holes.
        v->setView(gp_Dir(-1, 0.4, 0.6), gp_Dir(0, 0, 1));
        v->fitAll();
        w->placeProcess(Process::MillDynamic, 1, 41);
        form->close();
        v->setPickMode(PickMode::Faces);
        QTest::qWait(200);
        QTest::mouseClick(v, Qt::LeftButton, Qt::NoModifier, v->onScreen(gp_Pnt(-55, 18, -10)));
        QVERIFY(w->doIt());
        QCOMPARE(fine(), QString());

        // Every kind of drilling takes only what is made from the plane.
        for (int k = 0; k <= kHoleWorks; ++k) {
            const bool thread = k == kHoleWorks;
            const QByteArray which = QByteArray::number(k);
            const auto work = static_cast<HoleWork>(k);
            QVERIFY2(start(thread ? Process::MillThread : Process::Holes, thread ? 44 : work == HoleWork::Spiral ? 41 : work == HoleWork::Tap ? 43 : 42, "Side"), which);
            if (!thread) list("work")->setCurrentIndex(k);
            if (work == HoleWork::Spiral) box("holeDiameter")->setValue(18);
            box("holeDepth")->setValue(8);
            whole();
            form->findChild<QPushButton*>("pickHoles")->click();
            for (int i = 0; i < list("foundHoles")->count(); ++i) if (thread || work == HoleWork::Spiral ? list("foundHoles")->itemText(i).contains("18") : list("foundHoles")->itemText(i).startsWith("4 ")) list("foundHoles")->setCurrentIndex(i);
            box("holeDepth")->setValue(thread ? 5 : work == HoleWork::Peck ? 12 : 8);
            form->close();
            QVERIFY2(w->doIt(), which);
            QVERIFY2(fine().isEmpty(), qPrintable(which + ": " + fine()));
            const Operation& o = doc.state().operations.back();
            QVERIFY2(o.mill.plane == MillPlane::Around && o.mill.holes.size() == (thread || work == HoleWork::Spiral ? 1u : 4u), which);
            QVERIFY2(std::ranges::all_of(o.mill.holes, [](const Hole& h) { return std::abs(h.angle - 180) < 1e-6; }), which);
            const OperationResult& r = w->results().back();
            QVERIFY2(r.path.stations.size() == 1 && std::abs(r.path.stations[0].angle - 180) < 1e-6, which);
            if (work == HoleWork::Peck) shot("laas_boring");
            if (work != HoleWork::Spiral && work != HoleWork::Peck) doc.edit("away", [](State& s) { s.operations.resize(1); }); // the threads need those holes
        }

        // Places in another plane are left out when it is locked, and come back.
        QVERIFY(start(Process::Holes, 42, "Side"));
        whole();
        form->findChild<QPushButton*>("pickHoles")->click();
        QCOMPARE(now().holes.size(), 4u);
        const auto holes = now().holes;
        QVERIFY(lock("Main XY"));
        QCOMPARE(now().holes.size(), 0u);
        QCOMPARE(now().plane, MillPlane::Front);
        shot("laas_boring_utelatt");
        QVERIFY(lock("Side"));
        QCOMPARE(now().holes, holes);
        QCOMPARE(now().plane, MillPlane::Around);
        // The angle is the one of the plane.
        type(0, 2, "90");
        QCOMPARE(now().holes, holes);
        type(4, 0, "12");
        QCOMPARE(now().holes.size(), 5u);
        QVERIFY(std::abs(now().holes[4].angle - 180) < 1e-6 && !now().typedPlaces);
        // Without the lock they are as they were chosen.
        QVERIFY(lock("Leaning"));
        QCOMPARE(now().holes.size(), 0u);
        list("aim")->setCurrentIndex(0);
        QCOMPARE(now().holes.size(), 5u);
        QVERIFY(now().plane == MillPlane::Around && !now().ownAim);
        QVERIFY(lock("Side"));
        form->close();

        // Holes that were picked stay in the model, so the operation is wrong when its plane is turned.
        QVERIFY(w->doIt());
        QCOMPARE(fine(), QString());
        const auto turn = [&](const char* name, gp_Dir h, gp_Dir up) { doc.edit("turn", [&](State& s) { for (Cs& p : s.planes) if (p.name == name) { p.h = h; p.v = up; } }); };
        const gp_Dir h = doc.state().planes[doc.state().planes.size() - 2].h;
        turn("Side", gp_Dir(1, 0, 0), gp_Dir(0, 0, 1));
        QVERIFY(!fine().isEmpty());
        QCOMPARE(doc.state().operations.back().mill.holes[0].angle, 180.0);
        turn("Side", h, gp_Dir(0, 0, 1));
        QCOMPARE(fine(), QString());
        doc.edit("away", [](State& s) { s.operations.resize(1); });

        // Places that are typed in the plane go along with it.
        QVERIFY(start(Process::Holes, 42, "Leaning"));
        type(0, 0, "50");
        type(0, 1, "4");
        QVERIFY(now().typedPlaces && now().holes.size() == 1 && now().plane == MillPlane::Tilted && std::abs(now().tilt - 30) < 1e-6);
        box("top")->setValue(20);
        form->close();
        QVERIFY(w->doIt());
        w->waitForPaths();
        QCOMPARE(w->results().back().error, std::string());
        turn("Leaning", gp_Dir(0, 1, 0), gp_Dir(-std::cos(radians(50)), 0, std::sin(radians(50))));
        w->waitForPaths();
        QCOMPARE(w->results().back().error, std::string());
        QVERIFY(std::abs(doc.state().operations.back().mill.tilt - 50) < 1e-6);
        w->openProcess(1);
        QVERIFY(lock("Side"));
        QVERIFY(now().holes.size() == 1 && std::abs(now().holes[0].angle - 180) < 1e-6 && now().plane == MillPlane::Around);
        form->close();
        // The menu of the process list does the same.
        Operation o = doc.state().processes[0].op;
        o.mill.typedPlaces = false;
        o.mill.holes.push_back({10, 0, 180});
        const Milling was = o.mill;
        o.mill.aimPlane = MillPlane::Front;
        QCOMPARE(moveLock(o, was), 2u);
        QVERIFY(o.mill.holes.empty() && o.mill.plane == MillPlane::Front);
    }
    void flatWithHoles() {
        hub();
        auto* v = w->viewer();
        v->setView(gp_Dir(-1, 0.4, 0.6), gp_Dir(0, 0, 1));
        v->fitAll();
        w->placeProcess(Process::MillDynamic, 1, 41);
        const auto pick = [&] { v->setPickMode(PickMode::Faces); QTest::qWait(200); QTest::mouseClick(v, Qt::LeftButton, Qt::NoModifier, v->onScreen(gp_Pnt(-55, 18, -10))); };
        w->processPalette()->close();
        pick();
        QCOMPARE(v->selection().shapes.size(), 1u);
        QVERIFY(w->doIt());
        w->waitForPaths();
        // The holes are no islands: the tool goes over them, and in from the side.
        const OperationResult r = w->results().back();
        QCOMPARE(QString::fromStdString(r.error + (r.problems.empty() ? "" : r.problems[0])), QString());
        const Operation above = doc.state().operations.back();
        QCOMPARE(above.mill.shapes.size(), 1u);
        QCOMPARE(above.mill.plane, MillPlane::Around);
        const auto outside = [](const Point3& p) { return p.x < -8 || std::abs(p.y) > 43.3 + 8 || p.z > 85; }; // the plane has -Z of the part as X
        Point3 at = r.path.stations[0].moves[0].to;
        double lowest = 1e9;
        for (const MillMove& m : r.path.stations[0].moves) {
            if (m.to.z < at.z - 1 && std::hypot(m.to.x - at.x, m.to.y - at.y) < 1e-6) QVERIFY2(outside(m.to), qPrintable(QString("down at %1 %2 %3").arg(m.to.x).arg(m.to.y).arg(m.to.z)));
            if (std::hypot(m.to.x - 14, m.to.y) < 6) lowest = std::min(lowest, m.to.z);
            at = m.to;
        }
        QCOMPARE(lowest, 55.0);
        v->clearSelection();
        shot("fresflate_ovenfra");

        // The same flat with the tool from the front.
        w->openOperation(1);
        QWidget* form = w->processPalette();
        form->findChild<QComboBox*>("area")->setCurrentIndex(3);
        form->findChild<QComboBox*>("aim")->setCurrentIndex(form->findChild<QComboBox*>("aim")->findText("Main XY", Qt::MatchStartsWith));
        pick();
        QCOMPARE(v->selection().shapes.size(), 1u);
        QVERIFY(w->doIt(true));
        w->waitForPaths();
        w->processPalette()->close();
        const OperationResult front = w->results().back();
        QCOMPARE(QString::fromStdString(front.error + (front.problems.empty() ? "" : front.problems[0])), QString());
        const Operation o = doc.state().operations.back();
        QCOMPARE(o.mill.plane, MillPlane::Front);
        QCOMPARE(o.mill.faces.size(), 1u);
        const auto taken = [](const OperationResult& k) { return k.solidBefore->volume() - k.solidAfter->volume(); };
        QVERIFY2(std::abs(taken(front) / taken(r) - 1) < 0.1, qPrintable(QString("%1 %2").arg(taken(front)).arg(taken(r))));
        QVERIFY(std::abs(front.path.bottom + 32) < 0.01);
        v->clearSelection();
        shot("fresflate_forfra");
        w->setPlayback(w->playbackLength());
        shot("fresflate_ferdig");
        w->simPalette()->close();
    }
    // Milling and drilling into the model: how deep, where it happens, and when it is meant.
    void problemsLeadToTheirPlace() {
        doc.edit("part", [&](State& s) {
            s.setup.stockDiameter = 90; s.setup.partLength = 50; s.setup.faceAllowance = 0;
            Tool end; end.number = end.tile = 41; end.kind = ToolKind::Mill; end.setMillForm(MillForm::End); end.diameter = 10; end.name = "D10 END"; end.fitMill(); end.fitHolder();
            Tool drill; drill.number = drill.tile = 42; drill.kind = ToolKind::Drill; drill.diameter = 8; drill.edgeLength = 60; drill.name = "D8 DRILL";
            s.tools = {end, drill};
            const auto cut = [](const TopoDS_Shape& from, const TopoDS_Shape& what) { return BRepAlgoAPI_Cut(from, what).Shape(); };
            TopoDS_Shape b = cut(BRepPrimAPI_MakeCylinder(gp_Ax2({0, 0, -50}, gp_Dir(0, 0, 1)), 45, 50).Shape(), BRepPrimAPI_MakeBox(gp_Pnt(-20, -15, -10), gp_Pnt(20, 15, 5)).Shape());
            s.addBody("Lokk", cut(b, BRepPrimAPI_MakeCylinder(gp_Ax2({0, 32, -20}, gp_Dir(0, 0, 1)), 4, 30).Shape()));
        });
        w->selectBody(doc.state().bodies.back().uid);
        QVERIFY(w->usePart());
        const auto pocket = [](double depth) {
            Operation o;
            o.process = Process::MillRough; o.depth = depth; o.depthOfCut = 5; o.finishStock = 0; o.rpm = 3000;
            o.mill.feed = 600; o.mill.sideStep = 5;
            const std::array<Point, 5> c{{{-20, -15}, {20, -15}, {20, 15}, {-20, 15}, {-20, -15}}};
            Profile box;
            for (std::size_t i = 1; i < c.size(); ++i) box.push_back({c[i - 1], c[i], {}, false});
            o.mill.shapes = {box};
            return o;
        };
        Operation holes;
        holes.process = Process::Holes; holes.toolId = 1; holes.depth = 20; holes.rpm = 2000; holes.mill.feed = 200; holes.mill.holes = {{0, 32}};
        const auto use = [&](std::vector<Operation> all) {
            doc.edit("operations", [&](State& s) { s.operations.clear(); for (int i = 1; Operation o : all) { o.tile = i++; s.operations.push_back(o); } });
            w->waitForPaths();
        };
        const auto said = [&](std::size_t i) { const OperationResult& r = w->results()[i]; QStringList t{coreText(r.error)}; for (const Problem& p : r.problems) t << coreText(p); return t.join("\n").trimmed(); };
        use({pocket(10), holes});
        QCOMPARE(said(0), QString());
        QCOMPARE(said(1), QString());
        QVERIFY(w->problemPlaces().empty());
        // Too deep, and beside the hole.
        Operation beside = holes;
        beside.mill.holes = {{2, 32}};
        use({pocket(11.5), beside});
        QVERIFY2(said(0).contains("1,5 mm inn i den ferdige delen") || said(0).contains("1.5 mm inn i den ferdige delen"), qPrintable(said(0)));
        QVERIFY2(said(1).contains("2 mm inn i den ferdige delen"), qPrintable(said(1)));
        const auto places = w->problemPlaces();
        QCOMPARE(places.size(), 2u);
        const auto sliderAt = [&](MainWindow::ProblemPlace p) { double n = p.move; for (std::size_t i = 0; i < p.operation; ++i) n += millMoves(w->results()[i].path); return n; };
        auto* v = w->viewer();
        v->clearSelection();
        v->setView(gp_Dir(0.6, -0.5, 1), gp_Dir(1, 0, 0));
        v->fitAll();
        auto* text = w->simPalette()->findChild<QLabel*>("simText");
        w->setPlayback(0);
        QVERIFY(text->text().contains("2 steder med problemer:") && text->text().contains(">Neste<") && !text->text().contains(">Forrige<"));
        // What the link does.
        const auto follow = [&](const QString& name) {
            const auto m = QRegularExpression("<a href='([^']*)'[^>]*>" + name + "</a>").match(text->text());
            if (!m.hasMatch()) return false;
            emit text->linkActivated(m.captured(1));
            return true;
        };
        QVERIFY(follow("Neste"));
        QVERIFY(std::abs(w->played() - sliderAt(places[0])) < 1e-3);
        QVERIFY2(text->text().contains("inn i den ferdige delen") && text->text().contains(">Vis<"), qPrintable(text->text()));
        shot("problem_vises");
        QVERIFY(follow("Neste"));
        QVERIFY(std::abs(w->played() - sliderAt(places[1])) < 1e-3);
        QVERIFY(!text->text().contains(">Neste<"));
        QVERIFY(follow("Forrige"));
        QVERIFY(std::abs(w->played() - sliderAt(places[0])) < 1e-3);
        // From the menu of the operation, also while only another one is simulated.
        w->simulateOnly(1);
        const auto menu = [&](const QString& name, int tile) {
            bool found = false;
            QTimer::singleShot(200, this, [&] {
                auto* m = qobject_cast<QMenu*>(QApplication::activePopupWidget());
                if (!m) return;
                for (QAction* a : m->actions()) if (a->text().section('\t', 0, 0) == name) { found = true; a->trigger(); break; }
                m->close();
            });
            QTest::mouseClick(w->operationList()->canvas(), Qt::RightButton, {}, w->operationList()->centre(tile));
            return found;
        };
        QVERIFY(menu("Vis problemet i simuleringen", 2));
        QVERIFY(std::abs(w->played() - sliderAt(places[1])) < 1e-3);
        // While only one is simulated the slider has its own problems, and the way to the other one goes out of it.
        w->simulateOnly(2);
        QVERIFY(follow("Forrige"));
        QVERIFY(std::abs(w->played() - sliderAt(places[0])) < 1e-3);
        // The post says how deep too.
        w->postPalette()->open();
        auto* notes = w->postPalette()->findChild<ScrolledText*>("postNotes");
        QVERIFY(notes && notes->text().contains("inn i den ferdige delen") && !notes->text().contains("%1"));
        { // and its numbers go to the place in the simulation
            w->simPalette()->close();
            w->simulateOnly(0);
            const auto m = QRegularExpression("<a href='(2:[^']+)'").match(notes->text());
            QVERIFY2(m.hasMatch(), qPrintable(notes->text()));
            emit notes->findChild<QLabel*>()->linkActivated(m.captured(1));
            QVERIFY(w->simPalette()->isVisible() && std::abs(w->played() - sliderAt(places[1])) < 1e-3);
            QCOMPARE(w->operationList()->selection(), (std::set<int>{2}));
            w->operationList()->select({});
        }
        w->postPalette()->close();
        // It is meant.
        QVERIFY(menu("Operasjonsdata…", 1));
        QCheckBox* meant = nullptr;
        for (auto* c : w->findChildren<QCheckBox*>("mayCutPart")) if (c->isVisible()) meant = c;
        QVERIFY(meant && !meant->isChecked());
        shot("operasjonsdata_meningen");
        meant->setChecked(true);
        w->commitForms();
        w->waitForPaths();
        QVERIFY(doc.state().operations[0].mayCutPart);
        QCOMPARE(said(0), QString());
        QCOMPARE(w->problemPlaces().size(), 1u);
        // It is for that operation, and not for new ones that are made from it.
        w->openOperation(1);
        QVERIFY(!doc.state().processes.empty() && !doc.state().processes[0].op.mayCutPart);
        doc.undo();
        const QString file = dir.filePath("meningen.ncam");
        QCOMPARE(doc.save(file), QString());
        QCOMPARE(doc.load(file), QString());
        QVERIFY(doc.state().operations[0].mayCutPart && !doc.state().operations[1].mayCutPart);
        w->simPalette()->close();
        for (Palette* q : w->findChildren<Palette*>()) q->close();
    }
    void numbersAndKeysInTheSimulation() {
        doc.edit("part", [&](State& s) {
            s.setup.stockDiameter = 90; s.setup.partLength = 60; s.setup.faceAllowance = 0;
            Tool end; end.number = end.tile = 41; end.kind = ToolKind::Mill; end.setMillForm(MillForm::End); end.diameter = 10; end.name = "D10 END"; end.fitMill(); end.edgeLength = 50; end.holderWidth = 40; end.holderLength = 60;
            s.tools = testTools();
            s.tools.push_back(end);
            s.part = {{{0, 0}, {0, 40}, {-30, 40}, {-30, 45}, {-60, 45}, {-60, 0}}};
            Operation turn; turn.process = Process::Contour; turn.tile = 1; turn.limits.zEnd = -40; turn.cuttingSpeed = 200; turn.maxRpm = 2000; turn.feed = 0.25;
            Operation pocket;
            pocket.process = Process::MillRough; pocket.tile = 2; pocket.toolId = static_cast<int>(s.tools.size()) - 1; pocket.depth = 12; pocket.depthOfCut = 6; pocket.finishStock = 0; pocket.rpm = 3000;
            pocket.mill.feed = 600; pocket.mill.sideStep = 5; pocket.mill.angle = 30;
            const std::array<Point, 5> c{{{-20, -15}, {20, -15}, {20, 15}, {-20, 15}, {-20, -15}}};
            Profile box;
            for (std::size_t i = 1; i < c.size(); ++i) box.push_back({c[i - 1], c[i], {}, false});
            pocket.mill.shapes = {box};
            s.operations = {turn, pocket};
        });
        w->waitForPaths();
        for (const OperationResult& r : w->results()) QVERIFY2(r.error.empty(), r.error.c_str());
        auto* numbers = w->simPalette()->findChild<QLabel*>("simNumbers");
        auto* time = w->simPalette()->findChild<QLabel*>("simTime");
        auto* slider = w->simPalette()->findChild<QSlider*>("simWhere");
        QVERIFY(numbers && time && slider);
        // Turning: the diameter, the feed for each turn and the speed that follows the diameter, as in the program.
        const Toolpath& path = w->results()[0].path;
        const auto cut = static_cast<int>(std::ranges::find(path.moves, MoveKind::Feed, &Move::kind) - path.moves.begin());
        w->setPlayback(cut + 1);
        const Point at = path.moves[static_cast<std::size_t>(cut)].to;
        const auto shown = [&](const QString& name) { return QRegularExpression(QRegularExpression::escape(name) + " *(-?[0-9.]+)").match(numbers->text()).captured(1).toDouble(); };
        QVERIFY2(std::abs(shown("X⌀") - 2 * at.x) < 6e-4 && std::abs(shown("Z") - at.z) < 6e-4, qPrintable(numbers->text()));
        QCOMPARE(shown("F"), 0.25);
        QVERIFY(std::abs(shown("S") - std::min(2000.0, 200'000 / (2 * std::numbers::pi * at.x))) < 1);
        QVERIFY(numbers->text().contains("G1") && !numbers->text().contains("C"));
        // The time goes from nothing to what is under the list of operations.
        w->setPlayback(0);
        QVERIFY2(time->text().startsWith("0:10 / "), qPrintable(time->text())); // the first tool change
        w->setPlayback(w->playbackLength());
        QCOMPARE(time->text().section(" / ", 0, 0), time->text().section(" / ", 1));
        const auto seconds = time->text().section(":", 0, 0).toInt() * 60 + time->text().section(" / ", 1).section(":", 1).toInt();
        double all = 20; // two tool changes
        for (const OperationResult& r : w->results()) all += 60 * r.cuttingTime;
        QCOMPARE(seconds, static_cast<int>(std::lround(all))); // the same as Total time
        // Milling: in the plane, with the C axis.
        const auto start = static_cast<int>(path.moves.size());
        w->setPlayback(w->playbackLength() - 2);
        QVERIFY2(numbers->text().contains("Y") && numbers->text().contains("C30°") && numbers->text().contains("S3000"), qPrintable(numbers->text()));
        auto* text = w->simPalette()->findChild<QLabel*>("simText");
        QVERIFY2(text->text().contains("Verktøyet stikker 50 mm ut av holderen, og 22 mm er nok til å gå klar av emnet her."), qPrintable(text->text()));
        w->viewer()->fitAll();
        shot("simulering_tall");
        w->report()->open();
        QTRY_VERIFY2(w->report()->html().contains("50 mm ut av holderen, minst 22 mm"), qPrintable(w->report()->html().left(20000)));
        shot("rapport_utstikk");
        w->report()->close();
        // The keys work from the picture and from the palette itself.
        auto* v = w->viewer();
        QTest::keyClick(v, Qt::Key_Home);
        QCOMPARE(slider->value(), 0);
        QTest::keyClick(v, Qt::Key_Right);
        QCOMPARE(w->simPalette()->focusWidget(), static_cast<QWidget*>(slider));
        QTest::keyClick(slider, Qt::Key_Right);
        QCOMPARE(slider->value(), 2);
        QTest::keyClick(v, Qt::Key_Left);
        QCOMPARE(slider->value(), 1);
        QTest::keyClick(v, Qt::Key_PageDown);
        QCOMPARE(slider->value(), start);
        QTest::keyClick(v, Qt::Key_End);
        QCOMPARE(slider->value(), slider->maximum());
        QTest::keyClick(v, Qt::Key_PageUp);
        QCOMPARE(slider->value(), start);
        auto* speed = w->simPalette()->findChild<QSlider*>("speed");
        const int fast = speed->value();
        QTest::keyClick(v, Qt::Key_Plus);
        QVERIFY(speed->value() > fast);
        QTest::keyClick(v, Qt::Key_Minus);
        QCOMPARE(speed->value(), fast);
        auto* play = w->simPalette()->findChild<QToolButton*>("play");
        QTest::keyClick(v, Qt::Key_Space);
        QVERIFY(play->isChecked());
        QTest::keyClick(v, Qt::Key_Space);
        QVERIFY(!play->isChecked());
        // Backwards from inside a move it goes to where the move starts.
        w->showProblem({1, 2.5});
        QTest::keyClick(v, Qt::Key_Left);
        QCOMPARE(w->played(), start + 2.0);
        // A palette with only buttons gives the keys on, and the lists keep those they scroll with.
        Palette* view = nullptr;
        for (Palette* p : w->findChildren<Palette*>()) if (p->windowTitle() == nb.translate("MainWindow", "View")) view = p;
        QVERIFY(view);
        view->open();
        QVERIFY(!view->focusWidget());
        QTest::keyClick(view, Qt::Key_Home);
        QCOMPARE(slider->value(), 0);
        view->close();
        auto* list = w->findChild<TileList*>();
        QTest::keyClick(list, Qt::Key_PageDown);
        QCOMPARE(slider->value(), 0);
        QTest::keyClick(list, Qt::Key_Right);
        QCOMPARE(slider->value(), 1);
        // A field keeps its keys, and nothing happens when the simulation is closed.
        QLineEdit typed(w.get());
        typed.show();
        QTest::keyClick(&typed, Qt::Key_Space);
        QCOMPARE(typed.text(), QString(" "));
        QVERIFY(!play->isChecked());
        w->simPalette()->close();
        const int before = slider->value();
        QTest::keyClick(v, Qt::Key_Right);
        QCOMPARE(slider->value(), before);
    }
    // The model stands at the main spindle, and the work goes on at the second one.
    void theFinishedPartAfterATransfer() {
        doc.edit("part", [&](State& s) {
            s.setup.stockDiameter = 90; s.setup.partLength = 50; s.setup.faceAllowance = 0;
            Tool end; end.number = end.tile = 41; end.kind = ToolKind::Mill; end.setMillForm(MillForm::End); end.diameter = 10; end.name = "D10 END"; end.fitMill(); end.fitHolder();
            Tool drill; drill.number = drill.tile = 42; drill.kind = ToolKind::Drill; drill.diameter = 8; drill.edgeLength = 60; drill.name = "D8 DRILL";
            s.tools = {end, drill};
            const auto round = [](double x, double y, double z, double r, double l) { return BRepPrimAPI_MakeCylinder(gp_Ax2({x, y, z}, gp_Dir(0, 0, 1)), r, l).Shape(); };
            // The pocket is in the back, 10 deep, and there is a hole of 20 beside it that goes through.
            TopoDS_Shape b = BRepAlgoAPI_Cut(round(0, 0, -50, 45, 50), BRepPrimAPI_MakeBox(gp_Pnt(-20, -15, -60), gp_Pnt(20, 15, -40)).Shape()).Shape();
            b = BRepAlgoAPI_Cut(b, round(0, 30, -60, 10, 80)).Shape();
            // A thread that is drawn as a loose surface around the hole is not a part of it.
            TopoDS_Compound all;
            BRep_Builder make;
            make.MakeCompound(all);
            make.Add(all, b);
            const TopoDS_Shape thread = round(0, 30, -50, 12, 50);
            for (TopExp_Explorer e(thread, TopAbs_FACE); e.More(); e.Next()) if (BRepAdaptor_Surface(TopoDS::Face(e.Current())).GetType() == GeomAbs_Cylinder) make.Add(all, e.Current());
            s.addBody("Bakside", all);
        });
        w->selectBody(doc.state().bodies.back().uid);
        QVERIFY(w->usePart());
        const auto run = [&](double depth, double x) {
            Operation pocket;
            pocket.process = Process::MillRough; pocket.depth = depth; pocket.depthOfCut = 5; pocket.finishStock = 0; pocket.rpm = 3000; pocket.side = Side::Sub;
            pocket.mill.feed = 600; pocket.mill.sideStep = 5;
            const std::array<Point, 5> c{{{-20, -15}, {20, -15}, {20, 15}, {-20, 15}, {-20, -15}}};
            Profile box;
            for (std::size_t i = 1; i < c.size(); ++i) box.push_back({c[i - 1], c[i], {}, false});
            pocket.mill.shapes = {box};
            Operation hole;
            hole.process = Process::Holes; hole.toolId = 1; hole.depth = 20; hole.rpm = 2000; hole.mill.feed = 200; hole.mill.holes = {{x, -30}}; hole.side = Side::Sub;
            Operation over;
            over.process = Process::Transfer; over.transferW = -500;
            doc.edit("operations", [&](State& s) { s.operations = {over, pocket, hole}; for (int i = 1; Operation& o : s.operations) o.tile = i++; });
            w->waitForPaths();
        };
        const auto said = [&](std::size_t i) { const OperationResult& r = w->results()[i]; QStringList t{coreText(r.error)}; for (const Problem& p : r.problems) if (p.contains("into the finished part")) t << coreText(p); return t.join("\n").trimmed(); };
        run(10, 0);
        QCOMPARE(said(0), QString());
        QCOMPARE(said(1), QString());
        QCOMPARE(said(2), QString());
        run(11.5, 7);
        QVERIFY2(said(1).contains("1.5 mm inn i den ferdige delen"), qPrintable(said(1)));
        QVERIFY2(said(2).contains("1 mm inn i den ferdige delen"), qPrintable(said(2)));
        // Both spindles have work to check against the same model, and nothing is new when only the picture of them changes.
        doc.edit("main", [&](State& s) { Operation o = s.operations[2]; o.side = Side::Main; o.tile = 4; o.mill.holes = {{0, 30}}; s.operations.insert(s.operations.begin(), o); });
        w->waitForPaths();
        QCOMPARE(said(0), QString());
        const Job job = doc.state().job();
        QVERIFY(job.finished[0] && job.finished[1] && job.finished[0] != job.finished[1]);
        doc.setClose(true);
        QVERIFY(doc.state().job() == job);
        doc.setClose(false);
        QVERIFY(doc.state().job() == job);
        // A stock of its own on the second spindle is another part.
        doc.edit("own", [](State& s) { s.setup.second.on = true; });
        QVERIFY(!doc.state().job().finished[1]);
        // A model that stands at the second spindle follows it.
        doc.edit("second", [](State& s) { s.work(true).partFrom = Source::Model; s.work(true).partId = s.bodies.back().uid; s.bodies.back().second = true; (void)s.refreshPart(true); });
        doc.edit("operations", [](State& s) { s.operations.clear(); });
    }
    void clearingOnTheModel() {
        // The front of a bar: a block with a pocket in it, and a slope down on one side of it.
        doc.edit("part", [&](State& s) {
            s.setup.stockDiameter = 90; s.setup.partLength = 50; s.setup.faceAllowance = 0;
            const auto tool = [&](int tile, double d) { Tool t; t.number = t.tile = tile; t.kind = ToolKind::Mill; t.setMillForm(MillForm::End); t.diameter = d; t.name = QString("D%1 END").arg(d).toStdString(); t.fitMill(); t.fitHolder(); s.tools.push_back(t); };
            tool(41, 14); tool(42, 6);
            const TopoDS_Shape bar = BRepPrimAPI_MakeCylinder(gp_Ax2({0, 0, -50}, gp_Dir(0, 0, 1)), 45, 50).Shape();
            const auto cut = [](const TopoDS_Shape& from, const TopoDS_Shape& what) { return BRepAlgoAPI_Cut(from, what).Shape(); };
            TopoDS_Shape b = cut(bar, cut(BRepPrimAPI_MakeBox(gp_Pnt(-60, -60, -15), gp_Pnt(60, 60, 5)).Shape(), BRepPrimAPI_MakeBox(gp_Pnt(-24, -24, -20), gp_Pnt(60, 24, 10)).Shape()));
            b = cut(b, BRepPrimAPI_MakeBox(gp_Ax2({14, -60, 0}, gp_Dir(0.5, 0, std::sqrt(0.75)), gp_Dir(std::sqrt(0.75), 0, -0.5)), 80, 120, 40).Shape()); // 30 degrees down towards X+
            s.addBody("Block", cut(b, BRepPrimAPI_MakeBox(gp_Pnt(-17, -16, -12), gp_Pnt(7, 16, 5)).Shape()));
        });
        const Uid body = doc.state().bodies.back().uid;
        auto* v = w->viewer();
        v->setView(gp_Dir(0.9, -0.7, 1.2), gp_Dir(1, 0, 0));
        v->fitAll();
        QWidget* form = w->processPalette();
        const auto box = [&](const char* n) { return form->findChild<QDoubleSpinBox*>(n); };
        const auto list = [&](const char* n) { return form->findChild<QComboBox*>(n); };
        const auto fine = [&] { w->waitForPaths(); const OperationResult& r = w->results().back(); return QString::fromStdString(r.error + (r.problems.empty() ? "" : r.problems[0])); };
        const auto gone = [&](std::size_t k) { const OperationResult& r = w->results()[k]; return r.solidBefore->volume() - r.solidAfter->volume(); };
        // Once more from the operation, without a new selection: the same comes out of it.
        const auto again = [&] {
            const Operation was = doc.state().operations.back();
            w->openOperation(static_cast<int>(doc.state().operations.size()));
            QVERIFY(w->doIt(true));
            QCOMPARE(fine(), QString());
            Operation now = doc.state().operations.back();
            now.link = was.link;
            QVERIFY(now == was);
            w->processPalette()->close();
        };
        double whole = 0;
        for (const Process kind : {Process::MillRough, Process::MillDynamic}) {
            const QString name = kind == Process::MillRough ? "grov" : "dynamisk";
            doc.edit("again", [](State& s) { s.operations.clear(); s.processes.clear(); });
            v->clearSelection();
            w->placeProcess(kind, 1, 41);
            QVERIFY(box("stepUp")->isHidden() && list("border")->isHidden() && !list("height")->isHidden());
            list("area")->setCurrentIndex(3);
            QVERIFY(!box("stepUp")->isHidden() && !list("border")->isHidden() && list("height")->isHidden() && box("millDepth")->isHidden());
            box("depthOfCut")->setValue(kind == Process::MillRough ? 5 : 15);
            box("stepUp")->setValue(1);
            box("wallStock")->setValue(0.2);
            QTest::qWait(300);
            shot(qPrintable("modell_" + name + "_omraade"));
            form->findChild<QTabWidget*>("millTabs")->setCurrentIndex(1);
            QVERIFY(form->findChild<QCheckBox*>("rest")->isHidden() && !box("leftOver")->isHidden() && !list("aim")->isHidden());
            shot(qPrintable("modell_" + name + "_kutt"));
            w->processPalette()->close();
            QVERIFY(w->doIt()); // nothing is selected, and there is only one model
            QCOMPARE(fine(), QString());
            QCOMPARE(doc.state().operations.back().model, body);
            again();
            shot(qPrintable("modell_" + name + "_bane"));
            // What is left is what the tool does not reach: the corners of the pocket, and less than a step on the slope.
            const double left = [&] { const OperationResult& r = w->results().back(); return r.solidAfter->volume(); }();
            // A smaller tool after it takes only that.
            doc.edit("next", [](State& s) { s.processes.clear(); });
            w->placeProcess(kind, 1, 42);
            list("area")->setCurrentIndex(3);
            box("depthOfCut")->setValue(kind == Process::MillRough ? 3 : 12);
            box("stepUp")->setValue(0.5);
            box("wallStock")->setValue(0.2);
            w->processPalette()->close();
            QVERIFY(w->doIt());
            QCOMPARE(fine(), QString());
            QVERIFY2(gone(1) > 50 && gone(1) < gone(0) / 20, qPrintable(QString("%1 of %2").arg(gone(1)).arg(gone(0))));
            again();
            shot(qPrintable("modell_" + name + "_rest"));
            w->setPlayback(w->playbackLength());
            shot(qPrintable("modell_" + name + "_ferdig"));
            w->simPalette()->close();
            QVERIFY(left > 0);
            if (whole > 0) QVERIFY2(std::abs(gone(0) / whole - 1) < 0.02, qPrintable(QString("%1 %2").arg(gone(0)).arg(whole)));
            whole = gone(0);
        }
        // Only the slope, and kept inside a shape that is drawn on the front.
        doc.edit("again", [](State& s) {
            s.operations.clear(); s.processes.clear();
            s.activePlane = 1;
            Profile p;
            const std::array<Point, 5> c{{{0, -60}, {60, -60}, {60, 0}, {0, 0}, {0, -60}}};
            for (std::size_t i = 1; i < c.size(); ++i) p.push_back({c[i - 1], c[i], {}, false});
            s.pen().shape(p);
        });
        w->placeProcess(Process::MillDynamic, 1, 41);
        list("area")->setCurrentIndex(3);
        w->processPalette()->close();
        v->setPickMode(PickMode::Faces);
        QTest::qWait(200);
        QTest::mouseClick(v, Qt::LeftButton, Qt::NoModifier, v->onScreen(gp_Pnt(24, 2, -10 / std::sqrt(3.0))));
        QCOMPARE(v->selection().shapes.size(), 1u);
        QVERIFY(w->doIt());
        QCOMPARE(fine(), QString());
        QCOMPARE(doc.state().operations.back().mill.faces.size(), 1u);
        const double slope = gone(0);
        QVERIFY2(slope > 1000 && slope < whole / 2, qPrintable(QString::number(slope)));
        again();
        v->clearSelection();
        shot("modell_flate");
        doc.edit("again", [](State& s) { s.operations.clear(); s.processes.clear(); });
        w->placeProcess(Process::MillDynamic, 1, 41);
        list("area")->setCurrentIndex(3);
        w->processPalette()->close();
        v->select(doc.state().sketch.connected(1).features);
        QVERIFY(w->doIt());
        QCOMPARE(fine(), QString());
        for (const MillMove& m : w->results()[0].path.stations[0].moves) QVERIFY(m.to.x > 6.99 && m.to.y < -6.99);
        again();
        v->clearSelection();
        shot("modell_ramme");
        const auto operations = doc.state().operations;
        const auto moves = w->results()[0].path.stations[0].moves;
        const QString file = dir.filePath("model.ncam");
        QCOMPARE(doc.save(file), QString());
        QCOMPARE(doc.load(file), QString());
        QCOMPARE(doc.state().operations, operations);
        w->waitForPaths();
        QCOMPARE(w->results()[0].path.stations[0].moves.size(), moves.size());
    }
    void openAndClosedShapes() {
        // A flat on the side of a bar, drawn on a coordinate system that lies on it: a wall at the back, and air on the three other sides.
        for (const bool turned : {false, true}) for (const Process kind : {Process::MillRough, Process::MillDynamic}) {
            const QString name = QString(kind == Process::MillRough ? "grov" : "dynamisk") + (turned ? "_motsatt" : "");
            doc.reset();
            doc.edit("part", [&](State& s) {
                s.setup.stockDiameter = 140; s.setup.partLength = 60; s.setup.faceAllowance = 0;
                Cs flat;
                flat.name = "Flat"; flat.origin = gp_Pnt(60, 0, 0); flat.h = gp_Dir(0, 1, 0); flat.v = gp_Dir(0, 0, 1);
                s.planes.push_back(flat);
                s.activePlane = static_cast<int>(s.planes.size()) - 1;
                std::vector<Point> c{{-30, -35}, {30, -35}, {30, 0}, {-30, 0}, {-30, -35}};
                if (turned) std::ranges::reverse(c);
                Profile p;
                for (std::size_t i = 1; i < c.size(); ++i) p.push_back({c[i - 1], c[i], {}, false});
                s.pen().shape(p);
                for (Element& e : s.sketch.items) if (e.feature()) { const Profile k = s.sketch.segments(e.id); e.air = std::abs(k[0].a.x + 35) + std::abs(k[0].b.x + 35) > 1e-6; }
                Tool end; end.number = end.tile = 41; end.kind = ToolKind::Mill; end.setMillForm(MillForm::End); end.diameter = 16; end.name = "D16 END"; end.fitMill(); end.fitHolder();
                s.tools.push_back(end);
            });
            QCOMPARE(std::ranges::count_if(doc.state().sketch.items, [](const Element& e) { return e.air; }), 3);
            w->placeProcess(kind, 1, 41);
            QWidget* form = w->processPalette();
            form->findChild<QDoubleSpinBox*>("millDepth")->setValue(5);
            QVERIFY(!form->findChild<QCheckBox*>("openEdges")->isChecked());
            w->processPalette()->close();
            auto* v = w->viewer();
            v->setView(gp_Dir(1, 0.4, 0.7), gp_Dir(0, 0, 1));
            v->fitAll();
            std::vector<int> all;
            for (const Element& e : doc.state().sketch.items) if (e.feature()) all.push_back(e.id);
            v->select(all);
            QVERIFY(w->doIt());
            // How far the centre goes to the sides, and between the wall and the front, while it is down.
            const auto span = [&] {
                w->waitForPaths();
                const OperationResult r = w->results().back();
                Box b{1e9, -1e9, 1e9, -1e9};
                if (!r.error.empty() || !r.problems.empty()) return b;
                Point3 at{};
                for (const MillMove& m : r.path.stations[0].moves) { if (m.kind != MoveKind::Rapid && m.to.z < 59.9) for (const Point3 q : millPoints(at, m)) b = {std::min(b.zMin, q.x), std::max(b.zMax, q.x), std::min(b.xMin, q.y), std::max(b.xMax, q.y)}; at = m.to; }
                return b;
            };
            const auto says = [&](const Box& b) { return qPrintable(QString("%1: %2 %3 %4 %5").arg(name).arg(b.zMin).arg(b.zMax).arg(b.xMin).arg(b.xMax)); };
            const Box open = span(); // the plane has -Z of the part as X
            v->clearSelection();
            shot(qPrintable("luft_" + name));
            QVERIFY2(open.zMin < -0.5 && std::abs(open.zMax - 27) < 0.02 && open.xMin < -30.5 && open.xMax > 30.5, says(open));
            // The same shape closed: the tool stays inside.
            doc.edit("wall", [](State& s) { for (Element& e : s.sketch.items) e.air = false; });
            const Box shut = span();
            shot(qPrintable("lukket_" + name));
            QVERIFY2(std::abs(shut.zMin - 8) < 0.02 && std::abs(shut.zMax - 27) < 0.02 && std::abs(shut.xMin + 22) < 0.02 && std::abs(shut.xMax - 22) < 0.02, says(shut));
        }
        // On a model: the edges around the top of a pocket and of a boss are walls too, and only the side of the pocket that comes out in the open is not.
        for (const bool boss : {false, true}) for (const Process kind : {Process::MillRough, Process::MillDynamic}) {
            doc.reset();
            doc.edit("part", [&](State& s) {
                s.setup.stockDiameter = 100; s.setup.partLength = 50; s.setup.faceAllowance = 0;
                const TopoDS_Shape bar = BRepPrimAPI_MakeCylinder(gp_Ax2({0, 0, -50}, gp_Dir(0, 0, 1)), 50, 50).Shape(), box = BRepPrimAPI_MakeBox(gp_Pnt(-20, -15, -8), gp_Pnt(20, 15, 10)).Shape();
                s.addBody("Part", boss ? BRepAlgoAPI_Cut(bar, BRepAlgoAPI_Cut(BRepPrimAPI_MakeCylinder(gp_Ax2({0, 0, -8}, gp_Dir(0, 0, 1)), 60, 20).Shape(), box).Shape()).Shape() : BRepAlgoAPI_Cut(bar, box).Shape());
                Tool end; end.number = end.tile = 41; end.kind = ToolKind::Mill; end.setMillForm(MillForm::End); end.diameter = 10; end.name = "D10 END"; end.fitMill(); end.fitHolder();
                s.tools.push_back(end);
            });
            w->placeProcess(kind, 1, 41);
            QWidget* form = w->processPalette();
            form->findChild<QDoubleSpinBox*>("millDepth")->setValue(8);
            form->findChild<QComboBox*>("area")->setCurrentIndex(boss ? 1 : 0);
            form->findChild<QComboBox*>("height")->setCurrentIndex(0);
            w->processPalette()->close();
            auto* v = w->viewer();
            v->setView(gp_Dir(0.3, -0.2, 1), gp_Dir(1, 0, 0));
            v->fitAll();
            v->setPickMode(PickMode::Outlines);
            QTest::qWait(200);
            QTest::mouseClick(v, Qt::LeftButton, Qt::NoModifier, v->onScreen(gp_Pnt(20, 3, 0)));
            QCOMPARE(v->selection().shapes.size(), 4u);
            QVERIFY(w->doIt());
            w->waitForPaths();
            const OperationResult r = w->results().back();
            const Operation o = doc.state().operations.back();
            v->clearSelection();
            shot(boss ? "kant_boss" : "kant_lomme");
            QCOMPARE(QString::fromStdString(r.error + (r.problems.empty() ? "" : r.problems[0])), QString());
            QVERIFY2(o.mill.open.empty(), qPrintable(QString::number(o.mill.open.size())));
        }
    }
    void millDataIsKept() {
        // Speed and feed that are typed stay, for every kind of milling, also when the cursor is still in the field.
        const auto tool = [&](int tile, MillForm form, double d) { Tool t; t.number = t.tile = tile; t.kind = ToolKind::Mill; t.setMillForm(form); t.diameter = d; t.name = "MILL"; t.fitMill(); t.fitHolder(); return t; };
        doc.edit("tools", [&](State& s) { s.tools = {tool(1, MillForm::End, 12), tool(2, MillForm::End, 8), tool(3, MillForm::ThreadSingle, 12), tool(4, MillForm::ThreadSingle, 10)}; });
        QWidget* form = w->processPalette();
        const auto box = [&](const char* n) { return form->findChild<QDoubleSpinBox*>(n); };
        const auto type = [&](const char* n, const char* text) { form->findChild<QTabWidget*>("millTabs")->setCurrentIndex(form->findChild<QTabWidget*>("millTabs")->count() - 1); box(n)->setFocus(); box(n)->selectAll(); QTest::keyClicks(box(n), text); };
        const auto now = [&]() -> const Operation& { return doc.state().processes[0].op; };
        for (const Process p : {Process::Holes, Process::MillContour, Process::MillRough, Process::MillDynamic, Process::MillThread, Process::Mill3D}) {
            const int one = p == Process::MillThread ? 3 : 1, two = one + 1;
            w->placeProcess(p, 1, one);
            type("millSpeed", "87");
            w->openProcess(1); // which takes what is in the form
            type("toothFeed", "0.041");
            w->openProcess(1);
            const double rpm = std::round(87000 / (std::numbers::pi * doc.state().tools[static_cast<std::size_t>(one - 1)].largest()));
            const int teeth = std::max(1, doc.state().tools[static_cast<std::size_t>(one - 1)].mill.teeth);
            const QString which = QString::number(static_cast<int>(p));
            QVERIFY2(now().rpm == rpm && std::abs(now().mill.feed - 0.041 * teeth * rpm) < 0.1, qPrintable(which + QString(": %1 %2").arg(now().rpm).arg(now().mill.feed)));
            type("plungeFeed", "77");
            w->openProcess(1);
            if (!box("plungeFeed")->isHidden()) QCOMPARE(now().mill.plungeFeed, 77.0);
            QVERIFY2(std::abs(box("millSpeed")->value() - 87) < 0.11 && std::abs(box("toothFeed")->value() - 0.041) < 2e-4, qPrintable(which + QString(": %1 %2").arg(box("millSpeed")->value()).arg(box("toothFeed")->value())));
            // They are not touched by the same tool once more, or by new data in the tool; another tool brings its own.
            const Operation typed = now();
            auto* tools = form->findChild<QComboBox*>("tool");
            emit tools->activated(tools->currentIndex());
            w->openProcess(1);
            QVERIFY2(now() == typed, qPrintable(which));
            form->close();
            w->placeTool(one, 1);
            QVERIFY2(now() == typed, qPrintable(which));
            w->placeTool(two, 1);
            const Operation other = now();
            QVERIFY2(other.toolId == two - 1 && other.rpm > rpm * 1.05 && other.mill.feed != typed.mill.feed, qPrintable(which));
            // What nobody changed follows the tool.
            w->openTool(two);
            auto* speed = w->toolPalette()->findChild<QDoubleSpinBox*>("millSpeed");
            QVERIFY(speed);
            speed->setValue(50);
            w->toolPalette()->close();
            QVERIFY2(std::abs(now().rpm - std::round(50000 / (std::numbers::pi * doc.state().tools[static_cast<std::size_t>(two - 1)].largest()))) <= 1, qPrintable(which + QString(": %1").arg(now().rpm)));
            w->openProcess(1);
            QVERIFY(std::abs(box("millSpeed")->value() - 50) < 0.2);
            form->close();
            doc.edit("again", [&](State& s) { s.processes.clear(); s.tools[static_cast<std::size_t>(two - 1)] = tool(two, p == Process::MillThread ? MillForm::ThreadSingle : MillForm::End, two == 2 ? 8 : 10); });
        }
    }
    void theProcessFollowsTheToolList() {
        const auto tool = [&](int tile, double d) { Tool t; t.number = t.tile = tile; t.kind = ToolKind::Mill; t.setMillForm(MillForm::End); t.diameter = d; t.name = "MILL"; t.fitMill(); t.fitHolder(); return t; };
        doc.edit("tools", [&](State& s) { s.tools = {tool(1, 12), tool(2, 8), tool(3, 10), tool(4, 16)}; });
        QWidget* form = w->processPalette();
        const auto list = [&] { return form->findChild<QComboBox*>("tool"); };
        const auto now = [&]() -> const ProcessTile& { return doc.state().processes[0]; };
        const auto number = [&] { return doc.state().tools[static_cast<std::size_t>(now().op.toolId)].number; };
        auto* trash = w->findChild<Trash*>();
        w->placeProcess(Process::MillContour, 1, 1);
        QCOMPARE(list()->count(), 4);
        emit trash->dropped("tool", {2}); // the numbers of the others are one less in the list now
        QTRY_COMPARE(list()->count(), 3);
        list()->setCurrentIndex(2);
        w->commitForms();
        QCOMPARE(number(), 4);
        QVERIFY(now().hasTool);
        // Chosen just before the tools are changed: it is the tool that was seen that counts.
        list()->setCurrentIndex(1);
        emit trash->dropped("tool", {1});
        QTRY_COMPARE(list()->count(), 2);
        QCOMPARE(number(), 3);
        // Without its tool it has none, and the form shows one that is there.
        emit trash->dropped("tool", {3});
        QTRY_COMPARE(list()->count(), 1);
        QVERIFY(list()->currentText().startsWith("T4"));
        w->commitForms();
        QVERIFY(now().hasTool);
        QCOMPARE(number(), 4);
        // New numbers in the tool are in the form of the process too, and it does not write the old ones back.
        w->openProcess(1);
        w->openTool(4);
        w->toolPalette()->findChild<QDoubleSpinBox*>("millSpeed")->setValue(50);
        w->toolPalette()->close();
        QTRY_VERIFY(std::abs(form->findChild<QDoubleSpinBox*>("millSpeed")->value() - 50) < 0.2);
        const double rpm = now().op.rpm;
        form->findChild<QDoubleSpinBox*>("clearance")->setValue(4.5);
        w->commitForms();
        QCOMPARE(now().op.clearance, 4.5);
        QCOMPARE(now().op.rpm, rpm);
        QVERIFY2(std::abs(rpm - std::round(50000 / (std::numbers::pi * 16))) <= 1, qPrintable(QString::number(rpm)));
        // One undo brings back a tool that is deleted while its process is open, also when the form shows another one meanwhile.
        doc.edit("another", [&](State& s) { s.tools.push_back(tool(5, 8)); });
        QTRY_COMPARE(list()->count(), 2);
        emit trash->dropped("tool", {4});
        QTRY_COMPARE(list()->count(), 1);
        QTest::qWait(50);
        QVERIFY(!now().hasTool);
        for (QAction* a : w->findChildren<QAction*>()) if (a->shortcut() == QKeySequence(QKeySequence::Undo)) a->trigger();
        QCOMPARE(doc.state().tools.size(), 2u);
        QVERIFY(now().hasTool);
        QCOMPARE(number(), 4);
        QCOMPARE(now().op.rpm, rpm);
    }
    void undoTakesWhatIsTyped() {
        const auto action = [&](const QKeySequence& key) { for (QAction* a : w->findChildren<QAction*>()) if (a->shortcut() == key) return a; return static_cast<QAction*>(nullptr); };
        w->placeProcess(Process::Rough, 1, 1);
        const double was = doc.state().processes[0].op.depthOfCut;
        doc.edit("other", [](State& s) { s.groupCategories = {"OP10"}; });
        w->processPalette()->findChild<QDoubleSpinBox*>("depthOfCut")->setValue(was + 1);
        action(QKeySequence::Undo)->trigger();
        QCOMPARE(doc.state().groupCategories.size(), 1);
        QCOMPARE(doc.state().processes[0].op.depthOfCut, was);
        QVERIFY(doc.canRedo());
        action(QKeySequence::Redo)->trigger();
        QCOMPARE(doc.state().processes[0].op.depthOfCut, was + 1);
        // A function that is dropped on the trash is in no list.
        doc.undo();
        emit w->findChild<Trash*>()->dropped("function", {0});
        QVERIFY(doc.canRedo());
        // Tiles from another program are about another part.
        QMimeData tiles;
        tiles.setData("application/x-nordcam-tiles", "operation:1");
        for (QWidget* to : {static_cast<QWidget*>(w->operationList()->canvas()), static_cast<QWidget*>(w->findChild<Trash*>())}) {
            QDragEnterEvent e(QPointF(5, 5), Qt::MoveAction, &tiles, Qt::LeftButton, Qt::NoModifier);
            e.setAccepted(false);
            QApplication::sendEvent(to, &e);
            QVERIFY(!e.isAccepted());
        }
    }
    // The selection is about the same things after they have moved, and several can be selected while a form is open.
    void theSelectionGoesAlong() {
        doc.edit("ops", [](State& s) {
            s.setup.stockDiameter = 64; s.setup.partLength = 60;
            s.part = {{{0, 0}, {0, 20}, {-60, 20}, {-60, 0}}};
            Operation a; a.tile = 1; a.toolId = 1; a.limits.zEnd = -50;
            Operation b = a; b.tile = 2;
            Operation c = a; c.tile = 3; c.toolId = 0;
            s.operations = {a, b, c};
        });
        const auto entry = [&](TileList* list, const QString& text, int tile) {
            QTimer::singleShot(200, this, [&] { if (auto* m = qobject_cast<QMenu*>(QApplication::activePopupWidget())) { for (QAction* k : m->actions()) if (k->text() == text) { k->trigger(); break; } m->close(); } });
            emit list->menuRequested(tile, w->mapToGlobal(QPoint(200, 200)));
        };
        w->operationList()->select({3});
        entry(w->operationList(), "Sorter etter verktøynummer", 3);
        QCOMPARE(w->operationList()->selection(), std::set<int>{1});
        QCOMPARE(doc.state().operations[0].toolId, 0);
        w->toolList()->select({66});
        entry(w->toolList(), "Sorter etter type", 66);
        QCOMPARE(w->toolList()->selection().size(), 1u);
        const int drill = *w->toolList()->selection().begin();
        QCOMPARE(std::ranges::find(doc.state().tools, drill, &Tool::tile)->kind, ToolKind::Drill);
        w->openTool(1);
        const auto pick = [&](TileList* list, int tile) { QTest::mouseClick(list->canvas(), Qt::LeftButton, Qt::ControlModifier, list->centre(tile)); };
        pick(w->toolList(), 2);
        pick(w->toolList(), 3);
        QCOMPARE(w->toolList()->selection(), (std::set<int>{1, 2, 3}));
        w->toolPalette()->close();
        w->placeProcess(Process::Rough, 1, 1);
        w->placeProcess(Process::Rough, 2, 1);
        w->openProcess(1);
        pick(w->processList(), 2);
        QCOMPARE(w->processList()->selection(), (std::set<int>{1, 2}));
        w->processPalette()->close();
        // Delete after Select all is about the geometry, also when a list was used last.
        draw({line(0, 40, -30, 40), line(-30, 40, -30, 60)});
        const auto action = [&](const QKeySequence& key) { for (QAction* a : w->findChildren<QAction*>()) if (a->shortcut() == key) return a; return static_cast<QAction*>(nullptr); };
        w->activateWindow();
        w->operationList()->setFocus();
        w->operationList()->select({1});
        action(QKeySequence::SelectAll)->trigger();
        action(QKeySequence::Delete)->trigger();
        QCOMPARE(doc.state().operations.size(), 3u);
        QVERIFY(doc.state().sketch.items.empty());
        // In the list of workgroups it is about the workgroups, and not about what is selected in the workspace.
        draw({line(0, 40, -30, 40)});
        w->groups()->open();
        w->viewer()->select({doc.state().sketch.items.front().id});
        w->groups()->activateWindow();
        w->groups()->findChild<QTreeWidget*>()->setFocus();
        QTRY_VERIFY(w->groups()->isAncestorOf(QApplication::focusWidget()));
        action(QKeySequence::Delete)->trigger();
        QVERIFY(!doc.state().sketch.items.empty());
        w->groups()->close();
    }
    // What takes time is seen in a small window, and the program is there to be used meanwhile.
    void progressWindow() {
        auto* p = w->findChild<ProgressWindow*>();
        auto* bar = p->findChild<QProgressBar*>();
        const auto says = [&](const QString& what) { return std::ranges::any_of(p->findChildren<QLabel*>(), [&](const QLabel* l) { return l->text().contains(what); }); };
        int seen = 0, before = 0, back = 0; // what the bar shows on its way
        bool opened = false;
        QTimer look;
        connect(&look, &QTimer::timeout, this, [&] {
            if (!p->isVisible()) return;
            opened = true;
            if (bar->value() < before) ++back;
            if (bar->value() != before) ++seen;
            before = bar->value();
        });
        look.start(20);
        // Turning is done at once, and nothing blinks.
        draw({line(0, 40, -30, 40), line(-30, 40, -30, 70), line(-30, 70, -60, 70)});
        w->selectGroup(1);
        QVERIFY(w->usePart());
        w->viewer()->clearSelection();
        w->placeProcess(Process::Rough, 1);
        w->processPalette()->close();
        QVERIFY(w->doIt());
        w->waitForPaths();
        QVERIFY(!opened && !w->results().empty() && w->results()[0].error.empty());
        // What is done just as the paths are ready starts a new calculation, and that one is waited for too.
        for (const int passes : {0, 1}) {
            int left = passes;
            QTimer late;
            connect(&late, &QTimer::timeout, this, [&] { if (w->results().empty() && left-- == 0) { late.stop(); doc.undo(); } });
            doc.edit("off", [](State& s) { s.operations.clear(); });
            late.start(0);
            w->waitForPaths();
            if (late.isActive()) { late.stop(); doc.undo(); w->waitForPaths(); }
            QCOMPARE(w->results().size(), 1u);
        }

        p->patience = 200; // a fast computer shows it too
        // A domed bar, milled all over in fine steps: twice, so that there are two operations.
        doc.edit("part", [&](State& s) {
            s = State();
            s.setup.stockDiameter = 50; s.setup.partLength = 30; s.setup.faceAllowance = 0.2;
            Tool ball; ball.number = ball.tile = 42; ball.kind = ToolKind::Mill; ball.setMillForm(MillForm::Ball); ball.diameter = 10; ball.name = "D10 BALL"; ball.fitMill(); ball.fitHolder();
            s.tools = {ball};
            const TopoDS_Shape round = BRepPrimAPI_MakeCylinder(gp_Ax2({0, 0, -30}, gp_Dir(0, 0, 1)), 25, 30).Shape();
            s.addBody("Domed bar", BRepAlgoAPI_Common(round, BRepPrimAPI_MakeSphere(gp_Pnt(0, 0, -50), 50).Shape()).Shape());
        });
        w->viewer()->clearSelection();
        w->viewer()->fitAll();
        w->placeProcess(Process::Mill3D, 1);
        w->processPalette()->findChild<QDoubleSpinBox*>("sideStep")->setValue(1);
        w->processPalette()->findChild<QDoubleSpinBox*>("depthOfCut")->setValue(1);
        w->processPalette()->close();
        QVERIFY(w->doIt() && w->doIt());
        QCOMPARE(doc.state().operations.size(), 2u);
        QTRY_VERIFY_WITH_TIMEOUT(p->isVisible(), 20000);
        QTRY_VERIFY_WITH_TIMEOUT(says("D10 BALL") && says(MainWindow::tr("Operation %1 of %2").arg(1).arg(2)), 20000);
        seen = before = back = 0; // the second Do It has begun it again
        const QRect all(w->viewer()->mapToGlobal(QPoint()), w->viewer()->size());
        QVERIFY(all.contains(p->geometry()) && std::abs(p->geometry().center().x() - all.center().x()) < 3);
        QTRY_VERIFY_WITH_TIMEOUT(bar->value() > 20, 60000);
        QVERIFY(w->totalText().contains("%"));
        shot("fremdrift");
        w->waitForPaths();
        QVERIFY(!p->isVisible() && !w->totalText().contains("%"));
        QVERIFY2(seen > 4 && back == 0, qPrintable(QString("%1 %2").arg(seen).arg(back)));
        QCOMPARE(w->results().size(), 2u);
        for (const OperationResult& r : w->results()) QVERIFY2(r.error.empty(), r.error.c_str());

        // Something is changed on the way: what is no longer wanted stops, and the answer is for how it is now.
        QElapsedTimer t;
        t.start();
        w->calculateAgain();
        w->waitForPaths();
        const auto whole = t.restart();
        w->calculateAgain();
        QTest::qWait(static_cast<int>(whole / 2));
        QVERIFY(p->isVisible());
        doc.edit("off", [](State& s) { s.operations.clear(); });
        w->waitForPaths();
        QVERIFY2(t.elapsed() < whole * 8 / 10, qPrintable(QString("%1 of %2 ms").arg(t.elapsed()).arg(whole)));
        QVERIFY(w->results().empty() && !p->isVisible());
        // Changed and changed back again.
        doc.undo();
        QTest::qWait(300);
        doc.edit("off", [](State& s) { s.operations.clear(); });
        doc.undo();
        QTRY_VERIFY_WITH_TIMEOUT(p->isVisible(), 20000);
        // Closed, it stays away until the work is done.
        p->close();
        QTest::qWait(500);
        QVERIFY(!p->isVisible());
        w->waitForPaths();
        QCOMPARE(w->results().size(), 2u);
        QVERIFY(w->results()[1].error.empty() && !w->results()[1].path.stations.empty());
        p->patience = 400;
    }
    // The outline of a detailed model is found while the window is drawn and tells about it.
    void progressOfReading() {
        auto* p = w->findChild<ProgressWindow*>();
        doc.edit("gear", [](State& s) { // 40 teeth
            BRepBuilderAPI_MakePolygon round;
            for (int i = 0; i < 160; ++i) { const double a = i * std::numbers::pi / 80, r = i % 4 < 2 ? 40 : 37; round.Add(gp_Pnt(r * std::cos(a), r * std::sin(a), 0)); }
            round.Close();
            s.addBody("Gear", BRepPrimAPI_MakePrism(BRepBuilderAPI_MakeFace(round.Wire()).Face(), gp_Vec(0, 0, -20)).Shape());
        });
        w->viewer()->fitAll();
        w->viewer()->selectBodies({doc.state().bodies.back().uid});
        w->calculateAgain();
        p->close(); // only for the calculation
        p->patience = 50; // a fast computer reads it before anyone would wonder
        bool opened = false;
        int most = 0;
        QTimer look;
        connect(&look, &QTimer::timeout, this, [&] {
            if (!p->isVisible()) return;
            most = std::max(most, p->findChild<QProgressBar*>()->value());
            if (!opened && most > 20) { opened = true; shot("fremdrift_modell"); }
        });
        look.start(20);
        QVERIFY(w->usePart());
        p->patience = 400;
        QVERIFY(!p->isVisible());
        QVERIFY2(opened, qPrintable(QString::number(most)));
        QCOMPARE(bounds(doc.state().part)->xMax, 40.0);
    }
    void surfaceMilling() {
        // A bar with a domed front, and a hollow along the side at C90.
        doc.edit("part", [&](State& s) {
            s.setup.stockDiameter = 60; s.setup.partLength = 50; s.setup.faceAllowance = 0.2;
            Tool end; end.number = end.tile = 41; end.kind = ToolKind::Mill; end.setMillForm(MillForm::End); end.diameter = 12; end.name = "D12 END"; end.fitMill(); end.fitHolder();
            Tool ball = end; ball.number = ball.tile = 42; ball.setMillForm(MillForm::Ball); ball.diameter = 10; ball.name = "D10 BALL"; ball.fitMill(); ball.fitHolder();
            s.tools.push_back(end); s.tools.push_back(ball);
            const TopoDS_Shape bar = BRepPrimAPI_MakeCylinder(gp_Ax2({0, 0, -50}, gp_Dir(0, 0, 1)), 30, 50).Shape();
            const TopoDS_Shape domed = BRepAlgoAPI_Common(bar, BRepPrimAPI_MakeSphere(gp_Pnt(0, 0, -200), 200).Shape()).Shape();
            s.addBody("Domed bar", BRepAlgoAPI_Cut(domed, BRepPrimAPI_MakeCylinder(gp_Ax2({0, 46, -80}, gp_Dir(0, 0, 1)), 18, 100).Shape()).Shape());
        });
        const Uid body = doc.state().bodies.back().uid;
        auto* v = w->viewer();
        v->setView(gp_Dir(0.3, 1, 0.8), gp_Dir(1, 0, 0));
        v->fitAll();
        w->placeProcess(Process::Mill3D, 1); // a ball nose is the first choice
        QWidget* form = w->processPalette();
        const auto box = [&](const char* n) { return form->findChild<QDoubleSpinBox*>(n); };
        const auto list = [&](const char* n) { return form->findChild<QComboBox*>(n); };
        QCOMPARE(doc.state().processes[0].op.toolId, static_cast<int>(doc.state().tools.size()) - 1);
        // The stepover and the height of the ridges follow each other.
        QCOMPARE(box("sideStep")->value(), 0.63);
        QVERIFY(std::abs(box("ridge")->value() - 0.01) < 2e-4);
        box("ridge")->setValue(0.05);
        QVERIFY(std::abs(box("sideStep")->value() - 1.41) < 0.01 && std::abs(box("depthOfCut")->value() - 1.41) < 0.01);
        box("sideStep")->setValue(1.5);
        QVERIFY(std::abs(box("ridge")->value() - 0.0566) < 2e-4);
        shot("fres3d_flater");
        list("surfaceWork")->setCurrentIndex(1);
        QVERIFY(box("depthOfCut")->isHidden() && box("steep")->isHidden() && !box("sideStep")->isHidden());
        list("surfaceWork")->setCurrentIndex(0);
        form->findChild<QTabWidget*>("millTabs")->setCurrentIndex(1);
        QVERIFY(box("top")->isHidden() && box("aimAngle")->isHidden());
        shot("fres3d_grenser");
        form->findChild<QTabWidget*>("millTabs")->setCurrentIndex(0);
        w->processPalette()->close();
        const auto fine = [&] { w->waitForPaths(); const OperationResult& r = w->results().back(); return QString::fromStdString(r.error + (r.problems.empty() ? "" : r.problems[0])); };

        // The hollow is only seen from the side, so the tool comes from there.
        const auto pick = [&](const gp_Pnt& p) { v->setPickMode(PickMode::Faces); QTest::qWait(200); QTest::mouseClick(v, Qt::LeftButton, Qt::NoModifier, v->onScreen(p)); };
        pick(gp_Pnt(0, 28, -25));
        QCOMPARE(v->selection().shapes.size(), 1u);
        QVERIFY(w->doIt());
        QCOMPARE(fine(), QString());
        const Operation hollow = doc.state().operations.back();
        QCOMPARE(hollow.model, body);
        QCOMPARE(hollow.mill.faces.size(), 1u);
        QCOMPARE(hollow.mill.plane, MillPlane::Around);
        QVERIFY(std::abs(hollow.mill.shapeAngle - 90) < 1e-6);
        const auto gone = [&](std::size_t k) { const OperationResult& r = w->results()[k]; return r.solidBefore->volume() - r.solidAfter->volume(); };
        // What the circle of 18 takes out of the one of 30: 17.745 mm² along 50 mm, and a little into the bar behind it.
        QVERIFY2(gone(0) > 17.745 * 50 && gone(0) < 17.745 * 54, qPrintable(QString::number(gone(0))));
        v->clearSelection();
        shot("fres3d_side");
        w->setPlayback(w->playbackLength() * 6 / 10);
        shot("fres3d_underveis");
        w->simPalette()->close();

        // It comes back with its face, and a Redo without a new selection gives the same.
        w->openOperation(1);
        QVERIFY(form->findChild<QLabel*>("millSays")->text().contains("1"));
        QCOMPARE(list("aim")->currentIndex(), 0);
        QCOMPARE(v->selection().shapes.size(), 1u);
        QVERIFY(w->doIt(true));
        QCOMPARE(fine(), QString());
        Operation again = doc.state().operations[0];
        again.link = hollow.link;
        QVERIFY(doc.state().operations.size() == 1 && again == hollow);

        w->processPalette()->close();
        // The dome from the front, kept inside a shape that is drawn there.
        doc.edit("border", [](State& s) {
            s.activePlane = 1;
            Profile p;
            const std::array<Point, 5> c{{{-20, -20}, {20, -20}, {20, 10}, {-20, 10}, {-20, -20}}};
            for (std::size_t i = 1; i < c.size(); ++i) p.push_back({c[i - 1], c[i], {}, false});
            s.pen().shape(p);
        });
        v->select(doc.state().sketch.connected(1).features);
        QVERIFY(w->doIt());
        QCOMPARE(fine(), QString());
        const Operation dome = doc.state().operations.back();
        QCOMPARE(dome.model, body); // the only one there is
        QVERIFY(dome.mill.faces.empty() && dome.mill.shapes.size() == 1);
        QCOMPARE(dome.mill.plane, MillPlane::Front);
        w->openOperation(2);
        QVERIFY(!v->selection().geometry.empty() && v->selection().bodies == std::vector<Uid>{body});
        QVERIFY(w->doIt(true));
        QCOMPARE(fine(), QString());
        again = doc.state().operations.back();
        again.link = dome.link;
        QVERIFY(again == dome);
        w->processPalette()->close();
        for (const MillMove& m : w->results()[1].path.stations[0].moves) QVERIFY(std::abs(m.to.x) < 15.01 && m.to.y > -15.01 && m.to.y < 5.01);
        v->clearSelection();
        shot("fres3d_ramme");
        w->setPlayback(w->playbackLength());
        shot("fres3d_ferdig");
        w->simPalette()->close();

        const auto operations = doc.state().operations;
        const QString file = dir.filePath("surface.ncam");
        QCOMPARE(doc.save(file), QString());
        QCOMPARE(doc.load(file), QString());
        QCOMPARE(doc.state().operations, operations);
        w->waitForPaths();
        QVERIFY(w->results()[0].error.empty() && w->results()[1].error.empty());
        // Without the model there is nothing to follow.
        doc.edit("remove", [&](State& s) { s.removeBody(body); });
        w->waitForPaths();
        QVERIFY(QString::fromStdString(w->results()[0].error).startsWith("The model of this operation is gone"));

        // A bowl with a knob in the front: levels on the steep sides, and rings on the rest.
        doc.edit("bowl", [&](State& s) {
            s.operations.clear(); s.processes.clear(); s.sketch = {};
            s.activePlane = 0;
            s.setup.stockDiameter = 60; s.setup.faceAllowance = 0; s.setup.partLength = 50;
            const TopoDS_Shape bar = BRepPrimAPI_MakeCylinder(gp_Ax2({0, 0, -50}, gp_Dir(0, 0, 1)), 30, 50).Shape();
            const TopoDS_Shape open = BRepAlgoAPI_Cut(bar, BRepPrimAPI_MakeSphere(gp_Pnt(0, 0, 9), 26).Shape()).Shape();
            s.addBody("Bowl", BRepAlgoAPI_Fuse(open, BRepPrimAPI_MakeSphere(gp_Pnt(0, 0, -17), 9).Shape()).Shape());
        });
        v->setView(gp_Dir(0.75, 0.35, 1), gp_Dir(1, 0, 0));
        v->fitAll();
        w->placeProcess(Process::Mill3D, 1);
        list("way")->setCurrentIndex(1);
        box("ridge")->setValue(0.04);
        w->processPalette()->close();
        v->clearSelection();
        QVERIFY(w->doIt()); // nothing is selected, and there is only one model
        w->waitForPaths();
        const OperationResult& bowl = w->results()[0];
        QVERIFY2(bowl.error.empty(), bowl.error.c_str());
        QVERIFY(fine().startsWith("The stock stands more than half the radius")); // out of the solid
        // The same bowl roughed in the lathe, with 0.3 mm left on it.
        doc.edit("stock", [&](State& s) {
            const TopoDS_Shape bar = BRepPrimAPI_MakeCylinder(gp_Ax2({0, 0, -50}, gp_Dir(0, 0, 1)), 30, 50).Shape();
            const TopoDS_Shape open = BRepAlgoAPI_Cut(bar, BRepPrimAPI_MakeSphere(gp_Pnt(0, 0, 9), 25.7).Shape()).Shape();
            s.addBody("Roughed", BRepAlgoAPI_Fuse(open, BRepPrimAPI_MakeSphere(gp_Pnt(0, 0, -17), 9.3).Shape()).Shape());
            s.bodies.back().visible = false;
            s.stockFrom = Source::Model; s.stockId = s.bodies.back().uid;
            QCOMPARE(s.refreshStock(), std::string());
        });
        w->waitForPaths();
        QVERIFY2(w->results()[0].error.empty(), w->results()[0].error.c_str());
        QCOMPARE(fine(), QString());
        v->clearSelection();
        shot("fres3d_skaal");
        w->setPlayback(w->playbackLength());
        shot("fres3d_skaal_ferdig");
        w->simPalette()->close();
    }
    void tiltedMilling() {
        // A bar with a flat across the corner of the front, 40 degrees over, and a hole straight into the flat.
        const double tilt = 40, a = tilt * std::numbers::pi / 180;
        const gp_Dir up(std::sin(a), 0, std::cos(a));
        const double top = 40 * std::sin(a);
        const gp_Pnt on = gp_Pnt(up.X() * (top - 9), 0, up.Z() * (top - 9)).Translated(gp_Vec(std::cos(a), 0, -std::sin(a)) * 30);
        doc.edit("part", [&](State& s) {
            s.tools = testTools();
            Tool end; end.number = end.tile = 41; end.kind = ToolKind::Mill; end.setMillForm(MillForm::End); end.diameter = 12; end.name = "D12 END"; end.fitMill(); end.fitHolder();
            Tool drill; drill.number = drill.tile = 42; drill.kind = ToolKind::Drill; drill.diameter = 8; drill.edgeLength = 60; drill.name = "D8 DRILL"; drill.fitHolder();
            s.tools.push_back(end); s.tools.push_back(drill);
            s.setup.stockDiameter = 80; s.setup.partLength = 80; s.setup.faceAllowance = 0;
            const TopoDS_Shape bar = BRepPrimAPI_MakeCylinder(gp_Ax2({0, 0, -80}, gp_Dir(0, 0, 1)), 40, 80).Shape();
            const gp_Pnt corner = gp_Pnt(up.X() * (top - 9), 0, up.Z() * (top - 9)).Translated(gp_Vec(0, -100, 0)).Translated(gp_Vec(std::cos(a), 0, -std::sin(a)) * -100);
            const TopoDS_Shape flat = BRepAlgoAPI_Cut(bar, BRepPrimAPI_MakeBox(gp_Ax2(corner, up, gp_Dir(std::cos(a), 0, -std::sin(a))), 200, 200, 50).Shape()).Shape();
            s.addBody("Tilted", BRepAlgoAPI_Cut(flat, BRepPrimAPI_MakeCylinder(gp_Ax2(on.Translated(gp_Vec(up) * -15), up), 4, 30).Shape()).Shape());
        });
        w->placeProcess(Process::MillRough, 1, 41);
        QWidget* form = w->processPalette();
        form->findChild<QComboBox*>("area")->setCurrentIndex(2);
        w->processPalette()->close();
        auto* v = w->viewer();
        v->setPickMode(PickMode::Faces);
        v->setView(gp_Dir(1, -0.4, 1), gp_Dir(1, 0, -1));
        v->fitAll();
        QTest::qWait(200);
        const gp_Pnt beside = on.Translated(gp_Vec(0, 12, 0));
        QTest::mouseClick(v, Qt::LeftButton, Qt::NoModifier, v->onScreen(beside));
        QCOMPARE(v->selection().shapes.size(), 1u);
        QVERIFY(w->doIt());
        w->waitForPaths();
        const Operation flat = doc.state().operations.back();
        QCOMPARE(flat.mill.plane, MillPlane::Tilted);
        QVERIFY(std::abs(flat.mill.tilt - tilt) < 1e-4 && std::abs(flat.mill.shapeHeight - (top - 9)) < 1e-4);
        // The highest place of the stock over the flat is the corner of the front.
        QVERIFY2(std::abs(flat.depth - 9) < 0.02, qPrintable(QString::number(flat.depth)));
        const auto fine = [&] { const OperationResult& r = w->results().back(); return QString::fromStdString(r.error + (r.problems.empty() ? "" : r.problems[0])); };
        QCOMPARE(fine(), QString());
        shot("skraa_flate");
        // Another face on the same model is the next operation under way.
        const auto says = [&](int tile) { const Tile* t = w->operationList()->tile(tile); return t && t->detail == nb.translate("MainWindow", "Changed, press Redo"); };
        const auto face = v->selection().shapes;
        const Uid part = doc.state().bodies[0].uid;
        doc.edit("feed", [](State& s) { s.processes[0].op.mill.feed += 1; });
        QVERIFY(says(flat.tile));
        int other = 0;
        while (cad::facesOf(doc.state().bodies[0].shape, {other})[0].IsSame(face[0])) ++other;
        v->choose({Target{part, cad::facesOf(doc.state().bodies[0].shape, {other})}}, Choose::Replace);
        QVERIFY(!says(flat.tile));
        v->choose({Target{part, face}}, Choose::Replace);
        QVERIFY(says(flat.tile));
        // The hole is found in the model, with its angle and its place in the plane.
        doc.edit("next", [](State& s) { s.processes.clear(); });
        v->clearSelection();
        w->placeProcess(Process::Holes, 1, 42);
        form = w->processPalette();
        v->selectBodies({doc.state().bodies[0].uid});
        form->findChild<QPushButton*>("pickHoles")->click();
        QCOMPARE(form->findChild<QComboBox*>("plane")->currentIndex(), 2);
        QCOMPARE(form->findChild<QDoubleSpinBox*>("tilt")->value(), tilt);
        QVERIFY(!form->findChild<QDoubleSpinBox*>("tilt")->isHidden());
        shot("skraa_hull");
        w->processPalette()->close();
        v->clearSelection();
        QVERIFY(w->doIt());
        w->waitForPaths();
        const Operation hole = doc.state().operations.back();
        QCOMPARE(hole.mill.holes.size(), 1u);
        QVERIFY(std::abs(hole.mill.holes[0].x - 30) < 1e-3 && std::abs(hole.mill.holes[0].y) < 1e-3 && std::abs(hole.mill.top - (top - 9)) < 1e-3);
        QCOMPARE(fine(), QString());
        // The places are in the process, so it is the same operation whatever is selected in the meantime.
        w->openOperation(hole.tile);
        w->processPalette()->close();
        v->selectBodies({part});
        QVERIFY(!says(hole.tile));
        doc.edit("depth", [](State& s) { s.processes[0].op.depth += 1; });
        QVERIFY(says(hole.tile));
        doc.undo();
        QVERIFY(!says(hole.tile));
        w->setPlayback(w->playbackLength() * 6 / 10);
        shot("skraa_underveis");
        w->setPlayback(w->playbackLength());
        shot("skraa_ferdig");
        w->simPalette()->close();
        const auto operations = doc.state().operations;
        const QString file = dir.filePath("tilted.ncam");
        QCOMPARE(doc.save(file), QString());
        QCOMPARE(doc.load(file), QString());
        QCOMPARE(doc.state().operations, operations);
    }
    void turningMilling() {
        // A bar with a pocket that follows the cylinder: 60 degrees of it, 5 mm deep.
        doc.edit("part", [&](State& s) {
            s.tools = testTools();
            Tool end; end.number = end.tile = 41; end.kind = ToolKind::Mill; end.setMillForm(MillForm::End); end.diameter = 10; end.name = "D10 END"; end.fitMill(); end.fitHolder();
            s.tools.push_back(end);
            s.setup.stockDiameter = 80; s.setup.partLength = 80; s.setup.faceAllowance = 0;
            const TopoDS_Shape bar = BRepPrimAPI_MakeCylinder(gp_Ax2({0, 0, -80}, gp_Dir(0, 0, 1)), 40, 80).Shape();
            const gp_Ax2 at({0, 0, -50}, gp_Dir(0, 0, 1), gp_Dir(1, 0, 0));
            const TopoDS_Shape piece = BRepAlgoAPI_Cut(BRepPrimAPI_MakeCylinder(at, 60, 30, std::numbers::pi / 3).Shape(), BRepPrimAPI_MakeCylinder(at, 35, 30).Shape()).Shape();
            s.addBody("Curved pocket", BRepAlgoAPI_Cut(bar, piece).Shape());
        });
        w->placeProcess(Process::MillRough, 1, 41);
        w->processPalette()->close();
        auto* v = w->viewer();
        v->setPickMode(PickMode::Faces);
        const double a = std::numbers::pi / 6;
        v->setView(gp_Dir(std::cos(a), std::sin(a), 0.4), gp_Dir(0, 0, 1));
        v->fitAll();
        QTest::qWait(200);
        QTest::mouseClick(v, Qt::LeftButton, Qt::NoModifier, v->onScreen(gp_Pnt(35 * std::cos(a), 35 * std::sin(a), -35)));
        QCOMPARE(v->selection().shapes.size(), 1u);
        QVERIFY(w->doIt());
        w->waitForPaths();
        const auto fine = [&] { const OperationResult& r = w->results().back(); return QString::fromStdString(r.error + (r.problems.empty() ? "" : r.problems[0])); };
        QCOMPARE(fine(), QString());
        const Operation pocket = doc.state().operations.back();
        QVERIFY(pocket.mill.turning && pocket.mill.onCylinder);
        QCOMPARE(pocket.mill.plane, MillPlane::Around);
        QVERIFY(std::abs(pocket.mill.shapeAngle - 30) < 1e-3 && std::abs(pocket.mill.rolled - 35) < 1e-3 && std::abs(pocket.depth - 5) < 0.01);
        QVERIFY(pocket.mill.open.empty());
        const auto b = bounds({toPolyline(pocket.mill.shapes[0], 0.01)});
        QVERIFY(std::abs(b->zMin - 20) < 1e-3 && std::abs(b->zMax - 50) < 1e-3 && std::abs(b->xMax - 35 * a) < 1e-3 && std::abs(b->xMin + 35 * a) < 1e-3);
        shot("caksen_lomme");
        v->clearSelection();
        w->setPlayback(w->playbackLength() * 6 / 10);
        shot("caksen_underveis");
        w->setPlayback(w->playbackLength());
        shot("caksen_ferdig");
        w->simPalette()->close();
        // The same as in the model: what is left over is only the corners and the ridges.
        const auto& r = w->results().back();
        const double gone = r.solidBefore->volume() - r.solidAfter->volume(), model = std::numbers::pi / 6 * (40 * 40 - 35 * 35) * 30;
        QVERIFY2(gone > 0.96 * model && gone < 1.005 * model, qPrintable(QString("%1 %2").arg(gone).arg(model)));

        // A square in the front with the C axis turning, and a groove drawn flat that goes around the bar.
        doc.edit("next", [](State& s) {
            s.processes.clear();
            s.activePlane = 1;
            const std::array<Point, 5> c{{{25, -25}, {25, 25}, {-25, 25}, {-25, -25}, {25, -25}}};
            Profile p;
            for (std::size_t i = 1; i < c.size(); ++i) p.push_back({c[i - 1], c[i], {}, false});
            s.pen().shape(p);
        });
        w->placeProcess(Process::MillContour, 1, 41);
        QWidget* form = w->processPalette();
        form->findChild<QTabWidget*>("millTabs")->setCurrentIndex(3);
        auto* turns = form->findChild<QComboBox*>("cAxis");
        QVERIFY(turns && !turns->isHidden());
        QCOMPARE(turns->currentIndex(), 0);
        turns->setCurrentIndex(1);
        shot("caksen_valg");
        form->findChild<QDoubleSpinBox*>("millDepth")->setValue(4);
        form->findChild<QCheckBox*>("compensation")->setChecked(true);
        w->processPalette()->close();
        v->setPickMode(PickMode::Bodies);
        v->select(doc.state().sketch.connected(1).features);
        QVERIFY(w->doIt());
        w->waitForPaths();
        QCOMPARE(fine(), QString());
        QVERIFY(w->results().back().path.polar);
        v->clearSelection();
        shot("caksen_front");

        doc.edit("groove", [](State& s) {
            s.processes.clear();
            Cs side; side.name = "Side"; side.origin = gp_Pnt(40, 0, 0); side.h = gp_Dir(0, 0, 1); side.v = gp_Dir(0, -1, 0);
            s.planes.push_back(side);
            s.activePlane = static_cast<int>(s.planes.size()) - 1;
            s.pen().shape({{{-60, 0}, {-75, 251.3274}, {}, false}}); // all the way round
        });
        int line = 0;
        for (const Element& e : doc.state().sketch.items) if (e.feature()) line = e.id;
        w->placeProcess(Process::MillContour, 1, 41);
        form = w->processPalette();
        form->findChild<QComboBox*>("cAxis")->setCurrentIndex(1);
        form->findChild<QComboBox*>("millSide")->setCurrentIndex(1);
        form->findChild<QDoubleSpinBox*>("millDepth")->setValue(3);
        w->processPalette()->close();
        v->select({line});
        QVERIFY(w->doIt());
        w->waitForPaths();
        QCOMPARE(fine(), QString());
        QVERIFY(std::abs(w->results().back().path.rolled - 40) < 1e-6);
        v->clearSelection();
        w->setPlayback(w->playbackLength());
        shot("caksen_spor");
        w->simPalette()->close();
        const auto operations = doc.state().operations;
        const QString file = dir.filePath("turning.ncam");
        QCOMPARE(doc.save(file), QString());
        QCOMPARE(doc.load(file), QString());
        QCOMPARE(doc.state().operations, operations);
    }
    void roughMilling() {
        // A pocket with an island drawn on the front, and a part with an open pocket in the side.
        doc.edit("part", [&](State& s) {
            s.setup.stockDiameter = 100; s.setup.partLength = 60;
            s.activePlane = 1;
            const auto box = [&](double x0, double y0, double x1, double y1) { Profile p; const std::array<Point, 5> c{{{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}, {x0, y0}}}; for (std::size_t i = 1; i < c.size(); ++i) p.push_back({c[i - 1], c[i], {}, false}); s.pen().shape(p); };
            box(-30, -24, 30, 24);
            box(-6, -5, 8, 7);
            Tool end; end.number = end.tile = 41; end.kind = ToolKind::Mill; end.setMillForm(MillForm::End); end.diameter = 10; end.name = "D10 END"; end.fitMill(); end.fitHolder();
            Tool face = end; face.number = face.tile = 42; face.setMillForm(MillForm::Face); face.diameter = 50; face.name = "D50 FACE"; face.fitMill(); face.fitHolder();
            s.tools.push_back(end); s.tools.push_back(face);
        });
        // The whole front first, and nothing has to be selected for that.
        w->placeProcess(Process::MillRough, 1, 42);
        QWidget* form = w->processPalette();
        const auto box = [&](const char* n) { return form->findChild<QDoubleSpinBox*>(n); };
        const auto list = [&](const char* n) { return form->findChild<QComboBox*>(n); };
        QCOMPARE(list("area")->currentIndex(), 2);
        shot("fresegrov_plan");
        w->processPalette()->close();
        QVERIFY(w->doIt());
        w->waitForPaths();
        QVERIFY2(w->results()[0].error.empty(), w->results()[0].error.c_str());
        QVERIFY(std::abs(doc.state().operations[0].depth - doc.state().setup.faceAllowance) < 1e-6);
        // Then the pocket, with everything in one operation.
        doc.edit("next", [](State& s) { s.processes.clear(); });
        w->placeProcess(Process::MillRough, 1, 41);
        form = w->processPalette();
        box("millDepth")->setValue(12);
        box("depthOfCut")->setValue(6);
        box("wallStock")->setValue(0.3);
        box("startAbove")->setValue(1);
        QVERIFY(form->findChild<QLabel*>("millSays")->text().startsWith("3 ")); // 13 mm in all
        shot("fresegrov_omraade");
        form->findChild<QTabWidget*>("millTabs")->setCurrentIndex(1);
        for (const char* n : {"leadIn", "leadOut"}) {
            auto* on = form->findChild<QCheckBox*>(n);
            QVERIFY(on && !on->isChecked() && !box((QByteArray(n) + "Radius").constData())->isEnabled());
            on->setChecked(true);
            box((QByteArray(n) + "Radius").constData())->setValue(3);
        }
        shot("fresegrov_kutt");
        w->processPalette()->close();
        auto* v = w->viewer();
        v->setView(gp_Dir(0.6, -0.5, 1), gp_Dir(1, 0, 0));
        v->fitAll();
        std::vector<int> both = doc.state().sketch.connected(1).features;
        for (const Element& e : doc.state().sketch.items) if (e.feature() && std::ranges::find(both, e.id) == both.end()) both.push_back(e.id);
        v->select(both);
        QVERIFY(w->doIt());
        w->waitForPaths();
        QCOMPARE(w->results().size(), 2u);
        QVERIFY2(w->results()[1].error.empty(), w->results()[1].error.c_str());
        QVERIFY2(w->results()[1].problems.empty(), w->results()[1].problems.empty() ? "" : w->results()[1].problems[0].c_str());
        QCOMPARE(doc.state().operations[1].mill.shapes.size(), 2u);
        QCOMPARE(doc.state().operations[1].mill.above, 1.0);
        QCOMPARE(doc.state().operations[1].entry, (Lead{true, 3, 90, 1}));
        QCOMPARE(doc.state().operations[1].exit, (Lead{true, 3, 90, 1}));
        v->clearSelection();
        w->setPlayback(w->playbackLength());
        shot("fresegrov_ferdig");
        w->simPalette()->close();
        // A side that is drawn as air is open.
        doc.edit("air", [&](State& s) { s.sketch.find(both[0])->air = true; });
        QCOMPARE(doc.state().operations[1].mill.open.size(), 1u);
        const auto operations = doc.state().operations;
        const QString file = dir.filePath("rough.ncam");
        QCOMPARE(doc.save(file), QString());
        QCOMPARE(doc.load(file), QString());
        QCOMPARE(doc.state().operations, operations);

        doc.reset();
        doc.edit("model", [&](State& s) {
            s.tools = testTools();
            Tool end; end.number = end.tile = 41; end.kind = ToolKind::Mill; end.setMillForm(MillForm::End); end.diameter = 8; end.name = "D8 END"; end.fitMill(); end.fitHolder();
            s.tools.push_back(end);
            s.setup.stockDiameter = 80; s.setup.partLength = 60;
            const TopoDS_Shape bar = BRepPrimAPI_MakeCylinder(gp_Ax2({0, 0, -60}, gp_Dir(0, 0, 1)), 40, 60).Shape();
            s.addBody("Pocket", BRepAlgoAPI_Cut(bar, BRepPrimAPI_MakeBox(gp_Pnt(30, -12, -35), gp_Pnt(50, 12, 5)).Shape()).Shape());
        });
        w->placeProcess(Process::MillRough, 1, 41);
        w->processPalette()->close();
        v->setPickMode(PickMode::Faces);
        v->setView(gp_Dir(1, 0.2, 0.3), gp_Dir(0, 0, 1));
        v->fitAll();
        QTest::qWait(200);
        QTest::mouseClick(v, Qt::LeftButton, Qt::NoModifier, v->onScreen(gp_Pnt(30, 0, -20)));
        QCOMPARE(v->selection().shapes.size(), 1u);
        QVERIFY(w->doIt());
        w->waitForPaths();
        // The depth comes from the model, and the side towards the front has no wall.
        const Operation o = doc.state().operations.back();
        QCOMPARE(o.mill.plane, MillPlane::Around);
        QVERIFY(std::abs(o.mill.top - 40) < 1e-6 && std::abs(o.depth - 10) < 1e-6);
        QCOMPARE(o.mill.open.size(), 1u);
        QVERIFY(std::abs(o.mill.open[0].a.z) < 1e-6 && std::abs(o.mill.open[0].b.z) < 1e-6);
        QVERIFY2(w->results().back().error.empty(), w->results().back().error.c_str());
        QVERIFY2(w->results().back().problems.empty(), w->results().back().problems.empty() ? "" : w->results().back().problems[0].c_str());
        v->clearSelection();
        w->setPlayback(w->playbackLength());
        shot("fresegrov_modell");
        for (const auto& m : w->results().back().path.stations[0].moves) QVERIFY(m.kind != MoveKind::Arc); // in from the open side, not in a spiral
        w->simPalette()->close();
        w->clearProcesses();
        w->openOperation(1);
        QVERIFY(w->doIt(true));
        QCOMPARE(doc.state().operations.back().mill, o.mill);
        w->processPalette()->close();
        w->clearProcesses();
    }
    // Part of a closed shape is milled when the end marker is taken away from the start, whatever way the cut runs.
    void partOfAClosedShapeToMill() {
        doc.edit("part", [&](State& s) {
            s.setup.stockDiameter = 80; s.setup.partLength = 60;
            s.activePlane = 1;
            s.pen().shape({{{-20, -15}, {20, -15}, {}, false}, {{20, -15}, {20, 15}, {}, false}, {{20, 15}, {-20, 15}, {}, false}, {{-20, 15}, {-20, -15}, {}, false}});
            Tool end; end.number = end.tile = 41; end.kind = ToolKind::Mill; end.setMillForm(MillForm::End); end.diameter = 10; end.name = "D10 END"; end.fitMill(); end.fitHolder();
            s.tools.push_back(end);
        });
        w->placeProcess(Process::MillContour, 1, 41);
        w->commitForms();
        w->processPalette()->close();
        auto* v = w->viewer();
        for (const bool climb : {true, false}) for (const int how : {0, 1, 2}) {
            doc.edit("part of it", [&](State& s) { s.operations.clear(); s.processes[0].op.mill.climb = climb; });
            v->lookAt(doc.state().planes[1]);
            v->fitAll();
            v->select(doc.state().sketch.connected(1).features);
            w->resetMarkers();
            QTest::qWait(50);
            QVERIFY(w->markers() && distance(w->markers()->a, w->markers()->b) < 1e-9);
            const Point from = w->markers()->a, to{20, 0};
            if (how == 0) w->placeMarker(w->markerAtEnd(true), to);
            else if (how == 1) QCOMPARE(w->moveMarker(w->markerAtEnd(true), -5), QString());
            else {
                const QPoint ring = v->markerHandle(true, MarkerGrip::Circle);
                QVERIFY((ring - v->markerHandle(false, MarkerGrip::Circle)).manhattanLength() > 20); // it is not under the white one
                shot("fresekontur_hel");
                const QPoint by = (*v->otherArrow() - v->markerHandle(false, MarkerGrip::Circle)) / 2; // back along the cut
                QTest::mousePress(v, Qt::LeftButton, {}, ring);
                QTest::mouseMove(v, ring - by);
                QTest::mouseRelease(v, Qt::LeftButton, {}, ring - by); // on past the start it is still all the way round
                QTest::qWait(50);
                const Markers whole = *w->markers();
                QVERIFY2(distance(whole.a, from) < 1e-6 && distance(whole.b, from) < 1e-6 && whole.beyondA == 0 && whole.beyondB == 0, qPrintable(QString("%1: %2 %3 %4 - %5 %6 %7").arg(climb).arg(whole.a.z).arg(whole.a.x).arg(whole.beyondA).arg(whole.b.z).arg(whole.b.x).arg(whole.beyondB)));
                QTest::mousePress(v, Qt::LeftButton, {}, ring);
                QTest::mouseMove(v, ring + by / 2);
                QTest::mouseMove(v, ring + by);
                QTest::mouseRelease(v, Qt::LeftButton, {}, ring + by);
                QTest::qWait(50);
            }
            const Markers m = *w->markers();
            QVERIFY2(distance(m.a, m.b) > 1, qPrintable(QString::number(how)));
            QVERIFY(distance(w->markerAtEnd(false) ? m.b : m.a, from) < 1e-6); // the start stays
            if (how == 0) QVERIFY(distance(w->markerAtEnd(true) ? m.b : m.a, to) < 1e-6);
            if (how == 2) shot("fresekontur_del");
            QVERIFY(w->doIt());
            w->waitForPaths();
            QVERIFY(!isClosed(doc.state().operations[0].line));
        }
    }
    void contourOnAPocketFloor() {
        // A pocket with an island in it and a small hole in its floor. The side and the height are what they are in a new process.
        doc.edit("part", [&](State& s) {
            s.setup.stockDiameter = 120; s.setup.partLength = 60;
            Tool end; end.number = end.tile = 41; end.kind = ToolKind::Mill; end.setMillForm(MillForm::End); end.diameter = 10; end.name = "D10 END"; end.fitMill(); end.fitHolder();
            s.tools.push_back(end);
            const auto round = [](double x, double r, double z0, double z1) { return BRepPrimAPI_MakeCylinder(gp_Ax2({x, 0, z0}, gp_Dir(0, 0, 1)), r, z1 - z0).Shape(); };
            TopoDS_Shape b = BRepAlgoAPI_Cut(round(0, 60, -60, 0), BRepPrimAPI_MakeBox(gp_Pnt(-35, -25, -10), gp_Pnt(35, 25, 5)).Shape()).Shape();
            b = BRepAlgoAPI_Fuse(b, round(12, 4, -11, 0)).Shape();
            b = BRepAlgoAPI_Cut(b, round(-15, 2, -30, 5)).Shape();
            s.addBody("Pocket", b);
            s.partFrom = Source::Model; s.partId = s.bodies[0].uid;
            QCOMPARE(s.refreshPart(), std::string());
        });
        const Uid part = doc.state().bodies[0].uid;
        TopoDS_Shape floor;
        for (TopExp_Explorer e(doc.state().bodies[0].shape, TopAbs_FACE); e.More(); e.Next())
            if (const auto p = cad::planeFrom(e.Current()); p && std::abs(p->origin.Z() + 10) < 1e-6 && std::abs(p->normal().Z()) > 0.99) floor = e.Current();
        QVERIFY(!floor.IsNull());
        w->placeProcess(Process::MillContour, 1, 41);
        w->processPalette()->close();
        QVERIFY(!doc.state().processes[0].op.within);
        QCOMPARE(doc.state().processes[0].op.mill.height, MillTop::Shape);
        w->viewer()->choose({{part, {floor}}}, Choose::Replace);
        QVERIFY(w->doIt());
        w->waitForPaths();
        const auto look = [&] {
            const auto& ops = doc.state().operations;
            QCOMPARE(ops.size(), 2u); // the walls and the island; the hole is for a drill
            QVERIFY(ops[0].within && !ops[1].within);
            for (std::size_t i = 0; i < 2; ++i) {
                QCOMPARE(ops[i].mill.height, MillTop::Auto);
                QVERIFY(std::abs(ops[i].mill.top - ops[i].depth + 10) < 1e-6);
                const auto& r = w->results()[i];
                QVERIFY2(r.error.empty(), r.error.c_str());
                for (const Problem& p : r.problems) QVERIFY2(!p.starts_with("The tool cuts %1"), p.c_str());
            }
        };
        look();
        QVERIFY(w->statusBar()->currentMessage().contains("1"));
        w->viewer()->clearSelection();
        w->setPlayback(w->playbackLength());
        shot("kontur_lommebunn");
        w->simPalette()->close();
        // The same again when it is opened and made once more.
        w->openOperation(2);
        w->processPalette()->close();
        QVERIFY(w->doIt(true));
        w->waitForPaths();
        look();
        // With a top face the side that was chosen counts.
        doc.edit("again", [](State& s) { s.operations.clear(); });
        TopoDS_Shape front;
        for (TopExp_Explorer e(doc.state().bodies[0].shape, TopAbs_FACE); e.More(); e.Next())
            if (const auto p = cad::planeFrom(e.Current()); p && std::abs(p->origin.Z()) < 1e-6 && std::abs(p->normal().Z()) > 0.99 && cad::corners(e.Current()) > 2) front = e.Current();
        QVERIFY(!front.IsNull());
        w->clearProcesses();
        w->placeProcess(Process::MillContour, 1, 41);
        w->processPalette()->close();
        w->viewer()->choose({{part, {front}}}, Choose::Replace);
        QVERIFY(w->doIt());
        QCOMPARE(doc.state().operations.size(), 2u);
        QVERIFY(!doc.state().operations[0].within && doc.state().operations[1].within); // around the part, and inside the pocket
        QCOMPARE(doc.state().operations[0].mill.height, MillTop::Shape);
        w->waitForPaths();
    }
    void onlyWhatWasWorkedOn() {
        draw({line(0, 40, -30, 40), line(-30, 40, -30, 56), line(-30, 56, -55, 56)});
        doc.edit("stock", [](State& s) { s.setup.stockDiameter = 62; s.setup.partLength = 60; });
        w->placeProcess(Process::Rough, 1);
        w->placeProcess(Process::Contour, 2);
        w->processPalette()->close();
        w->viewer()->select(doc.state().sketch.connected(1).features);
        QVERIFY(w->doIt());
        w->waitForCalculation();
        QCOMPARE(w->results().size(), 2u);
        QVERIFY(w->outdated().empty());
        w->viewer()->clearSelection();
        w->operationList()->select({});
        // A comment changes no path.
        doc.edit("comment", [](State& s) { s.operations[0].comment = "ROUGH"; });
        w->waitForCalculation();
        QVERIFY(w->results()[0].kept && w->results()[1].kept && w->outdated().empty());
        // More is left: only that one is calculated, and the one after it says that it is old.
        const auto moves = w->results()[1].path.moves.size();
        doc.edit("more", [](State& s) { s.operations[0].finishStock = 1; });
        w->waitForCalculation();
        QVERIFY(!w->results()[0].kept && w->results()[1].kept);
        QCOMPARE(w->outdated(), std::vector<int>{2});
        QCOMPARE(w->results()[1].path.moves.size(), moves);
        auto* total = w->findChild<QLabel*>("totalTime");
        QVERIFY(total->text().contains("href='calculate'"));
        shot("utdatert");
        // It does not get into a program without being calculated, and nothing is written when one says no.
        const QString f = dir.filePath("UTDATERT.EIA");
        QVERIFY(!w->post(f));
        QCOMPARE(boxes.size(), 1);
        QVERIFY(boxes[0].endsWith("2"));
        boxes.clear();
        QVERIFY(!QFile::exists(f));
        QCOMPARE(w->outdated().size(), 1u);
        press = MainWindow::tr("Calculate and go on");
        QVERIFY(w->post(f));
        press.clear();
        QCOMPARE(boxes.size(), 1);
        boxes.clear();
        QVERIFY(w->outdated().empty() && QFile::exists(f));
        // Undo brings the old one back, and the link calculates what is outdated.
        doc.undo();
        w->waitForCalculation();
        QCOMPARE(w->outdated(), std::vector<int>{2});
        emit total->linkActivated("calculate");
        w->waitForCalculation();
        QVERIFY(w->outdated().empty() && w->results()[0].kept && !w->results()[1].kept);
        QVERIFY(!total->text().contains("href"));
        // The paths are in the file, also those that are outdated, and nothing is calculated when it is opened.
        doc.edit("more", [](State& s) { s.operations[0].finishStock = 0.7; });
        w->waitForCalculation();
        const QString part = dir.filePath("husker.ncam");
        QCOMPARE(doc.save(part), QString());
        const auto before = w->results();
        doc.reset();
        w->waitForCalculation();
        QVERIFY(w->results().empty());
        QCOMPARE(doc.load(part), QString());
        w->waitForCalculation();
        QCOMPARE(w->results().size(), 2u);
        QVERIFY(w->results()[0].kept && w->results()[1].kept);
        QCOMPARE(w->outdated(), std::vector<int>{2});
        for (std::size_t i = 0; i < 2; ++i) QVERIFY(w->results()[i].path.moves.size() == before[i].path.moves.size() && w->results()[i].stockAfter == before[i].stockAfter);
        QVERIFY(!doc.modified());
        // Somebody has changed the file: then the paths in it are not for it any more.
        QFile file(part);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QByteArray all = file.readAll();
        file.close();
        QVERIFY(all.contains("\"stockDiameter\":62"));
        all.replace("\"stockDiameter\":62", "\"stockDiameter\":64");
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write(all) == all.size());
        file.close();
        QCOMPARE(doc.load(part), QString());
        w->waitForCalculation();
        QVERIFY(!w->results()[0].kept && !w->results()[1].kept && w->outdated().empty());
        // Saved before the paths were there: they come into the file when they are done.
        doc.edit("feed", [](State& s) { s.operations[0].feed = 0.2; s.operations[1].feed = 0.1; });
        QVERIFY(w->write(part));
        w->waitForCalculation();
        QVERIFY(!doc.modified());
        QCOMPARE(doc.load(part), QString());
        w->waitForCalculation();
        QVERIFY(w->results()[0].kept && w->results()[1].kept && w->outdated().empty());
    }
    void contourMilling() {
        // A bar with a pocket drawn on its front, and a part with a slot in the side.
        doc.edit("part", [&](State& s) {
            s.setup.stockDiameter = 80; s.setup.partLength = 60;
            s.activePlane = 1;
            Profile p;
            const auto l = [&](double x0, double y0, double x1, double y1) { p.push_back({{x0, y0}, {x1, y1}, {}, false}); };
            const auto a = [&](double x0, double y0, double x1, double y1, double cx, double cy) { p.push_back({{x0, y0}, {x1, y1}, Point{cx, cy}, true}); };
            l(-12, -15, 12, -15); a(12, -15, 20, -7, 12, -7); l(20, -7, 20, 7); a(20, 7, 12, 15, 12, 7); l(12, 15, -12, 15); a(-12, 15, -20, 7, -12, 7); l(-20, 7, -20, -7); a(-20, -7, -12, -15, -12, -7);
            s.pen().shape(p);
            Tool end; end.number = end.tile = 41; end.kind = ToolKind::Mill; end.setMillForm(MillForm::End); end.diameter = 10; end.name = "D10 END"; end.fitMill(); end.fitHolder();
            Tool bevel = end; bevel.number = bevel.tile = 42; bevel.setMillForm(MillForm::Chamfer); bevel.diameter = 12; bevel.name = "D12 CHAMFER"; bevel.fitMill(); bevel.mill.angle = 90; bevel.mill.tip = 0; bevel.fitHolder();
            s.tools.push_back(end); s.tools.push_back(bevel);
        });
        w->placeProcess(Process::MillContour, 1, 41);
        QWidget* form = w->processPalette();
        const auto box = [&](const char* n) { return form->findChild<QDoubleSpinBox*>(n); };
        const auto list = [&](const char* n) { return form->findChild<QComboBox*>(n); };
        QVERIFY(list("millSide") && box("millDepth"));
        box("millDepth")->setValue(12);
        box("depthOfCut")->setValue(4);
        box("startAbove")->setValue(4);
        QVERIFY(form->findChild<QLabel*>("millSays")->text().startsWith("4 ")); // 16 mm in all
        shot("fresekontur_dybder");
        box("startAbove")->setValue(0);
        form->findChild<QTabWidget*>("millTabs")->setCurrentIndex(1);
        form->findChild<QSpinBox*>("nullCuts")->setValue(1);
        shot("fresekontur_vegg");
        w->commitForms();
        QCOMPARE(doc.state().processes[0].op.mill.nullCuts, 1);
        w->processPalette()->close();
        auto* v = w->viewer();
        v->setView(gp_Dir(0.6, -0.5, 1), gp_Dir(1, 0, 0));
        v->fitAll();
        v->select(doc.state().sketch.connected(1).features);
        QTest::qWait(100);
        shot("fresekontur_markorer");
        // The circles choose the side, and the black arrow turns the cut.
        QVERIFY(v->offsetCircle(Offset::Inner) && v->otherArrow());
        QTest::mouseClick(v, Qt::LeftButton, {}, *v->offsetCircle(Offset::Inner));
        QTRY_VERIFY(doc.state().processes[0].op.within);
        QVERIFY(doc.state().processes[0].op.mill.climb);
        QTest::qWait(50);
        QTest::mouseClick(v, Qt::LeftButton, {}, *v->otherArrow());
        QTRY_VERIFY(!doc.state().processes[0].op.mill.climb);
        w->turnDirection();
        QVERIFY(doc.state().processes[0].op.mill.climb);
        // The start of a closed shape can be anywhere, and the end follows it.
        w->placeMarker(false, {20, 0});
        QVERIFY(w->markers() && std::abs(w->markers()->a.z - 20) < 1e-6 && std::abs(w->markers()->b.z - 20) < 1e-6);
        doc.edit("compensation", [](State& s) { s.processes[0].op.mill.compensation = true; });
        QVERIFY(w->doIt());
        w->waitForPaths();
        QCOMPARE(w->results().size(), 1u);
        QVERIFY2(w->results()[0].error.empty(), w->results()[0].error.c_str());
        QVERIFY2(w->results()[0].problems.empty(), w->results()[0].problems.empty() ? "" : w->results()[0].problems[0].c_str());
        QCOMPARE(doc.state().operations[0].line.front().a, (Point{20, 0}));
        QVERIFY(isClosed(doc.state().operations[0].line));
        // Chamfer the edge of the same pocket.
        doc.edit("next", [](State& s) { s.processes.clear(); });
        w->placeProcess(Process::MillContour, 1, 42);
        form = w->processPalette();
        QCOMPARE(box("chamfer")->value(), 1.0);
        list("millSide")->setCurrentIndex(2);
        shot("fresekontur_fas");
        w->processPalette()->close();
        v->select(doc.state().sketch.connected(1).features);
        QVERIFY(w->doIt());
        w->waitForPaths();
        QCOMPARE(w->results().size(), 2u);
        QVERIFY2(w->results()[1].error.empty(), w->results()[1].error.c_str());
        QVERIFY2(w->results()[1].problems.empty(), w->results()[1].problems.empty() ? "" : w->results()[1].problems[0].c_str());
        v->clearSelection();
        w->setPlayback(w->playbackLength());
        shot("fresekontur_ferdig");
        w->simPalette()->close();
        const QString f = dir.filePath("fresekontur.EIA");
        QVERIFY(w->post(f));
        QFile r(f);
        QVERIFY(r.open(QIODevice::ReadOnly));
        const QString text = QString::fromUtf8(r.readAll());
        QVERIFY2(text.contains("G41") && text.contains("CUTTER RADIUS 5."), qPrintable(text));
        // The shape is moved, and the path with it. Then everything comes back from the file.
        doc.edit("move", [](State& s) { s.sketch.apply(s.sketch.connected(1).features, [](Point p) { return Point{p.z, p.x + 5}; }); });
        QVERIFY(std::abs(doc.state().operations[0].line.front().a.x - 0) < 5.01);
        const auto operations = doc.state().operations;
        const QString file = dir.filePath("contour.ncam");
        QCOMPARE(doc.save(file), QString());
        QCOMPARE(doc.load(file), QString());
        QCOMPARE(doc.state().operations, operations);

        // On a model: the bottom of a pocket from the side.
        doc.reset();
        doc.edit("model", [&](State& s) {
            s.tools = testTools();
            Tool end; end.number = end.tile = 41; end.kind = ToolKind::Mill; end.setMillForm(MillForm::End); end.diameter = 8; end.name = "D8 END"; end.fitMill(); end.fitHolder();
            s.tools.push_back(end);
            s.setup.stockDiameter = 80; s.setup.partLength = 60;
            const TopoDS_Shape bar = BRepPrimAPI_MakeCylinder(gp_Ax2({0, 0, -60}, gp_Dir(0, 0, 1)), 40, 60).Shape();
            s.addBody("Pocket", BRepAlgoAPI_Cut(bar, BRepPrimAPI_MakeBox(gp_Pnt(30, -12, -45), gp_Pnt(50, 12, -15)).Shape()).Shape());
        });
        w->placeProcess(Process::MillContour, 1, 41);
        form = w->processPalette();
        list("millSide")->setCurrentIndex(2);
        list("height")->setCurrentIndex(1);
        box("millDepth")->setValue(10);
        w->processPalette()->close();
        v->setPickMode(PickMode::Faces);
        v->setView(gp_Dir(1, 0.2, 0.3), gp_Dir(0, 0, 1));
        v->fitAll();
        QTest::qWait(200);
        QTest::mouseClick(v, Qt::LeftButton, Qt::NoModifier, v->onScreen(gp_Pnt(30, 0, -30)));
        QCOMPARE(v->selection().shapes.size(), 1u);
        QTest::qWait(100);
        shot("fresekontur_modell");
        QVERIFY(w->markers());
        QVERIFY(w->doIt());
        w->waitForPaths();
        const Operation o = doc.state().operations.back();
        QCOMPARE(o.mill.plane, MillPlane::Around);
        QVERIFY(std::abs(o.mill.top - 40) < 1e-6 && std::abs(signedArea(o.line) - 24 * 30) < 1e-3);
        QVERIFY2(w->results().back().error.empty(), w->results().back().error.c_str());
        w->clearProcesses();
        v->clearSelection();
        w->openOperation(1);
        QVERIFY(w->markers());
        QVERIFY(w->doIt(true));
        QCOMPARE(doc.state().operations.back().line, o.line);
        w->processPalette()->close();
        v->setPickMode(PickMode::Bodies);
    }
    void holderCollisionIsShown() {
        draw({line(0, 65, -50, 65)});
        doc.edit("ops", [](State& s) {
            s.setup.stockDiameter = 65; s.setup.partLength = 50;
            Operation o; o.process = Process::CutOff; o.tile = 1; o.feed = 0.1; o.limits.zEnd = -50;
            for (int i = 0; i < static_cast<int>(s.tools.size()); ++i) if (s.tools[static_cast<std::size_t>(i)].kind == ToolKind::Groove) { o.toolId = i; s.tools[static_cast<std::size_t>(i)].bAxis = 90; s.tools[static_cast<std::size_t>(i)].fitHolder(); }
            s.operations = {o};
        });
        w->waitForPaths();
        const auto reported = [&] { return std::ranges::find(w->results()[0].problems, "The tool holder hits the workpiece.") != w->results()[0].problems.end(); };
        QVERIFY(reported()); // the blade reaches 20 mm, and the bar needs 32.5
        w->setPlayback(w->playbackLength() - 1);
        shot("holder_kolliderer");
        doc.edit("reach", [](State& s) { for (Tool& t : s.tools) if (t.kind == ToolKind::Groove) t.edgeLength = 35; });
        w->waitForPaths();
        QVERIFY(!reported());
        w->setPlayback(w->playbackLength() - 1);
        shot("holder_fri");
    }
    // A machine is made from a template without changing the program, and the document follows it.
    // The picture explains the measures, and the form tells what will go wrong on the machine.
    void theToolFormTells() {
        doc.edit("used", [](State& s) { Operation o; o.process = Process::Rough; for (const int i : {1, 2, 4}) { o.tile = i; s.operations.push_back(o); } });
        w->openTool(1);
        Palette* p = w->toolPalette();
        const auto box = [&](const char* n) { return p->findChild<QDoubleSpinBox*>(n); };
        const auto says = [&] { return p->findChild<QLabel*>("toolProblem")->text(); };
        auto* picture = dynamic_cast<MeasurePicture*>(p->findChild<QWidget*>("toolPicture"));
        QVERIFY(picture);
        QTest::qWait(50);
        // A measure lights up while its field is used, and a click on it goes to the field.
        const auto measures = [&] { QStringList keys; for (const QString& k : picture->shown()) keys << k.section('=', 0, 0); return keys; };
        for (const char* k : {"nose", "tip", "lead"}) QVERIFY2(measures().contains(k), qPrintable(picture->shown().join(' ')));
        QTest::mouseClick(picture, Qt::LeftButton, {}, picture->placeOf("nose"));
        QCOMPARE(picture->lit(), QString("nose"));
        QCOMPARE(QApplication::focusWidget()->objectName(), QString("nose"));
        QVERIFY(!measures().contains("holderWidth"));
        p->findChild<QToolButton*>("wholeTool")->setChecked(true);
        QTest::qWait(50);
        for (const char* k : {"holderWidth", "holderLength"}) QVERIFY2(measures().contains(k), qPrintable(picture->shown().join(' ')));
        shot("verktoy_hele");
        p->findChild<QToolButton*>("wholeTool")->setChecked(false);
        QVERIFY(p->findChild<QLabel*>("toolUsed")->text().contains("3") && p->findChild<QLabel*>("toolUsed")->text().contains("1, 2, 4"));
        // The number is in the title while it is typed, and one that is taken is told.
        QVERIFY(says().isEmpty());
        auto* number = p->findChild<QSpinBox*>("toolNumber");
        number->setValue(7);
        QVERIFY2(says().contains("T7.01") && says().contains("CNMG 120404"), qPrintable(says()));
        QVERIFY2(p->windowTitle().contains("T7.01"), qPrintable(p->windowTitle()));
        p->findChild<QSpinBox*>("toolSuffix")->setValue(2);
        QVERIFY(says().isEmpty());
        number->setValue(1);
        // The other outside tools both turn the same way here, except one; grooving tools have only one to compare with.
        auto* turn = p->findChild<QComboBox*>("spindleTurn");
        const int was = turn->currentIndex();
        doc.edit("same way", [](State& s) { for (Tool& t : s.tools) if (t.kind == ToolKind::Outside) t.rotation = Rotation::Ccw; });
        w->openTool(7);
        w->openTool(1);
        turn = p->findChild<QComboBox*>("spindleTurn");
        QVERIFY(says().isEmpty());
        turn->setCurrentIndex(1 - was);
        QVERIFY(!says().isEmpty());
        turn->setCurrentIndex(was);
        QVERIFY(says().isEmpty());
        // A bar for grooves inside a hole has only the room beside it.
        doc.edit("bar", [](State& s) { Tool t; t.number = t.tile = 60; t.kind = ToolKind::GrooveInside; t.width = 3; t.noseRadius = 0.2; t.edgeLength = 4; t.holderWidth = 16; t.holderOffset = 13; t.holderLength = 60; t.mountDiameter = 40; t.name = "IG"; s.tools.push_back(t); });
        w->openTool(60);
        QVERIFY2(says().isEmpty(), qPrintable(says()));
        box("reach")->setValue(6);
        QVERIFY2(says().contains("5 mm"), qPrintable(says()));
        box("reach")->setValue(4);
        QVERIFY(says().isEmpty());
        // A name that is typed comes back with the tool.
        w->openTool(1);
        auto* name = p->findChild<QLineEdit*>("toolName");
        name->setFocus();
        name->selectAll();
        QTest::keyClicks(name, "MIN EGEN");
        p->findChild<QToolButton*>("kind_2")->click();
        p->findChild<QToolButton*>("kind_0")->click();
        QCOMPARE(name->text(), QString("MIN EGEN"));
        // In inches a radius has the number of the codes only when it is one of theirs.
        auto* units = p->findChild<QComboBox*>("toolUnit");
        units->setCurrentIndex(1);
        emit units->activated(1);
        QStringList radii;
        for (auto* c = p->findChild<QComboBox*>("radius"); int i : std::views::iota(0, c->count())) radii << c->itemText(i);
        QCOMPARE(QSet<QString>(radii.begin(), radii.end()).size(), radii.size());
        QCOMPARE(radii.filter("R1/64").size(), 1);
        // Buttons with usual lengths are millimetres also when the tool is in inches.
        const int drill = doc.state().freeTile({});
        w->openTool(drill);
        p->findChild<QToolButton*>("kind_2")->click();
        auto* unit = p->findChild<QComboBox*>("toolUnit");
        unit->setCurrentIndex(1);
        emit unit->activated(1);
        for (QToolButton* b : p->findChildren<QToolButton*>("quickLength")) {
            if (!b->isVisible()) continue;
            b->click();
            w->commitForms();
            const Tool t = *std::ranges::find(doc.state().tools, drill, &Tool::tile);
            const double v = b->property("mm").toDouble();
            QVERIFY2(std::min({std::abs(t.width - v), std::abs(t.noseRadius - v), std::abs(t.edgeLength - v)}) < 0.01, qPrintable(QString("%1: %2 %3 %4").arg(v).arg(t.width).arg(t.noseRadius).arg(t.edgeLength)));
        }
        p->close();
    }
    void millingTools() {
        const int tile = doc.state().freeTile({});
        w->openTool(tile);
        const auto find = [&]<class T>(const char* n, T*) { return w->toolPalette()->findChild<T*>(n); };
        const auto box = [&](const char* n) { return find(n, static_cast<QDoubleSpinBox*>(nullptr)); };
        const auto press = [&](const QString& n) { w->toolPalette()->findChild<QToolButton*>(n)->click(); };
        const auto made = [&]() -> Tool { w->commitForms(); return *std::ranges::find(doc.state().tools, tile, &Tool::tile); };
        press("kind_mill");
        QCOMPARE(made().name, std::string("D10 END MILL"));
        QCOMPARE(made().problem(), std::string());
        // The measures follow the diameter until they are given.
        box("millDiameter")->setValue(6);
        QCOMPARE(made().mill.shank, 6.0);
        box("millCut")->setValue(9);
        box("millDiameter")->setValue(8);
        QCOMPARE(made().mill.cut, 9.0);
        QCOMPARE(made().mill.shank, 8.0);
        QCOMPARE(made().rotation, Rotation::Cw);
        QCOMPARE(made().name, std::string("D8 END MILL"));
        w->toolPalette()->findChild<QPushButton*>("millTypical")->click();
        QVERIFY(made().mill.speed > 0 && made().mill.feed > 0);
        shot("fres_ende");
        for (int f = 1; f < kMillForms; ++f) {
            press(QStringLiteral("mill_%1").arg(f));
            QCOMPARE(static_cast<int>(made().mill.form), f);
            QVERIFY2(made().problem().empty(), made().problem().c_str());
            QVERIFY(!made().name.empty());
            if (f == int(MillForm::Lollipop) || f == int(MillForm::ThreadMulti) || f == int(MillForm::ThreadSingle) || f == int(MillForm::Dovetail) || f == int(MillForm::Shoulder) || f == int(MillForm::CornerRound)) shot(("fres_verktoy_" + std::to_string(f)).c_str());
        }
        // A profile of one's own, typed and drawn.
        auto* table = find("millProfile", static_cast<QTableWidget*>(nullptr));
        table->item(0, 1)->setText("12,5");
        QCOMPARE(made().mill.drawn[0].x, 6.25);
        shot("fres_egen");
        const Tool all = made();
        const QString file = QDir::tempPath() + "/nordcam-fres.ncam";
        QCOMPARE(doc.save(file), QString());
        Document other;
        QCOMPARE(other.load(file), QString());
        QCOMPARE(*std::ranges::find(other.state().tools, tile, &Tool::tile), all);
        QFile::remove(file);
        // It is not offered for turning.
        for (const Process p : {Process::Rough, Process::Contour, Process::Drill, Process::Thread, Process::CutOff, Process::Groove}) QVERIFY(!toolFits(p, all));
        w->toolPalette()->close();
        doc.edit("tidy", [&](State& s) { std::erase_if(s.tools, [&](const Tool& t) { return t.tile == tile; }); });
    }
    void newMachineAndRectangularStock() {
        { const QString mine = machineDir(); machineDir() = NORDCAM_MDD; const auto m = loadMachine("fanuc-3-axis.mdd"); machineDir() = mine; QCOMPARE(m, std::optional(fanucMill())); }
        for (const Machine& m : machineTemplates()) { const auto f = machineEditor(m); QCOMPARE(f.read(), m); delete f.widget; }
        QVERIFY(!createMachine("  - ", fanucMill()));
        const auto file = createMachine("Min fres 2", fanucMill());
        QVERIFY(file);
        QCOMPARE(*file, QString("min-fres-2.mdd"));
        QVERIFY(!createMachine("min FRES 2", fanucMill()));
        Machine mine = fanucMill();
        mine.name = "Min fres 2";
        QCOMPARE(loadMachine(*file), std::optional(mine));

        w->openSetup();
        auto* post = w->setupPalette()->findChild<QComboBox*>("mddFile")->parentWidget()->findChildren<QComboBox*>()[1];
        w->setupPalette()->findChild<QComboBox*>("mddFile")->setCurrentText(*file);
        QCOMPARE(post->currentText(), QString("fanuc-3-axis.lua")); // it comes with the machine
        w->setupPalette()->close();
        const Setup& s = doc.state().setup;
        QCOMPARE(s.post, QString("fanuc-3-axis.lua"));
        QVERIFY(s.block.on && !s.diameters);
        QCOMPARE(doc.state().activePlane, 1);
        TopoDS_Shape plate = BRepPrimAPI_MakeBox(gp_Pnt(-40, -20, -25), gp_Pnt(40, 20, 0)).Shape();
        for (const double x : {-30.0, 30.0}) for (const double y : {12.0, -12.0}) plate = BRepAlgoAPI_Cut(plate, BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(x, y, -30), gp_Dir(0, 0, 1)), 5, 40).Shape()).Shape();
        doc.edit("part", [&](State& n) { n.addBody("Plate", plate); n.partFrom = Source::Model; n.partId = n.bodies[0].uid; n.refreshPart(); });
        QCoreApplication::processEvents(); // the document is opened again after a change of machine
        w->openSetup();
        const auto box = [&](const char* n) { return w->setupPalette()->findChild<QDoubleSpinBox*>(n); };
        const auto list = [&](const char* n) { return w->setupPalette()->findChild<QComboBox*>(n); };
        QVERIFY(!w->setupPalette()->findChild<QTabWidget*>("setupTabs")->isTabVisible(0) || w->setupPalette()->findChild<QTabWidget*>("setupTabs")->count() == 1);
        QTimer::singleShot(300, [] { if (auto* d = qobject_cast<QDialog*>(QApplication::activeModalWidget())) d->accept(); });
        w->setupPalette()->findChild<QPushButton*>("aroundPart0")->click();
        QCOMPARE(box("blockX0")->value(), 84.0);
        QCOMPARE(box("blockY0")->value(), 44.0);
        shot("fres_emne");
        w->setupPalette()->close();
        QCOMPARE(doc.state().stockBox(false), std::optional(Box3{-42, 42, -22, 22, -25, 1}));
        w->openSetup();
        list("zeroX0")->setCurrentIndex(0);
        list("zeroY0")->setCurrentIndex(2);
        list("zeroZ0")->setCurrentIndex(1);
        box("stockBack0")->setValue(5);
        w->setupPalette()->findChild<QTabWidget*>()->setCurrentIndex(2);
        list("cutterCentre")->setCurrentIndex(1);
        shot("fres_bearbeiding");
        w->setupPalette()->close();
        QCOMPARE(doc.state().stockBox(false), std::optional(Box3{0, 84, -44, 0, -5, 26}));
        QVERIFY(doc.state().setup.cutterCentre && doc.state().job().cutterCentre);
        const QString part = dir.filePath("mill.ncam");
        QCOMPARE(doc.save(part), QString());
        const Setup before = doc.state().setup;
        QCOMPARE(doc.load(part), QString());
        QCOMPARE(doc.state().setup, before);
        w->viewer()->fitAll();
        shot("fres_vindu");
        { QStringList sides = w->viewer()->cubeTexts(); sides.sort(); QCOMPARE(sides, (QStringList{"Bak", "Foran", "Høyre", "Over", "Under", "Venstre"})); }
        w->saveCopy();
        QCOMPARE(contentsOf(dir.filePath("mill kopi.ncam")), doc.contents()); // on a mill too, with the zero at the underside

        // Four holes, and the plate stays a plate in the simulation.
        const int drill = 25;
        doc.edit("tool", [&](State& n) {
            Tool t; t.number = t.tile = drill; t.kind = ToolKind::Drill; t.name = "D10"; t.diameter = 10; t.pointAngle = 140; t.edgeLength = 50; t.fitHolder(); n.tools.push_back(t);
            gp_Trsf toCorner; toCorner.SetTranslation(gp_Vec(42, -22, 25)); // where the stock is now
            n.bodies[0].shape = plate.Moved(toCorner);
        });
        w->placeProcess(Process::Holes, 1, drill);
        QVERIFY(!w->processPalette()->findChild<QComboBox*>("plane")->isVisible());
        doc.edit("holes", [](State& n) { Operation& o = n.processes[0].op; o.depth = 27; for (const double x : {12.0, 72.0}) for (const double y : {-10.0, -34.0}) o.mill.holes.push_back({x, y, 0}); o.mill.top = 26; });
        QVERIFY(w->doIt());
        w->waitForPaths();
        QVERIFY2(w->results()[0].error.empty() && w->results()[0].problems.empty(), (w->results()[0].error + (w->results()[0].problems.empty() ? "" : w->results()[0].problems[0])).c_str());
        w->processPalette()->close();
        w->setPlayback(w->playbackLength() * 7 / 8);
        shot("fres_simulering");
        QVERIFY(w->viewer()->solidBlocks() > 0);
        w->simPalette()->close();
        // The same holes 2 mm beside those of the model are told.
        doc.edit("beside", [](State& n) { for (auto& h : n.operations[0].mill.holes) h.x += 2; });
        w->waitForPaths();
        QVERIFY(w->results()[0].problems.size() == 1 && std::abs(w->results()[0].problems[0].length - 2) < 0.15);
        doc.edit("again", [](State& n) { n.operations.clear(); n.processes.clear(); });

        // Turning is not offered, and an operation that is there says why it cannot be used.
        QVERIFY(!w->findChild<DragButton*>("function0")->isEnabled() && w->findChild<DragButton*>("function6")->isEnabled());
        w->placeProcess(Process::Rough, 1);
        QTRY_COMPARE(boxes.size(), 1);
        boxes.clear();
        QVERIFY(doc.state().processes.empty());
        w->openMachine();
        shot("fres_mdd");
        w->findChild<QComboBox*>("machineKind")->window()->close();

        // Back on the lathe a square bar is turned from its corners.
        doc.edit("lathe", [](State& n) { n.setup = Setup{}; n.setup.block = {true, 80, 60, 0, 0, false}; n.setup.partLength = 50; n.setup.ownLength = true; });
        QCOMPARE(bounds(doc.state().job().work.stock)->xMax, 50.0);
        QCOMPARE(doc.state().stockBox(false), std::optional(Box3{-40, 40, -30, 30, -80, 2}));
        w->openSetup();
        shot("firkant_dreiing");
        w->setupPalette()->close();
        doc.edit("turn", [](State& n) {
            n.activePlane = 0;
            n.pen().shape({line(0, 0, 0, 50), line(0, 50, -20, 50), line(-20, 50, -20, 110)});
        });
        w->placeTool(1, 1);
        w->placeProcess(Process::Rough, 1);
        w->viewer()->select(doc.state().sketch.connected(1).features);
        QVERIFY(w->doIt());
        w->processPalette()->close();
        w->waitForPaths();
        QVERIFY2(w->results()[0].error.empty(), w->results()[0].error.c_str());
        w->setPlayback(w->playbackLength() * 2 / 3);
        w->viewer()->setView(gp_Dir(1, -1.6, 0.9), gp_Dir(1, 0, 0));
        shot("firkant_simulering");
        w->simPalette()->close();
        QVERIFY(QFile::remove(machineFile(*file)));
    }
    // An MDD is a file that can be carried to another computer, and each part says which one it uses.
    void machineDefinitionIsAFile() {
        const QString standard = Setup{}.machine;
        { const QString mine = machineDir(); machineDir() = NORDCAM_MDD; const auto m = loadMachine(standard); machineDir() = mine; QCOMPARE(m, std::optional(integrexMachine())); }
        Machine other = integrexMachine();
        other.name = "Lathe";
        other.spindles = 1;
        QCOMPARE(saveMachine("lathe.mdd", other), QString());
        QCOMPARE(machineFiles(), (QStringList{"lathe.mdd", standard}));
        w->openSetup();
        auto* choice = w->setupPalette()->findChild<QComboBox*>("mddFile");
        QVERIFY(choice);
        QCOMPARE(choice->currentText(), standard);
        shot("dokument_mdd");
        choice->setCurrentText("lathe.mdd");
        w->setupPalette()->close();
        QCOMPARE(doc.state().setup.machine, QString("lathe.mdd"));
        QCOMPARE(w->machine(), other);
        QCOMPARE(*doc.state().machine, other);
        const QString part = dir.filePath("lathe.ncam");
        QCOMPARE(doc.save(part), QString());
        doc.undo();
        QCOMPARE(w->machine().spindles, 2);

        // On a computer without the file the part keeps its choice, and says so.
        QVERIFY(QFile::rename(machineFile("lathe.mdd"), dir.filePath("away.mdd")));
        QCOMPARE(doc.load(part), QString());
        QTRY_COMPARE(boxes.size(), 1);
        QVERIFY2(boxes[0].contains("lathe.mdd"), qPrintable(boxes[0]));
        boxes.clear();
        QCOMPARE(w->machine(), integrexMachine());
        w->openSetup();
        QCOMPARE(w->setupPalette()->findChild<QComboBox*>("mddFile")->currentText(), QString("lathe.mdd"));
        w->setupPalette()->close();
        QCOMPARE(doc.state().setup.machine, QString("lathe.mdd"));

        // Parts from before the choice use the MDD with the name of the post processor, or the standard one.
        QVERIFY(QFile::copy(dir.filePath("away.mdd"), machineFile("old.mdd")));
        for (const auto& [post, mdd] : {std::pair{"old.lua", QString("old.mdd")}, {"mazak-integrex-i450hs.lua", standard}, {"copy.lua", standard}}) {
            QFile f(part);
            QVERIFY(f.open(QIODevice::ReadOnly));
            QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
            f.close();
            QJsonObject setup = root["setup"].toObject();
            setup.remove("mdd");
            setup["post"] = post;
            root["setup"] = setup;
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(QJsonDocument(root).toJson());
            f.close();
            QCOMPARE(doc.load(part), QString());
            QCOMPARE(doc.state().setup.machine, mdd);
        }
        QVERIFY(QFile::remove(machineFile("old.mdd")));
    }
    // Changes made before the MDD became a file are taken along, but never over newer ones.
    void oldMachineDefinitionsAreMoved() {
        const QString mine = machineDir(), old = dir.filePath("old");
        QVERIFY(QDir().mkpath(old));
        Machine changed = integrexMachine();
        changed.spindleDistance = 1400;
        machineDir() = old;
        QCOMPARE(saveMachine("a.mdd", changed), QString());
        QCOMPARE(saveMachine("b.mdd", changed), QString());
        machineDir() = dir.filePath("new");
        Machine newer = changed;
        newer.name = "Newer";
        QCOMPARE(saveMachine("a.mdd", integrexMachine()), QString());
        QCOMPARE(saveMachine("b.mdd", newer), QString());
        adoptOldMachines(old);
        const auto a = loadMachine("a.mdd"), b = loadMachine("b.mdd");
        machineDir() = mine;
        QCOMPARE(a, std::optional(changed));
        QCOMPARE(b, std::optional(newer));
        QCOMPARE(QDir(old).entryList(QDir::Files), (QStringList{"a.mdd.moved", "b.mdd"}));
    }
    void coolantFromTheMachineDefinition() {
        const auto programText = [&] { const QString f = dir.filePath("kjoling.EIA"); if (!w->post(f)) return QString(); QFile r(f); return r.open(QIODevice::ReadOnly) ? QString::fromUtf8(r.readAll()).remove('\r') : QString(); };
        draw({line(0, 40, -30, 40), line(-30, 40, -30, 70), line(-30, 70, -60, 70)});
        w->selectGroup(1);
        QVERIFY(w->usePart());
        w->viewer()->clearSelection();
        w->placeProcess(Process::Rough, 1);
        // A new process starts with what the machine definition says.
        QCOMPARE(doc.state().processes[0].op.coolants, (std::vector<CoolantUse>{{"high", "10 bar"}}));
        auto* pressure = w->processPalette()->findChild<QComboBox*>("pressure_high");
        auto* flood = w->processPalette()->findChild<QCheckBox*>("coolant_flood");
        QVERIFY(pressure && flood);
        QCOMPARE(pressure->count(), 8); // seven steps, and none
        pressure->setCurrentIndex(7);
        flood->setChecked(true);
        shot("kjolevann");
        w->processPalette()->close();
        QVERIFY(w->doIt());
        QString text = programText();
        QVERIFY2(text.contains(QRegularExpression("Z[-\\d.]+M131M106\nX[-\\d.]+\nM8\n")), qPrintable(text));
        QVERIFY(text.contains("\nM9\n"));

        // The next operation with the same tool only writes what changes.
        doc.edit("two", [](State& s) { Operation o = s.operations[0]; o.tile = 2; o.finishStock = 0; o.limits.zEnd = -10; s.operations.push_back(o); });
        QCOMPARE(programText().count("M131"), 1);
        doc.edit("low", [](State& s) { s.operations[1].coolants = {{"low", ""}}; });
        text = programText();
        QVERIFY2(text.contains("\nM9\nM51\n"), qPrintable(text));

        // Codes are changed in the machine definition, not in the program.
        w->openMachine();
        auto* table = w->machinePalette()->findChild<QTableWidget*>("coolants");
        QVERIFY(table);
        QCOMPARE(table->rowCount(), 3);
        shot("mdd");
        table->item(1, 1)->setText("M7");
        table->item(0, 2)->setText("10 bar=M100; 70 bar=M206");
        w->machinePalette()->close();
        QVERIFY(programText().contains("M131M206"));
        QVERIFY(programText().contains("\nM7\n"));
        QCOMPARE(loadMachine(doc.state().setup.machine), std::optional(w->machine()));
        // A choice the machine does not have stops the program instead of vanishing.
        doc.edit("odd", [](State& s) { s.operations[0].coolants = {{"high", "30 bar"}}; });
        QVERIFY(!w->post(dir.filePath("nei.EIA")));
        QTRY_COMPARE(boxes.size(), 1);
        QVERIFY(!QFile::exists(dir.filePath("nei.EIA")));
        boxes.clear();
    }

    // The stock in the Document window: measures in the picture, and what to cut off the bar.
    void stockPictureAndBar() {
        doc.edit("part", [](State& s) { s.setup.stockDiameter = 80; s.setup.stockBore = 20; s.setup.partLength = 100; s.setup.faceAllowance = 2; s.setup.backAllowance = 30; });
        w->openSetup();
        Palette* form = w->setupPalette();
        auto* tabs = form->findChild<QTabWidget*>("setupTabs");
        tabs->setCurrentIndex(0);
        QTest::qWait(80);
        MeasurePicture* picture = pictureIn(tabs);
        QVERIFY(picture);
        const QStringList all = picture->shown();
        for (const char* m : {"stockDiameter=⌀80", "stockBore=⌀20", "stockFace=2", "stockBack=30", "partLength=100"}) QVERIFY2(all.contains(m), qPrintable(all.join(' ')));
        auto* cut = form->findChild<QLabel*>("cutStock0");
        QVERIFY(cut && cut->isVisible());
        const double area = std::numbers::pi * (40 * 40 - 10 * 10);
        QVERIFY2(cut->text().contains("132 mm") && cut->text().contains(num(area * 132 / 1e6 * 7.85, 2) + " kg"), qPrintable(cut->text())); // ordinary steel
        shot("emne_maal");
        // A click on a measure goes to its field, which lights it up.
        form->activateWindow();
        QTest::mouseClick(picture, Qt::LeftButton, {}, picture->placeOf("stockBack"));
        auto* back = qobject_cast<QDoubleSpinBox*>(QApplication::focusWidget());
        if (!back && QApplication::focusWidget()) back = qobject_cast<QDoubleSpinBox*>(QApplication::focusWidget()->parentWidget());
        QVERIFY(back);
        QCOMPARE(back->value(), 30.0);
        QCOMPARE(picture->lit(), QString("stockBack"));
        back->setValue(0); // nothing to show of what is 0
        QTest::qWait(30);
        QVERIFY(!picture->shown().join(' ').contains("stockBack") && cut->text().contains("102 mm"));
        back->setValue(30);
        // Another unit, and the whole form follows.
        auto* unit = form->findChild<QComboBox*>("unit");
        QVERIFY(unit);
        unit->setCurrentIndex(1);
        QTest::qWait(50);
        QVERIFY2(picture->shown().contains("partLength=3.937") && cut->text().contains("5.1969 in"), qPrintable(picture->shown().join(' ') + cut->text()));
        shot("emne_maal_tommer");
        unit->setCurrentIndex(0);
        // A block in the chuck has its sides instead.
        auto* shape = form->findChild<QComboBox*>("stockShape0");
        QVERIFY(shape);
        shape->setCurrentIndex(1);
        QTest::qWait(50);
        QVERIFY2(picture->shown().join(' ').contains("blockX=") && picture->shown().join(' ').contains("blockY=") && !picture->shown().join(' ').contains("stockDiameter"), qPrintable(picture->shown().join(' ')));
        shot("emne_maal_firkant");
        shape->setCurrentIndex(0);
        form->close();
        QCOMPARE(doc.state().setup.backAllowance, 30.0);
        QCOMPARE(doc.state().setup.stockDiameter, 80.0);
    }
    // How far the stock sticks out, the measures of the jaws, and no numbers that mean nothing.
    void chuckPictureAndStickOut() {
        doc.edit("part", [](State& s) { s.setup.stockDiameter = 120; s.setup.partLength = 100; s.setup.faceAllowance = 5; s.setup.backAllowance = 35; });
        w->openSetup();
        auto* tabs = w->setupPalette()->findChild<QTabWidget*>("setupTabs");
        tabs->setCurrentIndex(1);
        QTest::qWait(50);
        auto* page = tabs->findChild<QWidget*>("chuckPage0");
        auto *front = page->findChild<QDoubleSpinBox*>("front"), *diameter = page->findChild<QDoubleSpinBox*>("diameter");
        auto* out = page->findChild<QLabel*>("stickOut");
        QVERIFY(out && !page->findChild<QCheckBox*>("on")->isChecked());
        QCOMPARE(front->text().trimmed(), QString());
        QCOMPARE(diameter->text().trimmed(), QString());
        QVERIFY(!out->isVisible());
        QVERIFY(pictureIn(page) && pictureIn(page)->shown().isEmpty());
        shot("chuck_av");
        page->findChild<QCheckBox*>("on")->setChecked(true);
        QTest::qWait(50);
        QCOMPARE(front->value(), -115.0);
        QVERIFY(front->text().startsWith("-115"));
        // The stock goes to Z5, so it stands 120 out of the jaws.
        QVERIFY(out->isVisible());
        QVERIFY2(out->text().contains("120 mm") && out->text().contains("1 ×"), qPrintable(out->text()));
        const QStringList all = pictureIn(page)->shown();
        QVERIFY2(all.contains("front=120") && all.contains("diameter=⌀120") && all.contains("grip=" + len(page->findChild<QDoubleSpinBox*>("grip")->value(), false)), qPrintable(all.join(' ')));
        QVERIFY(page->findChild<QPushButton*>("closer")->text().contains("1 mm") && page->findChild<QPushButton*>("further")->text().contains("1 mm"));
        shot("chuck_maal");
        // The jaws are farther in, and the number follows at once.
        page->findChild<QCheckBox*>("frontOn")->setChecked(true);
        front->setValue(-55);
        QVERIFY2(out->text().contains("60 mm") && out->text().contains("0.5 ×"), qPrintable(out->text()));
        page->findChild<QCheckBox*>("on")->setChecked(false);
        QCOMPARE(diameter->text().trimmed(), QString());
        w->setupPalette()->close();
        QCOMPARE(doc.state().setup.chucking[0].front.value_or(0), -55.0); // what was typed is kept while the chuck is off
        QVERIFY(!doc.state().setup.chucking[0].diameter && !doc.state().setup.chucking[0].on);
    }
    // The home position as the post writes it, and a number that the machine cannot go to.
    void homeLinesInTheDocument() {
        w->openSetup();
        auto* tabs = w->setupPalette()->findChild<QTabWidget*>("setupTabs");
        tabs->setCurrentIndex(2);
        auto *x = tabs->findChild<QDoubleSpinBox*>("homeX"), *z = tabs->findChild<QDoubleSpinBox*>("homeZ");
        auto *code = tabs->findChild<QLabel*>("homeCode"), *warning = tabs->findChild<QLabel*>("homeTravel");
        QVERIFY(x && z && code && warning);
        QCOMPARE(code->text(), QString("G0G53X0.Y0.\nG53Z0."));
        QVERIFY(!warning->isVisible());
        tabs->findChild<QCheckBox*>("homeXOn")->setChecked(true);
        x->setValue(-250);
        tabs->findChild<QCheckBox*>("homeZOn")->setChecked(true);
        z->setValue(-400);
        QCOMPARE(code->text(), QString("G0G53X-250.Y0.\nG53Z-400."));
        QVERIFY(!warning->isVisible());
        // The travel in the machine definition: 695 in X and 1585 in Z. The sign is not judged.
        z->setValue(2000);
        QVERIFY(warning->isVisible());
        QCOMPARE(warning->property("look").toString(), QString("warning"));
        QVERIFY2(warning->text().contains("1585") && !warning->text().contains("695"), qPrintable(warning->text()));
        x->setValue(-900);
        QVERIFY(warning->text().contains("695"));
        QTest::qWait(50);
        shot("hjem_linjer");
        x->setValue(-250);
        z->setValue(-1585);
        QVERIFY(!warning->isVisible());
        QVERIFY(!helpFor(x, {}, true).isEmpty() && helpFor(x, {}, true).contains("fortegnet"));
        w->setupPalette()->close();
        QCOMPARE(doc.state().setup.home.z, -1585.0);
    }
    // What is written wrong in the coolant table is said, and not left out without a word.
    void coolantCodesAreChecked() {
        w->openMachine();
        Palette* mdd = w->machinePalette();
        auto* table = mdd->findChild<QTableWidget*>("coolants");
        auto* wrong = mdd->findChild<QLabel*>("coolantProblem");
        QVERIFY(table && wrong && !wrong->isVisible());
        const QString steps = table->item(0, 2)->text(), code = table->item(1, 1)->text(), start = table->item(0, 3)->text();
        auto* tabs = mdd->findChild<QTabWidget*>("machineTabs");
        for (int i = 0; i < tabs->count(); ++i) if (tabs->widget(i)->isAncestorOf(table)) tabs->setCurrentIndex(i);
        table->item(0, 2)->setText("10 bar=M100 20 bar=M101"); // the ; is missing
        QVERIFY(wrong->isVisible() && wrong->text().contains(table->item(0, 0)->text()) && wrong->text().contains(";"));
        QVERIFY(table->item(0, 2)->foreground().color() == theme().error);
        table->item(0, 2)->setText("10 bar; 20 bar=M101");
        QVERIFY(wrong->text().contains("10 bar"));
        table->item(1, 1)->setText("8");
        QCOMPARE(wrong->text().count('\n'), 1);
        QTest::qWait(50);
        shot("mdd_kjolevann_feil");
        table->item(0, 2)->setText("10 bar=M100; 20 bar = M101 M102");
        table->item(1, 1)->setText(code);
        table->item(0, 3)->setText("10 bar");
        QVERIFY2(!wrong->isVisible(), qPrintable(wrong->text()));
        table->item(0, 3)->setText("15 bar");
        QVERIFY(wrong->isVisible() && wrong->text().contains("15 bar"));
        // The last column offers what the row can have.
        table->setCurrentCell(0, 3);
        table->editItem(table->item(0, 3));
        auto* choice = table->findChild<QComboBox*>();
        QVERIFY(choice);
        QCOMPARE(choice->count(), 4);
        QCOMPARE(choice->itemText(2), QString("10 bar"));
        choice->setCurrentIndex(3);
        QTest::keyClick(choice->lineEdit(), Qt::Key_Return);
        QTRY_COMPARE(table->item(0, 3)->text(), QString("20 bar"));
        QVERIFY(!wrong->isVisible());
        table->item(0, 3)->setText(start);
        table->item(0, 2)->setText(steps);
        // The units stand in the headings, and a tick can be seen.
        auto* chucks = mdd->findChild<QTableWidget*>("chucks");
        for (const int c : {1, 2, 3}) QVERIFY(chucks->horizontalHeaderItem(c)->text().endsWith("(mm)"));
        QVERIFY(helpFor(chucks->horizontalHeader()->viewport(), QPoint(chucks->horizontalHeader()->sectionViewportPosition(2) + 5, 5), true).contains("spindelnesen"));
        for (int i = 0; i < tabs->count(); ++i) if (tabs->widget(i)->isAncestorOf(chucks)) tabs->setCurrentIndex(i);
        QTest::qWait(50);
        shot("mdd_chucker_hake");
        mdd->close();
    }
    // Every milling process can have the tool checked, when the machine definition says that the machine can.
    void toolCheckInMilling() {
        doc.edit("tools", [](State& s) {
            s.setup.stockDiameter = 80; s.setup.partLength = 60; s.refreshPart();
            Tool drill; drill.number = 40; drill.tile = 40; drill.kind = ToolKind::Drill; drill.name = "D8"; drill.diameter = 8; drill.edgeLength = 45; drill.fitHolder();
            Tool end; end.number = 41; end.tile = 41; end.kind = ToolKind::Mill; end.diameter = 8; end.setMillForm(MillForm::End); end.diameter = 8; end.name = "D8 END"; end.fitMill(); end.fitHolder();
            Tool thread = end; thread.number = thread.tile = 42; thread.setMillForm(MillForm::ThreadMulti); thread.pitchMin = thread.pitchMax = 1.5; thread.mill.rows = 10; thread.name = "THREAD"; thread.fitThreadMill(); thread.fitMill(); thread.fitHolder();
            for (const Tool& t : {drill, end, thread}) s.tools.push_back(t);
        });
        int tile = 0;
        for (const auto& [kind, tool] : {std::pair{Process::Holes, 40}, {Process::MillContour, 41}, {Process::MillRough, 41}, {Process::MillThread, 42}, {Process::MillDynamic, 41}, {Process::Mill3D, 41}}) {
            w->placeProcess(kind, ++tile, tool);
            QWidget* form = w->processPalette();
            auto* on = form->findChild<QCheckBox*>("toolCheck");
            auto* e = form->findChild<QDoubleSpinBox*>("checkTolerance");
            QVERIFY2(on && e && !on->isChecked() && !e->isEnabled(), qPrintable(processName(kind)));
            QCOMPARE(e->value(), 0.5);
            auto* tabs = form->findChild<QTabWidget*>();
            for (int i = 0; i < tabs->count(); ++i) if (tabs->widget(i)->isAncestorOf(on)) tabs->setCurrentIndex(i);
            QVERIFY2(on->isVisible(), qPrintable(processName(kind)));
            on->click();
            QVERIFY(e->isEnabled());
            e->setValue(0.25);
            QTest::qWait(50);
            if (kind == Process::MillRough || kind == Process::Holes) shot(kind == Process::Holes ? "verktoysjekk_hull" : "verktoysjekk_grov");
            w->commitForms();
            const Milling& m = doc.state().processes.back().op.mill;
            QVERIFY2(m.toolCheck && m.checkTolerance == 0.25, qPrintable(processName(kind)));
            w->processPalette()->close();
        }
        const QString file = dir.filePath("check.ncam");
        QCOMPARE(doc.save(file), QString());
        Document again;
        QCOMPARE(again.load(file), QString());
        for (const ProcessTile& p : again.state().processes) QVERIFY(p.op.mill.toolCheck && p.op.mill.checkTolerance == 0.25);
        // The codes are in the machine definition.
        w->openMachine();
        Palette* mdd = w->machinePalette();
        auto *on = mdd->findChild<QCheckBox*>("toolCheck");
        auto *code = mdd->findChild<QLineEdit*>("checkCode");
        auto *wrong = mdd->findChild<QLabel*>("checkProblem");
        QVERIFY(on && code && wrong && on->isChecked());
        QCOMPARE(code->text(), QString("G136B1J9M1Q52"));
        auto* tabs = mdd->findChild<QTabWidget*>("machineTabs");
        for (int i = 0; i < tabs->count(); ++i) if (tabs->widget(i)->isAncestorOf(on)) tabs->setCurrentIndex(i);
        QVERIFY(on->isVisible() && !wrong->isVisible());
        QTest::qWait(50);
        shot("mdd_verktoysjekk");
        code->setText("G136B1J9M1Q52E0.5"); // E comes from the operation
        QVERIFY(wrong->isVisible());
        code->setText("G136 B1 I-9. J-9. M1 R.2 Q52 S1");
        QVERIFY(!wrong->isVisible());
        code->setText("G136B1J9M1Q52");
        // The codes that smooth the path are there too.
        auto *smoothOn = mdd->findChild<QLineEdit*>("smoothingCode"), *smoothOff = mdd->findChild<QLineEdit*>("smoothingOff");
        auto *smoothWrong = mdd->findChild<QLabel*>("smoothingProblem");
        QVERIFY(smoothOn && smoothOff && mdd->findChild<QCheckBox*>("smoothing")->isChecked());
        QCOMPARE(smoothOn->text() + " " + smoothOff->text(), QString("G61.1P# G64"));
        for (int i = 0; i < tabs->count(); ++i) if (tabs->widget(i)->isAncestorOf(smoothOn)) tabs->setCurrentIndex(i);
        QTest::qWait(50);
        shot("mdd_glatting");
        QVERIFY(!smoothWrong->isVisible());
        smoothOn->setText("G5.1 Q1 R#");
        QVERIFY(!smoothWrong->isVisible() && mdd->findChild<QSpinBox*>("smoothingLast")->isEnabled());
        smoothOn->setText("G8P1");
        QVERIFY(!smoothWrong->isVisible() && !mdd->findChild<QSpinBox*>("smoothingLast")->isEnabled());
        smoothOn->setText("G61.1P##");
        QVERIFY(smoothWrong->isVisible());
        smoothOn->setText("G61.1P#");
        mdd->close();
        // An older file for this machine has the check too, and one for another machine has not.
        for (const bool mill : {false, true}) {
            Machine m = mill ? fanucMill() : integrexMachine();
            QCOMPARE(saveMachine("old.mdd", m), QString());
            QCOMPARE(loadMachine("old.mdd"), std::optional(m));
            QFile f(machineFile("old.mdd"));
            QVERIFY(f.open(QIODevice::ReadOnly));
            QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
            f.close();
            for (const char* k : {"toolCheck", "checkBefore", "checkCode", "checkAfter", "checkTolerance", "smoothing", "smoothingCode", "smoothingOff", "smoothingFirst", "smoothingLast", "smoothingUsual"}) o.remove(QLatin1String(k));
            QVERIFY(f.open(QIODevice::WriteOnly) && f.write(QJsonDocument(o).toJson()) > 0);
            f.close();
            QCOMPARE(loadMachine("old.mdd"), std::optional(m));
            QVERIFY(QFile::remove(machineFile("old.mdd")));
        }
    }
    // An operation on the second spindle says so on its tile and in the simulation, and its menu is in groups.
    void secondSpindleIsNamed() {
        doc.edit("ops", [](State& s) {
            s.setup.stockDiameter = 64; s.setup.partLength = 60; s.setup.faceAllowance = 1;
            s.part = {{{0, 0}, {0, 20}, {-30, 20}, {-30, 30}, {-60, 30}, {-60, 0}}};
            s.tools[1].name = "CNMG <b>A&B</b>";
            Operation a; a.tile = 1; a.limits.zEnd = -50;
            Operation b = a; b.tile = 2; b.toolId = 1; b.side = Side::Sub; b.process = Process::Contour; b.limits.zEnd = -20; b.comment = "SISTE SIDE";
            s.operations = {a, b};
        });
        w->waitForPaths();
        auto* list = w->operationList();
        QCOMPARE(list->tile(1)->mark, QString());
        QCOMPARE(list->tile(2)->mark, QString("Motspindel"));
        QVERIFY(!list->tile(2)->title.contains("· 2"));
        QTest::qWait(50);
        shot("motspindel_fliser");
        list->setLarge(false);
        QTest::qWait(50);
        shot("motspindel_sma_fliser");
        list->setLarge(true);
        auto* text = w->simPalette()->findChild<QLabel*>("simText");
        w->simPalette()->open();
        w->setPlayback(2);
        QVERIFY(!text->text().contains("motspindel"));
        w->setPlayback(w->playbackLength() - 2);
        QTRY_VERIFY(text->text().contains("motspindel"));
        QVERIFY2(text->text().contains("&lt;b&gt;A&amp;B"), qPrintable(text->text())); // the name of the tool is text
        QTest::qWait(50);
        shot("motspindel_simulering");
        w->simPalette()->close();
        // The menu has the same lines in the same order as before, with lines between the groups.
        QStringList lines;
        QString gaps;
        QTimer::singleShot(200, this, [&] {
            auto* m = qobject_cast<QMenu*>(QApplication::activePopupWidget());
            if (!m) return;
            for (const QAction* a : m->actions()) { lines << (a->isSeparator() ? QStringLiteral("-") : a->text().section('\t', 0, 0)); if (a->text() == "Fjern hullene") gaps = a->toolTip(); }
            shot("operasjonsmeny");
            if (!m->toolTipsVisible()) gaps.clear();
            m->close();
        });
        QTest::mouseClick(list->canvas(), Qt::RightButton, {}, list->centre(2));
        QVERIFY(gaps.contains("tomme plasser"));
        const auto at = [&](const QString& t) { return lines.indexOf(t); };
        const auto before = [&](const QString& t) { return at(t) > 0 ? lines[at(t) - 1] : QString("?"); };
        QVERIFY2(at("Dupliser") > 0 && before("Dupliser") == "-" && before("Slett") == "-" && before("Verktøybane til geometri") == "-" && before("Deaktiver") == "-", qPrintable(lines.join(" | ")));
        QVERIFY(at("Simuler bare denne operasjonen") < at("Verktøybane til geometri") && at("Verktøybane til geometri") < at("Dupliser") && at("Dupliser") < at("Slett"));
        for (qsizetype i = 1; i < lines.size(); ++i) QVERIFY(lines[i] != "-" || lines[i - 1] != "-");
        // How fast the rapid moves are is in the machine definition, not a number in the text.
        QVERIFY(!helpFor(w->findChild<QLabel*>("totalTime"), {}, true).contains("20 m/min"));
    }
    // What the cube in the corner says: a lathe has a front, a back and X; on a milling machine Z is up.
    void sidesOfTheCube() {
        Viewer* v = w->viewer();
        QStringList sides = v->cubeTexts();
        sides.sort();
        QCOMPARE(sides, (QStringList{"Bak\n(Z-)", "Front\n(Z+)", "X+", "X-", "Y+", "Y-"}));
        doc.edit("part", [](State& s) { s.setup.stockDiameter = 60; s.setup.partLength = 90; s.part = cylinderStock(90, 50, 0, 0, 0); });
        v->setView(gp_Dir(0.45, 1, 0.55), gp_Dir(1, 0, 0));
        v->fitAll();
        shot("kube_dreiing");
        v->setView(gp_Dir(0, 0, 1), gp_Dir(1, 0, 0));
        shot("kube_front");
        v->setView(gp_Dir(-0.6, -1, -0.55), gp_Dir(1, 0, 0));
        shot("kube_under");
        v->setView(gp_Dir(0.45, 1, 0.55), gp_Dir(1, 0, 0));
    }
    // The origin of a coordinate system is typed as the part shows X. The plane itself has the radius.
    void originAsADiameter() {
        w->systems()->run("new");
        QCOMPARE(doc.state().activePlane, kStandardPlanes);
        const auto x = [&] { return doc.state().planes[static_cast<std::size_t>(kStandardPlanes)].origin.X(); };
        doc.edit("origin", [](State& s) { s.planes[static_cast<std::size_t>(kStandardPlanes)].origin = gp_Pnt(-12.3456789, 3, -7); });
        QString label;
        const auto edit = [&](std::optional<double> typed, const char* picture = nullptr) { // what the field had, and then OK
            double had = 0;
            label.clear();
            QTimer::singleShot(200, this, [&] {
                auto* d = qobject_cast<QDialog*>(QApplication::activeModalWidget());
                if (!d) return;
                if (auto* b = d->findChild<QDoubleSpinBox*>("originX")) {
                    had = b->value();
                    if (auto* l = qobject_cast<QLabel*>(static_cast<QFormLayout*>(d->layout())->labelForField(b))) label = l->text();
                    if (typed) b->setValue(*typed);
                }
                if (picture) shot(picture);
                d->accept();
            });
            w->systems()->run("cs_edit");
            return had;
        };
        QCOMPARE(edit({}, "nullpunkt_diameter"), -24.691);
        QCOMPARE(label, QString("Nullpunkt X⌀"));
        QVERIFY(std::abs(x() + 12.3456789) < 1e-12); // nothing was typed, so nothing was rounded
        edit(50);
        QCOMPARE(x(), 25.0);
        edit(-30); // the other side of the centre line
        QCOMPARE(x(), -15.0);
        QCOMPARE(edit({}), -30.0);
        QCOMPARE(doc.state().planes[static_cast<std::size_t>(kStandardPlanes)].origin.Y(), 3.0);
        QCOMPARE(doc.state().planes[static_cast<std::size_t>(kStandardPlanes)].origin.Z(), -7.0);
        doc.edit("radius", [](State& s) { s.setup.diameters = false; });
        QCOMPARE(edit(20), -15.0);
        QCOMPARE(label, QString("Nullpunkt X (radius)"));
        QCOMPARE(x(), 20.0);
        // The same on the second spindle, where Z goes the other way.
        doc.edit("second", [](State& s) { s.setup.diameters = true; s.planes[static_cast<std::size_t>(kStandardPlanes)].second = true; });
        QCOMPARE(edit(44), 40.0);
        QCOMPARE(edit({}), 44.0);
        // What the mouse points at below the centre line is a diameter too, with the side after it.
        doc.edit("main", [](State& s) { s.activePlane = 0; });
        const auto line = [&] { for (const QLabel* l : w->statusBar()->findChildren<QLabel*>()) if (l->text().startsWith("Z ")) return l->text(); return QString(); };
        emit w->viewer()->cursorMoved({-12, -20});
        QCOMPARE(line(), QString("Z -12.000   X ⌀40.000 (X-)"));
        emit w->viewer()->cursorMoved({-12, 20});
        QCOMPARE(line(), QString("Z -12.000   X ⌀40.000"));
        emit w->viewer()->cursorMoved({-12, -0.0001});
        QCOMPARE(line(), QString("Z -12.000   X ⌀0.000"));
        doc.edit("radius", [](State& s) { s.setup.diameters = false; });
        emit w->viewer()->cursorMoved({-12, -20});
        QCOMPARE(line(), QString("Z -12.000   X R-20.000"));
    }
    // A palette that belongs below another one comes out from under it, until the user has put it somewhere.
    void aPaletteBelowAnother() {
        for (const char* name : {"OVER", "BELOW"}) QSettings().remove(QString("palettes/") + name);
        Palette over("OVER", w.get()), below("BELOW", w.get());
        for (Palette* p : {&over, &below}) { auto* l = new QLabel("…"); l->setFixedSize(220, 120); p->body()->addWidget(l); p->place({450, 196}); }
        below.under(&over);
        below.open(); // first, as from the menu
        over.open();
        QTRY_VERIFY(!over.geometry().intersects(below.geometry()));
        QVERIFY(below.y() >= over.geometry().bottom() && below.x() == over.x());
        for (auto* l : over.findChildren<QLabel*>()) if (l->text() == "…") l->setFixedSize(220, 260); // it gets higher
        QTRY_VERIFY(over.height() > 260);
        QTRY_VERIFY(!over.geometry().intersects(below.geometry()));
        // The user drags it on to the other one. There it stays.
        const auto send = [&](QEvent::Type type, QPoint at) { QMouseEvent e(type, QPointF(20, 10), QPointF(at), type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton, Qt::LeftButton, Qt::NoModifier); QApplication::sendEvent(&below, &e); };
        const QPoint from = below.pos() + QPoint(20, 10), to = over.pos() + QPoint(60, 50);
        send(QEvent::MouseButtonPress, from);
        send(QEvent::MouseMove, to);
        send(QEvent::MouseButtonRelease, to);
        const QPoint put = below.pos();
        QVERIFY(over.geometry().intersects(below.geometry()));
        over.close();
        over.open();
        below.close();
        below.open();
        QTest::qWait(50);
        QCOMPARE(below.pos(), put);
        QSettings().remove("palettes/BELOW");
    }
    void chucksHomeAndTransfer() {
        doc.edit("part", [](State& s) {
            s.setup.partLength = 100; s.setup.stockDiameter = 120; s.setup.faceAllowance = 0; s.setup.backAllowance = 35;
            s.tools = testTools();
            s.part = cylinderStock(100, 110, 0, 0, 0);
            Operation o; o.process = Process::Contour; o.tile = 1; o.limits.zEnd = -60;
            s.operations = {o};
        });
        w->openSetup();
        auto* tabs = w->setupPalette()->findChild<QTabWidget*>("setupTabs");
        QVERIFY(tabs);
        tabs->setCurrentIndex(1);
        auto* page = tabs->findChild<QWidget*>("chuckPage0");
        QVERIFY(page && tabs->findChild<QWidget*>("chuckPage1"));
        page->findChild<QCheckBox*>("on")->setChecked(true);
        auto* chuck = page->findChild<QComboBox*>("chuck");
        QCOMPARE(chuck->currentText(), QString("12\"")); // the first one the MDD has for this spindle
        QCOMPARE(chuck->count(), 2);
        QCOMPARE(page->findChild<QDoubleSpinBox*>("front")->value(), -115.0);
        QCOMPARE(page->findChild<QDoubleSpinBox*>("diameter")->value(), 120.0);
        shot("chuck");
        page->findChild<QPushButton*>("further")->click();
        QVERIFY(page->findChild<QCheckBox*>("innerOn")->isChecked());
        QCOMPARE(page->findChild<QDoubleSpinBox*>("inner")->value(), 46.0);
        page->findChild<QCheckBox*>("innerOn")->setChecked(false);
        // A jaw with a place of its own moves as far as the others, and the same way.
        page->findChild<QCheckBox*>("each")->setChecked(true);
        auto* places = page->findChild<QTableWidget*>("places");
        places->item(0, 0)->setText("50");
        page->findChild<QPushButton*>("closer")->click();
        QCOMPARE(places->item(0, 0)->text(), QString("49"));
        QCOMPARE(page->findChild<QDoubleSpinBox*>("inner")->value(), 44.0);
        places->item(0, 0)->setText("");
        page->findChild<QCheckBox*>("each")->setChecked(false);
        page->findChild<QCheckBox*>("innerOn")->setChecked(false);
        tabs->findChild<QRadioButton*>("spindle1")->setChecked(true);
        auto* second = tabs->findChild<QWidget*>("chuckPage1");
        second->findChild<QCheckBox*>("on")->setChecked(true);
        auto* jaws = second->findChild<QComboBox*>("jaws");
        jaws->setCurrentIndex(4);
        emit jaws->activated(4);
        second->findChild<QSpinBox*>("count")->setValue(6);
        second->findChild<QCheckBox*>("each")->setChecked(true);
        shot("chuck_segment");
        second->findChild<QCheckBox*>("each")->setChecked(false);
        tabs->setCurrentIndex(2);
        auto* home = tabs->findChild<QCheckBox*>("homeZOn");
        QVERIFY(home);
        home->setChecked(true);
        tabs->findChild<QDoubleSpinBox*>("homeZ")->setValue(-300);
        shot("hjemposisjon");
        w->setupPalette()->close();
        QCOMPARE(doc.state().setup.chucking[1].jaws, JawKind::Segment);
        QCOMPARE(doc.state().setup.chucking[1].chuck, std::string("10"));
        QVERIFY(doc.state().setup.home.zOn && !doc.state().setup.home.xOn);

        // The angles of the jaws are seen from their own spindle, so 90 degrees is down at the second one.
        const auto chucks = doc.state().setup.chucking;
        for (const std::size_t i : {std::size_t{0}, std::size_t{1}}) {
            doc.edit("one jaw", [&](State& s) {
                s.setup.chucking = chucks;
                s.setup.chucking[1 - i].on = false;
                Chucking& c = s.setup.chucking[i];
                c.on = true; c.jaws = JawKind::Hard; c.fitJaws(200); c.count = 1; c.each = false; c.angle = 90;
            });
            w->waitForPaths();
            double y = 0; // of the jaw; the bodies of both chucks are round
            for (std::size_t k = 0; k < w->viewer()->chuckParts(); ++k) { const Bnd_Box b = w->viewer()->chuckBox(k); if (const double mid = (b.CornerMin().Y() + b.CornerMax().Y()) / 2; std::abs(mid) > std::abs(y)) y = mid; }
            QVERIFY2(i ? y < -10 : y > 10, qPrintable(QString::number(y)));
        }
        doc.edit("jaws", [&](State& s) { s.setup.chucking = chucks; });
        // The chuck is in the simulation, and red where the tool goes into it.
        w->waitForPaths();
        QVERIFY2(w->results()[0].problems.empty(), w->results()[0].problems.empty() ? "" : w->results()[0].problems[0].c_str());
        w->setPlayback(w->playbackLength() / 2);
        w->viewer()->fitAll();
        shot("chuck_simulering");
        doc.edit("jaws", [](State& s) { s.setup.chucking[0].front = -50; });
        w->waitForPaths();
        QVERIFY(std::ranges::find(w->results()[0].problems, "The tool hits the chuck or the jaws.") != w->results()[0].problems.end());
        w->setPlayback(3);
        shot("chuck_treff");
        w->simPalette()->close();
        doc.edit("jaws", [](State& s) { s.setup.chucking[0].front.reset(); });

        // The utility gives the part to the second spindle; W is suggested from the chucks.
        w->newProcess(1);
        shot("ny_prosess_utility");
        w->newPalette()->close();
        w->placeProcess(Process::Transfer, 1);
        auto* form = w->processPalette();
        QVERIFY(form->isVisible());
        form->findChild<QPushButton*>("suggest")->click();
        auto* at = form->findChild<QDoubleSpinBox*>("transferW");
        // Noses: 115 + 50 + 110 behind Z0 on the main spindle, and -20 + 50 + 100 in front of it on the second.
        QCOMPARE(at->value(), 275.0 + 130 - 1500 + 10);
        shot("overforing");
        w->processPalette()->close();
        QVERIFY(w->doIt());
        QCOMPARE(doc.state().operations.size(), 2u);
        QVERIFY(doc.state().operations[1].process == Process::Transfer);
        doc.edit("back", [](State& s) { Operation o = s.operations[0]; o.tile = 3; o.side = Side::Sub; o.process = Process::Rough; o.approach = Approach::Face; o.limits.zEnd = 0; s.operations.push_back(o); });
        w->waitForPaths();
        QVERIFY2(w->results()[2].error.empty(), w->results()[2].error.c_str());
        // A transfer is two steps, and the whole part is in the second spindle after it.
        const int moves = static_cast<int>(w->results()[0].path.moves.size());
        w->setPlayback(moves + 1);
        w->viewer()->fitAll();
        shot("overforing_mote");
        QVERIFY(w->results()[1].stocks[0].empty() && std::abs(area(w->results()[1].stocks[1]) - area(w->results()[0].stocks[0])) < 1e-6);
        w->setPlayback(moves + 2);
        QVERIFY(w->viewer()->atSecond());
        w->setPlayback(w->playbackLength() - 4);
        w->viewer()->fitAll();
        shot("andre_spindel");
        w->simPalette()->close();
        doc.edit("quiet", [](State& s) { for (Chucking& c : s.setup.chucking) c.grip = 5; });
        w->waitForPaths();
        for (const auto& r : w->results()) for (const auto& p : r.problems) QFAIL(p.c_str());
        const QString nc = dir.filePath("overforing.EIA");
        QVERIFY(w->post(nc));
        QFile f(nc);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QString text = QString::fromUtf8(f.readAll()).remove('\r');
        QVERIFY2(text.contains("M306\nM540\nG0G53W-1085.\nM508\n") && text.contains("G53X0.Y0.\nG53Z-300.\n"), qPrintable(text));

        // Everything comes back from the file.
        const State before = doc.state();
        const QString file = dir.filePath("chuck.ncam");
        QCOMPARE(doc.save(file), QString());
        doc.reset();
        QCOMPARE(doc.load(file), QString());
        QCOMPARE(doc.state().setup, before.setup);
        QVERIFY(doc.state().operations == before.operations);

        // The MDD decides how many spindles there are.
        w->openMachine();
        shot("mdd_spindler");
        w->machinePalette()->findChild<QTabWidget*>("machineTabs")->setCurrentIndex(1);
        shot("mdd_chucker");
        w->machinePalette()->findChild<QTableWidget*>("chucks")->item(3, 5)->setCheckState(Qt::Checked);
        w->machinePalette()->findChild<QComboBox*>("spindles")->setCurrentIndex(0);
        w->machinePalette()->close();
        QCOMPARE(loadMachine(doc.state().setup.machine), std::optional(w->machine()));
        QCOMPARE(w->machine().spindles, 1);
        w->waitForPaths();
        QCOMPARE(w->results()[1].error, std::string("The machine has only one spindle (MDD)."));
        w->openSetup();
        QVERIFY(!w->setupPalette()->findChild<QWidget*>("chuckPage1"));
        w->setupPalette()->close();
        w->openMachine(); // back to two for the other tests
        w->machinePalette()->findChild<QComboBox*>("spindles")->setCurrentIndex(1);
        w->machinePalette()->close();
    }

    // What is known about the speed of the spindle holds every new process, and turns the others red.
    void largestSpindleSpeed() {
        draw({line(0, 80, -60, 80)});
        doc.edit("part", [](State& s) { s.setup.stockDiameter = 83; s.setup.partLength = 60; s.setup.faceAllowance = 1; s.setup.chucking[0].on = true; s.setup.chucking[0].chuck = "12"; });
        w->openMachine();
        Palette* mdd = w->machinePalette();
        mdd->findChild<QDoubleSpinBox*>("mainRpm")->setValue(3300);
        mdd->findChild<QTabWidget*>("machineTabs")->setCurrentIndex(0);
        QTest::qWait(50);
        shot("turtall_mdd");
        auto* chucks = mdd->findChild<QTableWidget*>("chucks");
        for (int r = 0; r < chucks->rowCount(); ++r) if (chucks->item(r, 0)->data(Qt::UserRole).toString() == "12") chucks->item(r, 6)->setText("1000");
        mdd->findChild<QTabWidget*>("machineTabs")->setCurrentIndex(2);
        QTest::qWait(50);
        shot("turtall_chucker");
        mdd->close();
        QCOMPARE(w->machine().turnRpm[0], 3300.0);
        QCOMPARE(w->machine().chuck("12")->maxRpm, 1000.0);
        QCOMPARE(loadMachine(doc.state().setup.machine), std::optional(w->machine()));
        // A new process gets no more than that, and says why.
        w->placeTool(7, 1);
        w->placeProcess(Process::Contour, 1);
        auto* form = w->processPalette();
        auto *most = form->findChild<QDoubleSpinBox*>("maxRpm");
        auto* says = form->findChild<QLabel*>("rpmLimit");
        QCOMPARE(most->value(), 1000.0);
        QVERIFY(says->isVisible() && says->text().contains("1000"));
        most->setValue(1500);
        QCOMPARE(says->property("look").toString(), QString("problem"));
        doc.edit("jaws", [](State& s) { s.setup.chucking[0].maxRpm = 700; }); // the form follows while it is open
        QVERIFY(form->isVisible() && says->text().contains("700"));
        doc.edit("jaws", [](State& s) { s.setup.chucking[0].maxRpm = 0; });
        QVERIFY(says->text().contains("1000"));
        QTest::qWait(50);
        shot("turtall_prosess");
        w->viewer()->select({1});
        form->close();
        QVERIFY(w->doIt());
        w->waitForPaths();
        QVERIFY(std::ranges::contains(w->results()[0].problems, "The spindle speed is higher than the chuck is made for (MDD)."));
        // The limit for this clamping is in the document, and is saved with the part.
        w->openSetup();
        auto* page = w->setupPalette()->findChild<QWidget*>("chuckPage0");
        page->findChild<QDoubleSpinBox*>("clampRpm")->setValue(800);
        QVERIFY(page->findChild<QLabel*>("lowestRpm")->text().contains("800"));
        for (auto* tabs : w->setupPalette()->findChildren<QTabWidget*>()) for (int i = 0; i < tabs->count(); ++i) if (tabs->widget(i)->isAncestorOf(page)) tabs->setCurrentIndex(i);
        QTest::qWait(50);
        shot("turtall_chuck_og_bakker");
        w->setupPalette()->close();
        QCOMPARE(doc.state().setup.chucking[0].maxRpm, 800.0);
        w->waitForPaths();
        QVERIFY(std::ranges::contains(w->results()[0].problems, "The spindle speed is higher than the largest one for this clamping."));
        const QString file = dir.filePath("turtall.ncam");
        QCOMPARE(doc.save(file), QString());
        QCOMPARE(doc.load(file), QString());
        QCOMPARE(doc.state().setup.chucking[0].maxRpm, 800.0);
        const QString start = dir.filePath("standard.ncam"); // a new part has other jaws and other work
        QCOMPARE(doc.saveDefault(start), QString());
        { Document d; QCOMPARE(d.load(start), QString()); QCOMPARE(d.state().setup.chucking[0].maxRpm, 0.0); }
        doc.edit("slower", [](State& s) { s.operations[0].maxRpm = 800; });
        w->waitForPaths();
        QVERIFY2(w->results()[0].problems.empty(), w->results()[0].problems.empty() ? "" : w->results()[0].problems[0].c_str());
        // In the table a speed is a number or nothing, and a field is emptied to take the limit away.
        w->openMachine();
        chucks = mdd->findChild<QTableWidget*>("chucks");
        mdd->findChild<QTabWidget*>("machineTabs")->setCurrentIndex(2);
        for (const auto& [typed, rpm] : {std::pair{"2 x", 1000.0}, {"", 0.0}, {"2500", 2500.0}}) {
            int row = 0;
            for (int r = 0; r < chucks->rowCount(); ++r) if (chucks->item(r, 0)->data(Qt::UserRole).toString() == "12") row = r;
            chucks->setCurrentCell(row, 6);
            chucks->editItem(chucks->item(row, 6));
            auto* cell = chucks->findChild<QDoubleSpinBox*>();
            QVERIFY(cell);
            cell->findChild<QLineEdit*>()->setText(typed);
            if (rpm == 0) { QTest::qWait(50); shot("turtall_celle"); }
            QTest::keyClick(cell, Qt::Key_Return);
            QTest::qWait(20);
            QCOMPARE(chucks->item(row, 6)->text(), rpm > 0 ? QString::number(rpm) : QString());
        }
        auto* most0 = mdd->findChild<QDoubleSpinBox*>("mainRpm");
        mdd->findChild<QTabWidget*>("machineTabs")->setCurrentIndex(0);
        most0->setFocus();
        most0->findChild<QLineEdit*>()->clear();
        QTest::keyClick(most0, Qt::Key_Return);
        QCOMPARE(most0->value(), 0.0);
        mdd->close();
        // Back for the other tests.
        w->openMachine();
        mdd->findChild<QDoubleSpinBox*>("mainRpm")->setValue(0);
        for (int r = 0; r < mdd->findChild<QTableWidget*>("chucks")->rowCount(); ++r) mdd->findChild<QTableWidget*>("chucks")->item(r, 6)->setText("");
        mdd->close();
        QCOMPARE(w->machine().chuck("12")->maxRpm, 0.0);
    }
    // Yellow is for what should be looked at: on the tile, in the simulation and before the program is made.
    void notesAreSeen() {
        draw({line(0, 80, -60, 80)});
        doc.edit("part", [](State& s) {
            s.setup.stockDiameter = 83; s.setup.partLength = 60; s.setup.faceAllowance = 1;
            s.part = {{{0, 0}, {0, 40}, {-60, 40}, {-60, 0}}};
            Operation a; a.process = Process::Contour; a.tile = 1; a.toolId = 1;
            Operation b = a; b.tile = 2; b.feed = 2.5;
            Operation c; c.process = Process::Code; c.tile = 3; c.code = "M0";
            s.operations = {a, b, c};
        });
        w->waitForPaths();
        for (const auto& r : w->results()) QVERIFY2(r.error.empty() && r.problems.empty(), (r.error + (r.problems.empty() ? "" : r.problems[0])).c_str());
        QVERIFY(w->results()[0].path.notes.empty() && w->results()[1].path.notes.size() == 1);
        // The sign is at the bottom left of the tile, in the colour for warnings.
        auto* list = w->operationList();
        const auto signs = [&](int tile) {
            const QImage all = list->canvas()->grab().toImage().convertToFormat(QImage::Format_RGB32);
            const double k = all.devicePixelRatio();
            const QPoint mid = list->centre(tile);
            int n = 0;
            for (int y = 0; y < 30; ++y) for (int x = 0; x < 24; ++x) { const QColor c(all.pixel(static_cast<int>(x * k), static_cast<int>((mid.y() + y) * k))); if (c.red() - c.blue() > 60) ++n; } // yellow, also where the line is thin
            return n;
        };
        QTest::qWait(50);
        shot("merknader_fliser");
        QCOMPARE(signs(1), 0);
        QVERIFY(signs(2) > 5);
        list->setLarge(false); // also where there is room for one line only
        QTest::qWait(50);
        shot("merknader_sma_fliser");
        {
            const QImage all = list->canvas()->grab().toImage().convertToFormat(QImage::Format_RGB32);
            const auto yellow = [&](int tile) { int n = 0; const double k = all.devicePixelRatio(); const QPoint mid = list->centre(tile); for (int y = -12; y < 12; ++y) for (int x = all.width() / 2; x < all.width() - 40 * k; ++x) { const QColor c(all.pixel(x, static_cast<int>((mid.y() + y) * k))); if (c.red() - c.blue() > 60) ++n; } return n; };
            QCOMPARE(yellow(1), 0);
            QVERIFY(yellow(2) > 5);
        }
        list->setLarge(true);
        auto* notes = w->postPalette()->findChild<ScrolledText*>("postNotes");
        const auto said = [&] { QTextDocument d; d.setHtml(notes->text()); return d.toPlainText(); };
        QVERIFY(said().contains("Operasjon 2:") && !said().contains("Operasjon 1:"));
        QVERIFY(said().contains("operasjon 3"));
        w->postPalette()->open();
        QTest::qWait(100);
        shot("merknader_post");
        auto* which = [&] { for (auto* b : w->postPalette()->findChildren<QComboBox*>()) if (b->count() == 2 && b->itemText(1) == QApplication::translate("MainWindow", "Selected operations")) return b; return static_cast<QComboBox*>(nullptr); }();
        which->setCurrentIndex(1); // only what goes into the program
        list->select({1});
        QVERIFY(!said().contains("Operasjon 2") && !said().contains("operasjon 3"));
        list->select({2});
        QVERIFY(said().contains("Operasjon 2"));
        which->setCurrentIndex(0);
        // Many of them can be scrolled, with what is wrong first.
        doc.edit("many", [](State& s) { const Operation b = s.operations[1]; for (int i = 4; i < 16; ++i) { s.operations.push_back(b); s.operations.back().tile = i; } s.operations.back().limits.zStart = -500; s.operations.back().toolId = 0; s.operations.back().process = Process::Thread; });
        QVERIFY(said().startsWith(QApplication::translate("MainWindow", "Calculating"))); // nothing old is shown
        w->waitForPaths();
        // What is said of many operations comes once.
        QVERIFY2(said().startsWith("▲ Operasjon 15:") && said().count("Operasjon 2, 4-14: ") == 1 && said().count("Operasjon") == 2, qPrintable(said()));
        QVERIFY(said().indexOf("▲ Ikke kontrollert") > 0 && notes->text().count(theme().warn.name()) == 2); // that is not to be overlooked
        QVERIFY(notes->height() <= 170);
        QTest::qWait(100);
        shot("merknader_mange");
        // The numbers go to the operations. When only some are posted, the selection is which ones, and it stays.
        const auto follow = [&](const QString& number) {
            const auto m = QRegularExpression("<a href='([^']+)'[^>]*>" + number + "</a>").match(notes->text());
            if (m.hasMatch()) emit notes->findChild<QLabel*>()->linkActivated(m.captured(1));
            return m.hasMatch();
        };
        QVERIFY(follow("15"));
        QCOMPARE(list->selection(), (std::set<int>{15}));
        QVERIFY(follow("4-14"));
        QCOMPARE(list->selection(), (std::set<int>{4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14}));
        which->setCurrentIndex(1);
        list->select({2, 15});
        QVERIFY(follow("2"));
        QCOMPARE(list->selection(), (std::set<int>{2, 15}));
        which->setCurrentIndex(0);
        QVERIFY(!w->simPalette()->isVisible()); // there is nothing to see there
        w->postPalette()->close();
        w->setPlayback(static_cast<int>(w->results()[0].path.moves.size()) + 2);
        QTest::qWait(100);
        QVERIFY(w->simPalette()->findChild<QLabel*>("simText")->text().contains("neseradien"));
        shot("merknader_simulering");
        w->simPalette()->close();
    }
    void linesAndStopsAroundAnOperation() {
        doc.edit("part", [](State& s) {
            s.pen().shape({line(0, 40, -60, 40)});
            s.setup.comment = "Rev A\nOppspenning 1";
            Operation o; o.process = Process::Drill; o.tile = 1; o.css = false; o.depth = 20; o.limits.zStart = 0;
            for (int i = 0; i < static_cast<int>(s.tools.size()); ++i) if (s.tools[static_cast<std::size_t>(i)].kind == ToolKind::Drill) o.toolId = i;
            o.textBefore = "(FOER)"; o.textAfter = "(ETTER)"; o.stop = 2;
            s.operations = {o};
        });
        const QString f = dir.filePath("stopp.EIA");
        QVERIFY(w->post(f));
        QFile r(f);
        QVERIFY(r.open(QIODevice::ReadOnly));
        const QString text = QString::fromUtf8(r.readAll()).remove('\r');
        QVERIFY2(text.contains("( REV A )\n( OPPSPENNING 1 )"), qPrintable(text));
        QVERIFY(text.indexOf("(FOER)") < text.indexOf("M6"));
        QVERIFY2(text.contains("(ETTER)\nM0\n"), qPrintable(text));
        QVERIFY(!text.contains("M131")); // no coolant was chosen
        // The lines are kept with the part. Two kinds of milling have a number with nearly the same name.
        doc.edit("mills", [](State& s) {
            Operation o; o.process = Process::MillRough; o.textBefore = "M98 P100"; o.textAfter = "M99"; o.mill.before = 20; o.tile = 2;
            s.operations.push_back(o);
            o.process = Process::MillDynamic; o.tile = 3;
            s.operations.push_back(o);
        });
        const QString part = dir.filePath("linjer.ncam");
        QCOMPARE(doc.save(part), QString());
        Document again;
        QCOMPARE(again.load(part), QString());
        for (std::size_t i : {1, 2}) { const Operation& o = again.state().operations[i]; QCOMPARE(o.textBefore, std::string("M98 P100")); QCOMPARE(o.textAfter, std::string("M99")); QCOMPARE(o.mill.before, 20.0); }
        QFile old(part);
        QVERIFY(old.open(QIODevice::ReadOnly));
        const QByteArray older = old.readAll().replace("\"before\"", "\"gone\"").replace("\"toolBefore\"", "\"before\"");
        QVERIFY(put(part, older));
        QCOMPARE(again.load(part), QString());
        QCOMPARE(again.state().operations[1].mill.before, 20.0);
    }
    // Something new does not get the number or the name of something that is gone: what still looks for that would take it.
    void numbersAndNamesAreNotUsedAgain() {
        doc.edit("circle", [](State& s) {
            s.setup.partLength = 60; s.setup.stockDiameter = 80;
            Tool t; t.kind = ToolKind::Mill; t.number = t.tile = 41; t.diameter = 6; t.setMillForm(MillForm::End); t.fitHolder();
            s.tools.push_back(t);
            s.activePlane = 1;
            s.pen().shape(rectangleShape({0, 0}, 40, 40, 0));
            Operation o; o.process = Process::MillContour; o.tile = 1; o.toolId = static_cast<int>(s.tools.size()) - 1; o.css = false;
            for (const Element& e : s.sketch.items) if (e.feature()) o.features.push_back(e.id);
            s.operations = {o};
        });
        const auto shape = doc.state().operations[0].line;
        QVERIFY(!shape.empty());
        const std::set<int> gone(doc.state().operations[0].features.begin(), doc.state().operations[0].features.end());
        doc.edit("erase", [&](State& s) { s.sketch.erase({gone.begin(), gone.end()}); });
        QVERIFY(doc.state().sketch.items.empty());
        const QString part = dir.filePath("numre.ncam");
        QCOMPARE(doc.save(part), QString());
        for (const bool older : {false, true}) {
            if (older) { QFile f(part); QVERIFY(f.open(QIODevice::ReadOnly)); const QByteArray b = f.readAll().replace("\"nextId\"", "\"unknown\""); f.close(); QVERIFY(put(part, b)); }
            QCOMPARE(doc.load(part), QString());
            doc.edit("other", [](State& s) { s.activePlane = 1; s.pen().shape(rectangleShape({0, 0}, 10, 10, 0)); });
            for (const Element& e : doc.state().sketch.items) QVERIFY(!gone.contains(e.id));
            QVERIFY(doc.state().operations[0].line == shape);
        }
        // And the names of the coordinate systems.
        doc.reset();
        const auto names = [&] { std::set<std::string> n; for (const Cs& p : doc.state().planes) n.insert(p.name); return n.size(); };
        w->systems()->run("new");
        w->systems()->run("new");
        doc.edit("gone", [](State& s) { s.activePlane = 0; s.planes.erase(s.planes.begin() + 6); });
        w->systems()->run("new");
        QCOMPARE(names(), doc.state().planes.size());
        doc.edit("locked", [](State& s) {
            s.activePlane = 0;
            s.planes.resize(6);
            Operation o; o.process = Process::Holes; o.tile = 1; o.mill.typedPlaces = o.mill.ownAim = true; o.mill.plane = o.mill.aimPlane = MillPlane::Around; o.mill.aimName = "CS 7"; o.mill.aimAngle = 30; o.mill.holes = {{-10, 0, 30}};
            s.operations = {o};
        });
        w->systems()->run("new");
        QCOMPARE(doc.state().operations[0].mill.aimAngle, 30.0);
        QCOMPARE(doc.state().operations[0].mill.holes[0].angle, 30.0);
        doc.edit("turned", [](State& s) {
            s.operations.clear();
            s.activePlane = 6;
            s.pen().shape({line(5, 5, 6, 6)});
            for (const double by : {30., 60.}) { gp_Trsf turn; turn.SetRotation(gp_Ax1(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)), radians(by)); s.transformGeometry({s.sketch.items.front().id}, turn, true); }
        });
        QVERIFY(doc.state().planes.size() > 8);
        QCOMPARE(names(), doc.state().planes.size());
    }

    void expertDrawsAShape() {
        ExpertPalette* e = w->geometry()->expert();
        w->geometry()->press("expert");
        QVERIFY(e->isVisible());
        ExpertRow start, up, back, fillet;
        start.epH = 0; start.epV = 0;
        up.epH = 0; up.epV = 20;
        fillet.type = RowType::Fillet; fillet.angle = 3;
        back.epH = -40; back.epV = 20;
        e->setRow(0, start);
        e->setRow(1, up);
        e->setRow(2, fillet);
        e->setRow(3, back);
        shot("expert");
        auto* table = static_cast<QWidget*>(e)->findChild<QTableWidget*>();
        const auto heading = [&](int c) { return table->horizontalHeaderItem(c)->text(); };
        QCOMPARE(table->item(0, 1)->text(), QString("Start"));
        QCOMPARE(table->item(1, 1)->text(), QString("L2"));
        QVERIFY(heading(3).endsWith("X⌀"));
        // The fifth column is for the angle of a line and for the radius of what is round.
        table->setCurrentCell(1, 2);
        QCOMPARE(heading(4), QString("Vinkel"));
        table->setCurrentCell(2, 4);
        QCOMPARE(heading(4), QString("Radius"));
        table->setCurrentCell(1, 2);
        QVERIFY(e->finish());
        e->close();
        const auto s = doc.state().sketch.shapes(1);
        QCOMPARE(s.size(), 1u);
        QCOMPARE(std::ranges::count_if(s[0], [](const Segment& g) { return g.center.has_value(); }), 1);
        QVERIFY(distance(s[0].back().b, {-40, 20}) < 1e-6 || distance(s[0].front().a, {-40, 20}) < 1e-6);
    }

    void expertKeepsWhatItIsGiven() {
        ExpertPalette* e = w->geometry()->expert();
        QWidget* form = e;
        const auto reset = [&] { e->close(); doc.reset(); w->geometry()->press("expert"); };
        // An answer to a question that is no longer asked does nothing.
        reset();
        ExpertRow start, line, arc;
        start.epH = -20; start.epV = 0;
        line.angle = 0;
        arc.type = RowType::Ccw; arc.angle = 10; arc.lpH = 0; arc.lpV = 0; arc.epH = 0; arc.epV = 10;
        e->setRow(0, start); e->setRow(1, line); e->setRow(2, arc);
        QCOMPARE(w->geometry()->pending(), 2);
        ExpertRow full; full.epH = 0; full.epV = 10;
        e->setRow(1, full);
        QCOMPARE(w->geometry()->pending(), 0);
        const auto rows = e->rows().size();
        e->pick(1, 1);
        e->pick(7, 0);
        QCOMPARE(e->rows().size(), rows);
        QVERIFY(!e->rows()[1].pick);
        // Rows that are not finished are not thrown away.
        reset();
        ExpertRow zero, up, round, next;
        zero.epH = 0; zero.epV = 0;
        up.epH = 0; up.epV = 20;
        round.type = RowType::Ccw; round.angle = 5;
        next.length = 12;
        e->setRow(0, zero); e->setRow(1, up); e->setRow(2, round); e->setRow(3, next);
        QVERIFY(!e->finish());
        QCOMPARE(e->rows().size(), 4u);
        QVERIFY(doc.state().sketch.items.empty());
        round.epH = -5; round.epV = 25;
        next.length.reset(); next.epH = -30; next.epV = 25;
        e->setRow(2, round); e->setRow(3, next);
        QVERIFY(e->finish());
        QCOMPARE(doc.state().sketch.shapes(1).size(), 1u);
        // A shape that is loaded keeps its place, and takes a new number.
        reset();
        doc.edit("front", [](State& s) {
            s.activePlane = 1;
            Sketch& pen = s.pen();
            pen.depth = -5;
            for (const int id : pen.shape(rectangleShape({0, 0}, 40, 20, 0))) pen.find(id)->rapid = true;
            s.sketch.depth = 0;
            s.activePlane = 0;
        });
        const auto feature = [&] { return std::ranges::find_if(doc.state().sketch.items, [](const Element& k) { return k.feature(); })->id; };
        e->load(feature());
        QCOMPARE(doc.state().activePlane, 1);
        auto* table = form->findChild<QTableWidget*>();
        QCOMPARE(table->horizontalHeaderItem(2)->text().section(' ', -1), QString("H"));
        int row = 1; // the first line along H
        while (std::abs(*e->rows()[static_cast<std::size_t>(row)].epV - *e->rows()[static_cast<std::size_t>(row) - 1].epV) > 1e-6) ++row;
        const double end = *e->rows()[static_cast<std::size_t>(row)].epH;
        table->item(row, 2)->setText(QString::number(end * 1.5));
        const ExpertRow& changed = e->rows()[static_cast<std::size_t>(row)];
        QVERIFY(std::abs(*changed.epH - end * 1.5) < 1e-9 && changed.epV && !changed.angle && !changed.length);
        const ExpertRow& follows = e->rows()[static_cast<std::size_t>(row) + 1];
        QVERIFY(follows.type == RowType::Close || (follows.epH && follows.length && *follows.length > 20.1)); // it leans now, and says so
        QVERIFY(e->finish());
        QCOMPARE(doc.state().sketch.shapes(1).size(), 1u);
        for (const Element& k : doc.state().sketch.items) { QCOMPARE(k.plane, 1); QCOMPARE(k.depth, -5.0); if (k.feature()) QVERIFY(k.rapid); }
        // The last row of an open shape is not thrown away when it no longer fits the one before.
        reset();
        doc.edit("open", [](State& s) { s.activePlane = 0; s.pen().shape({{{5, 15}, {0, 10}, Point{0, 15}, false}, {{0, 10}, {-20, 10}, {}, false}, {{-20, 10}, {-25, 15}, Point{-20, 15}, false}}); });
        e->load(feature());
        QCOMPARE(e->rows().size(), 4u);
        QVERIFY(e->rows()[2].type == RowType::Line);
        table->item(2, 3)->setText("24");
        QVERIFY(!e->finish());
        QCOMPARE(std::ranges::count_if(doc.state().sketch.items, [](const Element& k) { return k.feature(); }), 3);
        // A shape stays in its own coordinate system, also when another one is chosen before it is finished.
        reset();
        doc.edit("front", [](State& s) { s.activePlane = 1; s.pen().shape(rectangleShape({0, 0}, 40, 20, 0)); s.activePlane = 0; });
        e->load(feature());
        doc.undo();
        QCOMPARE(doc.state().activePlane, 0);
        QVERIFY(e->finish());
        for (const Element& k : doc.state().sketch.items) QCOMPARE(k.plane, 1);
        // A curve is not a line, so it stays as it is.
        reset();
        doc.edit("curve", [](State& s) { s.pen().curve(ellipseShape({0, 0}, 20, 10)); });
        e->load(feature());
        e->finish();
        QCOMPARE(doc.state().sketch.find(feature())->kind, Kind::Curve);
        e->close();
    }
    void drawingFollowsItsForm() {
        Viewer* v = w->viewer();
        GeometryUi* g = w->geometry();
        const auto click = [&](Point p, Qt::MouseButton b = Qt::LeftButton) { const QPoint at = v->onScreen(doc.state().plane().at(p)); QTest::mouseMove(v, at); QTest::mouseClick(v, b, {}, at); };
        doc.edit("frame", [](State& n) { n.pen().circle({-30, 20}, 35); });
        v->lookAt(doc.state().plane());
        v->fitAll();
        const auto shapes = [&] { return doc.state().sketch.shapes(1).size(); };
        g->palette()->open();
        g->press("line");
        g->press("mouse_line");
        g->form()->set("grid", 5);
        g->form()->set("rapid", 1);
        click({-41, 11});
        click({-19, 11});
        click({-19, 11}, Qt::RightButton);
        QCOMPARE(shapes(), 2u);
        const auto last = [&] { return *std::ranges::find_if(doc.state().sketch.items.rbegin(), doc.state().sketch.items.rend(), [](const Element& e) { return e.feature(); }); };
        QVERIFY(last().rapid);
        const Profile one = doc.state().sketch.segments(last().id);
        QVERIFY(std::min(distance(one[0].a, {-40, 10}), distance(one[0].b, {-40, 10})) < 1e-6);
        // After a right click the form goes on, and Enter on the last point ends the line.
        for (const Point p : {Point{0, 10}, Point{0, 20}}) { g->form()->setPoint(0, p); QVERIFY(g->form()->apply(true)); }
        g->form()->setPoint(0, {-20, 30});
        QVERIFY(g->form()->apply(false));
        QCOMPARE(shapes(), 3u);
        QCOMPARE(doc.state().sketch.connected(last().id).features.size(), 2u);
        doc.undo();
        QCOMPARE(shapes(), 2u);
        // After clicks in the workspace there is no point in the form to add.
        g->press("line");
        g->press("mouse_line");
        for (const Point p : {Point{-40, 10}, Point{-20, 10}, Point{-20, 30}}) click(p);
        QVERIFY(g->form()->apply(false));
        QCOMPARE(shapes(), 3u);
        QCOMPARE(doc.state().sketch.connected(last().id).features.size(), 2u);
        doc.undo();
        QCOMPARE(shapes(), 2u);
        // Esc throws them away.
        g->press("line");
        g->press("mouse_line");
        for (const Point p : {Point{0, 10}, Point{0, 20}}) { g->form()->setPoint(0, p); QVERIFY(g->form()->apply(true)); }
        QTest::keyClick(g->form(), Qt::Key_Escape);
        QCOMPARE(shapes(), 2u);
        // A circle with no radius is no circle.
        doc.reset();
        int a = 0, b = 0;
        doc.edit("cross", [&](State& s) { a = s.pen().line({0, 20}, 0); b = s.pen().line({-30, 0}, std::acos(0.0)); });
        for (const double radius : {0.0, -10.0}) {
            v->select({a, b});
            g->press("circle");
            g->press("c_touch");
            g->form()->set("radius", radius);
            QVERIFY(!g->form()->apply(true));
            QCOMPARE(doc.state().sketch.items.size(), 2u);
            g->back();
        }
        // The distance across is along the same scale as the place.
        for (const bool diameters : {true, false}) {
            doc.reset();
            doc.edit("scale", [&](State& s) { s.setup.diameters = diameters; });
            g->press("point");
            g->press("p_matrix");
            g->form()->set("nh", 1); g->form()->set("nv", 3); g->form()->set("dv", 10);
            g->form()->setPoint(0, {0, 0});
            QVERIFY(g->form()->apply(false));
            QCOMPARE(doc.state().sketch.items.size(), 3u);
            QCOMPARE(doc.state().sketch.items.back().p.x, diameters ? 10.0 : 20.0);
        }
    }

    void coloursIconsAndPlaces() {
        QVERIFY(QFile::exists(":/theme.qss"));
        QCOMPARE(QApplication::font().family(), QString("Inter"));
        // Every button in the command bar has a picture.
        for (const QAction* a : w->findChild<QToolBar*>()->actions()) {
            if (a->isSeparator()) continue;
            const QImage i = a->icon().pixmap(26, 26).toImage();
            bool ink = false;
            for (int y = 0; y < i.height() && !ink; ++y) for (int x = 0; x < i.width() && !ink; ++x) ink = i.pixelColor(x, y).alpha() > 0;
            QVERIFY2(ink, qPrintable(a->text()));
        }
        const QString before = theme().dark ? "dark" : "light";
        applyTheme(*qApp, theme().dark ? "light" : "dark");
        QVERIFY(QApplication::palette().color(QPalette::Window) == theme().panel);
        applyTheme(*qApp, before);
        // The button over the tool list uses the first free place.
        w->findChild<QToolButton*>("addTool")->click();
        QVERIFY(w->toolPalette()->isVisible());
        QVERIFY(std::ranges::any_of(doc.state().tools, [](const Tool& t) { return t.tile == 2; }));
        // A palette that is moved opens there the next time.
        Palette* p = w->toolPalette();
        const QPoint was = p->pos(), by(35, 20);
        QTest::mousePress(p, Qt::LeftButton, {}, {40, 12});
        QMouseEvent move(QEvent::MouseMove, QPointF(40, 12) + by, p->mapToGlobal(QPointF(40, 12) + by), Qt::NoButton, Qt::LeftButton, {});
        QApplication::sendEvent(p, &move);
        QTest::mouseRelease(p, Qt::LeftButton, {}, {40, 12});
        QCOMPARE(p->pos(), was + by);
        const QString key = "palettes/" + nb.translate("MainWindow", "Tool");
        QCOMPARE(QSettings().value(key).toPoint(), p->pos() - w->mapToGlobal(QPoint()));
        QSettings().remove(key);
        p->place({188, 96});
        p->move(was);
        p->close();
    }
    void olderFilesOpen() {
        QFile f(dir.filePath("v1.ncam"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(R"({"format":"nordcam","version":1,"setup":{"name":"GAMMEL","number":7,"stockDiameter":80,"length":60,"post":"mazak-integrex-i450hs.lua"},
            "planes":[{"name":"ZX","origin":[0,0,0],"h":[0,0,1],"v":[1,0,0]}],"groups":[{"name":"1","visible":true}],"activeGroup":0,"activePlane":0,
            "geometry":[{"a":[0,20],"b":[-30,20],"plane":0,"group":0},{"a":[-30,20],"b":[-30,35],"plane":0,"group":0}],
            "tools":[{"number":1,"name":"CNMG 120412"}],"operations":[{"process":0,"tool":0,"comment":"GROV"},{"process":0,"tool":0,"coolant":false}]})");
        f.close();
        QCOMPARE(doc.load(f.fileName()), QString());
        const State& s = doc.state();
        QCOMPARE(s.setup.name, "GAMMEL");
        QCOMPARE(s.sketch.shapes(s.activeGroup).size(), 1u);
        QCOMPARE(s.sketch.shapes(s.activeGroup)[0].size(), 2u);
        QCOMPARE(s.operations.size(), 2u);
        QCOMPARE(s.operations[1].tile, 2);
        QCOMPARE(s.operations[0].coolants, (std::vector<CoolantUse>{{"high", "10 bar"}}));
        QVERIFY(s.operations[1].coolants.empty());
        QVERIFY(s.tools[0].tile > 0);
        // The six standard systems are there, and its own come after them.
        QCOMPARE(s.planes.size(), 6u);
        doc.edit("own", [](State& n) { Cs c; c.name = "Own"; c.origin = gp_Pnt(5, 0, 0); n.planes.push_back(c); n.activePlane = 6; n.pen().shape({line(0, 30, -10, 30)}); });
        const QString now = dir.filePath("v2.ncam");
        QCOMPARE(doc.save(now), QString());
        const State before = doc.state();
        QCOMPARE(doc.load(now), QString());
        QCOMPARE(doc.state().planes.size(), 7u);
        QCOMPARE(doc.state().activePlane, 6);
        QCOMPARE(doc.state().sketch.items.back().plane, 6);
        // As it was saved before the standard systems came.
        QFile g(now);
        QVERIFY(g.open(QIODevice::ReadOnly));
        QJsonObject o = QJsonDocument::fromJson(g.readAll()).object();
        g.close();
        QJsonArray planes{o["planes"].toArray()[0], o["planes"].toArray()[6]}, items;
        for (const auto v : o["geometry"].toArray()) { QJsonObject e = v.toObject(); if (e["plane"].toInt() == 6) e["plane"] = 1; items.append(e); }
        o["planes"] = planes; o["geometry"] = items; o["activePlane"] = 1;
        o.remove("standardPlanes"); o.remove("secondZ"); o.remove("second");
        QVERIFY(g.open(QIODevice::WriteOnly));
        g.write(QJsonDocument(o).toJson());
        g.close();
        QCOMPARE(doc.load(now), QString());
        QCOMPARE(doc.state().planes.size(), 7u);
        QCOMPARE(doc.state().planes[6].name, std::string("Own"));
        QCOMPARE(doc.state().activePlane, 6);
        QCOMPARE(doc.state().sketch.items.size(), before.sketch.items.size());
        QCOMPARE(doc.state().sketch.items.front().plane, 0);
        QCOMPARE(doc.state().sketch.items.back().plane, 6);
    }

    // The second spindle is there all the time, and has its own stock, drawing, models and operations.
    void secondSpindleOnItsOwn() {
        doc.edit("start", [](State& s) {
            s.setup.stockDiameter = 120; s.setup.partLength = 100;
            for (const int i : {0, 1}) { Chucking& c = s.setup.chucking[static_cast<std::size_t>(i)]; const ChuckType* t = s.machine->standardChuck(i); c.on = true; c.chuck = t->id; c.fitJaws(t->diameter); }
        });
        w->viewer()->setView(gp_Dir(0.45, 1, 0.55), gp_Dir(1, 0, 0));
        QVERIFY(w->viewer()->chuckParts() >= 8); // both, without a simulation
        w->viewer()->fitBoth();
        w->systems()->open();
        QCOMPARE(w->systems()->findChild<QTreeWidget*>()->topLevelItemCount(), 2 + 2); // Main and Sub, and the two to make new ones
        shot("begge_spindler");
        w->systems()->close();
        draw({line(0, 90, -40, 90), line(-40, 90, -40, 110)});
        const double home = doc.state().secondZ;
        QVERIFY(home > 1000);
        doc.edit("cs", [](State& s) { s.activePlane = kSecondPlane; });
        QVERIFY(w->viewer()->atSecond());
        w->newGroup("Motspindel");
        draw({line(0, 50, -30, 50), line(-30, 50, -30, 70), line(-30, 70, -60, 70)});
        w->selectGroup(2);
        QVERIFY(w->usePart());
        QCOMPARE(doc.state().setup.second.length, 60.0);
        QCOMPARE(doc.state().setup.partLength, 100.0); // the main spindle has its own
        // A drawing at the second spindle is machined there, on its own stock.
        w->selectGroup(2);
        w->placeTool(1, 1);
        w->placeProcess(Process::Rough, 1);
        QVERIFY(w->doIt());
        QVERIFY(doc.state().setup.second.on);
        QCOMPARE(doc.state().operations.size(), 1u);
        QVERIFY(doc.state().operations[0].side == Side::Sub);
        w->waitForPaths();
        QVERIFY2(w->results()[0].error.empty(), w->results()[0].error.c_str());
        for (const auto& r : w->results()[0].problems) QVERIFY2(r != "The part is not in this spindle here.", r.c_str());
        QVERIFY(std::abs(area(w->results()[0].stocks[0]) - 60 * 132) < 1); // the main one is untouched
        if (w->processPalette()->isVisible()) w->processPalette()->close();
        w->viewer()->clearSelection();
        w->viewer()->fitAll();
        shot("motspindel_tegnet");
        w->setPlayback(w->playbackLength());
        w->viewer()->fitAll();
        shot("motspindel_ferdig");
        w->simPalette()->close();
        // A model there has its front at Z0 of the second spindle, and can be the finished part.
        doc.edit("model", [](State& s) { s.addBody("Aksel", *cad::transform(*cad::cylinder(50, 60, -60), s.spindleFrame(true))); });
        const Body b = doc.state().bodies.back();
        QVERIFY(b.second);
        w->selectBody(b.uid);
        QVERIFY(w->usePart());
        QVERIFY(std::abs(bounds(doc.state().second.part)->zMax) < 1e-3 && std::abs(bounds(doc.state().second.part)->zMin + 60) < 1e-3);
        // Longer stock on the main spindle moves its nose, and everything at the second one follows.
        doc.edit("longer", [](State& s) { s.setup.backAllowance += 50; });
        QVERIFY(std::abs(doc.state().secondZ - (home - 50)) < 60 && doc.state().secondZ < home - 1);
        QVERIFY(std::abs(bounds(seatedModel(doc.state(), doc.state().bodies.back())->part)->zMax) < 1e-3);
        doc.undo();
        QVERIFY(std::abs(doc.state().secondZ - home) < 60);
        doc.edit("cs", [](State& s) { s.activePlane = 0; });
        QVERIFY(!w->viewer()->atSecond());
        const QString file = dir.filePath("to.ncam");
        const State before = doc.state();
        QCOMPARE(doc.save(file), QString());
        QCOMPARE(doc.load(file), QString());
        QCOMPARE(doc.state().setup, before.setup);
        QVERIFY(doc.state().bodies.back().second && std::abs(doc.state().secondZ - before.secondZ) < 1e-6);
        QCOMPARE(area(doc.state().second.part), area(before.second.part));
        // With one spindle in the MDD it is gone.
        Machine one = *doc.state().machine;
        one.spindles = 1;
        doc.edit("cs", [](State& s) { s.activePlane = kSecondPlane; });
        doc.setMachine(one);
        QCOMPARE(doc.state().activePlane, 0);
        one.spindles = 2;
        doc.setMachine(one);
    }

    // Every number in the document takes effect, also the part length when there is a finished part.
    void documentFieldsTakeEffect() {
        doc.edit("part", [](State& s) { s.addBody("Aksel", *cad::cylinder(50, 80, -80)); });
        w->selectBody(doc.state().bodies[0].uid);
        QVERIFY(w->usePart());
        QCOMPARE(doc.state().setup.partLength, 80.0);
        const auto form = [&](const char* name) { return w->setupPalette()->findChild<QDoubleSpinBox*>(name); };
        const auto tick = [&](const char* name) { return w->setupPalette()->findChild<QCheckBox*>(name); };
        w->openSetup();
        QVERIFY(tick("followPart0")->isChecked());
        form("partLength0")->setValue(95);
        QVERIFY(!tick("followPart0")->isChecked());
        shot("dellengde");
        w->setupPalette()->close();
        QCOMPARE(doc.state().setup.partLength, 95.0);
        doc.edit("other", [](State& s) { s.setup.stockDiameter = 90; }); // it stays
        QCOMPARE(doc.state().setup.partLength, 95.0);
        QVERIFY(std::abs(bounds(doc.state().job().work.stock)->zMin + 95 + doc.state().setup.backAllowance) < 1e-9);
        w->openSetup();
        QVERIFY(!tick("followPart0")->isChecked());
        tick("followPart0")->setChecked(true);
        QCOMPARE(form("partLength0")->value(), 80.0);
        for (const auto& [name, v] : {std::pair{"stockDiameter0", 88.0}, {"stockBore0", 12.0}, {"stockFace0", 3.0}, {"stockBack0", 41.0}}) form(name)->setValue(v);
        w->setupPalette()->findChild<QRadioButton*>("stockSpindle1")->setChecked(true);
        QVERIFY(!form("stockDiameter1")->isEnabled());
        tick("ownStock")->setChecked(true);
        for (const auto& [name, v] : {std::pair{"stockDiameter1", 77.0}, {"stockBore1", 11.0}, {"stockFace1", 4.0}, {"stockBack1", 25.0}, {"partLength1", 66.0}}) form(name)->setValue(v);
        shot("motspindel_emne");
        w->setupPalette()->close();
        const Setup& s = doc.state().setup;
        QCOMPARE(s.partLength, 80.0);
        QVERIFY(s.stockDiameter == 88 && s.stockBore == 12 && s.faceAllowance == 3 && s.backAllowance == 41 && !s.ownLength);
        QCOMPARE(s.second, (SecondStock{true, 77, 11, 4, 25, 66, false}));
        // The measures do nothing while the stock is a model; the form says so, and gives them back.
        w->selectBody(doc.state().bodies[0].uid);
        QVERIFY(w->useStock());
        w->openSetup();
        QVERIFY(!form("stockDiameter0")->isEnabled() && form("partLength0")->isEnabled());
        shot("emne_fra_modell");
        w->setupPalette()->findChild<QPushButton*>("useNumbers0")->click();
        QTest::qWait(50);
        QVERIFY(form("stockDiameter0")->isEnabled());
        w->setupPalette()->close();
        QVERIFY(doc.state().stockFrom == Source::Cylinder);
        QCOMPARE(bounds(doc.state().job().work.stock)->xMax, 44.0);
    }

    // Every form gives back exactly what it was given, and every palette can be shown.
    void formsAndPalettes() {
        const auto tools = testTools();
        for (int i = 0; i < 8; ++i) {
            Operation o;
            o.process = static_cast<Process>(i);
            o.css = i != 3 && i != 4;
            o.coolants = {{"high", "30 bar"}, {"low", ""}};
            if (i == 1) { o.entry = {true, 2.5, 60, 1.5}; o.exit = {true, 0, 45, 3}; }
            const auto f = operationEditor(o, tools, integrexMachine(), 0, [](Side) { return std::optional<Box>{}; });
            Operation back = f.read();
            if (i >= 6) back.coolants = o.coolants; // code has none
            QCOMPARE(back, o);
            delete f.widget;
        }
        for (const Tool& t : tools) { const auto f = toolEditor(t); QCOMPARE(f.read(), t); QCOMPARE(f.problem(), QString()); delete f.widget; }
        { const auto f = setupEditor(Setup{}, {"mazak-integrex-i450hs.lua"}, {}); QCOMPARE(f.read(), Setup{}); delete f.widget; }
        {
            Setup s;
            s.home = {true, false, -120.5, -300};
            s.chucking[1].on = true;
            s.chucking[1].chuck = "gone";
            s.chucking[1].places = {{40.0, {}}, {{}, 100.0}};
            const auto f = setupEditor(s, {"mazak-integrex-i450hs.lua"}, {});
            QCOMPARE(f.read(), s);
            delete f.widget;
        }
        { const auto f = machineEditor(integrexMachine()); QCOMPARE(f.read(), integrexMachine()); delete f.widget; }
        const auto all = w->findChildren<Palette*>();
        for (Palette* p : all) p->close();
        w->openSetup();
        shot("dokument");
        w->setupPalette()->close();
        w->openTool(1);
        shot("verktoy");
        w->toolPalette()->close();
        w->openTool(30); // an empty place makes a new tool
        QCOMPARE(doc.state().tools.size(), tools.size() + 1);
        w->toolPalette()->close();
        w->groups()->open();
        w->systems()->open();
        w->systems()->tools()->open();
        w->geometry()->dimensions()->open();
        w->solids()->palette()->open();
        shot("lister");
        for (Palette* p : all) p->close();
        w->postPalette()->open();
        shot("post");
        for (const char* n : {"point", "line", "circle", "shape", "curve"}) { w->geometry()->press(n); QTest::qWait(20); }
        w->geometry()->back();
        for (Palette* p : all) p->close();
    }

    // The report has what is filled in, and the jaws, the tools and the operations of the part.
    void jobReport() {
        doc.edit("part", [](State& s) {
            s.setup.name = "BOLT <M20>"; s.setup.stockDiameter = 80; s.setup.partLength = 60;
            for (int k : {0, 1}) { Chucking& c = s.setup.chucking[k]; const ChuckType* t = s.machine->standardChuck(k); c.on = true; c.chuck = t->id; c.fitJaws(t->diameter); }
            Operation f; f.tile = 1; f.process = Process::Rough; f.approach = Approach::Face; f.limits.zEnd = 0; f.comment = "FIRST SIDE";
            Operation g; g.tile = 2; g.process = Process::Code; g.code = "M0";
            s.operations = {f, g};
        });
        w->waitForPaths();
        auto* r = w->report();
        r->open();
        QTRY_VERIFY(r->isVisible());
        const auto type = [&](const char* name, const QString& text) { auto* e = r->findChild<QLineEdit*>(name); e->setFocus(); e->setText(text); emit e->editingFinished(); };
        type("customer", "Ola & sønn");
        type("drawing", "A-123");
        r->findChild<QPlainTextEdit*>("clamping")->setPlainText("Bored to 80\nStop at the back");
        r->commit();
        QCOMPARE(doc.state().setup.info.customer, QString("Ola & sønn"));
        QVERIFY(doc.state().setup.info.clamping.contains("Stop"));
        const QString html = r->html();
        for (const char* what : {"BOLT &lt;M20&gt;", "Ola &amp; sønn", "A-123", "Stop at the back", "FIRST SIDE", "T1.01", "data:image/png", "⌀80 mm", "G54, Z0 = ferdig front", "B45°, M204"}) QVERIFY2(html.contains(what), what);
        const auto row = [](const QString& page, const QString& name) { return QRegularExpression("<td[^>]*>" + QRegularExpression::escape(name) + "</td><td[^>]*>(.*?)</td>").match(page).captured(1); };
        QCOMPARE(row(html, "Dato"), QDate::currentDate().toString("dd.MM.yyyy")); // as the grey text in the field says
        QCOMPARE(r->findChild<QLineEdit*>("date")->placeholderText(), row(html, "Dato"));
        const double front = w->results()[0].held[0].front, ahead = doc.state().setup.faceAllowance;
        QCOMPARE(row(html, "Emnet stikker ut av bakkene"), lenUnit(ahead - front));
        // The time for all of them, when the quantity is a number.
        QVERIFY(!html.contains("Tid for"));
        type("quantity", "20");
        const double minutes = [&] { double t = doc.state().machine->toolChange / 60; for (const OperationResult& k : w->results()) t += k.cuttingTime; return t; }();
        QCOMPARE(row(r->html(), "Tid for 20 deler"), clockText(20 * minutes));
        type("quantity", "20 + 2");
        QVERIFY(!r->html().contains("Tid for"));
        type("date", "2. mai");
        QCOMPARE(row(r->html(), "Dato"), QString("2. mai"));
        type("date", "");
        type("quantity", "");
        QTest::qWait(100);
        shot("rapport");
        const QString pdf = dir.filePath("report.pdf"), page = dir.filePath("report.html");
        QCOMPARE(saveReport(html, pdf), QString());
        QCOMPARE(saveReport(html, page), QString());
        QFile f(pdf);
        QVERIFY(f.open(QIODevice::ReadOnly) && f.read(5) == "%PDF-" && f.size() > 5000);
        QFile::remove("/tmp/report.pdf"); QFile::copy(pdf, "/tmp/report.pdf"); QFile::remove("/tmp/report.html"); QFile::copy(page, "/tmp/report.html");
        QVERIFY(!saveReport(html, dir.filePath("nowhere/report.pdf")).isEmpty());
        QVERIFY(QDir().mkpath(dir.filePath("opptatt.pdf/inni"))); // it is in the way and cannot be removed, as a file that is open on Windows
        QVERIFY(!saveReport(html, dir.filePath("opptatt.pdf")).isEmpty());
        // It is saved with the part, and the document form does not take it away.
        w->openSetup();
        w->setupPalette()->findChild<QLineEdit*>()->setText("OTHER");
        type("order", "77");
        w->commitForms();
        QCOMPARE(doc.state().setup.info.order, QString("77"));
        const QString file = dir.filePath("report.ncam");
        QCOMPARE(doc.save(file), QString());
        QCOMPARE(doc.load(file), QString());
        QCOMPARE(doc.state().setup.info.order, QString("77"));
        w->setupPalette()->close();
        r->close();
    }
    // The whole part is in the picture however far in the user has zoomed, and the view is his again afterwards.
    void pictureOfTheWholePart() {
        draw({line(0, 40, -30, 40), line(-30, 40, -30, 70), line(-30, 70, -60, 70)});
        w->waitForPaths();
        auto* v = w->viewer();
        const auto look = [&] { const QString f = dir.filePath("utsnitt.png"); return v->saveImage(f) ? QImage(f) : QImage(); };
        v->setView(gp_Dir(0, -1, 0), gp_Dir(1, 0, 0));
        const auto seen = [&] { const QString f = dir.filePath("papir.png"); return v->saveImage(f, true, true) ? QImage(f) : QImage(); };
        const QImage before = seen();
        if (before.isNull()) QSKIP("no image support in this Open CASCADE");
        v->zoom(7);
        const QImage close = look();
        QVERIFY(close != before);
        QCOMPARE(seen(), before); // the same as when everything was seen
        QCOMPARE(look(), close);
        w->report()->open();
        QTRY_VERIFY(w->report()->html().contains("data:image/png"));
        QCOMPARE(look(), close);
        shot("rapport_bilde");
        w->report()->close();
        v->fitAll();
    }
    // What the one who sets up needs to know of each tool, also when it has a name of its own.
    void toolsInTheReport() {
        doc.edit("part", [](State& s) {
            s.setup.stockDiameter = 90; s.setup.partLength = 60;
            s.tools = testTools();
            for (Tool& t : s.tools) { if (t.number == 7) t.name = "SLETT"; if (t.number == 12) { t.kind = ToolKind::GrooveFace; t.faceMin = 60; t.faceMax = 95; t.otherCorner = true; } if (t.number == 21) { applyInsertCode(t, "16IR 1.5 ISO"); t.name = "FINGJENGE"; } }
            const auto op = [&](int tile, Process p, int number) { Operation o; o.tile = tile; o.process = p; o.toolId = static_cast<int>(std::ranges::find(s.tools, number, &Tool::number) - s.tools.begin()); return o; };
            s.operations = {op(1, Process::Contour, 7), op(2, Process::Groove, 12), op(3, Process::Thread, 20), op(4, Process::Thread, 21), op(5, Process::Drill, 66)};
            s.operations[1].approach = Approach::Face; s.operations[3].approach = Approach::Inside;
        });
        w->waitForPaths();
        w->report()->open();
        QTRY_VERIFY(!w->report()->html().contains("…</td>"));
        const QString html = w->report()->html();
        for (const char* what : {"SLETT</b><br>Utvendig dreiing<br><span class=\"dim\">CNMG 120404", "B45°, M204", "B0°, M203", "første stikk ⌀60 til ⌀95 mm", "Målt hjørne: lengst fra senter", "60°, P 0.5–3 mm, R 0.08 mm", "fullprofil ISO P 1.5 mm", "16IR 1.5 ISO", "fra spissen til festet", "ut av festet"}) QVERIFY2(html.contains(what), what);
        QVERIFY(!html.contains("dim\">16ER AG60")); // it is the name already
        QVERIFY(html.count("data:image/png") >= 6); // each tool has its picture
        auto* page = w->report()->findChild<QTextBrowser*>();
        page->setFocus();
        page->find("Verktøy");
        page->verticalScrollBar()->setValue(page->verticalScrollBar()->maximum() / 2);
        shot("rapport_verktoy");
        w->report()->close();
    }
    // The unit of the document is what is shown, typed and posted; the part keeps its size. Tools have their own.
    // Both chucks hold the part while it is parted off, and the piece is in the second spindle afterwards.
    // The way back: the second spindle gives the part to the main one, which comes to meet it at the main spindle.
    void cutOffFromTheSecondSpindle() {
        doc.edit("part", [](State& s) {
            s.setup.partLength = 60; s.setup.stockDiameter = 50; s.setup.faceAllowance = 0; s.setup.backAllowance = 80;
            for (std::size_t i = 0; i < 2; ++i) { Chucking& c = s.setup.chucking[i]; const ChuckType* t = integrexMachine().standardChuck(static_cast<int>(i)); c.on = true; c.chuck = t->id; c.fitJaws(t->diameter); c.diameter = 50; c.grip = 20; }
            Tool blade; blade.kind = ToolKind::Groove; blade.width = 3; blade.noseRadius = 0.2; blade.edgeLength = 35; blade.number = 40; blade.tile = 40; blade.name = "Blad";
            s.tools.push_back(blade);
        });
        w->placeProcess(Process::Transfer, 1);
        w->processPalette()->close();
        doc.edit("from the second", [](State& s) { s.processes[0].op.side = Side::Sub; });
        w->openProcess(1);
        auto* form = w->processPalette();
        form->findChild<QPushButton*>("suggest")->click();
        form->findChild<QCheckBox*>("keepHold")->setChecked(true);
        form->close();
        QVERIFY(w->doIt());
        w->clearProcesses();
        w->placeProcess(Process::CutOff, 1, 40);
        form->close();
        doc.edit("limits", [](State& s) { Operation& o = s.processes[0].op; o.side = Side::Sub; o.limits.zEnd = -60; o.cutOffX = -0.3; });
        QVERIFY(w->doIt());
        w->waitForPaths();
        QCOMPARE(w->results().size(), std::size_t(2));
        for (const auto& r : w->results()) QVERIFY2(r.error.empty(), r.error.c_str());
        QVERIFY(w->results()[1].together);
        // Both hold the part at the main spindle, so that is where the view is during the cut.
        w->simPalette()->open();
        w->setPlayback(0);
        QVERIFY(w->viewer()->atSecond());
        w->setPlayback(w->playbackLength() - 3);
        QVERIFY(!w->viewer()->atSecond());
        w->viewer()->fitAll();
        shot("avstikk_tilbake");
        w->simPalette()->close();
    }
    void cutOffWithBothChucks() {
        doc.edit("part", [](State& s) {
            s.setup.partLength = 60; s.setup.stockDiameter = 50; s.setup.faceAllowance = 0; s.setup.backAllowance = 80;
            s.part = cylinderStock(60, 50, 0, 0, 0);
            for (std::size_t i = 0; i < 2; ++i) { Chucking& c = s.setup.chucking[i]; const ChuckType* t = integrexMachine().standardChuck(static_cast<int>(i)); c.on = true; c.chuck = t->id; c.fitJaws(t->diameter); c.grip = 20; }
            Tool blade; blade.kind = ToolKind::Groove; blade.width = 3; blade.noseRadius = 0.2; blade.edgeLength = 35; blade.number = 40; blade.tile = 40; blade.name = "Blad";
            s.tools.push_back(blade);
        });
        w->placeProcess(Process::Transfer, 1);
        w->openProcess(1);
        auto* form = w->processPalette();
        form->findChild<QPushButton*>("suggest")->click();
        form->findChild<QCheckBox*>("keepHold")->setChecked(true);
        shot("overforing_begge");
        form->close();
        QVERIFY(w->doIt());
        w->waitForPaths();
        QVERIFY(!w->results()[0].error.empty()); // a cut-off is missing
        w->clearProcesses();
        w->placeProcess(Process::CutOff, 1, 40);
        form->close();
        doc.edit("limits", [](State& s) { Operation& o = s.processes[0].op; o.limits.zEnd = -60; o.cutOffX = -0.3; });
        QVERIFY(w->doIt());
        w->waitForPaths();
        QCOMPARE(w->results().size(), std::size_t(2));
        for (const auto& r : w->results()) { QVERIFY2(r.error.empty(), r.error.c_str()); for (const auto& p : r.problems) QFAIL(p.c_str()); }
        w->simPalette()->open();
        w->setPlayback(4);
        w->viewer()->fitAll();
        shot("avstikk_begge");
        w->setPlayback(w->playbackLength());
        QVERIFY(!w->results()[1].stocks[1].empty());
        const QString nc = dir.filePath("avstikk.EIA");
        QVERIFY(w->post(nc));
        QFile f(nc);
        QVERIFY(f.open(QIODevice::ReadOnly) && f.readAll().contains("M511"));
        w->simPalette()->close();
        // Only the picture: the distance between the spindles, and hiding one of them.
        const double real = doc.state().secondZ;
        const int steps = doc.canUndo();
        auto* close = w->findChild<QAction*>("closeSpindles");
        auto* one = w->findChild<QAction*>("oneSpindle");
        QVERIFY(close && one);
        close->setChecked(true);
        QVERIFY(doc.state().secondZ < 600 && real > 1000);
        QCOMPARE(int(doc.canUndo()), steps);
        w->waitForPaths();
        w->viewer()->fitBoth();
        shot("spindler_naer");
        one->setChecked(true);
        shot("en_spindel");
        QVERIFY(w->post(dir.filePath("avstikk2.EIA")));
        QFile g(dir.filePath("avstikk2.EIA"));
        QVERIFY(g.open(QIODevice::ReadOnly) && f.seek(0));
        QCOMPARE(withoutOrigin(g.readAll()), withoutOrigin(f.readAll()));
        one->setChecked(false);
        close->setChecked(false);
        QCOMPARE(doc.state().secondZ, real);
    }
    // The end of a cut-off, what a drill does between the pecks, and the start of a thread.
    void sharpCornersAreBroken() {
        draw({line(0, 0, 0, 40), line(0, 40, -30, 40), line(-30, 40, -30, 60), line(-30, 60, -60, 60), line(-60, 60, -60, 0), line(-60, 0, 0, 0)});
        doc.edit("stock", [](State& s) { s.setup.stockDiameter = 64; s.setup.partLength = 60; s.setup.faceAllowance = 0; s.setup.backAllowance = 40; s.part = {{{0, 0}, {0, 20}, {-30, 20}, {-30, 30}, {-60, 30}, {-60, 0}}}; });
        auto* form = w->processPalette();
        const auto good = [&] { w->waitForPaths(); for (const auto& r : w->results()) { if (!r.error.empty()) return QString::fromStdString(r.error); for (const auto& p : r.problems) return QString::fromStdString(p); for (const auto& n : r.path.notes) return QString::fromStdString(n); } return QString(); };
        w->viewer()->select(doc.state().sketch.connected(doc.state().sketch.items.front().id).features);
        w->placeProcess(Process::Rough, 1, 1);
        form->close();
        w->placeProcess(Process::Contour, 2, 1);
        auto* corners = form->findChild<QComboBox*>("corners");
        auto* size = form->findChild<QDoubleSpinBox*>("cornerSize");
        QVERIFY(corners && size && !size->isVisibleTo(form));
        QCOMPARE(corners->currentIndex(), 0);
        corners->setCurrentIndex(1);
        QVERIFY(size->isVisibleTo(form));
        size->setValue(1);
        shot("hjorner_prosess");
        form->close();
        QVERIFY(w->doIt());
        const QString says = good();
        QCOMPARE(says, QString());
        QVERIFY(w->results()[0].path.broken.empty() && !w->results()[1].path.broken.empty());
        w->simPalette()->open();
        w->setPlayback(w->playbackLength());
        w->viewer()->fitAll();
        shot("hjorner_simulering");
        w->simPalette()->close();
        // It is in the file, and comes back when the operation is opened.
        const QString file = dir.filePath("hjorner.ncam");
        QCOMPARE(doc.save(file), QString());
        const auto before = doc.state().operations;
        QCOMPARE(doc.load(file), QString());
        QCOMPARE(doc.state().operations, before);
        QVERIFY(doc.state().operations[1].corners == Corners::Chamfer && doc.state().operations[1].cornerSize == 1);
        QCOMPARE(good(), QString());
        w->openOperation(2);
        QCOMPARE(form->findChild<QComboBox*>("corners")->currentIndex(), 1);
        QCOMPARE(form->findChild<QDoubleSpinBox*>("cornerSize")->value(), 1.0);
        QVERIFY(form->findChild<QComboBox*>("corners")->isEnabled());
        // Only beside the shape, and for roughing only with its finish cut.
        const auto side = [&] { return form->findChild<QComboBox*>("noseSide"); };
        QVERIFY(side());
        side()->setCurrentIndex(1);
        QVERIFY(!form->findChild<QComboBox*>("corners")->isEnabled() && !form->findChild<QDoubleSpinBox*>("cornerSize")->isEnabled());
        side()->setCurrentIndex(0);
        QVERIFY(form->findChild<QComboBox*>("corners")->isEnabled());
        form->close();
        w->openOperation(1);
        auto* finish = form->findChild<QCheckBox*>("finishPass");
        QVERIFY(finish);
        finish->setChecked(false);
        QVERIFY(!form->findChild<QComboBox*>("corners")->isEnabled());
        finish->setChecked(true);
        QVERIFY(form->findChild<QComboBox*>("corners")->isEnabled());
        form->close();
    }
    // The front corner of a line that is drawn open, with the start marker on it, past it and behind it.
    void sharpCornersAndTheMarkers() {
        draw({line(0, 40, -30, 40), line(-30, 40, -30, 60), line(-30, 60, -60, 60)});
        doc.edit("stock", [](State& s) { s.setup.stockDiameter = 64; s.setup.partLength = 60; s.setup.faceAllowance = 0; s.setup.backAllowance = 40; });
        w->viewer()->select(doc.state().sketch.connected(doc.state().sketch.items.front().id).features);
        w->placeProcess(Process::Contour, 1, 1);
        auto* form = w->processPalette();
        form->findChild<QComboBox*>("corners")->setCurrentIndex(1);
        form->findChild<QDoubleSpinBox*>("cornerSize")->setValue(1);
        form->close();
        const auto broken = [&] { // how many, and the Z of the first
            w->waitForPaths();
            const auto& r = w->results().back();
            const auto b = bounds(r.path.broken);
            return QString("%1 %2 %3").arg(std::round(area(r.path.broken) / 0.5)).arg(b ? std::round(b->zMax * 10) / 10 : -99).arg(QString::fromStdString(r.error));
        };
        QVERIFY(w->doIt());
        QCOMPARE(broken(), QString("2 0 "));
        QCOMPARE(w->moveMarker(false, 2), QString()); // past the end: still the corner that is drawn
        QVERIFY(w->doIt(true));
        QCOMPARE(doc.state().operations[0].beyondA, 2.0);
        QCOMPARE(broken(), QString("2 0 "));
        QCOMPARE(w->moveMarker(false, -5), QString());
        QVERIFY(w->doIt(true));
        QCOMPARE(broken(), QString("1 -30 "));
    }
    void severalCutsAndAStopToMeasure() {
        doc.edit("part", [](State& s) {
            s.setup.partLength = 80; s.setup.stockDiameter = 62; s.setup.faceAllowance = 0; s.setup.backAllowance = 40;
            s.part = unite(rectangle({-30, 0, 0, 20}), rectangle({-80, -30, 0, 30}));
            s.stock = unite(rectangle({-29, 0, 0, 21}), rectangle({-120, -29, 0, 31}));
        });
        auto* form = w->processPalette();
        const auto box = [&](const char* name) { auto* b = form->findChild<QDoubleSpinBox*>(name); if (!b) qFatal("no field %s", name); return b; };
        const auto good = [&] { w->waitForPaths(); for (const auto& r : w->results()) { if (!r.error.empty()) return QString::fromStdString(r.error); for (const auto& p : r.problems) return QString::fromStdString(p); } return QString(); };
        const auto all = [&]() -> const std::vector<Operation>& { return doc.state().operations; };
        w->placeProcess(Process::Contour, 1);
        auto* cuts = form->findChild<QSpinBox*>("cuts");
        auto* measure = form->findChild<QCheckBox*>("measure");
        QVERIFY(cuts && measure);
        QCOMPARE(cuts->value(), 1);
        QVERIFY(!box("cutStep")->isVisibleTo(form) && !box("chipLength")->isVisibleTo(form));
        measure->setChecked(true); // there must be a cut to measure
        QCOMPARE(cuts->value(), 2);
        QVERIFY(box("cutStep")->isVisibleTo(form));
        box("cutStep")->setValue(0.3);
        auto* chips = form->findChild<QCheckBox*>("chipBreak");
        chips->setChecked(true);
        QVERIFY(box("chipLength")->isVisibleTo(form));
        const QString often = form->findChild<QLabel*>("chipEvery")->text();
        box("chipLength")->setValue(6);
        QVERIFY(form->findChild<QLabel*>("chipEvery")->text() != often);
        shot("kontur_flere_kutt");
        form->close();
        doc.edit("limits", [](State& s) { s.processes[0].op.limits.zEnd = -70; });
        QVERIFY(w->doIt());
        QCOMPARE(good(), QString());
        QCOMPARE(all().size(), 2u);
        QVERIFY(all()[0].part == 1 && all()[0].stop == 2 && all()[1].part == 2 && all()[1].stop == 0);
        QVERIFY(all()[0].step == all()[1].step && all()[0].link == all()[1].link);
        QCOMPARE(w->results()[0].path.measure.size(), 2u);
        const auto tile = [&](int n) { return *w->operationList()->tile(n); };
        QVERIFY2(tile(1).tip.contains("40.6") && tile(1).tip.contains("60.6"), qPrintable(tile(1).tip));
        QVERIFY(tile(1).title != tile(2).title && !tile(2).tip.contains("40.6"));
        shot("kontur_maaling");
        const QString nc = dir.filePath("maaling.EIA");
        QVERIFY(w->post(nc));
        QFile f(nc);
        QVERIFY(f.open(QIODevice::ReadOnly) && QString::fromUtf8(f.readAll()).remove('\r').contains("( MEASURE D40.6 D60.6 )\n( THE LAST CUT TAKES .6 ON THE DIAMETER )\nM0\n"));
        // The process comes back as it was, from both of them, and is not changed.
        for (const int n : {1, 2}) {
            w->openOperation(n);
            QCOMPARE(doc.state().processes.size(), 1u);
            QVERIFY(doc.state().processes[0].op.part == 0 && doc.state().processes[0].op.stop == 0);
            QVERIFY(form->findChild<QCheckBox*>("measure")->isChecked());
            QCOMPARE(form->findChild<QSpinBox*>("cuts")->value(), 2);
            form->close();
            QVERIFY(tile(1).detail != nb.translate("MainWindow", "Changed, press Redo"));
        }
        // Without the stop there is one operation, and the program stop goes with it. With it there are two again.
        doc.edit("no stop", [](State& s) { s.processes[0].op.measure = false; });
        QCOMPARE(tile(1).detail, nb.translate("MainWindow", "Changed, press Redo"));
        QVERIFY(w->doIt(true));
        QCOMPARE(good(), QString());
        QCOMPARE(all().size(), 1u);
        QVERIFY(all()[0].part == 0 && all()[0].stop == 0);
        QVERIFY(w->results()[0].path.measure.empty());
        doc.edit("stop", [](State& s) { s.processes[0].op.measure = true; s.processes[0].op.cuts = 3; });
        QVERIFY(w->doIt(true));
        QCOMPARE(good(), QString());
        QCOMPARE(all().size(), 2u);
        QVERIFY(all()[0].part == 1 && all()[0].stop == 2 && all()[1].part == 2 && all()[1].stop == 0);
        // What the user chose for the stop stays.
        doc.edit("optional", [](State& s) { s.operations[0].stop = 1; });
        doc.edit("feed", [](State& s) { s.processes[0].op.feed *= 0.9; });
        QVERIFY(w->doIt(true));
        QCOMPARE(good(), QString());
        QVERIFY(all()[0].stop == 1 && all()[1].stop == 0);
        const auto before = all();
        const QString file = dir.filePath("maaling.ncam");
        QCOMPARE(doc.save(file), QString());
        QCOMPARE(doc.load(file), QString());
        QCOMPARE(all(), before);

        // Roughing has the chips, and a grooving insert has neither.
        w->clearProcesses();
        w->placeProcess(Process::Rough, 1);
        auto* rough = form->findChild<QCheckBox*>("chipBreak");
        QVERIFY(rough->isVisibleTo(form) && !form->findChild<QSpinBox*>("cuts"));
        auto* tool = form->findChild<QComboBox*>("tool");
        for (int i = 0; tool && i < tool->count(); ++i) if (doc.state().tools[static_cast<std::size_t>(tool->itemData(i).toInt())].groove()) { tool->setCurrentIndex(i); emit tool->activated(i); break; }
        QVERIFY(tool && !rough->isVisibleTo(form));
        form->close();
    }
    // Two shapes have one stop to measure, whatever is selected when Redo is pressed.
    void oneStopForSeveralShapes() {
        draw({line(0, 40, -20, 40)});
        const std::vector<int> one = doc.state().sketch.connected(1).features;
        draw({line(-30, 60, -50, 60)});
        std::vector<int> both = one;
        for (const Element& e : doc.state().sketch.items) if (e.kind == Kind::Line && std::ranges::find(both, e.id) == both.end()) both.push_back(e.id);
        QCOMPARE(both.size(), 2u);
        doc.edit("processes", [](State& s) {
            s.setup.stockDiameter = 62; s.setup.partLength = 60;
            ProcessTile p{1, true, true, {}};
            p.op.process = Process::Contour; p.op.measure = true; p.op.cuts = 2; p.op.cutStep = 0.25;
            s.processes = {p};
        });
        const auto parts = [&] { QString t; for (const Operation& o : doc.state().operations) t += QStringLiteral("%1/%2 ").arg(o.part).arg(o.stop); return t; };
        const auto redo = [&](const std::vector<int>& shapes) { w->viewer()->select(shapes); std::set<int> all; for (const Operation& o : doc.state().operations) all.insert(o.tile); w->operationList()->select(all); return w->doIt(true); };
        w->viewer()->select(both);
        QVERIFY(w->doIt());
        QCOMPARE(parts(), QString("1/0 1/2 2/0 2/0 "));
        doc.edit("optional", [](State& s) { s.operations[1].stop = 1; s.operations[2].off = true; });
        QVERIFY(redo({both.back()}));
        QCOMPARE(parts(), QString("1/1 2/0 "));
        QVERIFY(!doc.state().operations[0].off && !doc.state().operations[1].off); // it was the other one
        QVERIFY(redo(both));
        QCOMPARE(parts(), QString("1/0 1/1 2/0 2/0 "));
        w->waitForPaths();
        // Without the one that has the stop, the other says that it is missing.
        doc.edit("off", [](State& s) { s.operations[1].off = s.operations[3].off = true; });
        w->waitForPaths();
        QVERIFY(w->operationList()->tile(1)->note);
        QVERIFY2(w->operationList()->tile(1)->tip.contains(nb.translate("Core", "There is no program stop before the last cut, so it cannot be measured. Give this operation a stop in Operation data.")), qPrintable(w->operationList()->tile(1)->tip));
        // A copy of one half is a copy of both, and they are still together.
        doc.edit("copy", [](State& s) { duplicateOperations(s, {1}); });
        QCOMPARE(parts(), QString("1/0 1/1 2/0 2/0 1/0 1/1 2/0 2/0 "));
        QVERIFY(doc.state().operations[4].link == doc.state().operations[7].link && doc.state().operations[4].link != doc.state().operations[0].link);
    }
    void whatRedoTakesOver() {
        Operation contour;
        contour.process = Process::Contour; contour.link = 1; contour.step = 1; contour.features = {1};
        Operation thread = contour, last;
        thread.process = Process::Thread; thread.step = 2; thread.toolId = 1;
        last.process = Process::Code;
        const auto with = [](std::vector<Operation> ops) { State s; s.operations = std::move(ops); int n = 0; for (Operation& o : s.operations) o.tile = ++n; return s; };
        const auto halves = [](const Operation& o) { std::vector<Operation> two{o}; stopToMeasure(two, 0); return two; };
        const auto redo = [](State& s, const std::set<int>& tiles, std::vector<Operation> made) {
            const auto kept = replaceOperations(s, tiles, made);
            for (Operation& o : made) { o.link = 9; s.operations.push_back(std::move(o)); }
            s.sortOperations();
            return kept;
        };
        const auto tiles = [](const State& s) { QString t; for (const Operation& o : s.operations) t += QString::number(o.tile) + (o.off ? "- " : " "); return t; };
        // The contour gets a stop: the thread after it is still the one that is deactivated and locked, and what comes after moves.
        contour.textBefore = "M8"; contour.textAfter = "M98P1"; contour.stop = 1; contour.feed = 0.2;
        Operation locked = thread;
        locked.off = locked.lockData = true; locked.rpm = 777;
        State s = with({contour, locked, last});
        Operation plain = contour;
        plain.textBefore = plain.textAfter = "x"; plain.stop = 0; // what the process has of it is not used
        auto made = halves(plain);
        made.push_back(thread);
        QCOMPARE(redo(s, {1, 2}, made), std::vector<int>{3});
        QCOMPARE(tiles(s), QString("1 2 3- 4 "));
        const auto& o = s.operations;
        QVERIFY(o[0].part == 1 && o[0].stop == 2 && o[0].textBefore == "M8" && o[0].textAfter.empty());
        QVERIFY(o[1].part == 2 && o[1].stop == 1 && o[1].textBefore.empty() && o[1].textAfter == "M98P1" && !o[1].lockData);
        QVERIFY(o[2].process == Process::Thread && o[2].lockData && o[2].rpm == 777 && o[3].process == Process::Code);
        // And back to one cut.
        QCOMPARE(redo(s, {1, 2, 3}, {plain, thread}), std::vector<int>{3});
        QCOMPARE(tiles(s), QString("1 3- 4 "));
        QVERIFY(s.operations[0].part == 0 && s.operations[0].stop == 1 && s.operations[0].textBefore == "M8" && s.operations[0].textAfter == "M98P1");
        // The numbers of one function mean nothing in another: no constant cutting speed in a drill.
        Operation rough, drill;
        rough.process = Process::Rough; rough.css = true; rough.maxRpm = 1200; rough.feed = 0.25; rough.lockData = true; rough.off = true;
        drill.process = Process::Drill; drill.css = false; drill.rpm = 500; drill.feed = 0.1;
        s = with({rough});
        QVERIFY(redo(s, {1}, {drill}).empty());
        QVERIFY(!s.operations[0].css && s.operations[0].rpm == 500 && s.operations[0].feed == 0.1 && !s.operations[0].lockData && s.operations[0].off);
        // One that is deactivated stays so in both halves.
        contour.off = true;
        s = with({contour});
        redo(s, {1}, halves(plain));
        QCOMPARE(tiles(s), QString("1- 2- "));
        // Another shape in between: each keeps its own.
        Operation a = contour, b = contour;
        a.off = false; b.features = {2};
        s = with({a, b});
        Operation c = a;
        c.features = {3}; c.off = false; b.off = false;
        redo(s, {1, 2}, {c, b});
        QCOMPARE(tiles(s), QString("1 2- "));
    }
    void partingPecksAndRunIn() {
        doc.edit("part", [](State& s) {
            s.setup.partLength = 50; s.setup.stockDiameter = 60; s.setup.faceAllowance = 0; s.setup.backAllowance = 60;
            s.part = rectangle({-50, 0, 0, 30});
            Tool blade; blade.kind = ToolKind::Groove; blade.width = 3; blade.noseRadius = 0.2; blade.edgeLength = 35; blade.number = 40; blade.tile = 40; blade.name = "Blad";
            Tool drill; drill.kind = ToolKind::Drill; drill.diameter = 20; drill.edgeLength = 80; drill.number = 41; drill.tile = 41; drill.name = "Bor";
            s.tools.push_back(blade);
            s.tools.push_back(drill);
        });
        auto* form = w->processPalette();
        const auto box = [&](const char* name) { auto* b = form->findChild<QDoubleSpinBox*>(name); if (!b) qFatal("no field %s", name); return b; };
        const auto good = [&] { w->waitForPaths(); for (const auto& r : w->results()) { if (!r.error.empty()) return QString::fromStdString(r.error); for (const auto& p : r.problems) return QString::fromStdString(p); } return QString(); };
        w->placeProcess(Process::Drill, 1, 41);
        auto* way = form->findChild<QComboBox*>("peckWay");
        QVERIFY(way && !way->isVisibleTo(form)); // without pecks there is nothing between them
        box("peck")->setValue(8);
        QVERIFY(way->isVisibleTo(form) && !box("peckRetract")->isVisibleTo(form));
        QCOMPARE(way->currentIndex(), 1);
        way->setCurrentIndex(0);
        QVERIFY(box("peckRetract")->isVisibleTo(form));
        box("peckRetract")->setValue(0.5);
        box("holeDepth")->setValue(40);
        shot("boring_steg");
        form->close();
        QVERIFY(w->doIt());
        QCOMPARE(good(), QString());
        QVERIFY(doc.state().operations[0].peckShort && doc.state().operations[0].peckRetract == 0.5);

        w->clearProcesses();
        w->placeProcess(Process::CutOff, 1, 40);
        QCOMPARE(box("slowLast")->value(), 4.0);
        box("slowLast")->setValue(0);
        QVERIFY(!box("slowFeed")->isEnabled() && !box("slowRpm")->isEnabled());
        box("slowLast")->setValue(6);
        QVERIFY(box("slowFeed")->isEnabled());
        box("slowFeed")->setValue(40);
        box("slowRpm")->setValue(600);
        box("edgeBreak")->setValue(1);
        shot("avstikk_slutt");
        form->close();
        doc.edit("limits", [](State& s) { Operation& o = s.processes[0].op; o.limits.zEnd = -50; o.cutOffX = 10; o.limits.zStart.reset(); });
        QVERIFY(w->doIt());
        QCOMPARE(good(), QString());
        const QString nc = dir.filePath("avstikk_slutt.EIA");
        QVERIFY(w->post(nc));
        QFile f(nc);
        QVERIFY(f.open(QIODevice::ReadOnly) && f.readAll().contains("G97S600"));
        w->simPalette()->open();
        w->setPlayback(w->playbackLength());
        w->viewer()->fitAll();
        shot("avstikk_fas");
        w->simPalette()->close();
        // They are in the file, and come back with the operation.
        const auto before = doc.state().operations;
        const QString file = dir.filePath("avstikk.ncam");
        QCOMPARE(doc.save(file), QString());
        QCOMPARE(doc.load(file), QString());
        QCOMPARE(doc.state().operations, before);
        w->openOperation(2);
        QCOMPARE(box("edgeBreak")->value(), 1.0);
        QCOMPARE(box("slowRpm")->value(), 600.0);
        form->close();

        w->clearProcesses();
        w->placeProcess(Process::Thread, 1);
        auto* cycle = form->findChild<QCheckBox*>("threadCycle");
        auto* passes = form->findChild<QLabel*>("passes");
        QVERIFY(cycle && passes);
        cycle->setChecked(true);
        QVERIFY(!box("smallestCut")->isEnabled() && !box("flankFree")->isEnabled() && box("runIn")->isEnabled());
        const QString automatic = passes->text();
        box("runIn")->setValue(12);
        QVERIFY(passes->text() != automatic && passes->text().contains("12"));
        cycle->setChecked(false);
        QVERIFY(box("smallestCut")->isEnabled() && box("flankFree")->isEnabled());
        const QString many = passes->text();
        box("smallestCut")->setValue(0.3);
        QVERIFY(passes->text() != many); // fewer of them
        box("flankFree")->setValue(0.5);
        shot("gjenge_innlop");
        w->commitForms();
        const Operation o = doc.state().processes[0].op;
        QVERIFY(o.threadRunIn == 12 && o.smallestCut == 0.3 && o.flankFree == 0.5 && !o.threadCycle);
        form->close();
    }
    // Colours for what is left, and how long an edge lasts.
    void comparisonAndToolLife() {
        doc.edit("part", [](State& s) {
            s.setup.partLength = 60; s.setup.stockDiameter = 60;
            s.part = unite(cylinderStock(60, 50, 0, 0, 0), {});
            s.part = subtract(s.part, rectangle({-25, 5, 15, 40}));
            Operation o; o.process = Process::Rough; o.tile = 1; o.finishStock = 0.4; o.finishPass = false; o.limits.zEnd = -60;
            Operation f; f.process = Process::Contour; f.tile = 2; f.limits.zEnd = -20;
            s.operations = {o, f};
            s.tools[0].life = 15;
        });
        w->waitForPaths();
        for (const auto& r : w->results()) QVERIFY2(r.error.empty(), r.error.c_str());
        w->simPalette()->open();
        w->setPlayback(w->playbackLength());
        auto* on = w->simPalette()->findChild<QToolButton*>("compare");
        QVERIFY(on);
        on->click();
        auto* text = w->simPalette()->findChild<QLabel*>("difference");
        QVERIFY(text->isVisible());
        const Comparison& c = w->viewer()->comparison(0);
        QVERIFY(c.most > 0.3);
        QVERIFY(c.least > -0.05);
        w->viewer()->fitAll();
        shot("sammenligning");
        QCOMPARE(text->text().section("<br>", 0, 0).count("mm"), 1); // the unit of the colours once, after the last number
        // A click on the place shows it, with its number.
        QVERIFY(text->text().contains("href='most'"));
        emit text->linkActivated("most");
        QTest::qWait(50);
        shot("sammenligning_sted");
        {
            const QPoint there = w->viewer()->onScreen(gp_Pnt(c.mostAt.x, 0, c.mostAt.z));
            QVERIFY(std::abs(there.x() - w->viewer()->width() / 2) < 4 && std::abs(there.y() - w->viewer()->height() * 0.4) < 4);
        }
        const QPoint at = w->viewer()->onScreen(gp_Pnt(c.mostAt.x, 0, c.mostAt.z));
        QTest::mouseMove(w->viewer(), at);
        QTest::qWait(50);
        shot("sammenligning_tall");
        on->click();
        QVERIFY(!text->isVisible());
        w->simPalette()->close();
        w->openTool(1);
        auto* life = w->toolPalette()->findChild<QDoubleSpinBox*>("life");
        QVERIFY(life);
        QCOMPARE(life->value(), 15.0);
        w->toolPalette()->close();
        w->report()->open();
        QTRY_VERIFY(w->report()->html().contains("deler per egg"));
        w->report()->close();
    }
    // What belonged to one part must not turn up in the next, and a form that is only looked at changes nothing.
    void anotherPartStartsClean() {
        doc.edit("part", [](State& s) {
            s.pen().shape({line(0, 0, 0, 40), line(0, 40, -30, 40), line(-30, 40, -30, 80)}, false);
            ProcessTile p; p.tile = 1; p.hasProcess = p.hasTool = true; p.op.process = Process::Rough;
            p.op.depthOfCut = 1.23456789; p.op.pitch = 25.4 / 11.5;
            s.processes = {p};
        });
        const int f = doc.state().sketch.items.front().feature() ? doc.state().sketch.items.front().id : doc.state().sketch.items.front().links[0];
        w->viewer()->select(doc.state().sketch.connected(f).features);
        QVERIFY(w->markers());
        const Markers whole = *w->markers();
        w->openProcess(1);
        w->processPalette()->close();
        QVERIFY(doc.undoText() == "part");
        QCOMPARE(doc.state().processes[0].op.depthOfCut, 1.23456789);
        const QString file = dir.filePath("Aksel 12.5.ncam");
        QCOMPARE(doc.save(file), QString());
        QVERIFY(w->moveMarker(true, -12).isEmpty());
        QVERIFY(distance(w->markers()->b, whole.b) > 5);
        QCOMPARE(doc.load(file), QString());
        QVERIFY(w->viewer()->selection().empty());
        w->viewer()->select(doc.state().sketch.connected(f).features);
        QVERIFY(w->markers());
        QVERIFY(distance(w->markers()->b, whole.b) < 1e-6);
        // An operation without its tool would else be cut with another one.
        doc.edit("operation", [](State& s) { Operation o; o.process = Process::Rough; o.tile = 1; o.toolId = 0; s.operations = {o}; });
        QCOMPARE(doc.save(file), QString());
        QFile in(file);
        QVERIFY(in.open(QIODevice::ReadOnly));
        QJsonObject root = QJsonDocument::fromJson(in.readAll()).object();
        in.close();
        root["tools"] = QJsonArray();
        QFile out(file);
        QVERIFY(out.open(QIODevice::WriteOnly | QIODevice::Truncate));
        out.write(QJsonDocument(root).toJson());
        out.close();
        QVERIFY(!doc.load(file).isEmpty());
    }
    // Stand in a number field, hold Alt, and click the model.
    void numbersFromTheModel() {
        doc.edit("shaft", [](State& s) { s.addBody("Aksel", *cad::revolve({{line(0, 0, 0, 40), line(0, 40, -30, 40), line(-30, 40, -30, 70), line(-30, 70, -60, 70), line(-60, 70, -60, 0), line(-60, 0, 0, 0)}})); });
        w->placeProcess(Process::Rough, 1);
        w->openProcess(1);
        w->processPalette()->move(w->mapToGlobal(QPoint(700, 420)));
        auto* v = w->viewer();
        v->setView(gp_Dir(0.45, 1, 0.55), gp_Dir(1, 0, 0)); // the test before can have turned it
        v->fitAll();
        const auto open = [&](const char* what) {
            QDoubleSpinBox* found = nullptr;
            for (auto* f : w->processPalette()->findChildren<QFormLayout*>()) for (int r = 0; r < f->rowCount(); ++r) {
                auto *l = f->itemAt(r, QFormLayout::LabelRole), *c = f->itemAt(r, QFormLayout::FieldRole);
                const auto* text = l ? qobject_cast<QLabel*>(l->widget()) : nullptr;
                if (!text || !c || !c->widget() || text->text() != what) continue;
                if (auto* tick = c->widget()->findChild<QCheckBox*>()) tick->setChecked(true);
                found = qobject_cast<QDoubleSpinBox*>(c->widget());
                if (!found) found = c->widget()->findChild<QDoubleSpinBox*>();
            }
            return found;
        };
        const auto alt = [&](const gp_Pnt& p) {
            const QPoint at = v->onScreen(p);
            QMouseEvent move(QEvent::MouseMove, QPointF(at), QPointF(v->mapToGlobal(at)), Qt::NoButton, Qt::NoButton, Qt::AltModifier);
            QApplication::sendEvent(v, &move);
            QTest::mouseClick(v, Qt::LeftButton, Qt::AltModifier, at);
        };
        const auto seen = [](double z, double r) { return gp_Pnt(r * std::sqrt(0.5), r * std::sqrt(0.5), z); }; // the side towards the viewer
        QDoubleSpinBox *end = open("Slutt Z"), *big = open("Største diameter"), *clear = open("Klaring");
        QVERIFY(end && big && clear);
        QSignalSpy filled(v, &Viewer::taken);
        w->processPalette()->activateWindow();
        big->setFocus();
        QTRY_VERIFY(big->hasFocus());
        { // what the click gives is shown at the mouse
            const QPoint at = v->onScreen(seen(-45, 35));
            QMouseEvent move(QEvent::MouseMove, QPointF(at), QPointF(v->mapToGlobal(at)), Qt::NoButton, Qt::NoButton, Qt::AltModifier);
            QApplication::sendEvent(v, &move);
            shot("hent_maal");
        }
        alt(seen(-45, 35));
        QCOMPARE(filled.size(), 1);
        QCOMPARE(big->value(), 70.0);
        QVERIFY(v->selection().empty()); // nothing was selected
        clear->setFocus();
        QTRY_VERIFY(clear->hasFocus());
        alt(seen(-15, 20));
        QCOMPARE(clear->value(), 30.0); // the length of the cylinder
        end->setFocus();
        QTRY_VERIFY(end->hasFocus());
        alt(seen(-30, 34.95)); // the edge at the shoulder
        QCOMPARE(filled.size(), 3);
        QCOMPARE(end->value(), -30.0);
        // The other way in, for window managers that keep Alt and a click: once, without Alt.
        v->takeOnce();
        QTest::mouseClick(v, Qt::LeftButton, {}, v->onScreen(seen(-60, 35)));
        QCOMPARE(end->value(), -60.0);
        QTest::mouseClick(v, Qt::LeftButton, {}, v->onScreen(seen(-45, 35)));
        QCOMPARE(filled.size(), 4); // selects again
        QVERIFY(!v->selection().empty());
        v->clearSelection();
        v->takeOnce(); // Esc is for this, and the form stays
        end->setFocus();
        QTest::keyClick(end, Qt::Key_Escape);
        QVERIFY(w->processPalette()->isVisible());
        QTest::mouseClick(v, Qt::LeftButton, {}, v->onScreen(seen(-45, 35)));
        QCOMPARE(filled.size(), 4);
        QVERIFY(!v->selection().empty());
        w->processPalette()->close();
        QCOMPARE(doc.state().processes[0].op.limits.zEnd.value_or(0), -60.0);
        QCOMPARE(doc.state().processes[0].op.limits.xMax.value_or(0), 35.0);
    }
    void millimetresAndInches() {
        draw({line(0, 50.8, -25.4, 50.8)});
        w->openSetup();
        auto* form = w->setupPalette();
        form->findChild<QComboBox*>("unit")->setCurrentIndex(1);
        QTest::qWait(50);
        shot("dokument_tommer");
        form->close();
        QVERIFY(doc.state().setup.inch && inches());
        QCOMPARE(doc.state().setup.stockDiameter, Setup{}.stockDiameter);
        w->placeProcess(Process::Rough, 1);
        shot("prosess_tommer");
        QDoubleSpinBox* depth = nullptr;
        for (auto* b : w->processPalette()->findChildren<QDoubleSpinBox*>()) if (b->value() == 2.0 && !depth) depth = b;
        QVERIFY(depth && depth->text().endsWith("in"));
        const Operation before = doc.state().processes[0].op;
        w->processPalette()->close();
        QCOMPARE(doc.state().processes[0].op, before); // looking at it does not round anything
        LengthBox box;
        box.setRange(-1000, 1000);
        QTest::keyClicks(&box, "x"); // not a number
        box.lineEditForTests()->selectAll();
        QTest::keyClicks(&box, "0.5");
        box.interpretText();
        QCOMPARE(box.value(), 12.7);
        box.lineEditForTests()->selectAll();
        QTest::keyClicks(&box, "1 3/8");
        box.interpretText();
        QVERIFY(std::abs(box.value() - 34.925) < 1e-5);
        // A tool in inches beside the ones in millimetres.
        w->openTool(200);
        QVERIFY(doc.state().tools.back().inch && !doc.state().tools.front().inch);
        auto* unit = w->toolPalette()->findChild<QComboBox*>("toolUnit");
        QCOMPARE(unit->currentIndex(), 1);
        shot("verktoy_tommer");
        w->toolPalette()->close();
        w->openTool(1);
        unit = w->toolPalette()->findChild<QComboBox*>("toolUnit");
        QCOMPARE(unit->currentIndex(), 0);
        w->toolPalette()->close();
        doc.undo(); // the new tool
        doc.edit("mm", [](State& s) { s.setup.inch = false; });
        QVERIFY(!inches());
    }
    // A sum can be typed in the number fields, and becomes a number when the field is left.
    void sumsInNumberFields() {
        for (const auto& [text, want] : std::initializer_list<std::pair<const char*, std::optional<double>>>{{"30-2.5", 27.5}, {"12/3", 4}, {"2*(4+1)", 10}, {"1 3/8", 1.375}, {"-5+2", -3}, {"3,5*2", 7}, {"1+2*3", 7}, {"8/2/2", 2}, {"10-3-2", 5}, {" 4 ", 4}, {".5+.5", 1}, {"-(2+1)", -3},
                                                                                     {"2*-3", -6}, {"", {}}, {"30-", {}}, {"1/0", {}}, {"(2+1", {}}, {"2)", {}}, {"1 3", {}}, {"a", {}}, {"1e3", {}}, {"1..2", {}}, {"+", {}}, {"--40", {}}, {"30--5", 35}}) {
            const auto got = sumOf(text);
            QVERIFY2(got.has_value() == want.has_value() && (!want || std::abs(*got - *want) < 1e-12), text);
        }
        w->placeProcess(Process::Rough, 1);
        auto* form = w->processPalette();
        QDoubleSpinBox *depth = nullptr, *feed = nullptr;
        for (auto* b : form->findChildren<QDoubleSpinBox*>()) { if (b->value() == 2.0 && !depth) depth = b; if (b->suffix().startsWith(" mm/")) feed = b; }
        QVERIFY(depth && feed);
        const auto type = [](QDoubleSpinBox* b, const char* text) { b->setFocus(); b->selectAll(); QTest::keyClicks(b, text); };
        type(depth, "3-0,5");
        QCOMPARE(depth->value(), 3.0); // not before it is finished
        QTest::keyClick(depth, Qt::Key_Return);
        QCOMPARE(depth->value(), 2.5);
        QCOMPARE(depth->text(), QString("2.5 mm").replace("2.5", depth->textFromValue(2.5)));
        type(feed, "1/4"); // and Do It is pressed while the field has the focus
        w->commitForms();
        QCOMPARE(doc.state().processes[0].op.feed, 0.25);
        QCOMPARE(doc.state().processes[0].op.depthOfCut, 2.5);
        // A sign at the end is left out. Anything else that is not finished, or that the field cannot have, changes nothing.
        const auto gives = [&](QAbstractSpinBox* b, const char* text) { b->setFocus(); b->selectAll(); QTest::keyClicks(b, text); QTest::keyClick(b, Qt::Key_Return); };
        gives(depth, "3*");
        QCOMPARE(depth->value(), 3.0);
        for (const char* bad : {"2*(4+1", "1/0", "-1", "1-5", "9999999", "--2", "-", ""}) { gives(depth, bad); QVERIFY2(depth->value() == 3.0, bad); }
        gives(depth, "1 3/8");
        QCOMPARE(depth->value(), 1.375);
        gives(depth, "0.3125*25.4"); // more decimals than the field has
        QCOMPARE(depth->value(), 7.938);
        gives(depth, "-5+7,5");
        QCOMPARE(depth->value(), 2.5);
        QGuiApplication::clipboard()->setText("2,25");
        depth->selectAll();
        QTest::keyClick(depth, Qt::Key_V, Qt::ControlModifier);
        QTest::keyClick(depth, Qt::Key_Return);
        QCOMPARE(depth->value(), 2.25);
        w->processPalette()->close();
        doc.edit("clear", [](State& s) { s.processes.clear(); });

        // Fields that are not updated before the number is finished, limits of their own, and whole numbers.
        SumBox angle;
        angle.setRange(0, 89.999);
        angle.setDecimals(3);
        angle.setValue(10);
        angle.show();
        for (const bool at_once : {true, false}) {
            angle.setKeyboardTracking(at_once);
            gives(&angle, "90/2"); QCOMPARE(angle.value(), 45.0);
            gives(&angle, "40+"); QCOMPARE(angle.value(), 40.0);
            gives(&angle, "360"); QCOMPARE(angle.value(), 40.0);
            gives(&angle, "360/8"); QCOMPARE(angle.value(), 45.0);
        }
        WholeBox many;
        many.setRange(1, 360);
        many.setSuffix(" x");
        many.show();
        gives(&many, "24/2"); QCOMPARE(many.value(), 12);
        gives(&many, "12-3"); QCOMPARE(many.value(), 9);
        gives(&many, "7/2"); QCOMPARE(many.value(), 9);
        gives(&many, "720/4"); QCOMPARE(many.value(), 180);
        gives(&many, "5"); QCOMPARE(many.text(), QString("5 x"));

        // Threads per inch sets the pitch, and the pitch sets it back.
        w->placeProcess(Process::Thread, 1);
        QDoubleSpinBox* tpi = nullptr;
        for (auto* b : form->findChildren<QDoubleSpinBox*>()) if (std::abs(b->value() - 25.4 / 1.5) < 0.01) tpi = b;
        QVERIFY(tpi);
        gives(tpi, "11.5");
        QCOMPARE(tpi->value(), 11.5);
        gives(tpi, "11 1/2");
        QCOMPARE(tpi->value(), 11.5);
        gives(tpi, "25.4/2");
        QCOMPARE(tpi->value(), 12.7);
        w->commitForms();
        QVERIFY(std::abs(doc.state().processes[0].op.pitch - 2) < 1e-3);
        w->processPalette()->close();
        doc.edit("clear", [](State& s) { s.processes.clear(); });

        using Depths = std::vector<double>;
        QCOMPARE(typedDepths("5; 9; 24/2"), (Depths{5, 9, 12}));
        QCOMPARE(typedDepths("5; 10 + 2.5"), (Depths{5, 12.5}));
        QCOMPARE(typedDepths("5 9 12"), (Depths{5, 9, 12}));
    }
    void theButtonSaysWhatItReplaces() {
        draw({line(0, 30, -40, 30), line(-40, 30, -40, 45)});
        const int first = doc.state().sketch.items.front().id;
        w->geometry()->selectShape(first);
        w->placeProcess(Process::Rough, 1);
        w->placeTool(1, 1);
        w->placeProcess(Process::Contour, 2);
        w->placeTool(2, 2);
        auto* go = w->findChild<QPushButton*>("formDoIt");
        const auto redo = [this](const QString& tiles) { return nb.translate("MainWindow", "Redo %1", "operations").arg(tiles); };
        const QString changed = nb.translate("MainWindow", "Changed, press Redo");
        const auto marked = [&] { std::set<int> t; for (int i = 1; i < 9; ++i) if (const Tile* a = w->operationList()->tile(i); a && a->detail == changed) t.insert(i); return t; };
        using Set = std::set<int>;
        QCOMPARE(go->text(), nb.translate("MainWindow", "Do It"));
        QVERIFY(w->doIt());
        QCOMPARE(go->text(), redo("1, 2"));
        QCOMPARE(go->property("look").toString(), "again");
        QCOMPARE(marked(), Set{});
        // A number that is not in the operations yet.
        doc.edit("depth", [](State& s) { s.processes[0].op.depthOfCut = 1.5; });
        QCOMPARE(marked(), (Set{1, 2}));
        w->openProcess(1);
        w->waitForPaths();
        QTest::qWait(50);
        shot("endret_trykk_redo");
        w->processPalette()->close();
        w->operationList()->select({});
        QCOMPARE(go->text(), nb.translate("MainWindow", "Do It"));
        QCOMPARE(marked(), Set{}); // Do It makes new ones now
        w->operationList()->select({1, 2});
        QCOMPARE(marked(), (Set{1, 2}));
        QVERIFY(w->doIt(true));
        QCOMPARE(marked(), Set{});
        doc.edit("depth", [](State& s) { s.processes[0].op.depthOfCut = 2; });
        QCOMPARE(marked(), (Set{1, 2}));
        doc.undo();
        QCOMPARE(marked(), Set{});
        // The same once more is told, for it is seldom what was meant.
        QVERIFY(w->doIt());
        QCOMPARE(doc.state().operations.size(), 4u);
        QVERIFY(w->statusBar()->currentMessage().contains("3, 4"));
        QCOMPARE(go->text(), redo("3, 4"));
        doc.undo();
        // Back from an operation nothing has been changed, also when its form is closed.
        w->clearProcesses();
        w->statusBar()->clearMessage();
        w->openOperation(1);
        QCOMPARE(go->text(), redo("1, 2"));
        w->processPalette()->close();
        QCOMPARE(marked(), Set{});
        // A marker that is moved counts, and so does another process beside it.
        QVERIFY(w->markers());
        w->placeMarker(true, {-20, 30});
        QCOMPARE(marked(), (Set{1, 2}));
        QVERIFY(w->doIt(true));
        QCOMPARE(marked(), Set{});
        // Another tool, or another shape, is the next operation under way.
        w->placeTool(7, 1);
        QCOMPARE(marked(), Set{});
        w->placeTool(1, 1);
        doc.edit("depth", [](State& s) { s.processes[0].op.depthOfCut = 3; });
        QCOMPARE(marked(), (Set{1, 2}));
        draw({line(-60, 50, -80, 50)});
        w->geometry()->selectShape(doc.state().sketch.items.back().id);
        QCOMPARE(marked(), Set{});
        w->viewer()->select({first + 1, first}); // the same shape, clicked the other way round
        QCOMPARE(marked(), (Set{1, 2}));
        // Redo makes both of them, so it is not asked for when only one would be replaced.
        w->operationList()->select({1});
        QCOMPARE(marked(), Set{});
        w->operationList()->select({1, 2});
        // The name, the comment and the place of a tool change nothing.
        const auto tools = doc.state().tools;
        doc.edit("tool", [](State& s) { Tool& t = s.tools[static_cast<std::size_t>(s.processes[0].op.toolId)]; t.comment = "SPARE EDGE"; t.life = 12; t.tile = 40; });
        QCOMPARE(marked(), (Set{1, 2}));
        doc.edit("tool", [&](State& s) { s.tools = tools; });
        // Opened again the change is forgotten, and made once more it is a change again.
        w->openOperation(1);
        QCOMPARE(marked(), Set{});
        doc.edit("depth", [](State& s) { s.processes[0].op.depthOfCut = 3; });
        QCOMPARE(marked(), (Set{1, 2}));
        QVERIFY(w->doIt(true));
        // The operations and the markers follow the shape when it is changed.
        QVERIFY(w->markers());
        doc.edit("shape", [](State& s) { for (Element& i : s.sketch.items) i.p.x -= 2; });
        QCOMPARE(marked(), Set{});
        w->resetMarkers();
        QCOMPARE(marked(), (Set{1, 2})); // they were moved
        QVERIFY(w->doIt(true));
        QCOMPARE(marked(), Set{});
        // Locked data is kept by Redo, and a change of it is not asked for.
        doc.edit("lock", [](State& s) { for (Operation& o : s.operations) o.lockData = true; });
        doc.edit("feed", [](State& s) { s.processes[0].op.feed = 0.123; });
        QCOMPARE(marked(), Set{});
        QVERIFY(w->doIt(true));
        QVERIFY(std::abs(doc.state().operations[0].feed - 0.123) > 1e-6);
        QVERIFY2(w->statusBar()->currentMessage().endsWith(": 1"), qPrintable(w->statusBar()->currentMessage()));
        w->clearProcesses();
    }
    void palettesRememberAndFit() {
        const auto room = QGuiApplication::primaryScreen()->availableGeometry();
        // More than the screen has room for gets a bar, and the title stays.
        Palette low("LOW", w.get());
        low.place({40, 300});
        auto* many = new QWidget;
        auto* rows = new QFormLayout(many);
        std::vector<QDoubleSpinBox*> fields;
        for (int i = 0; i < 60; ++i) { fields.push_back(new QDoubleSpinBox); rows->addRow(QString::number(i), fields.back()); if (i >= 5) rows->setRowVisible(i, false); }
        low.body()->addWidget(many);
        low.open();
        QTRY_VERIFY(low.height() < 400);
        const QPoint at = low.pos();
        auto* bar = low.findChild<QScrollArea*>()->verticalScrollBar();
        QVERIFY(!bar->isVisible());
        const auto wheel = [](QWidget* on) { QWheelEvent e(QPointF(5, 5), on->mapToGlobal(QPointF(5, 5)), {}, {0, -120}, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false); QApplication::sendEvent(on, &e); };
        fields[1]->setValue(50);
        wheel(fields[1]);
        QCOMPARE(fields[1]->value(), 49.0);
        for (int i = 5; i < 60; ++i) rows->setRowVisible(i, true);
        QTRY_VERIFY(bar->isVisible());
        QTRY_VERIFY(room.contains(low.geometry()));
        QTRY_VERIFY(low.height() > room.height() - 40);
        QTest::qWait(50);
        w->setFocus();
        wheel(fields[1]); // it scrolls, and the number stays
        QCOMPARE(fields[1]->value(), 49.0);
        QVERIFY2(bar->value() > 0, qPrintable(QStringLiteral("%1 of %2, step %3, focus %4").arg(bar->value()).arg(bar->maximum()).arg(bar->singleStep()).arg(fields[1]->hasFocus())));
        QCOMPARE(fields[1]->focusPolicy(), Qt::StrongFocus);
        for (int i = 5; i < 60; ++i) rows->setRowVisible(i, false);
        QTRY_VERIFY(low.height() < 400);
        QTRY_COMPARE(low.pos(), at); // and back to where the user had it
        // While there is room it has no bar, and it gets its height before anything else is drawn.
        const int small = low.height();
        rows->setRowVisible(5, true);
        QCoreApplication::sendPostedEvents();
        QVERIFY(low.height() > small);
        QVERIFY(!bar->isVisible());
        QCOMPARE(low.findChild<QScrollArea*>()->viewport()->height(), many->parentWidget()->height());
        // Opened with more in it than the last time, it is still inside the screen.
        low.move(room.left() + 50, room.bottom() - low.height() - 10);
        const QPoint lowest = low.pos();
        low.close();
        for (int i = 5; i < 14; ++i) rows->setRowVisible(i, true);
        low.open();
        QTest::qWait(20);
        QVERIFY(!bar->isVisible());
        QVERIFY(low.height() > small + 100);
        QVERIFY2(room.contains(low.geometry()), qPrintable(QStringLiteral("%1 + %2 of %3").arg(low.y()).arg(low.height()).arg(room.height())));
        for (int i = 5; i < 14; ++i) rows->setRowVisible(i, false);
        low.close();
        low.open();
        QTRY_COMPARE(low.pos(), lowest);
        // It goes along with the main window, and comes back with it, also when the screen was too small on the way.
        const QPoint home = w->pos();
        w->move(home + QPoint(20, 400));
        QTRY_VERIFY(low.pos() != lowest);
        QVERIFY(room.contains(low.geometry()));
        w->move(home);
        QTRY_COMPARE(low.pos(), lowest);
        // The field that is being used follows the wheel, but not when it only comes under the mouse on the way.
        for (int i = 5; i < 60; ++i) rows->setRowVisible(i, true);
        QTRY_VERIFY(bar->isVisible());
        bar->setValue(0);
        low.activateWindow();
        fields[2]->setFocus();
        if (fields[2]->hasFocus()) {
            fields[2]->setValue(50);
            const QPointF mouse = fields[1]->mapToGlobal(QPointF(5, 5));
            const auto turn = [&](QWidget* on, QPointF where) { QWheelEvent e(QPointF(5, 5), where, {}, {0, -120}, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false); QApplication::sendEvent(on, &e); };
            turn(fields[1], mouse);
            QVERIFY(bar->value() > 0);
            const int now = bar->value();
            turn(fields[2], mouse);
            QCOMPARE(fields[2]->value(), 50.0);
            QVERIFY(bar->value() > now);
            turn(fields[2], mouse + QPointF(0, 30));
            QCOMPARE(fields[2]->value(), 49.0);
        } else qWarning("no focus on the hidden screen");
        low.close();
        // Another tool starts at the top of its form.
        w->openTool(1);
        auto* tools = w->toolPalette()->findChild<QScrollArea*>()->verticalScrollBar();
        QTest::qWait(20);
        if (tools->isVisible()) {
            tools->setValue(tools->maximum());
            w->openTool(2);
            QCOMPARE(tools->value(), 0);
        } else qWarning("the tool form has no bar on this screen");
        w->toolPalette()->close();

        // A palette that can be resized has the same size the next time.
        const QString size = "paletteSizes/WIDE";
        QSettings().remove(size);
        {
            Palette wide("WIDE", w.get(), true);
            wide.open();
            QTest::mousePress(wide.findChild<QSizeGrip*>(), Qt::LeftButton);
            QTest::mouseRelease(wide.findChild<QSizeGrip*>(), Qt::LeftButton);
            wide.resize(431, 287);
            wide.close();
        }
        QCOMPARE(QSettings().value(size).toSize(), QSize(431, 287));
        {
            Palette wide("WIDE", w.get(), true);
            wide.open();
            QCOMPARE(wide.size(), QSize(431, 287));
            wide.putBack();
            QVERIFY(wide.size() != QSize(431, 287) && !QSettings().contains(size));
            wide.close();
        }

        // The lists at the sides.
        auto* columns = w->findChild<QSplitter*>("columns");
        const auto first = columns->sizes();
        columns->setSizes({260, first[1] - 88, first[2]});
        const auto wider = columns->sizes();
        QVERIFY(wider[0] > first[0] + 50);
        w->keepLayout();
        Document empty;
        MainWindow again(empty);
        again.resize(w->size());
        again.show();
        QTRY_VERIFY(std::abs(again.findChild<QSplitter*>("columns")->sizes()[0] - wider[0]) < 12);
        again.palettesBack();
        QTRY_VERIFY(std::abs(again.findChild<QSplitter*>("columns")->sizes()[0] - 172) < 12);
        QVERIFY(!QSettings().contains("window/place"));
        again.close();
        QSettings().remove("window");
        columns->setSizes(first);
    }
    // The eye is the user's own: going into a workgroup and out of it again does not change it.
    void eyesStayAsTheyAreSet() {
        draw({line(0, 40, -30, 40)});
        w->newGroup("B");
        w->newGroup("C");
        w->groups()->toggleEye(1);
        const auto eyes = [&] { std::vector<bool> v; for (const Workgroup& g : doc.state().groups) v.push_back(g.visible); return v; };
        const auto before = eyes();
        QVERIFY(before[0]);
        // The current workgroup is seen also with a closed eye, so its eye is open, and only weaker than the others.
        {
            const auto eye = [&](int row) { auto* t = w->groups()->findChild<QTreeWidget*>(); for (QTreeWidgetItemIterator i(t); *i; ++i) if ((*i)->data(0, Qt::UserRole).toInt() == row && !(*i)->icon(1).isNull()) return (*i)->icon(1).pixmap(32).toImage().convertToFormat(QImage::Format_ARGB32); return QImage(); };
            w->selectGroup(1);
            const QImage open = eye(1);
            w->groups()->toggleEye(1);
            QVERIFY(!doc.state().group(1)->visible && doc.state().shown(*doc.state().group(1)));
            const QImage weak = eye(1);
            QVERIFY(!open.isNull() && open.size() == weak.size());
            int most = 0;
            for (int y = 0; y < open.height(); ++y) for (int x = 0; x < open.width(); ++x) { most = std::max(most, qAlpha(weak.pixel(x, y))); QVERIFY(std::abs(0.55 * qAlpha(open.pixel(x, y)) - qAlpha(weak.pixel(x, y))) < 4); }
            QVERIFY(most > 100 && most < 180);
            w->groups()->open();
            shot("oye_gjeldende");
            w->groups()->close();
            w->groups()->toggleEye(1);
        }
        for (const int g : {2, 1, 3, 1, 2}) { w->selectGroup(g); QCOMPARE(eyes(), before); QVERIFY(doc.state().shown(*doc.state().group(g))); }
        QVERIFY(doc.state().shown(*doc.state().group(1)) && !doc.state().shown(*doc.state().group(3)));
        w->groups()->toggleEye(1);
        w->selectGroup(1);
        w->selectGroup(2);
        QVERIFY(!doc.state().shown(*doc.state().group(1)));
    }
    void categories() {
        doc.edit("c", [](State& s) { s.groupCategories = {"OP10", "OP20"}; });
        w->newGroup("A");
        w->groups()->open();
        auto* groups = dynamic_cast<CategoryTree*>(w->groups()->findChild<QTreeWidget*>());
        QVERIFY(groups && groups->dropped);
        groups->dropped({1, 2}, "OP10");
        QCOMPARE(doc.state().group(2)->category, QString("OP10"));
        w->groups()->chooseCategory(QString("OP20"));
        w->groups()->run("new");
        QCOMPARE(doc.state().groups.back().category, QString("OP20"));
        w->systems()->open();
        QCOMPARE(doc.state().planeCategories, QStringList({"Main", "Sub"}));
        for (int i = 0; i < kStandardPlanes; ++i) QCOMPARE(doc.state().planes[static_cast<std::size_t>(i)].category, QString(i < 3 ? "Main" : "Sub"));
        w->systems()->chooseCategory(QString("Sub"));
        w->systems()->run("new");
        QCOMPARE(doc.state().planes.back().category, QString("Sub"));
        QVERIFY(doc.state().planes.back().second);
        // The right-click menu is about the row that was clicked.
        w->systems()->run("new");
        QCOMPARE(doc.state().activePlane, 7);
        {
            auto* tree = w->systems()->findChild<QTreeWidget*>();
            QTreeWidgetItem* seven = nullptr;
            for (QTreeWidgetItemIterator i(tree); *i; ++i) if ((*i)->text(1) == "CS 7") seven = *i;
            QVERIFY(seven);
            QTimer::singleShot(200, this, [&] { if (auto* k = qobject_cast<QMenu*>(QApplication::activePopupWidget())) { for (QAction* a : k->actions()) if (a->text() == "Gi nytt navn…") { a->trigger(); break; } k->close(); } });
            emit tree->customContextMenuRequested(tree->visualItemRect(seven).center());
            QCOMPARE(doc.state().activePlane, 6);
            w->geometry()->form()->setText("name", "Skrå");
            QVERIFY(w->geometry()->form()->apply(false));
            QCOMPARE(doc.state().planes[6].name, std::string("Skrå"));
            QCOMPARE(doc.state().planes[7].name, std::string("CS 8"));
            doc.edit("one less", [](State& s) { s.activePlane = 6; s.planes.pop_back(); });
        }
        QMenu m;
        CsPanel::quickMenu(doc, &m);
        QVERIFY(m.actions().size() >= 7);
        shot("kategorier");
        const QString file = dir.filePath("c.ncam");
        const State before = doc.state();
        QCOMPARE(doc.save(file), QString());
        QCOMPARE(doc.load(file), QString());
        QCOMPARE(doc.state().groupCategories, before.groupCategories);
        QCOMPARE(doc.state().planes.back().category, QString("Sub"));
        w->systems()->tools()->close();
    }
    void modelsHaveNamesAndPictures() {
        doc.edit("m", [](State& s) {
            s.addBody("Flange", BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0, 0, -30), gp::DZ()), 40, 30).Shape(), false);
            s.addBody("Flange", BRepPrimAPI_MakeBox(gp_Pnt(-20, -20, -60), 40, 40, 60).Shape(), false);
            for (Body& b : s.bodies) b.visible = false;
        });
        QCOMPARE(doc.state().bodies[1].name, QString("Flange 2"));
        w->bag()->open();
        QCOMPARE(w->bag()->list()->count(), 2);
        for (int i = 0; i < 2; ++i) QVERIFY(!w->bag()->list()->item(i)->icon().isNull());
        w->bag()->list()->item(1)->setText("Kloss");
        QTest::qWait(10);
        QCOMPARE(doc.state().bodies[1].name, QString("Kloss"));
        w->modelProperties()->show(doc.state().bodies[0].uid);
        shot("body_bag");
        QStringList texts;
        for (const auto* l : w->modelProperties()->findChildren<QLabel*>()) texts << l->text();
        QVERIFY2(texts.join(" ").contains("80"), qPrintable(texts.join(" ")));
    }
    void ctrlDragPans() {
        draw({line(0, 40, -30, 40)});
        w->viewer()->fitAll();
        QTest::qWait(100);
        const auto look = [&] { const QString f = dir.filePath("pan.png"); w->viewer()->saveImage(f); return QImage(f); };
        w->viewer()->select({});
        QTest::qWait(100);
        const QImage a = look();
        const QPoint c = w->viewer()->rect().center();
        QTest::mousePress(w->viewer(), Qt::LeftButton, Qt::ControlModifier, c);
        for (int i = 1; i <= 5; ++i) { QMouseEvent e(QEvent::MouseMove, c + QPoint(20 * i, 8 * i), w->viewer()->mapToGlobal(c + QPoint(20 * i, 8 * i)), Qt::NoButton, Qt::LeftButton, Qt::ControlModifier); QApplication::sendEvent(w->viewer(), &e); }
        QTest::mouseRelease(w->viewer(), Qt::LeftButton, Qt::ControlModifier, c + QPoint(100, 40));
        QTest::qWait(150);
        QVERIFY(look() != a);
        QVERIFY(w->viewer()->selection().geometry.empty());
    }
    // Leaving the simulation shows the chucks again at once, and an empty place that is chosen is coloured and used.
    void chucksAfterTheSimulationAndEmptyPlaces() {
        doc.edit("start", [](State& s) {
            s.setup.stockDiameter = 120; s.setup.partLength = 100;
            Chucking& c = s.setup.chucking[0]; const ChuckType* t = s.machine->standardChuck(0); c.on = true; c.chuck = t->id; c.fitJaws(t->diameter);
            Operation f; f.tile = 1; f.process = Process::Rough; f.approach = Approach::Face; f.limits.zEnd = 0; s.operations = {f};
        });
        w->waitForPaths();
        QVERIFY2(w->totalText().contains(QRegularExpression("\\d")), qPrintable(w->totalText()));
        const auto before = w->viewer()->chuckParts();
        QVERIFY(before > 0);
        w->setPlayback(w->playbackLength() / 2);
        w->simPalette()->close();
        QTest::qWait(50);
        QCOMPARE(w->viewer()->chuckParts(), before);
        QTest::mouseClick(w->operationList()->canvas(), Qt::LeftButton, {}, w->operationList()->centre(3));
        QCOMPARE(w->operationList()->emptyPlace(), 3);
        QTest::mouseClick(w->toolList()->canvas(), Qt::LeftButton, {}, w->toolList()->centre(3));
        QCOMPARE(w->toolList()->emptyPlace(), 3);
        shot("tom_rute");
    }
    // Tools and operations go to files, and from them into another part.
    void libraryOfToolsAndOperations() {
        QSettings().setValue("library", dir.filePath("bibliotek"));
        draw({line(0, 40, -30, 40), line(-30, 40, -30, 70), line(-30, 70, -60, 70)});
        doc.edit("ops", [](State& s) {
            s.setup.stockDiameter = 80; s.setup.partLength = 60;
            Operation f; f.tile = 1; f.process = Process::Rough; f.approach = Approach::Face; f.limits.zEnd = 0;
            Operation g; g.tile = 2; g.process = Process::Contour; g.toolId = 1; g.features = {s.sketch.items[0].id}; g.comment = "FINISH";
            s.operations = {f, g};
        });
        w->waitForPaths();
        Library* lib = w->library();
        QCOMPARE(lib->saveTools("Svarfer", {1, 12, 66}), QString());
        QCOMPARE(lib->saveTools("Svarfer", {1, 7}), QString()); // the first one is there already
        QVERIFY(!lib->saveTools("a/b", {1}).isEmpty() && !lib->saveTools("Tom", {}).isEmpty());
        QCOMPARE(lib->saveOperations("Aksel", {2}), QString());
        QVERIFY(!lib->saveOperations("Aksel", {1}).isEmpty()); // is not replaced without a question
        QCOMPARE(lib->saveOperations("Hele", {1, 2}), QString());
        const Tool tool = doc.state().tools[1];
        const Operation op = doc.state().operations[1];
        const auto shapes = doc.state().sketch.shapes(1);
        lib->show(Library::Tools);
        shot("bibliotek_verktoy");
        QCOMPARE(lib->findChild<QListWidget*>("toolsList")->count(), 4);
        lib->show(Library::Operations);
        shot("bibliotek_operasjoner");

        doc.reset();
        QCOMPARE(lib->takeTools("Svarfer", {}), QString());
        QCOMPARE(doc.state().tools.size(), 4u);
        QCOMPARE(lib->takeTools("Svarfer", {0}), QString()); // not twice
        QCOMPARE(doc.state().tools.size(), 4u);
        doc.edit("other", [](State& s) { s.setup.stockDiameter = 80; s.setup.partLength = 60; s.tools.erase(s.tools.begin()); s.pen().shape({line(5, 5, 6, 6)}); });
        const int own = static_cast<int>(doc.state().sketch.items.size());
        QCOMPARE(lib->takeOperations("Hele", false), QString());
        w->waitForPaths();
        const State& s = doc.state();
        QCOMPARE(s.operations.size(), 2u);
        const Operation& got = s.operations[1];
        QCOMPARE(got.comment, op.comment);
        QCOMPARE(s.tools[static_cast<std::size_t>(got.toolId)].name, tool.name);
        QCOMPARE(got.features.size(), 1u);
        const Element* e = s.sketch.find(got.features[0]);
        QVERIFY(e && e->group != 1);
        QCOMPARE(s.sketch.shapes(e->group).size(), shapes.size());
        QCOMPARE(s.sketch.shapes(e->group)[0].size(), shapes[0].size());
        QVERIFY(static_cast<int>(s.sketch.items.size()) > own);
        QCOMPARE(w->operationList()->selection(), (std::set<int>{1, 2}));
        for (const auto& r : w->results()) QVERIFY2(r.error.empty(), r.error.c_str());
        QCOMPARE(lib->takeOperations("Aksel", true), QString());
        QCOMPARE(doc.state().processes.size(), 1u);
        QVERIFY(doc.state().processes[0].op.features.empty());
        QCOMPARE(doc.state().processes[0].op.comment, op.comment);
        // All of them, or none.
        doc.edit("last", [](State& s) { s.processes[0].tile = 99; });
        const QString step = doc.undoText();
        QVERIFY(!lib->takeOperations("Hele", true).isEmpty());
        QCOMPARE(doc.state().processes.size(), 1u);
        QCOMPARE(doc.undoText(), step);
        doc.edit("last", [](State& s) { s.processes[0].tile = 97; });
        QCOMPARE(lib->takeOperations("Hele", true), QString());
        QCOMPARE(doc.state().processes.size(), 3u);
        // The name in other letters is the same file, also on Linux.
        QVERIFY(!lib->saveOperations("aksel", {1}).isEmpty());
        QCOMPARE(lib->saveOperations("aksel", {2}, true), QString());
        QCOMPARE(Library::names(Library::Operations).filter("aksel", Qt::CaseInsensitive).size(), 1);
        lib->close();
    }
    // Two tools that are alike, such as one that is kept for finishing, stay two in a set.
    void twinsInTheLibrary() {
        QSettings().setValue("library", dir.filePath("bibliotek"));
        QSettings().setValue("processGroups", dir.filePath("tvillinger"));
        Library* lib = w->library();
        doc.edit("twins", [](State& s) {
            Tool twin = s.tools[0]; twin.number = twin.tile = 77;
            s.tools = {s.tools[0], twin};
            Operation a; a.tile = 1; a.process = Process::Rough; a.toolId = 0;
            Operation b = a; b.tile = 2; b.toolId = 1;
            s.operations = {a, b};
            s.processes = {{1, true, true, a}, {2, true, true, b}};
        });
        QCOMPARE(lib->saveOperations("Tvillinger", {1, 2}), QString());
        QCOMPARE(w->saveGroup("Tvillinger"), QString());
        const auto apart = [&](const Operation& a, const Operation& b) { return doc.state().tools.size() == 2 && a.toolId != b.toolId; };
        doc.reset();
        for (int round = 0; round < 2; ++round) { // the second time they are there already
            QCOMPARE(lib->takeOperations("Tvillinger", false), QString());
            const auto& all = doc.state().operations;
            QVERIFY(apart(all[all.size() - 2], all.back()));
        }
        doc.reset();
        QCOMPARE(w->insertGroup("Tvillinger", 1), QString());
        QCOMPARE(doc.state().processes.size(), 2u);
        QVERIFY(apart(doc.state().processes[0].op, doc.state().processes[1].op));
    }
    // A T number that is taken is not changed in silence: the tool stands in the magazine with the one it had.
    void newNumbersAreTold() {
        QSettings().setValue("library", dir.filePath("bibliotek_numre"));
        QSettings().setValue("processGroups", dir.filePath("grupper_numre"));
        Library* lib = w->library();
        doc.edit("part", [](State& s) {
            Operation o; o.tile = 1; o.process = Process::Groove; o.toolId = static_cast<int>(std::ranges::find(s.tools, 12, &Tool::number) - s.tools.begin());
            s.operations = {o};
            s.processes = {{1, true, true, o}};
        });
        QCOMPARE(lib->saveTools("Svarfer", {1, 12}), QString());
        QCOMPARE(lib->saveOperations("Spor", {1}), QString());
        QCOMPARE(w->saveGroup("Spor"), QString());
        const auto other = [&] { // another tool is T12 in this part
            doc.reset();
            doc.edit("tools", [](State& s) { s.tools = {testTools()[1]}; s.tools[0].number = s.tools[0].tile = 12; });
            w->statusBar()->clearMessage();
        };
        const QString told = "T12 er alt brukt av CNMG 120404. GROOVE 3 MM R0.2 ble T13. Sjekk nummeret mot magasinet.";
        const auto groove = [&] { return static_cast<std::size_t>(std::ranges::find(doc.state().tools, std::string("GROOVE 3 MM R0.2"), &Tool::name) - doc.state().tools.begin()); };
        for (const int way : {0, 1, 2}) {
            other();
            if (way == 0) QCOMPARE(lib->takeTools("Svarfer", {}), QString());
            if (way == 1) QCOMPARE(lib->takeOperations("Spor", false), QString());
            if (way == 2) QCOMPARE(w->insertGroup("Spor", 1), QString());
            QVERIFY(groove() < doc.state().tools.size() && doc.state().tools[groove()].number == 13);
            QCOMPARE(w->statusBar()->currentMessage(), told);
            // The balloon on its tile says it until the tool is opened.
            const int at = doc.state().tools[groove()].tile;
            QVERIFY(w->toolList()->tile(at)->tip.startsWith(told));
            if (way == 0) shot("bibliotek_nytt_nummer");
            w->openTool(at);
            QVERIFY(!w->toolList()->tile(at)->tip.contains("magasinet"));
            w->toolPalette()->close();
        }
        // Nothing is said when the numbers are free, or the tools are here already.
        doc.reset();
        w->statusBar()->clearMessage();
        for (int i = 0; i < 2; ++i) QCOMPARE(lib->takeTools("Svarfer", {}), QString());
        QCOMPARE(w->statusBar()->currentMessage(), QString());
        QCOMPARE(numbersText({{12, 67, 1, "A", "B"}, {5, 68, 1, "C", "D"}}), QString("Andre verktøy har alt disse numrene, så verktøyene fikk nye: T12 → T67, T5 → T68. Sjekk dem mot magasinet."));
        QSettings().remove("processGroups");
    }
    // The tools in the order of their numbers, with what they are under the name, and a mark on those that are in the part.
    void whatIsInTheLibrary() {
        QSettings().setValue("library", dir.filePath("bibliotek_liste"));
        Library* lib = w->library();
        doc.edit("two", [](State& s) {
            for (Tool& t : s.tools) { if (t.number == 20) { t.number = 12; t.suffix = 2; } if (t.number == 7) { t.holder = "C6-DCLNL"; t.material = "GC4325"; } }
            Operation a; a.tile = 1; a.process = Process::Groove; a.toolId = static_cast<int>(std::ranges::find(s.tools, 12, &Tool::tile) - s.tools.begin());
            Operation b = a; b.tile = 2; b.process = Process::Thread; b.toolId = static_cast<int>(std::ranges::find(s.tools, 20, &Tool::tile) - s.tools.begin());
            Operation c; c.tile = 3; c.toolId = static_cast<int>(std::ranges::find(s.tools, 7, &Tool::tile) - s.tools.begin());
            Operation d = c; d.tile = 4; d.comment = "GROV";
            s.operations = {a, b, c, d};
        });
        for (const int tile : {66, 20, 7, 12, 1}) QCOMPARE(lib->saveTools("Alle", {tile}), QString());
        lib->show(Library::Tools);
        auto* list = lib->findChild<QListWidget*>("toolsList");
        const auto lines = [&] { QStringList t; for (int i = 0; i < list->count(); ++i) t << list->item(i)->text(); return t; };
        QCOMPARE(lines(), (QStringList{"T1.01  CNMG 120412", "T7.01  CNMG 120404", "T12.01  GROOVE 3 MM R0.2", "T12.02  16ER AG60", "T66.01  D25 DRILL"}));
        QCOMPARE(list->item(1)->data(kSecondLine).toString(), QString("Utvendig dreiing  ·  R 0.4 mm, κ 95°  ·  B45°  ·  M204  ·  C6-DCLNL  ·  kvalitet GC4325"));
        QCOMPARE(list->item(2)->data(kSecondLine).toString(), QString("Utvendig spor / avstikk  ·  bredde 3 mm, R 0.2 mm, inntil 20 mm dypt  ·  B0°  ·  M204"));
        QCOMPARE(list->item(3)->data(kSecondLine).toString(), QString("Utvendig gjenge  ·  60°, P 0.5–3 mm, R 0.08 mm  ·  B0°  ·  M203"));
        // A double-click still takes the one that is seen there, whatever its place in the file.
        doc.edit("fewer", [](State& s) { s.operations.clear(); std::erase_if(s.tools, [](const Tool& t) { return t.tile != 7; }); });
        for (int i = 0; i < list->count(); ++i) QCOMPARE(list->item(i)->data(kDone).toBool(), i == 1);
        shot("bibliotek_liste");
        emit list->itemDoubleClicked(list->item(4));
        QCOMPARE(doc.state().tools.size(), 2u);
        QCOMPARE(doc.state().tools.back().name, std::string("D25 DRILL"));
        QVERIFY(list->item(4)->data(kDone).toBool() && list->item(4)->toolTip().contains("Det ligger alt i verktøylisten"));
        // The search finds what the second line says.
        auto* search = [&] { for (auto* e : lib->findChildren<QLineEdit*>()) if (e->isVisible()) return e; return static_cast<QLineEdit*>(nullptr); }();
        search->setText("dclnl");
        QCOMPARE(lines(), QStringList{"T7.01  CNMG 120404"});
        search->setText("gjenge");
        QCOMPARE(lines(), QStringList{"T12.02  16ER AG60"});
        search->clear();
        lib->close();
        // The suffix is on the tiles only where the number alone is not enough, and a tile without a comment tells the insert.
        doc.undo(); doc.undo();
        const auto detail = [&](int tile) { return w->operationList()->tile(tile)->detail; };
        QCOMPARE(detail(1), QString("T12.01  GROOVE 3 MM R0.2"));
        QCOMPARE(detail(2), QString("T12.02  16ER AG60"));
        QCOMPARE(detail(3), QString("T7  CNMG 120404"));
        QCOMPARE(detail(4), QString("T7  GROV"));
    }
    // The numbers in the lists and on the tiles are those that the process uses, with their units.
    void listsTellWhatIsUsed() {
        doc.edit("part", [](State& s) {
            s.setup.stockDiameter = 90; s.setup.partLength = 60; s.setup.faceAllowance = 0;
            s.part = {{{0, 0}, {0, 40}, {-60, 40}, {-60, 0}}};
            s.tools = testTools();
            Tool end; end.number = end.tile = 41; end.kind = ToolKind::Mill; end.setMillForm(MillForm::End); end.diameter = 10; end.name = "D10 END"; end.fitMill(); end.fitHolder();
            s.tools.push_back(end);
            const auto tool = [&](int number) { return static_cast<int>(std::ranges::find(s.tools, number, &Tool::number) - s.tools.begin()); };
            Operation rough; rough.tile = 1; rough.toolId = tool(1); rough.limits.zEnd = -40; rough.cuttingSpeed = 200; rough.maxRpm = 2000; rough.feed = 0.3; rough.depthOfCut = 2.5; rough.finishStock = 0.5;
            Operation mill; mill.tile = 2; mill.process = Process::MillRough; mill.toolId = tool(41); mill.depth = 6; mill.depthOfCut = 3; mill.rpm = 3000; mill.mill.feed = 600; mill.mill.sideStep = 5;
            const std::array<Point, 5> c{{{-20, -15}, {20, -15}, {20, 15}, {-20, 15}, {-20, -15}}};
            Profile box;
            for (std::size_t i = 1; i < c.size(); ++i) box.push_back({c[i - 1], c[i], {}, false});
            mill.mill.shapes = {box};
            Operation drill; drill.tile = 3; drill.process = Process::Drill; drill.toolId = tool(66); drill.rpm = 700; drill.feed = 0.2; drill.depth = 30;
            Operation thread; thread.tile = 4; thread.process = Process::Thread; thread.toolId = tool(20); thread.rpm = 400; thread.limits.zEnd = -20; thread.threadDiameter = 80;
            s.operations = {rough, mill, drill, thread};
            s.processes = {{1, true, true, mill}};
        });
        w->waitForPaths();
        const auto manager = [&](const char* title) { for (auto* m : w->findChildren<Manager*>()) if (m->windowTitle() == title) return m; return static_cast<Manager*>(nullptr); };
        auto* all = manager("Operasjonsliste");
        QVERIFY(all);
        all->open();
        auto* table = all->findChild<QTableWidget*>();
        const auto column = [](const QTableWidget* t, const char* name) { for (int c = 0; c < t->columnCount(); ++c) if (t->horizontalHeaderItem(c)->text() == name) return c; return -1; };
        const auto cells = [&](const QTableWidget* t, const char* name) { QStringList out; const int c = column(t, name); for (int r = 0; c >= 0 && r < t->rowCount(); ++r) out << t->item(r, c)->text(); return out; };
        table->sortItems(0);
        QCOMPARE(cells(table, "Mating"), (QStringList{"0.3 mm/omdr", "600 mm/min", "0.2 mm/omdr", ""}));
        QCOMPARE(cells(table, "Fart"), (QStringList{"200 m/min, maks 2000 o/min", "3000 o/min", "700 o/min", "400 o/min"}));
        QCOMPARE(cells(table, "Skjæredybde"), (QStringList{"2.5 mm", "3 mm", "", ""}));
        QCOMPARE(cells(table, "Tid").front(), clockText(w->results()[0].cuttingTime));
        shot("operasjonsliste");
        // They are sorted by the numbers, and not as texts.
        table->sortItems(column(table, "Mating"));
        const QStringList sorted = cells(table, "Mating");
        QVERIFY2(sorted.indexOf("0.2 mm/omdr") < sorted.indexOf("0.3 mm/omdr") && sorted.indexOf("0.3 mm/omdr") < sorted.indexOf("600 mm/min"), qPrintable(sorted.join("; ")));
        table->sortItems(column(table, "Tid"));
        QStringList byTime;
        for (const OperationResult& r : [&] { auto r = w->results(); std::ranges::sort(r, {}, &OperationResult::cuttingTime); return r; }()) byTime << clockText(r.cuttingTime);
        QCOMPARE(cells(table, "Tid"), byTime);
        table->sortItems(0);
        all->close();
        auto* waiting = manager("Prosessliste");
        waiting->open();
        QCOMPARE(cells(waiting->findChild<QTableWidget*>(), "Mating"), QStringList{"600 mm/min"});
        waiting->close();
        auto* tools = manager("Verktøyliste");
        tools->open();
        auto* list = tools->findChild<QTableWidget*>();
        list->sortItems(0);
        QCOMPARE(column(list, "Neseradius"), -1);
        const int mill = static_cast<int>(cells(list, "Navn").indexOf("D10 END")), drill = static_cast<int>(cells(list, "Navn").indexOf("D25 DRILL"));
        QVERIFY2(cells(list, "Mål")[mill].startsWith("⌀10") && cells(list, "Mål")[drill] == "⌀25 mm, 140°", qPrintable(cells(list, "Mål").join("; ")));
        QCOMPARE(cells(list, "Type")[mill], QString("Endefres"));
        shot("verktoyliste");
        tools->close();
        // The balloons on the tiles.
        const QString turning = w->operationList()->tile(1)->tip, milling = w->operationList()->tile(2)->tip;
        for (const char* what : {"Utvendig", "T1.01 CNMG 120412", "skjæredybde 2.5 mm", "200 m/min, maks 2000 o/min", "0.3 mm/omdr"}) QVERIFY2(turning.contains(what), qPrintable(turning));
        QVERIFY2(turning.contains(clockText(w->results()[0].cuttingTime)) && milling.contains("600 mm/min") && milling.contains("T41.01 D10 END"), qPrintable(turning + "\n" + milling));
        QCOMPARE(w->toolList()->tile(1)->tip, QString("Utvendig dreiing  ·  R 1.2 mm, κ 95°  ·  B45°  ·  M204"));
        QVERIFY(w->toolList()->tile(41)->tip.startsWith("Endefres  ·  ⌀10"));
        shot("fliser_uten_kommentar");
    }
    // A lock to a coordinate system that is another one in this part keeps its direction.
    void locksFromTheLibrary() {
        QSettings().setValue("library", dir.filePath("bibliotek"));
        QSettings().setValue("processGroups", dir.filePath("laaste"));
        Library* lib = w->library();
        const auto own = [](State& s, double angle) {
            Cs c = s.planes[2];
            const gp_Ax1 axis(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1));
            c.origin.Rotate(axis, radians(angle)); c.h.Rotate(axis, radians(angle)); c.v.Rotate(axis, radians(angle));
            c.name = "CS 7";
            s.planes.push_back(c);
        };
        doc.edit("lock", [&](State& s) {
            own(s, 30);
            const NamedAim a = millAims(s, Side::Main).back();
            Operation o; o.process = Process::Holes; o.tile = 1; o.mill.typedPlaces = o.mill.ownAim = true; o.mill.plane = o.mill.aimPlane = a.plane; o.mill.aimName = a.name; o.mill.aimAngle = a.angle; o.mill.holes = {{-10, 0, a.angle}};
            s.operations = {o};
            s.processes = {{1, true, false, o}};
        });
        const Milling was = doc.state().operations[0].mill;
        QCOMPARE(was.aimName, std::string("CS 7"));
        QVERIFY(was.aimPlane == MillPlane::Around);
        QCOMPARE(lib->saveOperations("Laast", {1}), QString());
        QCOMPARE(w->saveGroup("Laast"), QString());
        doc.reset();
        doc.edit("another", [&](State& s) { own(s, 90); });
        QCOMPARE(lib->takeOperations("Laast", false), QString());
        QCOMPARE(lib->takeOperations("Laast", true), QString());
        QCOMPARE(w->insertGroup("Laast", 5), QString());
        QCOMPARE(doc.state().operations[0].mill.aimAngle, was.aimAngle);
        QCOMPARE(doc.state().operations[0].mill.holes[0].angle, was.holes[0].angle);
        QCOMPARE(doc.state().processes.size(), 2u);
        for (const ProcessTile& p : doc.state().processes) QCOMPARE(p.op.mill.aimAngle, was.aimAngle);
    }

    // The palettes close after the main window. Drawing in a window that is not on the screen can hang for ever.
    void nothingIsDrawnWhileHidden() {
        draw({line(0, 0, 0, 40), line(0, 40, -30, 40)});
        w->camPalette()->open();
        w->simPalette()->open();
        QTest::qWait(400); // the drawings after a resize
        const auto stayAway = [&] {
            const int before = w->viewer()->drawings();
            w->simPalette()->close();
            w->camPalette()->close();
            w->viewer()->fitAll();
            w->viewer()->setPreview({});
            doc.edit("hidden", [](State& s) { s.setup.stockDiameter += 1; });
            w->resize(w->width() - 20, w->height());
            QTest::qWait(400);
            return w->viewer()->drawings() - before;
        };
        w->hide();
        QCOMPARE(stayAway(), 0);
        int before = w->viewer()->drawings();
        w->show();
        QVERIFY(QTest::qWaitForWindowExposed(w.get()));
        QTRY_VERIFY(w->viewer()->drawings() > before);
        w->simPalette()->open();
        w->camPalette()->open();
        QTest::qWait(400);
        w->showMinimized();
        QCOMPARE(stayAway(), 0);
        before = w->viewer()->drawings();
        w->showNormal();
        QTRY_VERIFY(w->viewer()->drawings() > before);
        w->resize(1440, 900);
        QTest::qWait(300);
    }
    // The window for cutting data says what the numbers come to on the machine.
    void cuttingDataInTurns() {
        Tool end; end.kind = ToolKind::Mill; end.setMillForm(MillForm::End); end.diameter = 10; end.name = "D10 END"; end.fitMill(); end.mill.teeth = 3;
        end.data = {{0, -1, 157, 0.08, 5, 5, false, {}}};
        QString trouble = "no window", most, turning;
        const auto with = [&](const Tool& t, double limit, const auto& look) {
            QTimer::singleShot(200, w.get(), [&] { auto* d = qobject_cast<QDialog*>(QApplication::activeModalWidget()); if (!d || d->objectName() != "cutData") { if (d) d->reject(); return; } look(d); d->reject(); });
            (void)editData(w.get(), t, 0, limit);
        };
        QStringList labels;
        QString cut;
        with(end, 12000, [&](QDialog* d) {
            trouble = d->findChild<QLabel*>("dataTurns")->text();
            cut = d->findChild<QTableWidget*>("cutDataRows")->item(0, 4)->text();
            for (auto* l : d->findChildren<QLabel*>()) labels << l->text();
            d->findChild<QDoubleSpinBox*>("dataSpeed")->setValue(600);
            most = d->findChild<QLabel*>("dataTurns")->text();
            d->findChild<QDoubleSpinBox*>("dataSpeed")->setValue(157);
            QTest::qWait(60);
            if (const QString folder = qEnvironmentVariable("NORDCAM_SHOTS"); !folder.isEmpty()) d->grab().save(folder + "/skjaeredata_turtall.png");
        });
        QCOMPARE(trouble, QString("⌀10: 4997 o/min, 1199 mm/min"));
        QCOMPARE(most, QString("⌀10: 12000 o/min, 2880 mm/min. Holdt på grensen til maskinen."));
        QCOMPARE(cut, QString("5 mm dypt × 5 mm sideveis"));
        QVERIFY(labels.contains("Skjæredybde (ap)") && labels.contains("Sideveis (ae)"));
        Tool insert = testTools()[0];
        insert.data = {{0, -1, 250, 0.3, 0, 0, false, {}}};
        with(insert, 12000, [&](QDialog* d) { turning = d->findChild<QLabel*>("dataTurns")->text(); }); // the limit is for the milling spindle
        QCOMPARE(turning, QString("For eksempel på ⌀50: 1592 o/min, 477 mm/min"));
    }
    // Everything the mouse can be over has a name, and the balloons have something to say about it.
    void everythingHasAName() {
        QStringList bad;
        const auto look = [&](QWidget* top, const QString& where) {
            for (QWidget* c : top->findChildren<QWidget*>()) {
                if (c->window() != top->window() || c->isHidden()) continue;
                const QString id = where + ": " + c->metaObject()->className() + " " + c->objectName();
                if (auto* b = qobject_cast<QAbstractButton*>(c); b && !b->objectName().startsWith("qt_") && !qobject_cast<QAbstractItemView*>(b->parentWidget()) && !qobject_cast<QTabBar*>(b->parentWidget()) && !qobject_cast<QLineEdit*>(b->parentWidget())) {
                    if (b->text().isEmpty() && helpFor(b, {}, false).isEmpty()) bad << id + " has no name";
                    if (helpFor(b, {}, true).isEmpty()) bad << id + " has no balloon";
                } else if (qobject_cast<QAbstractSpinBox*>(c) || qobject_cast<QComboBox*>(c) || (qobject_cast<QLineEdit*>(c) && !qobject_cast<QAbstractSpinBox*>(c->parentWidget()) && !qobject_cast<QComboBox*>(c->parentWidget())) || qobject_cast<QAbstractSlider*>(c)) {
                    if (qobject_cast<QScrollBar*>(c)) continue;
                    if (!helpFor(c, {}, true).startsWith("<b>")) bad << id + " has no name in its balloon";
                }
            }
        };
        // A number in a process says what it measures, also the ones that are hidden now.
        const auto told = [&](QWidget* top, const QString& where) { for (QAbstractSpinBox* c : top->findChildren<QAbstractSpinBox*>()) if (c->toolTip().isEmpty() && c->whatsThis().isEmpty()) bad << where + ": " + c->objectName() + " " + helpFor(c, {}, true).section("<br>", 0, 0) + " is not explained"; };
        draw({line(0, 40, -30, 40), line(-30, 40, -30, 70)});
        for (Palette* p : w->findChildren<Palette*>()) if (!p->onClose) { p->open(); look(p, p->windowTitle()); p->close(); } // the forms come below
        look(w.get(), "window");
        w->geometry()->press("expert"); // with a cell that is being typed in
        { auto* t = w->geometry()->expert()->findChild<QTableWidget*>(); t->setCurrentCell(0, 3); t->editItem(t->item(0, 3)); QVERIFY(t->viewport()->findChild<QLineEdit*>()); }
        look(w->geometry()->expert(), "expert"); w->geometry()->expert()->close();
        w->openSetup(); look(w->setupPalette(), "document"); w->setupPalette()->close();
        w->openMachine(); look(w->machinePalette(), "machine"); w->machinePalette()->close();
        w->recipe()->open(); look(w->recipe(), "hole recipe"); told(w->recipe(), "hole recipe"); w->recipe()->close();
        for (const Tool& t : testTools()) { w->openTool(t.tile); look(w->toolPalette(), "tool " + QString::fromStdString(t.name)); w->toolPalette()->close(); }
        doc.edit("mills", [](State& s) { // every process has a tool
            for (const MillForm form : {MillForm::End, MillForm::ThreadSingle}) {
                Tool t;
                t.tile = s.freeTile([&] { std::vector<int> used; for (const Tool& o : s.tools) used.push_back(o.tile); return used; }());
                t.number = t.tile;
                t.name = "MILL";
                t.kind = ToolKind::Mill;
                t.diameter = 12;
                t.setMillForm(form);
                if (t.threadMill()) t.fitThreadMill();
                t.fitHolder();
                s.tools.push_back(t);
            }
        });
        for (int k = 0; k < kProcesses; ++k) {
            w->clearProcesses();
            w->newProcess(1); look(w->newPalette(), "new process"); w->newPalette()->close();
            w->placeProcess(static_cast<Process>(k), 1);
            QVERIFY2(w->processPalette()->isVisible(), qPrintable(QString::number(k)));
            look(w->processPalette(), "process " + QString::number(k));
            told(w->processPalette(), "process " + QString::number(k));
            w->processPalette()->close();
        }
        w->clearProcesses();
        for (const char* n : {"p_explicit", "p_polar", "l_angle", "c_centre", "s_rectangle", "s_text", "s_gear"}) { w->geometry()->press(n); look(w->geometry()->form(), n); }
        w->geometry()->back();
        for (QAction* top : w->menuBar()->actions()) for (const QAction* a : top->menu()->actions()) if (!a->isSeparator() && a->whatsThis().isEmpty()) bad << "menu: " + a->text();
        QVERIFY2(w->testAttribute(Qt::WA_AlwaysShowToolTips), "names are not shown over inactive windows");
        for (Palette* p : w->findChildren<Palette*>()) QVERIFY(p->testAttribute(Qt::WA_AlwaysShowToolTips));
        boxes.clear();
        // The names can be under the pictures all the time.
        showNames(true);
        w->solids()->palette()->open(); w->geometry()->palette()->open(); w->systems()->tools()->open();
        const auto* point = w->geometry()->palette()->findChild<QToolButton*>("point");
        QVERIFY(!point->text().isEmpty() && point->toolButtonStyle() == Qt::ToolButtonTextUnderIcon);
        shot("navn_under_ikonene");
        for (Palette* p : w->findChildren<Palette*>()) p->close();
        w->findChild<QAction*>("names")->setChecked(true);
        w->findChild<QAction*>("names")->setChecked(false);
        QVERIFY(point->toolButtonStyle() == Qt::ToolButtonIconOnly);
        w->geometry()->palette()->open(); w->geometry()->dimensions()->open(); w->camPalette()->open();
        shot("overskrifter");
        bad.removeDuplicates();
        QVERIFY2(bad.isEmpty(), qPrintable("\n" + bad.join("\n")));
    }

    // Numbers that worked are kept in the tool, for that material.
    void cuttingDataInTheTool() {
        draw({line(0, 40, -30, 40), line(-30, 40, -30, 70), line(-30, 70, -60, 70)});
        doc.edit("milling", [](State& s) {
            s.setup.material = 1;
            Tool end; end.number = 41; end.tile = 41; end.kind = ToolKind::Mill; end.diameter = 10; end.setMillForm(MillForm::End); end.diameter = 10; end.name = "D10 END"; end.fitMill(); end.fitHolder();
            Tool drill; drill.number = 42; drill.tile = 42; drill.kind = ToolKind::Drill; drill.name = "D12"; drill.diameter = 12; drill.pointAngle = 140; drill.edgeLength = 60; drill.fitHolder();
            s.tools.push_back(end); s.tools.push_back(drill);
        });
        QWidget* form = w->processPalette();
        const auto box = [&](const char* n) { return form->findChild<QDoubleSpinBox*>(n); };
        const auto button = [&](const char* n) { return form->findChild<QPushButton*>(n); };
        const auto kept = [&](int tile) { for (const Tool& t : doc.state().tools) if (t.tile == tile) return t.data; return std::vector<CutData>{}; };
        const auto at = [&](int tile) { for (const ProcessTile& p : doc.state().processes) if (p.tile == tile) return p.op; return Operation{}; };
        const auto keep = [&](bool all, bool tried, const QString& note) {
            button("keepData")->click();
            QTRY_VERIFY(w->geometry()->form()->isVisible());
            w->geometry()->form()->set("for", all);
            w->geometry()->form()->set("tried", tried);
            w->geometry()->form()->setText("note", note);
            shot("skjaeredata_behold");
            QVERIFY(w->geometry()->form()->apply(false));
        };
        // Turning.
        w->placeProcess(Process::Rough, 1, 1);
        const Operation guess = at(1);
        const QString estimate = button("suggestTurn")->text();
        box("speed")->setValue(245);
        box("feed")->setValue(0.31);
        keep(false, true, "WNMG 432, 6 bar");
        if (QTest::currentTestFailed()) return;
        QCOMPARE(kept(1).size(), 1u);
        QVERIFY(kept(1)[0] == (CutData{1, static_cast<int>(Process::Rough), 245, 0.31, guess.depthOfCut, 0, true, "WNMG 432, 6 bar"}));
        QVERIFY(form->isVisible() && button("suggestTurn")->text() != estimate); // the form knows it at once
        QVERIFY(button("suggestTurn")->toolTip().contains("245") && button("suggestTurn")->toolTip().contains("WNMG 432"));
        box("speed")->setValue(100);
        button("suggestTurn")->click();
        QCOMPARE(box("speed")->value(), 245.0);
        shot("skjaeredata_prosess");
        form->close();
        w->placeProcess(Process::Rough, 2, 1);
        QVERIFY(at(2).cuttingSpeed == 245 && at(2).feed == 0.31);
        form->close();
        w->placeProcess(Process::Contour, 3, 1); // the numbers were for roughing
        QVERIFY(at(3).cuttingSpeed != 245 && button("suggestTurn")->text() == estimate);
        form->close();
        w->placeProcess(Process::Rough, 4, 1);
        form->close();
        doc.edit("another material", [](State& s) { s.setup.material = 5; });
        w->placeProcess(Process::Rough, 5, 1);
        QVERIFY(at(5).cuttingSpeed != 245 && at(2).cuttingSpeed == 245); // and what is made already stays
        form->close();
        doc.edit("steel", [](State& s) { s.setup.material = 1; });
        // A speed that does not follow the diameter says nothing about the cut.
        w->openProcess(1);
        form->findChild<QCheckBox*>("css")->setChecked(false);
        boxes.clear();
        button("keepData")->click();
        QTRY_COMPARE(boxes.size(), 1);
        boxes.clear();
        form->close();
        // A drill has the same numbers in the spindle and in the milling head.
        w->placeProcess(Process::Drill, 6, 42);
        box("rpm")->setValue(2000);
        box("feed")->setValue(0.22);
        keep(true, false, {});
        if (QTest::currentTestFailed()) return;
        QVERIFY(kept(42).size() == 1 && kept(42)[0].process == -1 && std::abs(kept(42)[0].speed - 2000 * std::numbers::pi * 12 / 1000) < 1e-9);
        form->close();
        w->placeProcess(Process::Holes, 7, 42);
        QVERIFY2(at(7).rpm == 2000 && at(7).mill.feed == 440, qPrintable(QString("%1 %2").arg(at(7).rpm).arg(at(7).mill.feed)));
        form->close();
        w->placeProcess(Process::Drill, 8, 42);
        QCOMPARE(at(8).rpm, 2000.0);
        QCOMPARE(at(8).feed, 0.22);
        form->close();
        // For all processes, they come before a row for this process alone.
        doc.edit("a row", [](State& s) { for (Tool& t : s.tools) if (t.tile == 42) t.data.push_back({1, static_cast<int>(Process::Drill), 33, 0.1, 0, 0, true, "old"}); });
        w->openProcess(6);
        button("suggestTurn")->click();
        QCOMPARE(box("feed")->value(), 0.1);
        box("rpm")->setValue(1500);
        keep(true, false, {});
        if (QTest::currentTestFailed()) return;
        QVERIFY(kept(42).size() == 1 && kept(42)[0].process == -1 && kept(42)[0].feed == 0.1);
        box("rpm")->setValue(2000);
        box("feed")->setValue(0.22);
        keep(true, false, {});
        if (QTest::currentTestFailed()) return;
        form->close();
        // Another drill does not get the numbers of the one that was there. What is typed stays.
        doc.edit("D4", [](State& s) { Tool d = s.tools.back(); d.number = d.tile = 43; d.diameter = 4; d.name = "D4"; d.data.clear(); d.fitHolder(); s.tools.push_back(d); });
        w->placeTool(43, 8);
        QVERIFY2(at(8).feed < 0.1 && at(8).cuttingSpeed == materials()[1].drill, qPrintable(QString("%1 %2").arg(at(8).feed).arg(at(8).cuttingSpeed)));
        doc.edit("typed", [](State& s) { for (ProcessTile& p : s.processes) if (p.tile == 8) { p.op.toolId = static_cast<int>(s.tools.size()) - 2; p.op.feed = 0.05; } });
        w->placeTool(43, 8);
        QCOMPARE(at(8).feed, 0.05);
        // Milling: the feed for each tooth is what is kept. The other operations with the tool stay as they are.
        w->placeProcess(Process::MillRough, 9, 41);
        form->close();
        const Operation before = at(9);
        w->placeProcess(Process::MillRough, 10, 41);
        box("millRpm")->setValue(5000);
        box("millFeed")->setValue(1200);
        keep(false, true, "side 3 mm");
        if (QTest::currentTestFailed()) return;
        const Tool end = [&] { for (const Tool& t : doc.state().tools) if (t.tile == 41) return t; return Tool{}; }();
        QVERIFY(end.data.size() == 1 && std::abs(end.data[0].feed - 1200.0 / 5000 / end.mill.teeth) < 1e-9 && end.data[0].side == before.mill.sideStep);
        form->close();
        QVERIFY(at(9) == before);
        w->placeProcess(Process::MillRough, 11, 41);
        QVERIFY(at(11).rpm == 5000 && at(11).mill.feed == 1200);
        form->findChild<QTabWidget*>()->setCurrentIndex(form->findChild<QTabWidget*>()->count() - 1);
        form->close();
        // The window in the tool dialog.
        w->openTool(41);
        QString trouble;
        QTimer::singleShot(300, w.get(), [&] {
            auto* d = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (!d || d->objectName() != "cutData") { trouble = "no window"; if (d) d->reject(); return; }
            auto* rows = d->findChild<QTableWidget*>("cutDataRows");
            if (rows->rowCount() != 1 || std::abs(d->findChild<QDoubleSpinBox*>("dataSpeed")->value() - 157.1) > 0.05) trouble = "the row that is there";
            d->findChild<QPushButton*>("addData")->click();
            if (rows->rowCount() != 2 || rows->currentRow() != 1) trouble = "a new row";
            auto* use = d->findChild<QComboBox*>("dataProcess"); // two alike are not taken
            use->setCurrentIndex(use->findData(static_cast<int>(Process::MillRough)));
            emit use->activated(use->currentIndex());
            d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
            use->setCurrentIndex(0);
            emit use->activated(0);
            auto* of = d->findChild<QComboBox*>("dataMaterial");
            of->setCurrentIndex(of->findData(5));
            emit of->activated(of->currentIndex());
            d->findChild<QDoubleSpinBox*>("dataSpeed")->setValue(400);
            d->findChild<QDoubleSpinBox*>("dataFeed")->setValue(0.08);
            d->findChild<QCheckBox*>("dataTried")->setChecked(true);
            rows->setCurrentCell(0, 0);
            if (d->findChild<QLineEdit*>("dataNote")->text() != "side 3 mm") trouble = "the note";
            rows->setCurrentCell(1, 0);
            QTest::qWait(60);
            if (const QString folder = qEnvironmentVariable("NORDCAM_SHOTS"); !folder.isEmpty()) d->grab().save(folder + "/skjaeredata_vindu.png");
            d->accept();
        });
        w->toolPalette()->findChild<QPushButton*>("editData")->click();
        QCOMPARE(trouble, QString());
        shot("skjaeredata_verktoy");
        w->toolPalette()->close();
        QVERIFY(kept(41).size() == 2 && kept(41)[1] == (CutData{5, -1, 400, 0.08, 0, 0, true, {}}));
        QVERIFY(at(9) == before && at(11).rpm == 5000); // also when nobody had changed the suggestion
        // In files, and together with a tool that is here already.
        const QString file = dir.filePath("skjaeredata.ncam");
        const auto tools = doc.state().tools;
        QCOMPARE(doc.save(file), QString());
        QCOMPARE(doc.load(file), QString());
        QVERIFY(doc.state().tools == tools);
        // The tool still follows when it is changed, also what was made before it had numbers.
        const double feed = at(9).mill.feed, kept11 = at(11).mill.feed;
        w->openTool(41);
        w->toolPalette()->findChild<QSpinBox*>("millTeeth")->setValue(2);
        w->toolPalette()->close();
        QVERIFY2(std::abs(at(9).mill.feed - feed * 2 / end.mill.teeth) < 2 && std::abs(at(11).mill.feed - kept11 * 2 / end.mill.teeth) < 2, qPrintable(QString("%1 %2, %3 %4").arg(feed).arg(at(9).mill.feed).arg(kept11).arg(at(11).mill.feed)));
        doc.edit("from the library", [&](State& s) {
            Tool same = s.tools[static_cast<std::size_t>(std::ranges::find(s.tools, 41, &Tool::tile) - s.tools.begin())];
            same.data = {{1, static_cast<int>(Process::MillRough), 90, 0.01, 0, 0, false, {}}, {3, -1, 75, 0.03, 0, 0, false, {}}};
            const std::size_t count = s.tools.size();
            const int k = adoptTool(s, same);
            QCOMPARE(s.tools.size(), count);
            QCOMPARE(s.tools[static_cast<std::size_t>(k)].data.size(), 3u);
            QVERIFY(s.tools[static_cast<std::size_t>(k)].data[0].speed > 150 && s.tools[static_cast<std::size_t>(k)].data[2].material == 3);
            adoptTool(s, same, true); // the other way, to the library, the newest come first
            QVERIFY(s.tools[static_cast<std::size_t>(k)].data[0].speed == 90 && s.tools[static_cast<std::size_t>(k)].data.size() == 3);
        });
        // Another kind of tool has no use for them, but they come back when that was a mistake.
        w->openTool(41);
        w->toolPalette()->findChild<QAbstractButton*>(QString("kind_%1").arg(static_cast<int>(ToolKind::Drill)))->click();
        QVERIFY(!w->toolPalette()->findChild<QPushButton*>("editData")->text().contains("3"));
        w->toolPalette()->findChild<QAbstractButton*>("kind_mill")->click();
        w->toolPalette()->close();
        QCOMPARE(kept(41).size(), 3u);
    }

    // The diameter of a thread is known when the shape is, and so are its speed and what is kept of it.
    // The numbers in a form follow the tool, the shape and the unit, and keep what was typed.
    void formsKeepTheirNumbers() {
        const auto mill = [](int tile, MillForm form, double d, double ramp) { Tool t; t.number = t.tile = tile; t.kind = ToolKind::Mill; t.setMillForm(form); t.diameter = d; t.name = "MILL"; t.fitMill(); t.fitHolder(); if (ramp > 0) t.mill.ramp = ramp; return t; };
        doc.edit("tools", [&](State& s) {
            s.setup.material = 1;
            Tool small; small.number = small.tile = 42; small.kind = ToolKind::Drill; small.diameter = 12; small.pointAngle = 140; small.edgeLength = 60; small.name = "D12"; small.fitHolder();
            Tool large = small; large.number = large.tile = 43; large.diameter = 40; large.name = "D40"; large.fitHolder();
            for (const Tool& t : {small, large, mill(51, MillForm::End, 10, 0), mill(52, MillForm::Shoulder, 25, 0.8), mill(53, MillForm::Chamfer, 3, 0), mill(54, MillForm::Slot, 30, 0)}) s.tools.push_back(t);
        });
        QWidget* form = w->processPalette();
        const auto box = [&](const char* n) { return form->findChild<QDoubleSpinBox*>(n); };
        const auto now = [&]() -> const Operation& { return doc.state().processes[0].op; };
        const auto choose = [&](const char* name, const QString& starts) { auto* c = form->findChild<QComboBox*>(name); const int i = c->findText(starts, Qt::MatchStartsWith); if (i < 0) return false; c->setCurrentIndex(i); emit c->activated(i); return true; };
        // Own depths are kept in millimetres while the unit is changed.
        for (const Process kind : {Process::MillContour, Process::MillRough}) {
            w->clearProcesses();
            w->placeProcess(kind, 1, 51);
            auto* depths = form->findChild<QLineEdit*>("depths");
            depths->setText("5; 10; 15");
            emit depths->editingFinished();
            for (const bool inches : {true, false}) {
                w->openSetup();
                auto* unit = w->setupPalette()->findChild<QComboBox*>("unit");
                unit->setCurrentIndex(inches);
                emit unit->activated(inches);
                w->commitForms();
                w->setupPalette()->close();
                QTest::qWait(50);
                QCOMPARE(now().mill.depths.size(), 3u);
                QVERIFY2(std::abs(now().mill.depths[2] - 15) < 0.01 && std::abs(now().depth - 15) < 0.01, qPrintable(QString("%1 %2").arg(now().mill.depths[2]).arg(now().depth)));
            }
        }
        // Another drill gets another speed.
        w->clearProcesses();
        w->placeProcess(Process::Drill, 1, 42);
        QVERIFY(choose("tool", "T43"));
        w->commitForms();
        QCOMPARE(now().rpm, static_cast<double>(clearRpm(materials()[1].drill, 40)));
        // The cutting speed stands beside the speed of the spindle, and the two follow each other.
        QVERIFY(std::abs(box("speedThere")->value() - now().rpm * std::numbers::pi * 40 / 1000) < 0.1);
        box("speedThere")->setValue(50);
        QCOMPARE(box("rpm")->value(), std::round(50000 / (std::numbers::pi * 40)));
        box("rpm")->setValue(500);
        QVERIFY(std::abs(box("speedThere")->value() - 62.8) < 0.05);
        box("speedThere")->setFocus();
        box("speedThere")->selectAll();
        QTest::keyClicks(box("speedThere"), "120");
        QCOMPARE(box("speedThere")->text().section(' ', 0, 0), QString("120")); // nothing is written back while it is typed
        w->commitForms();
        QCOMPARE(now().rpm, std::round(120000 / (std::numbers::pi * 40)));
        // A milling tool sets the ramp and the tip under a chamfer.
        w->clearProcesses();
        w->placeProcess(Process::MillContour, 1, 51);
        QVERIFY(choose("tool", "T52"));
        QCOMPARE(box("rampAngle")->value(), 0.8);
        QVERIFY(form->findChild<QCheckBox*>("ramp")->isChecked());
        auto* warns = form->findChild<QLabel*>("millWarns");
        QVERIFY(warns->isHidden());
        box("rampAngle")->setValue(3); // steeper than the tool can take
        QVERIFY(!warns->isHidden() && warns->text().contains("0.8"));
        QVERIFY(choose("tool", "T53"));
        QVERIFY(std::abs(box("chamferBelow")->value() - 0.3) < 1e-9);
        QVERIFY(choose("tool", "T54"));
        QVERIFY(!form->findChild<QCheckBox*>("ramp")->isChecked()); // it comes in from the side
        // The speed of a thread follows the standard thread, until the speed is typed.
        w->clearProcesses();
        w->placeProcess(Process::Thread, 1, 20);
        auto* standard = form->findChild<QComboBox*>("standard");
        form->findChild<QCheckBox*>("threadFromShape")->setChecked(false);
        const auto take = [&](const char* name) { const int i = standard->findText(name); if (i < 0) return false; standard->setCurrentIndex(i); emit standard->activated(i); w->commitForms(); return true; };
        QVERIFY(take("M100x2") && now().threadDiameter == 100);
        QCOMPARE(now().rpm, static_cast<double>(clearRpm(now().cuttingSpeed, 100)));
        QVERIFY(take("M30x1.5"));
        QCOMPARE(now().rpm, static_cast<double>(clearRpm(now().cuttingSpeed, 30)));
        QVERIFY(form->findChild<QLabel*>("threadFound")->text().contains("27.886")); // the core
        box("rpm")->setValue(300);
        box("threadDiameter")->setValue(40);
        w->commitForms();
        QCOMPARE(now().rpm, 300.0);
        w->clearProcesses();
    }
    // What is not typed stands greyed as the selected shape gives it, and is not written down.
    void theFormShowsWhatTheShapeGives() {
        draw({line(0, 20, -25, 20), line(-25, 20, -25, 32), line(-25, 32, -60, 32)});
        const auto all = [&] { std::vector<int> ids; for (const Element& e : doc.state().sketch.items) if (e.feature()) ids.push_back(e.id); return ids; };
        QWidget* form = w->processPalette();
        const auto box = [&](const char* n) { return form->findChild<QDoubleSpinBox*>(n); };
        const auto says = [&](const char* n) { return form->findChild<QLabel*>(n)->text(); };
        const auto now = [&]() -> const Operation& { return doc.state().processes[0].op; };
        w->viewer()->clearSelection();
        w->placeProcess(Process::Rough, 1, 1);
        QCOMPARE(box("zEnd")->value(), box("zEnd")->minimum()); // nothing is known yet
        w->viewer()->select(all());
        QCOMPARE(box("zEnd")->value(), -60.0);
        QVERIFY(!box("zEnd")->isEnabled());
        w->placeMarker(true, {-40, 32});
        QCOMPARE(box("zEnd")->value(), -40.0);
        w->commitForms();
        QVERIFY(!now().limits.zEnd);
        form->findChild<QCheckBox*>("zEndOn")->setChecked(true); // a tick starts from there
        w->commitForms();
        QCOMPARE(now().limits.zEnd.value_or(0), -40.0);
        // A shape that is too small for the cutting speed.
        box("maxRpm")->setValue(500);
        const double least = std::round(box("speed")->value() * 10000 / (std::numbers::pi * 500)) / 10;
        QVERIFY2(least > 64 && says("speedReached").contains(QString::number(least)), qPrintable(says("speedReached")));
        QCOMPARE(form->findChild<QLabel*>("speedReached")->property("look").toString(), QString("warning"));
        const QString whole = says("speedReached");
        form->findChild<QCheckBox*>("xMaxOn")->setChecked(true); // less than all of the shape
        box("xMax")->setValue(44);
        QVERIFY2(says("speedReached").contains("⌀44"), qPrintable(says("speedReached")));
        form->findChild<QCheckBox*>("xMaxOn")->setChecked(false);
        QCOMPARE(says("speedReached"), whole);
        // The thread on the thin end.
        w->clearProcesses();
        w->viewer()->select(all());
        w->placeProcess(Process::Thread, 1, 20);
        QVERIFY2(says("threadFound").contains("M20x1.5"), qPrintable(says("threadFound")));
        QCOMPARE(box("zEnd")->value(), -25.0);
        // The speed is the one on the shape, and Do It works the spindle speed out for that diameter.
        const auto type = [&](const char* n, const QString& text) { auto* b = box(n); b->setFocus(); b->selectAll(); QTest::keyClicks(b, text); w->commitForms(); };
        QCOMPARE(box("speedThere")->value(), now().cuttingSpeed);
        type("speedThere", "123");
        QCOMPARE(box("speedThere")->value(), 123.0);
        QCOMPARE(now().cuttingSpeed, 123.0);
        QCOMPARE(now().rpm, static_cast<double>(clearRpm(123, now().threadDiameter)));
        QVERIFY(w->doIt());
        QCOMPARE(doc.state().operations.back().threadDiameter, 40.0 / 2);
        QCOMPARE(doc.state().operations.back().rpm, static_cast<double>(clearRpm(123, 20)));
        box("rpm")->setValue(300); // typed, so it counts as it is
        QVERIFY(std::abs(box("speedThere")->value() - 300 * std::numbers::pi * 20 / 1000) < 0.06);
        box("pitch")->setValue(1.3);
        QVERIFY(!says("threadFound").contains("M20"));
        QCOMPARE(form->findChild<QLabel*>("threadFound")->property("look").toString(), QString("warning"));
        // Several cuts in a contour.
        w->clearProcesses();
        w->placeProcess(Process::Contour, 1, 1);
        QVERIFY(form->findChild<QLabel*>("cutsTake")->isHidden());
        form->findChild<QSpinBox*>("cuts")->setValue(3);
        box("cutStep")->setValue(0.25);
        QVERIFY2(says("cutsTake").contains("0.5 mm") && !form->findChild<QLabel*>("cutsTake")->isHidden(), qPrintable(says("cutsTake")));
        // A drill tells where its point ends.
        w->clearProcesses();
        w->placeProcess(Process::Drill, 1, 66);
        box("holeDepth")->setValue(40);
        QVERIFY2(says("tipDepth").contains("44.55"), qPrintable(says("tipDepth"))); // D25 with 140 degrees
        w->clearProcesses();
    }
    // The depth of a pocket on a model is worked out from the stock, and the hole to go down in is taken from the model.
    void theMillingFormShowsWhatIsCut() {
        doc.edit("part", [](State& s) {
            s.setup.stockDiameter = 80; s.setup.partLength = 40; s.setup.faceAllowance = 1;
            const TopoDS_Shape bar = BRepPrimAPI_MakeCylinder(gp_Ax2({0, 0, -40}, gp_Dir(0, 0, 1)), 40, 40).Shape();
            const TopoDS_Shape pocket = BRepAlgoAPI_Cut(bar, BRepPrimAPI_MakeBox(gp_Pnt(-15, -15, -5), 30, 30, 6).Shape()).Shape();
            s.addBody("Part", BRepAlgoAPI_Cut(pocket, BRepPrimAPI_MakeCylinder(gp_Ax2({4, 3, 1}, gp_Dir(0, 0, -1)), 7, 25).Shape()).Shape());
            s.partFrom = Source::Model; s.partId = s.bodies[0].uid; s.refreshPart();
            Tool end; end.number = end.tile = 41; end.kind = ToolKind::Mill; end.setMillForm(MillForm::End); end.diameter = 8; end.name = "D8"; end.fitMill(); end.fitHolder();
            Tool large = end; large.number = large.tile = 42; large.diameter = 16; large.name = "D16"; large.fitMill(); large.fitHolder();
            s.tools.push_back(end); s.tools.push_back(large);
        });
        const Uid uid = doc.state().bodies[0].uid;
        auto* v = w->viewer();
        const auto face = [&](const auto& is) { std::vector<TopoDS_Shape> out; for (TopExp_Explorer e(doc.state().bodies[0].shape, TopAbs_FACE); e.More(); e.Next()) { GProp_GProps g; BRepGProp::SurfaceProperties(e.Current(), g); if (is(g)) out.push_back(e.Current()); } return out; };
        const auto floor = face([](const GProp_GProps& g) { return std::abs(g.CentreOfMass().Z() + 5) < 1e-6; });
        const auto bore = face([](const GProp_GProps& g) { return std::abs(g.Mass() - 2 * std::numbers::pi * 7 * 19) < 1e-3; });
        QCOMPARE(floor.size(), 1u);
        QCOMPARE(bore.size(), 1u);
        QWidget* form = w->processPalette();
        const auto box = [&](const char* n) { return form->findChild<QDoubleSpinBox*>(n); };
        const auto says = [&](const char* n) { return form->findChild<QLabel*>(n)->text(); };
        for (const Process kind : {Process::MillRough, Process::MillContour}) {
            v->clearSelection();
            w->placeProcess(kind, 1, 41);
            box("depthOfCut")->setValue(2);
            box("millDepth")->setValue(12);
            QVERIFY(says("millSays").startsWith("6 "));
            form->findChild<QComboBox*>("height")->setCurrentIndex(static_cast<int>(MillTop::Auto));
            v->choose({Target{uid, floor}}, Choose::Replace);
            QCOMPARE(box("millDepth")->value(), 6.0); // from the front of the stock, 1 mm in front of the part
            QCOMPARE(box("top")->value(), 1.0);
            QVERIFY(!box("millDepth")->isEnabled());
            QVERIFY2(says("millSays").startsWith("3 "), qPrintable(says("millSays")));
            w->commitForms();
            QCOMPARE(doc.state().processes[0].op.depth, 12.0);
            form->findChild<QComboBox*>("height")->setCurrentIndex(static_cast<int>(MillTop::Own)); // typed again
            QCOMPARE(box("millDepth")->value(), 12.0);
            QVERIFY(box("millDepth")->isEnabled() && box("top")->isEnabled());
            form->findChild<QComboBox*>("height")->setCurrentIndex(static_cast<int>(MillTop::Auto));
            QCOMPARE(box("millDepth")->value(), 6.0);
            if (kind == Process::MillRough) {
                shot("fresegrov_dybde");
                // The hole that is there already.
                auto* tabs = form->findChild<QTabWidget*>("millTabs");
                tabs->setCurrentIndex(1);
                form->findChild<QComboBox*>("entry")->setCurrentIndex(4);
                v->choose({Target{uid, bore}}, Choose::Replace);
                form->findChild<QPushButton*>("holeFromSelection")->click();
                QCOMPARE(box("holeX")->value(), 4.0);
                QCOMPARE(box("holeY")->value(), 3.0);
                QVERIFY2(says("holeSays").contains("14") && says("holeSays").contains("8"), qPrintable(says("holeSays")));
                shot("fresegrov_forhull");
                auto* tool = form->findChild<QComboBox*>("tool");
                tool->setCurrentIndex(tool->findText("T42", Qt::MatchStartsWith));
                emit tool->activated(tool->currentIndex());
                QCOMPARE(form->findChild<QLabel*>("holeSays")->property("look").toString(), QString("warning")); // 16 mm in a hole of 14
                v->clearSelection();
                form->findChild<QPushButton*>("holeFromSelection")->click();
                QCOMPARE(box("holeX")->value(), 4.0);
            }
            w->clearProcesses();
        }
        // The angles of the rotation come on top of the angle of each hole.
        v->clearSelection();
        w->placeProcess(Process::Holes, 1, 66);
        w->processPalette()->close();
        doc.edit("places", [](State& s) { Milling& m = s.processes[0].op.mill; m.plane = MillPlane::Around; m.holes = {{-10, 0, 30}, {-20, 0, 50}}; m.count = 2; m.even = true; });
        w->openProcess(1);
        form->findChild<QTabWidget*>("millTabs")->setCurrentIndex(1);
        QVERIFY2(says("angles").contains("C30") && says("angles").contains("C230") && says("angles").contains("4"), qPrintable(says("angles")));
        form->close();
        doc.edit("second", [](State& s) { s.processes[0].op.side = Side::Sub; }); // the C axis there counts the other way
        w->openProcess(1);
        QVERIFY2(says("angles").contains("C330") && says("angles").contains("C310") && says("angles").contains("C130"), qPrintable(says("angles")));
        // How deep the full diameter goes follows both ways of giving the depth.
        form->findChild<QTabWidget*>("millTabs")->setCurrentIndex(0);
        form->findChild<QComboBox*>("depthTo")->setCurrentIndex(1);
        emit form->findChild<QComboBox*>("depthTo")->activated(1);
        box("holeDepth")->setValue(40);
        QVERIFY2(says("tipDepth").contains("35.45"), qPrintable(says("tipDepth"))); // D25 with 140 degrees
        box("mouth")->setValue(8);
        QVERIFY2(!says("tipDepth").contains("35.45"), qPrintable(says("tipDepth")));
        // A thread that is milled has the angles of its holes too.
        w->clearProcesses();
        w->placeProcess(Process::MillThread, 1, 41);
        form->close();
        doc.edit("places", [](State& s) { Milling& m = s.processes[0].op.mill; m.plane = MillPlane::Around; m.holes = {{-10, 0, 90}}; });
        w->openProcess(1);
        QVERIFY2(says("angles").contains("C90"), qPrintable(says("angles")));
        shot("hull_rotasjon_vinkler");
        w->clearProcesses();
    }
    // The numbers of each turning process stand in a picture, and what is not ticked is shown as the shape gives it.
    void thePictureOfAProcess() {
        draw({line(0, 20, -25, 20), line(-25, 20, -25, 32), line(-25, 32, -60, 32)});
        const auto shape = [&] { std::vector<int> ids; for (const Element& e : doc.state().sketch.items) if (e.feature()) ids.push_back(e.id); return ids; };
        const auto toolOf = [&](const auto& is) { for (const Tool& t : doc.state().tools) if (is(t)) return t.tile; return 0; };
        struct Case { Process process; const char* shot; int tile; };
        for (const Case& c : {Case{Process::Rough, "bilde_grov", toolOf([](const Tool& t) { return t.kind == ToolKind::Outside; })},
                              {Process::Contour, "bilde_kontur", toolOf([](const Tool& t) { return t.kind == ToolKind::Outside; })},
                              {Process::Groove, "bilde_spor", toolOf([](const Tool& t) { return t.kind == ToolKind::Groove; })},
                              {Process::Thread, "bilde_gjenge", toolOf([](const Tool& t) { return t.kind == ToolKind::Thread; })},
                              {Process::Drill, "bilde_bor", toolOf([](const Tool& t) { return t.kind == ToolKind::Drill; })},
                              {Process::CutOff, "bilde_avstikk", toolOf([](const Tool& t) { return t.kind == ToolKind::Groove; })}}) {
            QVERIFY2(c.tile, c.shot);
            w->viewer()->select(shape());
            w->placeProcess(c.process, 1, c.tile);
            QWidget* form = w->processPalette();
            auto* picture = dynamic_cast<TurnPicture*>(form->findChild<QWidget*>("processPicture"));
            QVERIFY2(picture && picture->isVisible(), c.shot);
            QTest::qWait(50);
            shot(c.shot);
            QVERIFY2(form->height() < 840, qPrintable(QStringLiteral("%1 %2").arg(c.shot).arg(form->height())));
            QVERIFY(!picture->shown().isEmpty());
            for (const QString& key : picture->shown()) { // each measure belongs to a field that is there
                const QString name = key.section('=', 0, 0);
                if (name.isEmpty()) continue; // only told
                const QPoint at = picture->placeOf(name);
                QVERIFY2(picture->rect().contains(at), qPrintable(c.shot + (" " + name)));
                QTest::mouseClick(picture, Qt::LeftButton, {}, at);
                QVERIFY2(picture->lit() == name, qPrintable(QStringLiteral("%1 %2 %3").arg(c.shot, name, picture->lit())));
                QVERIFY2(QApplication::focusWidget() && form->isAncestorOf(QApplication::focusWidget()), qPrintable(name));
            }
            w->clearProcesses();
        }
    }
    void theSpeedOfAThreadFollowsTheShape() {
        draw({line(0, 40, -30, 40)});
        const auto shape = [&] { std::vector<int> ids; for (const Element& e : doc.state().sketch.items) if (e.feature()) ids.push_back(e.id); return ids; };
        int tile = 0, tool = -1;
        for (int i = 0; i < static_cast<int>(doc.state().tools.size()); ++i) if (const Tool& t = doc.state().tools[static_cast<std::size_t>(i)]; t.threading() && !t.inside()) { tile = t.tile; tool = i; }
        QVERIFY(tile);
        w->viewer()->select(shape());
        w->placeProcess(Process::Thread, 1, tile);
        const double speed = doc.state().processes[0].op.cuttingSpeed;
        w->processPalette()->close();
        QVERIFY(w->doIt());
        QCOMPARE(doc.state().operations.back().threadDiameter, 40.0);
        QCOMPARE(doc.state().operations.back().rpm, static_cast<double>(clearRpm(speed, 40)));
        w->openProcess(1);
        w->processPalette()->findChild<QDoubleSpinBox*>("rpm")->setValue(400);
        w->viewer()->clearSelection();
        w->processPalette()->findChild<QPushButton*>("keepData")->click();
        QTRY_COMPARE(boxes.size(), 1); // nothing tells how fast that is
        boxes.clear();
        w->viewer()->select(shape());
        w->processPalette()->findChild<QPushButton*>("keepData")->click();
        QTRY_VERIFY(w->geometry()->form()->isVisible());
        QVERIFY(w->geometry()->form()->apply(false));
        w->processPalette()->close();
        const std::vector<CutData> kept = doc.state().tools[static_cast<std::size_t>(tool)].data;
        QVERIFY(kept.size() == 1 && std::abs(kept[0].speed - 400 * std::numbers::pi * 40 / 1000) < 1e-9);
        QVERIFY(w->doIt());
        QCOMPARE(doc.state().operations.back().rpm, 400.0); // typed
        w->placeProcess(Process::Thread, 2, tile);
        w->processPalette()->close();
        doc.edit("only that", [](State& s) { s.processes.erase(s.processes.begin()); });
        QVERIFY(w->doIt());
        QCOMPARE(doc.state().operations.back().rpm, static_cast<double>(clearRpm(kept[0].speed, 40)));
    }

    // ---- Files ----
    // What is not saved is kept beside the part, and comes back when NordCAM was stopped.
    void unsavedWorkComesBack() {
        const QString part = dir.filePath("aksel.ncam");
        doc.edit("part", [](State& s) { s.setup.name = "AKSEL"; s.setup.partLength = 50; });
        QVERIFY(w->write(part));
        QFile before(part);
        QVERIFY(before.open(QIODevice::ReadOnly));
        const QByteArray saved = before.readAll();
        QVERIFY(Recovery::left().empty());
        // All the buttons are there in a window of this size, also with the arrow beside Open.
        auto* bar = w->findChild<QToolBar*>();
        const auto hidden = [&] { QStringList out; for (const auto* b : bar->findChildren<QToolButton*>()) if (b->defaultAction() && !b->isVisible()) out << b->text(); return out.join(' '); };
        const auto tight = [&] { return bar->property("look").toString() == "tight"; };
        QTRY_COMPARE(hidden(), QString());
        const QSize size = w->size();
        const bool first = tight();
        const int wide = bar->sizeHint().width();
        w->resize(wide + 200, size.height());
        QTRY_VERIFY(!tight() && hidden().isEmpty());
        w->resize(wide - (first ? 0 : 60), size.height()); // they stand closer together
        QTRY_VERIFY(tight() && hidden().isEmpty());
        shot("smal_linje");
        w->resize(size);
        QTRY_VERIFY(tight() == first && hidden().isEmpty());
        QString left;
        {
            Recovery r(doc);
            QVERIFY(!r.timer.isActive());
            doc.edit("longer", [](State& s) { s.setup.partLength = 77; });
            QVERIFY(r.timer.isActive() && r.timer.interval() <= 180000);
            doc.edit("longer", [](State& s) { s.setup.partLength = 78; });
            r.keep();
            QVERIFY(QFile::exists(r.file()));
            QVERIFY(Recovery::left().empty()); // it belongs to a program that is running
            QFile now(part);
            QVERIFY(now.open(QIODevice::ReadOnly) && now.readAll() == saved); // the part itself is not touched
            QVERIFY(doc.modified() && doc.path == part);
            left = r.file() + ".left.ncam";
            QVERIFY(QFile::copy(r.file(), left)); // as after a crash
            doc.undo();
            doc.undo();
            QVERIFY(!doc.modified() && QFile::exists(r.file()) && !r.timer.isActive()); // it can still be done again
            doc.redo();
            QVERIFY(QFile::exists(r.file()) && r.timer.isActive());
            r.keep();
            QCOMPARE(doc.save(dir.filePath("aksel2.ncam")), QString());
            QVERIFY(doc.canRedo() && !QFile::exists(r.file())); // nothing to keep any more
            doc.redo();
            r.keep();
            QVERIFY(QFile::exists(r.file()));
        }
        doc.reset();
        Recovery r(doc);
        {
            const auto all = Recovery::left();
            QCOMPARE(all.size(), 1u); // the other one went when its program ended
            QCOMPARE(all[0].name, QString("aksel.ncam"));
            QVERIFY(all[0].at.secsTo(QDateTime::currentDateTime()) < 60);
            QVERIFY(Recovery::left().empty()); // another NordCAM that starts now does not ask about the same
        }
        // Asked at the start: escape is to be asked again.
        QVERIFY(!offerRecovery(w.get(), r));
        QCOMPARE(boxes.size(), 1);
        QVERIFY(boxes[0].contains("aksel.ncam"));
        boxes.clear();
        QCOMPARE(Recovery::left().size(), 1u);
        {
            Document other; // somebody else saves the part before the work is brought back
            QCOMPARE(other.load(part), QString());
            other.edit("length", [](State& s) { s.setup.partLength = 33; });
            QCOMPARE(other.save(part), QString());
        }
        QCOMPARE(r.bring(Recovery::left().at(0)), QString());
        QVERIFY(doc.changedOnDisk());
        QCOMPARE(doc.state().setup.partLength, 78.0);
        QCOMPARE(doc.path, part);
        QVERIFY(doc.modified());
        QVERIFY(QFile::exists(r.file()) && !QFile::exists(left)); // kept at once under the new program
        answer = QMessageBox::Save; // over what the other one saved
        QVERIFY(w->write(part));
        QCOMPARE(boxes.size(), 1);
        boxes.clear();
        QVERIFY(!QFile::exists(r.file()));
        QCOMPARE(doc.load(part), QString());
        QCOMPARE(doc.state().setup.partLength, 78.0);
    }
    void earlierVersionsOfThePart() {
        const QString part = dir.filePath("flens.ncam");
        QVERIFY(versionsOf(part).empty());
        for (const double length : {10.0, 20.0, 30.0}) {
            doc.edit("length", [&](State& s) { s.setup.partLength = length; });
            QVERIFY(w->write(part));
            QFile f(part); // as if it was saved on another day
            QVERIFY(f.open(QIODevice::ReadWrite) && f.setFileTime(QDateTime(QDate(2026, 12, static_cast<int>(length)), QTime(14, 32, 5)), QFileDevice::FileModificationTime));
        }
        QVERIFY(w->write(part)); // once more without a change: there is nothing new to keep
        const auto all = versionsOf(part);
        QCOMPARE(all.size(), 2u);
        QCOMPARE(all[0].saved, QDateTime(QDate(2026, 12, 20), QTime(14, 32, 5)));
        QTimer::singleShot(300, this, [this] {
            auto* d = QApplication::activeModalWidget();
            auto* list = d ? d->findChild<QListWidget*>("versions") : nullptr;
            if (!list) return;
            list->setCurrentRow(1);
            QTest::qWait(50);
            shot("tidligere_versjoner");
            qobject_cast<QDialog*>(d)->accept();
        });
        w->earlierVersions();
        QCOMPARE(doc.state().setup.partLength, 10.0);
        QCOMPARE(doc.path, part);
        QVERIFY(doc.modified()); // the part is as it was until it is saved
        {
            Document file;
            QCOMPARE(file.load(part), QString());
            QCOMPARE(file.state().setup.partLength, 30.0);
        }
        QVERIFY(w->write(part));
        QCOMPARE(versionsOf(part).size(), 3u); // and the one that was there is kept
        // The ten last, and the last one of each of the ten last days.
        std::vector<QDateTime> times;
        for (int i = 0; i < 14; ++i) times.push_back(QDateTime(QDate(2026, 12, 31), QTime(20 - i, 0)));
        for (int day = 30; day > 10; --day) for (int h : {16, 8}) times.push_back(QDateTime(QDate(2026, 12, day), QTime(h, 0)));
        const auto keep = worthKeeping(times);
        QCOMPARE(std::ranges::count(keep, true), 19);
        QVERIFY(keep[9] && !keep[10] && keep[14] && !keep[15] && keep[16] && keep[30] && !keep[32]);
    }
    // The earlier versions that are worth something are not pushed out.
    void earlierVersionsAreNotLost() {
        const QString part = dir.filePath("bolt.ncam");
        const auto save = [&](double length, QTime at) {
            doc.edit("length", [&](State& s) { s.setup.partLength = length; });
            QVERIFY(w->write(part));
            QFile f(part);
            QVERIFY(f.open(QIODevice::ReadWrite) && f.setFileTime(QDateTime(QDate(2026, 12, 10), at), QFileDevice::FileModificationTime));
        };
        const auto lengths = [&] {
            std::vector<double> out;
            for (const PartVersion& v : versionsOf(part)) { Document d; if (d.load(v.file).isEmpty()) out.push_back(d.state().setup.partLength); }
            return out;
        };
        for (int i = 1; i <= 3; ++i) save(i, QTime(8 + i, 0));
        for (int i = 0; i < 12; ++i) save(3, QTime(12 + i / 2, 30 * (i % 2)));
        QCOMPARE(lengths(), (std::vector<double>{3, 2, 1})); // saving again without a change keeps nothing
        for (int i = 4; i <= 12; ++i) save(i, QTime(18, i));
        QCOMPARE(lengths().size(), 10u);
        QCOMPARE(lengths().back(), 2.0);
        // An old file that is put back is kept too, as the newest.
        save(13, QTime(7, 0));
        save(14, QTime(7, 1));
        QCOMPARE(lengths().front(), 13.0);
        QCOMPARE(lengths()[1], 12.0);
        // The oldest one goes when the part is saved first, and is opened all the same.
        const double oldest = lengths().back();
        const QString file = versionsOf(part).back().file;
        doc.edit("length", [](State& s) { s.setup.partLength = 99; });
        answer = QMessageBox::Save;
        w->openVersion(file);
        QCOMPARE(boxes.size(), 1);
        boxes.clear();
        QVERIFY(!QFile::exists(file));
        QCOMPARE(doc.state().setup.partLength, oldest);
        // Somebody else saves the part: bringing an older version in does not hide that.
        Document other;
        QCOMPARE(other.load(part), QString());
        QCOMPARE(other.state().setup.partLength, 99.0);
        other.edit("length", [](State& s) { s.setup.partLength = 33; });
        QCOMPARE(other.save(part), QString());
        answer = QMessageBox::Discard;
        w->openVersion(versionsOf(part).front().file);
        boxes.clear();
        QVERIFY(doc.changedOnDisk());
        // Started from a folder with a short name, the part is still found from another one.
        const QString here = QDir::currentPath();
        QVERIFY(QDir::setCurrent(dir.path()));
        Document d;
        const QString e = d.load("bolt.ncam");
        QVERIFY(QDir::setCurrent(here));
        QCOMPARE(e, QString());
        QCOMPARE(QFileInfo(d.path), QFileInfo(part));
        QVERIFY(QFileInfo(d.path).isAbsolute());
    }
    void partsThatWereOpen() {
        QSettings().remove("recentParts");
        const QStringList names{"a.ncam", "b & c.ncam"};
        for (const QString& n : names) QVERIFY(w->write(dir.filePath(n)));
        w->openPath(dir.filePath(names[0]));
        QCOMPARE(recentParts().size(), 2);
        QCOMPARE(QFileInfo(recentParts()[0]).fileName(), names[0]);
        auto* menu = w->findChild<QMenu*>("recentParts");
        emit menu->aboutToShow();
        QCOMPARE(menu->actions().size(), 2);
        QVERIFY(menu->actions()[1]->text().contains("b && c"));
        menu->popup(w->mapToGlobal(QPoint(60, 90)));
        QTest::qWait(50);
        shot("siste_deler");
        menu->close();
        menu->actions()[1]->trigger();
        QCOMPARE(QFileInfo(doc.path).fileName(), names[1]);
        QVERIFY(QFile::remove(dir.filePath(names[0])));
        rememberPart(dir.filePath("borte/c.ncam"));
        emit menu->aboutToShow();
        QCOMPARE(menu->actions().size(), 3);
        menu->actions()[0]->trigger(); // on a disk that is away: it stays in the list
        menu->actions()[2]->trigger(); // deleted
        QCOMPARE(boxes.size(), 2);
        boxes.clear();
        QCOMPARE(recentParts().size(), 2);
        QCOMPARE(QFileInfo(doc.path).fileName(), names[1]);
        for (int i = 0; i < 12; ++i) rememberPart(dir.filePath(QString("part%1.ncam").arg(i)));
        QCOMPARE(recentParts().size(), 10);
        QSettings().remove("recentParts");
    }
    // The toolpaths of the part before are not there while the new ones are worked out.
    void toolpathsOfThePartBefore() {
        const auto make = [&](double r, const QString& file) {
            doc.reset();
            doc.edit("part", [&](State& s) {
                s.tools = testTools(); s.setup.stockDiameter = 2 * r + 3; s.setup.partLength = 60; s.part = {{{0, 0}, {0, r}, {-60, r}, {-60, 0}}};
                Operation a; a.process = Process::Contour; a.tile = 1; a.toolId = 1;
                s.operations = {a};
            });
            w->waitForPaths();
            QVERIFY(w->write(file));
        };
        const QString small = dir.filePath("liten.ncam"), large = dir.filePath("stor.ncam");
        make(20, small);
        make(90, large);
        w->operationList()->select({1});
        w->simPalette()->open();
        QVERIFY(!w->results().empty() && w->playbackLength() > 0);
        w->postPalette()->open();
        auto *which = w->findChild<QComboBox*>("postWhich"), *choice = w->findChild<QComboBox*>("postChoice");
        auto* name = w->findChild<QLineEdit*>("postFile");
        auto* play = w->findChild<QToolButton*>("play");
        int round = 0;
        for (const QString& f : {small, small, large, small}) { // also when it is the same one again
            which->setCurrentIndex(1);
            w->operationList()->select({1});
            play->setChecked(true);
            name->setText("noe annet");
            if (++round == 4) doc.edit("slow", [](State& s) { s.setup.partLength = 61; }); // the part before is still being worked out
            answer = QMessageBox::Discard;
            w->openPath(f);
            QVERIFY(w->results().empty() || bounds(w->results()[0].before.stock)->xMax == (f == small ? 21.5 : 91.5)); // the paths that were saved with it
            QVERIFY(w->viewer()->shownPaths() == 0);
            QCOMPARE(bounds(w->shownStock())->xMax, f == small ? 21.5 : 91.5); // the stock of the new part
            QVERIFY(!play->isChecked() && w->operationList()->selection().empty());
            QCOMPARE(which->currentIndex(), 0);
            QCOMPARE(choice->currentText(), doc.state().setup.post);
            QVERIFY(name->text().startsWith(dir.path()));
            w->waitForPaths();
            QCOMPARE(w->results().size(), 1u);
            QVERIFY(w->results()[0].error.empty() && w->playbackLength() > 0);
            QVERIFY(!play->isChecked());
        }
        w->simPalette()->close();
        w->postPalette()->close();
    }
    void changedByAnotherWindow() {
        const QString part = dir.filePath("delt.ncam");
        QVERIFY(w->write(part));
        QVERIFY(!doc.changedOnDisk());
        Document other;
        QCOMPARE(other.load(part), QString());
        other.edit("length", [](State& s) { s.setup.partLength = 33; });
        QCOMPARE(other.save(part), QString());
        QVERIFY(doc.changedOnDisk());
        QVERIFY(!w->write(part)); // the question is answered with escape
        QCOMPARE(boxes.size(), 1);
        boxes.clear();
        QCOMPARE(other.load(part), QString());
        QCOMPARE(other.state().setup.partLength, 33.0);
    }
    static QByteArray contentsOf(const QString& file) { QFile f(file); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }
    static bool put(const QString& file, const QByteArray& text) { QFile f(file); return f.open(QIODevice::WriteOnly) && f.write(text) == text.size(); }
    static bool replaceFile(const QString& file, const QByteArray& text) { QSaveFile f(file); return f.open(QIODevice::WriteOnly) && f.write(text) == text.size() && f.commit(); }
    // The lines that say from which part the program was made, and when.
    static QByteArray withoutOrigin(const QByteArray& program) {
        QByteArray out;
        for (const QByteArray& l : program.split('\n')) if (!l.startsWith("( FILE ") && !l.startsWith("( MADE ")) out += l + '\n';
        return out;
    }
    void codeOperations(int count) {
        doc.edit("op", [&](State& s) {
            s.setup.name = "AKSEL";
            s.operations.clear();
            for (int i = 1; i <= count; ++i) { Operation o; o.process = Process::Code; o.tile = i; o.code = "M" + std::to_string(50 + i); s.operations.push_back(o); }
        });
    }
    // What somebody has changed in a program is not lost when it is made again.
    void programsAreNotWrittenOver() {
        const QString part = dir.filePath("post.ncam"), nc = dir.filePath("AKSEL.EIA");
        codeOperations(4);
        doc.edit("revision", [](State& s) { s.setup.info.revision = "C"; });
        QVERIFY(w->write(part));
        QVERIFY(w->post(nc));
        QVERIFY(contentsOf(nc).contains("( FILE POST.NCAM )") && contentsOf(nc).contains("( REVISION C )") && contentsOf(nc).contains("( MADE 20") && !contentsOf(nc).contains("ONLY OPERATION"));
        QCOMPARE(programFile(nc), ProgramFile::Same);
        QVERIFY(w->post(nc)); // it is as NordCAM made it, so there is nothing to ask about
        QVERIFY(put(nc, "RETTET FOR HAND"));
        QCOMPARE(programFile(nc), ProgramFile::Changed);
        QVERIFY(!w->post(nc));
        QCOMPARE(boxes.size(), 1);
        QCOMPARE(contentsOf(nc), QByteArray("RETTET FOR HAND"));
        press = "Erstatt";
        QVERIFY(w->post(nc));
        QCOMPARE(boxes.size(), 2);
        QVERIFY(contentsOf(nc).contains("M51"));
        // The one that was changed is among the earlier programs, and can be put back.
        const auto earlier = versionsOf(nc);
        QVERIFY(!earlier.empty());
        QCOMPARE(contentsOf(earlier.front().file), QByteArray("RETTET FOR HAND"));
        w->postPalette()->open();
        auto* name = w->findChild<QLineEdit*>("postFile");
        QCOMPARE(QFileInfo(name->text()), QFileInfo(nc)); // where it was written the last time
        QTimer::singleShot(300, this, [this] {
            auto* d = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (!d || !d->findChild<QListWidget*>("versions")) return;
            shot("tidligere_programmer");
            d->accept();
        });
        QVERIFY(w->findChild<QPushButton*>("earlierPrograms")->isEnabled());
        w->earlierPrograms();
        QCOMPARE(contentsOf(nc), QByteArray("RETTET FOR HAND"));
        auto* state = w->findChild<QLabel*>("postState");
        QVERIFY2(state->text().contains("endret etter det"), qPrintable(state->text()));
        QVERIFY(w->post(nc));
        boxes.clear();
        // A file from somewhere else, and one that was made from another part.
        const QString other = dir.filePath("ANNEN.EIA");
        QVERIFY(put(other, "FRA MASKINEN"));
        press.clear();
        QVERIFY(!w->post(other));
        QCOMPARE(contentsOf(other), QByteArray("FRA MASKINEN"));
        QVERIFY(w->write(dir.filePath("post2.ncam")));
        QVERIFY(!w->post(nc));
        QCOMPARE(boxes.size(), 2);
        QVERIFY2(boxes[1].contains("post.ncam"), qPrintable(boxes[1]));
        boxes.clear();
        // Some of the operations get a file of their own, and it says so.
        doc.load(part);
        w->waitForPaths();
        w->operationList()->select({2, 3, 4});
        w->findChild<QComboBox*>("postWhich")->setCurrentIndex(1);
        QCOMPARE(QFileInfo(name->text()).fileName(), QString("AKSEL-OP2-4.EIA"));
        QVERIFY(w->post(name->text(), true));
        QVERIFY(contentsOf(name->text()).contains("( ONLY OPERATION 2-4 )"));
        QVERIFY(contentsOf(nc).contains("M51"));
        w->findChild<QComboBox*>("postWhich")->setCurrentIndex(0);
        QCOMPARE(QFileInfo(name->text()), QFileInfo(nc));
        QCOMPARE(excerptName("/a.b/DEL 12.5.EIA", {7, 1, 2, 3, 5}), QString("/a.b/DEL 12.5-OP1-3_5_7.EIA"));
        QCOMPARE(excerptName("O1234", {2}), QString("O1234-OP2"));
        const QString many = excerptName("O1234", {1, 3, 5, 7, 9, 11, 13, 15, 17, 19});
        QVERIFY2(many.startsWith("O1234-OP1-19x10") && many.size() == 18, qPrintable(many));
        QVERIFY(many != excerptName("O1234", {1, 4, 5, 7, 9, 11, 13, 15, 17, 19}));
        // The folder of the machine: what the operator has changed there is asked about too.
        const QString machine = dir.filePath("maskin");
        QVERIFY(QDir().mkpath(machine));
        QSettings().setValue("sendFolder", machine);
        w->postPalette()->close();
        w->postPalette()->open();
        auto* send = w->postPalette()->findChild<QCheckBox*>("postSend");
        QVERIFY(send && send->isEnabled());
        send->setChecked(true);
        QVERIFY(w->post(nc));
        QVERIFY(w->post(nc));
        QCOMPARE(contentsOf(machine + "/AKSEL.EIA"), contentsOf(nc));
        QVERIFY(put(machine + "/AKSEL.EIA", "MATING NED"));
        QVERIFY(!w->post(nc));
        QCOMPARE(boxes.size(), 1);
        boxes.clear();
        QCOMPARE(contentsOf(machine + "/AKSEL.EIA"), QByteArray("MATING NED"));
        send->setChecked(false);
        QSettings().remove("sendFolder");
        w->postPalette()->close();
    }
    // The text under the name is that of the file, and not what was made last.
    void theTextIsThatOfTheFile() {
        const QString place = dir.filePath("teksten"), nc = place + "/DEL.EIA", machine = place + "/maskin";
        QVERIFY(QDir().mkpath(machine));
        QSettings().remove("sendFolder");
        codeOperations(3);
        w->postPalette()->open();
        auto* text = w->postPalette()->findChild<QPlainTextEdit*>();
        auto* name = w->findChild<QLineEdit*>("postFile");
        auto *print = w->findChild<QPushButton*>("postPrint"), *open = w->findChild<QPushButton*>("postOpen");
        auto* which = w->findChild<QComboBox*>("postWhich");
        const auto choose = [&](const QString& f) { name->setText(f); emit name->textEdited(f); };
        choose(nc);
        QVERIFY(text->toPlainText().isEmpty() && !print->isEnabled() && !open->isEnabled());
        shot("post_uten_program");
        QVERIFY(w->post(nc));
        QVERIFY(text->toPlainText().contains("M51") && text->toPlainText().contains("M52") && print->isEnabled() && open->isEnabled());
        // Another name, and back.
        QVERIFY(put(place + "/ANNEN.EIA", "G0X\xD8"));
        choose(place + "/ANNEN.EIA");
        QCOMPARE(text->toPlainText(), QString("G0XØ")); // with a letter from Windows
        choose(place + "/INGEN.EIA");
        QVERIFY(text->toPlainText().isEmpty() && !print->isEnabled() && !open->isEnabled());
        choose(nc);
        QVERIFY(text->toPlainText().contains("M51"));
        // Some of the operations have a file of their own, which is not there yet.
        w->operationList()->select({1});
        which->setCurrentIndex(1);
        QVERIFY(text->toPlainText().isEmpty());
        which->setCurrentIndex(0);
        QVERIFY(text->toPlainText().contains("M51"));
        // Changed outside, and seen when the window is used again.
        QVERIFY(put(nc, "M30 ENDRET"));
        emit qApp->focusWindowChanged(w->windowHandle());
        QTRY_COMPARE(text->toPlainText(), QString("M30 ENDRET"));
        // A program that is made but not written is not in the file.
        QVERIFY(!w->post(nc));
        boxes.clear();
        QCOMPARE(text->toPlainText(), QString("M30 ENDRET"));
        // And the copy for the machine says why it cannot be chosen, and where it goes.
        auto* send = w->postPalette()->findChild<QCheckBox*>("postSend");
        const auto told = [&] { QHelpEvent e(QEvent::ToolTip, QPoint(5, 5), send->mapToGlobal(QPoint(5, 5))); QToolTip::hideText(); QApplication::sendEvent(send, &e); return QToolTip::text(); };
        QVERIFY2(!send->isEnabled() && told().contains("Innstillinger"), qPrintable(told()));
        QVERIFY(helpFor(send, {}, true).contains("Innstillinger"));
        QSettings().setValue("sendFolder", machine);
        w->postPalette()->close();
        w->postPalette()->open();
        QVERIFY2(send->isEnabled() && told().contains(QDir::toNativeSeparators(machine)), qPrintable(told()));
        QToolTip::hideText();
        QSettings().remove("sendFolder");
        w->postPalette()->close();
    }
    // Where the program goes when nobody has chosen, and where a name that was typed belongs.
    void theNameOfTheProgram() {
        const QString place = dir.filePath("navn"), part = place + "/navn.ncam", machine = place + "/maskin";
        QVERIFY(QDir().mkpath(machine));
        const auto same = [](const QString& a, const QString& b) { return QFileInfo(a) == QFileInfo(b); };
        QSettings().setValue("folder", place);
        codeOperations(3);
        w->postPalette()->open();
        auto* name = w->findChild<QLineEdit*>("postFile");
        auto* which = w->findChild<QComboBox*>("postWhich");
        auto* state = w->findChild<QLabel*>("postState");
        QCOMPARE(name->text(), place + "/AKSEL.EIA");
        doc.edit("name", [](State& s) { s.setup.name = "BOLT 1:2"; });
        QCOMPARE(name->text(), place + "/BOLT 1-2.EIA");
        // The post says what the files of its machine end with. One that came to the folder later, or that is not there, is shown too.
        auto* choice = w->findChild<QComboBox*>("postChoice");
        const QString mazak = doc.state().setup.post;
        doc.edit("post", [](State& s) { s.setup.post = "fanuc-3-axis.lua"; });
        QCOMPARE(name->text(), place + "/BOLT 1-2.nc");
        doc.edit("post", [](State& s) { s.setup.post = "egen.lua"; });
        QCOMPARE(choice->currentText(), QString("egen.lua"));
        QCOMPARE(name->text(), place + "/BOLT 1-2.EIA");
        for (auto* b : w->postPalette()->findChildren<QPushButton*>()) if (b->text().startsWith("Rediger")) b->click();
        QCOMPARE(boxes.size(), 1);
        boxes.clear();
        QVERIFY(w->findChildren<Editor*>().isEmpty());
        doc.edit("post", [&](State& s) { s.setup.post = mazak; });
        QCOMPARE(choice->currentText(), mazak);
        QCOMPARE(choice->findText("egen.lua"), -1);
        // It can be emptied to write another one. Left empty, it is the one that is suggested.
        name->setFocus();
        name->selectAll();
        QTest::keyClick(name, Qt::Key_Delete);
        QCOMPARE(name->text(), QString());
        QTest::keyClicks(name, "x");
        QCOMPARE(name->text(), QString("x"));
        QTest::keyClick(name, Qt::Key_Backspace);
        QTest::keyClick(name, Qt::Key_Return);
        QCOMPARE(name->text(), place + "/BOLT 1-2.EIA");
        // All of them selected is all of them.
        w->operationList()->select({1, 2, 3});
        which->setCurrentIndex(1);
        QCOMPARE(name->text(), place + "/BOLT 1-2.EIA");
        w->operationList()->select({1, 2});
        QCOMPARE(name->text(), place + "/BOLT 1-2-OP1-2.EIA");
        // A name that is typed is for the ones that are selected then.
        name->selectAll();
        QTest::keyClicks(name, "egen.EIA");
        QCOMPARE(name->text(), QString("egen.EIA"));
        w->operationList()->select({3});
        QCOMPARE(name->text(), place + "/BOLT 1-2-OP3.EIA");
        which->setCurrentIndex(0);
        // A part that has not been saved is known by what was posted from it here.
        const QString nc = place + "/ny.EIA";
        QVERIFY(w->post(nc));
        QVERIFY(w->post(nc));
        QVERIFY(same(name->text(), nc));
        QVERIFY(contentsOf(nc).contains("( MADE ") && !contentsOf(nc).contains("( FILE "));
        QVERIFY2(state->text().contains("Ingenting er endret") && !state->text().contains("annen del"), qPrintable(state->text()));
        QVERIFY(w->write(part));
        QTRY_VERIFY(w->changesSincePosting());
        QVERIFY(!w->changesSincePosting()->any()); // the name of the file is not the part
        QVERIFY(same(name->text(), nc));
        QVERIFY(w->post(nc));
        QVERIFY(contentsOf(nc).contains("( FILE NAVN.NCAM )"));
        // The same file in the folder of the machine is written once.
        QSettings().setValue("sendFolder", place);
        w->postPalette()->close();
        w->postPalette()->open();
        auto* send = w->postPalette()->findChild<QCheckBox*>("postSend");
        send->setChecked(true);
        QVERIFY(w->post(nc));
        QVERIFY(!postedTo(nc)->copy);
        QSettings().setValue("sendFolder", machine);
        QVERIFY(w->post(nc));
        QVERIFY(postedTo(machine + "/ny.EIA")->copy);
        QVERIFY(same(name->text(), nc));
        // What the operator has changed there can be had back, to where it was.
        QVERIFY(put(machine + "/ny.EIA", "MATING NED"));
        press = "Erstatt";
        QVERIFY(w->post(nc));
        QCOMPARE(boxes.size(), 1);
        boxes.clear();
        press.clear();
        QTimer::singleShot(300, this, [this] {
            auto* d = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            auto* list = d ? d->findChild<QListWidget*>("versions") : nullptr;
            if (!list) return;
            for (int i = 0; i < list->count(); ++i) if (list->item(i)->text().contains("endret for hånd, i mappen til maskinen")) list->setCurrentRow(i);
            QTest::qWait(50);
            shot("tidligere_programmer_maskinen");
            d->accept();
        });
        w->earlierPrograms();
        QCOMPARE(contentsOf(machine + "/ny.EIA"), QByteArray("MATING NED"));
        QVERIFY(contentsOf(nc).contains("M51"));
        send->setChecked(false);
        QSettings().remove("sendFolder");
        // Saved as another part, it gets a program of its own.
        QVERIFY(w->write(place + "/navn 2.ncam"));
        QCOMPARE(name->text(), place + "/BOLT 1-2.EIA");
        QVERIFY(!w->changesSincePosting());
        QVERIFY(!w->post(nc));
        QCOMPARE(boxes.size(), 1);
        QVERIFY2(boxes[0].contains("navn.ncam"), qPrintable(boxes[0]));
        boxes.clear();
        // Another part that has not been saved does not get it either.
        doc.reset();
        codeOperations(2);
        QVERIFY(w->post(place + "/uten.EIA"));
        doc.reset();
        codeOperations(2);
        QVERIFY(!w->post(place + "/uten.EIA"));
        QCOMPARE(boxes.size(), 1);
        QVERIFY2(boxes[0].contains("ikke var lagret"), qPrintable(boxes[0]));
        boxes.clear();
        QSettings().remove("folder");
        w->postPalette()->close();
    }
    // Only what is worth it is kept, and what somebody has written by hand is not pushed out.
    void earlierProgramsAreWorthKeeping() {
        const QString nc = dir.filePath("verdt.EIA");
        codeOperations(1);
        QVERIFY(w->write(dir.filePath("verdt.ncam")));
        QVERIFY(w->post(nc));
        QVERIFY(w->post(nc));
        QVERIFY(versionsOf(nc).empty()); // nothing but the date was another
        press = "Erstatt";
        QVERIFY(put(nc, "RETTET"));
        QVERIFY(w->post(nc));
        for (int i = 0; i < 13; ++i) {
            doc.edit("code", [i](State& s) { s.operations[0].code = "M" + std::to_string(60 + i); });
            QVERIFY(w->post(nc));
        }
        const auto all = versionsOf(nc);
        QCOMPARE(std::ranges::count(all, PartVersion::Ours, &PartVersion::kind), 10);
        QCOMPARE(std::ranges::count(all, PartVersion::Changed, &PartVersion::kind), 1);
        QCOMPARE(contentsOf(all.back().file), QByteArray("RETTET"));
        QCOMPARE(boxes.size(), 1);
        boxes.clear();
        press.clear();
        // One that was put back is known, and the part is compared with it.
        const auto older = std::ranges::find(all, PartVersion::Ours, &PartVersion::kind);
        const auto changed = [&] {
            QElapsedTimer t;
            for (t.start(); !w->changesSincePosting() && t.elapsed() < 10000;) QTest::qWait(20);
            return w->changesSincePosting().value_or(ProgramChanges{}).changed;
        };
        const QByteArray newest = contentsOf(nc);
        QCOMPARE(changed(), std::vector<int>{});
        QVERIFY(w->putBack(nc, older->file));
        QCOMPARE(programFile(nc), ProgramFile::Same);
        QCOMPARE(changed(), std::vector<int>{1});
        doc.undo();
        QTRY_VERIFY(w->changesSincePosting() && !w->changesSincePosting()->any());
        doc.redo();
        QVERIFY(w->post(nc)); // nobody has changed it, so there is no question
        QCOMPARE(withoutOrigin(contentsOf(nc)), withoutOrigin(newest));
        QCOMPARE(changed(), std::vector<int>{});
        // One from somewhere else is not said to be changed by hand.
        const QString other = dir.filePath("fremmed.EIA");
        QVERIFY(put(other, "FRA EN ANNEN PC"));
        press = "Erstatt";
        QVERIFY(w->post(other));
        QCOMPARE(boxes.size(), 1);
        boxes.clear();
        QCOMPARE(versionsOf(other).front().kind, PartVersion::Unknown);
        QVERIFY(w->post(nc)); // the last one again
        // Moved to another folder it is known by what is in it.
        const QString moved = dir.filePath("flyttet");
        QVERIFY(QDir().mkpath(moved) && QFile::copy(nc, moved + "/verdt.EIA") && QFile::copy(nc, moved + "/annet.EIA"));
        QCOMPARE(programFile(moved + "/verdt.EIA"), ProgramFile::Same);
        QCOMPARE(programFile(moved + "/annet.EIA"), ProgramFile::Unknown);
        // So is one that is changed in the editor here.
        QSettings().setValue("editor", "builtin");
        QCOMPARE(openInEditor(nc, w.get()), QString());
        auto* e = w->findChild<Editor*>();
        QVERIFY(e);
        const QByteArray before = contentsOf(nc);
        e->text()->insertPlainText("M8\n");
        QVERIFY(e->save());
        QCOMPARE(programFile(nc), ProgramFile::Changed);
        QCOMPARE(contentsOf(versionsOf(nc).front().file), before);
        QVERIFY(e->close());
        QSettings().remove("editor");
    }
    void whatHasChangedInTheProgram() {
        const auto p = [](const QByteArray& start, std::vector<std::pair<int, QByteArray>> operations) {
            Posted out;
            out.start = start;
            out.sum = start;
            for (const auto& [n, o] : operations) out.sum += QByteArray::number(n) + o;
            out.operations = std::move(operations);
            return out;
        };
        const auto test = [&](const Posted& then, const Posted& now, std::vector<int> changed, std::vector<int> gone, bool rest = false, bool numbers = false) {
            const auto c = changesSince(then, now);
            return c.changed == changed && c.gone == gone && c.rest == rest && c.numbers == numbers && !c.broken;
        };
        const Posted one = p("S", {{1, "a"}, {2, "b"}, {3, "c"}, {4, "d"}});
        QVERIFY(test(one, one, {}, {}));
        QVERIFY(test(one, p("S", {{1, "a"}, {2, "x"}, {3, "c"}, {4, "d"}}), {2}, {}));
        QVERIFY(test(one, p("S", {{1, "a"}, {2, "c"}, {3, "d"}}), {}, {2})); // those after it got other numbers
        QVERIFY(test(one, p("S", {{1, "a"}, {3, "c"}, {4, "d"}}), {}, {2})); // turned off
        QVERIFY(test(one, p("S", {{1, "a"}, {2, "n"}, {3, "b"}, {4, "c"}, {5, "d"}}), {2}, {})); // a new one between them
        QVERIFY(test(one, p("S", {{1, "a"}, {2, "c"}, {3, "b"}, {4, "d"}}), {3}, {}) || test(one, p("S", {{1, "a"}, {2, "c"}, {3, "b"}, {4, "d"}}), {2}, {})); // one of them was moved
        QVERIFY(test(one, p("S", {{1, "a"}, {2, "b"}, {3, "c"}, {6, "d"}}), {}, {}, false, true)); // to an empty place
        QVERIFY(test(one, p("T", {{1, "a"}, {2, "b"}, {3, "c"}, {4, "d"}}), {}, {}, true));
        QVERIFY(test(p("S", {}), one, {1, 2, 3, 4}, {}));
        QVERIFY(test(one, p("S", {}), {}, {1, 2, 3, 4}));
    }
    // The part was changed, and nobody made the program again.
    void programOlderThanThePart() {
        const QString place = dir.filePath("eldre"), part = place + "/eldre.ncam", nc = place + "/ELDRE.EIA";
        QVERIFY(QDir().mkpath(place));
        codeOperations(5);
        QVERIFY(w->write(part));
        w->postPalette()->open();
        auto* state = w->findChild<QLabel*>("postState");
        QVERIFY(!state->isVisible());
        QVERIFY(w->post(nc));
        QVERIFY(w->changesSincePosting() && !w->changesSincePosting()->any()); // there is nothing to wait for
        QCOMPARE(QFileInfo(w->findChild<QLineEdit*>("postFile")->text()), QFileInfo(nc));
        doc.load(part);
        QVERIFY2(state->text().contains("Sjekker om delen er endret"), qPrintable(state->text()));
        QTRY_VERIFY(state->text().contains("Ingenting er endret"));
        shot("post_uendret");
        const auto changes = [&] {
            QElapsedTimer t;
            for (t.start(); !w->changesSincePosting() && t.elapsed() < 10000;) QTest::qWait(20);
            return w->changesSincePosting().value_or(ProgramChanges{});
        };
        doc.edit("change", [](State& s) { s.operations[1].code = "M99"; s.operations[3].comment = "NY"; s.operations.erase(s.operations.begin() + 4); });
        QVERIFY(!w->changesSincePosting()); // it has not been looked at yet
        QCOMPARE(changes().changed, (std::vector<int>{2, 4}));
        QCOMPARE(changes().gone, (std::vector<int>{5}));
        QVERIFY(!changes().rest);
        QVERIFY2(state->text().contains("operasjon 2, 4") && state->text().contains("operasjon 5 er borte"), qPrintable(state->text()));
        shot("post_eldre_enn_delen");
        w->report()->open();
        QTRY_VERIFY(w->report()->html().contains("ELDRE.EIA") && w->report()->html().contains("endret siden programmet"));
        w->report()->close();
        // Undone, so the program is right again.
        doc.undo();
        QVERIFY(!changes().any());
        QTRY_VERIFY(state->text().contains("Ingenting er endret"));
        // One that is turned off or moved does not make the others look changed.
        w->activate({2}, false);
        QCOMPARE(changes().gone, (std::vector<int>{2}));
        QVERIFY(changes().changed.empty() && !changes().rest);
        doc.undo();
        doc.edit("move", [](State& s) { s.operations[4].tile = 7; });
        QVERIFY(changes().numbers && changes().changed.empty() && changes().gone.empty() && !changes().rest);
        doc.undo();
        doc.edit("name", [](State& s) { s.setup.name = "ANNET"; });
        QVERIFY(changes().rest && changes().changed.empty());
        // Nothing can be made from it.
        doc.edit("error", [](State& s) { Operation o; o.process = Process::Rough; o.tile = 6; o.toolId = -1; s.operations.push_back(o); });
        QVERIFY(changes().broken);
        QCOMPARE(changes().changed, (std::vector<int>{6}));
        QVERIFY2(state->text().contains("kan ikke lages") && state->text().contains("operasjon 6"), qPrintable(state->text()));
        doc.undo();
        QVERIFY(w->post(nc));
        QVERIFY(!changes().any());
        doc.reset();
        QVERIFY(!w->changesSincePosting());
        w->postPalette()->close();
    }
    void editorFollowsTheFile() {
        const QString nc = dir.filePath("redigert.nc");
        QVERIFY(put(nc, "G0\r\nG1\r\n"));
        QSettings().setValue("editor", "builtin");
        QCOMPARE(openInEditor(nc, w.get()), QString());
        QPointer<Editor> e = w->findChild<Editor*>();
        QVERIFY(e && e->text()->toPlainText() == "G0\nG1\n");
        // Made again by NordCAM, twice: a new file takes the place of the old one each time.
        for (const char* made : {"G0\nG7\n", "G0\nG2\n"}) {
            QVERIFY(replaceFile(nc, QByteArray(made).replace("\n", "\r\n")));
            QTRY_COMPARE(e->text()->toPlainText(), QString(made));
        }
        e->text()->insertPlainText("M8\n");
        QVERIFY(replaceFile(nc, "G0\r\nG3\r\n"));
        QTRY_VERIFY(e->statusBar()->currentMessage().contains("ikke lagret"));
        QVERIFY(e->text()->toPlainText().contains("M8")); // what is written here stays
        QVERIFY(!e->save());
        QCOMPARE(contentsOf(nc), QByteArray("G0\r\nG3\r\n"));
        press = "Lagre over den";
        QVERIFY(e->save());
        QCOMPARE(contentsOf(nc), QByteArray("M8\r\nG0\r\nG2\r\n"));
        QCOMPARE(boxes.size(), 2);
        // The main window goes: first the question.
        e->text()->insertPlainText("M9\n");
        press.clear();
        QVERIFY(!closeEditors(w.get()));
        QVERIFY(e && e->isVisible());
        answer = QMessageBox::Save;
        QVERIFY(closeEditors(w.get()));
        QVERIFY(contentsOf(nc).contains("M9"));
        QCOMPARE(boxes.size(), 4);
        boxes.clear();
        // An older program has letters from Windows. They are still there after a change.
        QVERIFY(put(nc, "(M\xC5L \xD8 50)\r\nG0\r\n"));
        QCOMPARE(openInEditor(nc, w.get()), QString());
        for (auto* old : w->findChildren<Editor*>()) if (old->isVisible()) e = old;
        QVERIFY(e->text()->toPlainText().contains(QString::fromUtf8("M\u00c5L \u00d8 50")));
        e->text()->insertPlainText("M8\n");
        QVERIFY(e->save());
        QCOMPARE(contentsOf(nc), QByteArray("M8\r\n(M\xC5L \xD8 50)\r\nG0\r\n"));
        QVERIFY(closeEditors(w.get()));
        QSettings().remove("editor");
    }
    // A program that does not know what is in the file must not guess.
    void filesFromANewerProgram() {
        doc.edit("op", [](State& s) { Operation o; o.process = Process::Code; o.tile = 1; o.code = "M0"; s.operations = {o}; });
        const QByteArray good = doc.contents();
        const auto with = [&](const QByteArray& from, const QByteArray& to) {
            QByteArray b = good;
            if (b.replace(from, to) == good) return QString("not found");
            QFile f(dir.filePath("ny.ncam"));
            if (!f.open(QIODevice::WriteOnly)) return f.errorString();
            f.write(b);
            f.close();
            Document d;
            return d.load(f.fileName());
        };
        const int version = QJsonDocument::fromJson(good).object()["version"].toInt();
        const auto named = [](int v) { return QByteArray("\"version\":") + QByteArray::number(v); };
        QVERIFY(version >= 4);
        QCOMPARE(with(named(version), named(version - 1)), QString());
        QVERIFY(with(named(version), named(version + 1)).contains("nyere"));
        QVERIFY(good.contains("\"process\":6"));
        QVERIFY(with("\"process\":6", "\"process\":99").contains("kjenner"));
    }

    void workgroupCommands() {
        draw({line(0, 40, -30, 40), line(-30, 40, -30, 70)});
        w->groups()->run("duplicate");
        QCOMPARE(doc.state().groups.size(), 2u);
        QCOMPARE(doc.state().sketch.shapes(2).size(), 1u);
        w->groups()->run("current");
        w->groups()->run("mirror");
        w->geometry()->form()->set("way", 1);
        QVERIFY(w->geometry()->form()->apply(false));
        QVERIFY(bounds({toPolyline(doc.state().sketch.shapes(2)[0], 0.01)})->zMax > 29.9); // only the visible one was mirrored
        QVERIFY(bounds({toPolyline(doc.state().sketch.shapes(1)[0], 0.01)})->zMax < 1e-6);
        w->groups()->run("all");
        // The finished part and the stock go along with their geometry, and two of them cannot become one.
        doc.edit("both", [](State& s) { s.partFrom = s.stockFrom = Source::Workgroup; s.partId = 1; s.stockId = 2; });
        w->groups()->run("merge");
        QTRY_COMPARE(boxes.size(), 1);
        boxes.clear();
        QCOMPARE(doc.state().groups.size(), 2u);
        doc.edit("part", [](State& s) { s.stockFrom = Source::Cylinder; });
        w->groups()->run("merge");
        QCOMPARE(doc.state().groups.size(), 1u);
        QCOMPARE(doc.state().partFrom, Source::Workgroup);
        QCOMPARE(doc.state().partId, doc.state().activeGroup);
        QVERIFY(!doc.state().part.empty());
        // A point that is only on curves goes together with them.
        doc.edit("curves", [](State& s) {
            s.sketch.items.clear();
            s.partFrom = Source::None;
            const int a = s.pen().curve({{0, 0}, {-5, 2}, {-10, 0}}), b = s.pen().curve({{-10, 0}, {-15, 2}, {-20, 0}}), p = s.pen().point({-10, 0});
            s.sketch.find(p)->links = {a, b};
        });
        w->groups()->run("segment");
        QVERIFY(w->geometry()->form()->apply(false));
        QVERIFY(std::ranges::none_of(doc.state().sketch.items, [](const Element& e) { return e.kind == Kind::Curve; }));
        w->systems()->run("new");
        w->systems()->run("cs_xy");
        QVERIFY(!doc.state().lathe());
        w->systems()->tools()->close();
    }
};
QTEST_MAIN(AppTest)
#include "test_app.moc"
