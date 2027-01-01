**Simulation** plays the operations on the stock, with threads as real helices.

![The simulation with its controls](images/simulation.png)

- **Speed**: 1× is the time the machine uses.
- **Where the tool is** stands under the slider, with the same signs and numbers as in the NC program: X (the diameter in turning), Y, Z and C, the feed, the speed and the code of the move. It is the programmed point, not the place where the edge touches the work. When milling it is in the plane of the operation. Some numbers are not as in the program:
  - Cycles of the machine, for drilling, tapping and threading, are shown as the moves they make. The feed of a tap is in mm/min.
  - When the C axis turns in the cut, X is the distance from the centre line and C is the angle from 0 to 360°. With G12.1 the program has X and C in millimetres, and with G7.1 C can go past 360°.
  - The C axis of the second spindle is called C here, and U in the program for the Mazak.
- **The time** to the right is how much of the program has passed, and how long all of it takes. When only one operation is simulated, it is the time of that one, without the tool change.
- **Cut open** removes a quarter of the workpiece, and **See through** makes it transparent.
- **Make model** turns the simulated stock into a model, for example as stock for the next setup.
- **Total time** is shown below the operations. It uses 20 m/min for rapid moves and the tool change time from the machine definition, and both are estimates.

The workpiece is worked out in the background, on several cores, and only where the tool has been since the last picture. When the computer cannot keep up, some pictures are left out and the speed stays the same.

**Operation manager** and **Process manager** list speed and feed with units, as in the job report: mm/rev for turning and drilling, mm/min for milling. The depth of cut is empty where the process does not use it, and the feed is empty for threads.

## Keys

They work while the simulation is open, but not in a field, in a drop-down list, or in another palette that has fields. The lists at the sides scroll with Page Up and Page Down.

| Key | What it does |
|---|---|
| Space | Play and stop |
| → and ← | One move on, or back |
| Page Down and Page Up | To the end of this operation, or back to its start and then to the one before |
| Home and End | To the start, or the end |
| + and − | Faster, or slower |

## One operation at a time

Choose an operation in the **Simulate** list. The stock is drawn as it is when that operation starts, and the slider stays inside it. Choose **All operations** to go back. To run the program without an operation, [deactivate it](Getting-started#deactivate-an-operation).

## Stops

The **M1** button turns on the stops. The list beside it chooses the operations to stop before. It can also stop at every tool change, and before every operation with a red warning. Press play to go on. These stops belong to the simulation and do not change the NC program. A stop in the program itself is set in **Operation data…** on the operation.

## What is checked

| Checked | How |
|---|---|
| Insert into the finished part | The operation turns red. |
| Milling and drilling into the finished part | The operation turns red when the finished part is a model, and says how deep. See [below](#milling-and-drilling-against-the-model). |
| Holder into the stock | Checked with the measures in the tool dialog |
| Insert and holder into chuck and jaws | When the chuck is turned on in the document |
| Milling where the stock stands higher than the surface | The work starts up at the stock. The operation tells you. |
| Rapid through material that is left | In turning, NordCAM finds a way around it. When there is none, the move stops before the material and goes on with feed, and the operation tells you. A [way you chose](Turning#way-in-and-out) is not changed, and turns the operation red. |
| The way between a turning cut and the tool change | The insert and the holder, straight out from the first and the last point. The operation turns red. |
| The way to the next operation with the same turning tool | When something is in the way, the tool goes home in between. |
| Boring bar in a hole that is too small | From **Smallest hole** on the tool |
| Milling tool, shank and holder | Against the stock and the chuck |
| Spindle speed | Against the largest speed of the spindle, the chuck (when it is turned on in the document) and the clamping, when you have [typed them in](Two-spindles-and-chucks#largest-spindle-speed) |
| Numbers that look mistyped | In turning and drilling: feed over 0.8 times the nose radius (never over 1.2 mm), over 10 % of the diameter of a drill or over 15 % of the width of a grooving insert, and a depth of cut over two thirds of the edge in roughing. The limits are estimates. |

An operation with a **red** sign has something wrong. After a collision or a speed that is too high, the post asks before it writes the program. When the toolpath cannot be made, there is no program until the operation is corrected or deactivated. A **yellow** sign is something to look at.

Hold the mouse over the operation to read it. When there is a toolpath, it is also written below the slider in the simulation. **Post** lists all of them before you make the program, with the red ones first. Notes that are the same stand on one line: "Operation 2, 4-14: …". Click a number to go to the operation, and to the place on the part when the problem is in the toolpath. What was not checked stands in yellow.

**Not checked:** the milling head, the rest of the way to and from tool changes, and tools without holder measures. **Post** lists the holders, the chucks that are turned off and your own G-code.

### Find the place

A red message in the simulation has **Show**, which goes to the move where it happens. When there are several such places in the program, **Previous** and **Next** go from one to the other, and the red triangles on the slider are the places. A problem with the whole operation, such as a speed that is too high, has no place and no **Show**. **Post** has the list of everything. **Show the problem in the simulation** is also in the menu of the operation. Each kind of problem is shown where it happens the first time in the operation. Milling into the finished part is shown where it is deepest.

### When the model or the shape is changed

Operations that were made from a model or from geometry follow it when it is changed, but not always all the way:

- **Milling** remembers the faces, edges and holes that were selected on the model. When one of them is changed, moved or gone, the operation gets a yellow sign. Select again, and press **Redo**. It is the same when the model is exchanged with **Replace**, or deleted. When only something else on the model is changed, nothing happens. When several shapes were selected for the same **Do It**, all the operations from it get the sign when one of them is changed.
- **Holes** are in the table of the process. Open the operation, select the holes, press **From the selection**, and then **Redo**.
- **3D (mill)** and roughing directly on the model follow the faces when the whole model is moved. When the faces are not found again, or the model is deleted, these operations turn red and have no toolpath until you select again.
- **Turning** gets a yellow sign when the start or the end marker is no longer on the shape. The cut then starts or ends at the nearest place. It also gets one when the shape is gone, or when the model is deleted or moved away from Z0. The old toolpath is then still there. Look at the markers, and press **Redo**.

Operations from older files do not remember what they were made from, so milling in them does not get the sign until you have selected the shape and pressed **Redo**. Holes have to be taken **From the selection** first.

### How far the tool has to reach out

For milling tools and drills, NordCAM works out how far the tool has to reach out of the holder in each operation, from the stock as it is when the tool comes to it. The holder keeps 1 mm of air.

- When the holder hits the workpiece, the message says how much further out the tool has to reach.
- When a milling tool can be shorter, the simulation says how long is enough. A shorter tool is stiffer.
- The [job report](Library-and-job-report) has both lengths, for all the operations the tool is used in.
- When the work is made at several places around the part, the place that needs the most counts.
- When it is the shank that hits, a longer reach does not help. The tool needs longer edges or a neck, and the message says so.

A milling tool is never said to be shorter than its cutting edges and its neck. How long the flutes of a drill are is not known, and the holder must not be on them, so look at that yourself. The milling head, the chuck and the jaws are not included, so look at them before you shorten a tool. The length is not worked out for a tool without holder measures, or when a shape is milled around the cylinder with the C axis turning.

### Milling and drilling against the model

- The finished part has to be a model. Right-click it and choose **Use as finished part**.
- The limit is 0.1 mm, and 0.15 mm when a shape is milled around the cylinder with the C axis turning. For drills wider than 14 mm it is 0.7 % of the diameter, because a hole for a thread is often drawn a little narrower than the drill for it.
- The bottom of a hole is often drawn flat, so the point of a drill and the lead of a reamer may go deeper.
- A chamfer, a rounding or a centre hole that is not drawn, or is drawn smaller, gives a yellow sign. When an operation is meant to cut something else that is not drawn, tick **It is meant to cut into the finished part** in **Operation data…**.
- Threads and taps are not checked, because they are seldom drawn the way they are cut.
- After a transfer the part is checked against the same model, as long as the second spindle has no stock of its own.
- A coarse STL file has flats in its round holes, and a hole that is right can then be reported. Use a STEP file or a finer mesh.

## Compare with the finished part

**Compare with the finished part** colours the workpiece:

| Colour | Meaning |
|---|---|
| Grey | Finished, within 0.02 mm |
| Blue to purple | Material that is left |
| Red | Too much is cut |

![Comparing with the finished part](images/compare.png)

The largest value and its place are shown below. Hold the mouse over the edge of the workpiece to read the number there. Click the place with the most left, or with the deepest cut, and the picture moves there and shows the number. The comparison is only for what is turned, and threads are not included.
