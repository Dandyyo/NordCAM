Most work starts with a click on the model. NordCAM always shows what a click will take, before you click.

![A pocket lights up, and the text tells what it is](images/select-pocket.png)

## With the mouse

Hold the mouse over the model. What a click takes lights up, and the text beside the mouse tells what it is, with its measures.

| Mouse | Selects |
|---|---|
| Click | A face, a whole hole or an edge |
| Double-click | What belongs together: all the holes that are alike, a pocket with its walls, or the whole outline |
| Three clicks | The whole model |
| Ctrl or Shift + click | One more, or one less |
| Tab | The next thing under the mouse, also behind the model. Click to take it. |
| Drag a box to the right | Only what is all inside the box |
| Drag a box to the left | Also what the box touches |
| Esc | Nothing |

After a moment, the status bar tells what a double-click would take.

## Choose what a click takes

The bar over the workspace decides what a click can take.

| Button | A click takes |
|---|---|
| **Auto** | What the process that waits can use, see below |
| **Faces** | One face, also inside a hole |
| **Holes** | Only holes, also through the model. A double-click takes all that are alike. |
| **Outlines** | All the edges round a pocket, an island or a face. Point near the outline you want. |
| **Edges** | One edge. A double-click takes the whole outline. |
| **Points** | A corner of the model |
| **Models** | The whole model. A double-click puts it in the [bag](Import-and-align-a-model#body-bag). |

With **Auto**, the process in the process list decides:

| Process | A click takes |
|---|---|
| **Holes (mill)**, **Thread (mill)** | Whole holes, also by their edge |
| **Contour (mill)**, **Rough (mill)**, **Dynamic (mill)** | Faces, holes, and the whole outline when you point at an edge |
| Turning | Faces |
| None | Faces, holes and edges |

- **Add** is the same as holding Ctrl. Use it when you select many things.
- The text to the right tells what is selected, such as "4 holes ⌀8".
- What is selected stays selected when you change the button.
- **Select nothing** forgets the selection.

## From a list

**On the model…** lists all the holes, flat faces, diameters and radii of the model, sorted by size.

![The list of what the model has](images/select-list.png)

- Hold the mouse over a line to see where it is, also behind the model.
- Click the line to select it, with Ctrl for more.
- Open a line to choose one at a time.

## From the right-click menu

- **Under the mouse** has everything that lies under the mouse, from the front to the back.
- **Select with it** has what belongs together: all holes with this diameter, faces at this height, faces with this radius, and edges or faces that run into each other.

## Good to know

- Geometry in another workgroup is grey. Double-click it to make that workgroup the current one.
- **Delete** removes only models that are selected as a whole, so you cannot delete a model by selecting one of its faces.
- When a whole pocket is selected, its bottom is milled. When only the walls or a hole are selected, the line at their foot is used.

## Take a number from the model

Every number field can get its number from the model or the drawing.

1. Click in the field.
2. Hold **Alt**, and click a point, an edge or a face. The mouse shows the number before you click.

| Field | What it gets |
|---|---|
| A diameter | The diameter |
| A Z | Z, as seen from the spindle of the operation |
| A length | The length of the edge or face, or the depth from Z0 |
| A radius | The radius |
| An angle | The angle to the centre line |

Some Linux desktops use Alt + click to move windows. Then right-click the field, choose **Take from the model…**, and click without Alt.
