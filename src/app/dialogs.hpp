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

QString processName(nc::Process p);
QString approachName(nc::Approach a);
QString toolKindName(nc::ToolKind k);

bool editSetup(QWidget* parent, Setup& s, const QStringList& posts);
bool editTool(QWidget* parent, nc::Tool& t);
// `pick` returns the extents (z min, z max, x min, x max) of the
// selection in the model, in the frame of the given spindle.
using PickLimits = std::function<std::optional<nc::Box>(nc::Side)>;
bool editOperation(QWidget* parent, nc::Operation& op, const std::vector<nc::Tool>& tools, const PickLimits& pick);
struct MoveValues { std::array<double, 3> offset{}, angle{}; int copies{0}; };
std::optional<MoveValues> askMove(QWidget* parent, const QString& planeName);
bool editPlane(QWidget* parent, nc::cad::Plane& p);
bool editSettings(QWidget* parent); // language, editor; true when something changed

QWidget* rowWidget(const QList<QWidget*>& widgets);
