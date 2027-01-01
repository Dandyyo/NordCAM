**Cut off** parts the workpiece off with a grooving tool.

![The Cut off process](images/cut-off-process.png)

## How to use it

1. Double-click an empty place in the process list, choose **Cut off**, and then an outside grooving tool.
2. Tick **Finished face Z**, and type the back face of the part. Or select that face on the model, and press **Use the selection in the model**. The insert cuts **behind** it, so its width comes off the rest of the bar.
3. Check **End diameter**. 0 is the centre line, and a number below 0 goes past it.
4. Press **Do It**. You do not have to select a shape.

| Field | What it is |
|---|---|
| **Clearance** | How far outside the stock the cut starts, in radius |
| **Peck (0 = none)** | How far in each peck goes, in radius. Between them the insert goes back 0.2 mm to break the chip. |
| **Largest spindle speed** | Counts all the way in. Choose what the jaws and the bar can take. |

The stock must be long enough: part length, the width of the insert, and the grip. See [Stock](Document-and-stock#stock).

## Before the part comes loose

| Field | What it does |
|---|---|
| **Slower in the last (radius)** | How much of the way in is slower at the end. It counts from where the part comes loose: the end diameter, or the hole when there is one. 4 mm makes it slower from ⌀8 in a solid bar. **None** turns it off. |
| **Feed there** | The feed in that part, in percent. The usual is 50 %. |
| **Largest spindle speed there** | The spindle turns no faster than this in that part, so that the piece has less speed when it comes loose. The speed is then constant (G97) until the tool is out again. |
| **Chamfer on the finished part** | Breaks the edge at the finished face with 45°. The insert cuts a little deeper than the chamfer, goes out, breaks the edge with its corner, and then cuts the part off. A large chamfer is taken in several cuts. |

The comparison with the finished part takes the chamfer as right, also when it is not drawn.

## Catch the part with the second spindle

See [Cut off with the part in both chucks](Two-spindles#cut-off-with-the-part-in-both-chucks).

> [!IMPORTANT]
> The code for the lower speed and the chamfer has not been tried on the machine. Dry-run it the first time.
