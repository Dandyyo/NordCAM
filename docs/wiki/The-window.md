![The NordCAM window](images/window.png)

| Where | What it is |
|---|---|
| Top | The toolbar. Its buttons open and close the palettes. |
| Left | The **tools**, and the **processes** with **Do It**, **Redo** and **Clear** |
| Right | The **operations**, with the total time |
| Middle | The workspace, with the model, the geometry and the toolpaths |
| Over the workspace | What [a click takes](Select-on-a-model#choose-what-a-click-takes) |
| Bottom | The status bar, with the position of the mouse and messages |

## The toolbar

| Button | Opens |
|---|---|
| **Open**, **Save**, **Undo**, **Redo** | Files, and the last changes |
| **Document** | [Machine, material, stock, chucks and home position](Document-and-stock) |
| **Workgroups** | [The list of workgroups](Workgroups-and-coordinate-systems). The arrow chooses the current one. |
| **Coordinates** | [The coordinate systems](Workgroups-and-coordinate-systems#coordinate-systems). The arrow chooses the current one. |
| **Geometry** | [Drawing](Draw-geometry) |
| **Dimensions** | [Measuring](Draw-geometry#dimensions) |
| **Solids** | [Making and changing models](Solids-and-sheets) |
| **Body bag** | [Models that are put away](Import-and-align-a-model#body-bag) |
| **Machining** | The functions that you drag to the [process list](Processes-and-operations) |
| **Simulation** | [Running the operations](Simulation) |
| **Post** | [Writing the program](NC-program) |
| **Report** | [The job report](Job-report) |
| **Library** | [Saved tools and operations](Library) |
| **View** | [Where to look from](#the-view-palette) |
| **Balloons** | Explanations of whatever the mouse points at |

**Coordinates**, **Dimensions**, **Solids** and **Body bag** are hidden on **Level 1 (simple)** in **File → Preferences…**.

## The mouse

| Mouse | What it does |
|---|---|
| Left button | Selects. See [Select on a model](Select-on-a-model). |
| Wheel | Zooms |
| Drag with the wheel pressed | Turns the view |
| Drag with the right button | Moves the view. So does Ctrl + left button, and Shift + wheel pressed. |
| Right-click | The menu, with what fits the place you clicked. Ends drawing with the mouse. |

The cube in the corner turns the view. It has **Front (Z+)**, **Back (Z-)**, **X+**, **X-**, **Y+** and **Y-** on a lathe, and **Top**, **Bottom**, **Front**, **Back**, **Right** and **Left** on a milling machine.

## The View palette

| Group | Buttons |
|---|---|
| **Look from** | **Show everything** (F), **Straight at the coordinate system** (Ctrl+H), **End face**, **From the front**, **From above**, **Isometric** (Ctrl+Shift+I) |
| **Show** | **Labels** shows the number of each line, circle and point |
| **Use as** | **Use as finished part** and **Use as stock**, for the selected model or the current workgroup |
| **Spindles** | **Only one spindle** and **Spindles close together**. They only change the picture. |

The **View** menu also has **Show models**, **Show toolpaths**, **Zoom in** and **Zoom out**.

## Palettes

- Drag the title to move a palette. Press the arrow in the title to fold it in, so that only the title is left.
- Palettes, lists and the window come back where you had them, with the same size.
- **Window → Put the palettes back** gives everything its first place.
- **Window → Close all palettes** leaves only the workspace and the lists.
- **View → Names under the icons** writes the name under every picture.
- **View → Large tiles** chooses large or small tiles in the lists.

## Number fields

- **Type a sum** when you like: `30-2.5`, `12/3`, `2*(4+1)` or `1 3/8`. It is worked out when you press Enter or leave the field. Comma and point are the same.
- When something is not finished, divides by 0, or is outside what the field allows, the number from before comes back.
- **Get the number from the model**: hold Alt and click. See [Take a number from the model](Select-on-a-model#take-a-number-from-the-model).
- The mouse wheel only changes the field you are working in. Elsewhere it scrolls the window.
- Hold the mouse over a field to read what it measures, and whether it is in radius or on the diameter.

## Pictures with measures

The tool window, the turning processes, the stock and the chuck have a picture with the measures.

- A measure lights up while you are in its field.
- A click on a measure goes to its field.
- **Grey numbers** are worked out for you. Tick the field, and it starts with that number.

The lines below the fields have what follows from your choices, such as the spindle speed, the number of depths, and where the tip of the drill ends.

## Delete

- Select something, and press Delete.
- Or drag tools, processes, operations or dimensions to the trash in the corner.
- Ctrl+Z takes it back.
