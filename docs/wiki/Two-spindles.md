On a machine with a second spindle, both are always shown, and you can machine in either of them.

![Machining at the second spindle](images/second-spindle.png)

## Work at the second spindle

1. Choose a **Sub** coordinate system with the arrow beside **Coordinates**.
2. Draw, import or select what you want to machine there. Z0 is on the front of the part in that spindle, and the part lies in negative Z, just as in the main spindle.
3. Make the processes and press **Do It**. The operations are put on the second spindle, with **Second spindle** in the line below their name.

The process dialog has a **Spindle** field too.

To have the same model in both spindles, right-click it and choose **Copy to the other spindle**.

## Where the part comes from

| Way | When to use it |
|---|---|
| **The main spindle gives it away** | Add **Utility**. The part comes with everything that is machined so far. |
| **A stock of its own** | Tick **A stock of its own in this spindle** in **Document → Workspace → Second spindle**. The second spindle is then independent of the main one. |

When you make operations on a shape at the second spindle without **Utility**, the stock of its own is turned on by itself.

After a transfer, the operations must be on the spindle that has the part. An operation on the wrong spindle turns red.

## Move the part with Utility

**Utility** is in the **Machining** palette. It needs no tool.

1. Choose a chuck for both spindles in [Chuck and jaws](Chucks-and-jaws).
2. Add **Utility** to the process list.
3. Choose the **Direction**.
4. Press **Suggest from the chucks**. It works out W from the chucks, the jaws and the part. Rapid stops 10 mm before the jaws meet the work.
5. Press **Do It**.
6. **Check W on the machine before you use it.** The suggestion is only as good as the measures.

What happens: both spindles stand still. The receiving chuck opens, the second spindle moves in and presses, the receiving chuck closes, the other one opens, and the second spindle goes home.

| Field | What it is |
|---|---|
| **Direction** | From the main to the second spindle, or back |
| **Start of pressing, W** | The machine position of the second spindle where it goes from rapid to the pressing feed |
| **Pressing distance, at most** | How far it goes on from W. It stops earlier when its jaws meet the part. |
| **Pressing feed** | The feed while it presses |
| **Thrust (0 = not written)** | How hard it presses, in percent of what it can. 0 leaves it to the machine. |
| **Turn both spindles to an angle first** | Turns the spindles before the chuck takes the part, so that its jaws meet the part where you want |
| **C of the main spindle**, **C of the second spindle** | The two angles |
| **Keep both chucks closed for a cut-off** | See below |

## Cut off with the part in both chucks

1. Tick **Keep both chucks closed for a cut-off** in **Utility**.
2. Make a [cut-off](Cut-off) the next operation, on the spindle that gives the part away. It must go all the way through.

The spindles turn together while it cuts, and the second spindle takes the part home afterwards. The speed limit of the cut-off must suit **both** chucks.

> [!WARNING]
> The transfer and the codes for it have not been tried on the machine. `M207`, `M511`, `M512` and `M513` come from the manual of another Integrex. Check them against the M code list of your machine, and run without a workpiece first.

## See only one spindle

- **View → Only one spindle** hides the other one.
- **View → Spindles close together** draws them closer to each other.

Both only change the picture.
