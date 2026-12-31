NordCAM is CAM for turning and milling on the Mazak Integrex i-450H S. You draw a shape or import a model, put tools and processes together, watch the cut and post the NC program. It runs on Linux and Windows.

> [!WARNING]
> **No NC code from NordCAM has been tested on the machine yet.** Always dry-run a new program first, and read the [limitations](Limitations).

![Simulation of a turned part, with the stock cut open](images/simulation.png)

## Start here

1. [Getting started](Getting-started): download, change the language, and make the first part.
2. [Document and machine](Document-and-machine): stock, units, clearances and the machine definition.
3. [Limitations](Limitations): what is missing, and what to check on the machine.

## Make the part

| Page | Contents |
|---|---|
| [Geometry and models](Geometry-and-models) | Drawing, importing models, coordinate systems |
| [Tools](Tools) | Insert codes, holders, grooving tools, drills and milling tools |
| [Turning](Turning) | Processes, markers, entry and exit, threads, holes, cut-off |
| [Grooving](Grooving) | Roughing and finishing strategies, face grooves, dynamic grooving |
| [Milling](Milling) | Holes, contours, pockets, dynamic milling, surfaces in 3D, threads, the C axis in the cut, tilted planes |
| [Two spindles and chucks](Two-spindles-and-chucks) | Second spindle, part transfer, chucks and drawn jaws |

## Check it and send it

| Page | Contents |
|---|---|
| [Simulation and checks](Simulation-and-checks) | Playing the cut, stops, collisions, comparing with the finished part |
| [Library and job report](Library-and-job-report) | Tools and operations to use again, process groups, setup sheet |
| [Post processors](Post-processors) | How the NC program is written, and how to change it |

[Building from source](Building-from-source) is for those who want to compile NordCAM.

This wiki follows the newest code on `main`. What each revision changed, and which release has it, is in the [revision history](https://github.com/Dandyyo/NordCam/blob/main/docs/revision-history.md). There is also a more detailed [user guide in Norwegian](https://github.com/Dandyyo/NordCam/blob/main/docs/brukerveiledning.md).
