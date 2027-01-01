Every new process gets a suggested speed and feed. Where the numbers come from depends on what the tool knows:

1. A row in the tool that fits the material and the process best.
2. The speed and feed of the tool itself, for milling tools that have them.
3. Otherwise a cautious estimate for the material. It is not from the maker of the tool, and it is not tried.

> [!NOTE]
> Estimates are a place to start. Use the numbers from the maker of the insert when you have them.

## Use the suggestion

The button beside the speed in a process is called **Suggest for** and the material, or **Use the numbers in the tool** when the tool has some. Hold the mouse over it to see where the numbers come from, and if they are tried on the machine.

## Keep numbers that work

1. Type the speed and the feed in the process.
2. Press **Keep…**.
3. Choose whether they are for this process only, or for **all processes with this tool**.
4. Tick **Tried on the machine** when they are.
5. Write a **Note** if you like, such as the insert you used.

New processes with the same tool in the same material get these numbers. Processes that are made already are not changed.

- Numbers for all processes take the place of a row for this process alone.
- Turning with a fixed spindle speed has no cutting speed to keep. Tick **Constant surface speed (G96)** first.
- When a thread takes its diameter from the shape, the shape must be selected.

## See and change all the rows

Open the tool, and press the button beside **Cutting data**. Here you can also type the numbers from the catalogue.

![Cutting data in a tool](images/cutting-data.png)

| Field | What it is |
|---|---|
| **Material** | One material, or all |
| **Process** | One process, or all |
| **Cutting speed** | A row without one is not used |
| **Feed for each turn** or **for each tooth** | **Not given** leaves the feed as it is suggested |
| **Depth of cut (ap)**, **Sideways (ae)** | How the cut was, to remember it. It is **not** put in the process. |
| **Tried on the machine** | Your own mark |
| **Note** | Anything you want to remember |

When several rows fit, the one that says most wins, and the material counts more than the process. Two rows cannot be for the same material and process.

Below the fields you see the spindle speed. For turning it is an example at one diameter. It says so when the speed is held at the limit of the machine.

## In other parts

The rows belong to the tool. Save the tool in the [library](Library) to have them in other parts:

- When you save a tool that is in the library already, its rows there are replaced with the new ones.
- When you take a tool that is in the part already, the part only gets the rows it does not have.

When a tool becomes another kind, such as a mill instead of a drill, its rows are gone. They come back when you go back before you close the window.

## Warnings

- The process says so when the speed in the tool is for all materials, and more than twice the estimate for the material of the part.
- The operation gets a yellow sign when a feed or a depth looks like a typing error. See [Messages](Messages).
