**Document** has everything that applies to the whole part: machine, post processor, material, unit, stock, chucks and home position. New, Open and Save are here too.

![The document palette](images/document.png)

## Stock

Under **Workspace → Stock** the stock is **Round** or **Rectangular**.

- Z0 is the finished front face. The field for stock in front of Z0 says how much is left to face off.
- **Rectangular stock in turning** lies in the middle of the spindle. Turning starts outside the corners, so 80 × 60 mm counts as ⌀100.
- **On a milling machine** you choose where X0, Y0 and Z0 are on the stock. **Around the finished part…** takes the measures from the model and adds what you want on each side.
- The part and the stock can also be a model or a workgroup. Right-click the model, or set the type of the workgroup.

## Millimetres or inches

**Unit** applies to fields, dimensions, tables and the NC program (G21 or G20). The part keeps its size when the unit changes.

- Each tool has its own unit, so metric and inch tools can be mixed in one part.
- G-code you have typed yourself is not converted.

## Edge or centre of the cutter

**Machining preferences** decides what a milling program with G41 or G42 contains, and therefore what the tool table on the machine must hold:

| Choice | The program has | The tool table must have |
|---|---|---|
| **Edge of the cutter** | The shape itself | The full radius |
| **Centre of the cutter** | The path of the centre | Only the difference, 0 for a cutter with the right size |

> [!CAUTION]
> The wrong value in the table gives an error as large as the whole radius. The program has a comment that says what the table must hold. Check it before you run.

## Home position

**Home position** turns on your own X and your own Z, each by itself. The numbers are machine coordinates and are written after G53. Off gives the normal home position of the machine. NordCAM does not check the moves to and from home for collisions, and tool changes happen there, so make sure there is room.

## Machine definition (MDD)

**Document → Edit MDD…** describes the machine: spindles and the distance between them, chucks, coolant, travel, milling spindle, tool holder and magazine.

| Coolant on the i-450H S | Code | Pressure |
|---|---|---|
| High-pressure pump | M131 | M100 = 10 bar, then 10 bar more for each code up to M106 = 70 bar |
| Flood, outside | M8 | |
| Low pressure, through the tool | M51 | |

M9 turns everything off. A process can use several at the same time.

The measures of the chucks are typical, so correct them to match your own. The time for a tool change (10 s) and the rapid speed are only used for the total time.

### Add a machine

1. Press **Document → New machine…**.
2. Give it a name, and choose what to start from: Integrex i-450H S, a lathe with one spindle, a 3-axis mill with Fanuc, or a machine you already have.
3. Correct the numbers in the window that opens.

The document only shows what the machine has. The numbers for the Fanuc mill are common starting values, not from a certain machine. The lathe with one spindle uses the Integrex post until you choose another, so it must be adapted before use.

### Move a machine to another computer

The machine definition is a plain file in the folder `mdd` next to the program, for example `mdd/mazak-integrex-i450hs.mdd`. Copy it to the same folder on the other computer, and restart NordCAM there. Each part remembers which one it uses.
