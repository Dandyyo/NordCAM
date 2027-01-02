R"LUA(
-- NordCAM post engine. A post file returns a table of templates and functions.
local M = {}   -- helpers that post files can use through post.api
local state

local function trim_number(v, decimals)
  local s = string.format("%." .. decimals .. "f", v)
  if tonumber(s) == 0 then return "0." end
  s = s:gsub("0+$", "")
  return (s:gsub("^(-?)0%.", "%1."))
end
function M.number(v) return trim_number(v, state.job.inch and (state.post.decimals_inch or 5) or state.post.decimals or 4) end

function M.modal(letter, v)            -- "" when the value has not changed
  local s = M.number(v)
  if state.last[letter] == s then return "" end
  state.last[letter] = s
  return letter .. s
end
function M.force(letter, v)
  local s = M.number(v)
  state.last[letter] = s
  return letter .. s
end
function M.motion(code)                -- "" when the motion code is active
  if state.last.motion == code then return "" end
  state.last.motion = code
  return code
end
function M.reset(...) for _, k in ipairs({...}) do state.last[k] = nil end end

local function lookup(ctx, path)
  local v = ctx
  for part in path:gmatch("[^%.]+") do
    if type(v) ~= "table" then return nil end
    v = v[part]
  end
  return v
end

-- What follows from the other operations, and when and where the program was made. It is marked, so that it can be left out when
-- one program is compared with another.
local counted = { index = true, operation = true, sequence = true, next_tool = true, sub_number = true, date = true, version = true, file = true }

local function tag(ctx, name)
  local cond, text = name:match("^([%w_%.]+)%?(.*)$")
  if cond then
    local v = lookup(ctx, cond)
    return v and v ~= 0 and v ~= "" and text or "" -- set means the same as for a whole line
  end
  if name:match("^G[0123]$") then return M.motion(name) end
  if name:match("^[XYZF]$") then return M.force(name, assert(lookup(ctx, name:lower()), "no value for {" .. name .. "}")) end
  if name:match("^[xyzf]$") then return M.modal(name:upper(), assert(ctx[name], "no value for {" .. name .. "}")) end
  local key, pad = name:match("^([%w_%.]+):(%d+)$")
  local v = lookup(ctx, key or name)
  if v == nil then error("unknown name {" .. name .. "} in the post processor", 0) end
  local s
  if pad then s = string.format("%0" .. pad .. "d", math.tointeger(v) or 0)
  elseif type(v) == "number" and math.type(v) ~= "integer" then s = M.number(v)
  else s = tostring(v) end
  return counted[(key or name):match("([^%.]*)$")] and "\1" .. s .. "\2" or s
end

function M.render(template, ctx)
  local out = {}
  for source in (template .. "\n"):gmatch("(.-)\n") do
    local line = source
    local keep, blank = true, line:match("^%s*$") ~= nil
    local prefix, rest = line:match("^{([%?!][%w_%.]+)}(.*)$")
    while prefix do
      local v = lookup(ctx, prefix:sub(2))
      if v == 0 or v == "" then v = false end
      if (prefix:sub(1, 1) == "?") == not v then keep = false end
      line = rest
      prefix, rest = line:match("^{([%?!][%w_%.]+)}(.*)$")
    end
    if keep then
      line = line:gsub("{([^}]+)}", function(name) return tag(ctx, name) end)
      if blank or line ~= "" then out[#out + 1] = line end
    end
  end
  return table.concat(out, "\n")
end

-- Comments must stay inside ( ), and the control has only the plain letters.
local plain = { ["\u{E6}"] = "AE", ["\u{C6}"] = "AE", ["\u{E4}"] = "AE", ["\u{C4}"] = "AE", ["\u{F8}"] = "OE", ["\u{D8}"] = "OE", ["\u{F6}"] = "OE", ["\u{D6}"] = "OE",
  ["\u{E5}"] = "AA", ["\u{C5}"] = "AA", ["\u{FC}"] = "UE", ["\u{DC}"] = "UE", ["\u{E9}"] = "E", ["\u{C9}"] = "E", ["\u{D7}"] = "X", ["\u{2300}"] = "D", ["\u{2205}"] = "D",
  ["\u{B0}"] = " DEG", ["\u{2013}"] = "-", ["\u{2014}"] = "-", ["\u{2212}"] = "-", ["\u{BD}"] = "1/2", ["\u{BC}"] = "1/4", ["\u{BE}"] = "3/4", ["\u{B5}"] = "U", ["\u{3BC}"] = "U",
  ["\u{B1}"] = "+-", ["\u{2264}"] = "MAX ", ["\u{2265}"] = "MIN ", ["\u{B2}"] = "2", ["\u{B3}"] = "3", ["\u{2033}"] = '"', ["\u{201C}"] = '"', ["\u{201D}"] = '"',
  ["\u{2032}"] = "'", ["\u{2018}"] = "'", ["\u{2019}"] = "'", ["\u{2026}"] = "..." }
local function letters(text) -- an O with a line through it is a diameter in front of a number, and 1 and a half is not 11/2
  return (tostring(text or ""):gsub("\xC3[\x98\xB8](%s*%d)", "D%1"):gsub("(%d)(\xC2[\xBC-\xBE])", "%1 %2")
    :gsub("[\xC2-\xF4][\x80-\xBF]+", function(c) return plain[c] or " " end))
end
local function clean(text) return (letters(text):gsub("[%(%)\r\n]", " "):gsub("^%s+", ""):gsub("%s+$", ""):upper()) end

local function emit(name, ctx)
  local t = state.post[name]
  if t == nil then return end
  local text = type(t) == "function" and t(ctx, M) or M.render(t, ctx)
  if text == nil or text == "" then return end
  text = text:gsub("\n$", "")
  state.out[#state.out + 1] = text
end
M.emit = emit

local function default_move(m)
  local r = ""
  local code = m.kind == "rapid" and "G0" or m.kind == "arc" and (m.ccw and "G3" or "G2") or m.kind == "thread" and "G32" or "G1"
  local words = M.modal("X", m.x) .. M.modal("Z", m.z)
  if words == "" then return end
  if m.kind == "arc" then r = "R" .. M.number(m.r) end
  local f = (m.kind ~= "rapid" and m.f) and M.modal("F", m.f) or ""
  return M.motion(code) .. words .. r .. f
end
M.move = default_move

-- Milling moves: X, Y and Z in the plane of the operation.
-- While the C axis turns with the tool it takes the place of Y, and the quick moves are written with a feed.
local function default_mill_move(m)
  local turning = state.op.mill.turning
  local quick = turning and m.kind == "rapid"
  local code = m.r and (m.kind == "arc" or quick) and (m.ccw and "G3" or "G2") or m.kind == "rapid" and not quick and "G0" or "G1"
  local words = M.modal("X", m.x) .. M.modal(turning and state.op.spindle.axis or "Y", m.y) .. M.modal("Z", m.z)
  local comp = m.comp and M.render((state.post.compensation or { left = "G41", right = "G42", off = "G40" })[m.comp], state.op) or ""
  if words == "" then return comp ~= "" and comp or nil end
  if code == "G2" or code == "G3" then words = words .. "R" .. M.number(m.r) end
  local f = quick and M.modal("F", state.op.mill.rapid_feed) or (m.kind ~= "rapid" and m.f) and M.modal("F", m.f) or ""
  return comp .. M.motion(code) .. words .. f
end
M.mill_move = default_mill_move

-- The front without polar interpolation: short lines in X and C, with the time of each one (G93) so that the feed at the tool is right.
local function polar_points(s)
  local out, m, axis = state.out, state.op.mill, state.op.spindle.axis
  local x, y, z, c = s.moves[1].x, s.moves[1].y, s.moves[1].z, s.c
  local fine, sign = 0.005 * state.job.scale, 180 / math.pi
  for i = 2, #s.moves do
    local k = s.moves[i]
    if k.comp then error("G41 and G42 in the front need polar interpolation when the C axis turns", 0) end
    local cx, cy, a, sweep, r
    if k.r then
      cx, cy, r = x + k.i, y + k.j, k.r
      a = math.atan(y - cy, x - cx)
      sweep = math.atan(k.y - cy, k.x - cx) - a
      if k.ccw and sweep <= 1e-9 then sweep = sweep + 2 * math.pi elseif not k.ccw and sweep >= -1e-9 then sweep = sweep - 2 * math.pi end
    end
    local flat = k.r and math.abs(sweep) * r or math.sqrt((k.x - x) ^ 2 + (k.y - y) ^ 2)
    local whole = math.sqrt(flat ^ 2 + (k.z - z) ^ 2)
    local feed = k.f or m.rapid_feed
    local round = k.r and cx * cx + cy * cy < 1e-12 -- around the centre only C moves
    local x0, y0, z0, t = x, y, z, 0
    while t < 1 - 1e-9 do
      -- A line in X and C bends away from the straight one by about the square of its length over 8 times the distance to the centre.
      local step = round and flat or math.max(0.02 * state.job.scale, math.min(math.sqrt(8 * fine * math.max(0.05 * state.job.scale, math.min(math.sqrt(x * x + y * y), r or 1e9))), 0.5 * math.sqrt(x * x + y * y)))
      local to = flat < 1e-9 and 1 or math.min(1, t + step / flat)
      if k.r then x, y = cx + r * math.cos(a + sweep * to), cy + r * math.sin(a + sweep * to) else x, y = x0 + (k.x - x0) * to, y0 + (k.y - y0) * to end
      z = z0 + (k.z - z0) * to
      local radius = math.sqrt(x * x + y * y)
      if radius > 1e-6 then local new = s.c + math.atan(y, x) * sign c = c + (new - c + 180) % 360 - 180 end
      local words = M.modal("X", radius) .. M.modal(axis, c) .. M.modal("Z", z)
      if words ~= "" then out[#out + 1] = M.motion("G1") .. words .. "F" .. M.number(feed / math.max(1e-6, whole * (to - t))) end
      t = to
    end
    x, y, z = k.x, k.y, k.z
  end
end

)LUA"
// In two pieces: a compiler for Windows takes no more than 16380 characters in one.
R"LUA(
-- What is written for one angle of the C axis. The tool is over the first place, at the safe height.
local function station_body(op, s)
  local post, m, kept = state.post, op.mill, state.out
  state.op = op
  state.out, state.last = {}, {}
  if #s.holes > 0 and post.hole_cycle then
    local code = (post.cycles or {})[m.work == "drill" and m.dwell > 0 and "dwell" or m.work == "tap" and op.ccw and "tap_left" or m.work]
    if not code then error("the post processor has no cycle for " .. m.work, 0) end
    local tap = m.work == "tap"
    op.cycle = {
      code = code, tap = tap, back = m.over and "G98" or "G99", bottom = m.bottom, retract = m.retract,
      q = (m.work == "chip" or m.work == "peck") and "Q" .. M.number(op.peck) or "",
      p = m.dwell > 0 and "P" .. math.tointeger(math.floor(m.dwell * 1000 + 0.5)) or "",
      f = not tap and m.feed or post.tap_feed == "minute" and m.pitch * op.rpm or m.pitch,
    }
    for i, h in ipairs(s.holes) do
      op.x, op.y = h.x, h.y
      emit(i == 1 and "hole_cycle" or "hole_next", op)
    end
    emit("hole_end", op)
  else
    local first = s.moves[1]
    local points = m.polar and not post.polar
    if m.turning then
      emit(m.rolled and "rolled_on" or post.polar and "polar_on" or "points_on", op)
      state.last = {}
    end
    M.modal("X", first.x) M.modal(m.turning and op.spindle.axis or "Y", points and s.c or first.y) M.modal("Z", first.z)
    if points then polar_points(s)
    else
      for i = 2, #s.moves do
        local k = s.moves[i]
        if k.rpm then -- another speed in the way down, and the right one after it
          if post.mill_speed == nil then error("the post processor has no mill_speed block, which another speed in the way down needs", 0) end
          op.rpm, op.dwell_ms = k.rpm, k.dwell_ms
          emit("mill_speed", op)
        end
        local text = (post.mill_move or default_mill_move)(k, M)
        if text and text ~= "" then state.out[#state.out + 1] = text end
      end
    end
    if m.turning then emit(m.rolled and "rolled_off" or post.polar and "polar_off" or "points_off", op) end
  end
  local text = table.concat(state.out, "\n")
  state.out, state.last = kept, {}
  return text
end

local function milling(op, before)
  local post, m = state.post, op.mill
  local name = op.same_tool and "mill_same_tool" or "mill_start"
  if post[name] == nil then error("the post processor has no blocks for milling", 0) end
  local bodies, alike = {}, true
  for i, s in ipairs(m.stations) do
    bodies[i] = station_body(op, s)
    alike = alike and bodies[i] == bodies[1]
  end
  -- The same lines at several angles become a subprogram.
  local _, breaks = bodies[1]:gsub("\n", "")
  local call
  if alike and #bodies > 1 and post.sub_call and breaks + 1 >= (post.sub_lines or 4) then
    op.sub_number = (post.sub_first or 1001) + #state.subs
    state.subs[#state.subs + 1] = { sub_number = op.sub_number, body = bodies[1], comment = op.comment }
    call = true
  end
  local c, height = before and op.same_tool and state.c, before and op.same_tool and before.mill.safe
  op.raise = height and m.safe > height + 1e-9
  for i, s in ipairs(m.stations) do
    -- When the C axis turns in the cut the tool stays over the centre line, and C is somewhere else afterwards.
    op.x, op.y, op.z, op.c, op.turned = s.moves[1].x, m.turning and 0.0 or s.moves[1].y, m.safe, s.c, c ~= s.c or m.turning
    c = not m.turning and s.c or nil
    state.last = {}
    emit(i == 1 and name or "mill_position", op)
    if i == 1 and m.smooth_on then state.out[#state.out + 1] = m.smooth_on end -- as the machine definition has it
    if call then emit("sub_call", op) else state.out[#state.out + 1] = bodies[i] end
  end
  if m.smooth_off then state.out[#state.out + 1] = m.smooth_off end
  state.c, state.last = c, {}
  if op.last_of_tool then emit(op.check and "mill_check" or "mill_end", op) end
end

-- The tool is checked once, after the last milling operation before another tool comes. The smallest difference counts when they have several.
local function tool_checks(real)
  local last, tolerance
  local function finish()
    if tolerance then
      if state.post.mill_check == nil then error("the post processor has no mill_check block, which the tool check needs", 0) end
      local codes = state.job.check
      last.check = { before = codes.before, code = codes.code, after = codes.after, tolerance = tolerance }
    end
    last, tolerance = nil, nil
  end
  for i, op in ipairs(real) do
    if i > 1 and real[i - 1].tool ~= op.tool then finish() end
    if op.mill then
      last = op
      if op.mill.check then tolerance = math.min(tolerance or op.mill.check_tolerance, op.mill.check_tolerance) end
    end
  end
  finish()
end

return function(post, job)
  state = { post = post, job = job, last = {}, out = {}, subs = {} }
  post.api = M
  local ops = job.operations
  job.title = clean(job.name)
  for _, k in ipairs({ "file", "revision", "date", "version", "excerpt" }) do job[k] = clean(job[k]) end
  local lines = {}
  for line in (tostring(job.part_comment or "") .. "\n"):gmatch("(.-)\n") do
    if line:match("%S") then lines[#lines + 1] = "( " .. clean(line) .. " )" end
  end
  job.part_comment = table.concat(lines, "\n")
  -- An axis that is off goes to the normal home position of the post.
  local normal, home = post.home or {}, job.home
  home.normal_x, home.normal_z = (normal.x or 0) * job.scale + 0.0, (normal.z or 0) * job.scale + 0.0 -- the post has it in millimetres; never written as whole numbers
  if not home.x_on then home.x = home.normal_x end
  if not home.z_on then home.z = home.normal_z end
  job.setup = {}
  for i, c in ipairs(job.chucks) do
    local label = post.spindles and post.spindles[i] and post.spindles[i].label or ("SPINDLE " .. i)
    if c.on then job.setup[#job.setup + 1] = "( " .. clean(label .. ": " .. c.name:gsub('"', " INCH") .. " CHUCK, " .. c.jaws) .. " )" end
  end
  job.setup = table.concat(job.setup, "\n")
  local toolless = { code = true, transfer = true }
  local real = {}
  for _, op in ipairs(ops) do
    op.job = job
    op.home = home
    op.comment = clean(op.comment)
    op.code, op.text_before, op.text_after = letters(op.code), letters(op.text_before), letters(op.text_after)
    op.tool_name = clean(op.tool_name)
    op.spindle = post.spindles and post.spindles[op.sub and 2 or 1] or {}
    op.turn = op.ccw and op.spindle.ccw or op.spindle.cw
    op.milling = post.milling or {}
    if op.mill and op.mill.tilted and not post.tilts then error("the post processor cannot tilt the milling head", 0) end
    if op.mill and op.mill.turning and post.rolled_on == nil then error("the post processor cannot turn the C axis in the cut", 0) end
    op.second_front = op.mill and op.sub and not op.mill.around
    if op.mill then op.turn = op.ccw and op.milling.ccw or op.milling.cw end
    op.title = (post.titles or {})[op.process] or op.process:upper()
    op.from = op.spindle
    op.to = post.spindles and post.spindles[op.sub and 1 or 2] or {}
    if (op.sync or op.transfer and op.transfer.hold) and ((op.from.sync or "") == "" or (op.from.sync_off or "") == "") then
      error("the codes that run the spindles together are missing for " .. (op.from.label or "a spindle"), 0)
    end
    if op.transfer then
      if post.transfer == nil then error("the post processor has no transfer block", 0) end
      for _, s in ipairs({op.from, op.to}) do
        if (s.open or "") == "" or (s.close or "") == "" then error("the codes that open and close the chuck are missing for " .. (s.label or "a spindle"), 0) end
      end
    end
    if not toolless[op.process] then real[#real + 1] = op end
  end
  -- The tool stays at the work only when it can go straight on: the head stands at the same angle, nothing is in the way
  -- (from_home), and there is no stop, where the spindle stands still and the tool has to be out of the way.
  for i, op in ipairs(real) do
    local before = real[i - 1]
    op.same_tool = before ~= nil and before.tool == op.tool and before.suffix == op.suffix and before.sub == op.sub
      and (before.mill and before.mill.tilt) == (op.mill and op.mill.tilt)
      and before.b == op.b and not op.from_home and (before.stop or 0) == 0
      and before.turn == op.turn and not before.sync and not op.sync and ops[op.index - 1] == before
  end
  local sequence = 0
  for i, op in ipairs(real) do
    if not op.same_tool then sequence = sequence + 1 end
    op.sequence = sequence
    op.next_tool = real[1].tool
    for k = i + 1, #real do
      if not real[k].same_tool then op.next_tool = real[k].tool break end
    end
    local after = real[i + 1]
    op.last_of_tool = not (after and after.same_tool)
    op.stop_spindle = op.last_of_tool and not (after and ops[op.index + 1] == after and after.turn == op.turn and not (op.stop == 2 or op.measured and (op.stop or 0) > 0)) or op.sync
  end

  tool_checks(real)

  emit("program_start", job)
  local parts = { table.concat(state.out, "\n") }
  local function raw(text)
    if text and text ~= "" then state.out[#state.out + 1] = (text:gsub("\r", ""):gsub("\n$", "")) state.last = {} end
  end
  local to_measure, last_cuts = {}, {}
  for _, op in ipairs(ops) do
    local first = #state.out + 1
    raw(op.text_before)
    if toolless[op.process] then
      emit(op.process, op)
      state.last = {}
    elseif op.mill then
      milling(op, op.same_tool and ops[op.index - 1])
    else
      local first = op.moves[1] or { x = 0, z = 0 }
      local second = op.moves[2]
      -- The approach goes to the Z of the first point, then to X.
      op.x, op.z = first.x, first.z
      local cycle = op.thread and op.thread.cycle and post.thread_cycle
      local entry -- inside a hole the tool goes in along Z before the cycle, and out again after it
      if cycle then
        if second and second.z ~= first.z then entry = first.z else op.z = op.thread.start end
        op.thread.taper_word = math.abs(op.thread.taper) > 0.0005 * job.scale and "R" .. M.number(op.thread.taper) or ""
      end
      local skip = 1
      -- A thread cycle goes back to the X where it was started, so that has to be clear of the thread.
      if not op.thread and second and second.kind == "rapid" and second.z == first.z then op.x = second.x skip = 2 end
      if not op.same_tool then state.last = {} end
      emit(op.same_tool and "same_tool" or "tool_change", op)
      if cycle then
        for k = 1, op.thread.starts do
          if k > 1 or entry then raw("G0Z" .. M.number(op.thread.start + (k - 1) * op.thread.distance)) end
          emit("thread_cycle", op)
        end
        if entry then raw("G0Z" .. M.number(entry)) end
        state.last = {}
      else
        local speed = op.rpm
        for i = skip + 1, #op.moves do
          local m = op.moves[i]
          if m.rpm and m.rpm ~= op.rpm_now then -- from here on the spindle turns with this speed
            if post.spindle_speed == nil then error("the post processor has no spindle_speed block, which a lower speed in the last part of a cut needs", 0) end
            op.rpm, op.rpm_now = m.rpm, m.rpm
            emit("spindle_speed", op)
          end
          local text = (post.move or default_move)(m, M)
          if text and text ~= "" then state.out[#state.out + 1] = text end
          if m.new_insert then -- a stop for a new insert, and then back to where the tool is now
            if post.insert_change == nil then error("the post processor has no insert_change block, which a stop for a new insert needs", 0) end
            state.last = {}
            op.x, op.z = m.x, m.z
            emit("insert_change", op)
          end
        end
        op.rpm = speed
      end
      if op.last_of_tool then emit("tool_end", op) end
    end
    raw(op.text_after)
    -- What the one at the machine needs to know when it stops to be measured. Several operations can have one stop.
    local function once(list, text)
      for _, known in ipairs(list) do if known == text then return end end
      list[#list + 1] = text
    end
    if op.measure then
      for _, d in ipairs(op.measure) do once(to_measure, "D" .. M.number(d)) end
      once(last_cuts, "( THE LAST CUT TAKES " .. M.number(op.last_cut) .. (op.approach == "face" and " IN Z )" or " ON THE DIAMETER )"))
    end
    local function sizes()
      for k = 1, #to_measure, 4 do raw("( MEASURE " .. table.concat(to_measure, " ", k, math.min(k + 3, #to_measure)) .. " )") end
      for _, text in ipairs(last_cuts) do raw(text) end
      to_measure, last_cuts = {}, {}
    end
    if op.stop and op.stop > 0 then
      -- A tool change ends with an optional stop of its own. One is enough.
      local optional, n = post.optional_stop or "M1", #state.out
      if n > 0 and state.out[n]:match("[^\n]*$") == optional then
        state.out[n] = state.out[n]:sub(1, -#optional - 1):gsub("\n$", "")
        if state.out[n] == "" then state.out[n] = nil end
      end
      sizes()
      raw(op.stop == 2 and (post.program_stop or "M0") or optional)
    elseif not (ops[op.index + 1] and ops[op.index + 1].measured) then
      sizes()
    end
    parts[#parts + 1] = table.concat(state.out, "\n", first) .. (op.sub_number and "\n" .. state.subs[#state.subs].body or "")
  end
  local first = #state.out + 1
  emit("program_end", job)
  parts[#parts + 1] = table.concat(state.out, "\n", first)
  for _, sub in ipairs(state.subs) do emit("subprogram", sub) end
  local eol = post.line_ending or "\n"
  local text = (table.concat(state.out, "\n") .. "\n"):gsub("[\1\2]", "")
  for i, part in ipairs(parts) do parts[i] = part:gsub("\1[^\2]*\2", "") end
  if eol ~= "\n" then text = text:gsub("\n", eol) end
  -- What else decides how it is written. The subprograms themselves belong to the operations.
  local frame = eol
  if #state.subs > 0 then frame = frame .. (type(post.subprogram) == "string" and post.subprogram or "") .. tostring(post.sub_first) end
  return text, post.extension or "nc", parts, frame
end
)LUA"
