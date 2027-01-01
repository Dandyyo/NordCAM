A **workgroup** keeps geometry apart, like a layer. A **coordinate system** decides which plane you draw in, and where its zero point is.

## Workgroups

**Workgroups** in the toolbar opens the list. The arrow beside the button chooses the current one quickly.

- **Click a row** to work in that workgroup. What you draw goes there, and its name has a mark.
- **The eye** shows a workgroup also when another one is the current one. The current one is always shown. Its eye is drawn weaker when it is off.
- **New workgroup** makes an empty one.
- **New category** makes a folder. Drag rows to it. While a category is selected, new workgroups are made in it.
- **Workgroup info…** has the comment, the category and the **type**:

| Type | What it does |
|---|---|
| **Part geometry** | Ordinary geometry |
| **Part stock, turned** | The closed shape in the workgroup is the stock, turned around the centre line |

To use a drawn shape as the finished part, make its workgroup the current one and choose **View → Use as finished part**.

### Change a whole workgroup

These are in the right-click menu of the list, and some of them in the **Modify** menu. Most of them work on **all the visible workgroups**, so hide the ones you want to leave alone.

| Command | What it does |
|---|---|
| **Duplicate the visible workgroups** | A copy of each, in new workgroups |
| **Duplicate and move…** | Copies, each moved and turned the same amount further |
| **Move…**, **Turn…**, **Mirror…**, **Scale…** | Moves, turns, mirrors or scales what is there |
| **Set the depth…** | Where the geometry lies along the depth axis |
| **Curves to lines…** | Divides curves into short lines |
| **Reverse the arcs** | The arcs go the other way round |
| **Change CS, keep the place in space** | Moves the geometry to the current coordinate system. It stays where it is, and gets new numbers. |
| **Change CS, keep the coordinates** | Moves it to the current coordinate system. It keeps its numbers, and moves in space. |
| **Sort by comment** | Sorts the list, and gives the workgroups new numbers |
| **Show all**, **Show only the current one** | Turns the eyes on or off |
| **Delete the hidden workgroups** | Deletes those that are not shown, with their geometry |
| **Merge the visible workgroups** | Puts all of them in the current one |

**Window → Workgroup manager** is a table of all workgroups, with the number of elements in each.

## Coordinate systems

**Coordinates** in the toolbar opens the list, and a palette to change them. The arrow beside the button chooses the current one quickly.

A machine with two spindles always has six systems. They cannot be changed or deleted.

| System | Plane |
|---|---|
| **Main ZX**, **Sub ZX** | The lathe plane. Draw turned shapes here. |
| **Main XY**, **Sub XY** | The front face. Draw what is milled from the front here. |
| **Main YZ**, **Sub YZ** | From the side |

**Sub** is the second spindle. What you draw or import there has its Z0 on the front of the part in that spindle.

In the palettes, **H** is the horizontal axis of the system, **V** the vertical one, and **D** the depth, straight out of the plane.

### Make a new one

1. Press **New CS**. It starts as a copy of the current one.
2. Put it where you want it:

| Button | What it does |
|---|---|
| **Lathe plane ZX**, **End face XY**, **From the side ZY** | Gives it one of the ordinary planes |
| **From a flat face** | Puts it on the face that is selected on the model |
| **From three points** | The origin, a point along the horizontal axis, and a point towards the vertical axis |
| **Move the origin** | Moves the origin to the selected point |
| **Turn the depth axis** | Turns the depth axis the other way |
| **By numbers** | Name, directions, origin, angles and distance |

When the part shows X as a diameter, **Origin X⌀** is typed as a diameter too. A minus puts it on the other side of the centre line.

You rarely need your own coordinate systems for milling on a model, because NordCAM finds the plane from the faces you select. They are useful for drawing in a [tilted plane](Milling#tilted-planes), and for [locking a process to a plane](Milling#lock-to-a-coordinate-plane).

### The right-click menu

**Rename…**, **Current coordinate system**, **New CS**, **Look straight at it** and **Delete**. One with geometry in it cannot be deleted.

**Ctrl+H** looks straight at the current coordinate system.
