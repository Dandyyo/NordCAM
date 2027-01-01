**Contour** follows the shape in one cut. Use it to finish after [Rough](Rough).

![The Contour process](images/contour-process.png)

## How to use it

1. Double-click an empty place in the process list, choose **Contour**, and then the finishing tool.
2. Choose the **Approach type**: outside, inside or front face.
3. Keep **Finish stock** at 0 for the finished size.
4. Select the same shape as the roughing, and look at the [markers](Markers-and-sides). The cut stops at the end marker.
5. Press **Do It**.

| Field | What it does |
|---|---|
| **Finish stock**, **Extra stock** | What is left for a later operation |
| **Side of the shape** | Beside the shape, or with the nose on or inside it. See [Markers and sides](Markers-and-sides#the-side-of-the-shape). |
| **Direction** | Which end it starts at |
| **Number of cuts** | See below |
| **Sharp corners**, **Size** | See [below](#sharp-corners) |
| **Break the chips** | The same as in [Rough](Rough#long-chips). Each time the insert lets go can leave a mark in the surface. |
| **Own entry**, **Own exit**, **Way in and out** | See [Way in and out](Way-in-and-out) |

You get a yellow sign when it takes much more than a finishing cut in some places, as where roughing did not reach behind a shoulder. It turns red when the cut is deeper than two thirds of the cutting edge. The limits are estimates.

A grooving tool can be used in **Contour** too. It then finishes a groove with two walls from both walls to the middle, when its own entry and exit are off.

## Several cuts

| Field in **Number of cuts** | What it does |
|---|---|
| **Cuts to the finished size** | How many cuts, from the outermost to the finished size |
| **Between the cuts** | How much there is between them, straight out from the surface. With 0.1 mm the last cut takes 0.2 mm on the diameter. |
| **Extra cuts at the finished size** | Makes the last cut again. It takes what is left because the tool or the part has bent. |
| **Stop to measure before the last cut** | See below |

The operation before must leave more than the cuts take together. If not, the first ones go through the air. Where there is no room for all of them, such as in a groove, there are fewer, and the operation says so.

### Stop to measure before the last cut

Use it when you must hit a tolerance.

1. Set **Cuts to the finished size** to 2 or more, and tick **Stop to measure before the last cut**.
2. Press **Do It**. You get two operations: the cuts before the last one, and the last cut.

On the machine, the tool goes home after the first operation, the spindle stops, and the program stops with M0. The program has comments with the diameters you should measure, and how much the last cut takes.

3. Measure. If the size is wrong, correct the offset of the tool.
4. Go on. The tool is called again after the stop, so the new offset is used.

- To make the stop optional (M1), change it in [Operation data](Processes-and-operations#operation-data) for the first operation.
- The tile shows the diameters too, when the mouse is over it.
- The diameters are those of straight cylinders longer than 1 mm. On the face, and on shapes with only tapers and arcs, the program only writes how much the last cut takes.
- A surface where there was nothing to cut before the stop is left out, and the operation gets a yellow sign.
- With several shapes there is one stop for all of them.

## Sharp corners

**Sharp corners** breaks the sharp corners of the shape without you drawing it. It is in **Contour** and in **Rough**.

| Choice | What you get |
|---|---|
| **As they are** | Nothing is changed |
| **Chamfer 45°** | **Size** is how much the chamfer takes along each side of the corner |
| **Radius** | **Size** is the radius |

Which corners are broken:

- Those that point out of the material, outside, in holes and on faces, between straight lines.
- The one at the front of the part, also when the start marker is on it. To keep it sharp, move the start marker a little in along the line, or type a **Start Z** behind it.
- In facing, the edges on the face. The one at the outside belongs to an outside contour.

Which stay as they are:

- Corners less sharp than 110°, such as on a chamfer that is already drawn
- Corners at an arc
- Where the shape goes down again behind the corner, such as at the back of a flange
- The corner where the end marker is
- In **Rough**: corners behind a higher part of the shape, such as in a groove. Use **Contour** for those.

The operation tells when there is no room for the chamfer, when the insert only gets to a part of the corner, or when the corner is too close to the start. The chamfer is 45° only when the corner is square.

The [comparison](Simulation#compare-with-the-finished-part) takes the broken corners as right when the operation leaves no finish stock. Grooving tools don't have the choice.

> [!IMPORTANT]
> The code for several cuts, the stop, broken corners and broken chips has not been tried on the machine. Dry-run it the first time.
