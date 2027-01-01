**Holes** drills along the centre line while the workpiece turns. Holes in other places are made with [Holes (mill)](Holes-with-the-milling-spindle).

![The Holes process](images/drill-process.png)

## How to use it

1. Double-click an empty place in the process list, choose **Holes**, and then a drill or a centre drill.
2. Type the depth, or select a face and press **Use the selection in the model**.
3. Press **Do It**. You do not have to select a shape.

| Field | What it is |
|---|---|
| **Depth, full diameter** | Measured to where the drill has its full diameter. The point goes deeper, and the line below tells how deep. |
| **Start Z** | Where the depth is measured from. Unticked, it is the front of the stock as it is then. |
| **Clearance** | How far in front of the stock the drill goes from rapid to feed |
| **Peck (0 = none)** | How deep each peck goes |
| **Between the pecks** | **All the way out** gets rid of the chips in a deep hole. **Short retract** only breaks the chip, and is faster. |
| **Retract** | How far it goes back with the short retract |
| **The feed starts** | See [below](#a-drill-in-a-hole-that-is-drilled-already) |

The pecks are written out one by one in the program.

## Centre drill

Choose a [centre drill](Turning-tools#centre-drills). Then type one of these, and the other one is worked out:

- **Depth to the tip**
- **Diameter at the front**: the diameter of the centre hole at the face

You get a message when the drill goes deeper than its cone. The speed and the feed that are suggested are estimates.

## A drill in a hole that is drilled already

When another drill has been in the hole, the drill does not have to feed all the way from the surface. **The feed starts** decides where it goes from rapid to feed:

| Choice | Where the feed starts |
|---|---|
| **At the surface** | The usual one |
| **Where the hole ends** | Found from the operations before this one, also when the drills have different points. It follows when you change them. |
| **At a depth** | The **Start depth** you type, to the tip, from the same surface as the depth. The operation turns red when the hole is too shallow or too narrow. |

The rapid stops the **Clearance** before that depth.

- Without a hole there, the drill starts at the surface, and the operation says so.
- Only holes from turning operations count here. A hole made on the centre line with the milling spindle is not seen.
- On a large part, a thin drill is too small to be followed in the simulation, and the operation says so.
- With pecks that go all the way out, the drill still leaves the hole for every peck.
- Centre drills do not have the choice.

> [!IMPORTANT]
> The code with the start down in the hole has not been tried on the machine. Dry-run it the first time.

## Boring after the drill

The drill leaves a cone at the bottom. A boring bar that follows a hole with a bottom takes the cone too, and its back can meet the cone on the other side. NordCAM then says that the holder hits the workpiece. Take the cone first with a flat drill or an end mill, or stop in front of it with **End Z**.

Drilling into the finished part is found when the finished part is a [model](Collision-and-other-checks#milling-and-drilling-into-the-finished-part). When it is drawn, check the diameter and the depth yourself.
