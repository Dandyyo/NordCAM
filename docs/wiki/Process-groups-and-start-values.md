Two ways of not typing the same things again:

- A **process group** is a list of processes that you use together, with tools and settings.
- **Start values** are what every new process of a kind begins with.

## Process groups

**Make one:**

1. Fill the process list with the processes and tools you want.
2. Double-click an empty place in the list.
3. Press **Save the process list as a group…**, and give it a name.

**Use one:** double-click an empty place, and choose the group below the types of machining. The processes come into the list, and tools that are missing are added. Select the shape, and press **Do It**.

Groups are there in every part. Right-click a group for **Replace with the process list**, **Rename…** and **Delete**. **Folder…** chooses where they are kept. Choose a network disk to share them.

**Example:** centre drill, drill, chamfer and tap for M8 can be one group. For holes, the [hole recipe](Hole-recipe) can also make the whole list for you.

## Your own start values

1. Set up one process as you want it.
2. Right-click it in the process list, and choose **Use these settings for new processes**.

New processes of the same kind start like that, in every part. The title of the process then says "with your start values". Turning has one set for outside and one for inside, and grooves have one for the front face too.

| Kept | Not kept |
|---|---|
| Stock for finishing, pull off, finish cut, pecks | The tool |
| Chamfer or radius on corners, chip breaking | The limits in Z and X, and the places |
| Entry and exit, way in and out (not your own points) | The depth of holes |
| Coolant and clearance | Speed and feed. Keep them [in the tool](Cutting-data#keep-numbers-that-work). |
| The depth of cut in **Rough** | The direction in thread milling. It follows the thread. |

- When the clearance is the same as in the document, new processes follow the document in each part.
- Processes and operations that are there already are not changed.
- **Back to the values of NordCAM** is in the same menu.

The values are in `own-start.ncamstart`, in the same folder as the process groups. Delete the file to get all the values of NordCAM back.
