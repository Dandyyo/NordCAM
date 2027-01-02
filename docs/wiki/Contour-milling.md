**Contour (mill)** follows a shape: outside, inside, or with the centre on the line. Use it for walls, slots, engraving and chamfers.

![The Contour (mill) process](images/contour-milling-process.png)

## How to use it

1. Put a milling tool and **Contour (mill)** in the process list.
2. Select the shape: connected geometry, or faces and edges on a model.
3. The markers set the start, the end and the side, as in [turning](Markers-and-sides#move-the-markers). Click the arrow to change between climb and conventional milling.
4. Choose the depth, and press **Do It**.

On a closed shape, the start and the end are in the same place. Drag the black marker back along the shape to mill only a part of it.

## On the floor of a pocket

Select the floor of a pocket, or the line at the foot of a wall on a model, and press **Do It** in a new process:

- The contour goes on the free side of the wall, from the surface of the stock down to the foot of the wall.
- The walls around the floor are milled inside, and islands on it outside. Each gets its own operation.
- Holes in the floor, and shapes the tool is too large for, are left out. The status bar tells how many. Use a [hole](Holes-with-the-milling-spindle) or a smaller tool for them.

On an open face, such as the top of a part, the side and the depth in the dialog count. **The shape lies** is only changed when it is **On the surface**. An operation you open again keeps what it has.

## Shape and depth

| Field | What it is |
|---|---|
| **Side of the shape** | **Outside, or right of an open line**, **On the line**, or **Inside, or left of an open line** |
| **Milling direction** | **Climb milling** or **Conventional milling** |
| **The shape lies** | **Automatic**, **On the surface**, **At the bottom of the cut**, or **Somewhere else**. Automatic takes a face or an edge on a model as the bottom, and starts at the surface of the stock. Geometry lies on the surface. |
| **Depth** | From the surface |
| **Depth of each cut, at most** | The depth is shared evenly in cuts no larger than this |
| **Depth of the last cut** | 0 makes it as deep as the others |
| **Own depths** | Type every depth yourself, such as `5; 9; 12`. The last one is the bottom. With a minus sign they are above the surface. |
| **Start above the surface** | Starts the first cut higher up. Use it when the stock is higher than the surface, or when a ramp should begin in the air. |
| **Left at the bottom** | What is left for a later operation |
| **Down in a spiral all the way round** | Goes down all the way around a closed shape, and once more at the bottom |

## Wall and entry

| Field | What it is |
|---|---|
| **Cuts sideways**, **Distance between them** | Takes the wall in several rounds |
| **Left on the wall** | What is left for a later operation |
| **Null cuts** | Extra rounds at the finished measure, without a new infeed |
| **Past the start** | How far the tool goes past the start of a closed shape, so that there is no mark |
| **Outside corners** | **Rolls around them**, or **Runs out to a point** |
| **Slower in hollow radii** | So that the feed at the edge stays the same |
| **Radius compensation, G41 or G42** | The program then has the edge or the centre, as [chosen for the whole part](Document-and-stock#machining-preferences) |
| **Own entry**, **Own exit** | Radius, angle and line. Unticked, they are made as large as there is room for. |
| **Down along the shape, not straight down**, **Ramp angle** | Ramps down. You get a yellow text when it is steeper than the tool can take. |
| **Clearance** | Where rapid changes to feed |

- When the tool goes down in the same place several times, it goes with rapid to 0.5 mm above where it has been, and feeds from there.
- With several depths, the ramp goes on where the last depth ended.
- With radius compensation, the entry must be made at every depth. The tool then mills its way to the next entry before it goes deeper.
- A tool that does not cut over the centre needs a ramp, a spiral or a place to go down.

## Order and finishing

Everything here is off in a new process.

| Field | What it is |
|---|---|
| **Finishing cut of its own** | The other cuts leave a little on the wall, and the finishing cut takes it with its own feed. **It is made** once at the full depth, or at every depth. |
| **First** | **All the cuts sideways at each depth**, or **All the depths at each cut sideways** |
| **Cut both ways along an open shape** | Every other cut goes back along the shape, so there are fewer moves in the air. Half of the cuts are then conventional milling. Not with G41 or G42. |
| **Longer at the start**, **Longer at the end** | Makes an open shape longer, straight on |
| **Only what a larger tool left** | Mills only the corners and the narrow places that a larger tool did not reach. Type its diameter, and what it left on the wall. |
| **Thickness of the wall** | For a thin wall: the selected line is one side of it, and the other side is this far away. Both sides are cut at each depth before the next one, so the wall is held as long as possible. |
| **The wall leans** | The number of degrees the wall leans out at the bottom. Every depth is a step, and the dialog tells how wide the steps are. It needs an end mill, a bull nose or a ball. |

These are on the **Wall and entry** tab:

- **Goes past them and round in the air**, for outside corners: the tool goes straight on past the corner, makes a loop, and comes in along the next side. The corner stays sharp. Where there is no room for the loop, it rolls.
- **Feed on the way in** and **Feed on the way out**. 0 is the same feed as in the cut.
- **Left on the wall** can be below 0. Then it cuts that much past the shape, such as -0.02, as when a correction is set in the operation.

With a finishing cut at the full depth, the edge of the tool has to reach all the way down. NordCAM tells when the tool touches the wall over more than three times its diameter, because it bends easily there.

## Chamfer an edge

1. Put a **chamfer mill** and **Contour (mill)** in the process list.
2. Select the edge.
3. Type **Width of the chamfer**, and **Tip below the chamfer**: how far the tip goes under it, so that the tip does not cut.

The depth and the distance are worked out, and the picture shows the edge of the tool against the corner. With a width of 0, the tool follows the shape without making a chamfer.

## What is checked

NordCAM warns when the tool is too large for an inside radius, when the entry or the exit goes into the shape, and when the shank or the holder hits the stock.
