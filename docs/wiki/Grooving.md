The **Groove** process works outside, inside and on the front face. Choose the side under **Approach type**, and NordCAM takes a grooving tool that fits. How to set up the tool is in [Tools](Tools#grooving-tools).

> [!WARNING]
> Grooving has not been tried on the machine. Dry-run it first, and check that **Measured corner** is the corner you measured.

Select the groove on the model or in the drawing. When only the groove is drawn, the material beside it is left alone.

![The Groove process, with a picture of the plunges and their measures](images/groove-process.png)

## Roughing

| Way | Use |
|---|---|
| **Plunge from one side** | Simple grooves |
| **Plunge from the middle** | Works outwards to both walls |
| **Every other plunge, then the ribs** | Full width first, then the ribs that are left |
| **Plunge layer by layer** | Shares the depth into layers |
| **Plunge and turn sideways** | Plunges, then turns along each layer |
| **Dynamic: open the middle, corners last** | Deep and wide grooves, see below |
| **None, only finish** | Another tool has done the roughing |

The first three can break chips with a short retract or by going all the way out. **Feed into solid material** is a feed of its own for the plunges that cut with the full width.

On the face, the cut starts at the largest diameter. **Start at** turns the direction.

## Finishing

- **From both walls to the middle**
- **All in one cut**
- **One corner first, then the rest**

**Left for the finish pass** also applies when the finishing is a separate operation. Set it to 0 to leave nothing. **Contour** with a grooving tool finishes a groove with two walls in the same way, when its own entry and exit are off.

**Own entry** and **Own exit** make the finish cut start and end on an arc. See [Entry and exit](Turning#entry-and-exit), and [Way in and out](Turning#way-in-and-out) for how the tool gets to the groove.

## Dynamic grooving

The groove is cut in two parts, and no cut is thicker than a layer, also not in the corners:

1. **The middle is opened.** The insert goes back and forth in thin layers. It rolls down from one wall and up at the other one on an arc, and stops before it touches them. A layer starts and ends with a thin chip.
2. **The walls and the corners come last, one side at a time.** Each wall is cut from the top and down in one cut. The corner below it is then cut with smaller and smaller arcs until it is sharp. These cuts only go down the wall and out along the bottom, so the force goes into the tool.

Use a full radius insert that is made for side loads.

![Dynamic grooving](images/dynamic-grooving.png)

| Setting | Start value |
|---|---|
| **Depth of each layer** | 15 % of the width of the insert. This is the thickest cut everywhere. You get a message when it is more than the nose radius. |
| **Radius into and out of the cut** | 1.25 times the width of the insert. It is made smaller where the groove is narrow. The corners start from the same radius. |
| **Faster feed for thin chips** | Raises the feed until the chip is as thick as the number in **Feed**, up to three times. It follows how much of the edge cuts, so arcs and corners get a feed of their own. |
| **Feed on the arc into the cut** | 100 %. Lower it when the insert should start each layer more gently. |
| **Cut both ways** | Off cuts every layer in the same direction, with a rapid move back for each of them |

- Shoulders and slanted walls are part of the same groove. When a groove divides, each part is opened by itself, and the corners still come last.
- A side without a wall is cut straight in and out.
- When another tool has opened the middle, one side is finished before the other.
- A part of the groove that is hardly wider than the insert is plunged.

The start values are general figures from insert manufacturers. They have not been tried on the machine, so start carefully.

## Limits

Undercuts in grooves are not supported. Sloped walls get small steps from layer by layer and sideways turning, and the finish pass removes them.
