-- Create kit: runs a described app inside a sandbox and draws it in the Palm style.
-- The packer puts "local SOURCE = [[...the app...]]" in front of this file. The app sees only what is in `env`
-- below: no files, no system, no network, no other databases.
local LIMIT, MEM_KB = 200000, 4096       -- instructions/10 and memory per call into the app
local ui, screen, draw, event = ui, screen, screen, event
local load, pcall, sethook, gc = load, pcall, debug.sethook, collectgarbage

-- What the app keeps in its state is saved after every tap, in one file per app. ID is put in front of this file by
-- whoever packs the app, never by the app itself; the app cannot reach io or os.
local FILE = ID and ("vfs/app_card/PALM/Create/data-" .. ID)
local io, os, fmt, next = io, os, string.format, next
local SAVE_MAX, saved = 16384, nil

local rep = string.rep
string.rep = function(s, n, sep)         -- also reached as ("x"):rep(n)
  if (#s + #(sep or "")) * (tonumber(n) or 0) > 8192 then error("string too long") end
  return rep(s, n, sep)
end

local function guarded(f, ...)
  local n = 0
  sethook(function()
    n = n + 1
    local why = (n > LIMIT and "the app took too long") or (gc("count") > MEM_KB and "the app used too much memory")
    if why then sethook(); error(why, 0) end   -- unhook first, or it fires again outside the pcall
  end, "", 10)
  local r = table.pack(pcall(f, ...))
  sethook()
  return table.unpack(r, 1, r.n)
end

local function copy(t, names)
  local r = {}
  for name in names:gmatch("%S+") do r[name] = t[name] end
  return r
end

local spec
local env = {
  app = function(t) spec = t end,
  text = function(s) return { kind = "text", s = tostring(s) } end,
  big = function(s) return { kind = "big", s = tostring(s) } end,
  button = function(label, tap) return { kind = "button", s = tostring(label), tap = tap } end,
  row = function(...) return { kind = "row", items = { ... } } end,
  list = function(items, tap) return { kind = "list", items = items, tap = tap } end,
  line = function() return { kind = "line" } end,
  math = copy(math, "abs ceil floor max min random huge pi fmod tointeger"),
  string = copy(string, "byte char find format gmatch gsub len lower match rep reverse sub upper"),
  table = copy(table, "concat insert remove sort unpack"),
  ipairs = ipairs, pairs = pairs, tostring = tostring, tonumber = tonumber, type = type, select = select,
}

local BLACK, WHITE, GREY = 0x000000, 0xffffff, 0x808080
local W, H = draw.width(), draw.height()
local hits, failed = {}, nil

local function box(x, y, w, h, filled, c) draw.rect(x, y, w, h, filled, c or BLACK) end
local function write(s, x, y, fg, bg) draw.draw(s, x, y, fg or BLACK, bg or WHITE) end
local function fit(s, w) local n = math.max(1, w // 5) if #s > n then s = s:sub(1, n - 2) .. ".." end return s end

local function titlebar(title)
  box(0, 0, W, 15, false, WHITE)
  box(0, 0, math.min(W, #title * 6 + 12), 13, true)
  write(title, 5, 1, WHITE, BLACK)
  draw.line(0, 13, W - 1, 13, BLACK)
end

local function button(b, x, y, w)
  box(x, y, w, 16, false)
  local s = fit(b.s, w - 4)
  write(s, x + math.max(2, (w - #s * 5) // 2), y + 2)
  hits[#hits + 1] = { x = x, y = y, w = w, h = 16, tap = b.tap }
end

local function widget(n, y)
  if type(n) ~= "table" then return y end
  if n.kind == "text" then
    for part in (n.s .. "\n"):gmatch("(.-)\n") do
      if y > H - 12 then break end
      write(fit(part, W - 8), 4, y); y = y + 12
    end
    return y + 2
  elseif n.kind == "big" then
    box(4, y, W - 8, 26, false); box(6, y + 26, W - 8, 2, true)
    write(fit(n.s, W - 16), math.max(8, (W - #n.s * 5) // 2), y + 7)
    return y + 34
  elseif n.kind == "button" then
    button(n, 4, y, W - 8); return y + 20
  elseif n.kind == "row" then
    local k = math.max(1, #n.items)
    local w = (W - 8 - (k - 1) * 4) // k
    for i, b in ipairs(n.items) do
      if type(b) == "table" and b.kind == "button" then button(b, 4 + (i - 1) * (w + 4), y, w) end
    end
    return y + 20
  elseif n.kind == "list" then
    for i, item in ipairs(n.items or {}) do
      if y > H - 14 then break end
      write(fit(tostring(item), W - 8), 4, y + 1)
      draw.line(4, y + 13, W - 5, y + 13, GREY)
      if n.tap then hits[#hits + 1] = { x = 0, y = y, w = W, h = 14, tap = n.tap, arg = i } end
      y = y + 14
    end
    return y + 4
  elseif n.kind == "line" then
    draw.line(4, y + 2, W - 5, y + 2, BLACK); return y + 8
  end
  return y
end

local function paint(nodes)
  local y = 18
  for _, n in ipairs(nodes) do
    if y > H - 12 then break end
    y = widget(n, y)
  end
end

local function render()
  hits = {}
  draw.clear(WHITE)
  local title = spec and tostring(spec.title or "App"):sub(1, 24) or "App"
  if not failed then
    local ok, nodes = guarded(spec.view, spec.state)
    if ok and type(nodes) == "table" then
      ok, nodes = guarded(paint, nodes)    -- walks tables the app built, so under the same limits
    end
    if not ok then failed = tostring(nodes) end
  end
  if failed then
    hits = {}
    draw.clear(WHITE)
    write("This app stopped.", 4, 22)
    local msg, y = failed:sub(1, 200), 38
    for i = 1, #msg, (W - 8) // 5 do write(msg:sub(i, i + (W - 8) // 5 - 1), 4, y); y = y + 12 end
  end
  titlebar(title)
end

-- strings, numbers, booleans and tables of those; anything else in the state is left out
local function dump(v, depth, out)
  local t = type(v)
  local function put(s)
    out.size = out.size + #s
    if out.size > SAVE_MAX then error("too much to save", 0) end
    out[#out + 1] = s
  end
  if t == "number" and (v ~= v or v == math.huge or v == -math.huge) then   -- %q writes these unreadably
    put(v ~= v and "(0/0)" or v > 0 and "1e9999" or "-1e9999")
  elseif t == "string" or t == "number" then put(fmt("%q", v))
  elseif t == "boolean" then put(tostring(v))
  elseif t == "table" and depth < 6 then
    put("{")
    for k, x in next, v do
      local kind, what = type(k), type(x)
      if (kind == "string" or kind == "number") and (what == "string" or what == "number" or what == "boolean" or what == "table") then
        put("["); dump(k, depth + 1, out); put("]="); dump(x, depth + 1, out); put(",")
      end
    end
    put("}")
  else put("nil") end
end

local function save()
  if not (FILE and io) or failed or type(spec) ~= "table" or type(spec.state) ~= "table" then return end
  local ok, s = guarded(function() local out = { size = 0 }; dump(spec.state, 1, out); return table.concat(out) end)
  if not ok or s == saved then return end          -- too big or odd: what was saved before stays
  local f = io.open(FILE .. ".new", "wb")
  if not f then return end
  local good = f:write(s)
  if f:close() and good and os.rename(FILE .. ".new", FILE) then saved = s end
end

local function start()
  spec = nil
  return guarded(function()
    local chunk, e = load(SOURCE, "=app", "t", env)
    if not chunk then error(e, 0) end
    chunk()
    if type(spec) ~= "table" or type(spec.view) ~= "function" then error("no app{ view = ... }", 0) end
    spec.state = spec.state or {}
  end)
end

-- lay what was saved over the app's own starting state; if the app can't show it (a changed app), start fresh
local function restore()
  local f = FILE and io and io.open(FILE, "rb")
  if not f then return end
  local s = f:read(SAVE_MAX + 1)
  f:close()
  if not s or #s > SAVE_MAX then return end
  local good = guarded(function()
    local data = load("return " .. s, "=saved", "t", {})()
    for k, v in next, data do
      local d = spec.state[k]
      if d == nil or type(d) == type(v) then spec.state[k] = v end
    end
    if type(spec.view(spec.state)) ~= "table" then error("no view", 0) end
  end)
  if not good then start() end
end

local ok, err = start()
if ok then restore() else failed = tostring(err) end

render()
while true do
  local ev = ui.event(-1)
  if ev then
    if ev.type == event.appStop then break end
    if ev.type ~= event.penDown and ev.type ~= event.penMove and ev.type ~= 2 then
      -- no form to redraw for us: after a resize of the screen (2 = penUp) paint again
      local w, h = screen.width(), screen.height()
      if w ~= W or h ~= H or ev.type ~= 0 then W, H = w, h; render() end
    elseif ev.type == event.penDown then
      for _, h in ipairs(hits) do
        if ev.x >= h.x and ev.x < h.x + h.w and ev.y >= h.y and ev.y < h.y + h.h and h.tap then
          local good, e = guarded(h.tap, spec.state, h.arg)
          if not good then failed = tostring(e) end
          render()
          save()
          break
        end
      end
    end
  end
end
