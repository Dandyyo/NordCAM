**3D (mill)** follows the surfaces of a model with a ball mill, a corner radius mill, or another tool that cuts with its end. It is for finishing, so [rough](Clear-a-model) first.

![3D milling on a model](images/3d-milling.png)

## How to use it

1. Put a ball mill or a corner radius mill, and **3D (mill)**, in the process list.
2. Click the faces to mill, or click three times to take the whole model. With nothing selected, NordCAM takes the finished part, or the only model there is.
3. Choose the **Method**, and type **Height of the ridges**.
4. Press **Do It**.

The tool rests on the whole model everywhere, also when only some faces are selected. It therefore does not cut into the rest. It stops where the selected faces end.

## Surfaces

| Field | What it is |
|---|---|
| **Method** | **Levels where it is steep, a pattern on the rest**, **A pattern over everything**, or **Levels everywhere** |
| **Pattern** | **Rings, from the middle and out**, **Rings, from the outside and in**, **Rows, back and forth**, or **Rows, one way** |
| **Angle of the rows** | 0 is along X |
| **Milling direction** | Climb or conventional |
| **Stepover** | From one line to the next |
| **Height between the levels** | How far down it is from one level to the next on the steep places |
| **Height of the ridges** | Sets both of the distances above from the radius of the tool. On a slope of 45° the ridges are up to twice as high. |
| **Steep from** | Degrees from level. What leans more is milled in levels. |
| **Over each other** | How far the levels and the pattern go in over each other, so that there is no mark between them |
| **Left on the surfaces** | For a later operation |

## Limits and entry

| Field | What it is |
|---|---|
| **Heights** | All of them, or between **The highest one** and **Depth** |
| **Leans from**, **Leans to** | Only surfaces between these angles, such as 0 to 5° for what is level |
| **The tool stays** | With a border: closed geometry, or edges on the model, selected together with the model. The tool stays inside, has its centre on the shape, or goes past it by its radius. A shape inside another is left out. |
| **Only where stock is left**, **More than** | Only where the stock stands higher than this over the surface after the operations before. A small tool then goes only where a larger one did not reach. |
| **Entry and exit** | Arcs that touch the surface. They are made smaller where there is no room. |
| **Between the cuts** | **Clearance** and **Feed between cuts** |

Cuts that only go in the air are left out.

## Good to know

- NordCAM warns when the stock stands more than half the radius of the tool over the surface.
- A sharp corner on the tool leaves steps where the surface leans. A ball or a corner radius makes it smoother.
- B and C stand still while the tool cuts, so faces that lean in under themselves are not milled.
- **Coordinate plane**: automatic finds the direction that sees the most of the selected faces. You can [lock it to a plane](Milling#lock-to-a-coordinate-plane).
- The toolpath has short lines, and is within 0.01 mm of the triangles that the model is divided into. **Tolerance for curves from models** in the [document](Document-and-stock#machining-preferences) decides how close the triangles are to the model.
- The holder is checked against the stock in the simulation, but not against the finished part. Simulate, and look at the holder in deep places.
- If the model gets another number of faces, NordCAM asks you to select them again.
