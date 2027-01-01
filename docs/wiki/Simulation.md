**Simulation** plays the operations on the stock, with the holder, the chuck and the jaws. Always look through it before you make the program.

![The simulation with its controls](images/simulation.png)

## Play

| Button | What it does |
|---|---|
| **To the start**, **To the end** | The workpiece before the first operation, or finished |
| **Previous operation**, **Next operation** | To the start of this operation and then to the one before, or to the end of it |
| **Play** | Runs, and stops when you press again |
| **One move** | One single move on. The arrow to the left goes one back. |
| **Speed** | 1× is the time the machine takes. Drag to the right for faster. |
| The long slider | Goes to any place in the program. The lines are where the operations start, the red lines are stops, and a red triangle is where something is wrong. |

### Keys

They work while the simulation is open, but not while you are in a field, a list, or another palette with fields.

| Key | What it does |
|---|---|
| Space | Play and stop |
| → and ← | One move on, or back |
| Page Down and Page Up | To the end of this operation, or back to its start and then to the one before |
| Home and End | To the start, or the end |
| + and − | Faster, or slower |

## Look at the workpiece

| Button | What it does |
|---|---|
| **Cut open** | Takes away a quarter, so that you see inside |
| **See through** | Makes the workpiece transparent |
| **Compare with the finished part** | See [below](#compare-with-the-finished-part) |
| **Make model** | See [below](#make-a-model-of-the-stock) |

The holder is shown with the insert, and turns red where it hits the workpiece.

## One operation at a time

Choose an operation in the **Simulate** list. The stock is drawn as it is when that operation starts, and the slider stays inside it. Choose **All operations** to go back.

The menu of an operation has **Simulate only this operation** and **Simulate to this operation** too.

## Stops

1. Press the **M1** button.
2. In the list beside it, choose the operations to stop before. You can also choose **Every tool change** and **Every operation with a warning in red**.
3. Press play to go on after a stop.

The stops are saved in the part, and **do not change the NC program**. A stop in the program itself is in [Operation data](Processes-and-operations#operation-data).

## The numbers

Under the slider you see where the tool is, with the same signs as in the NC program: X (the diameter in turning), Y, Z and C, the feed, the speed and the code of the move. Hold them against the program and the screen of the machine.

It is the **programmed point**, not the place where the edge touches the work. When milling, it is in the plane of the operation.

Some numbers are not as in the program:

- Cycles of the machine, for drilling, tapping and threading, are shown as the moves they make. The feed of a tap is in mm/min.
- When the C axis turns in the cut, X is the distance from the centre line, and C is the angle from 0 to 360°.
- The C axis of the second spindle is called C here, and U in the program for the Mazak.

**The time** to the right is how much has passed, and how long all of it takes. It is a guess, because the machine needs time to speed up and slow down.

## Compare with the finished part

The button colours the workpiece after how it is, compared with the [finished part](Import-and-align-a-model#use-it-as-the-finished-part-and-the-stock):

| Colour | Meaning |
|---|---|
| Grey | Finished, within 0.02 mm |
| Blue to purple | Material that is left |
| Red | Too much is cut |

![Comparing with the finished part](images/compare.png)

- The text below tells the most that is left, the deepest cut, and where they are. Click it, and the picture goes there.
- Hold the mouse over the edge of the workpiece to read the number there.
- It is only for what is **turned**. Threads, milling, and what is behind the part are not compared.

## Make a model of the stock

**Make model** turns the simulated workpiece into a model. Right-click it and choose **Use as stock** to go on with it in the next setup.

Only a turned workpiece can become a model. Stop the simulation before the milling starts. The model does not have the thread grooves.

## When it goes slowly

The workpiece is worked out in the background, on several cores. When the computer cannot keep up, some pictures are left out, and the speed stays the same. The view turns more evenly when a fast graphics card draws. **Help → About** tells which one it is. See [Choose your settings](Getting-started#choose-your-settings).
