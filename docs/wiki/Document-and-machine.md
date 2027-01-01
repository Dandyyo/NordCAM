**Document** has everything that applies to the whole part: machine, post processor, material, unit, stock, chucks and home position. New, Open and Save are here too.

![The document palette](images/document.png)

## The files of a part

A part is one `.ncam` file, with its models, tools and operations.

- **File → Recent parts**, and the arrow beside **Open**, have the last ten parts. A file that is deleted leaves the list when you choose it. One on a disk that is away stays until the disk is back.
- **After a crash or a power cut:** what you have not saved is written to a file of its own, two minutes after the change at the latest. The part itself is not touched. The next time NordCAM starts, you can get the changes back. What you are typing in a dialog counts when the dialog is closed.
- **File → Earlier versions…** has the part as it was before each time you saved it: the last ten, and the last one from each of the last ten days. Saving again without a change does not make a new one. The one you open becomes the part when you save. The list follows the name and the folder of the file, so it starts again when the file is moved.
- When another window or program has changed the part since you opened it, NordCAM asks before it saves over it.
- A file from a newer NordCAM is not opened when it has something that changes the NC code and that this one does not know. This also goes for the library and the process groups. Otherwise the part is opened, and NordCAM says that what is new in it is lost if you save it here. Update all the computers that share a folder at the same time.

The copies are in your user folder, in `recovery` and `versions`: `~/.local/share/NordCAM/NordCAM` on Linux and `%APPDATA%\NordCAM\NordCAM` on Windows. They are on the same computer, so back up your parts somewhere else too.

## Stock

Under **Workspace → Stock** the stock is **Round** or **Rectangular**.

- Z0 is the finished front face. The field for stock in front of Z0 says how much is left to face off.
- The picture shows the measures of the stock. A measure lights up while you are in its field, and a click on it goes to the field. Below the fields stands how long to cut the stock, and about what it weighs in the chosen material.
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

**Home position** turns on your own X and your own Z, each by itself. The numbers are machine coordinates and are written after G53. Off gives the normal home position of the machine. Below the fields stand the lines as the post writes them. When the number is larger than the travel in the machine definition, a yellow text says so. NordCAM does not know which way the axes count, so check the sign on the machine. NordCAM does not check the moves to and from home for collisions, and tool changes happen there, so make sure there is room.

## Machine definition (MDD)

**Document → Edit MDD…** describes the machine: spindles and the distance between them, chucks, coolant, tool check, travel, milling spindle, tool holder and magazine.

| Coolant on the i-450H S | Code | Pressure |
|---|---|---|
| High-pressure pump | M131 | M100 = 10 bar, then 10 bar more for each code up to M106 = 70 bar |
| Flood, outside | M8 | |
| Low pressure, through the tool | M51 | |

M9 turns everything off. A process can use several at the same time. When a code or a pressure step is written wrong in the table, its cell turns red, and the text below says what is wrong.

**Tool check** turns on the [tool check](Milling#tool-check) in the milling processes, and has the codes for it: `M283` before, `G136B1J9M1Q52` for the check itself and `M284` after. Leave E out of the code, because it comes from the operation. A machine definition for the i-450H S from an older version gets this by itself.

The measures of the chucks are typical, so correct them to match your own. The height is from the spindle nose to the front of the chuck, without the jaws. The time for a tool change (10 s) and the rapid speed are only used for the total time.

### Add a machine

1. Press **Document → New machine…**.
2. Give it a name, and choose what to start from: Integrex i-450H S, a lathe with one spindle, a 3-axis mill with Fanuc, or a machine you already have.
3. Correct the numbers in the window that opens.

The document only shows what the machine has. The numbers for the Fanuc mill are common starting values, not from a certain machine. The lathe with one spindle uses the Integrex post until you choose another, so it must be adapted before use.

### Move a machine to another computer

The machine definition is a plain file in the folder `mdd` next to the program, for example `mdd/mazak-integrex-i450hs.mdd`. Copy it to the same folder on the other computer, and restart NordCAM there. Each part remembers which one it uses.
