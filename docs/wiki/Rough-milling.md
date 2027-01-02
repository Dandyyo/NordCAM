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
| **Way of the tool** | **Rings, from the middle and out**, **Rings, from the wall and in**, **Rows, back and forth**, **Rows, one way**, **Rings in one spiral** or **Straight down, side by side** |
| **Angle of the rows** | 0 is along X |
| **Milling direction** | Climb or conventional. **Rows, one way** keeps it all the way. |
| **Stepover** | How far it is from one ring or row to the next |
| **Past the open sides** | How far the edge of the tool goes past an [open side](#open-sides) |
| **Clearance** | Where rapid changes to feed |

**Rings in one spiral** goes from ring to ring without a step between them. With an island, an open side or a narrow place it is cut in rings, and the operation says so.

**Straight down, side by side** is plunge milling: the area is taken as holes beside each other. It is for deep places and long tools, because the force goes along the tool. The edges have to cut at the bottom. A tool that does not cut over its centre needs a hole or an open side to start from. It needs a shape, and does not work directly on a model.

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

**Mill what is left with a smaller tool**, in the menu of an operation, makes the next process for you. It takes the largest milling tool that is enough smaller, and fills in what the larger one left. Look at it, and press **Do It**.

## Corners and feed

Everything on this tab is off from the start.

| Field | What it is |
|---|---|
| **In a full cut** | A part of the feed, where the whole width of the tool is in the cut, as in the first cut in the middle |
| **In corners** | A part of the feed, where a corner puts more of the tool in the cut than a straight line does |
| **Radius in the corners** | Rounds the corners in the rings, and the turns from row to row. The cut along the wall keeps its corners. |
| **Roll into the rows from outside** | Rows that start outside the work come in on an arc, so that the chip is thin when an edge leaves the work. Only where nothing stands around the area. |
| **Keep the holder clear of the work** | Where the holder would hit what stands beside, the tool stays away from the walls. What is left there has to be taken with a longer tool, and the operation says so. |
| **Higher start for the first cut** | The first cut starts to feed this much higher up, for uneven stock |
| **Speed in the spiral** | Another speed of the spindle in the spiral down. **Wait after it** gives the spindle time to reach its usual speed at the bottom. |
| **On the steps up**, **Lowest step** | Directly on a model: more feed on the thin steps on the way up, and the steps that are too low to be worth it |

**In the cut** shows the angle of the tool in the material, the thickest chip, what is removed in a minute, and the power. The power is an estimate from the material.

With a high feed cutter, **High feed** shows how thick the chip really is, how deep the tool can cut, and which feed fits. **Use this depth and feed** fills them in.

## Rough or Dynamic

- **Rough** is for wide cuts that are not deep: face mills, shoulder mills and high feed cutters, with 50 to 75 % of the diameter to the side.
- **[Dynamic](Dynamic-milling)** is for solid end mills with long edges: as deep as the edges reach, and 5 to 15 % of the diameter to the side.

## Warnings

NordCAM tells when the tool is too large for a part of the area, and when the stepover is so wide that ridges are left.
