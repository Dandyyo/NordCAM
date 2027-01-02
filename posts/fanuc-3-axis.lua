-- Milling machine with three axes and a Fanuc control.
--
-- Every value and block is explained in docs/postprosessor.md. Update it together with this file.
-- The codes are the common ones. M codes and the tool change differ between machines, so check them
-- against the manual of yours, and dry-run the first program.
--
-- How the templates are written is explained at the top of mazak-integrex-i450hs.lua.

return {
  name = "3-axis mill, Fanuc",
  extension = "nc",
  line_ending = "\r\n",
  decimals = 3,
  decimals_inch = 4,

  spindles = {
    { label = "MILLING SPINDLE", wcs = "G54", cw = "M3", ccw = "M4", stop = "M5" },
  },

  milling = { cw = "M3", ccw = "M4", stop = "M5" },
  -- G84 is rigid tapping after M29, and F is mm/min there. Left-hand taps use G74.
  cycles = { drill = "G81", dwell = "G82", chip = "G73", peck = "G83", ream = "G85", tap = "G84", tap_left = "G74" },
  tap_feed = "minute",
  compensation = { left = "G41D{tool}", right = "G42D{tool}", off = "G40" }, -- D is the offset with the radius of the tool
  titles = { holes = "HOLES", mill_contour = "CONTOUR", mill_rough = "ROUGHING", mill_thread = "THREAD MILLING", mill_dynamic = "DYNAMIC MILLING", mill_3d = "3D MILLING" },

  -- G28 is always written with G91. Without it, Z goes to the zero point of the part first.
  program_start = [[
%
O{number:4}( {title} )
{?file}( FILE {file} )
{?revision}( REVISION {revision} )
{?date}( MADE {date}{version? WITH NORDCAM }{version} )
{?excerpt}( ONLY OPERATION {excerpt} )
{?part_comment}{part_comment}
{!inch}G21
{?inch}G20
G17G40G49G80G90G94
G91G28Z0.
G90
]],

  mill_start = [[

( OPERATION {operation}: {title} )
{?comment}( {comment} )
( T{tool} {tool_name} )
{?mill.comp_edge}( G41/G42: CUTTER RADIUS {mill.comp_radius} IN THE TOOL TABLE )
{?mill.comp_centre}( G41/G42: ONLY THE DIFFERENCE IN THE TOOL TABLE )
N{sequence}T{tool}M6
G90{spindle.wcs}G0{X}{Y}S{rpm}{turn}
G43{Z}H{tool}{coolant}
{?coolant_more}{coolant_more}
]],

  mill_same_tool = [[

( OPERATION {operation}: {title} )
{?comment}( {comment} )
{?mill.comp_edge}( G41/G42: CUTTER RADIUS {mill.comp_radius} IN THE TOOL TABLE )
{?mill.comp_centre}( G41/G42: ONLY THE DIFFERENCE IN THE TOOL TABLE )
S{rpm}{turn}
{?coolant_change}{coolant_change}
{?raise}G0{Z}
G0{X}{Y}
{!raise}{Z}
]],

  mill_position = "G0{X}{Y}",

  -- Another speed in the middle of an operation, and a wait for the spindle to reach it. P is in milliseconds.
  mill_speed = [[
S{rpm}{turn}
{?dwell_ms}G4P{dwell_ms:0}
]],

  hole_cycle = [[
{?cycle.tap}M29S{rpm}
{cycle.back}{cycle.code}{X}{Y}Z{cycle.bottom}R{cycle.retract}{cycle.q}{cycle.p}F{cycle.f}
]],
  hole_next = "{x}{y}",
  hole_end = "G80G0Z{mill.safe}",

  mill_end = [[
{milling.stop}
{coolant_off}
G91G28Z0.
G90
M1
]],

  code = [[

( OPERATION {operation}: ADD G-CODE )
{?comment}( {comment} )
{code}
]],

  program_end = [[
M5
M9
G91G28Z0.
G28Y0.
G90
M30
%
]],
}
