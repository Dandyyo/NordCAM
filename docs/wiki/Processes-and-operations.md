- A **process** is a machining function with a tool and settings. It is a recipe, and says nothing about the finished toolpath.
- An **operation** is a finished toolpath, made from a process on a shape you selected. The operation list is the program.

The way of working is always the same: **process → shape → Do It**.

## Make a process

**Step by step:**

1. Double-click an empty place in the **Processes** list.
2. Choose the type of machining, or a [process group](Process-groups-and-start-values).
3. Choose the tool. When no tool fits, the window says what the process needs. **New tool…** makes one of the right kind, and one you take from the library while the window is open comes straight into the list.
4. The process dialog opens. Fill it in.

**Or drag:** open **Machining**, and drag a function and a tool to the same place. Drop on the line between two tiles to put a new one in between. Double-click a function to put it in the next free place. With Alt + double-click, all the selected processes get it.

| Turning | Holes | Milling | Other |
|---|---|---|---|
| [Rough](Rough) | [Holes](Drill-on-the-centre-line) | [Contour (mill)](Contour-milling) | [Cut off](Cut-off) |
| [Contour](Contour) | [Holes (mill)](Holes-with-the-milling-spindle) | [Rough (mill)](Rough-milling) | [Add G-code](Add-G-code) |
| [Groove](Groove) | [Hole recipe](Hole-recipe) | [Dynamic (mill)](Dynamic-milling) | [Utility](Two-spindles#move-the-part-with-utility) |
| [Thread](Thread-turning) | | [3D (mill)](3D-milling) | |
| | | [Thread (mill)](Thread-milling) | |

You can have several processes in the list. **Do It** then makes all of them on the same shape, in the order of the list. That is how you rough and finish in one go.

## Do It

1. [Select what to machine](Select-on-a-model): a shape, several shapes, a whole model, or faces on a model.
2. For turning, check the blue line between the [markers](Markers-and-sides).
3. Press the green **Do It** (Ctrl+D).

While **Machining** is open, a small window **Machine the selection** has the same buttons beside the shape.

New operations are put last. To put them somewhere else, click the line between two operations first. Click it again to turn it off. An empty place that you click gets a colour, and then the new one goes there.

## Change an operation

1. Double-click the operation. Its processes, tool, geometry and markers come back.
2. Change what you want.
3. Press the orange **Redo** (Ctrl+R).

- The button at the top of the process dialog does what it says: **Do It** when no operation is selected, and **Redo 3** when it replaces operation 3. Select none of the operations to make new ones instead.
- **Changed, press Redo** on an operation means that the process or the markers have been changed since it was made. The operation and the NC program have the old numbers until you press **Redo**.
- If **Do It** makes the same operations once more, the status bar says so. Ctrl+Z takes it back.

## Calculation

When you change something, only the operations you changed are calculated. The others keep the toolpaths they have. Turning is ready at once. Milling can take seconds, and milling directly on a model longer. A small window then shows how far it has come.

Operations after the one you changed can have been made from a workpiece that is another one now. They are marked **Outdated**:

- Their toolpath is still shown, but it is the old one. Do not trust the simulation or the warnings of an outdated operation.
- Press **Calculate** below the operations, or F5, to calculate them. **Edit → Calculate the outdated operations** is the same.
- [Post](NC-program#outdated-operations) never writes an outdated toolpath. It asks, and calculates them first.
- If you undo the change, they are right again without being calculated.
- A change of the stock, the finished part or the clamping makes all the operations outdated. A new tool only concerns the operations that use it. Comments and coolant change no toolpath.

The toolpaths are [saved with the part](Files-and-versions#the-toolpaths-are-in-the-file).

- You can go on working meanwhile. If you change something, the calculation starts again with the change.
- Close the window if it is in the way. The percent is also shown below the operations.
- The first time a detailed model is used, the window **Reading the model** comes. The program then waits until it is ready.
- **Edit → Calculate all operations again** makes all the toolpaths again, also those that are in order. The stock in the simulation of a thread mill can be finer afterwards, when the thread was added last.

## The lists

Only the toolpaths of the selected operations are shown. Hold the mouse over a tile to see side, speed, feed, depth of cut, time and warnings.

**Total time** at the bottom is cutting, rapid moves and tool changes. Hold the mouse over it to see each of them. The rapid speed and the time for a tool change come from the [machine definition](Machine-definition). Loading the part is not in it.

Drag a tile to move it. Ctrl + click selects more than one, and Shift + click all between. Right-click for the rest:

### Tools

| Choice | What it does |
|---|---|
| **Open…**, **New tool…** | Changes the tool, or makes one |
| **Copy** | A copy, as a start for a similar tool |
| **Move to…** | To a place by its number |
| **Delete** | Also deletes the operations that use the tool. It asks first. |
| **Find…** | By number or name |
| **Sort by number**, **Sort by type** | Sorts the list |
| **Save in the library…**, **Take from the library…** | See [Library](Library) |
| **Save the selected tools…**, **Load tools…** | The same, with a file anywhere |

### Processes

| Choice | What it does |
|---|---|
| **Open…**, **Open the tool…** | Opens the process or its tool |
| **Change the process**, **Change the tool** | Choose another one |
| **Use these settings for new processes** | See [Start values](Process-groups-and-start-values#your-own-start-values) |
| **Lock to coordinate plane** | Milling from a [plane you choose](Milling#lock-to-a-coordinate-plane) |
| **Save the processes…**, **Load processes…** | In a `.ncamproc` file |
| **Move to…**, **Delete** | Order and removal |

**Clear**, below the list, empties it. The operations stay.

### Operations

| Choice | What it does |
|---|---|
| **Operation data…** | See [below](#operation-data) |
| **Open the processes** | The same as a double-click |
| **Open the tool…** | Opens the tool of the operation |
| **Deactivate**, **Activate**, **Activate all** | See [below](#turn-an-operation-off) |
| **Simulate only this operation**, **Simulate to this operation** | See [Simulation](Simulation#one-operation-at-a-time) |
| **Show the problem in the simulation** | Goes to the place where something is wrong |
| **Optional stop in the simulation before this one** | Only stops the simulation, not the machine |
| **Toolpath to geometry** | Draws the toolpath as geometry. Turning only. |
| **Redo the selected operations** | Makes them again from the processes |
| **Lock the data**, **Unlock the data** | See below |
| **Duplicate** | A copy, last in the list |
| **Put new operations before this one**, **Put new operations last** | Where **Do It** puts the next ones |
| **Move to…**, **Delete** | Order and removal |
| **Save in the library…**, **Take from the library…** | See [Library](Library) |
| **Find…** | By tool number or comment |
| **Sort by tool number** | Fewer tool changes. Check that the order is still right. |
| **Remove the gaps** | Takes away empty places in the list |

Operations run in the order of the list. NordCAM calculates each of them on the stock as the ones before have left it.

## Operation data

Right-click an operation and choose **Operation data…**.

| Setting | What it does |
|---|---|
| **Comment** | Shown on the tile, and written in the program |
| **Stop after the operation** | **None**, **Optional stop (M1)** or **Program stop (M0)** |
| **It is meant to cut into the finished part** | For milling and drilling of something that is not drawn in the model. The [warning](Collision-and-other-checks#milling-and-drilling-into-the-finished-part) goes away for this operation. |
| **Lines before**, **Lines after** | Your own G-code around the operation |
| **Keep speed, feed, coolant and comment when it is redone** | Locks them. **Redo** then leaves them as they are, and the status bar says so. **Lock the data** in the menu does the same. |

## Turn an operation off

Right-click and choose **Deactivate**, or press Ctrl+Shift+D. Use it to try the program without an operation, or to keep a variant that you do not use now.

- It stays in its place with everything it has, but is grey and crossed out. It is not calculated, simulated, in the program, in the report or in the total time.
- The next operations are calculated as if it was not there. If you turn off a roughing operation, the finishing tool meets the whole stock, so look for red warnings.
- **Post** tells which operations are not in the program.
- **Redo** on a deactivated operation changes it, but does not turn it on.

## Managers

The **Window** menu has tables with everything in columns:

| Table | Shows |
|---|---|
| **Tool manager** | Number, name, type, measures, holder, which operations use the tool, the time in the cut, and how many parts an edge lasts |
| **Process manager** | Process, tool, spindle, speed, feed, depth of cut, coolant and comment |
| **Operation manager** | The same for the operations, with the time |
| **Workgroup manager** | Workgroups, categories and the number of elements |

The feed is in mm/rev for turning and drilling, and in mm/min for milling.

## When the model or the shape is changed

Operations follow the model and the geometry they were made from, but not always all the way:

| Operation | What happens |
|---|---|
| **Milling** | It remembers the faces, edges and holes. When one of them is changed, moved or gone, the operation gets a **yellow** sign. Select again, and press **Redo**. |
| **Holes (mill)** | The holes are in the table of the process. Open the operation, select the holes, press **From the selection**, and then **Redo**. |
| **3D (mill)**, **Rough (mill)** directly on the model | They follow the faces when the whole model is moved. When the faces cannot be found again, the operation turns **red**, and has no toolpath until you have selected again. |
| **Turning** | The shape is calculated again, but the start and the end in Z stay. It gets a **yellow** sign when a marker is no longer on the shape. Look at the markers, and press **Redo**. |

When several shapes were selected in the same **Do It**, all the operations from it get the sign when one of them is changed.

Operations from older files do not remember what they were made from. Select the shape and press **Redo** once, and they do.
