**Rough**, **Contour** and **Groove** have a box called **Way in and out**. It decides how the tool goes from the tool change to the cut, and from the last cut to where it can go home.

![Way in and out](images/way-in-and-out.png)

## Choose a way

**Way in** and **Way out** are chosen separately:

| Choice | How the tool goes |
|---|---|
| **Automatic, clear of the work** | The normal choice. NordCAM finds a way where neither the insert nor the holder meets the workpiece or the chuck. |
| **X first, then Z** | In: X goes to the diameter of the cut in front of the part, and then Z goes in. Out: X goes out first. |
| **Z first, then X** | In: Z goes to its place outside the part, and then X goes in. Out: Z goes out in front of the part first. |
| **Straight, X and Z together** | Both axes move at once, from a place in front of the part and outside it |
| **Own points** | The tip goes through the points you give |

A way you have chosen is run as it is. The operation turns red when the insert or the holder meets the workpiece or the chuck. The holder is only checked when its [measures](Turning-tools#the-holder) are typed in the tool.

> [!CAUTION]
> When X and Z move together in rapid, the machine may not follow a straight line. Leave room, or move one axis at a time.

## Your own points

1. Make the operation with **Automatic** first.
2. Choose **Own points**. The list starts with the way the toolpath has now.
3. Type X and Z, or drag the squares in the picture: yellow for the way in, red for the way out. A point snaps to the X or Z of the point beside it, so that one axis moves at a time.
4. **Add a point** and **Take the point away** change the list.
5. Press **Redo**.

**From the toolpath** takes the points from the toolpath again.

- On the way **in**, Z is in place before X comes in to the first point. After the last point the tool goes straight to the cut.
- On the way **out**, X goes home from the last point, and then Z.

## Own entry and exit

**Own entry** and **Own exit** are an arc and a line onto the shape and off it. They are for **Contour**, and for the finish cut in **Rough** and **Groove**.

| Number | What it is |
|---|---|
| Radius | The arc between the line and the shape. 0 gives only the line. |
| Angle | How far the arc turns away from the shape. With 90° the line stands straight out from it. |
| Length | The straight line at the other end of the arc |

The arc touches the shape without a mark. Without a tick, NordCAM finds the shortest free way. The operation turns red when they cut into the shape.

## What NordCAM always does

- Between the cuts it finds the way itself.
- Boring bars and face grooving tools come in from the front and go out there, never around the back of the part. Own points that go another way turn the operation red.
- Stock that would be in the way of the holder later in the cut is cut away at the feed on the way in. The operation has a note about it.
- Rapid moves go around stock that is left. When there is no way around, the rapid stops in front of it and goes on at the feed, and the operation says so.
