#include "mainwindow.hpp"
#include "theme.hpp"
#include <QApplication>
#include <QLibraryInfo>
#include <QSettings>
#include <QTranslator>
#include <clocale>
#include <functional>
#include <memory>

int main(int argc, char** argv) {
#if defined(__linux__)
    // The Open CASCADE viewer needs an X11 window; on Wayland that is XWayland.
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", "xcb");
#endif
    QApplication app(argc, argv);
    std::setlocale(LC_NUMERIC, "C"); // Qt switches to the desktop locale; files need a decimal point
    QCoreApplication::setOrganizationName("NordCAM");
    QCoreApplication::setApplicationName("NordCAM");
    QCoreApplication::setApplicationVersion(NORDCAM_VERSION);

    Document document;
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
        QObject::connect(window.get(), &MainWindow::appearanceChanged, &app, [&] { build(); }, Qt::QueuedConnection);
        if (!geometry.isEmpty()) window->restoreGeometry(geometry);
        window->show();
    };
    build();
    const QStringList args = QCoreApplication::arguments();
    if (args.size() > 1 && !args[1].startsWith('-')) window->openPath(args[1]);
    return QApplication::exec();
}
