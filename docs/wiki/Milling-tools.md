Press **Milling** at the top of the [tool window](Turning-tools#make-a-tool), and choose the form. Milling tools are used in the [milling processes](Milling), not in the turning processes. On a milling machine, only milling tools and drills are shown.

![A milling tool](images/milling-tool.png)

## Forms

| Button | Tool | Used for |
|---|---|---|
| **Flat** | End mill | Contours, pockets, slots |
| **Corner R** | Corner radius mill | Roughing, flat bottoms with a radius, 3D |
| **Ball** | Ball mill | 3D surfaces |
| **Shoulder** | Shoulder mill | Roughing and square shoulders |
| **Face** | Face mill | Large flat faces |
| **High feed** | High feed mill | Roughing with thin layers and high feed |
| **Chamfer** | Chamfer mill | Chamfers on edges and holes |
| **Lollipop** | Lollipop | Under edges |
| **Thread, 1** | Thread mill, one tooth | Threads of many pitches |
| **Thread, n** | Thread mill, several teeth | Threads of one pitch, in one round |
| **T-slot** | Disc and T-slot mill | Side grooves and T-slots |
| **Dovetail** | Dovetail mill | Dovetail slots |
| **Rounding** | Corner rounding mill | A radius on an edge |
| **Tapered** | Tapered mill | Walls with draft |
| **Tap** | Tap | Threads in holes |
| **Reamer** | Reamer | Exact holes |
| **Boring** | Boring head | Exact holes, and large ones |
| **Own** | Own profile | Any form you draw or type |

An NC spot drill is made as an ordinary **Drill** with the right point angle.

## Measures

When you change the diameter, the cutting length, the shank, the neck and the number of teeth follow it, until you have typed them yourself. They are ordinary values, so check them against your tool.

| Field | What it is |
|---|---|
| **Diameter** | The cutting diameter. For taps and thread mills it is the thread or the tip. |
| **Corner radius** | The radius at the bottom corner |
| **Radius to program** | High feed mills only. The tool is drawn with this radius, not with the real form of the insert. It is in the catalogue. |
| **Angle** | Chamfer, dovetail and tapered mills |
| **Cutting length** | How long the edges are |
| **Neck diameter and length** | The thinner part behind the edges |
| **Shank diameter** | The shank is checked against the walls |
| **Reach out of the holder** | NordCAM tells when it must be [longer, or can be shorter](Collision-and-other-checks#how-far-the-tool-must-reach-out) |
| **Number of teeth** | The feed follows it |
| **Largest ramp angle** | How steeply the tool can go down, from its maker |
| **Cuts over the centre** | Only such a tool can go straight down into solid material |
| **Smallest helical hole** | The smallest hole it can make by going down in a helix, from its maker |

## Thread mills and taps

| Field | What it is |
|---|---|
| **Thread form** | The form of the thread. The tooth is worked out from it. |
| **Made for** | **Inside thread** or **Outside thread**. The teeth of a full profile are made for one of them. |
| **Smallest pitch**, **Largest pitch** | With one tooth |
| **Pitch**, **Teeth along the axis** | With several teeth |

For a tap, the text below the fields says which hole to drill first.

## Your own profile

1. Choose **Own**.
2. Type the points in the table, from the tip and up: the distance **From the tip**, and the **Diameter** there. **Add** and **Remove** change the rows.

Or take it from a drawing: draw half of the tool with the axis along H, the radius along V and the tip to the left. Select the shape, and press **From the drawing**.

## Speed and feed

Type **Cutting speed** and **Feed per tooth**. The spindle speed and the feed per minute are shown below, and the speed stops at the limit of the milling spindle in the machine definition.

**Typical for …** fills in cautious values for coated carbide in the material of the document. They are estimates, so use the table of the maker when you have it.

These numbers are for all the materials that have no row of their own in [Cutting data](Cutting-data).

The rest of the fields are the same [for all tools](Turning-tools#for-all-tools), and so is [the holder](Turning-tools#the-holder).
