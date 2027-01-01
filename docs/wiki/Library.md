**Library** keeps tools and operations in files, so that you can use them in other parts and on other computers.

![The library](images/library.png)

## Save

**Tools**
1. Select them in the tool list, with Ctrl for more.
2. Open **Library → Tools**, and press **Save the selected tools…**.
3. Give the list a name.

**Operations**
1. Select them in the operation list.
2. Open **Library → Operations**, and press **Save the selected operations…**. They are saved with their tools and shapes.

## Use

| You want | Do this |
|---|---|
| A tool in the part | Choose the **File**, and double-click the tool. Or select several, and press **Put in the tool list**. |
| The same operations, with their shapes | **Put last as operations**. The shapes come in workgroups of their own, and the toolpaths are calculated on the stock of this part. |
| The same settings on another shape | **Put in the process list**. Then select the new shape, and press **Do It**. |

- **Search** finds name, number, type and holder.
- A dim tick shows the tools that are in the part already. If you take one of them, the one that is there is used.
- When another tool in the part has the same number, the new tool gets the next free one. The status bar says so, and so does the balloon of the tool until you have opened it. **Check the number against the magazine.**

## Files

Each list is one file. **More** has **Rename…**, **Delete…**, **Bring in a file…**, **Make a copy to share…** and **Remove the selected tools from the file**.

**Folder…** chooses where the files are. Choose a network disk when several computers should have the same library. **Open the folder** shows the files, so that you can copy them.

| File | Contents |
|---|---|
| `.ncamtools` | Tools |
| `.ncamops` | Operations, with tools and shapes |

Processes without shapes can be kept as [process groups](Process-groups-and-start-values).
