// Plays the simulation in the real window and tells how smooth it is, and what it costs.
//   nordcam_bench [-s seconds] [-v speed] [-w width] [part.ncam | turning | thread | milling | dynamic | opened ...]
// Without names all the built-in parts are played. The speed is where the speed slider stands, 0 to 100.
// ms/pict is the work of every thread for one picture, and window the part of it that the window has to wait for.
#include "mainwindow.hpp"
#include "theme.hpp"
#include "core/turning.hpp"
#include <QApplication>
#include <QElapsedTimer>
#include <QSlider>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolButton>
#include <clocale>
#include <cstdio>
#include <ctime>

using namespace nc;

namespace {
Tool tool(int n, ToolKind k, const char* code, double lead = 0, const char* style = "") {
    Tool t;
    t.number = t.tile = n; t.name = code; t.kind = k;
    applyInsertCode(t, code);
    if (lead > 0) { t.leadAngle = lead; t.style = style; }
    t.fitHolder();
    return t;
}
Tool mill(int n, double d) {
    Tool t;
    t.number = t.tile = n; t.kind = ToolKind::Mill; t.setMillForm(MillForm::End); t.diameter = d; t.name = "END MILL"; t.fitMill(); t.fitHolder();
    return t;
}
void sample(Document& doc, const QString& name) {
    doc.reset();
    doc.edit("bench", [&](State& s) {
        s.tools = {tool(1, ToolKind::Outside, "CNMG 120412", 95, "L"), tool(2, ToolKind::Outside, "DNMG 150604", 93, "J"), tool(20, ToolKind::Thread, "16ER AG60"), mill(41, 10)};
        s.setup.stockDiameter = 90; s.setup.partLength = 120; s.setup.faceAllowance = 1;
        const auto op = [&](Process p, int id) { Operation o; o.process = p; o.toolId = id; o.tile = static_cast<int>(s.operations.size()) + 1; s.operations.push_back(o); return &s.operations.back(); };
        Profile p;
        const std::vector<Point> c{{0, 0}, {0, 15}, {-25, 15}, {-30, 20}, {-55, 20}, {-60, 30}, {-85, 32}, {-90, 40}, {-110, 40}};
        for (std::size_t i = 1; i < c.size(); ++i) p.push_back({c[i - 1], c[i], {}, false});
        s.pen().shape(p);
        s.part = {{{0, 0}, {0, 15}, {-25, 15}, {-30, 20}, {-55, 20}, {-60, 30}, {-85, 32}, {-90, 40}, {-120, 40}, {-120, 0}}};
        op(Process::Rough, 0)->approach = Approach::Face;
        op(Process::Rough, 0)->depthOfCut = 1.5;
        op(Process::Contour, 1);
        for (Operation& o : s.operations) o.limits.zEnd = o.approach == Approach::Face ? 0 : -115;
        if (name == "thread" || name == "milling" || name == "dynamic") {
            Operation* o = op(Process::Thread, 2);
            o->css = false; o->rpm = 500; o->limits.zStart = 0; o->limits.zEnd = -20;
        }
        if (name == "milling" || name == "dynamic") {
            Operation* o = op(name == "milling" ? Process::MillRough : Process::MillDynamic, 3);
            Profile square;
            const std::array<Point, 5> q{{{65, -14}, {105, -14}, {105, 14}, {65, 14}, {65, -14}}};
            for (std::size_t i = 1; i < q.size(); ++i) square.push_back({q[i - 1], q[i], {}, false});
            o->mill.shapes = {square};
            o->mill.sideStep = name == "milling" ? 5 : 1; o->mill.feed = 1500; o->finishStock = 0;
            o->mill.plane = MillPlane::Around;
            o->mill.top = 45; o->mill.height = MillTop::Own; o->mill.shapeHeight = 45;
            o->depth = 12; o->depthOfCut = name == "milling" ? 3 : 12; o->css = false; o->rpm = 4000;
        }
    });
}
double cpu(clockid_t which) { timespec t{}; clock_gettime(which, &t); return static_cast<double>(t.tv_sec) + 1e-9 * static_cast<double>(t.tv_nsec); }
} // namespace

int main(int argc, char** argv) {
#if defined(__linux__)
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", "xcb");
#endif
    QApplication app(argc, argv);
    std::setlocale(LC_NUMERIC, "C");
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setOrganizationName("NordCAMTest");
    QCoreApplication::setApplicationName("NordCAMBench");
    QLocale::setDefault(QLocale::c());
    applyTheme(app, "dark");
    QTemporaryDir dir;
    QDir().mkpath(dir.filePath("mdd"));
    machineDir() = dir.filePath("mdd");
    jawDir() = dir.filePath("jaws");
    QFile::copy(NORDCAM_MDD "/" + Setup{}.machine, machineFile(Setup{}.machine));
    double seconds = 4;
    int width = 1600;
    std::vector<int> speeds{35, 60, 85};
    QStringList parts;
    const QStringList args = QCoreApplication::arguments();
    for (int i = 1; i < args.size(); ++i) {
        if (args[i] == "-s" && i + 1 < args.size()) seconds = args[++i].toDouble();
        else if (args[i] == "-v" && i + 1 < args.size()) speeds = {args[++i].toInt()};
        else if (args[i] == "-w" && i + 1 < args.size()) width = args[++i].toInt();
        else parts << args[i];
    }
    if (parts.isEmpty()) parts = {"turning", "opened", "thread", "milling", "dynamic"};
    Document doc;
    MainWindow w(doc);
    w.resize(width, width * 5 / 8);
    w.show();
    if (!QTest::qWaitForWindowExposed(&w)) return 1;
    std::printf("%s\n", qPrintable(w.viewer()->graphics()));
    std::printf("%-10s %5s %8s %8s %9s %9s %9s %8s\n", "part", "speed", "pict/s", "cpu %", "ms/pict", "window", "worst ms", "moves");
    int number = 0;
    for (const QString& part : parts) {
        ++number;
        const bool file = part.contains('.');
        if (file) { if (const QString e = doc.load(part); !e.isEmpty()) { std::printf("could not open part %d\n", number); continue; } }
        else sample(doc, part);
        w.waitForPaths();
        w.viewer()->fitAll();
        if (!file) for (const auto& r : w.results()) if (!r.error.empty()) std::printf("  error: %s\n", r.error.c_str());
        auto* speed = w.simPalette()->findChild<QSlider*>("speed");
        auto* play = w.findChild<QToolButton*>("play");
        const bool open = part == "opened";
        w.setPlayback(0);
        for (auto* b : w.simPalette()->findChildren<QToolButton*>()) if (b->objectName() == "cutOpen" && b->isChecked() != open) b->click();
        // Jumps with the slider: on, back, and one step back.
        const int all = w.playbackLength();
        qint64 slowest = 0;
        QElapsedTimer jumps;
        jumps.start();
        for (const int at : {all / 2, all / 5, all * 4 / 5, all * 4 / 5 - 1, all / 3, all * 9 / 10, all / 10, all * 2 / 3}) {
            QElapsedTimer one;
            one.start();
            w.setPlayback(at);
            slowest = std::max(slowest, one.elapsed());
        }
        std::printf("%-10s jumps %.0f ms on average, %lld at most\n", file ? qPrintable(QString("part %1").arg(number)) : qPrintable(part), static_cast<double>(jumps.elapsed()) / 8, slowest);
        for (const int v : speeds) {
            speed->setValue(v);
            // From the middle, or the part would be finished before the time is out.
            w.setPlayback(w.playbackLength() / 4);
            QTest::qWait(100);
            const int before = w.viewer()->drawings();
            QElapsedTimer t, gap;
            qint64 worst = 0;
            QTimer pulse; // what the rest of the window has to wait
            QObject::connect(&pulse, &QTimer::timeout, &w, [&] { worst = std::max(worst, gap.restart()); });
            pulse.setTimerType(Qt::PreciseTimer);
            pulse.start(2);
            gap.start();
            t.start();
            const double c0 = cpu(CLOCK_PROCESS_CPUTIME_ID), m0 = cpu(CLOCK_THREAD_CPUTIME_ID);
            play->setChecked(true);
            while (static_cast<double>(t.elapsed()) < seconds * 1000 && play->isChecked()) QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents, 20);
            const double wall = static_cast<double>(t.elapsed()) / 1000, used = cpu(CLOCK_PROCESS_CPUTIME_ID) - c0, own = cpu(CLOCK_THREAD_CPUTIME_ID) - m0;
            const int drawn = w.viewer()->drawings() - before;
            play->setChecked(false);
            std::printf("%-10s %5d %8.1f %8.0f %9.1f %9.1f %9lld %8d\n", file ? qPrintable(QString("part %1").arg(number)) : qPrintable(part), v, drawn / wall, 100 * used / wall, drawn ? 1000 * used / drawn : 0.0, drawn ? 1000 * own / drawn : 0.0, worst, w.playbackLength());
            std::fflush(stdout);
        }
    }
    return 0;
}
