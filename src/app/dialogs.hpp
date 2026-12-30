#pragma once
#include "document.hpp"
#include <QDialog>
#include <QDoubleSpinBox>
#include <array>
#include <functional>
#include <optional>

// A small dialog with number fields; returns nothing when cancelled.
struct NumberField { QString label; double value{0}; double min{-10000}; double max{10000}; QString unit{" mm"}; };
std::optional<std::vector<double>> askNumbers(QWidget* parent, const QString& title, const std::vector<NumberField>& fields, const QString& note = {});

bool toolFits(nc::Process p, const nc::Tool& t);
QString processName(nc::Process p);
QString approachName(nc::Approach a);
QString toolKindName(nc::ToolKind k);

// A form that lives inside a palette. `read` gives the values as they stand.
template <class T> struct Sheet {
    QWidget* widget{nullptr};
    std::function<T()> read;
    std::function<QString()> problem = [] { return QString(); };
};
Sheet<nc::Tool> toolEditor(const nc::Tool& t);
nc::Tool newTool(nc::ToolKind kind); // a complete standard tool to start from
// `pick` returns the extents (z min, z max, x min, x max) of the
// selection in the model, in the frame of the given spindle.
using PickLimits = std::function<std::optional<nc::Box>(nc::Side)>;
Sheet<nc::Operation> operationEditor(const nc::Operation& op, const std::vector<nc::Tool>& tools, const nc::Machine& machine, int material, const PickLimits& pick);
Sheet<nc::Machine> machineEditor(const nc::Machine& m);
QString coolantText(const nc::Machine& m, const nc::Operation& op);

struct FileButtons { std::function<void()> create, open, close, save, saveAs, saveCopy, machine; };
Sheet<Setup> setupEditor(const Setup& s, const QStringList& posts, const FileButtons& files);

struct Material { QString name; double rough, finish, thread, drill, feed; }; // suggested m/min and mm/rev
const std::vector<Material>& materials();
void suggest(nc::Operation& op, int material);

struct MoveValues { std::array<double, 3> offset{}, angle{}; int copies{0}; };
std::optional<MoveValues> askMove(QWidget* parent, const QString& planeName);
bool editPlane(QWidget* parent, nc::cad::Plane& p);
bool editSettings(QWidget* parent); // language, editor; true when something changed

QWidget* rowWidget(const QList<QWidget*>& widgets);
