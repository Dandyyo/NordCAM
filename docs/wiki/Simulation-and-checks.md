**Simulation** plays the operations on the stock, with threads as real helices.

![The simulation with its controls](images/simulation.png)

- **Speed**: 1× is the time the machine uses.
- **Cut open** removes a quarter of the workpiece, and **See through** makes it transparent.
- **Make model** turns the simulated stock into a model, for example as stock for the next setup.
- **Total time** is shown below the operations. It uses 20 m/min for rapid moves and the tool change time from the machine definition, and both are estimates.

The workpiece is worked out in the background, on several cores, and only where the tool has been since the last picture. When the computer cannot keep up, some pictures are left out and the speed stays the same.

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
| Rapid through material that is left | The move stops before the material and goes on with feed. The operation tells you. |
| The way between a turning cut and the tool change | The insert and the holder, straight out from the first and the last point. The operation turns red. |
| The way to the next operation with the same turning tool | When something is in the way, the tool goes home in between. |
| Boring bar in a hole that is too small | From **Smallest hole** on the tool |
| Milling tool, shank and holder | Against the stock and the chuck |
| Spindle speed | Against the largest speed of the spindle, the chuck (when it is turned on in the document) and the clamping, when you have [typed them in](Two-spindles-and-chucks#largest-spindle-speed) |
| Numbers that look mistyped | In turning and drilling: feed over 0.8 times the nose radius (never over 1.2 mm), over 10 % of the diameter of a drill or over 15 % of the width of a grooving insert, and a depth of cut over two thirds of the edge in roughing. The limits are estimates. |

An operation with a **red** sign has something wrong. After a collision or a speed that is too high, the post asks before it writes the program. When the toolpath cannot be made, there is no program until the operation is corrected or deactivated. A **yellow** sign is something to look at.

Hold the mouse over the operation to read it. When there is a toolpath, it is also written below the slider in the simulation. **Post** lists all of them before you make the program, with the red ones first.

**Not checked:** the milling head, the rest of the way to and from tool changes, and tools without holder measures. **Post** lists the holders, the chucks that are turned off and your own G-code.

### Find the place

A red message in the simulation has **Show**, which goes to the move where it happens. When there are several such places in the program, **Previous** and **Next** go from one to the other, and the red triangles on the slider are the places. A problem with the whole operation, such as a speed that is too high, has no place and no **Show**. **Post** has the list of everything. **Show the problem in the simulation** is also in the menu of the operation. Each kind of problem is shown where it happens the first time in the operation. Milling into the finished part is shown where it is deepest.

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

The largest value and its place are shown below. Hold the mouse over the edge of the workpiece to read the number there. The comparison is only for what is turned, and threads are not included.
