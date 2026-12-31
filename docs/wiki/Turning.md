## Processes

| Process | What it does |
|---|---|
| **Rough** | Removes the stock outside the shape in many cuts, along the part or on the face |
| **Contour** | Follows the shape in one cut |
| **Groove** | See [Grooving](Grooving) |
| **Thread** | Outside and inside, tapered and with several starts, with the thread cycle of the machine (G276) or written out |
| **Holes** | Drills along the centre line, also with a centre drill |
| **Cut off** | Parts the workpiece off |
| **Add G-code** | Your own lines between the operations |
| **Utility** | Moves the part to the other spindle, see [Two spindles and chucks](Two-spindles-and-chucks) |

Double-click an empty place in the process list to choose one. You can also open **Machining** and drag a function and a tool to the same place.

## Turning directly on a model

![Toolpaths on a model](images/toolpaths-on-model.png)

The model must be aligned with the spindle, with the front at Z0.

- **The whole model**: click it three times. Outside tools follow the outside, and inside tools follow the hole.
- **Only some faces**: click the faces, with Ctrl for more. The markers are set around them. See [Select on a model](Geometry-and-models#select-on-a-model).
- The operation remembers the model. If the model changes, the shape is calculated again, but start and end in Z stay until you press **Redo**.
- The model also becomes the finished part, unless you have already chosen one.

A shape that starts behind the front leaves the material in front of it alone.

## Markers

The blue line between the markers is what will be cut. **White is the start, black is the end.**

| Handle | What it does |
|---|---|
| Square | Moves the marker to another line or arc |
| Circle on the marker | Moves the point along the line, also past its end |
| Arrows at the start | The direction. The blue one is used. Click the other to turn the cut around (Rough and Contour). |
| Large circles beside the shape | Which side the tool runs on. The blue one is chosen. |

- **With a number**: right-click and choose **Move the start point to…** or **Move the end point to…**. A positive number goes past the end of the line, and a negative one stops before it.
- **Past the centre**: in facing, a number on the start point says how far the tool goes past the centre line.
- Limits you type in **Start Z** and **End Z** go before the markers. **End Z** is where the tip of the insert stops.
- A contour stops at the end marker. If the marker is in the corner at a shoulder, the shoulder is not cut. Move the marker up to include it.
- Facing without a limit stops at the front face.

The insert must be able to cut in the direction you choose. Otherwise material is left standing.

## Side of the shape

**Side of the shape** decides where the nose of the tool runs:

| Choice | Result |
|---|---|
| **Beside the shape** | The normal choice. The finished size is the shape. |
| **Nose centre on the shape** | The tool cuts one nose radius past the shape |
| **Inside the shape** | In facing. The tool cuts twice the nose radius past the shape. |

## Entry and exit

In **Contour**, entry and exit are set by themselves, with radius, angle and line. The arc is tangent to the shape, and radius 0 gives only a line. Without a tick, NordCAM finds the shortest free way. The operation turns red when they cut into the shape.

## What the lines show

Toolpaths are drawn where the insert **touches the part**, so a finishing cut lies on the geometry. The NC code and the coordinates in the simulation are for the measured point of the tool, which is somewhere else on arcs and slopes.

## Threads

Choose the thread form and a standard thread, or type your own measures. The diameter is the major diameter outside, and the hole inside. **Calculate** fills in the depth.

The thread cycle returns to the X where it started, so the start must be clear of the stock. Left-hand turned threads are not supported.

## Holes

Type **Depth to the tip** or **Diameter at the front** for a centre drill, and the other number is worked out. **Peck** breaks the chips.

> [!NOTE]
> Drilling into the finished part gives no alarm. Check the diameter and depth of the hole yourself.
