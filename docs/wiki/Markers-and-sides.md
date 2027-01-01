When you select a shape or a model for turning, a **blue line** shows what will be cut. Two markers stand at its ends: **white is the start, black is the end**.

![The markers on a shape](images/markers.png)

They follow the way the tool goes, however the shape was drawn:

| Work | From the start to the end |
|---|---|
| Outside | From the front towards the chuck |
| Inside | From the opening inwards |
| Facing | From the outside in to the centre |

## Turn directly on a model

The model must be [aligned with the spindle](Import-and-align-a-model), with its front at Z0.

- **The whole model**: click it three times. Outside tools follow the outside, and inside tools follow the hole.
- **Only some faces**: click the faces, with Ctrl for more. The markers are set around them.

The model also becomes the finished part, unless you have chosen one already. A model that is not round is turned to the shape it covers when it spins. Holes and pockets count as filled where there is material somewhere around.

## Move the markers

| Handle | What it does |
|---|---|
| Square | Moves the marker to another line or arc |
| Circle on the marker | Moves the point along the line, also past its end |
| Arrows at the start | The direction. The blue one is used. Click the other one to turn the cut around (Rough and Contour). White and black then change places. |
| Large circles beside the shape | The side the tool runs on. The blue one is chosen. |

If you drag one marker past the other, the other one moves on to the next corner.

**With the right-click menu on the shape:**

| Choice | What it does |
|---|---|
| **Start marker here**, **End marker here** | Puts the marker where you clicked |
| **Move the start point to…**, **Move the end point to…** | Type a number. Positive goes past the end of the line, negative stops before it, and 0 is the end itself. |
| **Markers around the whole shape** | From one end to the other |
| **Put the markers back** | The places they had first |

Press **Redo** afterwards when the operation is made already.

## Limits with numbers

Tick a limit in the process to type it. **Limits you type go before the markers.**

| Field | What it is |
|---|---|
| **Start Z** | The cut starts here, and what lies in front of it is left alone |
| **End Z** | Where the tip of the insert stops |
| **Smallest diameter**, **Largest diameter** | Where the cuts start and end in X |
| **Use the selection in the model** | Takes the limits from the faces or edges that are selected |

Without a tick, grey numbers show what the markers give now.

## What the markers do

- **A contour stops at the end marker.** If the marker is in the corner at a shoulder, the shoulder is not cut. Move the marker up to include it.
- **A neck between the markers** is cut as far as the angle of the insert allows. The operation tells what is left.
- **A shape that starts behind the front** leaves the material in front of it alone. If some of it still stands there when the tool comes, it is cut at the feed, and the operation gets a yellow sign.
- **A closed shape**, such as the section of a ring, and a model are cut on one side: the outside, the hole or the front face. Drag the markers on around the shape to include more.
- **In a hole**, the end marker stands where the smallest diameter ends. Clearance behind it is included, but a room that is more than 6 mm larger in diameter is not. In **Groove** the markers go to the bottom of the hole.
- **Facing** goes on to the centre when the stock is solid, and stops at the hole when the stock has one. Without a limit it stops at the front face. Move the end marker, or type an **End Z**, to go deeper.
- **Past the centre line**: in facing, type a number on the end point to say how far past the centre the tool goes.
- **Past the end of the part** gives no alarm. A line in the middle of the shape that is made longer can cut into what is behind it, and then the operation turns red when a finished part is chosen.

## The side of the shape

**Side of the shape** decides where the nose of the tool runs. The large circles beside the shape show it, and a click on another circle changes it.

| Choice | Result |
|---|---|
| **Beside the shape** | The normal choice. The finished size is the shape. |
| **Nose centre on the shape** | The tool cuts one nose radius past the shape |
| **Inside the shape** | The tool cuts twice the nose radius past the shape |

You get a message when the shape is cut past.

On an open line, a click on the other side changes between outside and inside, and the processes change to a tool that fits. A model and a closed shape have only one side with air, so there you choose outside or inside in the process.

## The direction

**Direction** is **From the start of the shape** or **From the end of the shape**. The arrows at the start marker show the same. The insert must be able to cut that way. Otherwise material is left standing.

## What the toolpath shows

Toolpaths are drawn where the insert **touches the part**, so a finishing cut lies on the geometry. The NC code and the coordinates in the simulation are for the **measured point** of the tool. On arcs and slopes that is another place. Rough grooving is drawn for the measured point.
