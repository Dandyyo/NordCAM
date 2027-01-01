<h1>
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="resources/logo/nordcam-text-dark.svg">
    <img src="resources/logo/nordcam-text-light.svg" alt="NordCAM" height="96">
  </picture>
</h1>

CAM for turning and milling on the Mazak Integrex i-450H S. Draw a shape or import a model, put tools and processes together, watch the cut and post the NC program.

Written in C++23 with Qt and Open CASCADE, for Linux and Windows. The interface is in Norwegian and English, in dark or light colours.

**[Wiki](https://github.com/Dandyyo/NordCam/wiki)** · **[Download](https://github.com/Dandyyo/NordCam/releases)** · **[Revision history](docs/revision-history.md)**

> [!WARNING]
> NordCAM is under development, and **no NC code from it has been tested on the machine yet**. Always dry-run a new program first, and read the [limitations](#limitations).

![Simulation of a turned part, with the stock cut open](docs/images/simulation.png)

## What it does

- **Turning**: roughing, contouring, facing, grooving, threading, drilling and cut-off, outside and inside.
- **Milling**: holes, contours, chamfers, pockets, dynamic milling, surfaces of a model in 3D, and threads, in the front, from the side, or in a plane tilted with the B axis. A process can be locked to a coordinate plane. The C axis is locked, or turns in the cut (G12.1 and G7.1). The hole recipe puts a centre drill, a drill, a chamfer and a tap together for all the holes of a model at once.
- **Directly on models**: import STEP, STL, IGES or BREP and machine the whole model or only the faces you pick. A double-click takes a whole pocket, an outline or all the holes that are alike. Drawing geometry is optional.
- **Tools from the insert code**: type `CNMG 120408` or `16ER 1.5 ISO`, or choose the insert shape and holder with buttons. Milling tools, taps and centre drills have shapes of their own.
- **Pictures with measures**: the windows for tools, turning processes, stock and chucks draw what the numbers mean. Click a measure to go to its field.
- **Simulation**: material removal in 3D, with threads as real helices. Run everything or one operation, stop where you want, and compare the result with the finished part.
- **Collision checks**: tool and holder against the stock, chuck and jaws. An operation that hits something turns red.
- **Tool check**: milling tools can be measured for breakage before the tool change, with the largest difference set in each operation.
- **Two spindles**: a stock, chuck and jaws for each, and part transfer between them. You can draw your own jaws.
- **More machines**: the machine definition is a file. Templates for a lathe with one spindle and a 3-axis Fanuc mill are included.
- **Millimetres or inches**: for the document, and for each tool.
- **Library**: tools, and operations with their tools, in files that can be shared between computers.
- **Job report**: setup, tools, operations and times, to print or save as PDF.
- **Post processors as text files**: templates that look like the finished code, with Lua where more is needed.

| Toolpaths on a model | Tool dialog |
|---|---|
| ![Toolpaths on an imported model](docs/images/toolpaths-on-model.png) | ![Tool dialog with insert shapes and holders](docs/images/tool-dialog.png) |

| Thread milling | Milling with the B axis tilted |
|---|---|
| ![Milling an outside thread](docs/images/thread-milling.png) | ![Milling a tilted flat](docs/images/tilted-milling.png) |

![Machining at the second spindle](docs/images/second-spindle.png)

## How it works

1. **Document**: choose machine, material, stock and clearances.
2. **Geometry** or **Solids**: draw the shape, or import a model and align it with the spindle.
3. **Tools**: double-click an empty place in the tool list to make a tool.
4. **Processes**: double-click an empty place in the process list, then choose the type of machining and the tool.
5. **Select** what to machine: a shape, a model or faces. Drag the markers to machine only a part of it.
6. **Do It** makes the operations. Double-click an operation to get its processes back, and use **Redo** to replace it. Click the line between two operations to put new ones there.
7. **Simulation** plays the cut and shows collisions.
8. **Post** writes the NC program and shows it. **Open in editor** opens it in your editor.

**Balloons** (Ctrl+B) explain whatever the mouse points at. The wiki has the same steps with more detail, in [Getting started](https://github.com/Dandyyo/NordCam/wiki/Getting-started).

## Download

[Releases](https://github.com/Dandyyo/NordCam/releases) have a zip for Linux and one for Windows. Unpack the whole folder and start `nordcam` or `nordcam.exe`; nothing is installed. The folder `posts` has the post processors, `mdd` the machine definitions and `jaws` the drawn chuck jaws, as plain files that can be edited and copied to another computer.

NordCAM starts in Norwegian. For English, choose **Fil → Innstillinger… → Språk → English**.

> [!NOTE]
> Release 0.3.0 has everything up to [revision 64](docs/revision-history.md#rev-64). Newer revisions need a [build from source](#building) until the next release.

## Documentation

The [wiki](https://github.com/Dandyyo/NordCam/wiki) is the manual in English. It has every function and how to use it, and [a first part](https://github.com/Dandyyo/NordCam/wiki/Your-first-part) to follow step by step. The documents here are in Norwegian, apart from the revision history.

| Document | Contents |
|---|---|
| [Revision history](docs/revision-history.md) | What changed in each revision |
| [User guide](docs/brukerveiledning.md) | Turning, grooving, milling, two spindles, jaws, simulation, geometry and the machine definition |
| [Post processors](docs/postprosessor.md) | Every function, value and code. In English: [Post reference](https://github.com/Dandyyo/NordCam/wiki/Post-reference) |
| [Interface](docs/grensesnitt.md) | Colours, icons and the logo |

## Building

You need CMake, Ninja, a C++23 compiler, Open CASCADE 7.9, Qt 6.7 or newer, Clipper2, Lua and GoogleTest.

```sh
cmake --preset release && cmake --build --preset release
ctest --test-dir build/release -j8
build/release/src/app/nordcam
```

On Linux without these packages, `tools/oppsett.sh` sets up a build environment; then run `source ~/.nordcam-miljo/aktiver` in each new shell.

On Windows, use vcpkg and `--preset windows`. GitHub builds NordCAM on Windows and tests the core there before each release, but with conda packages, so the vcpkg preset is untested. The window itself has not been tried on an ordinary Windows computer yet.

`--preset sanitize` builds the core with ASan and UBSan. Add `-DNORDCAM_GUI=ON` to include the window.

## Limitations

- Nothing has been tried on the machine. In milling, check above all which way the C axis turns, the radius compensation and the drilling cycles.
- Milling makes straight walls, or walls that point at the centre line when the C axis turns in the cut. Several parts in one setup are not made yet.
- Part transfer happens with both spindles stopped.
- Turned left-hand threads, left-hand turning holders, taps along the centre line, API threads and undercuts in grooves are not supported.
- Sizes that are filled in for holders, chucks, jaws and thread inserts are typical values. Check them against your own.
- The milling head is not checked for collisions, and of the moves to and from tool changes only the last part of the way to a turning cut is.

The [wiki](https://github.com/Dandyyo/NordCam/wiki/Limitations) has the full list.

## Licences

The icons are from [Tabler Icons](https://github.com/tabler/tabler-icons) (MIT). The fonts are [Inter](https://github.com/rsms/inter) and [JetBrains Mono](https://github.com/JetBrains/JetBrainsMono) (SIL OFL 1.1). Their licence files are in `resources/`.
