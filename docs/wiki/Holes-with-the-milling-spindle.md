**Holes (mill)** drills, centre drills, taps, reams, bores and mills holes, in the front, from the side or tilted.

![The Holes (mill) process](images/holes-process.png)

To get all the tools for the holes at once, use the [hole recipe](Hole-recipe).

## How to use it

1. Put a drill or a milling tool and **Holes (mill)** in the process list.
2. Select the holes: points and circles in the geometry, or holes, edges or the whole model. A double-click on a hole takes all that are alike.
3. Press **From the selection**. When there are several kinds of holes, choose a group. The one that fits the tool is first.
4. Choose the **Work**, and check the depth.
5. Press **Do It**.

You can also leave the table empty, and only have the holes selected when you press **Do It**.

## Work

| Choice | What it does |
|---|---|
| **Drill or centre** | Straight down and out |
| **Drill, break the chips** | Pecks with a short retract |
| **Deep hole, all the way out** | Pecks, all the way out each time |
| **Tap** | The feed follows the spindle speed and the pitch of the tap |
| **Ream or bore, feed out** | Feeds out again |
| **Mill the hole in a spiral** | Goes round and down, with one round at the bottom at the end |

**Milling in a spiral:** a tool that does not cut over the centre needs a hole to go down in. When the hole is more than twice as wide as the tool, a core is left in the middle. Use a larger tool or [Rough (mill)](Rough-milling).

## Places

| Field | What it is |
|---|---|
| **The tool comes** | **In the front (B0)**, **From the side (B90)** or **Tilted** |
| **From the selection** | Replaces the table with the holes that are selected |
| **Add from the selection** | Adds them. The depth and the surface stay as they are. |
| The table | X, Y and C of each hole. An empty X takes the row away. |

From the side, X is the distance from Z0 and into the part, and Y is to the side of the centre line.

## Depth

| Field | What it is |
|---|---|
| **Surface, Z** or **Surface, diameter** | Where the hole starts |
| **The depth of the hole in the model** | Every hole gets the depth it has in the model. On in new processes. |
| **Past a hole that goes through** | Added to a hole that goes through, so that the whole tip comes out |
| **Depth** | Your own depth. It turns off the tick above, and counts for all the holes. |
| **The depth is** | **To the full diameter** or **To the tip** |
| **Diameter at the surface** | For centre drills and chamfer mills. It follows the depth, and the depth follows it. |
| **Diameter of the hole**, **Down for each turn**, **Milling direction** | For milling in a spiral |
| **Each peck** | How deep each peck goes |
| **Wait at the bottom** | How long the tool waits before it goes out |
| **Clearance** | The feed starts this far over the surface |
| **The feed starts** | The drill can go down with rapid in a hole that is drilled already. See [Drill on the centre line](Drill-on-the-centre-line#a-drill-in-a-hole-that-is-drilled-already). With several holes, the shallowest one counts. |

- Points and circles have no depth, so they always use the number you type.
- A hole that goes on in a narrower one, such as under the head of a screw, does not count as going through.
- The depth from the model is not for centre drills, chamfer mills and taps.

## Several tools in the same holes

Put for example a centre drill, a drill and a tap in the process list. Leave the places empty, select the holes or the whole model, and press **Do It**.

- A drill, a reamer or a spiral takes the holes with the diameter that the tool makes. A tap takes the holes that are drilled for it.
- Tools that fit none of the holes, such as the centre drill or a smaller drill, go in all the holes that the other tools take.
- Holes with another depth or surface become operations of their own. Centre drills and chamfer mills take all the holes in the same surface in one operation.
- **Type the depth of a thread yourself**, and look at it when the holes are not equally deep.
- If no tool fits, the largest group that the tool can go down in is used. If the tool is wider than all the holes, NordCAM says so, and nothing is made.

## What is checked

NordCAM warns when a hole is outside the stock, when the shank or the holder hits the stock, when the tool meets the chuck or the jaws, and when Y goes outside the travel of the machine. A tap turns red when it has no hole to go down in, or when the hole is too narrow or too short for its tip.

When the same holes are made at several angles, they are written once in the program, as a subprogram.
