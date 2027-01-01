## Library

**Library** keeps tools and operations in files, so they can be used in other parts and on other computers.

- **Save**: select tools or operations in the lists, and save them from the library.
- **Tools** are in the order of their numbers, with a dim check mark on those that are in the part already. The search finds name, number, type and holder. A double-click puts a tool in the part. If the tool is already there, the existing one is used.
- When another tool in the part has the number already, the new tool gets the next free one. The status line says so, and so does the balloon of its tile until the tool is opened. Check the number against the magazine. This also holds for tools that come along with operations, processes and process groups.
- **Operations** are saved with their tools and shapes. Put them last in the operation list, or in the process list to use the settings on another shape.
- **Folder…** chooses where the files are. Choose a network drive when several computers share one library.

| File | Contents |
|---|---|
| `.ncam` | A part |
| `.ncamtools` | Tools |
| `.ncamops` | Operations with tools and shapes |
| `.ncamproc` | Processes |
| `.ncamjaw` | A drawn jaw |
| `.mdd` | A machine definition |

## Process groups

A process group is a list of processes with tools and settings. Fill the process list, double-click an empty place, and choose **Save the process list as a group…**. The group is then available in the same window in every part. Missing tools are added when you use it.

## Your own start values

When you always use the same settings, new processes can start with them. Set up one process as you want it, right-click it in the process list, and choose **Use these settings for new processes**. Each kind of process has its own, and turning has one set each for outside and inside. Grooves have one for the front face too.

- The way of working is kept: stock for finishing, pull off, finish cut, pecks, chamfer or radius on corners, chip breaking, entry and exit, the way in and out (but not your own points), coolant and clearance among others. The depth of cut is kept for turning in **Rough**. The direction in thread milling follows the thread, so it is not kept.
- The tool, the limits, the places, the depth of holes, the speed and the feed are not kept. They follow the part, the tool and the material. Speed and feed can be [kept in the tool](Tools#cutting-data).
- When the clearance is the same as in the document, new processes follow the document in each part.
- The title says "with your start values" when a new process uses them. Processes and operations that are there already are not changed.
- **Back to the values of NordCAM** is in the same menu.

The values are in `own-start.ncamstart` in the same folder as the process groups. Delete the file to get all the values of NordCAM back.

## Job report

**Report** makes a setup sheet for the one at the machine.

- You fill in customer, order, drawing, revision, quantity, clamping and notes. They are saved in the part.
- The rest comes from the part: stock and approximate weight, chuck and jaws for each spindle with the largest speed, the tools, the operations, the times, and the NC program that was made last from the part. It says when the part has been changed since. For milling tools and drills it says how far they reach out of the holder, and [the least they have to](Simulation-and-checks#how-far-the-tool-has-to-reach-out). Deactivated operations are left out.
- **The setup** has the zero point, such as "G54, Z0 = finished front face", and how far the stock sticks out of the jaws. There is a time for all the parts when **Quantity** is a whole number above 1. When the date is empty, the report gets the date of today.
- **The tools** have the icon, the insert code when the tool has another name, pitch and form of threading inserts, width and largest depth of grooving tools, the first cut in face grooving, and which corner is measured. The column for the holder has the B angle and the way the spindle turns. How far the tool is out of the holder and how far the holder is out of the mount are told apart.
- **Picture of the workspace** is taken as the part is turned, with room for all of it, so turn it first. Your own view is the same afterwards.

Print it, or save it as a PDF or web page.
