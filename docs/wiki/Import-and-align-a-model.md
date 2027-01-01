With a model you can turn and mill directly on it. You do not have to draw anything.

## Import

1. Press **Ctrl+I**, or choose **File → Import model…**.
2. Choose a STEP (`.step`, `.stp`), STL (`.stl`), IGES (`.igs`, `.iges`) or BREP (`.brep`) file.

**Use STEP when you can.** It has real cylinders and faces, so NordCAM can tell the holes, the diameters and the planes apart. An STL file is only triangles. It can have at most 60000 of them, and its round holes have flats, which can give [false warnings](Collision-and-other-checks#milling-and-drilling-into-the-finished-part).

When a model has small gaps or faults, use **Solids → Advanced → Repair**.

## Align it with the spindle

NordCAM wants the finished front face at **Z0**, the part in negative Z, and the centre line along Z.

1. Open **Solids**, and press **Advanced**.
2. Press **Align to spindle**. It puts the main turning axis on Z, and the front face at Z0.
3. Look at the part. Is the wrong end at the front? Press **Move and turn** in **Solids**, type 180 in **Turn around V** with the lathe plane ZX as the current coordinate system, and press **Align to spindle** once more.

The main turning axis is the one with the most turned surface around it. A model without round surfaces cannot be aligned this way. Move it with **Move and turn**.

On a milling machine, the top or the underside of the part should be at Z0. See [Stock](Document-and-stock#rectangular-stock).

## Use it as the finished part and the stock

Right-click the model and choose what it is:

| Choice | What it does |
|---|---|
| **Use as finished part** | NordCAM then checks that no tool cuts into it, and can [compare](Simulation#compare-with-the-finished-part) the result with it. Its front must be at Z0. |
| **Use as stock** | The model is what you start with, such as a casting, a forging or a part from an earlier setup. |
| **Copy to the other spindle** | Makes a copy that lies the same way in the other spindle. |
| **Turned outline to geometry** | Draws the outline that the model covers when it spins. |
| **Selection to geometry** | Draws the selected edges and faces. |
| **Put in the bag** | Puts the model away, see below. |
| **Export model…** | Saves it as STEP, STL or BREP. |
| **Properties…** | Name, material, colour, comment and measures. |

- Turning on a model makes it the finished part by itself, unless you have chosen one already.
- To get the cylinder from the document back as the stock, choose **Machining → Use the cylinder in document control as stock**.
- The simulated workpiece can become a model too, with [Make model](Simulation#make-a-model-of-the-stock). Use it as the stock in the next setup.

## Body bag

**Body bag** holds models that you have put away, with a picture of each of them. Nothing in the bag is shown or machined.

- **Put one in**: right-click the model and choose **Put in the bag**. Or choose **Models** in the bar over the workspace, and double-click the model.
- **Take one out**: double-click it in the bag.
- **F2** gives it another name. A right-click has **Rename…**, **Properties…** and **Delete**.

## Properties of a model

**Properties…** in the right-click menu shows what the model is, and lets you change its name, material, colour and comment.

It shows the length in Z, the size in X and Y, the largest turned diameter, where it goes from and to in Z, the volume, the weight, the surface, the centre of gravity, how many faces and edges it has, which spindle it is at, and what it is used for. The weight follows the material.

## When the drawing changes

1. Import the new model, and align it.
2. Select the **old** model first, and then the new one with Ctrl. Choose **Models** in the bar over the workspace to click whole models.
3. Press **Solids → Replace**.

The new model takes the place of the old one, so the finished part, the stock and the operations follow it. Operations where the selected faces have changed get a sign. See [When the model is changed](Processes-and-operations#when-the-model-or-the-shape-is-changed).
