**Groove** roughs and finishes grooves outside, inside and in the front face, with a [grooving tool](Turning-tools#grooving-tools).

![The Groove process](images/groove-process.png)

> [!WARNING]
> Grooving has not been tried on the machine. Dry-run it first, and check that **Measured corner** in the tool is the corner you measured.

## How to use it

1. Double-click an empty place in the process list, choose **Groove**, and then a grooving tool.
2. Choose the side under **Approach type**. NordCAM takes a grooving tool that fits.
3. Choose the **Strategy** for the roughing, and the **Way** for the finishing.
4. Select the groove on the model or in the drawing. When only the groove is drawn, the material beside it is left alone.
5. Press **Do It**.

## Roughing

| Strategy | Use |
|---|---|
| **Plunge from one side** | Simple grooves |
| **Plunge from the middle** | Works outwards to both walls |
| **Every other plunge, then the ribs** | Full width first, then the ribs that are left |
| **Plunge layer by layer** | Shares the depth into layers |
| **Plunge and turn sideways** | Plunges, and then turns along each layer |
| **Dynamic: open the middle, corners last** | Deep and wide grooves, see [below](#dynamic-grooving) |
| **None, only finish** | Another tool has done the roughing |

| Field | What it does |
|---|---|
| **Start at** | Which side it starts on. On the face it starts at the largest diameter. |
| **Between the plunges** | How far the insert moves sideways. **From the insert** is 80 % of its width, and less when the corners have a large radius. |
| **Depth of each layer** | For the strategies with layers |
| **Cut both ways** | Off cuts every layer the same way, with a rapid move back |
| **Peck** | How deep each peck goes. 0 goes to the bottom in one. |
| **Between the pecks** | **Short retract** only breaks the chip. **All the way out** gets rid of it. |
| **Retract** | How far it goes back with the short retract |
| **Only for cuts into solid material** | Pecks only where the full width cuts |
| **Feed into solid material** | The feed for the plunges that cut with the full width, in percent of the feed |

## Finishing

| Way | What it does |
|---|---|
| **From both walls to the middle** | Down one wall and to the middle, then the other |
| **All in one cut** | Down, along the bottom, and up |
| **One corner first, then the rest** | The far corner first |
| **None** | Another tool does the finishing |

**Left for the finish pass** is what the roughing leaves on the walls and the bottom. It is left also when the finishing is an operation of its own, so set it to 0 to leave nothing. Where there is no room for the insert with the stock that should be left, the groove is plunged to the finished size.

**None, only finish** follows the shape between the markers, also where an earlier operation has taken everything.

**Own entry** and **Own exit** make the finish cut start and end on an arc. In a groove that is finished from both walls, each wall gets them. See [Way in and out](Way-in-and-out).

## Dynamic grooving

No cut is thicker than a layer, also not in the corners. Use an insert with full radius that is made for side loads.

![Dynamic grooving](images/dynamic-grooving.png)

1. **The middle is opened.** The insert goes back and forth in thin layers. It rolls down from one wall and up at the other on an arc, and stops before it touches them.
2. **The walls and the corners come last, one side at a time.** Each wall is cut from the top and down in one cut. The corner below it is then cut with smaller and smaller arcs until it is sharp. These cuts only go down the wall and out along the bottom, so the force goes into the tool.

| Field | Start value |
|---|---|
| **Depth of each layer** | 15 % of the width of the insert. It is the thickest cut everywhere. You get a message when it is more than the nose radius. |
| **Radius into and out of the cut** | 1.25 times the width. It is made smaller where the groove is narrow. |
| **Faster feed for thin chips** | Raises the feed until the chip is as thick as the number in **Feed**, up to three times. Arcs and corners get a feed of their own. |
| **Feed on the arc into the cut** | 100 %. Lower it when the insert should start each layer more gently. |

- Shoulders and slanted walls are part of the same groove. When a groove divides, each part is opened by itself, and the corners still come last.
- A side without a wall is cut straight in and out.
- When another tool has opened the middle, one side is finished before the other.
- A part of the groove that is hardly wider than the insert is plunged.

The start values are general figures from makers of inserts. They have not been tried on the machine, so start carefully.

## Limits

- Undercuts in grooves are not supported.
- On slanted walls, **Plunge layer by layer** and **Plunge and turn sideways** leave small steps. The finish pass takes them.
