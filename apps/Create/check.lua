-- check.lua app.prc : open a packed app with stand-in drawing, tap everything on the first two screens,
-- print what it showed. Exit code 1 if it stopped.
local prc = io.open(arg[1], "rb"):read("a")
local from, to = string.unpack(">I4", prc, 79 + 6), string.unpack(">I4", prc, 79 + 16)
local code = prc:sub(from + 1, to)
local frame, spots, seen, taps, bad = {}, {}, {}, 0, nil
screen = { width = function() return 160 end, height = function() return 160 end,
  clear = function() frame = {} end, line = function() end,
  rect = function(x, y, w, h, filled) if not filled and h == 16 then spots[#spots + 1] = { x + 1, y + 1 } end end,
  draw = function(s, x, y) frame[#frame + 1] = s; if s:match("%S") and y > 14 then spots[#spots + 1] = { x + 1, y + 1 } end end }
event = { appStop = 22, penDown = 1, penMove = 3 }
ui = { event = function()
  local text = table.concat(frame, " | ")
  if not seen.first then seen.first = true; print("first screen: " .. text) end
  if frame[1] == "This app stopped." then bad = text end
  taps = taps + 1
  if bad or taps > 40 or #spots == 0 then return { type = 22 } end
  local p = spots[(taps - 1) % #spots + 1]
  spots = taps % #spots == 0 and {} or spots
  return { type = 1, x = p[1], y = p[2] }
end }
assert(load(code, "=kit"))()
if bad then print("stopped: " .. bad); os.exit(1) end
print("ok after " .. taps - 1 .. " taps")
