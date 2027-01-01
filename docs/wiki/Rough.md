**Rough** removes the stock outside the shape in many cuts. It only cuts where there is still stock, so it can come after another operation.

![The Rough process](images/rough-process.png)

## How to use it

1. Double-click an empty place in the process list, choose **Rough**, and then a turning tool or a boring bar.
2. Choose the **Approach type**:

   | Type | The cuts go |
   |---|---|
   | **Outside (OD)** | Along the part, from the front towards the chuck |
   | **Inside (ID)** | Along the hole, inwards |
   | **Front face** | In towards the centre, layer by layer in Z |

3. Type **Depth of cut** and **Finish stock**.
4. Select the shape, the model or the faces, and look at the [markers](Markers-and-sides).
5. Press **Do It**.

## Settings

| Field | What it does |
|---|---|
| **Depth of cut (radius)** | The most that is taken in each cut, in radius. 2 mm makes the diameter 4 mm smaller. In facing it is measured along Z. All the cuts are made equal, so they can be a little thinner. |
| **Pull off** | How far the insert goes away from the surface after each cut, before it goes back with rapid |
| **Finish stock** | What is left on the whole shape, straight out from the surface. An outside diameter becomes twice as much larger. |
| **Extra stock** | More in X (on the diameter) and in Z (on faces and shoulders), on top of the finish stock |
| **Finish pass along the shape** | One last cut that follows the shape, and removes the steps. It leaves the finish stock too. |
| **Rough undercuts** | Also goes down into necks, as far as the angle of the insert allows |
| **Direction** | Turns the cut around. See [Markers and sides](Markers-and-sides#the-direction). |
| **Sharp corners**, **Size** | A chamfer or a radius on sharp corners, made by the finish pass. See [Contour](Contour#sharp-corners). |
| **Break the chips** | See below |

The [way in and out](Way-in-and-out), the speed, the feed and the coolant are as in [every turning process](Turning#in-every-turning-process).

## Long chips

**Break the chips** makes the insert let go of the work so often that the chips stay short. Use it for materials that make long chips, such as stainless steel and aluminium. It is off from the start.

| Field | What it does |
|---|---|
| **Longest chip** | No chip gets much longer than this, in metres. How far the tool goes before it lets go follows from the feed and the diameter. |
| **Retract that breaks it** | How far the insert goes back and out before it cuts on. The same in X (radius) and Z. |

The line below tells how often it lets go at ⌀50. Where there is no room to let go, such as right at a shoulder, it lets go a little further on.

The code for it has not been tried on the machine, so dry-run it the first time.

## Good to know

- The cuts go straight in from the front. Material behind a shoulder stays there when **Rough undercuts** is off, and you get a yellow sign. Tick it, or use another tool, before the finishing cut.
- A limit where the cuts start, with stock left outside it, makes the first cut deeper than the depth of cut. The operation then turns red. Turn that stock off first, or move the limit.
- You get a yellow sign when the depth of cut is over two thirds of the cutting edge.
- Use **Rough** with **Front face** to face off more than one cut. Stock in front of Z0 is shared between the layers.
- In facing, the cut starts outside the stock as it stands at that moment.
