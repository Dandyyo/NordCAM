**Dynamic (mill)** clears an area with thin cuts at the full depth. The tool is never far into the material, and it turns before it reaches a corner.

![Dynamic milling](images/dynamic-milling.png)

## How to use it

1. Put an end mill and **Dynamic (mill)** in the process list.
2. Select the area, just as in [Rough milling](Rough-milling): a pocket with islands, around a shape, open sides, or [a model](Clear-a-model).
3. Check **Stepover** and **Depth of each cut, at most**. The suggestion is 10 % of the tool, and the length of the edges, but not more than twice the diameter.
4. Type the speed from the maker of the tool.
5. Press **Do It**.

> [!NOTE]
> Cutting data for dynamic milling is higher than for ordinary milling. NordCAM suggests the speed of the tool without raising it.

## What the tool does

1. **Opens up.** From the way down, the tool stays in the cut in one long spiral that goes over from a circle to the shape of the area. Around a shape and from open sides, the spiral goes in from the outside. Then the rest is taken, one thin layer at a time.
2. **Takes the corners one by one**, with smaller and smaller turns.
3. **Goes along the walls** where the layers left small ridges.

Between the cuts, the tool goes out on an arc, lifts a little, and swings back to the next cut where it is milled already.

## Settings

The area, the depth, the open sides, the way down and the rest milling are as in [Rough milling](Rough-milling). These are its own:

| Field | What it is |
|---|---|
| **Stepover** | How wide the cut is |
| **Faster feed for thin chips** | Raises the feed until the chip is as thick as in a cut of half the tool. With 10 % stepover it gets 1.67 times as high. The dialog shows what it becomes. |
| **Smallest radius** | The way of the tool is never sharper than this before the corners are taken. **From the tool** is half its diameter. A larger radius is gentler, but leaves more for the corners. |
| **Lift on the way back** | How far the tool goes up from the bottom between the cuts |
| **Feed on the way back** | The feed between the cuts |

In a hole that is there, the tool goes down with the feed.

## Corners and feed

Everything on this tab is off from the start.

| Field | What it is |
|---|---|
| **Feed follows the chip in small steps** | The feed is lowered in small steps where more of the tool cuts, instead of in three. The program gets longer. |
| **Cut both ways from an open side** | Every other layer from an open side is cut on the way back. Those cuts are conventional milling, and can have a feed of their own in **Feed in those cuts**. |
| **Circles in narrow slots** | A slot less than twice as wide as the tool is opened in circles that move along its middle |
| **Longest way back down in the cut** | When the way back to the next cut is longer than this, the tool goes up and over the work instead. 0 always stays down. |

**Keep the holder clear of the work**, **The way down**, the steps on a model and **In the cut** are as in [Rough milling](Rough-milling#corners-and-feed).

## Read the simulation

- It tells how many degrees of the tool are in the material along a straight wall, and the most in corners and tight curves.
- Where the cut gets wider, the feed is lower, and the toolpath is **orange**.
- In a sharp corner that is as tight as the tool, it gets about 90° no matter what.
- Places narrower than 1.1 times the tool are left, and the operation says so. This also goes for a tight passage between two rooms. Each room is then cleared by itself.
