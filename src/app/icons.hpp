#pragma once
#include "core/operation.hpp"
#include <QIcon>
QIcon toolIcon(const nc::Tool& t);
QIcon processIcon(nc::Process p);
// Pictures for palettes and the command bar, by name.
QIcon uiIcon(const QString& name);
