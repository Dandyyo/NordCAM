# NordCAM revision history

What changed in NordCAM, from the first version until now. The newest revision is at the top.

**No NC code from NordCAM has been tested on the machine yet.** Dry-run the first program after every revision marked *Yes* under **NC code**. Those revisions can change toolpaths or posted code, so operations calculated again may give other numbers than before.

| Rev. | Date | Summary | NC code | Source |
|---:|---|---|:---:|---|
| [17](#rev-17) | 2026-12-30 | Machine definition as a file, first zip files | No | PR 10 |
| [16](#rev-16) | 2026-12-30 | Logo and program icon | No | PR 7 |
| [15](#rev-15) | 2026-12-30 | Face grooves in parts with a hole, inserting operations | Yes | PR 6 |
| [14](#rev-14) | 2026-12-30 | Contour finishes grooves with a grooving insert | Yes | PR 5 |
| [13](#rev-13) | 2026-12-30 | Finish pass alone follows the groove | Yes | PR 3, PR 4 |
| [12](#rev-12) | 2026-12-30 | Outside, inside and face grooving with one kind of tool | Yes | PR 2 |
| [11](#rev-11) | 2026-12-30 | New look, automatic builds on Linux and Windows | No | PR 1 |
| [10](#rev-10) | 2026-12-30 | Work on both spindles, new transfer codes | Yes | `ffaec41` |
| [9](#rev-9) | 2026-12-30 | Two spindles, chucks and jaws, home position, part transfer | Yes | `31c11f2` |
| [8](#rev-8) | 2026-12-30 | Markers past the shape, entry and exit, process groups | Yes | `1cd8531` |
| [7](#rev-7) | 2026-12-30 | Turning directly on models | Yes | `dc65525` |
| [6](#rev-6) | 2026-12-30 | Collision check of the tool holder | No | `de5df5b` |
| [5](#rev-5) | 2026-12-29 | New threading and tool dialog | Yes | `72cd7cc` |
| [4](#rev-4) | 2026-12-29 | Facing stops at Z0, dimensions with the mouse | Yes | `0003b6d` |
| [3](#rev-3) | 2026-12-29 | Selecting geometry with the mouse | No | `6973f25` |
| [2](#rev-2) | 2026-12-29 | New interface, connected geometry, machine definition | Yes | `44be9b9` |
| [1](#rev-1) | 2026-12-29 | First version | New | `476bee6` |

## Rev. 17
2026-12-30 · [PR 10](https://github.com/Dandyyo/NordCam/pull/10)

- **Added:** The machine definition (MDD) is a file in the folder `mdd` next to the program. Copy it to another computer to have the same machine there.
- **Added:** The document chooses the MDD apart from the post processor, so several machines can be kept. Each part remembers its own.
- **Added:** Zip files for Linux and Windows that run without installing.
- **Changed:** Changes made to the MDD before this revision are moved to the new file the first time the program starts.

## Rev. 16
2026-12-30 · [PR 7](https://github.com/Dandyyo/NordCam/pull/7)

- **Added:** NordCAM logo, used as the icon of the window and of `nordcam.exe`.

## Rev. 15
2026-12-30 · [PR 6](https://github.com/Dandyyo/NordCam/pull/6)

- **Added:** Click the line between two operations to put the next ones there.
- **Changed:** No toolpaths are drawn when no operation is selected.
- **Changed:** Comma is the decimal point in number fields, also from the number pad.
- **Fixed:** Finishing a face groove in a part with a hole stopped with "no material". It followed the mirror image of the part across the centre line.
- **Fixed:** The markers of a closed shape were not used as limits for the groove.
- **Fixed:** A selection narrower than the insert is no longer used as limits. The program tells you instead.

## Rev. 14
2026-12-30 · [PR 5](https://github.com/Dandyyo/NordCam/pull/5)

- **Fixed:** Contour with a grooving insert left almost all of the finishing stock in the groove. It now finishes both walls the same way as Groove does, when entry and exit are off.

## Rev. 13
2026-12-30 · [PR 3](https://github.com/Dandyyo/NordCam/pull/3), [PR 4](https://github.com/Dandyyo/NordCam/pull/4)

- **Changed:** The stock left for finishing is now also used when another operation does the finishing. Saved groove roughing without finishing therefore leaves 0.1 mm, or the value in the field. Set it to 0 to leave nothing.
- **Fixed:** A groove finish pass in its own operation stopped with "no material" when the roughing had taken everything.
- **Fixed:** Grooves as wide as the insert can be finished.
- **Fixed:** On a slow computer, a late mouse move could shift a dimension while it was dragged.
- **Development:** The drawing speed test has a higher limit on GitHub, where there is no graphics card.

## Rev. 12
2026-12-30 · [PR 2](https://github.com/Dandyyo/NordCam/pull/2)

- **Added:** Face grooving in toolpath, simulation, holder check and post, with a diameter range for the first cut.
- **Added:** Five ways of roughing: from one side, from the middle, every other cut with the ribs afterwards, layer by layer, or plunge and turn sideways.
- **Added:** Three ways of finishing: from both walls, in one cut, or one corner first.
- **Added:** Pecking with a short or full retract, and a separate feed into solid material.
- **Added:** The measured corner can be chosen for every grooving tool.
- **Changed:** There is one grooving tool, and outside, inside or face is chosen in the tool dialog. Older files still open.
- **Changed:** Typed groove limits are now the edges of the insert. Before, the nose went one nose radius past some of them.
- **Changed:** When only the groove is drawn, the material beside it is left alone.

## Rev. 11
2026-12-30 · [PR 1](https://github.com/Dandyyo/NordCam/pull/1)

- **Added:** Dark and light theme, new icons and new fonts.
- **Added:** Open, Save, Undo and Redo on the toolbar, buttons for a new tool or process, and total cutting time above the operations.
- **Changed:** Palettes remember where they were moved.
- **Development:** GitHub builds and tests NordCAM on Linux and Windows. Scripts set up the build environment and run the window tests in parallel.

## Rev. 10
2026-12-30 · [`ffaec41`](https://github.com/Dandyyo/NordCam/commit/ffaec41), [`1d6dd07`](https://github.com/Dandyyo/NordCam/commit/1d6dd07), [`8a396c3`](https://github.com/Dandyyo/NordCam/commit/8a396c3)

- **Added:** The second spindle has its own stock, drawing, models and operations, and is always shown when the machine has two spindles.
- **Added:** Six fixed coordinate systems: ZX, XY and YZ for Main and for Sub.
- **Changed:** Chucks are also shown outside the simulation.
- **Changed:** A transfer moves the whole part, which becomes the stock on the other spindle.
- **Changed:** Transfer from main to sub posts `M901` before the part leaves the main spindle and `M902` after. The other way they are swapped.
- **Changed:** The second spindle is turned with `G0U` in place of `G110C2`.
- **Fixed:** The part length can be typed again.

## Rev. 9
2026-12-30 · [`31c11f2`](https://github.com/Dandyyo/NordCam/commit/31c11f2)

- **Added:** One or two spindles in the machine definition, with the distance between them.
- **Added:** Chucks from 8" to 15" and a dialog for chuck and jaws. Tool and holder are checked against them.
- **Added:** Own home position, switched on separately for X and Z.
- **Added:** A Utility process that moves the part between the spindles, both ways, with the spindles stopped.
- **Added:** Every function, value and code of the post is described in [postprosessor.md](postprosessor.md) (in Norwegian).

## Rev. 8
2026-12-30 · [`1cd8531`](https://github.com/Dandyyo/NordCam/commit/1cd8531), [`d5476cc`](https://github.com/Dandyyo/NordCam/commit/d5476cc)

- **Added:** Start and end markers can go past the end of the shape, by dragging or with a number.
- **Added:** Circles beside the shape choose which side the tool runs on.
- **Added:** Entry and exit for contours, each with its own radius, angle and line.
- **Added:** Process groups that can be saved and used again.
- **Changed:** A new part starts without tools. The standard tools are gone.
- **Changed:** With the nose centre on the shape, the tool goes in from the nearest free side.

## Rev. 7
2026-12-30 · [`dc65525`](https://github.com/Dandyyo/NordCam/commit/dc65525)

- **Added:** Turning operations directly on a model, or on faces picked on it.
- **Added:** Double-click an empty process place to choose the function and then the tool.
- **Added:** One Do It can take several shapes, and markers can be set with a right click.
- **Changed:** A contour stops at its end marker and no longer takes the shoulder behind it.
- **Changed:** A shape that starts behind the front face leaves the material in front of it.

## Rev. 6
2026-12-30 · [`de5df5b`](https://github.com/Dandyyo/NordCam/commit/de5df5b)

- **Added:** The tool holder is checked against the stock through every move. A hit marks the operation red, and the program asks before posting.
- **Added:** The holder is shown in the simulation. Tools from older files have no holder measures and are not checked.

## Rev. 5
2026-12-29 · [`72cd7cc`](https://github.com/Dandyyo/NordCam/commit/72cd7cc)

- **Added:** New tool dialog with insert codes, ISO insert shapes, ISO 5608 holders, 13 thread forms and a live preview.
- **Added:** Taper and multi-start threads, flank infeed, run-out and shoulder clearance.
- **Added:** Threads are cut as real helixes in the simulation, and a slider sets the simulation speed.
- **Fixed:** The thread cycle started inside the material. It now starts clear of it.

## Rev. 4
2026-12-29 · [`0003b6d`](https://github.com/Dandyyo/NordCam/commit/0003b6d)

- **Changed:** Dimensions: choose the function, click what to measure, and see the dimension while it moves.
- **Fixed:** The tool tip went one nose radius past the end Z. It now stops at the end Z.
- **Fixed:** Facing without a limit cut beside the part all the way to the chuck. It now stops at the front face.

## Rev. 3
2026-12-29 · [`6973f25`](https://github.com/Dandyyo/NordCam/commit/6973f25)

- **Fixed:** Geometry can be selected with the mouse, also in front of models.
- **Changed:** A right click ends drawing, so the next click selects.

## Rev. 2
2026-12-29 · [`ff9c0da`](https://github.com/Dandyyo/NordCam/commit/ff9c0da), [`44be9b9`](https://github.com/Dandyyo/NordCam/commit/44be9b9)

- **Added:** Points, lines and circles that are connected into shapes, and Geometry Expert, which describes a shape row by row.
- **Added:** Dimensions, workgroups and coordinate systems. Solids and sheets can be created and changed.
- **Added:** Machine definition (MDD) with the coolant of the machine. Each process chooses coolant and pressure, and can combine them.
- **Changed:** New interface with tools and processes on the left, operations on the right, and every command in a palette.

## Rev. 1
2026-12-29 · [`476bee6`](https://github.com/Dandyyo/NordCam/commit/476bee6)

First version: CAM for turning on the Mazak Integrex i-450H S.

- Roughing, contour, groove, thread, hole and cut-off operations, and blocks of own G-code.
- Simulation of the cutting, and a post processor that can be edited as text.
- Drawing, and import and alignment of models (STEP, STL, IGES, BREP).
- Interface in Norwegian and English.

## Adding a revision

Every pull request that changes the program, the toolpaths or the post adds a revision here, in the same pull request:

1. Take the next free number. If another pull request took it first, move to the next one when you merge `main`.
2. Add a row at the top of the table and a section above the others, with the date and the pull request.
3. Write in English what the user will notice, as **Added**, **Changed**, **Fixed** or **Removed**. Work on tests and builds goes under **Development**.
4. Write *Yes* under **NC code** when toolpaths or posted code can change.

Changes to documents or tests alone need no revision.
