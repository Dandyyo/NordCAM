// The parts that every dialog for milling has: the places around the C axis, and the speed, feed and coolant.
#pragma once
#include "dialogs.hpp"
#include "units.hpp"

class QComboBox;
class QFormLayout;

using CoolantRows = std::function<std::function<std::vector<nc::CoolantUse>()>(QFormLayout*)>;
using ToolNow = std::function<nc::Tool()>;
template <class W> W* named(W* w, const char* name) { w->setObjectName(name); return w; }
QDoubleSpinBox* millNumber(double v, double lo, double hi, const QString& unit = QStringLiteral(" mm"), int decimals = 3);

// The rows every process starts with.
struct HeadRows { QComboBox* tool{nullptr}; ToolNow toolNow; std::function<void(nc::Operation&)> read; };
HeadRows headRows(QWidget* owner, QFormLayout* f, const nc::Operation& op, const std::vector<nc::Tool>& tools, const nc::Machine& machine);

struct FormPage { QWidget* widget{nullptr}; std::function<void(nc::Operation&)> read; };
FormPage rotationPage(const nc::Operation& op, const nc::Machine& machine);
struct SpeedPage : FormPage { std::function<void()> follow, suggest; }; // after another tool or another work
SpeedPage speedPage(const nc::Operation& op, const ToolNow& toolNow, const nc::Machine& machine, int material, const CoolantRows& coolantRows, const std::function<bool()>& tapping, bool plunge);
std::vector<double> typedDepths(const QString& text); // with a semicolon or a space between them
void suggestMillOperation(nc::Operation& o, const nc::Tool& tool, const nc::Machine& machine, int material); // speed and feed
