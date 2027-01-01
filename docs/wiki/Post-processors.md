**Post** turns the operations into an NC program. The post processors are plain text files in the folder `posts` next to the program, written as templates that look like the finished code.

| File | Machine |
|---|---|
| `mazak-integrex-i450hs.lua` | Mazak Integrex i-450H S, EIA/ISO |
| `fanuc-3-axis.lua` | A 3-axis mill with Fanuc. The codes are the common ones, and M-codes vary from machine to machine. |

> [!WARNING]
> Neither has been tried on a machine. **Always dry-run a new program.**

## The program file

- **Changes by hand are safe.** NordCAM remembers what it wrote in each file. When the file has been changed after that, was made from another part, or is one that NordCAM does not know, it asks before it writes: **Replace**, **New name…** or **Cancel**. This also goes for the copy in the folder of the machine.
- **Earlier programs…** has the program as it was before each time NordCAM wrote something else in the file, and can put one back. The last ten are kept, and the last one from each of the last ten days. Those that were changed by hand, and those that NordCAM did not make here, are marked and counted on their own. The ones from the folder of the machine are there too.
- **A yellow dot on Post** means that the part has been changed since the program was made. The palette says which operations.
- **The text** is always that of the file in **Program file**. Choose another file, and the program in that one is shown, or nothing when there is none.
- **Also copy to the folder of the machine** is grey until the folder is chosen in **File → Preferences…**. Its balloon says where the copy goes.
- **Selected operations** get a file of their own, such as `SHAFT-OP3-5.EIA`, and the program says at the top that it only has those.
- The comment before each operation has the number from the operation list.
- The program starts with the file of the part, the revision from the job report, and when and with which NordCAM it was made.
- The control has only the plain letters, so Æ becomes AE, Ø becomes OE, Å becomes AA and ⌀ becomes D in the comments and in your own G-code.

NordCAM only knows about programs it has made on this computer, and remembers them by the folders of the program and the part. It asks once more when the folder of the part has been moved.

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
2. Edit it in any text editor, or with **Edit the post processor…**.
3. Post a part you know, and compare the program with the old one.

A block is the text between `[[` and `]]`. It is written as it stands, except for what is in braces:

| Written as | Meaning | Example |
|---|---|---|
| `{name}` | The value | `{feed}` gives `.25` |
| `{name:3}` | Padded with zeros | `{tool:3}` gives `007` |
| `{X}` `{Z}` | Letter and value, always written | `X52.4` |
| `{x}` `{z}` | Letter and value, only when it has changed | `X52.4` or nothing |
| `{G0}` to `{G3}` | The code, only when it is not already active | `G0` |
| `{?name}` first on a line | The line is only written when the value is set | `{?css}G96S{speed}` |
| `{!name}` first on a line | The line is only written when the value is not set | `{!css}G97S{rpm}` |

For example, this is a part of `tool_end`, the block that ends the work of a tool:

```
G97
{?stop_spindle}{spindle.stop}
{G0}G53X{home.x}Y0.
G53Z{home.z}
{coolant_off}
M1
```

A name that does not exist stops the post with a message instead of writing wrong code. A block can also be a Lua function when a template is not enough. The script cannot reach files or the system.

The coolant codes are not in the post. They come from the [machine definition](Document-and-machine#machine-definition-mdd).

## Every value and code

The [complete reference](https://github.com/Dandyyo/NordCam/blob/main/docs/postprosessor.md) lists every block, value, function and code, and what each error message means. It is in Norwegian. A test in NordCAM fails when something in the post is missing from it, so it stays up to date.

## Common messages

| Message | What to do |
|---|---|
| `unknown name {…}` | The template uses a name that does not exist. Compare it with the reference. |
| `the post processor has no transfer block` | The post is older than part transfer. Copy `transfer`, and `open` and `close` for the spindles, from the Mazak post. |
| `the post processor has no blocks for milling` | The post is only for turning. Copy the milling blocks from the Mazak post. |
| `the post processor cannot turn the C axis in the cut` | The post has no blocks for G7.1 and G12.1. See the reference. |
| `the post processor cannot tilt the milling head` | The post has no support for tilted planes. See the reference. |
| `the post processor ran for too long` | A function in the post never ends |
