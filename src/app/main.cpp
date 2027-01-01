#include "graphics_card.hpp"
#include "mainwindow.hpp"
#include "part_files.hpp"
#include "theme.hpp"
#include <QApplication>
#include <QIcon>
#include <QLibraryInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTranslator>
#include <clocale>
#include <functional>
#include <memory>

#if defined(_WIN32)
// The drivers look for these in the program file, and give it the faster of two graphics cards.
extern "C" {
__declspec(dllexport) unsigned long NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

int main(int argc, char** argv) {
#if defined(__linux__)
    // The Open CASCADE viewer needs an X11 window; on Wayland that is XWayland.
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", "xcb");
    if (QSettings("NordCAM", "NordCAM").value("fastCard", true).toBool()) useFastGraphicsCard();
#endif
    QApplication app(argc, argv);
    std::setlocale(LC_NUMERIC, "C"); // Qt switches to the desktop locale; files need a decimal point
    QCoreApplication::setOrganizationName("NordCAM");
    QCoreApplication::setApplicationName("NordCAM");
    QCoreApplication::setApplicationVersion(NORDCAM_VERSION);

    // The smallest sizes have a drawing of their own, without the details that would blur.
    QIcon logo;
    for (const int s : {16, 24, 32, 48, 64, 128, 256}) logo.addPixmap(QIcon(s <= 24 ? ":/logo/nordcam-small.svg" : ":/logo/nordcam.svg").pixmap(QSize(s, s), 1.0));
    QApplication::setWindowIcon(logo);

    adoptOldMachines(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/mdd");
    Document document;
    Recovery recovery(document);
    QTranslator own, qt;
    std::unique_ptr<MainWindow> window;
    // The window is rebuilt when the language or the colours change; the document lives on.
    std::function<void()> build = [&] {
        const QString lang = QSettings().value("language", "nb").toString();
        app.removeTranslator(&own);
        app.removeTranslator(&qt);
        QLocale::setDefault(QLocale::c()); // decimal point everywhere, as on the machine
        if (lang == "nb") {
            if (own.load(":/i18n/nordcam_nb.qm")) app.installTranslator(&own);
            if (qt.load("qtbase_nb", QLibraryInfo::path(QLibraryInfo::TranslationsPath)) || qt.load("qtbase_nn", QLibraryInfo::path(QLibraryInfo::TranslationsPath))) app.installTranslator(&qt);
        }
        applyTheme(app, themeChoice());
        const QByteArray geometry = window ? window->saveGeometry() : QByteArray();
        window = std::make_unique<MainWindow>(document);
        QObject::connect(&recovery, &Recovery::failed, window.get(), [&](const QString& why) { window->statusBar()->showMessage(Recovery::tr("The changes that are not saved could not be kept in case of a crash: %1").arg(why)); });
        QObject::connect(window.get(), &MainWindow::appearanceChanged, &app, [&] { build(); }, Qt::QueuedConnection);
        if (!geometry.isEmpty()) window->restoreGeometry(geometry);
        window->show();
    };
    build();
    const QStringList args = QCoreApplication::arguments();
    if (offerRecovery(window.get(), recovery)) { window->viewer()->fitAll(); return QApplication::exec(); }
    if (args.size() > 1 && !args[1].startsWith('-')) window->openPath(args[1]);
    return QApplication::exec();
}
