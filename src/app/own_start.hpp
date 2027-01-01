// The values that new processes start with, as the user wants them: a file beside the process groups, with one process of each
// kind and side. It has what is a way of working. The tool, the limits, the depth of holes, the speed and the feed are not taken
// from it, because they follow the part, the tool and the material.
#pragma once
#include "core/machine.hpp"
#include "core/operation.hpp"
#include <QString>
#include <expected>
#include <optional>
#include <vector>

bool canStartAs(nc::Process p); // has such values at all
QString startName(nc::Process p, nc::Approach a); // what the values are for
QString keepStart(const QString& folder, const nc::Operation& o, double clearance); // `clearance` is what the document gives; an error text, or nothing when it went well
QString forgetStart(const QString& folder, nc::Process p, nc::Approach a);
std::expected<std::optional<nc::Operation>, QString> ownStart(const QString& folder, nc::Process p, nc::Approach a); // nothing when there are none
void startAs(nc::Operation& to, const nc::Operation& from, const std::vector<nc::CoolantType>& coolants);
void startAfterTool(nc::Operation& to, const nc::Operation& from, const nc::Tool& t); // once the process is fitted to its tool: what the tool would have chosen, and what does not go with it
