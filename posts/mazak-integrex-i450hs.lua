-- Mazak Integrex i-450H S, EIA/ISO.
--
-- HOW TO EDIT
--   Text between [[ ]] is written to the program as it stands.
--   {name}       a value           {tool:3}   padded with zeros: 007
--   {X} {Z}      always written    {x} {z}    only when the value changes
--   {G0}         only written when G0 is not already active
--   {name?text} the text is only written when name is set
--   {?name}line  the line is only written when name is set; {!name} is the opposite
--   Lines that end up empty are removed.
--   Any block can be a function(op, api) that returns text, for complex cases.

return {
  name = "Mazak Integrex i-450H S",
  extension = "EIA",
  line_ending = "\r\n",
  decimals = 4,

  -- 1 = main spindle, 2 = second spindle
  spindles = {
    { label = "MAIN SPINDLE", select = "M901", wcs = "G54", turning = "M202", cw = "M203", ccw = "M204", stop = "M205", r = "R1" },
    { label = "2ND SPINDLE",  select = "M902", wcs = "G55", turning = "M302", cw = "M303", ccw = "M304", stop = "M305", r = "R2" },
  },

  titles = {
    rough = "TURN ROUGH", contour = "TURN CONTOUR", groove = "TURN GROOVE",
    thread = "TURN THREAD", drill = "TURN HOLES", cutoff = "TURN CUT OFF",
  },

  program_start = [[
O{number}( {title} )
{?part_comment}{part_comment}
G21G90G40G80G49
G69G18
( OUTPUT IN ABSOLUTE MILLIMETERS )
G90G40G80G21G18
G0G53X0.Y0.
G53Z0.
]],

  tool_change = [[

( OPERATION {index}: {title} )
{?comment}( {comment} )
( TOOL ID {tool:3}: {tool_name} )
( {spindle.label} )
G90G40G80
N{sequence}T{tool:3}.{suffix:2}T{next_tool}M6
M108
G0B{b}
M107
{spindle.select}
{spindle.wcs}
{spindle.turning}
{?css}G97S{rpm}{turn}
{?css}G92S{max_rpm}{spindle.r}
{?css}G96S{speed}{spindle.r}
{!css}G97S{rpm}{turn}{spindle.r}
G10.9X1.
G18
{G0}G95H{tool}Y0.{Z}{coolant}
{X}
{?coolant_more}{coolant_more}
M250
]],

  same_tool = [[

( OPERATION {index}: {title} )
{?comment}( {comment} )
( TOOL ID {tool:3}: {tool_name} )
( {spindle.label} )
{?css}G92S{max_rpm}{spindle.r}
{?css}G96S{speed}{spindle.r}
{!css}G97S{rpm}{spindle.r}
{?coolant_change}{coolant_change}
G0G95{z}
{x}
M250
]],

  tool_end = [[
G97
{?stop_spindle}{spindle.stop}
{G0}G53X0.Y0.
G53Z0.
{coolant_off}
M1
]],

  -- G276: P = finishing passes, run-out and thread angle (manual 13-6-7)
  thread_cycle = [[
G276P{thread.passes:2}{thread.run_out:2}{thread.angle:2}R{thread.allowance}
G276X{thread.x}Z{thread.z}{thread.taper_word}P{thread.depth}Q{thread.first}F{thread.pitch}
G0
]],

  code = [[

( OPERATION {index}: ADD G-CODE )
{?comment}( {comment} )
{code}
]],

  program_end = [[
T0M6
M30
]],
}
