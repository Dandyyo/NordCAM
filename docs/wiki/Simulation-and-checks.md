**Simulation** plays the operations on the stock, with threads as real helices.

![The simulation with its controls](images/simulation.png)

- **Speed**: 1× is the time the machine uses.
- **Cut open** removes a quarter of the workpiece, and **See through** makes it transparent.
- **Make model** turns the simulated stock into a model, for example as stock for the next setup.
- **Total time** is shown below the operations. It uses 20 m/min for rapid moves and the tool change time from the machine definition, and both are estimates.

The workpiece is worked out beside the window, on several cores, and only where the tool has been since the last picture. When the computer cannot keep up, some pictures are left out and the speed stays the same.

## One operation at a time

Choose an operation in the **Simulate** list. The stock is drawn as it is when that operation starts, and the slider stays inside it. Choose **All operations** to go back. To run the program without an operation, [deactivate it](Getting-started#deactivate-an-operation).

## Stops

The **M1** button turns on the stops. The list beside it chooses the operations to stop before. It can also stop at every tool change, and before every operation with a red warning. Press play to go on. These stops belong to the simulation and do not change the NC program. A stop in the program itself is set in **Operation data…** on the operation.

## What is checked

| Checked | How |
|---|---|
| Insert into the finished part | The operation turns red. Drilling into it is not reported. |
| Holder into the stock | Checked with the measures in the tool dialog |
| Insert and holder into chuck and jaws | When the chuck is turned on in the document |
| Milling where the stock stands higher than the surface | The work starts up at the stock. The operation tells you. |
| Rapid through material that is left | The move stops before the material and goes on with feed. The operation tells you. |
| The way between a turning cut and the tool change | The insert and the holder, straight out from the first and the last point. The operation turns red. |
| The way to the next operation with the same turning tool | When something is in the way, the tool goes home in between. |
| Boring bar in a hole that is too small | From **Smallest hole** on the tool |
| Milling tool, shank and holder | Against the stock and the chuck |

The post asks before it writes a program that has red operations.

**Not checked:** the milling head, the rest of the way to and from tool changes, and tools without holder measures.

## Compare with the finished part

**Compare with the finished part** colours the workpiece:

| Colour | Meaning |
|---|---|
| Grey | Finished, within 0.02 mm |
| Blue to purple | Material that is left |
| Red | Too much is cut |

![Comparing with the finished part](images/compare.png)

The largest value and its place are shown below. Hold the mouse over the edge of the workpiece to read the number there. The comparison is only for what is turned, and threads are not included.
