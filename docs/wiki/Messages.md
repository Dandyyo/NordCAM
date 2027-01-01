What the signs on the operations mean, and what to do. Hold the mouse over an operation to read its text. [Collision and other checks](Collision-and-other-checks#find-the-problem) tells how to find the place.

**Outdated** on an operation means that its toolpath is an old one. Press F5. See [Calculation](Processes-and-operations#calculation).

Messages not listed here say themselves what is missing, such as "Choose a tool."

## Collisions and the finished part

| Message | What to do |
|---|---|
| The tool cuts into the finished part. | Look at the place in the simulation. Usual reasons: a marker past the end of the shape, the wrong **Side of the shape**, or a tool that is too large. |
| The tool cuts … into the finished part. | The same, for milling and drilling. If it is meant, tick [It is meant to cut into the finished part](Collision-and-other-checks#milling-and-drilling-into-the-finished-part). |
| The chamfer / rounding / centre hole is larger than on the finished part, or the finished part has none. | Nothing, if you want it. Otherwise make it smaller. |
| The tool holder hits the workpiece. | Choose another holder or insert, rough away more first, or move the end marker. Check that the holder measures are right. |
| The holder hits the workpiece. The tool has to reach at least … further out. | Let the milling tool or the drill reach further out of its holder |
| The shank of the tool hits the workpiece. | The tool needs longer edges or a neck. A longer reach does not help. |
| The tool hits the chuck or the jaws. / The tool holder hits the chuck or the jaws. | Stop further out, let the stock stick out more, or use other jaws |
| The hole is smaller than the smallest one this bar can work in. | Use a smaller bar, or drill larger. Check **Smallest hole** in the tool. |
| Rapid move through the stock. | An operation before it is missing, or is turned off. Or the order is wrong. |
| The rapid move between the cut and the tool change goes through the stock. | Choose another [way in or out](Way-in-and-out), or remove the stock first |
| The way in / out that is chosen goes through the workpiece or the chuck. | Choose **Automatic**, or move your points |
| Past the end of the shape the tool cuts into the finished part. | Move the marker back |

## Speed and feed

| Message | What to do |
|---|---|
| The spindle speed is higher than the spindle can turn / the chuck is made for / the milling spindle can turn (MDD). | Lower the speed, or the **Largest spindle speed** of the process. Correct the limit in the [machine definition](Machine-definition) if it is wrong. |
| The spindle speed is higher than the largest one for this clamping. | The limit is in [Chuck and jaws](Chucks-and-jaws#largest-spindle-speed) |
| The feed is high for … Check that it is typed right. | Over 0.8 times the nose radius (never over 1.2 mm), over 10 % of the diameter of a drill, or over 15 % of the width of a grooving insert. The limits are estimates. |
| The depth of cut is more than two thirds of the cutting edge. | Check it |
| The cut is deeper than two thirds of the cutting edge in some places. | Rough it first. **Contour** takes all that is there in one cut. |
| Much more than a finishing cut comes off in one cut in some places. | The same, or lower the feed. The limit, 2.5 mm, is an estimate. |
| The cut goes so close to the centre that the C axis has to turn very fast there. | Mill with the C axis locked, or with a lower feed |

## Shapes, markers and models

| Message | What to do |
|---|---|
| The shape is not connected. Connect its features first. | [Connect](Draw-geometry) the lines where they meet |
| The front face of the part must be at Z0. | [Align the model](Import-and-align-a-model#align-it-with-the-spindle) |
| The outline crosses the centre line. / The outline must stay on one side of the centre line. | Correct the drawing |
| The machining limits leave no contour to cut. / The machining markers leave nothing of the shape. | Look at the markers and the limits in Z and X |
| Nothing to cut with these settings. / There is no material to rough here. / There is no stock left to machine. | Earlier operations have taken it, or the stock is too small. Check the stock and the limits. |
| The model was changed or removed after the shape was selected. | Select again, and press **Redo** |
| The shape was changed or is gone, so a marker is no longer on it. | Look at where the cut starts and ends, and press **Redo** |
| The model of this operation is gone. / The model has changed since the faces were selected. | Select again, and press **Redo** |
| The shape is at the second spindle. Choose that spindle in the process. | Change **Spindle** in the process |

## Turning

| Message | What to do |
|---|---|
| There is material left behind a shoulder. | Tick [Rough undercuts](Rough#settings), or rough it with another tool before the finishing cut |
| Inside turning needs a hole. Drill the stock first. | Put a [drilling](Drill-on-the-centre-line) before it, or give the stock a hole |
| The cut stops before the shoulder, because the whole edge of this insert would cut there. | Use an insert with another lead angle for the rest |
| The front edge leans forward, so more and more of it cuts at the end of each pass. | Use an insert with a larger lead angle, or a smaller depth of cut |
| The nose centre follows the shape, so the tool cuts its nose radius past it. | Only a reminder of your choice of [side](Markers-and-sides#the-side-of-the-shape) |
| There is stock outside the limit where the cuts start, so the first cut is deeper than the depth of cut. | Turn it off first, or move the limit |
| No free lead-in was found; the tool enters straight. | Look at the start in the simulation |
| A part of the way in or out goes through stock, so it is cut at the feed. | Only to know. Look at it in the simulation. |
| The entry / exit cuts into the shape. | Change its radius, angle or line |
| The corners stay sharp, … / A corner … stays sharp. | See [Sharp corners](Contour#sharp-corners) |
| There is no room for all the cuts, so there are fewer of them. | Use less between the cuts |
| The cuts before the stop take nothing, so there is nothing to measure. | Leave more in the operation before, or less between the cuts |
| There is no program stop before the last cut, so it cannot be measured. | Give the operation before a stop in [Operation data](Processes-and-operations#operation-data) |

## Grooves and cut-off

| Message | What to do |
|---|---|
| The insert is wider than the groove between the limits. | Untick the limits to follow the markers, or use a narrower insert |
| There is no material to groove here. Is the insert wider than the groove? | Check the insert, the markers and the order |
| The first cut is outside the diameter range of the face grooving tool. | Start somewhere else, or use another tool. The range is in the [tool](Turning-tools#grooving-tools). |
| The layers are deeper than the nose radius. | Use a full radius insert, and layers of 10 to 20 % of its width |
| Cut-off needs an end Z. | Tick **Finished face Z** |
| There is no edge to break at the finished face. Check its Z. | The chamfer finds no corner there |
| The chamfer is too large for what holds the part at the cut-off. | Make it smaller |

## Threads

| Message | What to do |
|---|---|
| The thread does not touch the workpiece. Check the diameter. | Outside it is the major diameter, and inside it is the hole |
| The insert is not made for this pitch. / … for another thread form. | Choose another insert, or correct the tool |
| The thread is deeper than the tooth of the insert. | Use a larger insert. Check **Height of the tooth**. |
| The threading insert hits the workpiece beside the tooth. | Use another insert, or a groove with more room |
| The thread ends before the shoulder, so that the insert goes clear. / There is no room for the threading insert before the shoulder. | Stop earlier, or make a groove |
| The run-in is shorter than one turn. | Make **Run-in** longer |
| The thread needs a start Z above its end Z. | Swap them |

## Holes

| Message | What to do |
|---|---|
| The centre drill goes deeper than its cone. | Make it shallower |
| The hole for the thread is missing, too narrow or not deep enough for the tap. | Drill first, or deeper |
| A hole lies beside the workpiece. | Check the places and the surface |
| The tool does not cut over its centre, … | Drill a hole first, or use a tool that cuts over the centre |
| The hole is more than twice as wide as the tool, so a core is left in the middle. | Use a larger tool, or [Rough (mill)](Rough-milling) |
| There is no hole to start in here, so the drill starts at the surface. | Check the order, or start **At the surface** |
| The drill must start over the bottom of the hole. | Make the **Start depth** smaller |
| The drill is so thin on this large workpiece that the simulation cannot see … | Check the start depth yourself |

## Milling

| Message | What to do |
|---|---|
| Y is outside the travel of the machine. | Turn the C axis instead, or mill [while the C axis turns](Milling#milling-while-the-c-axis-turns) |
| The face looks away from the front, so the tool cannot reach it from this spindle. | Do it from the other spindle |
| The stock stands higher than the surface here, so the work starts up at the stock. | Only to know. Face it off first if you want. |
| The shape has to be closed to clear an area. / Select closed shapes … | Connect the geometry all the way round |
| The tool is too large for a hollow radius in the shape, and leaves material there. | Use a smaller tool |
| There is no room for the tool in this area. / The tool is too large for a part of the area. | Use a smaller tool for the rest |
| The stepover is wider than the flat bottom of the tool, and leaves ridges. | Use a smaller stepover |
| The depth of cut is limited to the length of the cutting edges. | Only to know |
| The entry or the exit goes into the shape. | Make them smaller, or move the start |
| G41 and G42 need a straight line in the entry and in the exit, and there is no room for one here. | Move the start, or turn off radius compensation |
| G41 and G42 cannot be used while the tool ramps back and forth on an open shape. | Use one of them, and not both |
| There is nothing left to mill here. / There is nothing left here that the tool can reach. | An earlier operation has taken it, or the tool goes beside the workpiece |
| The stock stands more than half the radius of the tool over the surface in some places. | Rough it first |
| A tool with a sharp corner leaves steps where the surface leans. | Use a ball mill or a corner radius |
| The cutter is large for this thread, and makes the groove wider than its own tooth. | Use a smaller one, or check with a gauge |
| The pitch of the thread mill is not the pitch of the thread. | Change the tool or the thread |
| The shape lies in another plane / Some of the places lie in another plane than the one the operation is locked to. | Choose another [coordinate plane](Milling#lock-to-a-coordinate-plane), or **Automatic** |

## Two spindles

| Message | What to do |
|---|---|
| The part is not in this spindle here. | Put [Utility](Two-spindles#move-the-part-with-utility) before it, or change the spindle of the operation |
| There is already a part in the spindle that receives. | Turn off the stock of its own in the document |
| Choose a chuck for both spindles in the document first. | See [Chucks and jaws](Chucks-and-jaws) |
| Both chucks hold the part … | Make a cut-off the next operation, on the spindle that gives the part |
| The cut-off does not go all the way through, and both chucks hold the part. | Give a smaller **End diameter** |
| Another tool in the program has the same number and suffix. | Give one of them another number |

## Files

| Message | What to do |
|---|---|
| The STL file has more than 60000 triangles. | Save it with a coarser mesh, or use STEP |
| The STEP / IGES / BREP file could not be read. | Export it again from the other program. STEP is the safest. |
| Could not read the machine definition … | Copy the `.mdd` file to the folder `mdd`, or choose another machine |
| The coolant is not in the machine definition (MDD). | Choose another in the process, or add it |

Messages from the post processor are in the [Post reference](Post-reference#error-messages).
