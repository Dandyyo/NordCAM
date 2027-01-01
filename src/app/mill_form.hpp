// The parts that every dialog for milling has: the places around the C axis, and the speed, feed and coolant.
#pragma once
#include "dialogs.hpp"
#include "units.hpp"
#include <array>
#include <memory>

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
// The plane that the operation is locked to: from the selection, a coordinate system, or an angle that is typed.
struct AimRows { QComboBox* plane{nullptr}; QDoubleSpinBox *tilt{nullptr}, *angle{nullptr}; std::function<void(nc::Operation&)> read; };
AimRows aimRows(QWidget* owner, QFormLayout* f, const nc::Operation& op, const nc::Machine& machine, const MillAt& at, QComboBox* side);
struct HeadRows { QComboBox* tool{nullptr}; AimRows aim; ToolNow toolNow; std::function<void(nc::Operation&)> read; };
HeadRows headRows(QWidget* owner, QFormLayout* f, const nc::Operation& op, const std::vector<nc::Tool>& tools, const nc::Machine& machine, const MillAt& at);

// Where a drill starts to feed, also in the dialog for a hole that is turned.
struct StartRows { std::function<void(bool)> show; std::function<void(nc::Operation&)> read; };
StartRows drillStartRows(QFormLayout* f, const nc::Operation& op);

struct FormPage { QWidget* widget{nullptr}; std::function<void(nc::Operation&)> read; };
// `now`: the process as the form has it, for the spindle and for the angles that the holes or the shape have from before. The angles of the
// rotation come on top of them.
FormPage rotationPage(const nc::Operation& op, const nc::Machine& machine, const std::function<nc::Operation()>& now);
struct SpeedPage : FormPage { std::function<void()> follow, suggest; }; // after another tool or another work
SpeedPage speedPage(const nc::Operation& op, const ToolNow& toolNow, const nc::Machine& machine, int material, const CoolantRows& coolantRows, const std::function<bool()>& tapping, bool plunge, const ToolData& kept);
// The table of places, and the button that takes them from the workspace.
struct PlacesPage {
    QWidget* widget{nullptr};
    QLabel* hint{nullptr};
    std::function<void(nc::Milling&)> read;
    std::function<void()> look;                                 // after another plane
    std::function<std::pair<nc::MillPlane, double>()> relock;   // after another choice of plane to lock to: the plane and the tilt that the places are in now
};
struct PlacesFor {
    std::function<nc::Side()> side;
    std::function<nc::MillPlane()> plane;
    std::function<double()> tilt;
    std::function<double(const HoleGroup&)> misfit;   // the group with the smallest one is chosen
    std::function<QString(const HoleGroup&, bool)> chosen; // sets the rest of the dialog, or leaves it when they are added to others; what there is to say about it
    std::function<nc::Operation()> now;               // with the plane it is locked to
    [[nodiscard]] std::optional<nc::MillLock> lock() const { return lockOf(now()); }
    [[nodiscard]] double angle() const { const nc::Milling m = now().mill; return m.ownAim && m.aimPlane != nc::MillPlane::Front ? m.aimAngle : 0; } // of a place that is typed
};
PlacesPage placesPage(const nc::Operation& op, const nc::Machine& machine, const MillAt& at, const PlacesFor& use);
// The way onto the shape and off it: a tick, a radius, an angle and a line for each.
struct LeadRow {
    QCheckBox* on;
    QDoubleSpinBox *radius, *angle, *length;
    [[nodiscard]] nc::Lead read() const;
};
std::array<LeadRow, 2> leadRows(QBoxLayout* to, const nc::Operation& op, const QString& entry, const QString& exit, const char* entryName, const char* exitName);
// Work on a model: the border around the work, and what is left of the stock.
QComboBox* borderChoice(const nc::Milling& m);
QCheckBox* leftChoice(const nc::Milling& m);
QDoubleSpinBox* aboveRow(QFormLayout* f, const nc::Milling& m); // how far over the surface the first cut starts
// The surface and the depth when the program works them out from the stock. They stand greyed in their fields as long as they count,
// and what was typed comes back after that.
class WorkedHeights {
public:
    WorkedHeights(QDoubleSpinBox* top, QDoubleSpinBox* depth, std::function<std::optional<nc::Operation>(const nc::Operation&)> made);
    void ask(const nc::Operation& now) const;  // the selection or the way the heights are given has changed
    [[nodiscard]] bool counts() const;         // the depth is not the one that was typed
    [[nodiscard]] const std::optional<nc::Operation>& made() const;
    void read(nc::Operation& o) const;         // what was typed
private:
    struct State;
    std::shared_ptr<State> s_;
};
void explainTools(QComboBox* list, const std::vector<nc::Tool>& tools, bool turns); // what each of them is, as its balloon, and that of the chosen one
QLabel* helpText(const char* name);                  // dimmed, and no reason to make the form wider
QString rampText(const nc::Tool& t, double angle);   // what there is to say when it is steeper than the tool can take
void explainNumbers(QWidget* form, nc::Process p);   // what each number measures, for those that do not say so themselves
void suggestMillOperation(nc::Operation& o, const nc::Tool& tool, const nc::Machine& machine, int material); // speed and feed
