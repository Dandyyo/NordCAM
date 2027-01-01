**Post** writes the program for the machine, and shows it.

![The Post palette](images/post.png)

## Make the program

1. Press **Post**.
2. Read the list of warnings. The red ones are first. Click the number of an operation to go to it, and to the place on the part.
3. Choose **All operations** or **Selected operations**.
4. Check **Program file**. NordCAM suggests the file the program was written to the last time, or the name of the part, in the folder of the part.
5. Press **Make the program**.
6. Read the program, and dry-run it on the machine.

| Button or field | What it does |
|---|---|
| **Also copy to the folder of the machine** | Puts a copy in the folder chosen in **File → Preferences…**. Grey until a folder is chosen. |
| **Open in editor** | Opens it in the editor chosen in **File → Preferences…** |
| **Print…** | Prints the program |
| **Earlier programs…** | See [below](#earlier-programs) |
| **Edit the post processor…** | Opens the [post processor](Post-processors) |

The text is always from the file in **Program file**. If you choose another file, you see the program that lies there.

**Selected operations** get a file of their own, such as `SHAFT-OP3-5.EIA`. The program tells at the top that it only has those.

> [!CAUTION]
> Selected operations start from where the workpiece should be by then. Check that the machine is there too.

## Outdated operations

If operations in the program are [outdated](Processes-and-operations#calculation), NordCAM lists them and asks:

- **Calculate and go on** calculates them, and then makes the program. New warnings stop it as usual, so read them.
- **Cancel** makes no program.

## What the program has

- At the top: the file of the part, the revision from the job report, when it was made, and with which version of NordCAM.
- A comment before each operation, with its number in the operation list.
- What the tool table must have, when G41 or G42 is used.
- Only ordinary letters. In comments and your own G-code, Æ becomes AE, Ø becomes OE, Å becomes AA, and ⌀ becomes D.
- Deactivated operations are not in it.

In **File → Preferences…** you can turn the comments for the operations off.

## The yellow dot on Post

It means that the part has been changed since the program was made. The palette tells which operations it is about. Make the program again.

NordCAM makes the program again in the background to see this, so changes in the post and the tools count too. A new version of NordCAM can also give another program, and then it says so.

## Changes made by hand

NordCAM remembers what it wrote in each file. It asks before it writes over a file when:

- it has been changed by hand
- it was made from another part
- NordCAM does not know where it comes from

Choose **Replace**, **New name…** or **Cancel**. This also goes for the copy in the folder of the machine. The one you replace is kept under **Earlier programs…**.

NordCAM only knows programs made on this computer, and remembers them by the folder of the program and the part. It therefore asks again when the folder of the part is moved.

### Earlier programs

**Earlier programs…** has the program as it was before each time NordCAM wrote something else in the file.

1. Choose one to read it.
2. Press **Put back** to use it. The one that is there now is then kept in the list.

The last ten are kept, and the last one from each of the last ten days. Those that were changed by hand, and those NordCAM did not make here, are marked, and counted by themselves.

## The built-in editor

It shows the program with colours, and reads the file again when the program is made once more. If you have typed something that is not saved, that is kept, and it asks before it saves over the new one.

To use another editor, choose **Open posted programs in** in **File → Preferences…**.
