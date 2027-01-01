A part is one `.ncam` file. It holds the models, the geometry, the tools, the processes and the operations, so you can copy that one file to another computer.

## Save and open

| Command | Keys | What it does |
|---|---|---|
| **File → New…** | Ctrl+N | Starts a new part with your default settings. |
| **File → Open…** | Ctrl+O | Opens a part, or imports a model. Select a part to see its comment first. |
| **File → Recent parts** | | The last ten parts. The arrow beside **Open** in the toolbar has the same list. |
| **File → Close** | | Closes the part and starts an empty one. |
| **File → Save** | Ctrl+S | Saves the part in its file. |
| **File → Save as…** | Ctrl+Shift+S | Saves in another file, and goes on with that one. |
| **File → Save copy** | | Saves a copy beside the file. You go on with the one you have. |
| **File → Save as the default for new parts** | | The machine, the tools, the stock and the settings you have now become what new parts start with. |

The same buttons are in **Document**, on the **General** tab.

A recent part that is deleted leaves the list when you choose it. One on a disk that is away stays in the list until the disk is back.

## The toolpaths are in the file

The toolpaths and the stock after each operation are saved with the part, so they are there at once when you open it again. Operations that were [outdated](Processes-and-operations#calculation) still are.

- They are calculated again if something else has changed the file, if the machine definition is another one, or if a new version of NordCAM calculates in another way.
- If you save while NordCAM calculates, the toolpaths come into the file when they are ready.
- Files with much milling get larger. A file without toolpaths, from an older NordCAM, opens as before.

## Get work back after a crash

NordCAM writes what you have not saved to a file of its own, two minutes after the change at the latest. The part itself is not touched.

If the program or the computer stopped, NordCAM asks the next time you start it:

- **Get them back** opens the part with the unsaved changes. They are not in the file before you save.
- **Throw them away** opens nothing, and forgets them.
- **Ask again next time** leaves them where they are.

What you are typing in a window counts first when that window is closed.

## Go back to an earlier version

**File → Earlier versions…** lists the part as it was before each time you saved it.

1. Choose the version and press **Open**.
2. Look at it. The file of the part is not changed yet.
3. Save, and that version becomes the part. The one you had goes into the same list.

NordCAM keeps the last ten versions, and the last one from each of the last ten days. Saving again without a change does not make a new one. The list follows the name and the folder of the file, so it starts again when the file is moved.

## Two windows with the same part

When another window or program has changed the file since you opened it, NordCAM asks before it saves over it.

## Files from a newer NordCAM

A file from a newer version is **not opened** when it has something that changes the NC code and that your version does not know. This also goes for the library and the process groups.

Otherwise the file is opened, and NordCAM says that what is new in it is lost if you save it here.

## Where the files are

| File | Contents |
|---|---|
| `.ncam` | A part |
| `.ncamtools` | Tools in the [library](Library) |
| `.ncamops` | Operations in the library, with their tools and shapes |
| `.ncamproc` | Processes, and [process groups](Process-groups-and-start-values) |
| `.ncamstart` | Your own start values for new processes |
| `.ncamjaw` | A [drawn jaw](Chucks-and-jaws#draw-your-own-jaws) |
| `.mdd` | A [machine definition](Machine-definition) |
| `.lua` | A [post processor](Post-processors) |

Unsaved work and earlier versions are in your user folder, in `recovery` and `versions`:

- Linux: `~/.local/share/NordCAM/NordCAM`
- Windows: `%APPDATA%\NordCAM\NordCAM`

> [!IMPORTANT]
> Those copies are on the same computer as the part. Back up your parts somewhere else too.

## Export and print

- **File → Export model…** (Ctrl+E) saves the selected model, or the only one that is seen, as STEP, STL or BREP.
- **File → Print drawing…** (Ctrl+P) prints what is seen in the workspace, or saves it as a PDF.
- **File → Job report…** makes the [sheet for the machine](Job-report).
