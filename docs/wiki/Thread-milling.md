**Thread (mill)** mills threads in holes and around bosses, with a [thread mill](Milling-tools#thread-mills-and-taps) that has one tooth or several.

![The Thread (mill) process](images/thread-milling-process.png)

## How to use it

1. Put a thread mill and **Thread (mill)** in the process list. NordCAM suggests a standard thread that fits the tool.
2. Choose **Inside, in a hole** or **Outside, around a boss**, **Right-hand** or **Left-hand**, and a **Standard thread** or your own measures.
3. Select the holes, and get them on the **Places** tab with **From the selection**. A hole of 8.5 mm gives M10 when the tool has a pitch of 1.5. With nothing selected, an outside thread goes around the centre line.
4. Type the **Length of the thread**, and press **Calculate**.
5. Press **Do It**.

## The thread

| Field | What it is |
|---|---|
| **The tool comes** | In the front, from the side, or tilted |
| **Diameter (outside: major, inside: hole)** | As in turning |
| **Pitch**, **Threads per inch**, **Number of starts** | The thread itself |
| **Thread depth (radius)** | **Calculate** finds the depth where the flanks of this cutter end up in the right place. The text below tells how far the teeth reach. |
| **Length of the thread** | From the surface |
| **The length is** | **To the last full thread**, or **To the tip of the tool**. Choose the tip when the hole has a bottom. |

## The cuts

| Field | What it is |
|---|---|
| **Way of the tool** | **From the bottom and up**, or **From the surface and down**. The text tells if it gets climb or conventional milling. |
| **Number of cuts** | How many rounds the depth is shared between |
| **The cuts take** | **The same chip in each**, or **The same depth in each** |
| **Null cuts** | The finished measure again, without a new infeed |
| **Radius compensation (G41 or G42)** | Lets you adjust the thread in the tool table. See [Machining preferences](Document-and-stock#machining-preferences). |
| **Slower feed for the centre of the tool in a hole** | The feed is for the edge, which goes faster than the centre in a hole |

A tool with several teeth takes the whole length in one round. When the thread is longer than the teeth, it is divided into several heights, and each of them gets its own null cuts. The tool goes in and out on an arc that follows the pitch.

## Good to know

- A thread mill makes the groove a little wider than its own tooth, because it stands straight while the thread climbs. The dialog tells how much, and you get a warning when it is a lot. The limit is an estimate, so **use a gauge**.
- A thread is not milled in stock that stands higher than the surface.
- Milled threads are shown in the simulation as they become.
