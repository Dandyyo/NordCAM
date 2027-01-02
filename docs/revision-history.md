# NordCAM revision history

What changed in NordCAM, from the first version until now. The newest revision is at the top.

**No NC code from NordCAM has been tested on the machine yet.** Dry-run the first program after every revision marked *Yes* under **NC code**. Those revisions can change toolpaths or posted code, so operations calculated again may give other numbers than before.

| Rev. | Date | Summary | NC code | Source |
|---:|---|---|:---:|---|
| [68](#rev-68) | 2027-01-02 | Corners, feed, holder and one spiral in rough milling, and circles, both ways and the way down in dynamic milling | Yes | PR 57 |
| [67](#rev-67) | 2027-01-02 | Finishing cut, order, sharp corners, thin and leaning walls in contour milling, and G61.1 in all milling | Yes | PR 56 |
| [66](#rev-66) | 2027-01-02 | More ways to rough in turning, for round inserts and castings, and a stop for a new insert | Yes | PR 56 |
| [65](#rev-65) | 2027-01-02 | Only the operation you work on is calculated, the toolpaths are kept in the file, and better start values on the floor of a pocket | Yes | PR 55 |
| [64](#rev-64) | 2027-01-01 | The program can be built on Windows again | No | PR 54 |
| [63](#rev-63) | 2027-01-01 | Milling tools can be checked for breakage before the tool change | Yes | PR 52 |
| [62](#rev-62) | 2027-01-01 | Windows that show the measures and work out the numbers | No | PR 51 |
| [61](#rev-61) | 2027-01-01 | All the code read through, and 108 errors corrected | Yes | PR 51 |
| [60](#rev-60) | 2027-01-01 | The way in and out of a turned cut: automatic around the work, or chosen | Yes | PR 50 |
| [59](#rev-59) | 2027-01-01 | Hole recipe: all the tools for the holes at once | No | PR 49 |
| [58](#rev-58) | 2027-01-01 | Your own start values for new processes | No | PR 49 |
| [57](#rev-57) | 2027-01-01 | Tools keep cutting data for each material | Yes | PR 49 |
| [56](#rev-56) | 2027-01-01 | Holes as deep as in the model, a sign when the model was changed afterwards, and quicker down in contour milling | Yes | PR 49 |
| [55](#rev-55) | 2027-01-01 | Sharp corners get a chamfer or a radius in contours and roughing | Yes | PR 49 |
| [54](#rev-54) | 2027-01-01 | Contours in several cuts with a stop to measure, and turning that breaks long chips | Yes | PR 49 |
| [53](#rev-53) | 2027-01-01 | Cut-off with lower speed and a chamfer, short pecks in drilling, and run-in and smallest cut for threads | Yes | PR 49 |
| [52](#rev-52) | 2027-01-01 | Sums in number fields, and Do It and Redo that say what they do | No | PR 49 |
| [51](#rev-51) | 2027-01-01 | Position, feed, speed and time in the simulation, keys for it, and how far a tool has to reach out of the holder | No | PR 49 |
| [50](#rev-50) | 2027-01-01 | Milling and drilling are checked against the finished part, and a problem leads to its place in the simulation | No | PR 49 |
| [49](#rev-49) | 2027-01-01 | Programs changed by hand are not written over, and a program that is older than the part is marked | Yes | PR 49 |
| [48](#rev-48) | 2027-01-01 | Unsaved work comes back after a crash, earlier versions and recent parts | No | PR 48 |
| [47](#rev-47) | 2027-01-01 | Yellow warnings, and the largest speed of the spindle, the chuck and the clamping | No | PR 47 |
| [46](#rev-46) | 2027-01-01 | A drill can start to feed down in a hole that is already drilled | Yes | PR 46 |
| [45](#rev-45) | 2027-01-01 | The start and end markers follow the way the tool goes, also inside and in facing | Yes | PR 45 |
| [44](#rev-44) | 2026-12-31 | A small window shows how far the calculation has come | No | PR 44 |
| [43](#rev-43) | 2026-12-31 | The lock to a coordinate plane holds for all drilling and threading | Yes | PR 43 |
| [42](#rev-42) | 2026-12-31 | Locking the milling processes to a coordinate plane | Yes | PR 42 |
| [41](#rev-41) | 2026-12-31 | Clearing directly on a model, open and closed shapes in milling, cutting data that was forgotten | Yes | PR 41 |
| [40](#rev-40) | 2026-12-31 | Smoother simulation, and the fast graphics card | No | PR 40 |
| [39](#rev-39) | 2026-12-31 | Safer rapid moves between the cut and the tool change | Yes | PR 39 |
| [38](#rev-38) | 2026-12-31 | Milling on a model in 3D | Yes | PR 38 |
| [37](#rev-37) | 2026-12-31 | Selecting faces, holes and outlines on models | Yes | PR 37 |
| [36](#rev-36) | 2026-12-31 | Dynamic milling opens up in one spiral, then takes the corners one by one | Yes | PR 36 |
| [35](#rev-35) | 2026-12-31 | Dynamic grooving opens the middle first and takes the corners last | Yes | PR 35 |
| [34](#rev-34) | 2026-12-31 | Operations can be deactivated and activated again | Yes | PR 34 |
| [33](#rev-33) | 2026-12-31 | Milling no longer goes with rapid into stock over the surface | Yes | PR 33 |
| [32](#rev-32) | 2026-12-31 | Milling can start above the surface, entry and exit in roughing | Yes | PR 32 |
| [31](#rev-31) | 2026-12-31 | Milling while the C axis turns, G12.1 and G7.1 | Yes | PR 31 |
| [30](#rev-30) | 2026-12-31 | The program no longer hangs when it is closed | No | PR 30 |
| [29](#rev-29) | 2026-12-31 | Milling with the head tilted | Yes | PR 26 |
| [28](#rev-28) | 2026-12-31 | Dynamic milling, faster simulation of milling | Yes | PR 25 |
| [27](#rev-27) | 2026-12-31 | Thread milling, inside and outside | Yes | PR 24 |
| [26](#rev-26) | 2026-12-31 | Roughing with the milling spindle: pockets, open sides, facing, rest milling | Yes | PR 23 |
| [25](#rev-25) | 2026-12-31 | Contours with the milling spindle, chamfers, radius compensation | Yes | PR 22 |
| [24](#rev-24) | 2026-12-31 | Holes with the milling spindle, simulation of milling | Yes | PR 21 |
| [23](#rev-23) | 2026-12-31 | Milling tools | No | PR 20 |
| [22](#rev-22) | 2026-12-31 | More machines, a Fanuc milling machine, rectangular stock | No | PR 19 |
| [21](#rev-21) | 2026-12-31 | Drawn jaws, dynamic grooving, centre drills, side of the shape, simulating one operation | Yes | PR 18 |
| [20](#rev-20) | 2026-12-31 | Toolpaths drawn on the geometry, fewer false alarms | No | PR 15 |
| [19](#rev-19) | 2026-12-31 | 75° holders for C inserts, facing, outside and inside | Yes | PR 14 |
| [18](#rev-18) | 2026-12-30 | Rapid and shoulder fixes, inches, library, job report, clearer markers | Yes | PR 12 |
| [17](#rev-17) | 2026-12-30 | Machine definition as a file, first zip files | No | PR 10 |
| [16](#rev-16) | 2026-12-30 | Logo and program icon | No | PR 7 |
| [15](#rev-15) | 2026-12-30 | Face grooves in parts with a hole, inserting operations | Yes | PR 6 |
| [14](#rev-14) | 2026-12-30 | Contour finishes grooves with a grooving insert | Yes | PR 5 |
| [13](#rev-13) | 2026-12-30 | Finish pass alone follows the groove | Yes | PR 3, PR 4 |
| [12](#rev-12) | 2026-12-30 | Outside, inside and face grooving with one kind of tool | Yes | PR 2 |
| [11](#rev-11) | 2026-12-30 | New look, automatic builds on Linux and Windows | No | PR 1 |
| [10](#rev-10) | 2026-12-30 | Work on both spindles, new transfer codes | Yes | `3ececdc` |
| [9](#rev-9) | 2026-12-30 | Two spindles, chucks and jaws, home position, part transfer | Yes | `f7ebba8` |
| [8](#rev-8) | 2026-12-30 | Markers past the shape, entry and exit, process groups | Yes | `c96be13` |
| [7](#rev-7) | 2026-12-30 | Turning directly on models | Yes | `4d39a62` |
| [6](#rev-6) | 2026-12-30 | Collision check of the tool holder | No | `f814cea` |
| [5](#rev-5) | 2026-12-29 | New threading and tool dialog | Yes | `3da6c6d` |
| [4](#rev-4) | 2026-12-29 | Facing stops at Z0, dimensions with the mouse | Yes | `6a10efb` |
| [3](#rev-3) | 2026-12-29 | Selecting geometry with the mouse | No | `685c517` |
| [2](#rev-2) | 2026-12-29 | New interface, connected geometry, machine definition | Yes | `61aaea3` |
| [1](#rev-1) | 2026-12-29 | First version | New | `87a410e` |

## Rev. 68
2027-01-02 · [PR 57](https://github.com/Dandyyo/NordCam/pull/57)

Everything here is off from the start, so operations from before give the same program.

- **Added:** **Rough (mill)** and **Dynamic (mill)** have a tab **Corners and feed**.
- **Added:** In **Rough (mill)**: lower feed in a full cut and in corners, rounded corners in the rings and the rows, and rows that roll in from outside.
- **Added:** Two new ways of the tool: **Rings in one spiral**, and **Straight down, side by side** for deep places.
- **Added:** In **Dynamic (mill)**: circles in narrow slots, cuts both ways from an open side, feed in small steps, and a limit for how long the way back is down in the cut.
- **Added:** In both: a tool that stays away from the walls where the holder would hit them, a higher start for the first cut, and another speed in the spiral down. The posts have a new block for the speed, `mill_speed`. Own copies of a post need the block before they can write it.
- **Added:** On a model: more feed on the thin steps on the way up, and steps that are too low are left.
- **Added:** The dialog shows the angle in the cut, the chip, what is removed and an estimate of the power. With a high feed cutter it suggests the depth and the feed.
- **Added:** **Mill what is left with a smaller tool** in the menu of an operation.

None of it has been tried on the machine, so dry-run the first programs that use it.

## Rev. 67
2027-01-02 · [PR 56](https://github.com/Dandyyo/NordCam/pull/56)

Everything here is off from the start, so operations from before give the same program.

- **Added:** **Smooth the path** in every milling process, with G61.1 and the number behind P on the Integrex. It ends with G64, and is never written in turning. The codes and the numbers are in the machine definition, on a tab **Smoothing**, so a machine with another control gets its own. Posts need nothing for it. A definition of the Integrex from before gets the codes by itself.
- **Added:** **Contour (mill)** has a tab **Order and finishing**: a finishing cut with its own stock and feed, once at the full depth or at every depth, all the depths before the next cut sideways, cuts both ways along an open shape, and a longer start and end.
- **Added:** Only the corners and narrow places that a larger tool left.
- **Added:** Thin walls, cut alternately from each side, and walls that lean, without a model.
- **Added:** Outside corners that stay sharp, with a loop in the air. Own feed on the way in and out. Less than 0 can be left on the wall.
- **Added:** A yellow sign when the tool touches the wall over more than three times its diameter.

None of it has been tried on the machine, so dry-run the first programs that use it.

## Rev. 66
2027-01-02 · [PR 56](https://github.com/Dandyyo/NordCam/pull/56)

Everything here is off from the start, so operations from before give the same program.

- **Added:** **Rough** in turning has a choice of how it cuts. **Dynamic** takes thin layers that roll in and out of the work, for round inserts. **Follows the shape** is for castings and forgings.
- **Added:** **Cut both ways**, for round and neutral inserts.
- **Added:** **Slope every other layer**, so that the insert does not get a notch where the surface of the work meets it.
- **Added:** **Faster feed for thin chips** for round inserts, from the depth of cut.
- **Added:** **Stop for a new insert** after a length or a time in the cut. The tool goes home, the program stops with M0, and the cut goes on from the same place. The Mazak post has a new block for it, `insert_change`. Own copies of the post need the block before they can write the stop.
- **Added:** A yellow sign when a round insert cuts deeper than a quarter of its diameter, and when an insert without clearance on the way back is to cut both ways.

None of it has been tried on the machine, so dry-run the first programs that use it.

## Rev. 65
2027-01-02 · [PR 55](https://github.com/Dandyyo/NordCam/pull/55)

- **Changed:** A change calculates only the operations it was made in. Before, all of them were calculated again each time. Operations after it, which were made from a workpiece that is another one now, keep their toolpath and are marked **Outdated**.
- **Added:** **Calculate the outdated operations** in the **Edit** menu (F5), in the menu of an operation, and as a link below the operations. **Post** asks first, and calculates them, before it makes a program. An outdated toolpath never gets into a program.
- **Changed:** The toolpaths are saved in the file of the part, also the outdated ones, and are there at once when it is opened again. They are calculated again when the file, the machine or the way NordCAM calculates has changed since. The files get larger.
- **Changed:** **Contour (mill)** on the floor of a pocket, or at the foot of a wall on a model, starts on the free side of the wall and goes down to its foot. Before, it started on the surface and outside, and went below the floor.
- **Changed:** When the floor has islands, each of them gets the side that is free: inside the walls and outside the islands. Holes in the floor, and shapes too small for the tool, are left out. The status bar says so. Before, they became operations with errors, which stopped **Post**.
- **Added:** **Rough** says when it leaves material behind a shoulder because **Rough undercuts** is off.
- **Added:** **Contour** in turning says when it takes much more than a finishing cut in some places. It turns red when a cut is deeper than two thirds of the cutting edge.

Operations made before this keep the numbers they have. Look at the side and the depth of contours on a model when you make them again, and dry-run the program.

## Rev. 64
2027-01-01 · [PR 54](https://github.com/Dandyyo/NordCam/pull/54)

- **Development:** The program can be built on Windows again. A name in the code for roughing was one that Windows uses itself, so the build stopped. Nothing works differently, and the programs are the same as before.

## Rev. 63
2027-01-01 · [PR 52](https://github.com/Dandyyo/NordCam/pull/52)

- **Added:** Every milling process has a tick for a tool check, and a field for the largest difference, which is E on the G136 line. Operations in a row with the same tool share one check, after the last of them. A tool that comes back later is checked again.
- **Added:** The codes of the check are in the machine definition: M283, G136 and M284 for the Integrex i-450H S. A definition of that machine from before gets them by itself.
- **Added:** The Mazak post has a block `mill_check`. The milling spindle and the coolant go off, the tool goes home and B goes to 0 before the check, and the tool goes home again afterwards. Operations without the tick give the same program as before.

The lines are built like those in a program that runs on the machine, but they have not been tried from NordCAM, so dry-run them. The control only uses E when bit 1 of parameter K281 is 1.

**Files saved with this revision cannot be opened in an older one.** They answer that the file was made with a newer version. Older files open as before. Own copies of the Mazak post need the new block before they can write a check.

## Rev. 62
2027-01-01 · [PR 51](https://github.com/Dandyyo/NordCam/pull/51)

How you work with the program is the same. The windows tell more about what the numbers do.

**Tools**
- **Added:** The picture of a tool has its measures. A measure lights up while you are in its field, and a click on it goes to the field. **Whole tool** shows the holder too.
- **Added:** A tool that is changed to another kind or form gets its measures back when you change it back.
- **Added:** The window tells when another tool has the same number and suffix, when the spindle turns the other way than for the other tools of the kind, when a boring bar has no room for a groove that deep, and which operations use the tool.
- **Added:** The measures, angles, spindle direction and holder of a tool are shown where tools are chosen, and in the balloon of its tile.
- **Changed:** The cutting data says what is depth and what is sideways, and shows the spindle speed and the feed in a minute.
- **Added:** A tool that gets another T number when it comes from the library or with operations and processes, is told in the status line and in the balloon of its tile.
- **Changed:** The library is sorted by tool number, and marks the tools that the part has already.

**Turning processes**
- **Added:** Rough, Contour, Groove, Thread, Holes and Cut off have a picture with the measures of the process.
- **Added:** Limits that are not typed show in grey what the markers on the shape give. The tick starts with that number.
- **Changed:** The extra stock in X and Z is on one line, so the window takes less room.
- **Added:** Thread reads the shape when it is selected, and tells which standard thread it is, where the bottom gets, and the core. The cutting speed and the spindle speed of threads and drills follow each other.
- **Added:** How deep the point of a drill gets, how high the ridges are with this nose and feed, how much the last cut takes, and from which diameter the largest spindle speed takes over.

**Milling processes**
- **Added:** With the depth set to automatic, Contour and Rough show the depth and the surface as they become for what is selected. What was typed comes back.
- **Added:** Rough and Dynamic can take the hole to go down in from the model, and tell whether the tool fits in it.
- **Added:** A yellow text when a ramp is steeper than the tool can take, and when the speed in the tool is for all materials and far above the estimate for this one.
- **Changed:** Rotation shows the angles that the C axis goes to. "Direction" is called **Milling direction** or **The tool comes**, after what it means.

**Document, chucks and machine**
- **Added:** The picture of the stock has its measures, and the window says how long to cut the bar and about what it weighs.
- **Added:** The chuck window tells how far the stock sticks out of the jaws, and has the measures in the picture. It shows no numbers for a chuck that is off.
- **Added:** The home position is shown as the lines in the program, with a warning when the number is larger than the travel of the machine.
- **Changed:** Codes that are written wrong in the coolant table are marked and explained. Before, they were left out without a word. The chuck table has units in its headings.
- **Changed:** The picture of a drawn jaw has the depths, and the step that holds the work stands out.

**Operations, simulation, post and report**
- **Changed:** Operation tiles show the name of the tool when there is no comment, and say **Second spindle** instead of "· 2". The right-click menu is in groups.
- **Changed:** The operation and process lists show the values that are used, with units. Before, they showed the turning feed and a depth of cut for milling, drilling and threads too.
- **Added:** The comparison goes to the place with the most left or the deepest cut when it is clicked.
- **Changed:** The notes in Post are gathered, one line for each, with the errors first and numbers that lead to the operation. The text in Post is that of the file above it.
- **Added:** The job report has the zero point, how far the stock sticks out of the jaws, the time for all the parts, what is needed to set up each tool, and a picture with the whole part in it.
- **Changed:** New process says which tool is needed when none fits, instead of an empty box.

**Geometry and workspace**
- **Changed:** The cube in the corner names the sides as they are on a lathe, in the language of the program.
- **Changed:** The origin of a coordinate system is typed as a diameter when the part shows diameters. The status line has no negative diameters.
- **Changed:** Clearer headings in Geometry Expert: X⌀ or X R, Angle or Radius, and Start for the first point.
- **Changed:** The eye of the current workgroup no longer looks closed while the workgroup is shown. A palette that belongs below another one no longer opens on top of it.

## Rev. 61
2027-01-01 · [PR 51](https://github.com/Dandyyo/NordCam/pull/51)

All the code has been read to look for errors. Each one was checked before it was corrected, and has a test where that was possible.

**Turning**
- **Fixed:** **Contour** left out every part of the shape that goes below the front corner, such as a neck, without telling. The insert now follows the shape as far as its angle allows, and the operation tells what is left.
- **Fixed:** Inside turning of a hole with a bottom was refused with "Inside turning needs a hole" when the hole did not go past the finished bottom. The cone that a drill leaves is cut too. The back of the bar then often meets the cone on the other side, and the program says that the holder hits the workpiece.
- **Fixed:** The finish pass of **Groove** could cut up to one nose radius in front of a typed **Start Z**.
- **Fixed:** A thread that is written out stopped after 499 cuts and took all the rest in one. It now turns red instead. The smallest cut also counts for the cut after the first one.
- **Fixed:** When **Redo** put an operation with locked data on another kind of process, a thread or a drill could get constant cutting speed (G96). They always have a fixed speed now, also in parts that were saved with it.
- **Fixed:** The body of a threading insert is checked against the chuck and the jaws.
- **Fixed:** The time of a facing cut was too short when the spindle reached its largest speed on the way in.

**Milling**
- **Fixed:** **Dynamic (mill)** could go down in an island or in the part when the pocket was a ring or curved. A hole to go down in is now only used for the room it lies in, and the tool goes down in a spiral in the others. A typed spiral is never so wide that a core is left.
- **Fixed:** **Rough (mill)** of a shape without walls gave thousands of equal rings, or said that there was no room.
- **Fixed:** Face mills with a lead angle and tapered mills were counted as flat all the way out, so an edge was left between the rows. The rows are now closer, and ridges from a corner radius are taken.
- **Fixed:** A ramp along the shape with several depths went straight down for each depth after the first. An entry that you have typed is used at the first depth. G41 and G42 need the entry at every depth, so there the tool cuts over to where the next one starts before it goes deeper. An operation with no room for that has a note.
- **Fixed:** Milling a hole more than twice as wide as the tool in a spiral fed through the core that was left. It now leaves the core alone, and says so.
- **Fixed:** **Contour (mill)** tells when the tool is too large for a narrow part of the shape also when the rest is in one piece.
- **Fixed:** **3D (mill)** at several places looks at the stock of all of them, and not only the first. The whole line of an entry or exit is checked, and not only its end.
- **Fixed:** Two different milling tools with the same number and suffix are told.
- **Fixed:** How far a tool has to reach out did not see what the operation had already removed at another place. The travel in Y is checked along arcs too.

**The NC program**
- **Fixed:** Arcs of almost half a circle in milling are written with their centre, because rounding with R could move them. The limit is 130°.
- **Fixed:** The angle of the C axis could be written below 0 from the side with G41 or G42 and the edge of the cutter.
- **Fixed:** `{name?text}` in a post left the text in when the value was 0 or empty.
- **Fixed:** A program gets the file extension of its post. Coolant on an operation without a tool no longer stops the post.
- **Fixed:** The Post palette could show and edit another post than the one the part uses. The editor keeps programs that are not UTF-8 as they are.

**Parts, tools and library**
- **Fixed:** The lines before an operation were lost when a part with **Rough (mill)** or **Dynamic (mill)** was saved and opened again. Check those operations in parts you have saved.
- **Fixed:** Two coordinate systems could get the same name, so an operation that was locked to one followed the other. Operations from the library lock to their own.
- **Fixed:** Numbers of deleted geometry were used again after a part was saved, so an old operation could take over new geometry.
- **Fixed:** Two like tools in one set became one when they were saved in the library.
- **Fixed:** A copy of a milling part with Z0 at the underside was saved with the wrong surface and depth.
- **Fixed:** The default for new parts is used for the part that is open when the program starts. Saving again without a change does not make an earlier version.
- **Fixed:** Saving the job report over a PDF that is open in another program on Windows is told, instead of leaving the old one.

**Windows**
- **Fixed:** Opening the simulation dropped the models and faces that were selected, so **Do It** and **Redo** could take the whole part instead. Models that come into view during the simulation can be selected.
- **Fixed:** A tool that is deleted, or changed in its own window, while a process is open: the process follows the list, and no longer writes the old speed and feed back.
- **Fixed:** In the processes, another drill, a standard thread or another milling tool gives the speed, the ramp and the chamfer that belong to it. Your own depths stay in millimetres when the unit is changed. The lock to a coordinate plane follows to the other spindle. In **Thread (mill)**, choosing the same hand again no longer turns climb into conventional milling.
- **Fixed:** In the tool window, your own names of drills, grooving and threading tools stay when a measure is changed, and the quick buttons are right for tools in inches.
- **Fixed:** Undo and Redo take what is typed in an open window first. **Delete** works on what you are working with. A process no longer opens by itself after you have made a tool for it and gone on to another tool. After sorting, the same operations are still selected.
- **Fixed:** Opening an operation whose geometry is deleted could end the program. So could **Curves to lines**, an arc with radius 0, and an old question in Geometry Expert.
- **Fixed:** Geometry Expert does not throw away rows that are not finished, and a shape that is loaded keeps its coordinate system, depth and marks.
- **Fixed:** Half circles could turn to the other side when they were moved, copied or filleted. A pattern in rows uses the distance in X as a diameter when the part shows diameters. Extruding several shapes at once makes all of them.
- **Fixed:** The turned outline of a model was too small where something round beside the axis reaches farthest out. **Operations on such a part can get a larger outline than before.**
- **Fixed:** On screens with a large scale, labels, markers and the reach of a click are as large as on other screens. Moving the window to a screen with another scale draws it again. Slow scrolling zooms.
- **Fixed:** The jaws of the second spindle are drawn at the angle they have there, and **Closer to the centre** moves all of them the same way. A jaw file that was changed meanwhile is not written over without asking.
- **Fixed:** Messages that were only in English are in Norwegian too.
- **Note:** Contours that go down into necks, holes with a bottom, long arcs in milling and the ways of the milling tool can give another NC code than before, also in parts you already have. Nothing of it has been tried on the machine. Dry-run the first program.

**Files saved with this revision cannot be opened in revision 60 or older.** They answer that the file was made with a newer version. Update all the computers that share a folder at the same time. Older files open as before.

## Rev. 60
2027-01-01 · [PR 50](https://github.com/Dandyyo/NordCam/pull/50)

- **Fixed:** Dynamic grooving down in a hole went in at an angle from outside the part, and cut through it on the way to the groove. It now goes to the diameter of the groove in front of the part, and then straight in. The other strategies did not do this.
- **Added:** In **Rough**, **Contour** and **Groove**, NordCAM looks at the whole way from the tool change to the cut, between the cuts and out again. When the insert or the holder would meet the workpiece or the chuck, it finds a way around, one axis at a time. Boring bars and face grooving tools always come from the front and leave that way. Where the way was already free, the toolpath is the same as before.
- **Added:** **Way in and out** in those three processes. Choose **Automatic**, **X first, then Z**, **Z first, then X**, **Straight**, or **Own points**, separately for the way in and the way out. Own points start with the automatic way, and can be typed or dragged in the picture. A chosen way is run as it is, and the operation turns red when something is in the way.
- **Added:** Entry and exit with your own radius, angle and line also for the finish cut in **Rough** and **Groove**. In a groove both walls get them.
- **Changed:** Parts saved with this version cannot be opened in an older one.

## Rev. 59
2027-01-01 · [PR 49](https://github.com/Dandyyo/NordCam/pull/49)

- **Added:** **Hole recipe** makes all the operations for the holes at once. Select the model, and each group of holes gets a centre drill, a drill, a chamfer, and a tap, a thread mill or a reamer, with depths from the model and from a few rules. The list shows every tool before anything is made, and names the ones that are missing.
- **Added:** The recipe suggests what each hole is for from its diameter and the tools in the part. Check the suggestion, because a model does not tell which holes have a thread.

## Rev. 58
2027-01-01 · [PR 49](https://github.com/Dandyyo/NordCam/pull/49)

- **Added:** New processes can start with your own values. Right-click a process, and choose **Use these settings for new processes**. Stock for finishing, pecks, corners, coolant and other ways of working are kept for each kind of process. The tool, the limits, the depth of holes, the speed and the feed are not.
- **Changed:** When a process with dynamic milling gets another tool, it keeps your choice for thin chips.

## Rev. 57
2027-01-01 · [PR 49](https://github.com/Dandyyo/NordCam/pull/49)

- **Added:** A tool can keep the cutting speed and the feed for each material and process, with a note and whether they are tried on the machine. **Keep…** in a process puts its numbers in the tool, and **Cutting data** in the tool dialog shows all of them. New processes use them. Nothing that is made already is changed.
- **Changed:** The suggested speed of a centre drill in turning is worked out from the diameter at the surface, as in new processes.
- **Fixed:** When the diameter of a thread comes from the shape, the suggested spindle speed was worked out for 30 mm. **Do It** now works it out for the diameter of the shape. A speed that you type stays.

## Rev. 56
2027-01-01 · [PR 49](https://github.com/Dandyyo/NordCam/pull/49)

- **Added:** **Holes (mill)** takes the depth from the holes in the model, and goes a little further in those that go through. It is ticked in new processes, and a depth that you type comes before it.
- **Changed:** With several tools in the process list and the holes selected, the centre drill, the smaller drills and the taps go in the holes that the other tools take. Holes of the same diameter with other depths are no longer left out. They become operations of their own, and come back as processes of their own when they are opened.
- **Added:** The simulation gives a red error when a tap has no hole to go down in, or when the hole is too narrow or too short for it.
- **Changed:** **Add from the selection** leaves the depth and the surface of the holes that are there, and tells when the new ones have another.
- **Added:** Milling that was made from a model gets a yellow sign when the faces, edges or holes it was made from are changed, moved or gone. Turning gets one when a marker is no longer on the shape, or the shape is gone. 3D milling and roughing on faces that are not found again turn red, and have no toolpath until you select again.
- **Changed:** In **Contour (mill)**, the cutter moves with rapid to 0.5 mm above where it has been before, when it goes down at the same place again. Before, it fed all the way from above the surface for each depth.
- **Note:** The quicker way down changes the NC code of contours with more than one depth, and of those with null cuts on an open shape. It has not been tried on the machine. Dry-run the first one.

## Rev. 55
2027-01-01 · [PR 49](https://github.com/Dandyyo/NordCam/pull/49)

- **Added:** **Sharp corners** in Contour, and in the finish cut of Rough: a chamfer of 45° or a radius on the sharp corners that point out of the material, outside, in holes and on faces, without drawing it. It is for corners between straight lines that are sharper than 110°. The comparison with the finished part takes the broken corners as right.
- **Note:** It is off from the start, so parts you already have are as before. It has not been tried on the machine. Dry-run the first program that uses it.

**Files saved with this revision cannot be opened in revision 54 or older.** They answer that the file was made with a newer version. Older files open as before.

## Rev. 54
2027-01-01 · [PR 49](https://github.com/Dandyyo/NordCam/pull/49)

- **Added:** A contour can be taken in several cuts, with a distance between them that you choose, and with extra cuts at the finished size.
- **Added:** A stop to measure before the last cut. Do It makes two operations, and the program writes the diameters to measure and how much the last cut takes. A diameter where there was nothing to cut is left out.
- **Added:** Roughing and contours can break the chips. You choose the longest chip, and the insert lets go that often.
- **Fixed:** When **Redo** makes more or fewer operations than before, for instance with another number of shapes, each operation keeps what belongs to it. Before, the next one in the list could take over that it was deactivated or locked, its own lines or its stop.
- **Added:** The job report and the lists say which operation is before the measuring and which is the last cut.
- **Fixed:** A contour or finish pass that runs backwards goes straight in where it starts. Before, it went in from the front and cut the first 2 mm of the shape the wrong way.
- **Note:** The cuts, the stop and the broken chips are off from the start, so parts you already have are as before, apart from contours and finish passes that run backwards. Nothing of it has been tried on the machine. Dry-run the first program that uses it.

**Files saved with this revision cannot be opened in revision 53 or older.** They answer that the file was made with a newer version. Older files open as before.

## Rev. 53
2027-01-01 · [PR 49](https://github.com/Dandyyo/NordCam/pull/49)

- **Added:** In a cut-off: how much of the end goes slower, with what feed, and the largest spindle speed there. The lower speed is written as `G97S…` in the middle of the cut.
- **Added:** A chamfer on the finished part, made by the cut-off insert before the part comes loose.
- **Changed:** A cut-off with pecks has half the feed in the last 4 mm, as it always had without pecks. Before, only the last peck had it.
- **Added:** A short retract between the pecks of a drill, which only breaks the chip. The usual is still all the way out.
- **Added:** Threads show their run-in and the feed per minute, and the run-in can be typed. Without the cycle of the machine there is also a smallest cut, and an angle that is a little steeper than the flank.
- **Changed:** In a cut-off of a part with a hole, the slow part counts from the hole, where the part comes loose. Before, it counted from the end diameter, so with an end diameter of 0 the part came loose at full feed.
- **Added:** Rough turns red when there is stock outside the limit where the cuts start, because the first cut is then deeper than the depth of cut. Operations in parts you already have can get this sign. The cuts are the same.
- **Note:** Nothing of this has been tried on the machine. Dry-run the first cut-off. A post of your own needs the new block `spindle_speed` for the lower spindle speed.

**Files saved with this revision cannot be opened in revision 52 or older.** They answer that the file was made with a newer version. Update all the computers that share a folder at the same time. Older files open as before.

## Rev. 52
2027-01-01 · [PR 49](https://github.com/Dandyyo/NordCam/pull/49)

- **Added:** Sums in all number fields and tables, such as `30-2.5`, `12/3` or `1 3/8`. What cannot be worked out, or is outside the limits, gives back the number that was there before.
- **Added:** An explanation of every number field in the processes: what it measures, from where, and whether it is in radius or on the diameter.
- **Changed:** The button at the top of the process dialog says what it does: a green **Do It** when it makes new operations, and an orange **Redo 3** when it replaces operation 3. What it does is the same as before.
- **Added:** **Changed, press Redo** on an operation when the process it came from has been changed since. When **Do It** makes the same operations once more, the status bar says so.
- **Added:** The window, the widths of the lists, and the sizes of the palettes are remembered. A palette stays on the screen it was on. **Window → Put the palettes back** gives everything its first place.
- **Fixed:** Dialogs that are higher than the screen had fields that could not be reached. They get a scroll bar now, and stay inside the screen. The wheel of the mouse scrolls there, and does not change the numbers it passes.
- **Fixed:** A number with a comma that was pasted in a field could become ten or a thousand times too large. 11.5 could not be typed as the threads per inch in the turning dialog.

## Rev. 51
2027-01-01 · [PR 49](https://github.com/Dandyyo/NordCam/pull/49)

- **Added:** The simulation shows where the tool is, with the signs of the NC program: X, Y, Z and C, the feed, the speed and G0, G1, G2 or G3. Beside it is the time that has passed, and the time of the whole program. Cycles of the machine are shown as the moves they make.
- **Added:** Keys for the simulation: **Space** plays and stops, **←** and **→** go one move, **Page Up** and **Page Down** to where an operation starts and ends, **Home** and **End** to the start and the end, and **+** and **−** change the speed.
- **Added:** How far milling tools and drills have to reach out of the holder. When the holder hits the workpiece, the message says how much further out the tool has to reach. When a milling tool can be shorter, the simulation says what is enough. The job report has both lengths in the tool table.
- **Changed:** When the shank of a milling tool hits the workpiece, the message says that, and no longer "the shank or the holder".
- **Note:** The length is for the holder against the workpiece, with 1 mm of air. The milling head, the chuck, the jaws and the flutes of a drill are not included in it. It is not worked out for shapes milled around the cylinder with the C axis turning.

## Rev. 50
2027-01-01 · [PR 49](https://github.com/Dandyyo/NordCam/pull/49)

- **Added:** Milling and drilling are checked against the finished part when that is a model. The operation turns red, and says how deep the tool goes into it. The limit is 0.1 mm, 0.15 mm around the cylinder with the C axis turning, and 0.7 % of the diameter for drills wider than 14 mm. Until now only turning was checked.
- **Added:** **It is meant to cut into the finished part** in **Operation data…**, for what is not drawn in the model. A chamfer, a rounding or a centre hole that is not drawn only gives a yellow sign.
- **Added:** **Show** beside a red message in the simulation goes to the move where it happens, and **Previous** and **Next** go to the other places in the program. They are also red triangles on the slider. **Show the problem in the simulation** is in the menu of the operation.
- **Note:** Threads and taps are not checked against the model. The holder is checked against the stock and the chuck, but not against the finished part.

## Rev. 49
2027-01-01 · [PR 49](https://github.com/Dandyyo/NordCam/pull/49)

Only the comments in the program are new. The moves and the codes are as before.

- **Added:** NordCAM remembers what it wrote in each program file. When the file has been changed after that, was made from another part, or is one that NordCAM does not know, it asks: **Replace**, **New name…** or **Cancel**. It asks in the same way for the folder of the machine. Until now, a change by hand was written over without a word.
- **Added:** **Earlier programs…** in **Post** has the program as it was before each time NordCAM wrote something else in the file, and can put one back. Those that were changed by hand are marked, also the ones from the folder of the machine.
- **Added:** A yellow dot on **Post** when the part has been changed since the program was made. The palette says which operations. The job report names the program, and says when the part has been changed since.
- **Added:** The program starts with the name of the part file, the revision from the job report, and the time and the version of NordCAM it was made with. Own post processors can use `file`, `revision`, `date`, `version` and `excerpt`.
- **Changed:** **Selected operations** suggests a file name of its own, such as `SHAFT-OP3-5.EIA`, and the program says that it only has those. Until now it got the same name as the whole program.
- **Changed:** **Post** suggests the file the program was written in the last time.
- **Changed:** The comment before each operation has the number from the operation list. Until now the operations were counted from 1, also when some of them were deactivated or not selected. Own post processors can use `operation`.
- **Changed:** Letters that the control does not have are rewritten in the comments and in your own G-code: Æ becomes AE, Ø becomes OE, Å becomes AA and ⌀ becomes D.
- **Changed:** The built-in editor reads the file again when it has been changed by something else, and asks before it saves over such a change.
- **Fixed:** Text that was not saved in the built-in editor was lost without a question when NordCAM was closed, or when the language or the colours were changed.

## Rev. 48
2027-01-01 · [PR 48](https://github.com/Dandyyo/NordCam/pull/48)

**Files saved with this revision cannot be opened in revision 47 or older, which includes release 0.2.0.** They answer that the file was made with a newer version. This goes for parts, the libraries of tools and operations, and the process groups, so update all the computers that share a folder at the same time. Older files open as before.

- **Added:** What is not saved is kept in a file of its own, two minutes after the change at the latest. After a crash or a power cut, NordCAM offers to bring it back the next time it starts.
- **Added:** **File → Earlier versions…** has the part as it was before each time it was saved: the last ten, and the last one from each of the last ten days.
- **Added:** The last ten parts are in **File → Recent parts** and behind the arrow beside **Open**.
- **Added:** A question before saving over a part that another window or program has changed since it was opened.
- **Changed:** A file with an operation this version does not know is refused. Until now it was read as roughing.
- **Changed:** Saving a part with a large model again is faster, because the models are only converted once.
- **Changed:** The buttons at the top stand closer together when the window is narrow. Before, the last ones were hidden behind an arrow.
- **Fixed:** Things from the part before stayed when another part was opened: the toolpaths, the stock and the playing in the simulation, the selected tiles, open forms, the post processor in **Post**, the picture in the job report, and the shape of a milling operation that had been double-clicked. **Do It** could then replace an operation in the new part, or mill along the shape from the old one.
- **Fixed:** A process group that cannot be read looked empty. Now it says why.

## Rev. 47
2027-01-01 · [PR 47](https://github.com/Dandyyo/NordCam/pull/47)

Saved operations give the same code as before. New processes can start with other numbers: a lower spindle speed when you have typed in a limit, and a lower feed with small drills and sharp inserts.

- **Added:** A yellow sign on operations with something to look at. Until now you had to hold the mouse over the operation or play the simulation to find it. The text below the slider in the simulation now also has the notes for milling.
- **Added:** **Post** lists every red and yellow sign before you make the program, and what is not checked: tools without holder measures, chucks that are turned off, and your own G-code.
- **Added:** The largest speed of the two spindles and of each chuck in the machine definition, and of the clamping in **Chuck and jaws**. Operations that go faster turn red. Nothing is checked until you fill in the numbers. The job report shows the largest speed for each chuck.
- **Added:** An operation that is faster than the milling spindle can turn is red. Until now only the field in the dialog was limited.
- **Added:** Warnings for numbers that look mistyped in turning and drilling: the feed for the nose radius, the drill or the width of the insert, and the depth of cut for the cutting edge. The limits are estimates.
- **Changed:** The suggested feed follows the tool when it is small: 1.5 % of the diameter of a drill, and about half the nose radius of an insert.
- **Changed:** Long messages in the simulation are written on several lines, so the palette is no longer wider than the screen.

## Rev. 46
2027-01-01 · [PR 46](https://github.com/Dandyyo/NordCam/pull/46)

**A drill that follows another one in the same hole no longer has to feed all the way from the surface.** The code for drilling is the same as before until you use the new choice, except for the fix below. It has not been tried on the machine, so dry-run it the first time.

- **Added:** **The feed starts** in **Holes** and **Holes (mill)**: at the surface, where the hole ends, or at a depth you type. Where the hole ends is found from the operations before, also when the drills have different point angles, and follows when they change. The drill goes down with rapid to the clearance before it.
- **Added:** The operation turns red when the start depth takes the drill into material with rapid, and says so when there is no hole to start in.
- **Added:** With pecks that go all the way out, the drill leaves the hole for every peck, also when it starts down in it. With the milling spindle this is written with G0 and G1, because G83 only goes back to where the feed started.
- **Fixed:** When several holes are milled in a spiral under the top of the stock, the tool went up and across to the next one in a single rapid. It goes straight up first now.

## Rev. 45
2027-01-01 · [PR 45](https://github.com/Dandyyo/NordCam/pull/45)

**White is now always where the tool starts, and black is where it ends.** Inside and in facing the markers used to follow the way the shape was drawn, which was often the other way. Operations that are calculated again there can cut more or less than before, so look at the blue line before you post, and dry-run the program. The new code has not been tried on the machine.

- **Fixed:** In facing, the start is at the outside and the end is at the centre. They were the other way round.
- **Fixed:** Inside, the start is at the opening of the hole. On a closed shape, such as the section of a ring, the markers stood where the drawing began, the circles for the side were on the wrong side of the line, and the part to cut could not go past the first point of the drawing.
- **Fixed:** A contour inside a closed shape could stop at the start marker instead of the end marker.
- **Fixed:** Facing with the nose centre on the shape or inside it goes from the outside in, like other facing, and the entry and the exit are at the right ends. Saved operations keep the way they had.
- **Fixed:** A contour stopped after the first few millimetres, or part of the way, when the chamfer at its end was smaller than the nose radius of the insert, or when the end marker was at a shoulder behind a relief or a neck.
- **Fixed:** Facing that started past the end of a line inside the part cut away everything outside it. Only the length that is asked for is cut now.
- **Fixed:** A finishing cut across a front with a groove in it took the widest part of the face. It takes the part with the markers now.
- **Fixed:** On a ring that was drawn open at the back, the markers were on the wrong side when the hole and the outside were not equally long.
- **Changed:** A closed shape is cut on one side to begin with: the outside, the hole or the front face. It used to be the whole way round. Drag the markers on around the shape to include more. Outside or inside is chosen in the process, not with the circles.
- **Changed:** In a hole in a model or a closed shape, the end marker stands where the smallest diameter ends. A room behind it that is more than 6 mm larger in diameter is left for the other side.
- **Changed:** Facing a ring goes on to the centre when the stock is solid there, as it already did on models. A finishing cut stops at the hole when the stock has one, also on models. It used to go on through the air to the centre.
- **Changed:** When one marker is dragged past the other, the other one moves on to the next corner. The marker you hold stays what it is.
- **Changed:** When the cut is turned around with the arrow, white and black change places, so white is still the start.
- **Changed:** The marker nearest to the mouse is the one that is taken, and the circles and arrows are moved to a free place when they would lie on top of each other or outside the picture.
- **Added:** **Put the markers back** in the right-click menu of the shape.
- **Added:** In milling, the black marker of a closed shape can be dragged away from the white one, to mill only a part of the shape.
- Operations in older files get their markers turned the right way when the file is opened. A contour on a closed shape that stopped at the wrong marker is then cut all the way, so look at it before you post.

## Rev. 44
2026-12-31 · [PR 44](https://github.com/Dandyyo/NordCam/pull/44)

- **Added:** When the operations take time to calculate, a small window shows the operation, whether its toolpath is being found or tried on the workpiece, and how far the whole has come in percent. It opens by itself when there is more than about half a second left, and closes when the work is done. The percentage also stands below the operations.
- **Added:** The same window tells when a detailed model is read, after **Do It**, **Use as finished part** and **Use as stock**. The window of the program is drawn meanwhile, instead of hanging. A simpler model that is selected for turning is still read at the click, without the window.
- **Changed:** A calculation stops when something is changed, and starts over at once. Before, the old one was finished first.
- **Changed:** The check of the shank and the holder against a milled workpiece uses all the cores of the processor, and finds the same as before.

## Rev. 43
2026-12-31 · [PR 43](https://github.com/Dandyyo/NordCam/pull/43)

- **Added:** The lock to a coordinate plane holds for every place in **Holes (mill)** and **Thread (mill)**, in all the hole work: drilling and centre drilling, chip breaking, pecking, tapping, reaming and milling in a spiral.
- **Added:** Places that are typed in a locked process go along when the coordinate system is turned.
- **Changed:** A typed C angle that is not in the plane of the lock is refused, and the dialog says why.
- **Changed:** An operation turns red, and says why, when its holes or its shape no longer lie in the plane that it is locked to. Before, it could be calculated in the old plane.
- **Fixed:** A process that already had places in another plane kept their numbers when it was locked, so the holes could end up somewhere else. Now those places are left out, and the dialog says how many. They come back when the lock is changed back before the dialog is closed.

## Rev. 42
2026-12-31 · [PR 42](https://github.com/Dandyyo/NordCam/pull/42)

- **Added:** **Coordinate plane** in all six milling processes. The tool comes along the depth axis of a coordinate system that you choose, or at an angle of your own, instead of straight at what is selected.
- **Added:** With the process locked to a plane, faces that stand on it are milled with the side of the tool. Roughing and dynamic milling work directly on the model, and a contour goes from the surface of the stock and down to the foot of the faces. A flat on the side of a flange can be milled from the front this way.
- **Added:** **Lock to coordinate plane** in the menu of the process list, for all the milling processes that are selected.
- **Added:** An operation that is locked to a coordinate system follows it when it is turned or gets another name.
- **Fixed:** The old dialog could show in the corner of the screen for a moment when a process, a tool or the document was opened while the dialog was already open.
- **Changed:** The choice of direction for milling directly on a model and in 3D has moved to **Coordinate plane**. Saved documents keep their direction.

## Rev. 41
2026-12-31 · [PR 41](https://github.com/Dandyyo/NordCam/pull/41)

**Calculate milling operations from an earlier revision again and look at them before you use them.** A shape that lay at the edge of the stock was open there, and is now closed unless its lines are marked as Air. Check the spindle speed and the feed in milling operations too. The new toolpaths have not been tried on the machine, so dry-run them.

- **Added:** **Directly on the model** in roughing and dynamic milling. The tool goes deep first, then up again to the level places and in steps where the faces lean, and finishes one place at a time. It works on the whole model or on some of its faces.
- **Added:** The work on a model can be boxed in by closed geometry or edges on the model, and kept between two heights.
- **Added:** Rest milling of what the simulation says still stands after the operations before it, in roughing and dynamic milling.
- **Added:** Choose where the tool comes from when milling on a model: the front, the side or a tilt. A flat on the side of a flange can be milled from the front.
- **Added:** A warning when a cut is deeper than the cutting edges are long. On a model the cuts are never deeper than that.
- **Fixed:** With several lines marked as Air, only one of the sides could be open. All of them are open now, no matter which way they were drawn.
- **Fixed:** With a closed shape the tool could start outside it. It now stays inside. **Sides at the edge of the stock are open** is no longer ticked by itself, also in saved documents.
- **Fixed:** The edge around the top of a pocket or a boss on a model counted as an open side.
- **Fixed:** Contour, rough, dynamic, 3D and thread milling showed 0 for the cutting speed and the feed per tooth when the dialog was opened again.
- **Fixed:** Holes in a face that is milled were left standing as islands.
- **Fixed:** In rare shapes, a hole that touched the outline made an area disappear from the work without a word. Turning, grooving and milling all use the function that was wrong.
- **Fixed:** When the tool went down in a spiral beside material from an earlier cut, the rapid move could end inside that material.
- **Changed:** Dynamic milling no longer makes thinner layers than the stepover without a reason. Around a square on a round bar the path is 39 % shorter.
- **Changed:** Shorter programs, because the ways between dynamic cuts are written as arcs.

## Rev. 40
2026-12-31 · [PR 40](https://github.com/Dandyyo/NordCam/pull/40)

- **Changed:** The workpiece in the simulation is worked out in the background, on several cores, and only where the tool has been since the last picture. The window answers while a milled workpiece is made.
- **Changed:** The simulation keeps the speed you chose when the computer cannot keep up. It leaves out pictures instead of going slower.
- **Changed:** Going back in a milling operation starts from a workpiece on the way there, not from the beginning of the operation.
- **Added:** On a Linux computer with two graphics cards, NordCAM draws with the one from NVIDIA when its driver works. **Draw with the NVIDIA card** in the preferences turns it off. On Windows, NordCAM asks for the fast card.
- **Added:** **Help → About** tells which graphics card draws.
- **Fixed:** A milled workpiece could get wrong surfaces where a line through it goes in and out of the material more than about 30 times.
- **Fixed:** A deactivated transfer was still simulated, and the workpiece was gone at the end.

## Rev. 39
2026-12-31 · [PR 39](https://github.com/Dandyyo/NordCam/pull/39)

**Programs made with an earlier revision can have rapid moves that go through the part. Post them again before you use them, and dry-run them.** It is about the four cases under **Fixed**. They were found by reading the code, and the new code has not been tried on the machine.

- **Fixed:** A groove or a thread inside a hole, with a start some way in. The program went to that Z first and then straight down in X, through the wall, and home in X first on the way out. An inside tool now always begins and ends in front of the workpiece.
- **Fixed:** Two operations with the same turning tool, one on each side of a collar. The rapid move in Z between them went through the collar. The tool now goes home in between when the stock, the chuck or the jaws are in the way.
- **Fixed:** The same turning tool at a new B angle in the next operation. The program had no G0B, so the head stayed at the old angle.
- **Fixed:** A stop after an operation, when the next one goes on with the same tool. The tool stayed at the work, and the program did not start the spindle again. The tool now goes home before the stop, and the next operation starts like after a tool change.
- **Added:** An operation turns red when the straight way out from its first or last point goes through the stock, the chuck or the jaws.
- **Changed:** A program stop (M0) also stops the spindle, and M1 is no longer written right before M0 or another M1.

## Rev. 38
2026-12-31 · [PR 38](https://github.com/Dandyyo/NordCam/pull/38)

**The new process has not been tried on the machine. Dry-run it, and start with a part where the tool stands far from the chuck.** The toolpaths of the other processes are the same.

- **Added:** **3D (mill)** finishes the surfaces of a model with a ball nose, a corner radius or another milling tool that cuts with its end. Select the model, or only some of its faces.
- **Added:** Levels where it is steep and rows or rings on the rest, or one of them everywhere. The height of the ridges sets the stepover and the height between the levels.
- **Added:** The work can be kept to some heights, some slopes, inside a shape or edges on the model, or to the places where stock is left after the operations before it.
- **Added:** The tool stays clear of the whole model, also when only some faces are chosen. NordCAM finds from where the chosen faces are seen best: the front, or an angle from the side.
- **Added:** Both posts write the new process, with the name `3D MILLING` or `MILL 3D`.
- **Changed:** Milling moves that go up or down at a slant are simulated several times faster.

## Rev. 37
2026-12-31 · [PR 37](https://github.com/Dandyyo/NordCam/pull/37)

Selecting on models is made anew. **A click now takes a face, a whole hole or an edge. Click three times for the whole model**, or choose **Models** over the workspace.

- **Added:** What a click takes lights up before the click, and a text beside the mouse tells what it is, such as *Hole ⌀8, 15 deep*.
- **Added:** Double-click selects what belongs together: all the holes that are alike, a pocket with its walls, the whole outline, or faces that run into each other.
- **Added:** A bar over the workspace with **Auto**, **Faces**, **Holes**, **Outlines**, **Edges**, **Points** and **Models**. **Auto** follows the process that waits. The bar also tells what is selected.
- **Added:** **On the model…** lists the holes, flat faces, diameters and radii of the model. Click a line to select them.
- **Added:** **Tab** goes on to what lies behind, and right-click has **Under the mouse** and **Select with it**.
- **Added:** A box that is drawn to the left also takes what it touches.
- **Added:** A whole pocket, its walls, or a hole can be selected for milling. The bottom, or the line at the foot of the walls, is used.
- **Added:** Double-click grey geometry to work in its workgroup.
- **Changed:** The selection stays when you change what a click takes. The buttons for it are moved from **View** to the bar.
- **Changed:** **Delete** leaves the model alone when only faces or edges are selected.
- **Fixed:** The rounded ends of slots are no longer taken for holes by **From the selection**.
- **Fixed:** Faces on mirrored models were taken to look the wrong way, so a plane could be turned around.

## Rev. 36
2026-12-31 · [PR 36](https://github.com/Dandyyo/NordCam/pull/36)

**Dynamic milling gives new paths. Nothing of it has been tried on the machine. Start with a small stepover and watch the first cuts.** The other operations are the same, except for areas that go out past the edge of the stock.

- **Changed:** **Dynamic (mill)** first opens up everything in one long spiral that goes over from a circle to the shape of the area. After that it takes the corners one by one, and each of them is finished before the next one. In 15 test shapes with the same settings, the calculated time went down by about a third.
- **Changed:** Around a shape, and in from the edges of the stock, the tool goes in one spiral from the outside, and round the outside corners of the material.
- **Changed:** Between the cuts the tool swings back on arcs, and goes up and down on the way. Before, it stopped to go straight up, straight over and straight down.
- **Changed:** **Smallest radius** starts at half the diameter of the tool.
- **Changed:** Two rooms with a passage that is too narrow for thin cuts are cleared one at a time. The passage is left, and NordCAM tells you. Before, it could be cut with the full width of the tool.
- **Fixed:** The way back between two cuts could shave material that was still standing.
- **Fixed:** Roughing and dynamic milling of a shape that points out past the edge of the stock could cut a little of the material beside the opening, from the outside.

## Rev. 35
2026-12-31 · [PR 35](https://github.com/Dandyyo/NordCam/pull/35)

**Dry-run grooves with the dynamic strategy.** The toolpath is new, and it has not been tried on the machine. The other strategies are the same as before.

- **Changed:** **Dynamic: open the middle, corners last** replaces **Dynamic, thin layers with arcs**. It first opens the middle of the groove as a bowl, with thin layers that roll in and out on arcs and stay off the walls. Then it takes the walls and the corners, one side at a time, downwards and out along the bottom.
- **Changed:** No cut is thicker than **Depth of each layer**. Before, the arcs and the last cut in the corner were clearly thicker.
- **Changed:** **Faster feed for thin chips** follows how much of the edge cuts in every line and arc, also in the corners.
- **Changed:** With the same settings, a groove takes about 13 to 25 % longer than before. More even cuts can allow a higher feed or thicker layers, but try that on the machine first.
- **Fixed:** Slanted walls and shoulders are cleaned down to the stock for finishing. Earlier versions left material there.

## Rev. 34
2026-12-31 · [PR 34](https://github.com/Dandyyo/NordCam/pull/34)

Programs without deactivated operations are the same as before.

- **Added:** **Deactivate** and **Activate** on the right-click menu of the operations, for one or several at a time, and Ctrl+Shift+D for the selected ones. A deactivated operation keeps its place and its settings, but it is not calculated, simulated, posted or in the job report. The operations after it are calculated as if it were not there.
- **Added:** **Activate all**, when several operations are deactivated.
- **Added:** **Post** lists the operations that are deactivated and not in the program.

## Rev. 33
2026-12-31 · [PR 33](https://github.com/Dandyyo/NordCam/pull/33)

**Post milling programs again if the stock stands higher than the surface of an operation, for example in front of Z0.** Earlier versions could write a rapid move into the material there. The simulation gave an alarm.

- **Fixed:** Holes, contours, roughing, dynamic milling and threads start up at the stock when it stands higher than the surface where they work. The extra height is shared into the cuts, the depth is still from the surface, and the operation tells you.
- **Changed:** Clearer alarms when an earlier operation has already taken the material, and when the hole for a milled thread is missing.

## Rev. 32
2026-12-31 · [PR 32](https://github.com/Dandyyo/NordCam/pull/32)

Operations that do not use the new choices give the same paths as before.

- **Added:** **Start above the surface** for contours, roughing and dynamic milling. The first cut starts this far over the surface, for a workpiece that stands higher or a ramp that begins in the air. The depth is still from the surface.
- **Added:** Your own depths can be above the surface, with a minus sign.
- **Added:** **Entry and exit along the wall** in **Rough (mill)**, for when it also finishes the wall. The last cut along the wall starts and ends on an arc that touches it, at every depth. They are made smaller where there is no room, and NordCAM tells you.

## Rev. 31
2026-12-31 · [PR 31](https://github.com/Dandyyo/NordCam/pull/31)

X and C move together, and Y stays on the centre line. **Nothing of it has been tried on the machine. G12.1 is an option of the control and is written from the manual. Check which way C turns, the second place, and that the front of the second spindle is not mirrored.**

- **Added:** **C axis: Turns during the cut** under **Rotation**, for contours, roughing and dynamic milling, on both spindles.
- **Added:** In the front, shapes that are larger than Y can reach (G12.1). NordCAM warns when the cut is so near the centre that C has to turn very fast.
- **Added:** From the side, a shape drawn flat is rolled around the part, also several times round (G7.1). A pocket or edges that follow the cylinder on a model are rolled out when they are selected.
- **Added:** The simulation, the toolpaths and the collision check follow the turning C axis.
- **Added:** `polar = false` in the Mazak post writes short lines with G93 for a machine without G12.1.
- **Added:** `spindle.brake`, `mill.turning`, `mill.polar`, `mill.rolled`, `mill.radius`, `mill.rapid_feed`, and the blocks `rolled_on`, `polar_on` and `points_on` with their `_off` for post processors.

## Rev. 30
2026-12-31 · [PR 30](https://github.com/Dandyyo/NordCam/pull/30)

- **Fixed:** The program could hang with its palettes still open when it was closed, for example after answering **Save** to the question about the changes. The workspace is no longer drawn while the window is hidden or minimized.

## Rev. 29
2026-12-31 · [PR 26](https://github.com/Dandyyo/NordCam/pull/26)

Slanted faces and holes, with the C axis locked and the B axis between the front and the side. **Nothing of it has been tried on the machine. The milling head itself is not checked for collisions, and it is closer to the part when it leans, so dry-run it with extra care.**

- **Added:** Roughing, dynamic milling, contours, holes and threads in a plane tilted from the front, on both spindles. The angles of B and C are found from a face, edges or holes on a model, or from geometry in a slanted coordinate system.
- **Added:** **Tilted** as a direction in the dialogs for holes and threads, with the angle.
- **Added:** With **Automatic**, the depth in a tilted plane is measured from the highest place of the stock over the shape.
- **Added:** The Mazak post writes G68 with the angle of the head, and goes in from home with X, Y and Z together.
- **Added:** `mill.front`, `mill.tilted`, `mill.tilt` and `tilts` for post processors. A post without `tilts` stops with a message instead of writing code for a tilted plane.

## Rev. 28
2026-12-31 · [PR 25](https://github.com/Dandyyo/NordCam/pull/25)

Thin cuts at the full depth. **Nothing of it has been tried on the machine. Start with a small stepover and watch the first cuts.**

- **Added:** **Dynamic (mill)** clears pockets with islands, slots, open sides and the material around a shape, and takes what a larger tool left. It works on both spindles and on milling machines.
- **Added:** Every cut starts and ends on an arc. Between the cuts the tool is lifted a little and goes back through what is already open, with its own feed.
- **Added:** The path turns before a corner, and takes the corner in small bites. The smallest radius can be chosen.
- **Added:** The feed is raised for thin chips, and lowered where more of the tool is in the cut. Those places are orange in the workspace, and the simulation says how many degrees of the tool the cut takes.
- **Changed:** Simulation of milling is about four times as fast in a test with many thin cuts, with the same result.

## Rev. 27
2026-12-31 · [PR 24](https://github.com/Dandyyo/NordCam/pull/24)

Threads with the milling spindle. **Nothing of it has been tried on the machine. Check the first thread with a gauge.**

- **Added:** **Thread (mill)** mills threads in holes and around bosses, right-hand and left-hand, straight and tapered, with one or several starts.
- **Added:** Thread mills with one tooth go down or up in a spiral. Those with several rows cut the whole length in one turn, or in several heights.
- **Added:** Cuts with the same chip or the same depth, null cuts, G41 and G42, and entry and exit on an arc that follows the pitch.
- **Added:** The simulation shows milled threads as they become, with the extra that a thread mill takes on the flanks. The dialog shows how much that is.
- **Changed:** The tooth of a new thread mill for inside metric and unified threads has a flat of 1/8 of the pitch, so that it is programmed to the major diameter.

## Rev. 26
2026-12-31 · [PR 23](https://github.com/Dandyyo/NordCam/pull/23)

Clearing areas with a mill. **Nothing of it has been tried on the machine.**

- **Added:** **Rough (mill)** clears pockets with islands, the material around a shape, and flats, in the front or from the side, on both spindles and on milling machines.
- **Added:** Rings from the middle and out or from the wall and in, and rows back and forth or one way, at any angle.
- **Added:** Open sides. The tool goes past them and prefers to go down there. They are found at the edge of the stock, on faces of a model, and on geometry marked as Air.
- **Added:** Down in a spiral, with a ramp along the cut, straight, or in a hole that is there. Automatic chooses between them.
- **Added:** Rest milling takes only what a larger tool left.
- **Added:** **Automatic** as the place of the shape: a face or an edge on a model is the bottom, and the depth is worked out from the stock.
- **Changed:** The tool comment of a drill in **Holes (mill)** has the point angle, such as `140 DEG.`, when the name of the tool does not have it.

## Rev. 25
2026-12-31 · [PR 22](https://github.com/Dandyyo/NordCam/pull/22)

Milling along a shape. **Nothing of it has been tried on the machine. Check the tool table against the comment about G41 and G42 in the program.**

- **Added:** **Contour (mill)** mills outside, inside or on a shape, in the front or from the side, on both spindles and on milling machines. The shape is connected geometry, or faces and edges on a model.
- **Added:** Markers in the workspace set the start, the end and the side. The arrow changes between climb and conventional milling.
- **Added:** Depths shared evenly, a last cut of its own, or depths that you type. A closed shape can be milled down in a spiral, and a ramp along the shape replaces the plunge.
- **Added:** Several cuts sideways, null cuts, overlap at the start, material left on the wall and the bottom, rounded or sharp outside corners, and slower feed in hollow radii.
- **Added:** Entry and exit with a line and an arc, worked out so that they fit, or typed.
- **Added:** Chamfers with a chamfer mill, from the width of the chamfer and how far the tip goes below it.
- **Added:** Radius compensation with G41 and G42. The document decides whether the program has the edge or the centre of the cutter, and a comment in the program says what the tool table must hold.
- **Changed:** The posts have `compensation` for these codes.

## Rev. 24
2026-12-31 · [PR 21](https://github.com/Dandyyo/NordCam/pull/21)

The first milling operation. **Nothing of it has been tried on the machine. Check above all which way the C axis turns.**

- **Added:** **Holes (mill)** drills, centres, breaks chips, pecks, taps, reams, bores and mills holes in a spiral with the milling spindle, in the front or from the side, on both spindles and on milling machines.
- **Added:** The places come from points and circles, or from holes, edges, faces and whole models. They can also be typed.
- **Added:** **Rotation** makes the same holes at several angles of the C axis, evenly over a full turn or with your own angle between them.
- **Added:** The simulation shows milled workpieces as they are, with the tool in three dimensions. Turning goes on from there, and rectangular stock is shown as rectangular.
- **Added:** Warnings for a shank or holder that hits the workpiece, a tool that hits the chuck, holes beside the workpiece, cores left by tools that do not cut over the centre, and Y outside the travel.
- **Added:** The posts for the Integrex and for 3-axis Fanuc write drilling cycles, milling mode, the C axis with its clamp, tilted coordinates (G68) for work from the side, and subprograms for holes that are repeated.

## Rev. 23
2026-12-31 · [PR 20](https://github.com/Dandyyo/NordCam/pull/20)

The tools for milling. There are still no milling operations to use them in.

- **Added:** Milling tools in the tool dialog: end, corner radius, ball, shoulder, face, high feed, chamfer, lollipop, thread mills with one or several teeth, disc and T-slot, dovetail, corner rounding, tapered, tap, reamer, boring head, and a profile of your own that is typed or drawn.
- **Added:** Number of teeth, neck, shank, reach, ramp angle and cutting over the centre. Lengths and shank follow the diameter until you type them.
- **Added:** Cutting speed and feed per tooth give the spindle speed and the feed per minute, held at the limit of the machine. The typical values are estimates.
- **Added:** The tooth of a thread mill is worked out from the thread form, the pitch, and whether the thread is inside or outside.
- **Changed:** The tool dialog only offers the kinds that the machine can use.

## Rev. 22
2026-12-31 · [PR 19](https://github.com/Dandyyo/NordCam/pull/19)

First step towards milling. No milling operations yet.

- **Added:** **Document → New machine…** makes a machine from a template or from one you have, without changing the program. The templates are the Integrex i-450H S, a lathe with one spindle, and a 3-axis milling machine with a Fanuc control. The numbers of the milling machine are common ones, not from a certain machine.
- **Added:** The machine definition has the type of machine, travel, rapid speed, milling spindle, tool holder, magazine, table and post processor. The document only shows what the machine has, and the post processor comes with the machine.
- **Added:** A post processor for 3-axis Fanuc machines. It writes the start, your own G-code and the end of the program for now.
- **Added:** Rectangular stock, with a zero point you choose on a milling machine. In turning it lies in the middle of the spindle and is turned from its corners. The simulation still shows it as round.
- **Changed:** On a milling machine the views have Z up, and **From the front** takes the place of **End face**.
- **Added:** **Document → Machining preferences** has the choice between the edge and the centre of the cutter, for cutter compensation in the milling that comes.

## Rev. 21
2026-12-31 · [PR 18](https://github.com/Dandyyo/NordCam/pull/18)

- **Added:** Draw your own jaws in **Document → Chuck and jaws → Draw jaws…**, with up to eight steps, wall angles, corner radii, a pointed inner end and a chamfer. Every jaw is a file in the folder `jaws`, and four examples come with the program. The part keeps its own copy.
- **Added:** Dynamic grooving for deep, wide grooves: thin layers from wall to wall with arcs in and out, and a faster feed for thin chips. The layer depth, the radius and the feeds are general values that have not been tried on the machine.
- **Added:** Centre drills with form A, B and R and the standard sizes of ISO 866, ISO 2540 and ISO 2541. The depth can be given as the diameter at the front.
- **Added:** All processes that cut a shape can run with the nose centre on it, and facing can also run inside it. The tool then cuts past the shape by its nose radius, or twice as much.
- **Fixed:** On a closed shape, such as the section of a ring, the circles that choose the side could be on the wrong side, depending on the way the shape was drawn. On short lines they were hidden under the markers.
- **Added:** The simulation can run one operation by itself, on the workpiece as it is when that operation starts. It can also stop before chosen operations, at every tool change and before operations with a warning.

## Rev. 20
2026-12-31 · [PR 15](https://github.com/Dandyyo/NordCam/pull/15)

- **Fixed:** Toolpaths are drawn where the insert touches the work, so a finishing cut lies on the geometry. Before, the programmed point was drawn, and it lies inside the shape on arcs and slopes, most of all for tools measured to the crossing point. The NC code still has the programmed point, as before.
- **Changed:** Toolpaths are drawn over the geometry, so that a finishing cut can be seen.
- **Fixed:** A cut that goes past the end of the part gives no alarm when the finished part only differs from the shape somewhere else. A cut that goes on into another part of the finished part still turns red.
- **Changed:** Drilling into the finished part gives no alarm. A hole that is too large or too deep is therefore not reported.

## Rev. 19
2026-12-31 · [PR 14](https://github.com/Dandyyo/NordCam/pull/14)

Dry-run the first program with a C insert in a 75° holder.

- **Added:** C inserts in 75° holders cut with their 100° corner, as they sit in the real holder: K for facing (DCKNR), R for turning along (DCRNR), outside and inside, and B with a straight shank. Before, they were drawn and calculated with the 80° corner.
- Tools that are already saved keep the 80° corner until the holder is chosen again in the tool dialog.

## Rev. 18
2026-12-30 · [PR 12](https://github.com/Dandyyo/NordCam/pull/12)

Dry-run these first: a tool measured to the crossing point, the last roughing cut at a shoulder, a reversed cut, programs in inches, a rapid move that turns into feed before the stock, and a cut-off with both chucks closed.

**Toolpaths and post**

- **Fixed:** A leaning cutting edge dug into the shoulder on the last roughing cut. This is checked outside, inside and on the face.
- **Fixed:** Rapid moves stop before stock that is still there, and the rest is fed.
- **Added:** A turning tool can be measured to its nose radius or to the crossing point, for tools held at an angle where the nose cannot be measured.
- **Added:** A cut can be turned around, with the arrow at the start or with *Direction*.
- **Added:** Millimetres or inches in the document. Fields, dimensions, tables and the NC program follow it (G21 or G20). Each tool has its own unit, and inch tools take inch insert codes.
- **Added:** Cut-off with both chucks closed: the spindles turn together, and the second spindle takes the part home afterwards. The codes (M511, M512, M513) come from the manual of another Integrex. Check them against the M-code list of the machine.
- **Added:** An operation turns red when the hole is smaller than the boring bar needs, or when two different tools have the same number and suffix.

**Window**

- **Added:** Library of tools and of operations with their tools, in files that can be shared between computers.
- **Added:** Tool list with where each tool is used and how many parts one edge lasts, when its life is typed in.
- **Added:** Job report with customer, setup, chucks, tools, operations and times, to print or save as PDF or web page. The total time is below the operations. Ten seconds for a tool change and 20 m/min for rapid moves are estimates.
- **Added:** Numbers from the model: hold Alt in a field and click a point, an edge or a face.
- **Added:** The simulation can colour the stock by what is left compared with the finished part.
- **Added:** The view can show one spindle only, or both closer together.
- **Added:** Names, pictures and properties for the models in the body bag.
- **Added:** Categories for workgroups and coordinate systems, with drag and drop. Main and Sub have one each from the start. Coordinate systems can be chosen from a menu at the top, as workgroups can.
- **Changed:** The eye of a workgroup keeps its setting when another workgroup becomes the current one.
- **Changed:** The markers are larger: white is the start, black the end, the arrows show the direction, and the circles choose the side. The points can be dragged past the shape, also when it is closed.
- **Changed:** Jaws are round where they hold the part, and the radius in the document is the one at their outer end.
- **Changed:** Ctrl and the left mouse button move the view, as the right button does.
- **Changed:** Every button and field has a name and an explanation, and the names can be shown under the icons. Chosen empty tiles have a colour.
- **Fixed:** Balloons were not shown.
- **Fixed:** The chucks disappeared when the simulation was closed.
- **Fixed:** Markers, selection and NC text of the last part stayed when another part was opened.
- **Fixed:** The simulation could mix changed operations with old toolpaths, and stop the program when an operation was deleted while it played.
- **Fixed:** A file whose operations use a missing tool is refused with a message.
- **Fixed:** Names with a full stop, such as "Shaft 12.5", were saved without the file ending.
- **Fixed:** Digits typed in the Geometry Expert table started the geometry functions.
- **Fixed:** Opening an operation and closing it again could round its numbers.
- **Fixed:** Dimensions drawn at the second spindle show Z and X as seen from it.

## Rev. 17
2026-12-30 · [PR 10](https://github.com/Dandyyo/NordCam/pull/10)

- **Added:** The machine definition (MDD) is a file in the folder `mdd` next to the program. Copy it to another computer to have the same machine there.
- **Added:** The document chooses the MDD apart from the post processor, so several machines can be kept. Each part remembers its own.
- **Added:** Zip files for Linux and Windows that run without installing.
- **Changed:** Changes made to the MDD before this revision are moved to the new file the first time the program starts.

## Rev. 16
2026-12-30 · [PR 7](https://github.com/Dandyyo/NordCam/pull/7)

- **Added:** NordCAM logo, used as the icon of the window and of `nordcam.exe`.

## Rev. 15
2026-12-30 · [PR 6](https://github.com/Dandyyo/NordCam/pull/6)

- **Added:** Click the line between two operations to put the next ones there.
- **Changed:** No toolpaths are drawn when no operation is selected.
- **Changed:** Comma is the decimal point in number fields, also from the number pad.
- **Fixed:** Finishing a face groove in a part with a hole stopped with "no material". It followed the mirror image of the part across the centre line.
- **Fixed:** The markers of a closed shape were not used as limits for the groove.
- **Fixed:** A selection narrower than the insert is no longer used as limits. The program tells you instead.

## Rev. 14
2026-12-30 · [PR 5](https://github.com/Dandyyo/NordCam/pull/5)

- **Fixed:** Contour with a grooving insert left almost all of the finishing stock in the groove. It now finishes both walls the same way as Groove does, when entry and exit are off.

## Rev. 13
2026-12-30 · [PR 3](https://github.com/Dandyyo/NordCam/pull/3), [PR 4](https://github.com/Dandyyo/NordCam/pull/4)

- **Changed:** The stock left for finishing is now also used when another operation does the finishing. Saved groove roughing without finishing therefore leaves 0.1 mm, or the value in the field. Set it to 0 to leave nothing.
- **Fixed:** A groove finish pass in its own operation stopped with "no material" when the roughing had taken everything.
- **Fixed:** Grooves as wide as the insert can be finished.
- **Fixed:** On a slow computer, a late mouse move could shift a dimension while it was dragged.
- **Development:** The drawing speed test has a higher limit on GitHub, where there is no graphics card.

## Rev. 12
2026-12-30 · [PR 2](https://github.com/Dandyyo/NordCam/pull/2)

- **Added:** Face grooving in toolpath, simulation, holder check and post, with a diameter range for the first cut.
- **Added:** Five ways of roughing: from one side, from the middle, every other cut with the ribs afterwards, layer by layer, or plunge and turn sideways.
- **Added:** Three ways of finishing: from both walls, in one cut, or one corner first.
- **Added:** Pecking with a short or full retract, and a separate feed into solid material.
- **Added:** The measured corner can be chosen for every grooving tool.
- **Changed:** There is one grooving tool, and outside, inside or face is chosen in the tool dialog. Older files still open.
- **Changed:** Typed groove limits are now the edges of the insert. Before, the nose went one nose radius past some of them.
- **Changed:** When only the groove is drawn, the material beside it is left alone.

## Rev. 11
2026-12-30 · [PR 1](https://github.com/Dandyyo/NordCam/pull/1)

- **Added:** Dark and light theme, new icons and new fonts.
- **Added:** Open, Save, Undo and Redo on the toolbar, buttons for a new tool or process, and total cutting time above the operations.
- **Changed:** Palettes remember where they were moved.
- **Development:** GitHub builds and tests NordCAM on Linux and Windows. Scripts set up the build environment and run the window tests in parallel.

## Rev. 10
2026-12-30 · [`3ececdc`](https://github.com/Dandyyo/NordCam/commit/3ececdc), [`6aadea6`](https://github.com/Dandyyo/NordCam/commit/6aadea6), [`59928e1`](https://github.com/Dandyyo/NordCam/commit/59928e1)

- **Added:** The second spindle has its own stock, drawing, models and operations, and is always shown when the machine has two spindles.
- **Added:** Six fixed coordinate systems: ZX, XY and YZ for Main and for Sub.
- **Changed:** Chucks are also shown outside the simulation.
- **Changed:** A transfer moves the whole part, which becomes the stock on the other spindle.
- **Changed:** Transfer from main to sub posts `M901` before the part leaves the main spindle and `M902` after. The other way they are swapped.
- **Changed:** The second spindle is turned with `G0U` in place of `G110C2`.
- **Fixed:** The part length can be typed again.

## Rev. 9
2026-12-30 · [`f7ebba8`](https://github.com/Dandyyo/NordCam/commit/f7ebba8)

- **Added:** One or two spindles in the machine definition, with the distance between them.
- **Added:** Chucks from 8" to 15" and a dialog for chuck and jaws. Tool and holder are checked against them.
- **Added:** Own home position, switched on separately for X and Z.
- **Added:** A Utility process that moves the part between the spindles, both ways, with the spindles stopped.
- **Added:** Every function, value and code of the post is described in [postprosessor.md](postprosessor.md) (in Norwegian).

## Rev. 8
2026-12-30 · [`c96be13`](https://github.com/Dandyyo/NordCam/commit/c96be13), [`d2453f6`](https://github.com/Dandyyo/NordCam/commit/d2453f6)

- **Added:** Start and end markers can go past the end of the shape, by dragging or with a number.
- **Added:** Circles beside the shape choose which side the tool runs on.
- **Added:** Entry and exit for contours, each with its own radius, angle and line.
- **Added:** Process groups that can be saved and used again.
- **Changed:** A new part starts without tools. The standard tools are gone.
- **Changed:** With the nose centre on the shape, the tool goes in from the nearest free side.

## Rev. 7
2026-12-30 · [`4d39a62`](https://github.com/Dandyyo/NordCam/commit/4d39a62)

- **Added:** Turning operations directly on a model, or on faces picked on it.
- **Added:** Double-click an empty process place to choose the function and then the tool.
- **Added:** One Do It can take several shapes, and markers can be set with a right click.
- **Changed:** A contour stops at its end marker and no longer takes the shoulder behind it.
- **Changed:** A shape that starts behind the front face leaves the material in front of it.

## Rev. 6
2026-12-30 · [`f814cea`](https://github.com/Dandyyo/NordCam/commit/f814cea)

- **Added:** The tool holder is checked against the stock through every move. A hit marks the operation red, and the program asks before posting.
- **Added:** The holder is shown in the simulation. Tools from older files have no holder measures and are not checked.

## Rev. 5
2026-12-29 · [`3da6c6d`](https://github.com/Dandyyo/NordCam/commit/3da6c6d)

- **Added:** New tool dialog with insert codes, ISO insert shapes, ISO 5608 holders, 13 thread forms and a live preview.
- **Added:** Taper and multi-start threads, flank infeed, run-out and shoulder clearance.
- **Added:** Threads are cut as real helixes in the simulation, and a slider sets the simulation speed.
- **Fixed:** The thread cycle started inside the material. It now starts clear of it.

## Rev. 4
2026-12-29 · [`6a10efb`](https://github.com/Dandyyo/NordCam/commit/6a10efb)

- **Changed:** Dimensions: choose the function, click what to measure, and see the dimension while it moves.
- **Fixed:** The tool tip went one nose radius past the end Z. It now stops at the end Z.
- **Fixed:** Facing without a limit cut beside the part all the way to the chuck. It now stops at the front face.

## Rev. 3
2026-12-29 · [`685c517`](https://github.com/Dandyyo/NordCam/commit/685c517)

- **Fixed:** Geometry can be selected with the mouse, also in front of models.
- **Changed:** A right click ends drawing, so the next click selects.

## Rev. 2
2026-12-29 · [`75a84fb`](https://github.com/Dandyyo/NordCam/commit/75a84fb), [`61aaea3`](https://github.com/Dandyyo/NordCam/commit/61aaea3)

- **Added:** Points, lines and circles that are connected into shapes, and Geometry Expert, which describes a shape row by row.
- **Added:** Dimensions, workgroups and coordinate systems. Solids and sheets can be created and changed.
- **Added:** Machine definition (MDD) with the coolant of the machine. Each process chooses coolant and pressure, and can combine them.
- **Changed:** New interface with tools and processes on the left, operations on the right, and every command in a palette.

## Rev. 1
2026-12-29 · [`87a410e`](https://github.com/Dandyyo/NordCam/commit/87a410e)

First version: CAM for turning on the Mazak Integrex i-450H S.

- Roughing, contour, groove, thread, hole and cut-off operations, and blocks of own G-code.
- Simulation of the cutting, and a post processor that can be edited as text.
- Drawing, and import and alignment of models (STEP, STL, IGES, BREP).
- Interface in Norwegian and English.

## Adding a revision

Every pull request that changes the program, the toolpaths or the post adds a revision here, in the same pull request:

1. Take the next free number. If another pull request took it first, move to the next one when you merge `main`.
2. Add a row at the top of the table and a section above the others, with the date and the pull request.
3. Write in English what the user will notice, as **Added**, **Changed**, **Fixed** or **Removed**. Work on tests and builds goes under **Development**.
4. Write *Yes* under **NC code** when toolpaths or posted code can change.

Changes to documents or tests alone need no revision.
