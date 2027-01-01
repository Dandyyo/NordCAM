This page takes you from an empty window to an NC program. The part is a small shaft with a thread. It is drawn here, so you need no model. Follow it once, and you know the way of working for everything else.

![The finished shaft in the simulation](images/first-part-finished.png)

| Measure | Value |
|---|---|
| Stock | ⌀50, 1 mm to face off |
| First step | ⌀20 to Z-25, chamfer 1.5 mm, thread M20x1.5 |
| Second step | ⌀30 to Z-50 |
| Third step | ⌀45 to Z-65, and cut off there |

Z0 is the finished front face, and the part lies in negative Z. X is typed as a diameter.

## 1. Stock and chuck

1. Press **Document** in the toolbar.
2. Type a **Part name**, such as SHAFT, and choose the **Material**.
3. On the **Workspace** tab, type:

   | Field | Value |
   |---|---|
   | **Stock diameter** | 50 |
   | **Stock in front of Z0 (Z+)** | 1 |
   | **Part length** | 65 |
   | **Stock behind the part** | 45 |

4. On the **Chuck and jaws** tab, tick **Show and check the chuck**, and type 30 in **The work goes into the jaws**. The jaws then end at Z-80, well behind the cut-off.
5. Close the window.
6. Press **Ctrl+S**, and choose where to save the part.

More about this: [Document and stock](Document-and-stock), [Chucks and jaws](Chucks-and-jaws).

## 2. The tools

Double-click an empty place in the **Tools** list for each of these. Choose the kind at the top, and type the code.

| Tool | Kind | **Insert code** | Used for |
|---|---|---|---|
| T1 | **Outside turning** | CNMG 120408 | Facing and roughing |
| T2 | **Outside turning** | DNMG 150604 | Finishing |
| T3 | **Outside thread** | 16ER 1.5 ISO | The thread |
| T4 | **Grooving**, **Outside, cut off** | Width 3, corner radius 0.2, largest depth 27 | Cut-off |

Check the **Spindle direction** and the **B axis, main spindle** of each tool against the machine. Press **Typical** to fill in a holder, so that it is checked too.

More about this: [Turning tools](Turning-tools).

## 3. The shape

1. Press **Geometry**, and choose **Geometry Expert**.
2. Fill in one row for each corner. The third row is a chamfer: press **Chamfer** for that row.

   | Row | **End Z** | **End X⌀** | **Length** |
   |---|---|---|---|
   | Start | 0 | 0 | |
   | Line | 0 | 20 | |
   | Chamfer | | | 1.5 |
   | Line | -25 | 20 | |
   | Line | -25 | 30 | |
   | Line | -50 | 30 | |
   | Line | -50 | 45 | |
   | Line | -65 | 45 | |

3. Press **Create the shape**.

![The shape in Geometry Expert](images/geometry-expert.png)

The shape is drawn while you type. Only the upper half is needed.

More about this: [Draw geometry](Draw-geometry#geometry-expert). If you have a model instead: [Import and align a model](Import-and-align-a-model).

## 4. Face off

1. Double-click an empty place in the **Processes** list. Choose **Rough**, and then T1.
2. Set **Approach type** to **Front face**.
3. Set **Finish stock** to 0, and untick **Finish pass along the shape**.
4. Tick **End Z**, and type 0.
5. Click the shape in the workspace. It gets a blue line with [markers](Markers-and-sides).
6. Press the green **Do It**.

The first operation is now in the **Operations** list, and its toolpath is drawn. Cuts are green, and rapid moves are red and dashed.

## 5. Rough and finish in one go

1. Press **Clear** below the process list. The operation stays.
2. Make a **Rough** process with T1. Keep **Outside (OD)**, a **Depth of cut (radius)** of 2 and a **Finish stock** of 0.2.
3. Make a **Contour** process with T2 in the next empty place. Its **Finish stock** is 0.
4. Click the shape.
5. Check the markers: the blue arrow shows the way the cut goes, and the blue circle the side the tool is on. It should be on the outside.
6. Press **Do It**. You get two operations, one from each process.

![The toolpaths for roughing and finishing](images/first-part-toolpaths.png)

If the process has an orange line about the speed, read it. Here it says that 1200 rpm is too slow to give the whole cutting speed on such a small diameter. It is a piece of information, not an error. **Largest spindle speed** decides, and it must be a speed that the chuck and the clamping can take.

## 6. The thread

1. Press **Clear**, and make a **Thread** process with T3.
2. Click the shape. **Diameter from the selected shape** reads ⌀20, and the line below says M20x1.5.
3. Tick **Start Z** and type 0. Tick **End Z** and type -20.
4. Set **Run-out** to 1, and press **Do It**.

More about this: [Thread](Thread-turning).

## 7. Cut off

1. Press **Clear**, and make a **Cut off** process with T4.
2. Tick **Finished face Z**, and type -65. The insert cuts behind that face.
3. Press **Do It**. You do not have to select a shape.

## 8. Check it

1. Press **Simulation**, and then play.
2. Look at the operations. A yellow sign is a warning, and a red one is an error. Hold the mouse over the tile to read it. In this example there should be none.
3. When something is wrong, double-click the operation, change it, and press the orange **Redo**.

To see whether everything was machined, compare the work with the finished part. That needs a shape or a model marked as the finished part. See [Simulation](Simulation) and [Collision and other checks](Collision-and-other-checks).

## 9. The NC program

1. Press **Post**.
2. Read the warnings at the top. Here it says **No operation has a warning.**
3. Press **Make the program**, and read it.

![The program in the Post window](images/post.png)

> [!CAUTION]
> No program from NordCAM has been tried on the machine yet. Read every line, and dry-run it without a workpiece first.

More about this: [NC program](NC-program).

## What next

- Save the tools, so that you do not have to make them again: [Library](Library)
- Double-click operation 2 to get the processes from step 5 back, and save them as a group: [Groups and start values](Process-groups-and-start-values)
- Put in the speeds and feeds you use: [Cutting data](Cutting-data)
- Print the sheet for the machine: [Job report](Job-report)
