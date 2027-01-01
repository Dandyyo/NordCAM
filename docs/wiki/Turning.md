## Processes

| Process | What it does |
|---|---|
| **Rough** | Removes the stock outside the shape in many cuts, along the part or on the face |
| **Contour** | Follows the shape in one cut, or in several, see [Several cuts](#several-cuts-and-a-stop-to-measure) |
| **Groove** | See [Grooving](Grooving) |
| **Thread** | Outside and inside, tapered and with several starts, with the thread cycle of the machine (G276) or written out |
| **Holes** | Drills along the centre line, also with a centre drill |
| **Cut off** | Parts the workpiece off |
| **Add G-code** | Your own lines between the operations |
| **Utility** | Moves the part to the other spindle, see [Two spindles and chucks](Two-spindles-and-chucks) |

Double-click an empty place in the process list to choose one. You can also open **Machining** and drag a function and a tool to the same place.

## Turning directly on a model

![Toolpaths on a model](images/toolpaths-on-model.png)

The model must be aligned with the spindle, with the front at Z0.

- **The whole model**: click it three times. Outside tools follow the outside, and inside tools follow the hole.
- **A hole with a bottom** that is drilled first: the cone of the drill is cut too. The back of the bar then often meets the cone on the other side, and the program says that the holder hits the workpiece. Take the cone first with a flat drill or an end mill, or stop in front of it with **End Z**.
- **Only some faces**: click the faces, with Ctrl for more. The markers are set around them. See [Select on a model](Geometry-and-models#select-on-a-model).
- The operation remembers the model. If the model changes, the shape is calculated again, but start and end in Z stay until you press **Redo**.
- The model also becomes the finished part, unless you have already chosen one.

A shape that starts behind the front leaves the material in front of it alone. If some of it still stands there when the tool comes, it is cut with the feed, and the operation gets a yellow sign.

## Markers

The blue line between the markers is what will be cut. **White is the start, black is the end.** They follow the way the tool goes, however the shape was drawn:

| Work | From the start to the end |
|---|---|
| Outside | From the front towards the chuck |
| Inside | From the opening inwards |
| Facing | From the outside in to the centre |

| Handle | What it does |
|---|---|
| Square | Moves the marker to another line or arc |
| Circle on the marker | Moves the point along the line, also past its end |
| Arrows at the start | The direction. The blue one is used. Click the other to turn the cut around (Rough and Contour). White and black then change places. |
| Large circles beside the shape | Which side the tool runs on. The blue one is chosen. |

- Each marker is dragged by itself. If you drag one past the other, the other one moves on to the next corner, so white is still the start.
- **Put the markers back**: right-click the shape to begin again with the places they had first.
- **A closed shape**, such as the section of a ring, and a model are cut on one side: the outside, the hole or the front face. Drag the markers on around the shape to include more.
- **In a hole** in a model or a closed shape, the end marker stands where the smallest diameter ends. Clearance behind it is included, but a room that is more than 6 mm larger in diameter is not. In **Groove** the markers go to the bottom of the hole.
- **Facing a ring** goes on to the centre when the stock is solid, and stops at the hole when the stock has one. A shape that starts behind Z0 is only faced between the markers. A groove splits the face, and **Contour** then cuts the part with the markers.
- **With a number**: right-click and choose **Move the start point to…** or **Move the end point to…**. A positive number goes past the end of the line, and a negative one stops before it.
- **Past the centre**: in facing, a number on the end point says how far the tool goes past the centre line.
- Limits you type in **Start Z** and **End Z** go before the markers. **End Z** is where the tip of the insert stops.
- A contour stops at the end marker. If the marker is in the corner at a shoulder, the shoulder is not cut. Move the marker up to include it. Where the shape goes down into a neck between the markers, the insert follows it as far as its angle allows, and the operation tells what is left.
- Facing without a limit stops at the front face.
- When there is stock outside a limit where the cuts of **Rough** start, the first cut is deeper than the depth of cut, and the operation turns red. Turn it off first, or move the limit.

The insert must be able to cut in the direction you choose. Otherwise material is left standing. When the insert leans forward (a small lead angle), the cuts of **Rough** stop before a shoulder where the whole edge would have cut. **Rough** does not tell you, so look at the workpiece in the simulation.

## Side of the shape

**Side of the shape** decides where the nose of the tool runs:

| Choice | Result |
|---|---|
| **Beside the shape** | The normal choice. The finished size is the shape. |
| **Nose centre on the shape** | The tool cuts one nose radius past the shape |
| **Inside the shape** | In facing. The tool cuts twice the nose radius past the shape. |

## Way in and out

**Rough**, **Contour** and **Groove** have a box called **Way in and out**. It decides how the tool goes from the tool change to the cut, and from the last cut to where it can go home. The two are chosen separately:

| Choice | How the tool goes |
|---|---|
| **Automatic, clear of the work** | The normal choice. NordCAM finds a way where neither the insert nor the holder meets the workpiece or the chuck. |
| **X first, then Z** | In: X goes to the diameter of the cut in front of the part, then Z goes in. Out: X goes out first. |
| **Z first, then X** | In: Z goes to its place outside the part, then X goes in. Out: Z goes out in front of the part first. |
| **Straight, X and Z together** | Both axes move at once from a place in front of the part and outside it |
| **Own points** | The tip goes through the points you give |

**Own points** start with the way the toolpath has now, so you change only what you want. Type X and Z, or drag the yellow (in) and red (out) squares in the picture. A point snaps to the X or Z of the point next to it, so that one axis moves at a time. Press **Redo** afterwards. **From the toolpath** takes the points from the toolpath again.

- On the way in, Z is in place before X comes in to the first point. After the last point the tool goes straight to the cut.
- On the way out, X goes home from the last point, and then Z.
- A chosen way is run as it is. The operation turns red when the insert or the holder meets the workpiece or the chuck. Holders are only checked when their measures are typed in the tool.
- When X and Z move together in rapid, the machine may not follow a straight line. Leave room, or move one axis at a time.

Between the cuts NordCAM always finds the way itself.

Boring bars and face grooving tools come in from the front and go out there, and never around the back of the part. This holds also when no chuck is chosen, and when the holder has no measures. Own points that go another way turn the operation red.

Stock that would be in the way of the holder later in the cut is cut away at the feed on the way in, and the operation has a note about it.

## Entry and exit

**Own entry** and **Own exit** are an arc and a line onto the shape and off it, with a radius, an angle and a length. The arc is tangent to the shape, and radius 0 gives only a line. Without a tick, NordCAM finds the shortest free way. The operation turns red when they cut into the shape.

They are for **Contour**, and for the finish cut in **Rough** and **Groove**. In a groove that is finished from both walls, each wall gets them.

## What the lines show

Toolpaths are drawn where the insert **touches the part**, so a finishing cut lies on the geometry. The NC code and the coordinates in the simulation are for the measured point of the tool, which is somewhere else on arcs and slopes.

## Threads

Choose the thread form and a standard thread, or type your own measures. The diameter is the major diameter outside, and the hole inside. **Calculate** fills in the depth.

With **Diameter from the selected shape**, the window reads the shape as soon as it is selected. It tells which standard thread it is, such as M20x1.5, where the bottom of the thread gets, and the core. When no standard thread has this pitch, it says so in yellow. **Cutting speed** and **Spindle speed** follow each other, and the spindle speed follows the diameter until you type it yourself.

The thread cycle returns to the X where it started, so the start must be clear of the stock. Left-hand turned threads are not supported.

- **Run-in** is how far in front of the thread the tool starts, so that the axis is up to speed when the insert meets the work. Automatic is the clearance, and at least two turns of the thread. The line below shows how long it gets, and the feed per minute. A run-in of less than one turn turns the operation red.
- **Smallest cut** and **Steeper than the flank** are for threads that are written out, without the cycle of the machine. The smallest cut keeps the roughing cuts from being so thin that the insert rubs. The finishing cut is as thick as the finishing allowance. With 0.5 to 1° steeper than the flank, the back edge cuts a little too.

## Several cuts and a stop to measure

**Number of cuts** in **Contour** takes the shape in several cuts:

- **Cuts to the finished size** is how many, and **Between the cuts** is how much there is between them, straight out from the surface. With 0.1 mm the last cut takes 0.2 mm on the diameter. The cuts come on top of what the operation leaves. The operation before must leave more than this, or the cuts before the last one go through the air. Where there is no room for all of them, such as in a groove, there are fewer, and the operation says so.
- **Extra cuts at the finished size** makes the last cut again. It takes what is left because the tool or the part has bent.
- **Stop to measure before the last cut** makes **Do It** give two operations: the cuts before the last one, and the last cut. Between them the tool goes home, the spindle stops, and the program stops with M0. The program writes which diameters to measure and how much the last cut takes, and the tile shows the same diameters when the mouse is over it. If the size is wrong, correct the offset of the tool at the machine and go on. The tool is called again after the stop, so the new offset is used. To make the stop optional (M1), right-click the operation and choose **Operation data…**. The spindle stops then too.

The diameters are those of straight cylinders longer than 1 mm. On the face, and on shapes with only tapers and arcs, the program only writes how much the last cut takes. A surface where there was nothing to cut before the stop is left out, and the operation gets a yellow sign.

With several shapes there is one stop for all of them. If you deactivate or delete the operation that has the stop, the other one tells that it is missing.

## Sharp corners

**Sharp corners** in **Contour** and **Rough** gives the sharp corners of the shape a **Chamfer 45°** or a **Radius**, without drawing it. **Size** is how much the chamfer takes along each side of the corner, or the radius. In **Rough** it is done by the **Finish pass along the shape**.

- It is for corners that point out of the material, outside, in holes and on faces, and only between straight lines. A corner at an arc stays as it is.
- Corners less sharp than 110° stay as they are. A chamfer that is already drawn is therefore left alone.
- Where the shape goes down again behind the corner, such as at the back of a flange, it stays sharp.
- The corner at the front of the part is broken also when the start marker is on it. To keep it sharp, move the start marker a little in along the line, or type a **Start Z** behind it.
- Other corners have to be between the markers, with room for the nose radius in front of them. The operation tells when a corner is too close to the start. The corner where the end marker is stays sharp.
- In facing it is the edges on the face that are broken. The one at the outside belongs to an outside contour.
- The chamfer takes the same along both sides, so it is 45° only when the corner is square.
- **Rough** does not break corners behind a higher part of the shape, such as in a groove. Use **Contour** for those.
- When there is no room for the chamfer, or the insert only gets to a part of the corner, the operation says so.
- The comparison with the finished part takes the broken corners as right when the operation leaves no finish stock.
- Grooving inserts don't have the choice. It has not been tried on the machine, so dry-run it the first time.

## Long chips

**Break the chips** in **Rough** and **Contour** makes the insert let go of the work so often that the chips stay short. It is off from the start.

- **Longest chip** is in metres. How far the tool goes before it lets go follows from the feed and the diameter, so it is more often on a large diameter. The line below shows how often it is at Ø50.
- **Retract that breaks it** is how far the insert goes back and out before it feeds in again.
- In **Contour** it can leave a mark in the surface for each time.
- Grooving inserts break the chips in their own way in [Groove](Grooving), so they don't have the choice.

The code for several cuts, the stop and the broken chips has not been tried on the machine, so dry-run it the first time.

## Cut-off

**Before the part comes loose** decides what happens at the end of the cut:

- **Slower in the last** is how much of the way in has a lower feed, in radius. It counts from where the part comes loose: the end diameter, or the hole when there is one. **Feed there** is how many per cent of the feed is left. The usual is 4 mm and 50 %, also with pecks.
- **Largest spindle speed there** keeps the spindle from turning too fast when the part comes loose. The speed is constant (G97) until the tool is out again.
- **Chamfer on the finished part** breaks the edge at the finished face at 45°. The insert cuts a little deeper than the chamfer, goes out, cuts the chamfer with its corner, and then cuts the part off. A large chamfer is taken in several cuts. The comparison with the finished part takes the chamfer as right, also when it is not drawn.

The code for the lower speed and the chamfer has not been tried on the machine, so dry-run it the first time.

## Holes

Type **Depth to the tip** or **Diameter at the front** for a centre drill, and the other number is worked out.

With **Peck** you choose what the drill does between the pecks. **All the way out** gets rid of the chips in a deep hole, and **Short retract** only breaks the chip and is faster. The pecks are written out one by one in the program.

### A drill in a hole that is already drilled

**The feed starts** decides where the drill goes from rapid to feed. It is in **Holes** and in [Holes (mill)](Milling#holes), but not for centre drills, tapping, reaming and spirals.

| Choice | Where the feed starts |
|---|---|
| At the surface | The usual one |
| Where the hole ends | Found from the operations before this one, also with another point angle. It follows when you change them. With several holes, the shallowest one counts. Without a hole the drill starts at the surface, and the operation says so. |
| At a depth | The **Start depth** you type, to the tip, from the same surface as the depth. The operation turns red when the hole is too shallow or too narrow. |

The rapid stops the **Clearance** before that depth. In **Holes**, only holes made by turning operations count, so a hole made with the milling spindle on the centre line is not seen. On a large part a thin drill cannot be followed in the simulation, and the operation says so. With pecks that go all the way out, the drill still leaves the hole for every peck. The code has not been tried on the machine, so dry-run it the first time.

> [!NOTE]
> Drilling into the finished part is found when the finished part is a model. When it is drawn, check the diameter and depth of the hole yourself.
