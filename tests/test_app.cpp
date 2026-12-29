// Drives the real window: import, workgroups, stock, moving, simulation, posting.
// Needs a display; run it with xvfb-run to keep it off the desktop.
#include "editor.hpp"
#include "mainwindow.hpp"
#include "core/turning.hpp"
#include <QMessageBox>
#include <clocale>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTranslator>

using namespace nc;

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
        connect(t, &QTimer::timeout, this, [seen] {
            if (auto* b = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) { *seen << b->text(); b->reject(); }
        });
        t->start(50);
    }
    QStringList boxes;
    static Segment line(double z0, double d0, double z1, double d1) { return {{z0, d0 / 2}, {z1, d1 / 2}, {}, false}; }
    void draw(const std::vector<Segment>& s) { doc.edit("draw", [&](State& n) { for (const auto& g : s) n.geometry.push_back({g, n.activePlane, n.activeGroup}); }); }

private slots:
    void initTestCase() {
        for (const char* l : {"nb_NO.UTF-8", "de_DE.UTF-8", "Norwegian"}) if (std::setlocale(LC_NUMERIC, l)) break; // decimal comma, as on the user's desktop
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName("NordCAMTest");
        QCoreApplication::setApplicationName("NordCAMTest");
        QLocale::setDefault(QLocale::c());
        QVERIFY(nb.load(NORDCAM_QM));
        qApp->installTranslator(&nb);
        QApplication::setStyle("Fusion");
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
    void init() { doc.reset(); boxes.clear(); }
    void cleanup() { QVERIFY2(boxes.isEmpty(), qPrintable(boxes.join("; "))); }

    void workgroupsAsPartAndStock() {
        // Part in workgroup 1: a stepped shaft, open towards the centre line.
        draw({line(0, 40, -30, 40), line(-30, 40, -30, 70), line(-30, 70, -60, 70)});
        w->selectGroup(0);
        QVERIFY(w->usePart());
        QCOMPARE(doc.state().setup.partLength, 60.0);
        // Stock in workgroup 2: a forged blank, larger all round.
        w->newGroup("Smidd emne");
        draw({line(3, 48, -27, 48), line(-27, 48, -27, 78), line(-27, 78, -90, 78)});
        w->selectGroup(1);
        QVERIFY(w->useStock());
        const auto b = bounds(doc.state().job().work.stock);
        QCOMPARE(b->zMax, 3.0);
        QCOMPARE(b->xMax, 39.0);
        QCOMPARE(doc.state().stockFrom, Source::Workgroup);
        // Moving the stock geometry moves the stock.
        MoveValues v;
        v.offset[0] = 1;
        w->selectGroup(1);
        w->moveSelection(v);
        QCOMPARE(bounds(doc.state().job().work.stock)->zMax, 4.0);
        doc.undo();
        QCOMPARE(bounds(doc.state().job().work.stock)->zMax, 3.0);

        doc.edit("ops", [](State& s) {
            Operation face; face.approach = Approach::Face; face.finishStock = 0; face.limits.zEnd = 0; face.comment = "PLAN";
            Operation od; od.finishStock = 0.2; od.limits.zEnd = -60; od.comment = "GROV";
            Operation fin; fin.process = Process::Contour; fin.toolId = 1; fin.feed = 0.12; fin.limits.zEnd = -60; fin.comment = "SLETT";
            s.operations = {face, od, fin};
        });
        w->waitForPaths();
        QCOMPARE(w->results().size(), 3u);
        for (const auto& r : w->results()) { QVERIFY2(r.error.empty(), r.error.c_str()); QVERIFY2(r.problems.empty(), r.problems.empty() ? "" : r.problems[0].c_str()); }
        shot("baner");
        w->setPlayback(w->playbackLength() / 2);
        shot("simulering");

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
        QCOMPARE(s.geometry.size(), before.geometry.size());
        QCOMPARE(s.groups[1].name, before.groups[1].name);
        QCOMPARE(s.stockFrom, before.stockFrom);
        QCOMPARE(s.operations.size(), 3u);
        QCOMPARE(s.bodies.size(), 1u);
        w->waitForPaths();
        QVERIFY(w->post(dir.filePath("again.EIA")));
        QFile g(dir.filePath("again.EIA"));
        QVERIFY(g.open(QIODevice::ReadOnly));
        QCOMPARE(g.readAll(), text);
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
        w->selectGroup(0);
        v = {};
        v.offset = {-5, 5, 0};
        w->moveSelection(v);
        QCOMPARE(doc.state().planes.size(), 1u);
        QVERIFY(distance(doc.state().geometry[0].seg.a, {-5, 15}) < 1e-9);
        const State& s0 = doc.state();
        const gp_Pnt p0 = s0.planes[0].at(s0.geometry[1].seg.b);
        v = {};
        v.offset[2] = 12;
        v.angle[1] = 30;
        w->selectGroup(0);
        w->moveSelection(v);
        QCOMPARE(doc.state().planes.size(), 2u);
        const State& s = doc.state();
        const gp_Pnt p1 = s.planes[static_cast<std::size_t>(s.geometry[1].plane)].at(s.geometry[1].seg.b);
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
        QVERIFY(!doc.state().geometry.empty());
        const auto o = groupOutline(doc.state(), 0);
        QVERIFY(o.has_value());
        QVERIFY(std::abs(area(o->region) - (20 * 30 + 35 * 30)) < 0.01);
        w->selectGroup(0);
        QVERIFY(w->usePart());
        w->newGroup({});
        doc.edit("across", [](State& s) { s.planes.push_back({"XY", gp_Pnt(0, 0, -10), gp_Dir(1, 0, 0), gp_Dir(0, 1, 0)}); s.activePlane = 1; });
        w->selectBody(doc.state().bodies[0].uid);
        w->takeGeometry(Take::Section);
        double r = 0;
        for (const auto& g : doc.state().geometry) if (g.group == 1) r = g.seg.radius();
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

    void everyDialogOpens() {
        // Opens each process dialog and closes it again; shows the text fits and nothing crashes.
        int seen = 0;
        QTimer closer;
        connect(&closer, &QTimer::timeout, this, [&] {
            auto* d = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (!d || qobject_cast<QMessageBox*>(d)) return;
            closer.stop();
            if (seen == 0 || seen == 3) shot(seen ? "prosess_gjenge" : "prosess_grov");
            ++seen;
            d->accept();
        });
        const auto tools = defaultTools();
        for (int i = 0; i < 7; ++i) {
            Operation o;
            o.process = static_cast<Process>(i);
            const Operation before = o;
            closer.start(30);
            QVERIFY(editOperation(w.get(), o, tools, [](Side) { return std::optional<Box>{}; }));
            QCOMPARE(o.depthOfCut, before.depthOfCut);
            QCOMPARE(o.maxRpm, before.maxRpm);
        }
        Tool t = tools[0];
        closer.start(30);
        QVERIFY(editTool(w.get(), t));
        QCOMPARE(t.name, tools[0].name);
        QCOMPARE(t.tipAngle, tools[0].tipAngle);
        Setup s;
        closer.start(30);
        QVERIFY(editSetup(w.get(), s, {"mazak-integrex-i450hs.lua"}));
        QCOMPARE(seen, 9);
    }
};
QTEST_MAIN(AppTest)
#include "test_app.moc"
