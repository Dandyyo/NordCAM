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

  -- G28 is always written with G91. Without it, Z goes to the zero point of the part first.
  program_start = [[
%
O{number:4}( {title} )
{?part_comment}{part_comment}
{!inch}G21
{?inch}G20
G17G40G49G80G90G94
G91G28Z0.
G90
]],

  code = [[

( OPERATION {index}: ADD G-CODE )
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
