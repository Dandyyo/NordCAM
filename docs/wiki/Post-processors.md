A post processor turns the operations into code for one machine. It is a plain text file in the folder `posts` beside the program, written as templates that look like the finished code.

| File | Machine |
|---|---|
| `mazak-integrex-i450hs.lua` | Mazak Integrex i-450H S, EIA/ISO |
| `fanuc-3-axis.lua` | A 3-axis mill with Fanuc. The codes are the common ones, and M codes vary from machine to machine. |

Choose it in **Document → Post processor**. The [machine definition](Machine-definition) says which one comes with the machine.

> [!WARNING]
> Neither of them has been tried fully on a machine. **Always dry-run a new program.**

How to make the program is in [NC program](NC-program).

## What the code looks like

The start of a facing cut from the Mazak post:

```
( OPERATION 1: TURN ROUGH )
( TOOL ID 001: CNMG 120412 )
( MAIN SPINDLE )
G90G40G80
N1T001.01T7M6
M108
G0B45.
M107
M901
G54
M202
G97S776M204
G92S1200R1
G96S200R1
G10.9X1.
G18
G0G95H1Y0.Z5.M131M100
X82.
```

## Change a post

1. **Make a copy** of the file in `posts`, and choose the copy in the document.
2. Edit it in any text editor, or with **Edit the post processor…** in **Post**.
3. Post a part you know, and compare the program with the old one.
4. Dry-run it.

## How a block works

A block is the text between `[[` and `]]`. It is written as it stands, except for what is in braces:

| Written as | Meaning | Example |
|---|---|---|
| `{name}` | The value | `{feed}` gives `.25` |
| `{name:3}` | Padded with zeros | `{tool:3}` gives `007` |
| `{X}` `{Z}` | Letter and value, always written | `X52.4` |
| `{x}` `{z}` | Letter and value, only when it has changed | `X52.4` or nothing |
| `{G0}` to `{G3}` | The code, only when it is not active already | `G0` |
| `{?name}` first on a line | The line is only written when the value is set | `{?css}G96S{speed}` |
| `{!name}` first on a line | The line is only written when the value is not set | `{!css}G97S{rpm}` |

This is a part of `tool_end`, the block that ends the work of a tool:

```
G97
{?stop_spindle}{spindle.stop}
{G0}G53X{home.x}Y0.
G53Z{home.z}
{coolant_off}
M1
```

**Example, a line of your own at the start of every program:** find `program_start` in your copy, and add the line where you want it.

**Example, another optional stop:** set `optional_stop = "M01"`.

A name that does not exist stops the post with a message, instead of writing wrong code. A block can also be a Lua function when a template is not enough. The script cannot reach files or the system.

The coolant codes are not in the post. They are in the [machine definition](Machine-definition#coolant).

Every block, value, function, code and error message is in the [Post reference](Post-reference).
