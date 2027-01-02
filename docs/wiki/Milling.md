Milling works on the Integrex, and on a 3-axis milling machine.

| Process | What it does |
|---|---|
| [Holes (mill)](Holes-with-the-milling-spindle) | Drills, centre drills, taps, reams, bores, and mills holes in a spiral |
| [Hole recipe](Hole-recipe) | Finds all the tools for the holes at once |
| [Contour (mill)](Contour-milling) | Follows a shape: walls, slots and chamfers |
| [Rough (mill)](Rough-milling) | Clears pockets, around a shape, flat faces, or a whole model |
| [Dynamic (mill)](Dynamic-milling) | Clears an area with thin cuts at full depth |
| [3D (mill)](3D-milling) | Finishes the surfaces of a model |
| [Thread (mill)](Thread-milling) | Mills threads in holes and around bosses |

> [!WARNING]
> The NC code for milling has not been tried on the machine. Check above all which way the C axis turns, cutter compensation (G41 and G42), and that the drilling cycles do what you expect.

## The way of working

1. Put a milling tool and a process in the process list.
2. Select what to mill: holes, faces, edges, connected geometry, or the whole model.
3. Check the depth. With a model it usually follows by itself.
4. Press **Do It**, and look at the simulation.

On a lathe, the tool comes from the front, from the side, or tilted. NordCAM finds it from what you select.

## In every milling process

| Tab | What it has |
|---|---|
| The first ones | The work itself: shape, depth, cuts and entry |
| **Rotation** | The same work at several angles, see below |
| **Speed and coolant** | Speed, feed, coolant and [tool check](Tool-check) |

### Speed and coolant

| Field | What it is |
|---|---|
| **Cutting speed**, **Spindle speed** | They follow each other |
| **Feed for each tooth**, **Feed** | They follow each other. For a drill it is the feed for each turn. |
| **Feed straight down** | When the tool goes straight down into the material |
| **Suggest for …**, **Keep…** | See [Cutting data](Cutting-data) |
| **Coolant** | One or more |
| **Tool check** | Measures the tool afterwards, to see if it broke. See [Tool check](Tool-check). |
| **Smooth the path, G61.1**, **Strategy (P)** | The control keeps the feed better through corners and many short lines. The number is a strategy that is set up in the control. The code comes after the approach, and G64 after the last cut. It is never written in turning. The name and the numbers follow the [machine definition](Machine-definition#smoothing), so another control shows its own code. |

### The same work at several places

**Rotation** repeats everything in the operation around the part.

| Field | What it is |
|---|---|
| **C axis** | **Locked during the cut**, or [turning](#milling-while-the-c-axis-turns) |
| **First place** | How far C is turned from where the shape or the hole was selected. 0 is right there. |
| **Number of places in all** | 1 does it only in the first place |
| **Evenly over a full turn**, **Degrees between them** | How far C turns from one place to the next. A number below 0 goes the other way. |
| **Turned around X**, **Turned around Y** | On a machine without a C axis: the point the places are turned around |

The picture shows the places as seen from the front, and the text has the angles the C axis goes to.

**Example, six flats or six holes:** select one of them, type 6 in **Number of places in all**, and tick **Evenly over a full turn**.

## Lock to a coordinate plane

**Coordinate plane** in every milling process decides where the tool comes from:

| Choice | The tool comes |
|---|---|
| **Automatic, from the selection** | Straight at the faces or the geometry you select |
| **A coordinate system by its name**, such as **Main XY** | Along the depth axis of that system. B and C are written behind the name. |
| **Own angle on the side (B90)** | From the side, at the C angle you type |
| **Own angle, tilted** | With the head tilted, at the B and C you type |

![A process locked to a coordinate plane](images/coordinate-plane.png)

**Example, the side of a flange from the front:** choose **Main XY** in **Rough (mill)** or **Dynamic (mill)**, click the face, and press **Do It**. Faces that stand on the plane are milled directly on the model, with the side of the tool. **Contour (mill)** follows the line at the foot of the face instead.

- The lock follows the coordinate system. If you turn it or rename it, the operations that are locked to it follow.
- **Several processes at once**: select them in the process list, right-click, and choose **Lock to coordinate plane**. Processes on the other spindle are left as they are.
- Geometry that does not lie in the plane is refused, and the message says why. Nothing is turned or moved without telling you.
- An operation turns red when its holes or its shape no longer lie in the plane.

**Holes (mill)** and **Thread (mill)** are locked the same way:

- **From the selection** takes only the holes that go along the plane.
- Places you type get the C angle of the plane. From the side you can also type the opposite angle. Other angles are refused. Use **Rotation** to repeat the holes.
- If you lock a process that has places in another plane, those places are left out, and the dialog says how many. They come back if you change back before you close it.

## Tilted planes

Slanted faces, pockets, contours, holes and threads are milled with the head tilted between the front and the side. The C axis is locked.

![Milling in a tilted plane](images/tilted-plane.png)

1. Select a slanted face or its edges on a model, or geometry in a tilted coordinate system. NordCAM finds B and C itself.
2. In **Holes (mill)** and **Thread (mill)**, press **From the selection**. It fills in the tilt, the places and the surface. By hand, choose **The tool comes: Tilted** and type **Tilt from the front (B)**.
3. Press **Do It**.

- The zero point stays where it is. X in the plane points outwards and back, Y to the side, and Z out along the tool.
- With **The shape lies: Automatic**, the depth is measured from the highest place of the stock over the shape.
- The tilt is between 0 and 90°. Faces and holes that look away from the front must be done from the other spindle.

In the program for the Mazak, the B angle stands with G68 and the same angle. On the second spindle it is 180° minus the tilt. From the home position, X, Y and Z move at the same time, because each move in the plane moves both X and Z on the machine.

> [!CAUTION]
> The simulation checks the tool and the holder against the stock and the chuck, but **not the milling head itself**. Tilted, the head is closer to the part. Look carefully at it in the dry run.

## Milling while the C axis turns

In **Contour (mill)**, **Rough (mill)** and **Dynamic (mill)**, **Rotation → C axis** is **Locked during the cut** or **Turns during the cut**. Locked is stiffer and gives straight walls, so choose that when Y reaches.

| | In the front (G12.1) | From the side (G7.1) |
|---|---|---|
| What moves | X and C together. Y stays on the centre line. | The shape is drawn flat, and rolled around the part. 10 mm across becomes 10 mm around the surface. |
| Use it for | Shapes larger than Y can reach | Slots, engraving and pockets that follow the circumference |
| Know this | Near the centre the C axis must turn very fast. You get a warning over 20 turns per minute. That limit is an estimate. | The walls point at the centre line. A slot only gets straight walls when the cutter is as wide as the slot. |

![A pocket that is milled while the C axis turns](images/c-axis-turning.png)

- **From a model**: select the floor of a pocket that follows the cylinder, or the edges of such a face. NordCAM unrolls them itself, and the C axis always turns for such shapes.
- **The radius** the shape is rolled around is where it lies: the coordinate system, the face on the model, or the surface of the stock when it is drawn through the centre line.
- A line can go several times around the part.
- The tip of the cutter is flat, so a little is left between the cuts in the floor of a pocket. A smaller stepover gives a rounder floor.
- The C axis cannot turn in the cut with a tilted head.

None of this has been tried on the machine. G12.1 is an option in the control. If the machine does not have it, the post can write short lines instead. See [the post reference](Post-reference#the-c-axis-turns-in-the-cut).

## Good to know

- **Stock that is higher than the surface**, such as when the front is not faced: the work starts up at the stock, and the operation says so. The extra height is shared between the cuts, and the depth is still measured from the surface. With **Own depths** the depths are kept, so the first cut is deeper. A higher wall beside the cut does not count.
- After milling, the simulation shows the workpiece as it really is, also when it is turned afterwards.
