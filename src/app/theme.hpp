// Colours, fonts and the style sheet of the whole program. Nothing else names a colour for the
// window; pictures of metal, inserts and geometry keep their own.
#pragma once
#include <QColor>
#include <QFont>
#include <QString>
class QApplication;
class QWidget;

struct Theme {
    bool dark;
    QColor window, panel, raised, field, line, text, dim; // surfaces from the back to the front, borders and text
    QColor accent, soft, hover;                           // chosen things, their background, and what the mouse is over
    QColor go, warn, error;
    [[nodiscard]] QColor icon() const { return dark ? QColor("#b6c1cc") : QColor("#44505c"); }
    QColor sky, ground;                                   // the workspace, from the top down
};
[[nodiscard]] const Theme& theme();
// "dark", "light" or "system". The window must be built again to get new pictures.
void applyTheme(QApplication& app, const QString& name);
[[nodiscard]] QString themeChoice();                      // what is saved in the settings
[[nodiscard]] QFont codeFont();                           // figures of the same width, for programs and coordinates
// A look from resources/theme.qss: such as "go" or "heading".
void setLook(QWidget* w, const char* look);
[[nodiscard]] bool roundedWindows();                      // the desktop can show windows that are partly transparent
