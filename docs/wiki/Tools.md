Double-click an empty place in the tool list to make a tool, or take one from the [library](Library-and-job-report#library).

![The tool dialog](images/tool-dialog.png)

## Turning tools

Type the insert code, or choose insert shape and holder with the buttons.

| You type | You get |
|---|---|
| `CNMG 120408` | Metric insert code |
| `CNMG 432` | The same insert in inch code |
| `16ER AG60` | Threading insert for a range of pitches |
| `16ER 1.5 ISO` | Threading insert with full profile |

- **75° holders for C inserts**: choose C and then holder **K** for facing (DCKNR) or **R** for turning along (DCRNR). The insert is turned to its 100° corner, as it sits in the holder. Tools saved before revision 19 keep the 80° corner until you choose the holder again.
- **Measured to** says what the tool is measured to on the machine. The nose is the usual choice. **Where the lines cross** is for tools held at an angle where the nose cannot be measured. **Choose the same as on the machine**, or the sizes will be wrong.
- **Smallest hole** is worked out from the boring bar, without clearance. Type Dmin from the catalogue to use that instead. The operation turns red when the hole is smaller.
- **Life of an edge** is minutes in the cut. The tool list and the job report then show how many parts an edge lasts.

> [!IMPORTANT]
> Measures that are filled in for holders and thread inserts are typical values. Check them against your own. A tool without holder measures is not checked for holder collisions.

## Grooving tools

There is one kind of grooving tool. In the dialog you choose whether it works **outside**, on the **front face** or **inside**.

- **Measured corner** is the corner that is measured on the machine. It is marked with a ring in the picture. The wrong corner moves the groove by the width of the insert.
- For face grooving, type the smallest and largest diameter of the first cut from the catalogue. The operation turns red when the first cut in solid material is outside them. With 0 it is not checked.

## Drills and centre drills

**Centre drill** has form **A** (60°), **B** (60° with a 120° protecting chamfer) and **R** (radius), with standard sizes after ISO 866, ISO 2540 and ISO 2541. The length of the pilot has a tolerance in the standard, and NordCAM uses the middle of it. Measure the drill when the depth matters.

## Milling tools

Press **Milling** at the top of the dialog, and choose the shape:

- end mill, corner radius mill, ball mill, shoulder mill, face mill, high feed mill
- chamfer mill, lollipop, disc and T-slot, dovetail, corner rounding, tapered
- thread mill with one or several teeth, tap, reamer, boring head
- a profile of your own, typed in a table or taken from a drawing

| Setting | What to know |
|---|---|
| Measures | Cutting length, shank, neck and number of teeth follow the diameter until you type them yourself. |
| Speed and feed | Type cutting speed and feed per tooth to see rpm and feed per minute. The limit of the milling spindle comes from the machine definition. |
| **Typical values** | Estimates for carbide in the material of the document. Use the table from the manufacturer when you have it. |
| Thread mills | The tooth is worked out from the thread form, the pitch, and inside or outside. |
| High feed mills | Drawn with the radius to program, not the real shape of the insert. |

Milling tools are used in the [milling processes](Milling), and cannot be used in the turning processes.

## Two tools with the same number

An operation tells you when two operations use different tools with the same number and suffix. The same tool at two B angles is fine: it goes home between them, and the head turns there.
