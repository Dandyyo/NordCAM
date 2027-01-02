Everything a post processor can use: blocks, values, functions and codes. Read [Post processors](Post-processors) first.

> [!WARNING]
> Always dry-run a new program. The transfer between the spindles and your own home position have not been tried on the machine.

- [How a template is written](#how-a-template-is-written)
- [Settings in the post](#settings-in-the-post)
- [The blocks, and when they are written](#the-blocks-and-when-they-are-written)
- [Values](#values)
- [Blocks as functions](#blocks-as-functions)
- [Millimetres and inches](#millimetres-and-inches)
- [Home position](#home-position)
- [Two spindles](#two-spindles)
- [Transfer between the spindles](#transfer-between-the-spindles)
- [Milling](#milling)
- [Where the values come from](#where-the-values-come-from)
- [Codes in the Mazak post](#codes-in-the-mazak-post)
- [Codes in the Fanuc post](#codes-in-the-fanuc-post)
- [Error messages](#error-messages)

## How a template is written

A template is the text between `[[` and `]]`. It is written to the program as it stands, except for what is in braces.

| Written as | Meaning | Example |
|---|---|---|
| `{name}` | The value. Decimals are written without extra zeros, and whole numbers get a point. | `{feed}` gives `.25` |
| `{name:3}` | A whole number padded with zeros | `{tool:3}` gives `007` |
| `{X}` `{Y}` `{Z}` `{F}` | Letter and value, always written | `X52.4` |
| `{x}` `{y}` `{z}` `{f}` | Letter and value, only when the value has changed | `X52.4` or nothing |
| `{G0}` to `{G3}` | The code, only when it is not active already | `G0` |
| `{name?text}` | The text is only written when the value is set. 0 and empty text count as not set. | `{comment?( }` |
| `{?name}` first on the line | The line is only written when the value is set. 0 and empty text count as not set. | `{?css}G96S{speed}` |
| `{!name}` first on the line | The line is only written when the value is *not* set | `{!css}G97S{rpm}` |

- A point goes into a value: `{spindle.wcs}`, `{thread.depth}`, `{job.length}`.
- A line that ends up empty is left out. A line that is empty in the template is kept.
- A name that does not exist stops the post with a message, instead of writing wrong code.

## Settings in the post

| Name | Meaning |
|---|---|
| `name` | The name of the machine |
| `extension` | The file type of the suggested program file, `EIA` |
| `line_ending` | Line ending. `"\r\n"` for Mazak. |
| `decimals` | The most decimals in millimetres |
| `decimals_inch` | The most decimals in inches. 5, so that the feed is exact enough. Not tried on the machine. |
| `home` | The normal home position, `x` and `z` in machine coordinates, always in millimetres. Used when the document does not have one of its own. |
| `spindles` | The codes for each spindle. The first is the main spindle, the second is the second spindle. |
| `titles` | The name each process gets in the program |
| `milling` | The codes for the milling spindle: `milling.cw`, `milling.ccw` and `milling.stop` |
| `compensation` | Cutter compensation in milling: `left`, `right` and `off`. They are templates, so Fanuc can have `G41D{tool}`. Without it, G41, G42 and G40 are used. |
| `cycles` | The code for each drilling cycle, see [Milling](#milling) |
| `tap_feed` | What F means in tapping: `"pitch"` for the pitch, `"minute"` for mm/min |
| `tilts` | `true` when `mill_start` can tilt the head between the front and the side. Without it, NordCAM stops at tilted planes. |
| `polar` | `true` when the control has G12.1 (an option). `false` writes short G1 lines with X, C and the time for each (G93) instead, without G41 and G42. |
| `sub_lines` | How many equal lines there must be at each angle before they become a subprogram |
| `sub_first` | The number of the first subprogram |
| `optional_stop` | The code for an optional stop after an operation. Without it, `M1` is used. |
| `program_stop` | The code for a program stop after an operation. Without it, `M0` is used. |

Each spindle in `spindles` has:

| Name | Meaning | Main | Second |
|---|---|---|---|
| `spindle.label` | The name in the comments | MAIN SPINDLE | 2ND SPINDLE |
| `spindle.select` | Selects the spindle | M901 | M902 |
| `spindle.wcs` | Zero point | G54 | G55 |
| `spindle.turning` | Turning mode | M202 | M302 |
| `spindle.cw` | Start clockwise | M203 | M303 |
| `spindle.ccw` | Start counterclockwise | M204 | M304 |
| `spindle.stop` | Stops the spindle | M205 | M305 |
| `spindle.r` | The R word after speed and cutting speed | R1 | R2 |
| `spindle.open` | Opens the chuck | M206 | M306 |
| `spindle.close` | Closes the chuck | M207 | M307 |
| `spindle.axis` | The name of the rotary axis | C | U |
| `spindle.mill` | Milling mode, the rotary axis is engaged | M200 | M300 |
| `spindle.clamp` | Locks the rotary axis | M210 | M310 |
| `spindle.brake` | Half brake on the rotary axis while it turns in the cut | M211 | M311 |
| `spindle.unclamp` | Releases the rotary axis | M212 | M312 |
| `spindle.sync` | Both spindles turn together, and this one leads | M511 | M512 |
| `spindle.sync_off` | The spindles turn by themselves again | M513 | M513 |

## The blocks, and when they are written

| Block | When |
|---|---|
| `program_start` | Once, at the start of the program |
| `tool_change` | When the operation has another tool, B angle, spindle or direction of rotation than the one before. Also when the same tool must go home first: when something is in the way, and after a stop. |
| `same_tool` | When the operation goes on with the same tool right after the one before, and the way there is free |
| `move` | For each move. Without this block, NordCAM writes G0, G1, G2, G3 and G32 itself. Must be a function, see below. |
| `spindle_speed` | Inside a cut-off, where the speed goes down before the part comes loose. `rpm` is the new speed, and it holds until the next `same_tool` or `tool_end`. |
| `insert_change` | In the middle of a roughing operation, where the program stops for a new insert. The tool stands free when the block comes. It has to go home, stop, start the spindle and the coolant again, and go back to `X` and `Z`, which is where the tool was. Z comes before X. |
| `thread_cycle` | Once for each start when the thread cycle is chosen. Without the block, the thread is written with G32. |
| `tool_end` | After the last operation with the tool |
| `transfer` | For a transfer between the spindles (Utility) |
| `mill_start` | Like `tool_change`, for a milling operation. Also when the same tool goes from the front to the side, or gets another tilt. |
| `mill_same_tool` | When a milling operation goes on with the same tool in the same plane |
| `mill_position` | Before each of the next angles in an operation |
| `rolled_on`, `rolled_off` | Around the moves from the side when the C axis turns in the cut. Without `rolled_on`, NordCAM stops when the C axis is to turn. |
| `polar_on`, `polar_off` | The same in the front, when `polar` is `true` |
| `points_on`, `points_off` | The same in the front, when `polar` is `false` |
| `hole_cycle` | The first hole at an angle. Without the block, the drilling is written with G0 and G1. |
| `hole_next` | Each hole after that |
| `hole_end` | When the holes at an angle are finished |
| `mill_move` | For each milling move. Without the block, NordCAM writes G0, G1, G2 and G3 itself. Must be a function. |
| `mill_speed` | When the speed is to be another one in the spiral down, and when the usual one comes back. Gets `rpm`, `turn` and `dwell_ms`. |
| `mill_end` | After the last milling operation with the tool |
| `mill_check` | Instead of `mill_end` when the tool is to be checked, see [Tool check](#tool-check) |
| `sub_call` | Calls a subprogram. Without the block, the lines are written at each angle. |
| `subprogram` | Each subprogram, after `program_end` |
| `code` | For **Add G-code** |
| `program_end` | Once, at the end of the program |

The order for an operation is: text before the operation, `tool_change` or `same_tool`, the moves, `tool_end`, text after the operation, and at last the stop code when it is chosen in the operation data.

- The move to the first point is in `tool_change` and `same_tool`: first Z, then X. On the way home in `tool_end`, X goes first. A tool that works in a hole therefore always begins and ends in front of the stock, also when the cut starts further in.
- With the thread cycle, NordCAM writes `G0Z…` in to the thread before `thread_cycle`, and out again after it.
- When the same tool goes on, NordCAM checks the way from the last point of one operation to the first point of the next, first in Z and then in X. When the stock, the chuck or the jaws are in the way, the tool goes home in between, and `tool_end` and `tool_change` are used instead of `same_tool`.
- After a stop (`stop`), the next operation always begins with `tool_change`, so the tool is home while the machine stands still, and the spindle is started again. At a program stop, and at a stop to measure, the spindle stops too. When `tool_end` ends with the optional stop, two stops are not written after each other.
- After `code`, `transfer` and your own text, all modal values are written again, because the post does not know what has been changed.

## Values

### About the program

Written like this in `program_start` and `program_end`. In the other blocks, `job.` comes first, such as `{job.length}`.

| Name | Meaning |
|---|---|
| `name` | The name of the part, as it is typed |
| `title` | The name in capitals, without parentheses. Letters the control does not have are changed: Æ becomes AE, Ø becomes OE, Å becomes AA, and ⌀ becomes D. Ø in front of a number also becomes D. This goes for all the texts you type in the part and in the tools, also your own G-code. What stands in the post itself is written as it is. |
| `number` | Program number |
| `file` | The name of the file of the part. Empty before the part is saved. |
| `revision` | The revision from the job report |
| `date` | When the program was made, such as `2027-01-01 14:32` |
| `version` | The version of NordCAM. Write `{date}`, `{version}`, `{file}` and the operation numbers in the templates, and not in your own functions. NordCAM then knows that they are not a change in the part. |
| `excerpt` | The operations in the program when only some are chosen, such as `3-5`. Otherwise empty. |
| `part_comment` | The comment from the document, one line in parentheses for each line |
| `length` | The length of the part |
| `inch` | The document is in inches |
| `scale` | What one millimetre is in the unit of the program: 1, or 1/25.4 in inches |
| `machine` | The name of the machine in the MDD |
| `spindles` | The number of spindles in the MDD, 1 or 2 |
| `spindle_distance` | The distance between the spindle noses in the MDD |
| `check.before` `check.code` `check.after` | The codes of the tool check, from the MDD. In the operation that has the check they are written as `{check.before}` and so on, without `job.`. |
| `setup` | Ready comment lines with the chuck and the jaws for each spindle that is turned on |
| `chucks` | The chucks, `chucks[1]` for the main spindle and `chucks[2]` for the second. Read from a function. |

Each chuck has:

| Name | Meaning |
|---|---|
| `chuck.on` | The chuck is chosen in the document, and is in the MDD |
| `chuck.name` | The name, such as `12"` |
| `chuck.jaws` | The type of jaws, such as `soft jaws` |
| `chuck.jaw_height` | The height of the jaws |
| `chuck.grip` | How far the stock goes into the jaws |

### The home position

In all the blocks.

| Name | Meaning |
|---|---|
| `home.x` `home.z` | Where the tool goes: the value from the document when the axis is on, otherwise the normal one |
| `home.x_on` `home.z_on` | Whether the document has a value of its own for the axis |
| `home.normal_x` `home.normal_z` | The normal home position from the post, whatever the document says |

### About the operation

| Name | Meaning |
|---|---|
| `operation` | The number of the operation in the operation list |
| `index` | The number of the operation in the program, from 1 without gaps |
| `sequence` | Counts the tool changes, used after N |
| `process` | `rough`, `contour`, `groove`, `thread`, `drill`, `cutoff`, `code`, `transfer`, `holes`, `mill_contour`, `mill_rough`, `mill_thread`, `mill_dynamic` or `mill_3d` |
| `title` | The name of the process, from `titles` |
| `approach` | `outside`, `inside` or `face`. Face grooving is `groove` with `face`. |
| `comment` | The comment of the operation, empty when comments are off in Preferences |
| `code` | The text in **Add G-code** |
| `text_before` `text_after` | Your own lines before and after the operation. NordCAM writes them itself. |
| `stop` | 0 none, 1 optional stop, 2 program stop. NordCAM writes the code itself. |
| `measure` `last_cut` | There when the operation has the cuts before a measuring: the diameters to measure, and how much the last cut takes (on the diameter, or in Z on the face). NordCAM writes them before the stop, together for all the operations that share it. |
| `measured` | The operation has the cuts before a measuring. The stop after it also stops the spindle, even when it is optional. |
| `sub` | The operation is on the second spindle |
| `spindle` | The codes for the spindle of the operation, see the table above |
| `turn` | The start code for the right direction, `spindle.cw` or `spindle.ccw` |
| `ccw` | The tool needs the spindle counterclockwise |

### Tool, speed and feed

| Name | Meaning |
|---|---|
| `tool` | Tool number |
| `suffix` | The suffix of the tool, 01 in T001.01 |
| `tool_name` | The name of the tool. For drills in **Holes (mill)** the point angle comes after the name, such as `140 DEG.`, when the name does not have it. |
| `next_tool` | The next tool, which can be made ready. After the last one it is the first one again. |
| `b` | The B angle. On the second spindle it is 180 minus the angle in the tool. |
| `nose_radius` | Nose radius |
| `css` | Constant surface speed is on |
| `speed` | Cutting speed in m/min, or feet/min in inches |
| `max_rpm` | The speed limit with constant surface speed, otherwise the spindle speed |
| `rpm` | The speed the spindle starts with. With constant surface speed it is worked out from the diameter the tool goes to first. |
| `feed` | Feed per turn |
| `peck` | The length of each peck, 0 for none |
| `x` `z` | The first point. X is the **diameter**. |
| `moves` | All the moves, for functions |
| `same_tool` | The tool goes straight on from the operation before |
| `from_home` | The tool is the same as in the operation before, but something is in the way, so it goes home first |
| `last_of_tool` | This is the last operation before a tool change |
| `stop_spindle` | The spindle must stop, because the next operation does not turn it the same way, or because a program stop or a stop to measure comes |

### Coolant

The codes come from the MDD, in the order of the table there.

| Name | Meaning |
|---|---|
| `coolant` | The first coolant, which can stand on the same line as the approach |
| `coolant_more` | The rest, one line for each |
| `coolant_change` | What must be changed when the operation goes on with the same tool. Empty when the coolant is the same. |
| `coolant_off` | The code that turns everything off |

### Threads

Used in `thread_cycle`. The values follow G276.

| Name | Meaning |
|---|---|
| `thread.cycle` | The thread cycle is chosen |
| `thread.start` | Z where the thread starts |
| `thread.x` `thread.z` | The end point, X as a diameter |
| `thread.pitch` | The lead for one turn (pitch × starts). Written after F. |
| `thread.starts` | Number of starts |
| `thread.distance` | The distance in Z between the starts |
| `thread.depth` | Thread depth, radius |
| `thread.first` | First cut, radius |
| `thread.allowance` | Finishing allowance, diameter |
| `thread.passes` | Number of finishing passes |
| `thread.run_out` | Run-out, in tenths of the lead |
| `thread.angle` | The angle of the infeed, 0 for straight in |
| `thread.taper` | The taper as a difference in radius, 0 for a straight thread |
| `thread.taper_word` | `R` and the value, empty for a straight thread |

### Transfer

`from`, `to` and `sync` are in all operations, and the rest in `transfer`.

| Name | Meaning |
|---|---|
| `from` | The codes for the spindle that gives the part, such as `{from.open}` |
| `to` | The codes for the spindle that receives it |
| `sync` | The operation is the cut-off with the part in both chucks, so the spindles turn together |
| `transfer.w` | W in machine coordinates where the pressing starts |
| `transfer.press` | The longest way the second spindle presses |
| `transfer.feed` | The feed while it presses, per minute |
| `transfer.thrust` | The thrust in percent. 0 means that it is not written. |
| `transfer.hold` | Both chucks stay closed, and a cut-off comes afterwards |
| `transfer.orient` | The spindles are turned to an angle first |
| `transfer.c1` `transfer.c2` | C of the main spindle, and U of the second |

### Milling values

Only there when the operation is a milling operation. X, Y and Z are in the plane of the operation, where Z points at the tool. **X is the radius**, and not the diameter.

| Name | Meaning |
|---|---|
| `mill` | The values below. Use `{?mill}` to see if the operation is milling. |
| `milling` | The codes for the milling spindle, from the post |
| `check` | Only there in the last milling operation before the tool change, when the tool is to be checked. Has the codes from the MDD, and `check.tolerance`. |
| `check.tolerance` | The largest difference, which is what comes after E. The smallest one when several operations in a row have their own. |
| `x` `y` `z` | The first place at this angle, and the safe height |
| `c` | The angle of the rotary axis, from 0 to 360. For the second spindle it is changed to U. |
| `turned` | The angle is another than the one before |
| `raise` | The tool must go up before it is moved, because this operation has a higher safe height |
| `second_front` | The operation is in the front or tilted on the second spindle, and needs two G68 |
| `sub_number` | The number of the subprogram, in `sub_call` and `subprogram` |
| `mill.around` | From the side (B90) |
| `mill.front` | In the front |
| `mill.tilted` | With the head tilted between the front and the side. The post must have `tilts = true`, otherwise NordCAM stops. |
| `mill.tilt` | The tilt from the front, from 0 to 90. `b` is the angle for the machine. |
| `mill.turning` | The C axis turns in the cut. Then `y` in the moves is the word of the C axis (C or U), and rapid moves are written with `mill.rapid_feed`. |
| `mill.polar` | The C axis turns, in the front. `y` is a length across X. |
| `mill.rolled` | The C axis turns, from the side. `y` is degrees. |
| `mill.radius` | The radius that the shape from the side is rolled around |
| `mill.rapid_feed` | The feed that is written instead of rapid while the C axis turns: 5000 mm/min |
| `mill.work` | `drill`, `chip`, `peck`, `tap`, `ream` or `spiral` |
| `mill.safe` | The height above everything, where the axis can turn |
| `mill.retract` | The height where the feed starts |
| `mill.bottom` | The bottom, measured to the tip |
| `mill.over` | The tool must go up to the safe height between the holes |
| `mill.feed` | Feed per minute |
| `mill.plunge` | Feed straight down, per minute |
| `mill.comp_edge` | The operation uses G41 or G42, and the program has the edge of the cutter |
| `mill.comp_centre` | The operation uses G41 or G42, and the program has the path of the centre |
| `mill.comp_radius` | The radius the tool table must have when the program has the edge of the cutter |
| `mill.dwell` | Seconds at the bottom |
| `dwell_ms` | In `mill_speed`: how long the tool waits after the speed is written, in milliseconds (`G4P1500` is 1.5 s). Missing when it is not to wait. |
| `mill.check` `mill.check_tolerance` | The tick for the tool check in this operation, and the difference typed there. Use `check` to know if the check is to be written. |
| `mill.smooth_on` `mill.smooth_off` | The codes that smooth the path, with the number in place, when the operation has the tick. They come from the machine definition. NordCAM writes them itself on lines of their own: the first after the approach, the second after the last move. The post needs nothing for them. |
| `mill.pitch` | The pitch of the tap, or of the thread that is milled |
| `mill.stations` | The angles, for functions. Each has `c`, `holes` with `x` and `y`, and `moves`. |
| `cycle` | The values below, in `hole_cycle` and `hole_next` |
| `cycle.code` | The code of the cycle, from `cycles` |
| `cycle.back` | `G99` back to `mill.retract`, or `G98` all the way up |
| `cycle.bottom` `cycle.retract` | The bottom, and the height where the feed starts |
| `cycle.q` | `Q` and the length of each peck, otherwise empty |
| `cycle.p` | `P` and the wait in milliseconds, otherwise empty |
| `cycle.f` | The feed. In tapping, `tap_feed` decides what it is. |
| `cycle.tap` | The cycle is tapping |

A milling move has:

| Name | Meaning |
|---|---|
| `mill_move.kind` | `rapid`, `feed` or `arc` |
| `mill_move.x` `mill_move.y` `mill_move.z` | The end point. X is the radius. With cutter compensation it is the edge or the centre of the cutter, as chosen in the document. |
| `mill_move.f` | Feed per minute |
| `mill_move.r` | The radius of the arc |
| `mill_move.ccw` | The arc goes counterclockwise (G3) |
| `mill_move.i` `mill_move.j` | From the start of the arc to its centre |
| `mill_move.comp` | `left`, `right` or `off` when cutter compensation is turned on or off in this move, otherwise empty |

### Moves

A function can go through `moves`. Each move has:

| Name | Meaning |
|---|---|
| `move.kind` | `rapid`, `feed`, `arc` or `thread` |
| `move.x` `move.z` | The end point. X is the diameter. |
| `move.f` | Feed |
| `move.rpm` | A fixed spindle speed from this move on. Only there where the speed is lowered in a cut-off. |
| `move.r` | The radius of the arc |
| `move.ccw` | The arc goes counterclockwise (G3) |
| `move.i` `move.k` | From the start of the arc to its centre, as a radius |

A contour with its own entry or exit begins or ends with a line and an arc. They come as ordinary `feed` and `arc` moves, so the post needs nothing special for them.

### Grooving

All the strategies for grooving, outside, inside and on the face, come as ordinary `rapid`, `feed` and `arc` moves. The post writes them with G0, G1, G2 and G3. It does not use G74 and G75, because they have not been checked against the machine. Pecks are written out one by one, and `move.f` has a feed of its own where the plunge goes into solid material.

X and Z are for the corner that is chosen in **Measured corner** in the tool:

| Grooving tool | Usual | The other choice |
|---|---|---|
| Outside and inside | The corner nearest the chuck | The corner farthest from the chuck |
| Face | The corner nearest the centre | The corner farthest from the centre |

It must be the corner that was measured on the machine. Otherwise the groove is moved by the width of the insert. **The code for grooving has not been tried on the machine. Dry-run it first.**

## Blocks as functions

A block can be a function when a template is not enough. It gets the operation and `api`, and returns the text:

```lua
tool_end = function(op, api)
  if op.last_of_tool then return "G97\nM1" end
end,

move = function(m, api)            -- gets one move, and not the operation
  return api.move(m)
end,
```

| Function | What it does |
|---|---|
| `api.number` | `api.number(v)` writes a number the way the templates do |
| `api.modal` | `api.modal("X", v)` gives letter and value, or empty text when the value has not changed |
| `api.force` | `api.force("X", v)` always gives letter and value |
| `api.motion` | `api.motion("G1")` gives the code, or empty text when it is active already |
| `api.reset` | `api.reset("X", "motion")` forgets the values, so that they are written the next time |
| `api.render` | `api.render(template, op)` fills in a template |
| `api.emit` | `api.emit("tool_end", op)` writes another block straight to the program |
| `api.move` | `api.move(m)` writes a move the ordinary way |
| `api.mill_move` | `api.mill_move(m)` does the same for a milling move |

`api` is also there as `post.api`.

## Millimetres and inches

The unit is chosen in **Document → Unit**. All lengths, feeds and speeds come to the post in that unit, so the templates are the same for both. The only thing the template must do itself is to write the right code:

```
{?inch}G20
{!inch}G21
```

- NordCAM always calculates in millimetres, and divides by 25.4 when the program is written.
- Your own G-code, and your own lines before and after an operation, are written as they stand. They are **not** converted when the unit is changed.
- The normal home position in the post (`home`) is always in millimetres.
- The tool data on the machine must be in the same unit as the machine is set up with. **A program in inches has not been tried on the machine. Dry-run it first.**

## Home position

**Document → Home position** has a switch and a value for X and for Z. They work by themselves:

| X | Z | The code |
|---|---|---|
| off | off | `G0G53X0.Y0.` and `G53Z0.` |
| on, -150 | off | `G0G53X-150.Y0.` and `G53Z0.` |
| off | on, -300 | `G0G53X0.Y0.` and `G53Z-300.` |
| on, -150 | on, -300 | `G0G53X-150.Y0.` and `G53Z-300.` |

- The number is written after G53 as it stands. It is **machine coordinates**, and not a distance from the part.
- The position is used at the start of the program and after every tool. The tool change happens there, so there must be room for it.
- X goes before Z. Y always goes to 0.
- In a transfer between the spindles, the tool always goes to the normal home position, because the second spindle needs the whole way free.
- NordCAM does not check the moves to and from the home position for collisions.

## Two spindles

The number of spindles and the distance between them are in the MDD. The Integrex i-450H S has two, with 1500 mm between them.

Everything on the second spindle is programmed with Z0 on the finished front there: the back end of a part that came from the main spindle, or the front of a part with a stock of its own. Z points the other way, so the post changes the sign of Z, and turns G2 and G3 around. B becomes 180 minus the angle in the tool. The speed and the limit get `R2` instead of `R1`.

When the machine has one spindle in the MDD, the post stops if an operation is on the second spindle.

## Transfer between the spindles

**Utility** moves the part from the main spindle to the second, or back. Both spindles stand still. The whole part comes along, also what is left of the stock.

| Line | What happens |
|---|---|
| `G0G53X0.Y0.` `G53Z0.` | The tool goes all the way home |
| `M901` (back: `M902`) | The spindle that has the part is selected |
| `M302` | The second spindle in turning mode |
| `M200` `G0C…` `M300` `G0U…` | Only when an angle is chosen: the main spindle is turned to its C, and the second to its U. U is the name of the C axis of the second spindle. |
| `M306` (back: `M206`) | The receiving chuck opens |
| `M540` | Transfer mode on |
| `G0G53W…` | The second spindle goes to where the pressing starts |
| `#3030=…` | Only when a thrust is chosen. Needs bit 0 in parameter TC150 to be 1, otherwise the machine gives alarm 846. |
| `M508` | Pressing on |
| `G91G31W-…F…` | The second spindle presses in, at most as far as you have typed |
| `G90` | Back to absolute measures |
| `M202` (back: `M302`) | The giving spindle in turning mode |
| `M509` `M541` | Pressing off, transfer mode off |
| `M307` (back: `M207`) | The receiving chuck closes |
| `M206` (back: `M306`) | The giving chuck opens |
| `M902` (back: `M901`) | The spindle that received the part has it now, and is selected |
| `M302` (back: `M202`) | The spindle that received it, in turning mode |
| `G0G53W0.` | The second spindle goes home |
| `M1` | Optional stop |

**W** is the machine position of the second spindle, and 0 is all the way home. Measure it on the machine. **Suggest from the chucks** works it out from the chucks, the jaws, the stock and the distance in the MDD, and stops 10 mm before the jaws meet the part. The pressing distance is then set to 12 mm. The suggestion is only as good as the measures.

What is known, and what must be tried:

- **The selection of the spindle is different from the manual.** The example there selects `M902` before the part is moved from the main spindle. The post writes `M901` first, and `M902` when the part has come over.
- `G0U…` for the second spindle is in the manual, together with `M300`.
- The rest of the order to the second spindle is as in the examples in the programming manual for SmoothAi.
- That manual has no example for the other way, and does not mention `M207`. Both are taken from the manual for the Integrex e series. **Check `M207` against the M code list of the machine.**
- The manual writes W in work coordinates in its examples. The post uses `G53`, so that the position does not depend on the zero point.
- The transfer is always made with both spindles standing still. They only turn together during a cut-off, see below.

### Cut-off with the part in both chucks

With **Keep both chucks closed for a cut-off** in Utility, the transfer ends when the receiving chuck has closed. The other one does not open, and the second spindle stays. The next operation must be a cut-off on the spindle that gives the part, and it must go all the way through. Otherwise no program is written.

The cut-off is an ordinary tool change, with this added:

| Line | What happens |
|---|---|
| `M202` `M302` | Both spindles in turning mode |
| `M511` (from the second spindle: `M512`) | The spindles turn together. The one that gives the part leads. |
| `G97S…M203R1` and the rest of the cut-off | As an ordinary cut-off |
| `M205` | The spindles stop |
| `G0G53X0.Y0.` `G53Z0.` | The tool goes home |
| `M513` | Synchronisation off |
| `M902` `M302` | The spindle that has got the part is selected |
| `G0G53W0.` | The second spindle goes home with the part |

> [!WARNING]
> **Not tried on the machine.** `M511`, `M512` and `M513` are taken from the manual for the Integrex e series. Check them against the M code list of the machine before the first use, and run without a workpiece first. The tool change happens while the second spindle stands at the part, so see that there is room. The speed limit in the process must suit both chucks.

## Milling

A milling operation has a plane (front or side), a start angle and a number of places. The rotary axis is locked while the tool works, except when [the C axis turns in the cut](#the-c-axis-turns-in-the-cut). For the Mazak it becomes:

| Line | What happens |
|---|---|
| `M901` `G54` `M200` | The spindle is selected, and set to milling mode. Second spindle: `M902` `G55` `M300`. |
| `M212` | The axis is released. Second spindle: `M312`. |
| `G97S…M3` | The milling spindle starts |
| `G10.9X0.` | X as a radius |
| `G68X0.Y0.Z0.I0J1K0R0.` | Front: X and Y are the plane, and Z points out of the part |
| `G68X0.Y0.Z0.I0J1K0R90.` | Side, with B90: X goes into the part from Z0, Y is to the side, and Z is the distance from the centre |
| `G68…J1K0R180.` and `G68…K1R180.` | The front on the second spindle, with B180 |
| `G17` | The plane |
| `G0G94Y…Z…C…` and `X…` | To above the first place. From the side: `X…Y…C…` and then `Z…`, so that the X of the machine always moves last. |
| `M210` | The axis is locked. Second spindle: `M310`. |
| `G99G81…` | The drilling cycle, with one line for each hole after the first |
| `M212` `G0…C60.` `M210` | The next angle |
| `M212` `G69` `G10.9X1.` `M5` | The axis is released, G68 off, X as a diameter, the milling spindle stops |

- A tool change is not allowed while G68 is on. That is why `G69` comes before the tool goes home.
- **The angle.** C on the main spindle is the angle as seen from the front, counterclockwise. U on the second spindle is the angle with the opposite sign, because the part is turned around there. From the side on the second spindle, the signs of X and Y are changed too.
- When the lines are equal at each angle, and there are at least `sub_lines` of them, they are written once after `M30`, and called with `M98H…`.

### The C axis turns in the cut

With **C axis: Turns during the cut** in Rotation, X and C move together, and Y stays on the centre line. The setup is as above, but `M211` (second spindle `M311`) is there instead of `M210`. Around the moves at each angle:

| Line | What happens |
|---|---|
| `G17G91X0.C0.` and `G90` | Tells the control which two axes the plane has. Zero in G91 moves nothing. |
| `G07.1C50.` … `G07.1C0.` | From the side: cylindrical interpolation on, with the radius the shape is rolled around, and off again. C is in degrees. Arcs, feed and cutter compensation are calculated on that radius. |
| `G12.1` … `G13.1` | In the front: polar interpolation on and off. C is a length in mm across X. |
| `G93` … `G94` | In the front without G12.1: each line has X, C in degrees, and F, which is one divided by the minutes the line takes |

- **G12.1 counts C from where the axis is when the code is read.** NordCAM therefore turns to the angle first, with the tool straight above X, and then goes around to the start of the path. The lines are equal at each angle.
- **From the side**, no line turns more than 90°, because the control takes the shortest way to an angle. C goes past 360 when the path goes more than once around, and never below 0.
- **The second spindle in the front** is mirrored: U has the opposite sign, G2 and G3 are swapped, and so are G41 and G42. From the side the picture is turned half a turn, so there the arcs are as on the main spindle.
- Rapid moves while the C axis turns are written as G1 with 5000 mm/min.

> [!WARNING]
> **Not tried on the machine.** The lines for G07.1 are built as in a program that runs in the machine, on the second spindle. G12.1 is only taken from the manual, and is an option in the control. If it gives an alarm, set `polar = false` in the post. Dry-run with the tool well away from the part. Look above all at which way C turns, that the second angle comes in the right place, and that the front on the second spindle is not mirrored.

### Tool check

When a milling operation has **Check for a broken tool afterwards**, the tool is measured against the sensor (TOOL EYE) before the next tool comes in. `mill_check` is then written instead of `mill_end`. The codes of the check itself are in the MDD, and E comes from the operation:

| Line | What happens |
|---|---|
| `M212` `G69` `G10.9X1.` | As in `mill_end`: the axis is unclamped, G68 off, and X in diameter. Second spindle: `M312`. |
| `M5` `M9` | The milling spindle and the coolant off |
| `G30P3G91X0.Y0.` `G30P3G91Z0.` | Home to the third reference point, first X and Y and then Z |
| `G90G0B0.` | Absolute measures again, and B to 0 |
| `G0G43` `G98G0` | Length compensation on, as in the program the lines are taken from |
| `M283` | The sensor out. From the MDD. |
| `G136B1J9M1Q52E.5` | The measuring. Everything before E is from the MDD, and E is the difference in the operation. |
| `M284` | The sensor in. From the MDD. |
| `M5` | The milling spindle off |
| `G0G53X0.Y0.` `G53Z0.` | Home again, to the home position of the document when it has one of its own |
| `M9` `M1` | Coolant off, and optional stop |

- **Several operations in a row with the same tool** get one check, after the last of them, whichever of them is ticked. That also goes when the tool is at home between them. When they have different differences, the smallest one is used.
- **A tool that comes back** after another tool is checked again where its operations are ticked.
- In G136, `B1` means that the tool is checked for breakage, `J` is the tolerance for wear in Z, `M1` is the place to measure (outside, normal), and `Q52` is measuring in the TOOL EYE.
- **E only works when bit 1 of parameter K281 is 1.** Otherwise the control uses parameter K20. It also uses K20 when E is larger than K20.

> [!CAUTION]
> Not tried on the machine from NordCAM. The lines are built like those in a program that runs on the machine. Dry-run it the first time, and see that the tool has room for B0 at the third reference point.

### Cutter compensation

With **Radius compensation** in Contour (mill), G41 or G42 is turned on in the straight line in towards the shape, and off with G40 in the straight line out again. With the milling spindle clockwise, climb milling gives G41, and conventional milling G42. The document decides what the program has, and what the tool table must have:

| Document → Machining preferences | The program has | The tool table has | The comment in the program |
|---|---|---|---|
| Edge of the cutter | The shape | The whole radius | `( G41/G42: CUTTER RADIUS 5. IN THE TOOL TABLE )` |
| Centre of the cutter | The path of the centre | Only the difference, 0 for a cutter of the right size | `( G41/G42: ONLY THE DIFFERENCE IN THE TOOL TABLE )` |

**Thread (mill)** with radius compensation starts in the middle of the hole: a straight line with G41 or G42, an arc onto the thread, and the same out again with G40. With the edge of the cutter, the program has the diameter that the teeth reach out to.

**The wrong value in the table gives an error as large as the whole radius.** Check the table against the comment before you run the program. With a chamfer mill, the radius is measured at the height where the edge meets the corner, and not at its largest diameter.

### Drilling cycles

| Cycle | `cycles` | Mazak | Fanuc |
|---|---|---|---|
| Drilling | `drill` | G81 | G81 |
| Drilling with a wait at the bottom | `dwell` | G82 | G82 |
| Breaking the chips | `chip` | G73 | G73 |
| Deep hole, all the way out for each peck | `peck` | G83 | G83 |
| Reaming and boring, feed out again | `ream` | G85 | G85 |
| Tapping | `tap` | G84.2, F is the pitch | M29 and G84, F is mm/min |
| Tapping left-hand | `tap_left` | G84.3 | M29 and G74 |

**A start down in a hole.** With **The feed starts** at something else than the surface, R in the cycle is down in the hole, the **Clearance** above where the drill meets material, and `G98` takes the drill all the way up after each hole. Deep holes are then written without a cycle, with G0 and G1, because G83 only goes back to R between the pecks, and not all the way out of the hole. Holes in turning are always written with G0 and G1.

> [!WARNING]
> **Not tried on the machine.** The order, G68, G81 and M98H are built as in a program that runs in the machine. The direction of C, `G82`, `G73`, `G83`, `G85` and the tapping are only taken from the manual for SmoothAi. G84.2 is an option in the control. Dry-run with the tool well away from the part, and see that the holes come on the right side when the angle is not 0.

## Where the values come from

| Place | Values |
|---|---|
| **MDD** | Name, number of spindles, distance, the chucks of the machine, the coolant codes, the codes of the tool check |
| **Document** | Unit, part name, program number, comment, stock and part length for each spindle, chuck and jaws for each spindle, home position |
| **Operation** | Tool, speed, feed, coolant, tool check and its difference, spindle, threads, transfer, your own lines, and stop |
| **Post** | All M and G codes apart from coolant and the tool check, the normal home position, and the order of the program |

## Codes in the Mazak post

| Code | Meaning |
|---|---|
| G0, G1, G2, G3, G32 | Rapid, straight line, arc clockwise and counterclockwise, thread cut |
| G17 | XY plane, for milling |
| G18 | ZX plane |
| G20, G21 | Inches and millimetres |
| G30 | To a reference point. P3 is the third one. Written with G91, so only the axes on the line go there. |
| G31 | A move that stops at a signal, used for pressing |
| G40, G49, G69, G80 | Turns off cutter compensation, length compensation, coordinate rotation and drilling cycle |
| G43 | Length compensation on, before the tool check |
| G41, G42 | Cutter compensation to the left and the right of the direction, in milling. The radius comes from the tool table. |
| G53 | Machine coordinates, only for the line it stands on |
| G54, G55 | Zero point for the main and the second spindle |
| G61.1 | The control smooths the path in milling. P chooses one of the strategies that are set up in the control. The code is in the machine definition, so other controls have their own. |
| G64 | Ordinary cutting again, after G61.1 |
| G68 | Turns the coordinates so that the plane is square to the tool |
| G73, G81, G82, G83, G85 | [Drilling cycles](#drilling-cycles) |
| G84.2, G84.3 | Synchronous tapping, right and left |
| G90, G91 | Absolute and incremental measures |
| G92 | Limit for the spindle speed |
| G93 | Feed as time: F is one divided by the minutes the line takes |
| G94, G95 | Feed per minute and per turn |
| G96, G97 | Constant surface speed on and off |
| G98, G99 | After each hole: all the way up, or to R |
| G07.1 | Cylindrical interpolation: the shape is rolled around a cylinder with this radius. 0 turns it off. |
| G10.9 | X as a diameter (X1.) or a radius (X0.) |
| G12.1, G13.1 | Polar interpolation on and off: X and C work as X and Y in the front |
| G276 | Thread cycle. Goes back to the X where it started. |
| H | Tool data for the length, the same number as the tool |
| M0, M1 | Program stop and optional stop |
| M3, M4, M5 | The milling spindle clockwise and counterclockwise, and stop |
| M6, T | Tool change. `T001.01T7M6` changes to 1, and makes 7 ready. |
| M30 | End of the program |
| M98, M99 | Calls a subprogram in the same file (H is the N number), and goes back |
| M107, M108 | Locks and releases the B axis |
| M200, M300 | The C axis on the main spindle, and the U axis on the second spindle |
| U | The C axis of the second spindle |
| M202 to M205 | Main spindle: turning mode, clockwise, counterclockwise, stop |
| M302 to M305 | Second spindle: the same |
| M203, M204, M303, M304 | Starts the spindle clockwise and counterclockwise |
| M206, M207 | Main chuck open and closed |
| M306, M307 | Second chuck open and closed |
| M210, M212, M310, M312 | Locks and releases C on the main spindle, and U on the second |
| M211, M311 | Half brake on C and U while the axis turns in the cut |
| M250 | Came with the programs the post is made after. Its meaning has not been looked up. |
| M508, M509 | Pressing with the second spindle on and off |
| M511, M512, M513 | The spindles turn together with the main spindle leading, with the second spindle leading, and off |
| M540, M541 | Transfer mode on and off |
| M901, M902 | Selects the main and the second spindle |

The coolant codes (M8, M9, M51, M131, and M100 to M106) and the codes of the tool check (M283, G136 and M284) are in the [MDD](Machine-definition#coolant), and not in the post.

## Codes in the Fanuc post

The post is for an ordinary milling machine with three axes. It writes holes, contours, roughing, dynamic milling, 3D and threads. The codes are the common ones, but M codes and tool changes vary from machine to machine. It has not been tried on any machine.

| Code | Meaning |
|---|---|
| `%` and the O number | Start and end of the file, and the program number with at least four digits |
| G0, G1, G2, G3 | Rapid, straight line, arc clockwise and counterclockwise |
| G17 | XY plane |
| G20, G21 | Inches and millimetres |
| G28 | To the reference point. Always written with G91: without it, Z goes to the zero point of the part first. |
| G40, G49, G80 | Turns off cutter compensation, length compensation and drilling cycle |
| G41, G42, D | Cutter compensation to the left and the right. D is the offset with the same number as the tool. |
| G43, H | The length of the tool, with the same number as the tool |
| G54 | The zero point of the part |
| G73, G81, G82, G83, G84, G74, G85 | [Drilling cycles](#drilling-cycles) |
| G90, G91 | Absolute and incremental measures |
| G94 | Feed per minute |
| G98, G99 | After each hole: all the way up, or to R |
| M3, M4, M5 | Spindle clockwise and counterclockwise, and stop |
| M6, T | Tool change |
| M9 | Coolant off |
| M29 | The tapping that comes is synchronous. Some machines use another code. |
| M30 | End of the program |

## Error messages

| Message | What to do |
|---|---|
| `unknown name {…}` | A template uses a name that does not exist. Compare it with the tables above. |
| `the post processor has no insert_change block …` | The post is older than the stop for a new insert. Copy the block `insert_change` from the Mazak post, or set **Stop for a new insert** to **No stop**. |
| `the post processor has no spindle_speed block …` | The post is older than the choice of speed at the end of a cut-off. Copy the block `spindle_speed` from the Mazak post, or set **Largest spindle speed there** to **No change**. |
| `the post processor has no transfer block` | The post is older than Utility. Copy the block `transfer`, and `open` and `close` for the spindles, from the Mazak post. |
| `the codes that open and close the chuck are missing for …` | Fill in `open` and `close` for the spindle in `spindles` |
| `the codes that run the spindles together are missing for …` | Fill in `sync` and `sync_off` for the spindle in `spindles`, and copy the blocks `transfer`, `tool_change` and `tool_end` from the Mazak post |
| Both chucks hold the part … | Put a cut-off right after Utility, on the spindle that gives the part, or take away the tick in Utility |
| The machine has only one spindle (MDD) | Move the operation to the main spindle, or correct the number in the MDD |
| There is already a part in the spindle that receives | Turn off the stock of its own in the document, or move the part that is there first |
| The coolant is not in the machine definition (MDD) | Choose another coolant in the process, or add it to the MDD |
| `the post processor cannot tilt the milling head` | The operation is in a tilted plane. Take the line with `mill.tilted` in `mill_start` from the Mazak post, change `{!mill.around}` to `{?mill.front}` on the moves there, and set `tilts = true`. |
| `the post processor cannot turn the C axis in the cut` | Copy `polar`, `rolled_…`, `polar_…` and `points_…`, `brake` in `spindles`, and the lines with `mill.turning` in `mill_start`, `mill_same_tool` and `mill_position` from the Mazak post |
| `G41 and G42 in the front need polar interpolation when the C axis turns` | Turn off radius compensation, or set `polar = true` when the machine has G12.1 |
| `the post processor has no blocks for milling` | The post is made for turning only. Copy `milling`, `cycles`, `mill_…`, `hole_…`, `sub_…` and `subprogram`, and the new codes in `spindles`, from the Mazak post. |
| `the post processor has no cycle for …` | Add the code to `cycles` |
| `the post processor has no mill_speed block …` | The post is older than the choice **Speed in the spiral**. Copy the block `mill_speed` from the post that comes with the program, or set the speed to **no change**. |
| `the post processor has no mill_check block …` | The post is older than the tool check, or made for another machine. Copy the block `mill_check` from the Mazak post and correct it for the machine, or take away the tick in the operations. |
| The machine has no tool check (MDD) | Take away the tick in the operations, or turn on **Tool check** in the MDD |
| The code for the tool check is missing (MDD) | Write the code under **Tool check** in the MDD |
| `the post processor ran for too long` | A function in the post never ends |
