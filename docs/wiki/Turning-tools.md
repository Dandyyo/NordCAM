A new part starts without tools. **Double-click an empty place in the tool list** to make one, or take one from the [library](Library).

![The tool window](images/tool-dialog.png)

## Make a tool

1. Double-click an empty place in the tool list. To change a tool, double-click the tool.
2. Choose what kind of tool it is at the top:

   | Kind | Used for |
   |---|---|
   | **Outside turning** | Rough, contour and facing, outside |
   | **Boring bar** | Rough and contour in a hole |
   | **Outside thread**, **Inside thread** | [Threads](Thread-turning) |
   | **Grooving** | [Grooves](Groove) and [cut-off](Cut-off). Outside, in the face or inside. |
   | **Drill** | [Drilling](Drill-on-the-centre-line), also NC spot drills |
   | **Centre drill** | Centre holes |
   | **Milling** | [Milling tools](Milling-tools), taps and reamers |

3. Type the insert code, or choose with the buttons.
4. Fill in the [holder](#the-holder), so that it can be checked.
5. Check the **tool number**, the **spindle direction** and what the tool is **measured to**.

**The picture** has the measures. A measure lights up while you are in its field, and a click on the measure goes to the field. **Whole tool** shows the holder too.

Below the picture you see which operations use the tool. A change goes for them too. When you change the kind, NordCAM remembers the measures you had, and they come back if you go back to it.

## Turning inserts

Type the code in **Insert code**, and the fields follow:

| You type | You get |
|---|---|
| `CNMG 120408` | The insert from a metric code |
| `CNMG 432` | The same insert from an inch code |

Or choose **Insert shape** and the holder with the buttons:

| Shape | Angle | Shape | Angle |
|---|---|---|---|
| **C**, **D**, **V**, **E**, **M** rhombic | 80°, 55°, 35°, 75°, 86° | **H** hexagonal | 120° |
| **W** trigon | 80° | **O** octagonal | 135° |
| **T** triangular | 60° | **R** round | |
| **S** square | 90° | **L** rectangular | 90° |
| **P** pentagonal | 108° | **A**, **B**, **K** parallelogram | 85°, 82°, 55° |

| Field | What it is |
|---|---|
| **Size** | The size of the insert |
| **Nose radius** | The radius of the nose. The toolpath is compensated for it. |
| **Clearance** | The clearance angle, the second letter of the code |
| **Lead angle** | The angle between the edge and the feed direction. It follows the holder. |
| **Thickness**, **Insert angle**, **Cutting edge length / reach** | They follow the code |
| **Measured to** | See below |

### Holder and approach angle

The buttons have the letters of ISO 5608, with the angle. Hold the mouse over one to see if it is for facing or for turning along, and if the shank is straight or offset.

**75° holders for C inserts** use the 100° corner of the insert. Choose **C**, and then **K** for facing (DCKNR) or **R** for turning along (DCRNR). Tools saved before revision 19 keep the 80° corner until you choose the holder again.

### What the tool is measured to

| Choice | What the tool offset is measured to |
|---|---|
| **The nose** | X and Z both touch the nose radius. This is the usual one. |
| **Where the lines cross** | The outermost points in X and in Z. That point lies outside the insert, and it is what a touch probe finds when the tool is held at an angle. |

It is marked in the picture.

> [!CAUTION]
> Choose the same as you measure on the machine, or the sizes will be wrong.

## Threading inserts

Type the code in **Insert code**, or choose **Thread form** and **Pitch**.

| You type | You get |
|---|---|
| `16ER AG60` | A partial profile for a range of pitches. A = 0.5–1.5 mm, G = 1.75–3, AG = 0.5–3, N = 3.5–5, Q = 5.5–6. |
| `16ER 1.5 ISO` | A full profile for one pitch |

| Kind | What it does |
|---|---|
| **Partial profile** | Cuts all pitches in its range. The crest is not finished. |
| **Full profile, one pitch** | Also finishes the crest, and makes one pitch only |

Thread forms: metric ISO, unified UN, MJ/UNJ, Whitworth/BSP (G), BSPT (R), NPT, trapezoidal TR, ACME, stub ACME, round DIN 405, metric buttress, and American and British buttress.

| Field | What it is |
|---|---|
| **Size** | The size of the insert: 11, 16, 22 or 27 |
| **Nose radius** | The tip. The thread depth is worked out from it. |
| **Tip width** | For flat tips, such as trapezoidal |
| **Middle of the tooth to the side of the insert** | Decides how close to a shoulder the thread can go |
| **Height of the tooth** | How deep the insert can cut |

> [!IMPORTANT]
> These measures are typical values. Check the nose, the height of the tooth and the distance to the side against the box of the insert.

## Grooving tools

There is one kind of grooving tool. Choose first whether it works **Outside, cut off**, on the **Front face** or **Inside**.

| Field | What it is |
|---|---|
| **Width** | The width of the insert |
| **Corner radius** | The radius of its corners. **Full radius** makes the whole end round. |
| **Lead angle** | For cut-off inserts with a slanted front |
| **Largest depth** | How deep the blade can go |
| **Measured corner** | The corner that the tool offset is measured to. It has a ring in the picture. |
| **First cut, smallest diameter**, **largest diameter** | Face grooving only. The blade is curved, and the first cut must be between these. They are in the catalogue or on the tool. 0 is not checked. |

> [!CAUTION]
> The wrong **Measured corner** moves the groove by the width of the insert.

A yellow text tells when a tool for inside grooves has no room for a groove that deep.

## Drills

| Field | What it is |
|---|---|
| **Diameter** | The full diameter |
| **Point angle** | Such as 118°, 140°, or 90° for an NC spot drill |
| **Reach out of the holder** | How far it sticks out |

## Centre drills

Choose the **Form**, and then a **Standard size**. The measures are filled in after the standard.

| Form | What it makes |
|---|---|
| **A** | A 60° cone (ISO 866) |
| **B** | A 60° cone and a 120° protecting chamfer (ISO 2540) |
| **R** | A radius (ISO 2541) |

With **Own measures**, type **Pilot diameter**, **Body diameter**, **Tip to the end of the pilot**, and for form B and R the **Diameter where the chamfer starts** or the **Radius**.

The standard gives the length of the pilot with a tolerance, and NordCAM uses the middle of it. Measure the drill when the depth matters.

## The holder

NordCAM checks the holder against the work as it is at that moment. For that it needs the measures. **A tool without them is not checked**, and the simulation says so.

| Field | What it is |
|---|---|
| **Width and centre offset** | The width of the shank, or the diameter of a bar or chuck. And how far its centre line is from the tip. |
| **Reach and mount diameter** | How far the holder reaches out of its mount, and the diameter of the mount |
| **Smallest hole** | The smallest hole a boring bar can work in. 0 lets NordCAM work it out from the bar, without clearance. Type Dmin from the catalogue instead when you have it. An operation in a smaller hole turns red. |

**Typical** fills in common standard measures. Check them against the holder you use.

Below the fields you see how far a bar reaches out, as a number of diameters. A steel bar is usually not stiff enough over 4.

## For all tools

| Field | What it is |
|---|---|
| **Unit of the tool** | What its measures are shown and typed in. Metric and inch tools can be used in the same part. |
| **Tool number and ID suffix** | T and the suffix in the program. Two different tools cannot have the same. |
| **Name** | Made from the measures, until you type your own |
| **B axis, main spindle** | The angle of the head |
| **Spindle direction** | **Right-hand (M3)** or **Left-hand (M4)**. For tools in the milling spindle: **Forward (M203 / M303)** or **Reverse (M204 / M304)**. |
| **Holder** | The name of the holder, for the job report |
| **Tool material** | The grade, for the job report |
| **Life of an edge** | Minutes in the cut. The tool manager and the job report then tell how many parts an edge lasts. |
| **Cutting data** | [Speed and feed for each material](Cutting-data) |
| **Comment** | Your own note |

A yellow text tells when another tool has the same number and suffix, and when the spindle turns the other way than for the other tools of the same kind.

The same tool can be used at two B angles in one part. It goes home between them, and the head turns there.
