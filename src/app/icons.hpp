#pragma once
#include "core/operation.hpp"
#include <QIcon>
QIcon toolIcon(const nc::Tool& t);
QIcon insertIcon(char letter);
QIcon holderIcon(const nc::HolderStyle& h);
QIcon threadIcon(nc::ThreadForm f);
QIcon processIcon(nc::Process p);
// Pictures for palettes and the command bar, by name.
QIcon uiIcon(const QString& name);
QIcon markedIcon(const QString& name); // with a yellow dot: there is something to do
QIcon uiIcon(const QString& name, const QColor& colour); // one of the files in resources/icons, always in this colour
