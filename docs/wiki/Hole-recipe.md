The hole recipe finds the tools for the holes, works out the depths, and shows everything before it is made.

![The hole recipe](images/hole-recipe.png)

## How to use it

1. Select the model, some of its holes, or circles and points in the geometry.
2. Choose **Machining → Hole recipe…**, or the button **Hole recipe** when you make a new process.
3. Look over the list. Holes that are alike are together, and under them are the tools in the order they will run.
4. Choose what the holes should be:

   | Choice | What is made |
   |---|---|
   | **Drill** | Drilled to the diameter |
   | **Drill and ream** | Drilled, and reamed or bored |
   | **Drill and tap** | Choose the **Thread** too |
   | **Drill and mill a thread** | Choose the **Thread** too |
   | **Mill in a spiral** | With an end mill |
   | **Leave out** | Nothing |

5. Press **Do It**. Or press **Put in the process list** when you want to change something first.

What is in the process list already is replaced. Operations that are made stay. If you select something else while the window is open, press **From the selection**.

## The rules at the top

They count for all the holes, and are remembered until the next time.

| Rule | What it does |
|---|---|
| **Spindle** | The spindle that holds the part |
| **Centre drill first** | The widest centre drill that leaves no mark around the hole |
| **Chamfer the mouth, wider by** | How much wider the chamfer is than the hole or the thread, in diameter. 0.5 gives a chamfer of 0.25. |
| **Past a hole that goes through** | How far the full diameter of the drill goes out on the other side |
| **Room under a tap or a reamer** | From the tip of the tap to the bottom of the drilled hole. In a hole that goes through, the drill goes further instead. |
| **Pecks when deeper than** | In number of diameters. 0 is never. |

## How it chooses

**Look over the suggestion.** The model does not say which holes have a thread or a fit.

- With a reamer or a boring head of the same diameter, and a drill before it, the hole is drilled and reamed.
- When the diameter is the one you drill for a tap you have, the hole is tapped. 6.8 becomes M8, for example.
- Thread milling is only suggested when the hole is drawn with the diameter between the threads.
- Otherwise the hole is drilled. Without the right drill, but with an end mill that fits and reaches, it is milled in a spiral.

And:

- A wider hole over a narrower one, as for the head of a screw, is milled in a spiral so that it gets a flat bottom. The narrow hole is drilled first.
- A hole through a shaft is drilled from the side where it is widest.
- A groove inside a narrower hole is left out, because no tool gets to it.
- Holes in the middle of the front are left out when the spindle can turn. Use [Holes](Drill-on-the-centre-line) in turning for them.
- A chamfer that is drawn in the model is made as it is drawn, and the chamfer mill must then have the same angle. There is no chamfer under another hole, or where the mouth is rounded.
- Each tool finishes all the holes before the next one begins: centre drill, drill, end mill, chamfer mill, and at last tap and reamer.

## When something is missing

- **Missing: a drill ⌀6.8** and similar texts tell which tool you need. That hole is not made, but the others are. Make the tool, and press **From the selection**.
- Without a centre drill or a chamfer mill that fits, the hole is made without it.
- Circles and points have no depth, and a point has no diameter. Type them in the line.

Speed, feed and coolant come from the tool and from [your own start values](Process-groups-and-start-values#your-own-start-values). Look over the depths in the simulation before you run.
