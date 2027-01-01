## Install

1. Download the zip for Linux or Windows from [Releases](https://github.com/Dandyyo/NordCam/releases).
2. Unpack the **whole folder** to a place where you can write, for example under Documents. Do not use Program Files.
3. Start `nordcam` or `nordcam.exe`. Nothing is installed.

| System | Needs |
|---|---|
| Linux | Ubuntu 24.04, Arch, or newer. X11 or XWayland, and a graphics driver with OpenGL. |
| Windows | Windows 10 or 11, 64-bit. The program is not signed, so Windows may ask for permission the first time. |

> [!NOTE]
> The window has not been tried on an ordinary Windows computer yet.

**Release 0.2.0 ends at revision 20.** Milling, drawn jaws, dynamic grooving, centre drills and simulating one operation came later. To use them before the next release, [build from source](Building-from-source).

### Change the language

NordCAM starts in Norwegian. Choose **Fil → Innstillinger… → Språk → English**. In English the same place is **File → Preferences… → Language**.

### Choose the graphics card

On a laptop with two graphics cards, NordCAM draws with the one from NVIDIA when its driver works. The view rotates more evenly there, but it uses more power. On Linux, **Draw with the NVIDIA card** in **File → Preferences…** turns it off. **Help → About** tells which card draws.

### Update to a new version

Unpack the new version in a folder of its own, and copy the files you have changed in `posts`, `mdd` and `jaws`. Your settings are in your user folder and come along by themselves.

## The window

- **Tools** and **Processes** are on the left, and **Operations** on the right.
- The buttons at the top open and close palettes.
- The window, the lists at the sides and the palettes are where you had them the last time, with the same size. **Window → Put the palettes back** gives them their first place again. A dialog that is higher than the screen gets a scroll bar. The mouse wheel scrolls it, and only changes the number in the field that you are using.
- **Balloons** (Ctrl+B) explain whatever the mouse points at. Turn them on while you learn the program.
- **View → Colours** changes between dark and light.

A *process* is a type of machining with its tool and settings. An *operation* is what you get when a process is used on a shape, with toolpaths.

## The first part

1. **Document**: choose the machine, material, unit, stock and clearances. Save the part here too.
2. **Geometry** or **Solids**: draw the shape, or import a model and align it with the spindle. The finished front face is **Z0**, and the part lies in negative Z.
3. **Tools**: double-click an empty place in the tool list. Type an insert code such as `CNMG 120408`, or choose the insert shape and holder with the buttons. A new part has no tools.
4. **Processes**: double-click an empty place in the process list. Choose the type of machining, then the tool. When no tool fits, the window says what the process needs. A tool from the library gets into the list at once while the window is open.

   ![Choosing the type of machining](images/new-process.png)
5. **Select what to machine**: a shape, a model, or faces on it, as in [Select on a model](Geometry-and-models#select-on-a-model). The blue line is what will be cut. Drag the [markers](Turning#markers) to machine only a part of it.
6. **Do It** makes the operations. When it takes time, a small window [shows how far it has come](#while-it-is-calculated).
7. **Simulation** plays the cut. Operations with a problem turn red.
8. **Post** writes the NC program and shows it. **Open in editor** opens it in the editor chosen under **File → Preferences…**. See [The program file](Post-processors#the-program-file).
9. **Report** makes a setup sheet for the one at the machine.

### The pictures in the windows

The tool window, the turning processes, the stock and the chuck have a picture with the measures on it. A measure lights up while you are in its field, and a click on the measure goes to the field.

- **Grey numbers** are worked out for you, and are not typed. In the turning processes **Start Z**, **End Z** and the limits in X show what the markers give now. Tick the box, and the field starts with that number.
- In **Contour (mill)** and **Rough (mill)** with **The shape lies: Automatic**, the depth and the surface stand as they become for what is selected. What you had typed comes back when you choose something else than automatic.
- The lines below the fields have the numbers that follow from your choices: speed and feed in a minute, how many depths, where the point of the drill ends, and how high the ridges get in turning.

### Change an operation

Double-click the operation to get its processes back, change them, and press **Redo** to replace it.

- The green **Do It** makes new operations. The orange **Redo** replaces the operations that are selected on the right.
- The button at the top of the process dialog does what it says: **Do It** when no operation is selected, and **Redo 3** when it replaces operation 3. Select none of the operations to get Do It.
- **Changed, press Redo** on an operation means that the process or the markers have been changed since it was made. The operation and the NC program have the old numbers until you press Redo. It is shown while all the operations from the same Do It are selected, and not when you have selected another shape or another tool.
- When the data of an operation is locked, Redo keeps its speed, feed, coolant and comment. The status bar says so.
- When Do It makes exactly the same operations once more, the status bar says so. Ctrl+Z takes it back.

New operations go last. Click the line between two operations to put new ones there instead, and click it again to turn that off. Only the toolpaths of the selected operations are shown.

Without a comment, the tile of an operation has the name of its tool, and an operation at the second spindle has **Second spindle** in front of it. The balloon has the side, speed, feed, depth of cut and time.

### While it is calculated

All operations are calculated again when something is changed. Turning is done at once, and milling can take some seconds, or longer directly on a model. When there is more than about half a second left, a small window shows the operation, what is done with it, and how far the whole has come in percent. The percentage also stands below the operations.

![The window that shows how far the calculation has come](images/progress.png)

- You can go on working. If you change or undo something, the calculation stops and starts over with the change.
- The time each operation takes is remembered while the program is open. The first time it is guessed, so the bar can go a little unevenly.
- Close the window if it is in the way, and it stays away until the calculation is done. If you drag it to another place, it opens there the next time.
- The first time **Do It**, **Use as finished part** or **Use as stock** needs to read a detailed model, the window shows **Reading the model**. The program waits for that before you can click again. For turning, all but the most detailed models are read already when you select them, without the window.

### Deactivate an operation

Right-click an operation and choose **Deactivate** to leave it out for now, for example to try the program without it or to keep another version of it. It applies to all the selected operations. **Activate** brings it back, and **Activate all** brings all of them back.

- The operation keeps its place and its settings, and is shown grey with a line through its name.
- It is not calculated, simulated, posted or in the job report. The operations after it are calculated as if it were not there, so a finishing tool meets the full stock when the roughing is deactivated. Look for red warnings.
- **Post** lists the operations that are deactivated and not in the program.
- **Redo** changes a deactivated operation without activating it.

## Mouse

| Action | Mouse |
|---|---|
| Select | Left. Hold the mouse still to see what it takes |
| Select what belongs together, or the whole model | Double-click, or three clicks |
| Select with a box | Drag to the right for what is inside, to the left also for what it touches |
| Add to the selection | Ctrl or Shift + left |
| Rotate the view | Drag with the middle button |
| Move the view | Drag with the right button, Ctrl + left, or Shift + middle |
| Zoom | Wheel |
| Open the menu, or end drawing | Right-click |
| Take a number from the model | Alt + click, with the cursor in a number field |

The cube in the corner says **Front (Z+)**, **Back (Z-)**, X+, X-, Y+ and Y- for turning, and Top, Bottom, Front, Back, Right and Left on a milling machine. The status bar shows the diameter without a sign. Below the centre line **(X-)** stands after the number.

## Keys

| Key | Action |
|---|---|
| Ctrl+D | Do It |
| Ctrl+R | Redo the selected operations |
| Ctrl+Shift+D | Deactivate or activate the selected operations |
| Ctrl+I, Ctrl+E | Import and export a model |
| Ctrl+M | Move and turn the selection |
| Ctrl+T | Reverse an arc |
| Tab | The next thing under the mouse, also behind the model |
| F | Show everything |
| Ctrl+H | Straight at the coordinate system |
| Ctrl+Shift+I | Isometric view |
| Ctrl+B | Balloons |
| 1 to 9 | The buttons in the geometry palette |

The simulation has [keys of its own](Simulation-and-checks#keys).

### Sums in number fields

Type a sum if you like: `30-2.5`, `12/3`, `2*(4+1)` or `1 3/8`. It is worked out when you press Enter or leave the field, in the unit that the field shows. A comma and a point are the same, also in a number that you paste. It works in the tables too, and in fields for whole numbers when the answer is a whole number.

A sign at the end is left out, so `40+` is 40. If the rest is not finished, divides by 0, or comes to something the field cannot have, the number that was there before comes back.

Every number field in the processes tells what it measures, and whether it is in radius or on the diameter. Hold the mouse over it.

### Numbers from the model

Stand in a number field, hold **Alt** and click a point, an edge or a face. A diameter field gets the diameter, a Z field gets Z as seen from the spindle of the operation, and so on. Some Linux desktops use Alt + click to move windows. In that case, right-click the field and choose **Take from the model…**.
