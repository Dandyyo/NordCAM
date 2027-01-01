You can turn and mill **directly on a model**, or draw the shape yourself. Drawing is optional when you have a model.

## Import a model

1. **File → Import model…** (Ctrl+I) reads STEP, STL, IGES and BREP.
2. Use **Solids → Align to spindle** to put the main turning axis on Z and the front face at Z0.
3. Right-click the model to use it as the finished part or as stock.

The simulated stock can be made into a model too, and used as stock in the next setup. Turned threads are not included in that model.

**Body bag** holds models you have put away, with a picture of each. **Properties…** shows size, volume, weight, surface and centre of gravity.

## Select on a model

![Selecting a pocket on a model](images/selecting.png)

Hold the mouse over the model. What a click takes lights up, and the text beside the mouse tells what it is, with its measures.

| Mouse | Selects |
|---|---|
| Click | A face, a whole hole or an edge |
| Double-click | What belongs together: all the holes that are alike, a pocket with its walls, or the whole outline |
| Three clicks | The whole model |
| Ctrl or Shift + click | One more, or one less |
| Tab | The next thing under the mouse, also behind the model. Click to take it |
| Drag a box to the right | What is all inside the box |
| Drag a box to the left | Also what the box touches |

After a moment the status bar tells what a double-click would take.

The bar over the workspace chooses what a click takes. **Auto** follows the process that waits:

| Process | A click takes |
|---|---|
| **Holes (mill)**, **Thread (mill)** | Whole holes, also by their edge |
| **Contour (mill)**, **Rough (mill)**, **Dynamic (mill)** | Faces, holes, and the whole outline when you point at an edge |
| Turning | Faces |
| None | Faces, holes and edges |

Choose **Faces**, **Holes**, **Outlines**, **Edges**, **Points** or **Models** to take only that. What is selected stays when you change. **Add** is the same as holding Ctrl, and the text to the right tells what is selected.

- **On the model…** lists all the holes, flat faces, diameters and radii, sorted by size. Hold the mouse over a line to see where it is, and click it to select.
- **Right-click** has **Under the mouse**, with everything that lies there, and **Select with it**, with what belongs together.
- Geometry in another workgroup is grey. Double-click it to make that workgroup the current one.
- **Delete** removes only models that are selected as a whole.

## Draw

The keys 1 to 9 follow the buttons in the geometry palette. **Enter** makes the element, **Shift+Enter** makes it and goes on, and **Esc** goes back.

- Lines and circles are whole until they are connected. **Connect / disconnect** trims them where they meet. A shape must be connected before it can be machined.
- **Geometry Expert** describes a shape row by row, with length, angle, radius, chamfer and fillet. The fifth column is called **Angle** for a line and **Radius** for what is round, and the first row is called **Start**. A row that is not finished has to be finished or deleted before the shape is made. A shape that is loaded and changed stays in its own coordinate system, with its depth.
- **Geometry from solids** takes edges, faces, points, holes, sections and outlines from a model.
- **Dimensions**: choose the function, click what to measure, and click where the dimension should stand.
- **Move and turn** works on models and geometry, with or without copies.

## Coordinate systems

A machine with two spindles always has six fixed systems: ZX, XY and YZ for **Main** and for **Sub**. ZX is the lathe plane, and XY is the end face. Choose a **Sub** system to work at the second spindle.

New ones can be made from a flat face, from three points, or by numbers. When the part shows X as a diameter, the origin in X is typed as a diameter too. Minus is the other side of the centre line. They are used for [milling in tilted planes](Milling#tilted-planes).

## Workgroups

Workgroups keep geometry apart. The eye shows a workgroup also when another is the current one. The current one is always shown, and its eye is drawn weaker when it is off. **New category** makes a folder that you can drag workgroups or coordinate systems to.
