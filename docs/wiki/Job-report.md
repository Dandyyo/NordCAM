**Report**, or **File → Job report…**, makes a setup sheet for the one at the machine.

![The job report](images/job-report.png)

## Make a report

1. Turn the part in the workspace the way you want to see it, if the report should have a picture.
2. Press **Report**.
3. Fill in the fields:

   | Field | What it is |
   |---|---|
   | **Customer**, **Order**, **Drawing**, **Revision** | About the job. The revision is written in the NC program too. |
   | **Quantity** | A whole number above 1 also gives the time for all the parts |
   | **Programmed by**, **Date** | Without a date, the report gets the date of today |
   | **Clamping** | Bored jaws, stops, pressure, how the part is turned round |
   | **Notes** | What the one at the machine must know |
   | **Picture of the workspace** | On a white background, with room for the whole part |

4. Press **Print…**, **Save as PDF…** or **Save as web page…**.

What you fill in is saved in the part.

## What it has

| Part | Contents |
|---|---|
| **The setup** | The zero point, such as "G54, Z0 = finished front face", your own home position, and how far the stock sticks out of the jaws |
| **Stock** | Material, size, about what it weighs, and the length of the finished part |
| **Chuck and jaws** | For each spindle, with the largest spindle speed and the grip |
| **Tools** | Number, insert code, measures, which corner is measured, holder, B angle, which way the spindle turns, which operations use it, and the time in the cut |
| **Operations** | Tool, data, speed, feed, coolant and time. Also stops and measuring. |
| **NC program** | The one that was made last from the part. It says so when the part has been changed since. |

- For milling tools and drills it tells how far they are out of the holder, and [the least they must be](Collision-and-other-checks#how-far-the-tool-must-reach-out).
- With **Life of an edge** in the tool, it tells how many parts an edge lasts.
- Deactivated operations are left out.

The times are calculated. The rapid speed and the time for a tool change come from the [machine definition](Machine-definition).
