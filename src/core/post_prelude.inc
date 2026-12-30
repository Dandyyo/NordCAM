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

local function tag(ctx, name)
  local cond, text = name:match("^([%w_%.]+)%?(.*)$")
  if cond then return lookup(ctx, cond) and text or "" end
  if name:match("^G[0123]$") then return M.motion(name) end
  if name:match("^[XZF]$") then return M.force(name, assert(lookup(ctx, name:lower()), "no value for {" .. name .. "}")) end
  if name:match("^[xzf]$") then return M.modal(name:upper(), assert(ctx[name], "no value for {" .. name .. "}")) end
  local key, pad = name:match("^([%w_%.]+):(%d+)$")
  local v = lookup(ctx, key or name)
  if v == nil then error("unknown name {" .. name .. "} in the post processor", 0) end
  if pad then return string.format("%0" .. pad .. "d", math.tointeger(v) or 0) end
  if type(v) == "number" then
    if math.type(v) == "integer" then return tostring(v) end
    return M.number(v)
  end
  return tostring(v)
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

local function clean(text)             -- comments must stay inside ( )
  return (tostring(text or ""):gsub("[%(%)\r\n]", " "):gsub("^%s+", ""):gsub("%s+$", ""):upper())
end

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

return function(post, job)
  state = { post = post, job = job, last = {}, out = {} }
  post.api = M
  local ops = job.operations
  job.title = clean(job.name)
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
    op.tool_name = clean(op.tool_name)
    op.spindle = post.spindles and post.spindles[op.sub and 2 or 1] or {}
    op.turn = op.ccw and op.spindle.ccw or op.spindle.cw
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
  for i, op in ipairs(real) do
    local before = real[i - 1]
    op.same_tool = before ~= nil and before.tool == op.tool and before.suffix == op.suffix and before.sub == op.sub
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
    op.stop_spindle = op.last_of_tool and not (after and ops[op.index + 1] == after and after.turn == op.turn) or op.sync
  end

  emit("program_start", job)
  local function raw(text)
    if text and text ~= "" then state.out[#state.out + 1] = (text:gsub("\r", ""):gsub("\n$", "")) state.last = {} end
  end
  for _, op in ipairs(ops) do
    raw(op.text_before)
    if toolless[op.process] then
      emit(op.process, op)
      state.last = {}
    else
      local first = op.moves[1] or { x = 0, z = 0 }
      local second = op.moves[2]
      -- The approach goes to the Z of the first point, then to X.
      op.x, op.z = first.x, first.z
      local cycle = op.thread and op.thread.cycle and post.thread_cycle
      if cycle then
        op.z = op.thread.start
        op.thread.taper_word = math.abs(op.thread.taper) > 0.0005 * job.scale and "R" .. M.number(op.thread.taper) or ""
      end
      local skip = 1
      -- A thread cycle goes back to the X where it was started, so that has to be clear of the thread.
      if not op.thread and second and second.kind == "rapid" and second.z == first.z then op.x = second.x skip = 2 end
      if not op.same_tool then state.last = {} end
      emit(op.same_tool and "same_tool" or "tool_change", op)
      if cycle then
        for k = 1, op.thread.starts do
          if k > 1 then raw("G0Z" .. M.number(op.z + (k - 1) * op.thread.distance)) end
          emit("thread_cycle", op)
        end
        state.last = {}
      else
        for i = skip + 1, #op.moves do
          local m = op.moves[i]
          local text = (post.move or default_move)(m, M)
          if text and text ~= "" then state.out[#state.out + 1] = text end
        end
      end
      if op.last_of_tool then emit("tool_end", op) end
    end
    raw(op.text_after)
    if op.stop and op.stop > 0 then raw(op.stop == 2 and (post.program_stop or "M0") or (post.optional_stop or "M1")) end
  end
  emit("program_end", job)
  local eol = post.line_ending or "\n"
  local text = table.concat(state.out, "\n") .. "\n"
  if eol ~= "\n" then text = text:gsub("\n", eol) end
  return text, post.extension or "nc"
end
)LUA"
