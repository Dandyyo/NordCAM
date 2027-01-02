-- Mazak Integrex i-450H S, EIA/ISO.
--
-- Every value and block is explained in docs/postprosessor.md. Update it together with this file.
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
  decimals_inch = 5,

  -- 1 = main spindle, 2 = second spindle
  spindles = {
    { label = "MAIN SPINDLE", select = "M901", wcs = "G54", turning = "M202", axis = "C", mill = "M200", clamp = "M210", brake = "M211", unclamp = "M212", cw = "M203", ccw = "M204", stop = "M205", r = "R1",
      open = "M206", close = "M207", sync = "M511", sync_off = "M513" },
    { label = "2ND SPINDLE",  select = "M902", wcs = "G55", turning = "M302", axis = "U", mill = "M300", clamp = "M310", brake = "M311", unclamp = "M312", cw = "M303", ccw = "M304", stop = "M305", r = "R2",
      open = "M306", close = "M307", sync = "M512", sync_off = "M513" },
  },

  -- The milling spindle, and the drilling cycles. G84.2 and G84.3 are synchronous tapping, an option of the control: F is the pitch.
  milling = { cw = "M3", ccw = "M4", stop = "M5" },
  cycles = { drill = "G81", dwell = "G82", chip = "G73", peck = "G83", ream = "G85", tap = "G84.2", tap_left = "G84.3" },
  tap_feed = "pitch",

  compensation = { left = "G41", right = "G42", off = "G40" }, -- the radius comes from the tool table
  -- The normal home position, in machine coordinates and always in millimetres. The document can give another X and Z.
  home = { x = 0, z = 0 },

  -- true: G12.1, an option of the control. false: many short G1 lines with X, C and the time of each one (G93), without G41 and G42.
  polar = true,
  tilts = true, -- mill_start can lean the head between the front and the side
  titles = {
    rough = "TURN ROUGH", contour = "TURN CONTOUR", groove = "TURN GROOVE",
    thread = "TURN THREAD", drill = "TURN HOLES", cutoff = "TURN CUT OFF",
    transfer = "TRANSFER", holes = "MILL HOLES", mill_contour = "MILL CONTOUR", mill_rough = "MILL ROUGH", mill_thread = "MILL THREADING", mill_dynamic = "MILL DYNAMIC", mill_3d = "MILL 3D",
  },

  program_start = [[
O{number}( {title} )
{?file}( FILE {file} )
{?revision}( REVISION {revision} )
{?date}( MADE {date}{version? WITH NORDCAM }{version} )
{?excerpt}( ONLY OPERATION {excerpt} )
{?part_comment}{part_comment}
{?setup}{setup}
{!inch}G21G90G40G80G49
{?inch}G20G90G40G80G49
G69G18
{!inch}( OUTPUT IN ABSOLUTE MILLIMETERS )
{?inch}( OUTPUT IN ABSOLUTE INCHES )
{!inch}G90G40G80G21G18
{?inch}G90G40G80G20G18
G0G53X{home.x}Y0.
G53Z{home.z}
]],

  tool_change = [[

( OPERATION {operation}: {title} )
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
{?sync}{to.turning}
{?sync}{spindle.sync}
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

( OPERATION {operation}: {title} )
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

  -- A lower speed in the last part of a cut-off. It is constant, and it stays until the next operation or the tool change.
  spindle_speed = "G97S{rpm}{spindle.r}",

  -- In the middle of a roughing operation: home, a stop for a new insert, and back to where the tool was.
  insert_change = [[
G97
{spindle.stop}
{G0}G53X{home.x}Y0.
G53Z{home.z}
{coolant_off}
M0
( NEW INSERT IN T{tool:3}.{suffix:2} )
{?css}G97S{rpm}{turn}
{?css}G92S{max_rpm}{spindle.r}
{?css}G96S{speed}{spindle.r}
{!css}G97S{rpm}{turn}{spindle.r}
G0G95{Z}{coolant}
{X}
{?coolant_more}{coolant_more}
]],

  tool_end = [[
G97
{?stop_spindle}{spindle.stop}
{G0}G53X{home.x}Y0.
G53Z{home.z}
{?sync}{spindle.sync_off}
{?sync}{to.select}
{?sync}{to.turning}
{?sync}G0G53W0.
{coolant_off}
M1
]],

  -- Milling with the C axis (U on the second spindle) locked. G68 turns the coordinates, so that X and Y are the plane and Z
  -- is along the tool, also from the side (B90). All measures are radius values between G10.9X0. and G10.9X1.
  -- From the front Z goes in place before X, and from the side the other way round: the last one is always X of the machine.
  -- With a tilted head every way in the plane moves both X and Z of the machine, so they go together from home.
  -- A tool change is not allowed while G68 is on, so mill_end turns it off.
  mill_start = [[

( OPERATION {operation}: {title} )
{?comment}( {comment} )
( TOOL ID {tool:3}: {tool_name} )
( {spindle.label} )
{?mill.comp_edge}( G41/G42: CUTTER RADIUS {mill.comp_radius} IN THE TOOL TABLE )
{?mill.comp_centre}( G41/G42: ONLY THE DIFFERENCE IN THE TOOL TABLE )
G90G40G80
N{sequence}T{tool:3}.{suffix:2}T{next_tool}M6
M108
G0B{b}
M107
{spindle.select}
{spindle.wcs}
{spindle.mill}
{spindle.unclamp}
G97S{rpm}{turn}
G10.9X0.
{?mill.around}G68X0.Y0.Z0.I0J1K0R90.
{!mill.around}G68X0.Y0.Z0.I0J1K0R{b}
{?second_front}G68X0.Y0.Z0.I0J0K1R180.
G17
{?mill.front}G0G94{Y}{Z}{spindle.axis}{c}{coolant}
{?mill.front}{X}
{?mill.around}G0G94{X}{Y}{spindle.axis}{c}{coolant}
{?mill.around}{Z}
{?mill.tilted}G0G94{X}{Y}{Z}{spindle.axis}{c}{coolant}
{?coolant_more}{coolant_more}
{!mill.turning}{spindle.clamp}
{?mill.turning}{spindle.brake}
]],

  mill_same_tool = [[

( OPERATION {operation}: {title} )
{?comment}( {comment} )
( TOOL ID {tool:3}: {tool_name} )
( {spindle.label} )
{?mill.comp_edge}( G41/G42: CUTTER RADIUS {mill.comp_radius} IN THE TOOL TABLE )
{?mill.comp_centre}( G41/G42: ONLY THE DIFFERENCE IN THE TOOL TABLE )
G97S{rpm}{turn}
{?coolant_change}{coolant_change}
{?raise}G0{Z}
{?turned}{spindle.unclamp}
{?turned}G0G94{X}{Y}{spindle.axis}{c}
{?turned}{!mill.turning}{spindle.clamp}
{?mill.turning}{spindle.brake}
{!turned}G0G94{X}{Y}
{!raise}{Z}
]],

  -- The next angle of the same operation.
  mill_position = [[
{?turned}{spindle.unclamp}
{?turned}G0{X}{Y}{spindle.axis}{c}
{?turned}{!mill.turning}{spindle.clamp}
{?mill.turning}{spindle.brake}
{!turned}G0{X}{Y}
]],

  -- Milling while the C axis turns, with its brake half on. Both are turned on and off over the work.
  -- The zero moves in G91 tell the control which two axes the plane has.
  -- On the side C is written in degrees, and the arcs and the feed are measured on the cylinder with this radius.
  -- In the front C is a length across X, and the control counts from the angle where G12.1 is.
  rolled_on = [[
G17G91X0.{spindle.axis}0.
G90
G07.1{spindle.axis}{mill.radius}
]],
  rolled_off = "G07.1{spindle.axis}0.",
  polar_on = [[
G17G91X0.{spindle.axis}0.
G90
G12.1
]],
  polar_off = "G13.1",
  points_on = "G93",
  points_off = "G94",

  -- How the control rounds corners and keeps the feed while it mills. P is the number of a strategy that is set up in the control.
  -- It is turned on after the approach of each operation that has it, and off again after the last cut.
  smooth_on = "G61.1P{mill.smooth_level}",
  smooth_off = "G64",

  hole_cycle = [[
{cycle.back}{cycle.code}{X}{Y}Z{cycle.bottom}R{cycle.retract}{cycle.q}{cycle.p}F{cycle.f}
]],
  hole_next = "{x}{y}",
  hole_end = "G80G0Z{mill.safe}",

  -- At least this many lines that are the same at every angle are written once, after M30.
  sub_lines = 4,
  sub_first = 1001,
  sub_call = "M98H{sub_number}",
  subprogram = [[

N{sub_number}
{body}
M99
]],

  mill_end = [[
{spindle.unclamp}
G69
G10.9X1.
{milling.stop}
G0G53X{home.x}Y0.
G53Z{home.z}
{coolant_off}
M1
]],

  -- Instead of mill_end when the tool is checked. The codes of the check are in the machine definition (MDD), and E is how much
  -- the tool may differ. The lines are those of a program that runs on the machine: the milling spindle and the coolant off,
  -- to the third reference point (G30P3), B0, the check, and then home.
  mill_check = [[
{spindle.unclamp}
G69
G10.9X1.
( TOOL BREAKAGE DETECTION )
{milling.stop}
{coolant_off}
G30P3G91X0.Y0.
G30P3G91Z0.
G90G0B0.
G0G43
G98G0
{check.before}
{check.code}E{check.tolerance}
{check.after}
{milling.stop}
G0G53X{home.x}Y0.
G53Z{home.z}
{coolant_off}
M1
]],

  -- Moves the part to the other spindle, both standing still. The order is the one in the manual (13-174 and 18-4),
  -- with the two spindles swapped for the way back. The tool goes all the way home first.
  -- The spindle that has the part is the selected one. The C axis of the second spindle is called U.
  -- With transfer.hold both chucks stay closed. The cut-off that follows runs with sync set: the spindles turn together
  -- with the giver as master, and the second spindle goes home in tool_end, after they have stopped.
  --   M511/M512 main/second spindle is master    M513 off
  --   M540/M541 transfer mode on/off    M508/M509 pressing on/off    #3030 thrust in percent
  transfer = [[

( OPERATION {operation}: {title} )
{?comment}( {comment} )
( {from.label} TO {to.label} )
G90G94G97G40G80
G0G53X{home.normal_x}Y0.
G53Z{home.normal_z}
{from.select}
M302
{?transfer.orient}M200
{?transfer.orient}G0C{transfer.c1}
{?transfer.orient}M300
{?transfer.orient}G0U{transfer.c2}
{to.open}
M540
G0G53W{transfer.w}
{?transfer.thrust}#3030={transfer.thrust}
M508
G91G31W-{transfer.press}F{transfer.feed}
G90
{from.turning}
M509
M541
{to.close}
{!transfer.hold}{from.open}
{!transfer.hold}{to.select}
{!transfer.hold}{to.turning}
{!transfer.hold}G0G53W0.
M1
]],

  -- G276: P = finishing passes, run-out and thread angle (manual 13-6-7)
  thread_cycle = [[
G276P{thread.passes:2}{thread.run_out:2}{thread.angle:2}R{thread.allowance}
G276X{thread.x}Z{thread.z}{thread.taper_word}P{thread.depth}Q{thread.first}F{thread.pitch}
G0
]],

  code = [[

( OPERATION {operation}: ADD G-CODE )
{?comment}( {comment} )
{code}
]],

  program_end = [[
T0M6
M30
]],
}
