// The parts that every dialog for milling has: the places around the C axis, and the speed, feed and coolant.
#pragma once
#include "dialogs.hpp"
#include "units.hpp"
#include <array>

class QBoxLayout;
class QCheckBox;
class QComboBox;
class QFormLayout;
class QGroupBox;
class QLabel;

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
// The table of places, and the button that takes them from the workspace.
struct PlacesPage { QWidget* widget{nullptr}; QLabel* hint{nullptr}; std::function<std::vector<nc::Hole>()> read; std::function<void()> look; }; // look: after another plane
struct PlacesFor {
    std::function<nc::Side()> side;
    std::function<nc::MillPlane()> plane;
    std::function<double()> tilt;
    std::function<double(const HoleGroup&)> misfit;   // the group with the smallest one is chosen
    std::function<void(const HoleGroup&)> chosen;     // sets the rest of the dialog
};
PlacesPage placesPage(const nc::Operation& op, const nc::Machine& machine, const MillAt& at, const PlacesFor& use);
// The way onto the shape and off it: a tick, a radius, an angle and a line for each.
struct LeadRow {
    QCheckBox* on;
    QDoubleSpinBox *radius, *angle, *length;
    [[nodiscard]] nc::Lead read() const;
};
std::array<LeadRow, 2> leadRows(QBoxLayout* to, const nc::Operation& op, const QString& entry, const QString& exit, const char* entryName, const char* exitName);
// Work on a model: where the tool comes from, and the border around the work.
struct AimBox { QGroupBox* box; QComboBox* plane; QDoubleSpinBox *tilt, *angle; std::function<void(nc::Operation&)> read; std::function<void()> show; };
AimBox aimBox(const nc::Operation& op, const nc::Machine& machine);
QComboBox* borderChoice(const nc::Milling& m);
QCheckBox* leftChoice(const nc::Milling& m);
QDoubleSpinBox* aboveRow(QFormLayout* f, const nc::Milling& m); // how far over the surface the first cut starts
std::vector<double> typedDepths(const QString& text); // with a semicolon or a space between them
void suggestMillOperation(nc::Operation& o, const nc::Tool& tool, const nc::Machine& machine, int material); // speed and feed
