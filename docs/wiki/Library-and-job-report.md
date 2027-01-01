## Library

**Library** keeps tools and operations in files, so they can be used in other parts and on other computers.

- **Save**: select tools or operations in the lists, and save them from the library.
- **Tools** are put in the part with a double-click. If the tool is already there, the existing one is used.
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

## Job report

**Report** makes a setup sheet for the one at the machine.

- You fill in customer, order, drawing, revision, quantity, clamping and notes. They are saved in the part.
- The rest comes from the part: stock and approximate weight, chuck and jaws for each spindle with the largest speed, the tools, the operations, the times, and the NC program that was made last from the part. It says when the part has been changed since. For milling tools and drills it says how far they reach out of the holder, and [the least they have to](Simulation-and-checks#how-far-the-tool-has-to-reach-out). Deactivated operations are left out.
- **Picture of the workspace** is taken as it stands, so turn and zoom the view first.

Print it, or save it as a PDF or web page.
