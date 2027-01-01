**Document → Workspace → Chuck and jaws** shows how the work is held, so that NordCAM can check the tools against it. There is one page for each spindle.

![The measures of the chuck and the jaws](images/chuck.png)

## Choose the chuck

1. Choose the **Chuck**. The list has those that the [machine definition](Machine-definition#chucks) lets you mount on this spindle.
2. Choose the **Jaws**.
3. Type how far **the work goes into the jaws**.
4. Keep **Show and check the chuck** on.

The chuck is then always shown, and an operation turns red when the insert or the holder hits the chuck or the jaws. The jaws are checked as if they turn.

The picture shows the grip, the clamping diameter, and how far the stock sticks out, also as a number of diameters. With the chuck off, it shows only the stock.

> [!NOTE]
> The measures of chucks and jaws are typical ones, and the segment jaws are estimated. Correct them after your own.

## Jaws

| Type | What it is |
|---|---|
| **Soft, standard height** | Ordinary soft jaws |
| **Hard, with a step** | Hard jaws |
| **Soft, high** | High soft jaws |
| **Segment jaws** | Wide jaws that go nearly all the way round |
| **Own measures** | Type all the measures yourself |
| **Drawn jaws** | Jaws you have [drawn](#draw-your-own-jaws) |

| Field | What it is |
|---|---|
| **The work goes into the jaws** | How deep the grip is |
| **Largest spindle speed** | The fastest this work may turn in these jaws, see below |
| **Z of the front of the jaws**, **Clamping diameter**, **From the centre to the jaws** | Where the jaws are. They follow the stock. |
| **Closer to the centre**, **Further out** | Moves all the jaws 1 mm for each press |
| **Number of jaws** | How many there are |
| **Angle of the first jaw** | From X+ when C is at 0 |
| **Jaw length**, **Jaw width**, **Jaw height** | Along the radius, across, and from the chuck |
| **Radius of the outer end of the jaws** | It decides how far out the corners reach when the jaws turn. With the radius of the chuck, it follows the outside of the chuck. **Flat** gives a straight end. |
| **Outside diameter of the segments**, **Gap between the segments** | Only for segment jaws |
| **Place each jaw by itself** | A table with the distance from the centre and the angle of each jaw. An empty field follows the others. |

A text below the fields tells when the jaws do not reach the work, or go into it.

## Largest spindle speed

NordCAM knows three limits, and the lowest one counts:

| Limit | Where it is set | When it counts |
|---|---|---|
| The spindle | **Edit MDD… → Axes and spindle** | Always |
| The chuck | **Edit MDD… → Chucks** | When **Show and check the chuck** is on |
| This clamping | **Largest spindle speed** here | Always |

An operation that goes faster turns red. With constant surface speed, the **Largest spindle speed** of the process (G92) is compared, also when the cut never gets that fast.

A new process does not start above the limit, and its dialog shows which limit counts. Processes from groups and the library keep their speed, and turn red when it is too high.

> [!WARNING]
> NordCAM does not work out how hard the jaws hold. The limit for the clamping is yours to decide.

## Draw your own jaws

Press **Draw jaws…**. The picture shows the jaw from the side, and the whole set from the front.

![Drawing a jaw](images/draw-jaws.png)

1. Type the measures of the jaw:

   | Field | What it is |
   |---|---|
   | **Length, along the radius** | From the inner end to the outer end |
   | **Width** | Across the jaw, seen from the front |
   | **Height, from the chuck** | From the chuck to the front of the jaw |
   | **Diameter of the inner end** | Where the jaw ends towards the centre, behind the steps |
   | **Radius of the outer end** | The end farthest from the work, or **Flat** |
   | **Chamfer outside at the front** | 45 degrees on the outer edge |
   | **Width of the inner end** | Narrower than the jaw gives a pointed jaw, with more room for the tool |
   | **Angle of the pointed sides** | Counts only when the inner end is narrower than the jaw |

2. Press **Add a step** for each step, up to eight, **from the front and in**:

   | Column | What it is |
   |---|---|
   | **Depth** | From the front of the jaw to the bottom of the step |
   | **Diameter** | At the bottom of the step, as the jaws were bored |
   | **Angle** | Of the wall. Positive when it is wider at the front. |
   | **Corner radius** | In the corner at the bottom |

3. Select the step that holds the work. It is blue in the picture.
4. Press **Use in the chuck**.

If the work is larger or smaller than the step was bored to, the jaws move out or in, and keep the bored radius. You can choose another step afterwards, with **The work stands in step** in the document.

### Keep the jaws for later

**Save** and **Save as…** put the jaw in the folder `jaws` beside the program, as one `.ncamjaw` file. **Show the folder** opens it. Copy the file to the same folder on another computer to use the jaw there.

The part has its own copy of the jaw. It can be opened on a computer without the file, and it does not change when the file does.

Four examples come with the program: one step, three steps, a wide jaw for thin rings, and a pointed jaw with a taper. Their measures are only examples.

Jaws that grip inside the work cannot be drawn yet.
