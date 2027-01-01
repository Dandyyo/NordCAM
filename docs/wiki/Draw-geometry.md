You only need to draw when there is no model, or when you want a border or a shape that the model does not have. **Geometry** in the toolbar opens the palette with everything for it.

![The Geometry palette](images/geometry-palette.png)

## How drawing works

1. Choose the [coordinate system](Workgroups-and-coordinate-systems#coordinate-systems) to draw in. **ZX** is the lathe plane, and **XY** is the front face.
2. Make points, lines and circles. Lines have no ends, and circles are whole, **until you connect them**.
3. **Connect** the features where they meet. That trims them, and makes one shape.
4. Select the shape and use it in a process.

> [!IMPORTANT]
> A shape must be connected before it can be machined. If NordCAM says "Connect its features first", two of them do not hang together yet.

Three ways are quicker when they fit:

- **[Geometry Expert](#geometry-expert)** for a turned outline with measures from a drawing. It connects by itself.
- **Lines with the mouse** for a quick outline. They are connected from click to click.
- **Geometry from solids** when you have a model.

### Keys while you draw

| Key | What it does |
|---|---|
| 1 to 9 | The buttons in the palette, in order |
| Enter | Makes the feature, and goes back to the palette |
| Shift+Enter | Makes it, and keeps the window open for the next one |
| Esc | Goes back |
| Right-click | Ends drawing with the mouse |

The button in front of a point field chooses between typing the coordinates (pressed) and using points that are selected in the workspace (not pressed).

When several answers are possible, such as two tangent lines, they are drawn in green. Click the one you want, and press **OK**.

## Points

| Function | What it makes |
|---|---|
| **By coordinates** | A point where you say. It can also move a selected point. |
| **By angle and distance** | A point at an angle and a distance from another point. |
| **Bolt circle** | Points evenly spaced on a circle. Type the diameter, the number of points and the start angle. |
| **Pattern in rows** | Points in rows and columns, or **Only the outside** of the pattern. |
| **Centre of circles** | A point in the centre of every selected circle. |
| **Middle** | The point in the middle of two selected points, or of trimmed lines. |
| **On a circle** | A point on the selected circle, at an angle. |
| **Where features meet** | The point where two selected features meet. They are connected there when both are free. |
| **With the mouse** | Points on a grid that you choose. |

With two features selected, the **Point** button goes straight to the point where they meet, and connects them.

## Lines

| Function | What it makes |
|---|---|
| **Through two points** | A line through two points. |
| **Point and angle** | A line through a point, at an angle. |
| **Angle and tangent to a circle** | The two lines at an angle that touch the selected circle. Choose one. |
| **Parallel** | Two lines at a distance from the selected line, one on each side. |
| **At a right angle** | A line through a point, at a right angle to the selected line. |
| **Along an axis** | A horizontal or vertical line at a distance from the origin. |
| **With the mouse** | Connected lines from click to click. A click on the first point closes the shape. You can also type a position and press Shift+Enter. **Rapid** marks the lines as rapid moves. |

With two points selected, the **Line** button makes the line through them. With circles selected, it finds the tangent line.

## Circles

| Function | What it makes |
|---|---|
| **Radius and centre** | Circles with one radius around one or more points. |
| **Centre and a point on the circle** | The first point is the centre, and the second lies on the circle. |
| **Radius and two points** | The circles with this radius through two points. |
| **Radius and two features** | The circles with this radius that touch two points, lines or circles. |
| **Three features** | The circles that touch three points, lines or circles. |
| **With the mouse** | Click the centre or the edge, move, and click again. A radius above 0 fixes the size. |

## Shapes

| Function | What it makes |
|---|---|
| **Text** | The outline of letters in any font on the computer, with the height you type. |
| **Offset** | Two copies of the selected shape, one on each side of it. **Square outside corners** keeps the corners sharp. |
| **Rectangle** | A rectangle placed by one of nine points, with a fillet radius if you like. |
| **Polygon** | A regular polygon, measured to the flats or to the corners. |
| **Ellipse** | An ellipse from its two radii. |
| **Gear** | Teeth with involute sides. Type the pitch diameter, number of teeth, pressure angle, addendum, dedendum and fillets. It can be an inside gear, or **Only one tooth**. A tooth width of 0 is half the pitch. |
| **Cam** | A rise or fall between two radii, with uniform velocity, harmonic, cycloid or modified sine motion. |
| **Combine or trim shapes** | See below. |
| **With the mouse** | A rectangle, polygon or ellipse from two clicks. |

**Combine or trim shapes** works on two or more shapes. The one you select first is the one that is kept or cut.

| Method | Result |
|---|---|
| **Union** | One shape around all of them. |
| **Subtract the others from the first** | The first one, without what the others cover. |
| **Overlap** | Only what they have in common. |
| **Keep the part inside the last** | Cuts the others by the last shape, which must be closed. |
| **Keep the part outside the last** | The same, but keeps what is outside. |
| **Divide at every crossing** | All of them, cut up where they cross. |

**Keep the originals** leaves the shapes you started with.

## Curves

Select the points in the order the curve should follow, or click them.

| Function | What it makes |
|---|---|
| **Lines through points** | Straight lines from point to point. With a tolerance, points that make no difference are left out. |
| **Curve through points** | A smooth curve through the points. **Blending** is by chord length, uniform or centripetal. With a tolerance above 0 the curve may pass beside the points by that much. |
| **Curve from control points** | The points pull the curve towards them. Only the first and the last lie on it. |
| **Curve to lines** | Replaces the selected curves with short lines within a tolerance, so they can be edited. |

**Close the shape** joins the last point to the first.

## Chamfers and fillets

Select one or more connected points first.

| Function | What you type |
|---|---|
| **Fillet** | The radius of the rounded corner. |
| **Chamfer by its side** | How far the chamfer goes along each line. |
| **Chamfer by its depth** | How deep the chamfer goes into the corner. |
| **Chamfer by its length** | The length of the chamfer itself. |

You often do not need to draw them. **Rough** and **Contour** can [break sharp corners](Contour#sharp-corners) by themselves.

## Geometry from solids

Takes geometry out of a model, into the current coordinate system.

| Function | What it takes |
|---|---|
| **Faces, edges and points** | What is selected on the model. |
| **Holes** | A circle and a centre point for every hole along the depth axis. |
| **Section** | The outline where the plane of the coordinate system cuts the model. |
| **Turned outline** | The outline of the model spun around the horizontal axis. Use it for turning a part that is not round. |
| **Outline** | The outside of the model, seen straight at the coordinate system. |

## Connect and disconnect

- Select two features and press **Connect / disconnect**. They are trimmed where they meet. If they meet in two places, choose one.
- Select a connected point and press it again to take the corner apart.
- **Select the whole shape** in the right-click menu takes everything that hangs together.

## Geometry Expert

Geometry Expert describes a shape row by row, the way the measures stand on a drawing. Each row is a line, an arc, a chamfer or a fillet. NordCAM works out what you leave out, and shows the shape while you type.

![Geometry Expert with a turned outline](images/geometry-expert.png)

| Button | Key | The row is |
|---|---|---|
| **Line** | Alt+1 | A straight line |
| **Chamfer** | Alt+2 | A chamfer between the rows before and after |
| **Fillet** | Alt+3 | A rounding between the rows before and after |
| **Clockwise arc** | Alt+4 | An arc |
| **Counter-clockwise arc** | Alt+5 | An arc |
| **Close the shape** | Alt+6 | Goes back to the start |
| **Insert row** | Insert | A new row before this one |
| **Delete row** | Alt+K | Takes the row away |
| **Create the shape** | Ctrl+Enter | Makes the geometry |

| Column | What to type |
|---|---|
| **Ref** | Worked out by NordCAM. Green is finished, blue is settled when you type the next row, and dark has too little. The first row is called **Start**. |
| **End Z**, **End X⌀** | Where the line or arc ends. |
| **Angle** or **Radius** | The angle of a line, or the radius of what is round. |
| **Length** | The length of a line, or the size of a chamfer. |
| **Point/centre** | A point that the line goes through, or the centre of the arc. |

Type only what the drawing gives. If a line has an angle and the next one an end point, NordCAM finds the corner. When you type more than a row can use, the oldest number goes. The line below the table tells what the row still needs.

**To change a shape that is there**, open Geometry Expert and click the shape. It stays in its own coordinate system, with its depth.

A row that is not finished must be finished or deleted before the shape is made.

## Properties of a feature

Right-click a feature and choose **Properties…** (Alt+Enter). You can change the angle, the radius or the depth, and mark it:

| Mark | What it is for |
|---|---|
| **Wall** | The normal choice. The tool stays on its side. |
| **Air** | An open side in [Rough (mill)](Rough-milling#open-sides) and [Dynamic (mill)](Dynamic-milling). The tool goes past it. |
| **Feed** and **Rapid** | How the line is run. It is kept and shown, but does not change the turning toolpaths. |

Connected features are changed in Geometry Expert, or after you disconnect them. With several features selected, the depth, the side and the motion are set for all of them.

## Dimensions

**Dimensions** in the toolbar measures the drawing and writes the numbers in it. Choose the function, click what to measure, and click where the dimension should stand.

| Function | Measures |
|---|---|
| **Along the points** | The distance straight between two points. |
| **Horizontal**, **Vertical** | The distance along one axis. |
| **Horizontal from the origin**, **Vertical from the origin** | From the origin to the point. |
| **Coordinates of a point** | Both numbers of a point. |
| **Radius**, **Diameter** | A circle or an arc. |
| **Angle between lines** | Two lines. |
| **Angle to the horizontal axis**, **Angle to the vertical axis** | One line. |
| **Text** | Your own words. |

- **From point to point through the whole selection** makes one dimension for each pair.
- Drag the text to move it. Delete it with the Delete key, or drag it to the trash.

## Change what is drawn

| Command in **Modify** | What it does |
|---|---|
| **Reverse arc** (Ctrl+T) | The selected arc goes the other way round its circle. |
| **Move and turn the selection…** (Ctrl+M) | Moves, turns or copies the selected models and geometry. |
| **Curves to lines…** | Divides arcs and curves into short lines. |

The commands that work on whole workgroups are in [Workgroups](Workgroups-and-coordinate-systems#change-a-whole-workgroup).
