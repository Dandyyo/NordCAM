The machine definition (MDD) tells NordCAM what the machine has: spindles, chucks, coolant, tool check, travel and speeds. Two come with the program: **Mazak Integrex i-450H S**, and a 3-axis mill with Fanuc.

Open it with **Document → Edit MDD…** or **File → Machine definition (MDD)…**. Changes are saved in the file of the machine, and count for every part that uses it.

![The machine definition](images/machine-definition.png)

## Machine

| Field | What it is |
|---|---|
| **Type** | Turning and milling, turning only, or milling with 3 axes. The processes follow it. |
| **Post processor** | Chosen for a part together with this machine. Another one can still be chosen in the document. |
| **Spindles** | One or two. With one, the second spindle and **Utility** are not shown. |
| **Between the spindle noses, second spindle at home** | The distance from one spindle nose to the other. 1500 mm on the i-450H S. |
| **Time for a tool change** | Only used for the total time. 10 s is a guess, so measure it. |

## Axes and spindle

| Field | Used for |
|---|---|
| **Travel in X**, **Y** and **Z** | Y is checked in milling. X and Z are compared with your own home position. |
| **Rapid speed** | Only the time. Short moves never reach the full speed, so type less than what the machine can do. |
| **Main spindle, at most** | The [speed limit](Chucks-and-jaws#largest-spindle-speed) of the main spindle |
| **Second spindle, at most** | The speed limit of the second spindle |
| **Milling spindle, at most** | The speed limit in milling |
| **Tool holder**, **Places in the magazine** | For your information |
| **Table, length** and **width** | For your information, on a milling machine |

Empty a field for a limit that you do not know. It then shows **Not known**, and is not checked.

## Chucks

The table has the diameter, the height, the through hole and the largest rpm of each chuck, and which spindles it can be mounted on. Only chucks that are ticked for a spindle can be chosen there.

- **Height** is from the spindle nose to the front of the chuck, without the jaws.
- **Largest rpm** is what is written on the chuck. Empty means that it is not checked.
- **Add** makes a new one, and **Remove** takes the selected one away.

> [!NOTE]
> The chucks that come with the program (8", 10", 12" and 15") have typical measures. Correct them after your own.

## Coolant

Every coolant the machine has is a row in the table. A process can use several at the same time.

| On the i-450H S | Code | Pressure |
|---|---|---|
| High-pressure pump | M131 | M100 = 10 bar, then 10 bar more for each code, up to M106 = 70 bar |
| Flood, outside | M8 | |
| Low pressure, through the tool | M51 | |

| Column | What to write |
|---|---|
| **Coolant** | The name, as it is shown in the processes |
| **Code** | The M code that turns it on |
| **Pressure steps** | Names and codes, as `10 bar=M100; 20 bar=M101` |
| **New processes** | What a new process starts with: `-` for nothing, `on`, or the name of a pressure step |

**All coolant off** is the code that turns everything off, such as M9. The program has the coolants in the order of the table, and **Move up** changes it. A cell with something wrong turns red, and the text below says what it is.

## Tool check

The **Tool check** tab has the codes that measure a milling tool after it has been used. See [Tool check](Tool-check#set-it-up-for-the-machine).

## Smoothing

The **Smoothing** tab has the codes that make the control round corners and keep the feed in milling. Every control has its own, so they are typed here, and every milling process then has a tick for it.

| Field | i-450H S | What it is |
|---|---|---|
| **The control can smooth the path in milling** | Ticked | Without it, the choice is not in the processes |
| **Code to turn it on** | `G61.1P#` | Comes after the approach. `#` is the number chosen in the operation. Leave it out when the control has no number. |
| **Code to turn it off** | `G64` | Comes after the last cut. Can be empty. |
| **Smallest number**, **Largest number** | 0, 99 | The numbers that can be chosen |
| **New processes start with** | 5 | |

Other controls have codes such as `G5.1Q1R#` and `G5.1Q0` on Fanuc, and `G187P#` and `G187` on Haas. Some of them are options, so look in the manual of the control. None of them have been tried on a machine from NordCAM.

## Add a machine

1. Press **Document → New machine…**.
2. Give it a name, and choose what to start from: Integrex i-450H S, a lathe with one spindle, a 3-axis mill with Fanuc, or a machine you already have.
3. Correct the numbers in the window that opens.

The machine is saved as a new file in the folder `mdd`, and chosen for the part.

> [!IMPORTANT]
> The numbers for the Fanuc mill are ordinary start values, not from a certain machine. The lathe with one spindle uses the Integrex post until you choose another one. [Adapt the post](Post-processors) before you run anything on a new machine.

When you change the machine of a part that has operations the new one cannot do, those operations turn red.

## Move a machine to another computer

The machine is an ordinary file in the folder `mdd` beside the program, for example `mdd/mazak-integrex-i450hs.mdd`.

1. Copy it to the `mdd` folder on the other computer.
2. Start NordCAM again there.

A part remembers which machine it uses. When the file is missing, NordCAM says so, and uses the standard values for the Integrex i-450H S.
