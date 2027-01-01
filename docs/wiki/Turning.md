| Process | What it does |
|---|---|
| [Rough](Rough) | Removes the stock outside the shape in many cuts, along the part or on the face |
| [Contour](Contour) | Follows the shape, in one cut or several |
| [Groove](Groove) | Plunges and finishes grooves outside, inside and in the face |
| [Thread](Thread-turning) | Threads outside and inside, also tapered and with several starts |
| [Holes](Drill-on-the-centre-line) | Drills along the centre line, also with a centre drill |
| [Cut off](Cut-off) | Parts the workpiece off |
| [Add G-code](Add-G-code) | Your own lines between the operations |

## An ordinary order

1. Face, with **Rough** or **Contour** and **Front face**
2. Rough outside, with **Rough**
3. Centre drill and drill, with **Holes**
4. Rough and finish the hole, with a boring bar
5. Finish outside, with **Contour**
6. **Groove** and **Thread**
7. **Cut off**

[Your first part](Your-first-part) goes through it step by step.

## In every turning process

![A turning process](images/rough-process.png)

| Field | What it is |
|---|---|
| **Tool** | The tool from the tool list |
| **Spindle** | The main or the second spindle |
| **Approach type** | **Outside (OD)**, **Inside (ID)** or **Front face** |
| **Clearance** | How far from the stock the tool goes from rapid to feed. In radius and in Z. |
| **Machining markers** | [The limits](Markers-and-sides#limits-with-numbers) in Z and X |
| **Speed and feed** | See below |
| **Coolant** | One or more, from the [machine definition](Machine-definition#coolant) |
| **Comment** | Shown on the tile, and written in the program |

The picture shows the measures on the part. A click on a measure goes to its field.

### Speed and feed

| Field | What it is |
|---|---|
| **Constant surface speed (G96)** | The spindle turns faster when the diameter gets smaller |
| **Cutting speed** | The speed where the insert cuts |
| **Largest spindle speed** | The spindle never turns faster than this. It is written in the program (G92). |
| **Spindle speed** | With constant surface speed off, the spindle turns with this all the time |
| **Feed** | How far the tool goes for each turn |
| **Suggest for …** | Fills in numbers for the material. See [Cutting data](Cutting-data). |

The lines below tell from which diameter the largest speed is reached, and the height of the ridges the nose leaves (**Rz**). The real surface is rougher, because the tool and the part move and the edge wears.

## The side a tool works on

- Boring bars and tools for face grooves come in from the front and go out there, never around the back of the part.
- **75° holders for C inserts** are set up in the [tool](Turning-tools#holder-and-approach-angle).
- When the insert leans forward (a small lead angle), the cuts of **Rough** stop before a shoulder where the whole edge would have cut. **Rough** does not tell you, so look at the workpiece in the simulation.

## Limits

Left-hand turned threads, left-hand holders and undercuts in grooves are not supported. See [Limitations](Limitations).
