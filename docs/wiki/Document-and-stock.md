**Document** in the toolbar has everything that applies to the whole part: the machine, the material, the unit, the stock, the chucks and the home position. Fill it in first.

![The document palette](images/document.png)

## General

| Field | What it is |
|---|---|
| **Part name** | The name in the program and in the job report |
| **Program number** | The number the program starts with |
| **Machine (MDD)** | The [machine definition](Machine-definition). Only what this machine has is shown in the rest of NordCAM. |
| **Post processor** | The [file that writes the NC program](Post-processors). It follows the machine, until you choose another one. |
| **Material** | The material of the part: one of the steels, cast iron, aluminium, brass and bronze, titanium, heat-resistant alloy or plastic. It decides the [cutting data](Cutting-data) and the weight. |
| **Unit** | Millimetres or inches, see below |

The buttons beside the fields are **New…**, **Open…**, **Close**, **Save**, **Save as…**, **Save copy**, **Edit MDD…** and **New machine…**.

What you write on the **Comments** tab is shown when the part is opened, and written at the start of the program.

### Millimetres or inches

**Unit** applies to fields, dimensions, tables and the NC program (G21 or G20). The cutting speed is shown in m/min or feet/min. The part keeps its size when you change the unit.

- Every tool has a unit of its own, so you can mix metric and inch tools. New tools get the unit of the document.
- G-code you have typed yourself is not converted.

## Machining preferences

| Setting | What it does |
|---|---|
| **Tolerance for curves from models** | How far the toolpath may be from a curve in the model. Smaller is more exact, and gives a longer program. |
| **Milling is programmed to** | The edge or the centre of the cutter. Only on machines that mill. |

**Milling is programmed to** counts when **Cutter compensation** (G41 and G42) is on in **Contour (mill)** or **Thread (mill)**. It decides what the tool table of the machine must have:

| Choice | The program has | The tool table must have |
|---|---|---|
| **Edge of the cutter** | The shape itself | The whole radius of the cutter |
| **Centre of the cutter** | The path of the centre | Only the difference, 0 for a cutter of the right size |

> [!CAUTION]
> The wrong value in the tool table gives an error as large as the whole radius. The program has a comment that says what the table must have. Check it before you run.

## Stock

The stock is on the **Workspace** tab. The picture shows its measures. A measure lights up while you are in its field, and a click on the measure goes to the field.

### Round stock

| Field | What it is |
|---|---|
| **Stock diameter** | The diameter of the bar |
| **Stock hole diameter** | The hole through the stock. 0 for a solid bar. |
| **Stock in front of Z0 (Z+)** | How much there is to face off |
| **Part length** | The length of the finished part. It follows the finished part until you type a length. Tick **Follows the finished part** to go back. |
| **Stock behind the part** | How far the stock goes on behind the part. Remember the grip of the jaws, and the width of the cut-off insert. |

Below the fields you see how long to cut the stock, and about what it weighs.

### Rectangular stock

Choose **Rectangular** under **Stock**.

- **In turning** it lies in the middle of the spindle. Type **Width** and **Height**. Turning starts outside the corners, so 80 × 60 mm counts as ⌀100.
- **On a milling machine** you also choose where **X0**, **Y0** and **Z0** are: a side, the middle, or **Own distance**. Z0 is the top or the underside of the finished part.

**Around the finished part…** takes the measures from the model, and adds what you type for the sides, above and below.

### Another shape as the stock

- **A model**, such as a casting: right-click it, and choose **Use as stock**.
- **A drawn shape**: set the type of its workgroup to **Part stock, turned**.

The measures are then taken from the shape. **Use the numbers here instead** goes back to the fields.

### Stock in the second spindle

On a machine with two spindles, choose **Second spindle** at the top of the tab. **A stock of its own in this spindle** makes it independent of the main spindle. Without it, the part comes from there. See [Two spindles](Two-spindles).

## Workspace

| Setting | What it does |
|---|---|
| **Show X as** | Diameter or radius, in fields and in the program view |
| **Clearance for new processes** | How far from the stock the tool goes from rapid to feed. Each process can be given its own. |

## Chuck and jaws

See [Chucks and jaws](Chucks-and-jaws).

## Home position

Here you can choose where the tool goes at the start of the program and after every tool.

- **Off**: the tool goes to the normal home position of the machine.
- **Own home position in X** and **Own home position in Z** can be turned on one at a time. The numbers are **machine coordinates**, and are written after G53 as they stand.

To find the numbers:

1. Move the tool by hand to a place where it can change.
2. Read the number off the screen of the machine where it shows the machine coordinates.
3. Type it with its sign.

Below the fields you see the lines as they become in the program. X always moves before Z. A yellow text tells when the number is farther than the machine can move.

> [!WARNING]
> Tools change at this place, and NordCAM does not check the moves to and from it for collisions. It does not know which way the axes count either. Check the numbers and their signs on the machine.
