You can turn and mill **directly on a model**, or draw the shape yourself. Drawing is optional when you have a model.

## Import a model

1. **File → Import model…** (Ctrl+I) reads STEP, STL, IGES and BREP.
2. Use **Solids → Align to spindle** to put the main turning axis on Z and the front face at Z0.
3. Right-click the model to use it as the finished part or as stock.

The simulated stock can be made into a model too, and used as stock in the next setup. Turned threads are not included in that model.

**Body bag** holds models you have put away, with a picture of each. **Properties…** shows size, volume, weight, surface and centre of gravity.

## Draw

The keys 1 to 9 follow the buttons in the geometry palette. **Enter** makes the element, **Shift+Enter** makes it and goes on, and **Esc** goes back.

- Lines and circles are whole until they are connected. **Connect / disconnect** trims them where they meet. A shape must be connected before it can be machined.
- **Geometry Expert** describes a shape row by row, with length, angle, radius, chamfer and fillet.
- **Geometry from solids** takes edges, faces, points, holes, sections and outlines from a model.
- **Dimensions**: choose the function, click what to measure, and click where the dimension should stand.
- **Move and turn** works on models and geometry, with or without copies.

## Coordinate systems

A machine with two spindles always has six fixed systems: ZX, XY and YZ for **Main** and for **Sub**. ZX is the lathe plane, and XY is the end face. Choose a **Sub** system to work at the second spindle.

New ones can be made from a flat face, from three points, or by numbers. They are used for [milling in tilted planes](Milling#tilted-planes).

## Workgroups

Workgroups keep geometry apart. The eye shows a workgroup also when another is the current one. **New category** makes a folder that you can drag workgroups or coordinate systems to.
