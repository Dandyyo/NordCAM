#pragma once
#include <string>
#include <vector>

// A computer with two graphics cards draws every window with the smaller one, unless the program asks for the other. Has to
// be called before there is a window, and before there are threads. True when NordCAM will use the faster card.
//
// On Linux this is for the driver from NVIDIA. It is tried first, because it can be out of step with the kernel, such as after
// an update and before the computer is started again, and then nothing could be drawn. On Windows the program file itself tells
// the drivers, and nothing is done here.
bool useFastGraphicsCard();
// Whether there is a choice to make on this computer: a card from NVIDIA with its driver, and one more. A test looks elsewhere.
bool hasFastGraphicsCard(const std::string& driver = "/proc/driver/nvidia/version", const std::string& devices = "/sys/bus/pci/devices");
// What it put in the environment. Programs that are started from here choose for themselves, so it is taken out for them.
std::vector<const char*> fastCardVariables();
