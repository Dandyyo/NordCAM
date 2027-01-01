With **Directly on the model**, NordCAM roughs the whole model without any drawing. It finds where the tool can be at every height, and what still stands of the stock there.

![Roughing directly on a model](images/clear-model.png)

## How to use it

1. Put an end mill, and **Rough (mill)** or **Dynamic (mill)**, in the process list.
2. Choose **Area: Directly on the model**.
3. Select the model with three clicks, or only some of its faces.
4. Press **Do It**.

## What the tool does

1. **Deep first.** It goes as deep as **Depth of each cut, at most** allows, but never deeper than its edges are long.
2. **Then up again**, to every level place between the deep cuts, and in **steps where the faces lean**.
3. **One place at a time.** A pocket is finished at all its heights before the tool moves to the next one.

## Settings

| Field | What it is |
|---|---|
| **Steps where the faces lean** | The height of the steps. A smaller height leaves less for the next tool. 0 makes no steps. |
| **Heights** | **All of them**, or **Between these** |
| **The tool stays** | Where the tool may be, when a border is selected: **Inside the shape**, **With the centre on the shape**, or **Past the shape by its radius** |
| **Left at the bottom**, **Left on the wall** | For the finishing |
| **More than** | How much must stand there before it is worth milling |
| **Coordinate plane** | Automatic finds the direction that sees the most. You can also [lock it](Milling#lock-to-a-coordinate-plane). |

- **Only a part of the model**: select some of the faces. The tool stays clear of the rest of the model too.
- **Border**: select closed geometry, or edges on the model, together with the model.
- **After a larger tool**: nothing to set. Only what still stands is milled, so put a smaller tool after a larger one with the same choices.

## Good to know

- The stock is what the operations before have left. Press **Redo** when you have changed them.
- Thin layers on walls cannot be seen in the simulation. See [Rough milling](Rough-milling#what-a-larger-tool-left).
- The C axis must be locked.
- The holder is checked against the stock in the simulation, but not against the finished part.
