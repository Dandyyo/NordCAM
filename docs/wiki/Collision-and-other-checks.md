NordCAM checks every operation when it is calculated.

| Sign on the operation | Meaning |
|---|---|
| **Red triangle** | Something is wrong. After a collision or a speed that is too high, **Post** asks before it writes the program. When the toolpath cannot be made, there is no program until the operation is corrected or deactivated. |
| **Yellow triangle** | Something to look at. It does not stop the program. |

## Find the problem

1. Hold the mouse over the operation to read the text. [Messages](Messages) tells what to do.
2. Right-click it, and choose **Show the problem in the simulation**. Or press **Show** in the red text in the simulation.
3. With several places, **Previous** and **Next** go from one to the other. They are the red triangles on the slider.

A problem with the whole operation, such as a speed that is too high, has no place to show. Each kind of problem is shown where it happens first. Milling into the finished part is shown where it is deepest.

**Post** has the list of everything before you make the program.

## What is checked

| Checked | How |
|---|---|
| The insert into the finished part | Turning |
| Milling and drilling into the finished part | When the finished part is a model, see [below](#milling-and-drilling-into-the-finished-part) |
| The holder into the workpiece | With the [measures in the tool](Turning-tools#the-holder), against the stock as it is at that moment |
| The insert and the holder into the chuck and the jaws | When [the chuck](Chucks-and-jaws) is turned on. The jaws are checked as if they turn. |
| Milling tool, shank and holder | Against the stock and the chuck |
| Rapid through stock | In turning, NordCAM goes around. When there is no way, the rapid stops in front of it, and goes on at the feed. |
| The way to and from a turning cut | Straight out from the first and the last point |
| The way to the next operation with the same turning tool | When something is in the way, the tool goes home in between |
| A boring bar in a hole that is too small | From **Smallest hole** in the tool |
| The spindle speed | Against the spindle, the chuck and [the clamping](Chucks-and-jaws#largest-spindle-speed) |
| Travel in Y | In milling |
| Numbers that look like typing errors | Feed and depth of cut. The limits are estimates. |

## What is not checked

- **The milling head.** Look carefully at it, above all when it is tilted.
- The rest of the way to and from tool changes, and the moves to and from home
- Tools without holder measures
- Your own G-code
- How hard the jaws hold

**Post** lists the tools without measures, the chucks that are turned off, and your own G-code.

> [!CAUTION]
> The checks are a help, and not a guarantee. Always dry-run a new program on the machine.

## Milling and drilling into the finished part

When the finished part is a **model**, an operation turns red when the cutter or the drill takes some of it. The text tells how deep.

- The limit is 0.1 mm, and 0.15 mm when the C axis turns in the cut. For drills over 14 mm it is 0.7 % of the diameter, because a hole for a thread is often drawn a little narrower than the drill for it.
- The bottom of a hole is often drawn flat, so the point of a drill and the lead of a reamer may go deeper.
- A chamfer, a rounding or a centre hole that is not drawn, or is drawn smaller, gives a yellow sign.
- Threads and taps are not checked, because they are seldom drawn the way they are cut.
- After a transfer, the part is checked against the same model, as long as the second spindle has no stock of its own.

**When the operation should cut something that is not drawn**, right-click it, choose **Operation data…**, and tick **It is meant to cut into the finished part**.

**False warnings** come from coarse STL files, because their round holes have flats. Use a STEP file or a finer mesh.

## How far the tool must reach out

For milling tools and drills, NordCAM works out how far the tool must reach out of the holder in each operation. The holder keeps 1 mm of air.

- When the holder hits the workpiece, the text tells how much further out the tool must reach.
- When a milling tool can be shorter, the simulation tells how long is enough. A shorter tool is stiffer.
- When it is the shank that hits, a longer reach does not help. The tool needs longer edges or a neck.
- The [job report](Job-report) has both lengths, for all the operations the tool is used in.

Before you shorten a tool, look at the milling head, the chuck and the jaws, because they are not included. NordCAM does not know how long the flutes of a drill are, and the holder must not grip on them.

The length is not worked out for a tool without holder measures, or when the C axis turns in the cut.
