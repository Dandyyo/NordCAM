**Solids** makes and changes models. A *solid* is a closed body. A *sheet* is a surface without thickness.

Most functions work on the selected models. When nothing is selected and only one model is shown, they use that one. Functions for shapes use the selected geometry, or everything in the current workgroup when nothing is selected.

![The Solids palette](images/solids-palette.png)

## Main palette

| Button | What it does |
|---|---|
| **Create solid** | Opens the palette with [new solids](#create-solid) |
| **Advanced** | Opens the palette that [changes solids](#advanced) |
| **Sheets** | Opens the palette with [surfaces](#sheets) |
| **Slice** | Divides the selected models by the plane of the coordinate system |
| **Swap** | Puts the models in the workspace in the bag, and takes out the ones that were there |
| **Replace** | The model selected last takes the place of the first, so part, stock and operations follow the new one |
| **Add** | Joins the selected models. The first one is kept. |
| **Subtract** | Cuts the other models out of the first one. Also trims sheets. |
| **Overlap** | Keeps only what the models have in common |
| **Separate** | Turns the loose pieces of a model into models of their own |
| **Move and turn** | Moves, turns or copies along and around H, V and D |

**Move and turn** uses the axes of the current coordinate system. Type how far to move and how many degrees to turn. With **Copies** at 0 the original is moved. With 3, you get three copies, each of them one step further.

## Create solid

| Function | How to use it |
|---|---|
| **Sphere** | A ball around a point. Type the radius. |
| **Box** | Centred on the spindle. Type X, Y, Z and the Z of the front face. |
| **Cylinder** | On the spindle axis. Type the diameter, the length and the Z of the front face. |
| **Extrude** | Gives closed shapes a depth. Shapes inside each other become holes. |
| **Revolve** | Turns closed shapes around the horizontal axis. Open shapes are closed to the axis. 360° is a whole turn. |
| **Loft** | Joins two or more closed shapes in different planes. |
| **Sweep** | Moves the first shape along the second one. Select the shape first, then the path. |
| **Solidify** | Makes a solid of a sheet that is closed all the way round. |

**Example: a turned part as a model.** Draw the outline in the lathe plane, connect it, and press **Revolve**. You can then mill on it, and use it as the finished part.

## Advanced

| Function | How to use it |
|---|---|
| **Offset** | Grows a model by a distance, or shrinks it with a minus |
| **Hollow** | Select the faces that should be open, and type the wall thickness |
| **Round edges** | Select edges on one model, and type the radius |
| **Chamfer edges** | Select edges on one model, and type the size |
| **Tilt faces** | Tilts the selected faces around the plane of the coordinate system |
| **Take apart** | Every face becomes a sheet of its own |
| **Repair** | Closes small gaps and corrects faults in imported models |
| **Align to spindle** | Puts the main turning axis on Z and the front face at Z0 |
| **Mirror** | Mirrors the model along X, Y or Z |

Choose **Edges** in the bar over the workspace to pick edges one by one.

## Sheets

| Function | How to use it |
|---|---|
| **Flat sheet** | A flat surface inside closed shapes |
| **Extruded sheet** | Gives a shape a depth, without closing it |
| **Revolved sheet** | Turns a shape around the horizontal axis, without closing it |
| **Loft sheet** | A surface between two or more shapes |
| **Patch** | Fills the space between edges that meet |
| **Swept sheet** | Moves the first shape along the second one |
| **Sheet from faces** | Copies the selected faces of a model |
| **Stitch** | Joins sheets along their common edges |
| **Extend** | Makes a sheet with one face larger on every side |

**Example: close a hole before milling.** Make a flat sheet or a cylinder over the hole, and use **Add** to fill it in a copy of the model. Mill on the copy.
