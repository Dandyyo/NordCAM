**Thread** cuts threads outside and inside, also tapered and with several starts. Threads that are milled are in [Thread milling](Thread-milling), and tapping is in [Holes with the milling spindle](Holes-with-the-milling-spindle).

![The Thread process](images/thread-process.png)

## How to use it

1. Double-click an empty place in the process list, choose **Thread**, and then a [threading tool](Turning-tools#threading-inserts).
2. Choose **Thread form** and **Standard thread**, such as M20x1.5. Or type the diameter and the pitch yourself.
3. Press **Calculate**. It finds the depth from the thread and the nose radius of the insert.
4. Select the cylinder on the model or in the drawing. The markers decide where the thread starts and ends.
5. Press **Do It**.

With **Diameter from the selected shape**, the window reads the diameter when the shape is selected. It tells which standard thread it is, where the bottom of the thread gets, and the core. When no standard thread has this pitch, it says so in yellow.

**Example, M20x1.5 outside:** turn the cylinder to ⌀20 first, with a chamfer at the front. Choose **Metric ISO 60°** and **M20x1.5**, press **Calculate**, and select the cylinder. If there is no groove at the end of the thread, give it a **Run-out**.

## The thread

| Field | What it is |
|---|---|
| **Thread form** | The form of the thread. The tool must have the same. |
| **Standard thread** | M, M fine, G, R, NPT, UNC, UNF and Tr. It fills in the diameter and the pitch. |
| **Diameter (outside: major, inside: hole)** | Outside it is the major diameter. Inside it is the hole before the thread is cut. |
| **Pitch**, **Threads per inch** | The same thing in two ways. They follow each other. |
| **Number of starts** | 1 is an ordinary thread |
| **Thread depth (radius)** | From the crest to the bottom |

A tapered thread follows the shape you select, such as a line with a 1:16 taper.

## The cuts

| Field | What it is |
|---|---|
| **First cut (radius)** | How deep the first cut goes. The cuts after it are thinner and thinner, so that each takes about as much material. |
| **Finishing allowance (radius)** | What is left for the last cut. 0 makes no cut of its own for it. |
| **Finishing passes** | More than 1 takes what is left because the tool or the part has bent |
| **Infeed** | **Along the flank** cuts with one edge, and is the usual one. **Straight in** cuts with both. |
| **Run-in** | How far in front of the thread the tool starts, so that the axis is up to speed. **Automatic** is the clearance, and at least two leads. |
| **Run-out** | How long before the end the tool starts to go out at 45°, in leads. 0 goes straight out, and needs a groove there. |

The line below the fields tells how many passes there are, how long the run-in gets, and the feed per minute. A run-in under one turn turns the operation red.

## The cycle of the machine, or written out

**Use the thread cycle of the machine** writes G276. Untick it to have every cut written out. Then you also have:

| Field | What it is |
|---|---|
| **Smallest cut (radius)** | No cut before the finishing is thinner than this. A cut that is too thin rubs, and the insert wears. |
| **Steeper than the flank** | With 0 the insert follows the flank exactly, and the back edge rubs. 0.5 to 1° lets it cut a little. |

G276 goes back to the X where it started, so the start must be clear of the stock.

## Speed

Threads are cut with a fixed spindle speed. **Cutting speed** and **Spindle speed** follow each other, and the spindle speed follows the diameter until you type it yourself.

## Limits

- Left-hand threads, left-hand holders, taps on the centre line with the workpiece turning, and API threads are not supported.
- The measures of threading inserts are typical. Check them against the box.
- A model that is made from the simulated stock does not have the thread grooves.
