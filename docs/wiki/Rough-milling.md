**Rough (mill)** clears an area: a pocket with islands, the material around a shape, a flat face, or [a whole model](Clear-a-model).

![The Rough (mill) process](images/rough-milling-process.png)

## How to use it

1. Put a milling tool and **Rough (mill)** in the process list.
2. Select closed shapes: connected geometry, or faces and edges on a model. A shape inside another is an island. For facing, you can select nothing, and the whole stock is taken.
3. Choose the **Area**, the depth, the stepover and the way down.
4. Press **Do It**.

Double-click the floor of a pocket to take it with its walls. Holes in a face that is milled are not islands.

## Area and depth

| Area | What is cleared |
|---|---|
| **Inside the shape** | A pocket |
| **Around the shape, out to the stock** | The material around a boss |
| **Flat over the shape or the whole stock** | Facing |
| **Directly on the model** | See [Clear a model](Clear-a-model) |

The depth fields, such as **The shape lies**, **Depth of each cut, at most** and **Own depths**, are the same as in [Contour milling](Contour-milling#shape-and-depth). **Left at the bottom** and **Left on the wall** is what the next tool takes.

## Cuts and entry

| Field | What it is |
|---|---|
| **Way of the tool** | **Rings, from the middle and out**, **Rings, from the wall and in**, **Rows, back and forth** or **Rows, one way** |
| **Angle of the rows** | 0 is along X |
| **Milling direction** | Climb or conventional. **Rows, one way** keeps it all the way. |
| **Stepover** | How far it is from one ring or row to the next |
| **Past the open sides** | How far the edge of the tool goes past an [open side](#open-sides) |
| **Clearance** | Where rapid changes to feed |

### The way down

**Down into the material** decides how the tool gets to the depth:

| Choice | What it does |
|---|---|
| **Automatic** | From an open side when there is one, then in a spiral where there is room, and else with a ramp |
| **Spiral** | In a helix. **Spiral diameter** is the circle that the centre follows. |
| **Ramp along the cut** | With the **Ramp angle** |
| **Straight down** | Only for a tool that cuts over the centre |
| **In a hole that is there** | At **Hole at X** and **Hole at Y**. Select the hole, and press **From the selection**. It then tells if the tool goes down in it. |

With several rooms, the hole only counts for the room it is in. The tool goes down in a spiral in the others.

### Entry and exit along the wall

Tick **Entry and exit along the wall** when this operation also finishes the wall. The last cut then starts and ends on an arc that touches it, at every depth.

- The arcs are made smaller where there is no room, and the operation says so.
- Choose **Rings, from the middle and out**, because the wall then comes last.
- For G41 and G42, use [Contour milling](Contour-milling).

## Open sides

An **open side** has no wall. The tool goes past it, and goes down there when it can.

- **In geometry**: right-click a line and choose **Air**. The tool stays inside all the other sides, which are **Wall**. The properties of the line have the same choice.
- **On a model**: the sides where nothing stands beside the face are open.
- **Sides at the edge of the stock are open** opens those too. The edge is the stock in the document, not what earlier operations have left.

## What a larger tool left

**Rest milling** has two ways:

| Choice | What is milled |
|---|---|
| **Only what a larger tool left** | The corners and the narrow places that tool did not reach. Type **Diameter of that tool**, and what **It left on the wall**. |
| **Only where stock is left** | What really stands there after the operations before, from the simulation. **More than** is how much must stand there. |

On walls the simulation cannot see less than about 0.3 mm on a small workpiece, and over 1 mm on a very large one. What is thinner than that is left there.

## Warnings

NordCAM tells when the tool is too large for a part of the area, and when the stepover is so wide that ridges are left.
