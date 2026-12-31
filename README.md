<h1>
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="resources/logo/nordcam-text-dark.svg">
    <img src="resources/logo/nordcam-text-light.svg" alt="NordCAM" height="96">
  </picture>
</h1>

CAM for turning on the Mazak Integrex i-450H S. Draw a shape or import a model, drop tools and processes together, watch the cut and post the NC program.

Written in C++23 with Qt and Open CASCADE, for Linux and Windows. The interface is in Norwegian and English, in dark or light colours.

> [!WARNING]
> NordCAM is under development. **Always dry run a new program on the machine first**, and read the [limitations](#limitations).

![Simulation of a turned part, with the stock cut open](docs/images/simulation.png)

## What it does

- **Turning**: roughing, contouring, facing, grooving, threading, drilling and cut-off, outside and inside.
- **Directly on models**: import STEP, STL, IGES or BREP and turn the whole model or only the faces you pick. Drawing geometry is optional.
- **Tools from the insert code**: type `CNMG 120408` or `16ER 1.5 ISO`, or choose the insert shape and holder with buttons.
- **Simulation**: material removal in 3D, with threads as real helices. The simulated stock can be turned into a model.
- **Collision checks**: insert and holder against the stock, chuck and jaws. An operation that hits something turns red.
- **Two spindles**: a stock, chuck and jaws for each, and part transfer between them.
- **Millimetres or inches**: for the document, and for each tool.
- **Library**: tools, and operations with their tools, in files that can be shared between computers.
- **Job report**: setup, tools, operations and times, to print or save as PDF.
- **Post processors as text files**: templates that look like the finished code, with Lua where more is needed.

| Toolpaths on a model | Tool dialog |
|---|---|
| ![Toolpaths on an imported model](docs/images/toolpaths-on-model.png) | ![Tool dialog with insert shapes and holders](docs/images/tool-dialog.png) |

![Machining at the second spindle](docs/images/second-spindle.png)

## How it works

1. **Document**: choose machine, material, stock and clearances.
2. **Geometry** or **Solids**: draw the shape, or import a model and align it with the spindle.
3. **Tools**: double-click an empty place in the tool list to make a tool.
4. **Processes**: double-click an empty place in the process list, then choose the type of machining and the tool.
5. **Select** what to machine: a shape, a model or faces. Drag the markers to machine only a part of it.
6. **Do It** makes the operations. Double-click an operation to get its processes back, and use **Redo** to replace it. Click the line between two operations to put new ones there.
7. **Simulation** plays the cut and shows collisions.
8. **Post** writes the NC program and opens it in your editor.

**Balloons** (Ctrl+B) explain whatever the mouse points at.

## Download

[Releases](https://github.com/Dandyyo/NordCam/releases) have a zip for Linux and one for Windows. Unpack the whole folder and start `nordcam` or `nordcam.exe`; nothing is installed. The folder `posts` has the post processors `mdd` the machine definitions and `jaws` the drawn chuck jaws, as plain files that can be edited and copied to another computer.

## Documentation

The documents are in Norwegian, apart from the revision history.

| Document | Contents |
|---|---|
| [Revision history](docs/revision-history.md) | What changed in each revision |
| [User guide](docs/brukerveiledning.md) | Markers, grooving, process groups, two spindles, geometry and the machine definition |
| [Post processors](docs/postprosessor.md) | Every function, value and code |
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

- Milling makes holes, contours, threads, and roughing and dynamic milling with straight walls. Milling while the C axis turns is not made yet. Neither are several parts in one setup.
- Grooving and part transfer have not been tried on the machine. Transfer happens with both spindles stopped.
- Turned left-hand threads, left-hand holders, taps, API threads and undercuts in grooves are not supported.
- Sizes that are filled in for holders, chucks, jaws and thread inserts are typical values. Check them against your own.
- The milling head and the moves to and from tool changes are not checked for collisions.

The [user guide](docs/brukerveiledning.md#begrensninger) has the full list.

## Licences

The icons are from [Tabler Icons](https://github.com/tabler/tabler-icons) (MIT). The fonts are [Inter](https://github.com/rsms/inter) and [JetBrains Mono](https://github.com/JetBrains/JetBrainsMono) (SIL OFL 1.1). Their licence files are in `resources/`.
