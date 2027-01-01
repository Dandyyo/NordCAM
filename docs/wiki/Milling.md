NordCAM mills with the milling spindle of the Integrex, and on 3-axis milling machines. The C axis stands locked while the tool cuts, or [turns in the cut](#the-c-axis-turning-in-the-cut).

> [!WARNING]
> **No milling code has been tried on the machine.** In the dry run, check above all which way the C axis turns, the radius compensation (G41 and G42), and that the drilling cycles do what you expect.

![Dynamic milling of a pocket](images/dynamic-milling.png)

## Processes

| Process | What it does |
|---|---|
| [Holes (mill)](#holes) | Drill, centre, tap, ream, bore, or mill a hole in a spiral |
| [Contour (mill)](#contours) | Follows a shape outside, inside or on the line, and makes chamfers |
| [Rough (mill)](#roughing) | Pockets with islands, the material around a shape, flats, or [a whole model](#clearing-directly-on-a-model) |
| [Dynamic (mill)](#dynamic-milling) | The same areas, with thin cuts at the full depth |
| [3D (mill)](#milling-on-a-model-in-3d) | Finishes the surfaces of a model, or only some of its faces |
| [Thread (mill)](#threads) | Threads in holes and around bosses |

They work in three directions: **in the front (B0)**, **from the side (B90)** and **[tilted](#tilted-planes)** between them. The tool comes straight at what you select, unless you [lock the process to a coordinate plane](#locking-to-a-coordinate-plane).

**Rotation** repeats the work at several angles of the C axis. Give the first place, the number of places in all, and the degrees between them, or spread them evenly over a full turn.

**When the stock stands higher than the surface**, for example because the front is not faced yet, NordCAM starts the work up at the stock and tells you. The extra height is shared into the cuts, and the depth is still from the surface. A higher wall beside the cut does not count.

**Suggested speeds and feeds are estimates.** Use the numbers from the tool manufacturer when you have them. The tool can [keep them](Tools#cutting-data) for each material.

## Locking to a coordinate plane

![The flat on a flange, milled from the front with the process locked to the plane of the front](images/plane-lock.png)

All six milling processes have **Coordinate plane** right below **Spindle**. It decides where the tool comes from:

| Choice | The tool comes |
|---|---|
| **Automatic, from the selection** | Straight at the geometry, or at the faces that you select |
| A coordinate system by name, such as **Main XY** | Along the depth axis of that coordinate system. B and C are shown behind the name. |
| **Own angle on the side (B90)** | From the side, at the angle of the C axis that you type |
| **Own angle, tilted** | With the head tilted, at the B and C that you type |

- **To mill a flat on the side of a flange from the front**, choose **Main XY** in **Rough (mill)** or **Dynamic (mill)**, click the flat and press **Do It**. Faces that stand on the plane are milled directly on the model, with the side of the tool, and NordCAM tells you. In **Contour (mill)**, the line at the foot of the flat is followed instead.
- The lock follows the coordinate system. When you turn it or give it another name, the operations that are locked to it follow.
- **Several processes at once**: select them in the process list, right-click, and choose **Lock to coordinate plane**. Processes at the other spindle have coordinate systems of their own, so they stay as they were, and the status line says how many.
- Geometry that does not lie in the plane is refused, and the message says why. Nothing is turned or projected without you knowing.
- The C axis can still turn in the cut when the plane is the front or the side. A pocket that follows the cylinder can be locked to the side.
- An operation turns red, and says why, when its holes or its shape no longer lie in the plane. That happens when you turn the coordinate system away from holes that are picked on a model.

**Holes and threads** are locked in the same way, whatever the work is: drilling and centre drilling, chip breaking, pecking, tapping, reaming, milling in a spiral and thread milling.

- **From the selection** takes only the holes that go along the plane.
- Places that you type get the C angle of the plane. From the side you can also type the opposite angle, since that is the same plane from the other side. Other angles are refused. Use the **Rotation** tab to repeat the holes at several angles.
- Places that you type go along when the coordinate system is turned. Places that are picked on a model stay where the model has them.
- Lock a process that has places in another plane, and those places are left out. The dialog says how many, and they come back if you change the lock back before you close it.
- **Holes** in turning has no lock. It always drills on the centre line of the spindle.

## Holes

1. Put a drill or a milling tool and **Holes (mill)** in the process list.
2. Select points, circles, holes, edges or a whole model, and press **From the selection**. If there are several sizes of holes, choose the group in the list. You can also type X, Y and C in the table, or leave it empty and press **Do It** with the holes selected, see [several tools in the same holes](#several-tools-in-the-same-holes).
3. Choose the direction, the work and the depth. From the side, X is the distance from Z0 and into the part, and Y is the distance to the side of the centre line.

- **The depth of the hole in the model** is ticked in new processes. Each hole then gets the depth it has in the model, at the full diameter. Holes that go through the part get what is in **Past a hole that goes through** on top of that, so the whole tip comes out. When you type a depth yourself, the tick goes away, and the number counts for all the holes. A hole that goes on as a narrower one, as under the head of a screw, does not count as going through. Points and circles have no depth, and always use the number. Centre drills, chamfer mills and taps do not have this choice.
- The depth is to the full diameter or to the tip. A centre drill or chamfer mill can use the diameter at the surface.
- **Mill the hole in a spiral** goes round and down, and takes one round at the bottom. A tool that does not cut over the centre needs a hole to go down in, and NordCAM warns when a core would be left. In a hole more than twice as wide as the tool, a core is left in the middle. Use a larger tool, or **Rough (mill)**.
- A tap uses its own pitch, so the feed follows the speed.
- **The feed starts** lets a drill go down with rapid in a [hole that is already drilled](Turning#a-drill-in-a-hole-that-is-already-drilled).

### Several tools in the same holes

Put for example a centre drill, a drill and a tap in the process list, leave the places empty, select the holes or the whole model, and press **Do It**:

- A drill, a reamer or a spiral takes the holes with the diameter that it makes. A tap takes the holes that are drilled for it, or else those with the diameter of the thread or of the hole before it. The drill before the tap can be a little wider than the hole in the model.
- Tools that fit none of the holes, such as the centre drill or a smaller drill, go in all the holes that the other tools take.
- Holes with different depths or surfaces become operations of their own. Centre drills and chamfer mills take all the holes in the same surface in one operation, and start at the top of a hole with steps.
- The depth of a thread is always typed. Check it when the holes are not equally deep.
- The line at the bottom of the window tells which holes it was, for example "4 × ⌀8, depth 20".
- When none of the tools fit, the largest group that the tool goes down in is used. When the tool is wider than all the holes, the program says so, and makes nothing.
- When you open the operations again, each depth has a process of its own in the list, and **Redo** makes all of them.

**Add from the selection** leaves the depth and the surface as they are. When the new holes have another depth, the tick goes away, and the form tells you. Check the numbers, or make these holes in an operation of their own.

The simulation gives a red error when a tap has no hole to go down in, or when the hole is too narrow, or too short for the tip of the tap.

### Hole recipe: all the tools at once

The hole recipe finds the tools and works out the depths, and shows everything before it is made.

1. Select the model, some of its holes, or circles and points in the geometry.
2. Choose **Hole recipe…** in the **Machining** menu, or the **Hole recipe** button when you make a new process. When you select something else while the window is open, press **From the selection**.
3. Look at the list. Holes that are alike are together, and under them are the tools in the order they go. Choose what the holes are going to be: **Drill**, **Drill and ream**, **Drill and tap**, **Drill and mill a thread**, **Mill in a spiral** or **Leave out**. For a thread you also choose the size.
4. Press **Do It**, or **Put in the process list** to change something first. What is in the process list is replaced. Operations that are made already stay.

The rules at the top are for all the holes, and are kept for the next time:

- **Centre drill first** uses the widest centre drill that leaves no mark around the hole. It goes no deeper than the hole.
- **Chamfer the mouth, wider by** is how much wider the chamfer is than the hole or the thread, in diameter. 0.5 is a chamfer of 0.25. When the chamfer is drawn in the model it is made as it is drawn, and the chamfer mill must have the same angle. There is no chamfer under another hole or in a rounded mouth, and none when the tip of the mill would go into the bottom.
- **Past a hole that goes through** is how far the full diameter of the drill goes past the other side.
- **Room under a tap or a reamer** is from the tip of the tap to the bottom of the drilled hole. The recipe tells you when the hole is too short. In a hole that goes through, the drill goes further instead.
- **Pecks when deeper than** counts in diameters. 0 is never.

This is how the recipe chooses:

- The suggestion comes from the diameter and the tools in the part. **Check it**, because the model does not tell which holes have a thread or a fit:
  - With a reamer or a boring head of the same diameter, and a drill to go before it, the hole is drilled and reamed.
  - When the diameter is the one that is drilled for a thread that you have a tap for, the hole is tapped. 6.8 becomes M8, for example. A thread mill is only suggested when the hole is drawn with the diameter between the teeth.
  - Other holes are drilled. Without the drill, but with an end mill that fits and is long enough, they are milled in a spiral.
- A wider hole above a narrower one, as for the head of a screw, is milled in a spiral to be flat at the bottom. When it is deeper than it is wide, it can be reamed or tapped too. The narrow hole is drilled first, from the top.
- Holes that are alike but lie in different ways, for example with and without room for the head of a screw, have a line each. A hole all the way through a shaft is drilled from the side where it is widest.
- A groove inside a narrower hole is left out, because no tool gets to it.
- Without a drill for a thread, an end mill can take the hole in a spiral.
- A tool that is missing is named. That hole is not made then, but the others are. When only the centre drill or the chamfer mill is missing, the hole is made without it.
- Holes in the middle of the front are left out when the spindle can turn, because they are drilled with **Holes** in turning.
- Holes from circles and points have no depth, and a point has no diameter. Type the numbers on the line.
- When you open the window again with the same holes, your choices are as you left them. When something else is selected, the new holes are fetched.
- Holes that are made in the same way become one operation. Each tool does all of the holes before the next one starts: centre drill, drill, end mill, chamfer mill, and then tap and reamer.
- Speed, feed and coolant come from the tool and from your own start values, as when you make the process yourself.

The NC code is the same as when the processes are made one by one, but check the depths in the simulation before you run it.

## Contours

1. Put a milling tool and **Contour (mill)** in the process list.
2. Select connected geometry, or [faces, holes and edges on a model](Geometry-and-models#select-on-a-model). The plane follows from what you select. Of a whole pocket the bottom is used, and of walls or a hole alone the line at their foot.
3. The markers set start, end and side, as in [turning](Turning#markers). Click the arrow to change between climb and conventional milling, or choose the **Milling direction** in the window. On a closed shape the start and the end are at the same place. Drag the black one back along the shape to mill only a part of it.

| Group | Choices |
|---|---|
| Depth | Shared evenly, a last cut of its own, or your own depths such as `5; 9; 12`. A closed shape can go down in a spiral. See also [start above the surface](#start-above-the-surface). |
| Wall | Several cuts sideways, null cuts at the finished measure, stock left on wall and bottom |
| Outside corners | Rolled around, or run out to a point |
| Entry and exit | A line and an arc that are worked out to fit, or typed. A ramp along the shape replaces the plunge. A yellow text tells when it is steeper than the tool can take. With several depths the ramp goes on from the depth before. Radius compensation needs the entry at every depth, so the tool then cuts over to where the next entry starts before it goes deeper. |
| Radius compensation | G41 or G42, see [edge or centre of the cutter](Document-and-machine#edge-or-centre-of-the-cutter) |

When the cutter goes down at the same place more than once, it moves with rapid to 0.5 mm above where it has been before, and feeds on from there.

**Chamfers**: choose a chamfer mill, and type the width of the chamfer and how far the tip goes below it.

## Roughing

**Area** is inside the shape, around the shape out to the stock, flat over the shape or the whole stock, or [directly on the model](#clearing-directly-on-a-model). A shape inside another one is an island. Holes in a face that is milled are not islands.

- **Way of the tool**: rings from the middle or from the wall, or rows back and forth or one way, at any angle.
- **Open sides** have no wall. The tool goes past them and prefers to go down there. In drawn geometry the elements marked as **Air** are open, and the tool stays inside all the others. On a model, the sides of a face are open where nothing stands beside it. Tick **Sides at the edge of the stock are open** to open those too.
- **Way down**: automatic, spiral, ramp along the cut, straight down, or in a hole that is there. To fetch the hole, select it in the workspace and press **From the selection**. The window then says whether the tool goes down in it. With several rooms the hole is only for the room that it lies in, and the tool goes down in a spiral in the others.
- **Entry and exit along the wall**: tick them when this operation also finishes the wall. The last cut along the wall then starts and ends on an arc that touches it. Where there is no room, they are made smaller and NordCAM tells you.
- **Rest milling**: tick **Only what a larger tool left** and type the diameter of that tool, or tick **Only where stock is left** to take what the simulation says still stands after the operations before this one. On walls the simulation cannot see less than about 0.3 mm on a small workpiece, and over 1 mm on a very large one, so thinner than that is left there.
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

## Clearing directly on a model

![A model cleared in deep cuts, and then up in steps](images/model-clearing.png)

Choose **Area: Directly on the model** in **Rough (mill)** or **Dynamic (mill)**, and select the model. There is nothing to draw: NordCAM finds where the tool can be at each height, and which stock still stands there.

1. **Deep first.** The tool goes as deep as **Depth of each cut, at most** allows, but no deeper than its cutting edges are long.
2. **Then up again**, to every level place between the deep cuts, and in **steps where the faces lean**. A small step leaves less for the finishing. With 0 there are no steps.
3. **One place at a time.** A pocket is finished in all its heights before the tool moves to the next one.

- **Only a part of the model**: select some of its faces. The tool stays clear of the rest of the model too.
- **Boxed in**: select closed geometry, or edges on the model, together with the model. The tool stays inside, with its centre on the shape, or goes past it by its radius.
- **Heights**: all of them, or between two that you type.
- **Rest milling** needs no setting. Only what still stands of the stock is cut, so put a smaller tool after a larger one and use the same choices. **More than** sets how much has to be left before it is worth cutting.
- **Coordinate plane**: automatic looks for the direction that sees the most, and you can [lock it to a plane](#locking-to-a-coordinate-plane). A flat on the side of a flange can be milled from the front this way, with the side of the tool.
- The stock is what the operations before this one have left. Press **Redo** when you have changed them.

The C axis has to be locked. The holder is checked against the stock in the simulation, but not against the finished part.

## Milling on a model in 3D

![A bowl with a knob, milled in levels and rings](images/surface-milling.png)

**3D (mill)** follows the surfaces of a model with a ball nose, a corner radius or another milling tool that cuts with its end. It is for finishing: rough the part first.

1. Put a tool and **3D (mill)** in the process list.
2. Click the faces that are to be milled, or click three times to take the whole model. With nothing selected, NordCAM takes the finished part, or the only model there is.
3. Press **Do It**.

The tool rests on the whole model at every place, also when only some faces are chosen, so it does not cut into the rest of it. It stops where the chosen faces end.

- **Method**: levels where it is steep and a pattern on the rest, a pattern over everything, or levels everywhere. **Steep from** tells where the levels take over, and **Over each other** hides the line between them.
- **Pattern**: rows back and forth or one way, at any angle, or rings from the middle or from the outside.
- **Height of the ridges** sets the stepover and the height between the levels from the radius of the tool, and shows the ridges when you type a stepover. On a slope of 45° they are up to twice as high.
- **Only a part of the surfaces**: between two heights, or between two slopes, such as 0 to 5° for the level places.
- **A border around the work**: select closed geometry, or edges on the model, together with the model or its faces. The tool stays inside it, with its centre on it, or goes past it by its radius. A shape inside another is left out.
- **Only where stock is left** mills the places where the stock stands higher than a limit over the surface. NordCAM takes the stock as it stands after the operations before this one, so a small tool goes only where a larger one could not.
- **Coordinate plane**: automatic looks for the direction that sees the most of the chosen faces, in the front or at an angle from the side. You can also [lock it to a plane](#locking-to-a-coordinate-plane). With automatic, a border decides the direction.
- **Entry and exit** are arcs that touch the surface.

Cuts that only go through air are left out. NordCAM warns when the stock stands more than half the radius of the tool over the surface.

B and C stand still while the tool cuts, so surfaces that lean under themselves are not reached. The path is made of short lines, within 0.01 mm of the triangles that the model is divided into. How close the triangles are to the model is **Tolerance for curves from models** in the document.

> [!CAUTION]
> The holder is checked against the stock in the simulation, but not against the finished part. Simulate the operation and look at the holder in deep places.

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

## Tool check

Every milling process has **Tool check** under **Speed and coolant**. With **Check for a broken tool afterwards**, the tool is measured against the sensor of the machine, and the machine stops with an alarm when it differs too much.

- **Largest difference (E)** is how much the tool may differ. New processes start with the number in the [machine definition](Document-and-machine#machine-definition-mdd), 0.5 mm from the start.
- Operations in a row with the same tool get one check, after the last of them. Ticking one of them is enough. When they have different numbers, the smallest one counts.
- A tool that comes back after another one is checked again, where its operations are ticked.
- The tool goes home with the milling spindle and the coolant off and B at 0, is measured, and goes home again before the tool change.
- The check is not shown in the simulation, and it is not in the total time.

> [!IMPORTANT]
> The control only uses E when bit 1 of parameter K281 is 1. Otherwise it uses parameter K20, and it also does that when E is larger than K20.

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
