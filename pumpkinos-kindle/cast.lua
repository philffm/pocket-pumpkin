-- cast.lua: the Cast protocol, enough to show a web page on a Chromecast through the DashCast receiver (made by
-- others; it is told the page's address, code included). Speaks on stdin and stdout; cast.sh puts TLS around it.
--   lua cast.lua show URL      lua cast.lua stop
local APP, DASH = "84912283", "urn:x-cast:com.madmod.dashcast"
local CONN, BEAT, RECV = "urn:x-cast:com.google.cast.tp.connection", "urn:x-cast:com.google.cast.tp.heartbeat",
                         "urn:x-cast:com.google.cast.receiver"
local floor, char = math.floor, string.char

local function varint(n)
  local out = {}
  while n >= 128 do out[#out + 1] = char(n % 128 + 128); n = floor(n / 128) end
  out[#out + 1] = char(n)
  return table.concat(out)
end
local function text(field, s) return char(field * 8 + 2) .. varint(#s) .. s end

local function send(to, ns, payload)
  local m = "\8\0" .. text(2, "sender-0") .. text(3, to) .. text(4, ns) .. "\40\0" .. text(6, payload)
  local n = #m
  io.write(char(floor(n / 16777216) % 256, floor(n / 65536) % 256, floor(n / 256) % 256, n % 256), m)
  io.flush()
end

local function receive()   -- source, namespace, payload of the next message, or nil at the end
  local h = io.read(4)
  if not h or #h < 4 then return end
  local a, b, c, d = h:byte(1, 4)
  local n = a * 16777216 + b * 65536 + c * 256 + d
  if n > 100000 then return end
  local m = n > 0 and io.read(n) or ""
  if not m or #m < n then return end
  local i, f = 1, {}
  local function num()
    local v, mul = 0, 1
    while true do
      local x = m:byte(i) or 0
      i = i + 1
      v = v + (x % 128) * mul
      if x < 128 then return v end
      mul = mul * 128
    end
  end
  while i <= #m do
    local tag = num()
    local field, kind = floor(tag / 8), tag % 8
    if kind == 0 then num()
    elseif kind == 2 then local len = num(); f[field] = m:sub(i, i + len - 1); i = i + len
    else return end
  end
  return f[2] or "", f[4] or "", f[6] or ""
end

local function quote(s) return (s:gsub('[%c"\\]', "")) end

local what, url = arg[1], arg[2]
send("receiver-0", CONN, '{"type":"CONNECT"}')
send("receiver-0", RECV, what == "stop" and '{"type":"GET_STATUS","requestId":1}'
     or '{"type":"LAUNCH","appId":"' .. APP .. '","requestId":1}')
while true do
  local from, ns, p = receive()
  if not from then os.exit(1) end
  if ns == BEAT and p:find('"PING"') then send(from, BEAT, '{"type":"PONG"}')
  elseif ns == RECV and (p:find('"LAUNCH_ERROR"') or p:find('"INVALID_REQUEST"')) then os.exit(2)
  elseif ns == RECV and p:find('"RECEIVER_STATUS"') then
    -- the one application object that is DashCast: its transport and session ids
    local app
    for o in p:gmatch("%b{}") do
      for a in o:sub(2, -2):gmatch("%b[]") do
        for x in a:gmatch("%b{}") do if x:find('"appId"%s*:%s*"' .. APP .. '"') then app = x end end
      end
    end
    if not app then app = p:match('%b{}') and p:find('"appId"%s*:%s*"' .. APP .. '"') and p or nil end
    if what == "stop" then
      local s = app and app:match('"sessionId"%s*:%s*"([^"]+)"')
      if s then send("receiver-0", RECV, '{"type":"STOP","sessionId":"' .. s .. '","requestId":2}') end
      os.exit(0)
    end
    local t = app and app:match('"transportId"%s*:%s*"([^"]+)"')
    if t then
      send(t, CONN, '{"type":"CONNECT"}')
      os.execute("sleep 2")   -- the receiver page needs a moment to listen
      send(t, DASH, '{"url":"' .. quote(url) .. '","force":true,"reload":false,"reload_time":0}')
      os.execute("sleep 1")
      os.exit(0)
    end
  end
end
