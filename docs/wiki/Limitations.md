> [!WARNING]
> **No NC code from NordCAM has been tested on the machine yet.** Dry-run the first program of every kind, with the tool well away from the part.

## Check these first

- **The direction of the C axis** in milling. Try a hole pattern where the angle is not 0.
- **Milling with the C axis turning.** G12.1 is an option of the control. Check the second place, and the front of the second spindle.
- **Clearing directly on a model.** Look at the holder in deep places, and at the first cut from the side.
- **3D milling** on a model. The program is long and has many short lines, so look at how the machine keeps the feed.
- **Drilling cycles and tapping.** They are written from the manual. G84.2 is an option of the control.
- **Radius compensation** (G41 and G42), and that the tool table holds what the comment in the program says.
- **The tool check** after milling. Look at the room for B0 at the third reference point, and that the alarm comes at the difference you typed.
- **Part transfer**, and cut-off with the part in both chucks. Compare the M-codes with the list of your machine.
- **Grooving**, and the measured corner of the grooving tool.
- **Programs in inches**, tools measured to where the lines cross, and reversed cuts.

## Not checked for collisions

- The milling head
- The moves to and from tool changes and home. For turning tools, only the straight way out from the first and the last point is checked against the stock, the chuck and the jaws.
- Tools without holder measures
- The milling head, the chuck and the jaws, in the length a tool has to [reach out of the holder](Simulation-and-checks#how-far-the-tool-has-to-reach-out)
- Milling and drilling into the finished part, when it is drawn and not a model. Threads and taps are not checked against a model either.

## Numbers to replace with your own

- Measures filled in for holders, chucks, jaws and thread inserts are typical values. Segment jaws are estimated.
- Suggested speeds and feeds are estimates, apart from those that you have [kept in the tool](Tools#cutting-data).
- The total time uses estimates for tool change and rapid speed.

## Not made yet

- Holes and threads milled while the C axis turns, and milling with C turning and the head tilted
- Milling while B and C both move
- Several parts in one setup
- Turned left-hand threads, left-hand turning holders, taps along the centre line and API threads
- Undercuts in grooves
- Jaws that grip inside the work
- Tool changes through intermediate positions

## Good to know

- Open sides in milling at the edge of the stock are worked out from the stock in the document, not from what earlier operations removed.
- Threads made with a tap are shown as a hole with the full diameter.
- Parts that are not round are turned to the shape they cover when they rotate.
- Turning does not see what the milling spindle has removed. The stock is still whole there for the turning operations that follow.
- Clearance marked as Air or Rapid on geometry does not change turning toolpaths.
- The window has not been tried on an ordinary Windows computer yet.

Found something wrong? [Open an issue](https://github.com/Dandyyo/NordCam/issues), and tell which revision you use and what you expected. Do not attach drawings, models or programs that belong to a customer, because everything here is public.
