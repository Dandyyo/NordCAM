## Two spindles

With two spindles in the [machine definition](Document-and-machine#machine-definition-mdd), both are always shown.

![Machining at the second spindle](images/second-spindle.png)

- Choose a **Sub** coordinate system to work at the second spindle. What you draw or import there has Z0 on the front of the part in that spindle, and **Do It** puts the operations there. They have **Second spindle** in the line below their name.
- The second spindle can have a **stock of its own** (**Document → Workspace → Second spindle**). Without it, the part comes from the main spindle.
- Right-click a model and choose **Copy to the other spindle** to have it in both.
- **View → Only one spindle** hides the other one, and **Spindles close together** draws them closer. Both only change the picture.

## Part transfer

The **Utility** process moves the part from one spindle to the other. It needs no tool. The whole part comes along and is the stock on the other spindle.

1. Choose a chuck for both spindles in the document.
2. Add **Utility** and choose the direction.
3. Press **Suggest from the chucks** to work out the W position from the measures of the chucks, the jaws and the part. It stops 10 mm before the jaws meet the part, and presses up to 12 mm.
4. **Check W on the machine.** The suggestion is only as good as the measures.

Both spindles stand still during the transfer.

### Cut-off with the part in both chucks

Tick **Keep both chucks closed for a cut-off** in Utility, and make a cut-off the next operation on the spindle that gives the part away. The spindles turn together while it cuts, and the second spindle takes the part home afterwards. The cut-off must go all the way through, and its speed limit must suit both chucks.

> [!WARNING]
> The transfer and the codes for it have not been tried on the machine. `M207`, `M511`, `M512` and `M513` come from the manual of another Integrex. Check them against the M-code list of your machine, and run without a workpiece first.

## Chuck and jaws

**Document → Chuck and jaws** has one side for each spindle: which chuck is mounted, the type of jaws (soft, hard, high, segment, drawn or your own measures), and how far the work goes into them.

The picture has the measures of the grip, the clamping diameter and how far the stock sticks out, also as a number of diameters. With the chuck off it shows the stock alone. **Closer to the centre** and **Further out** move the jaws 1 mm for each press.

With **Show and check the chuck** on, an operation turns red when the insert or the holder hits the chuck or the jaws. The check treats the jaws as turning. The measures of chucks and jaws are typical, and the segment jaws are estimated, so check them against your own.

### Largest spindle speed

NordCAM knows three limits, and the lowest of them counts:

| Limit | Where |
|---|---|
| The spindle | **Edit MDD… → Axes and spindle** |
| The chuck | **Edit MDD… → Chucks**, the number on the chuck. It counts only when **Show and check the chuck** is on. |
| This clamping | **Document → Chuck and jaws → Largest spindle speed** |

An operation that goes faster turns red. With constant surface speed, the **Largest spindle speed** of the process (G92) is what is compared, also when the cut never gets that fast. Milling is compared with the largest speed of the milling spindle.

A new process does not start above the limit of the spindle it is placed on, and the dialog shows which limit it is. Processes from groups and the library keep their speed, and turn red when it is too high.

**Not known** means that the speed is not checked. Empty the field to take a limit away. NordCAM does not work out how hard the jaws hold, so the limit for the clamping is yours to decide.

## Draw your own jaws

![Drawing a jaw](images/draw-jaws.png)

**Document → Chuck and jaws → Draw jaws…** opens the drawing window. The picture shows the jaw from the side and the whole set from the front.

1. Type length, width and height, the diameter of the inner end and the radius of the outer end.
2. Add up to eight steps, from the front and in, with depth, diameter, wall angle and corner radius. The step you select holds the work, and is blue in the picture. The angle of the pointed sides can only be used when the inner end is narrower than the jaw.
3. **Save as…** keeps the jaw as a `.ncamjaw` file in the folder `jaws`. When the file has been changed since the jaw was taken from it, NordCAM asks before it writes over it.
4. **Use in the chuck** puts it in the part. The part has its own copy, so it can be opened on a computer without the file.

The diameter is the one the jaws were bored to. If the work is larger or smaller, the jaws move out or in and keep the bored radius. Four examples come with the program. Jaws that grip inside the work cannot be drawn yet.
