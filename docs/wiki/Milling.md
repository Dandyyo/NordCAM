NordCAM mills with the milling spindle of the Integrex, and on 3-axis milling machines. The C axis stands locked while the tool cuts, or [turns in the cut](#the-c-axis-turning-in-the-cut).

> [!WARNING]
> **No milling code has been tried on the machine.** In the dry run, check above all which way the C axis turns, the radius compensation (G41 and G42), and that the drilling cycles do what you expect.

![Dynamic milling of a pocket](images/dynamic-milling.png)

## Processes

| Process | What it does |
|---|---|
| [Holes (mill)](#holes) | Drill, centre, tap, ream, bore, or mill a hole in a spiral |
| [Contour (mill)](#contours) | Follows a shape outside, inside or on the line, and makes chamfers |
| [Rough (mill)](#roughing) | Pockets with islands, the material around a shape, and flats |
| [Dynamic (mill)](#dynamic-milling) | The same areas, with thin cuts at the full depth |
| [Thread (mill)](#threads) | Threads in holes and around bosses |

They work in three directions: **in the front (B0)**, **from the side (B90)** and **[tilted](#tilted-planes)** between them.

**Rotation** repeats the work at several angles of the C axis. Give the first place, the number of places in all, and the degrees between them, or spread them evenly over a full turn.

**When the stock stands higher than the surface**, for example because the front is not faced yet, NordCAM starts the work up at the stock and tells you. The extra height is shared into the cuts, and the depth is still from the surface. A higher wall beside the cut does not count.

**Suggested speeds and feeds are estimates.** Use the numbers from the tool manufacturer when you have them.

## Holes

1. Put a drill or a milling tool and **Holes (mill)** in the process list.
2. Select points, circles, holes, edges or a whole model, and press **From the selection**. If there are several sizes of holes, choose the group in the list. You can also type X, Y and C in the table.
3. Choose the direction, the work and the depth. From the side, X is the distance from Z0 and into the part, and Y is the distance to the side of the centre line.

- The depth is to the full diameter or to the tip. A centre drill or chamfer mill can use the diameter at the surface.
- **Mill the hole in a spiral** goes round and down, and takes one round at the bottom. A tool that does not cut over the centre needs a hole to go down in, and NordCAM warns when a core would be left.
- A tap uses its own pitch, so the feed follows the speed.

## Contours

1. Put a milling tool and **Contour (mill)** in the process list.
2. Select connected geometry, or [faces, holes and edges on a model](Geometry-and-models#select-on-a-model). The plane follows from what you select. Of a whole pocket the bottom is used, and of walls or a hole alone the line at their foot.
3. The markers set start, end and side, as in [turning](Turning#markers). Click the arrow to change between climb and conventional milling.

| Group | Choices |
|---|---|
| Depth | Shared evenly, a last cut of its own, or your own depths such as `5; 9; 12`. A closed shape can go down in a spiral. See also [start above the surface](#start-above-the-surface). |
| Wall | Several cuts sideways, null cuts at the finished measure, stock left on wall and bottom |
| Outside corners | Rolled around, or run out to a point |
| Entry and exit | A line and an arc that are worked out to fit, or typed. A ramp along the shape replaces the plunge. |
| Radius compensation | G41 or G42, see [edge or centre of the cutter](Document-and-machine#edge-or-centre-of-the-cutter) |

**Chamfers**: choose a chamfer mill, and type the width of the chamfer and how far the tip goes below it.

## Roughing

**Area** is inside the shape, around the shape out to the stock, or flat over the shape or the whole stock. A shape inside another one is an island.

- **Way of the tool**: rings from the middle or from the wall, or rows back and forth or one way, at any angle.
- **Open sides** have no wall. The tool goes past them and prefers to go down there. Sides at the edge of the stock are open when that is ticked, and geometry marked as **Air** is open.
- **Way down**: automatic, spiral, ramp along the cut, straight down, or in a hole that is there.
- **Entry and exit along the wall**: tick them when this operation also finishes the wall. The last cut along the wall then starts and ends on an arc that touches it. Where there is no room, they are made smaller and NordCAM tells you.
- **Rest milling**: tick **Only what a larger tool left** and type the diameter of that tool.
- **The shape lies: Automatic** uses a face or an edge on a model as the bottom, and works out the depth from the stock.

### Start above the surface

In **Contour (mill)**, **Rough (mill)** and **Dynamic (mill)**, **Start above the surface** moves the start of the first cut up. Use it when the workpiece stands higher than the surface, or to let a ramp or a spiral begin in the air. The depth is still measured from the surface, and the extra height is shared into the cuts. 0 starts at the surface. Your own depths can be above it too, with a minus sign, such as `-2; 3; 6`.

## Dynamic milling

**Dynamic (mill)** clears the same areas with thin cuts at the full depth. It works in this order:

1. **Opens up.** From the way down, the tool stays in the cut in one long spiral that goes over from a circle to the shape of the area. Around a shape, and from open sides, the spiral goes in from the outside. The rest of the room follows, one thin layer at a time.
2. **Takes the corners one by one.** Each corner is finished before the next one, with smaller and smaller curves.
3. **Goes along the walls** where the layers left small ridges.

Between the cuts the tool leaves on an arc, lifts a little, and swings back to the next cut through what is already open, without sharp turns.

- **Stepover** starts at 10 % of the tool. The depth is suggested to the cutting length, but not more than twice the diameter.
- **Faster feed for thin chips** raises the feed until the chip is as thick as in a cut on half the tool. With 10 % stepover that is 1.67 times.
- The simulation shows how many degrees of the tool are in the material. Where it is more, in corners and tight turns, the feed is lowered and the path is orange.
- **Smallest radius** is how sharp the path can turn before the corners are taken. **from the tool** is half its diameter. A larger radius is gentler, and leaves more for the corners.
- Places narrower than 1.1 times the tool are left, and NordCAM tells you. This also goes for a narrow passage between two rooms, and each room is then cleared on its own.

NordCAM does not raise the cutting speed for dynamic milling. Start with a small stepover and watch the first cuts.

## Threads

1. Put a thread mill and **Thread (mill)** in the process list.
2. Choose inside or outside, right-hand or left-hand, and a standard thread or your own measures.
3. Get the places under **Places**, as for holes. With nothing selected, an outside thread goes around the centre line.

![Milling an outside thread](images/thread-milling.png)

A thread mill with several rows of teeth cuts the whole length in one turn, or in several heights when the thread is longer than the rows. With one tooth it goes in a spiral.

A thread mill cuts the groove slightly wider than its own tooth, because it stands straight while the thread climbs. The dialog shows how much, and NordCAM warns when it is a lot. That limit is an estimate, so **check the thread with a gauge**.

## The C axis turning in the cut

![A pocket that follows the cylinder](images/c-axis-milling.png)

In **Contour (mill)**, **Rough (mill)** and **Dynamic (mill)**, choose **C axis: Turns during the cut** under **Rotation**. X and C then move together, and Y stays on the centre line. Locked is stiffer and gives straight walls, so use that when Y reaches.

- **In the front (G12.1)** the shape is the same as with a locked C axis. Use it for shapes that are larger than Y can reach. Close to the centre the C axis has to turn very fast, and NordCAM warns above 20 rpm. That limit is an estimate.
- **From the side (G7.1)** the shape is drawn flat and rolled around the part: 10 mm across is 10 mm around the surface. Use it for grooves, engraving and pockets that follow the cylinder. A line can go round several times.
- **On a model**, select the bottom of a pocket that follows the cylinder, or its edges. NordCAM rolls them out, and the C axis always turns for them.
- From the side the walls point at the centre line. A groove gets straight walls only from a tool as wide as the groove. A flat tool leaves low ridges on the bottom of a pocket, and a smaller stepover makes them lower.

> [!WARNING]
> G12.1 is an option of the control, and its code is written from the manual. If the machine gives an alarm, set `polar = false` in the post to get short lines instead. In the dry run, check which way C turns, that the second place is where it should be, and that work in the front of the second spindle is not mirrored.

## Tilted planes

![Milling a flat with the B axis tilted 40°](images/tilted-milling.png)

Slanted faces, pockets, contours, holes and threads are milled with the head tilted between the front and the side.

- Select a slanted face or edges on a model, or geometry in a slanted coordinate system. NordCAM finds B and C itself.
- **Holes (mill)** and **Thread (mill)** have **Works: Tilted** and **Tilt from the front (B)**. **From the selection** finds slanted holes in the model.
- The tilt is from 0 to 90°. Faces that point away from the front must be done from the other spindle.
- The zero point stays where it is.

> [!CAUTION]
> The milling head itself is not checked for collisions, and it is closer to the part when it is tilted. Take extra care in the dry run.

## Warnings

NordCAM warns when a hole is beside the stock, when shank or holder hits the stock, when the tool hits the chuck or jaws, when Y is outside the travel, when the tool is too large for a place in the shape, and when entry or exit goes into the shape.
