> [!WARNING]
> **No NC code from NordCAM has been tested on the machine yet.** Dry-run the first program of every kind, with the tool well away from the part.

## Check these first

- **The direction of the C axis** in milling. Try a hole pattern where the angle is not 0.
- **Milling with the C axis turning.** G12.1 is an option of the control. Check the second place, and the front of the second spindle.
- **Clearing directly on a model.** Look at the holder in deep places, and at the first cut from the side.
- **3D milling.** The program is long and has many short lines, so look at how the machine keeps the feed.
- **Drilling cycles and tapping.** They are written from the manual. G84.2 is an option of the control.
- **The [tool check](Tool-check).** Look at the room for B0 at the third reference point, and that the alarm comes at the difference you typed.
- **Cutter compensation** (G41 and G42), and that the tool table has what the comment in the program says.
- **The part transfer**, and the cut-off with the part in both chucks. Compare the M codes with the list of your machine.
- **Grooving**, and the measured corner of the grooving tool.
- **Cut-off** with a lower speed or a chamfer at the end, **several cuts** with a stop to measure, **broken corners**, **broken chips**, and the **stop for a new insert**.
- **Rough** with dynamic layers, layers along the shape, sloping layers, or cuts both ways.
- **G61.1** in milling. Look at the corners with the strategy you choose, and that G64 comes before the next tool.
- **Contour (mill)** with loops around the corners, a thin wall, a leaning wall, or cuts both ways.
- **Rough (mill)** with lower feed in corners, rounded corners, one spiral, rows that roll in, or straight down side by side.
- **Dynamic (mill)** with circles in slots, cuts both ways, or another speed in the spiral down. Look at the speed and the wait in the program.
- **Drills that start down in a hole.**
- **Programs in inches**, tools measured to where the lines cross, and reversed cuts.

## Not checked for collisions

- The milling head
- The moves to and from tool changes and home. For turning tools, only the straight way out from the first and the last point is checked.
- Tools without holder measures
- Milling and drilling into a finished part that is drawn, and not a model. Threads and taps are not checked against a model either.

See [Collision and other checks](Collision-and-other-checks#what-is-not-checked).

## Numbers to replace with your own

- Measures that are filled in for holders, chucks, jaws and threading inserts are typical values. Segment jaws are estimated.
- Suggested speeds and feeds are estimates, apart from those you have [kept in the tool](Cutting-data#keep-numbers-that-work).
- The total time uses estimates for the tool change and the rapid speed.

## Not made yet

- Holes and threads milled while the C axis turns, and milling with C turning and the head tilted
- Milling while B and C both move
- Several parts in one setup
- Left-hand threads, left-hand holders, taps and API threads in turning
- Undercuts in grooves
- Jaws that grip inside the work
- Tool changes through intermediate positions

## Good to know

- Open sides at the edge of the stock are worked out from the stock in the document, and not from what earlier operations have removed.
- Tapped threads are shown as a hole with the full diameter. Turned threads are shown as grooves when the workpiece is also milled.
- Parts that are not round are turned to the shape they cover when they spin.
- **Turning does not see what the milling spindle has removed.** The stock is still whole there for the turning operations that follow.
- **Air** and **Rapid** on geometry do not change turning toolpaths.
- The window has not been tried on an ordinary Windows computer yet.

Found something wrong? [Open an issue](https://github.com/Dandyyo/NordCam/issues), and tell which revision you use and what you expected. Do not attach drawings, models or programs that belong to a customer, because everything there is public.
