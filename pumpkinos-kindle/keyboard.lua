-- keyboard.lua: the text work of keyboard.sh (Lua 5.1 and up, no libraries).
--   keyboard.lua state TOOL MSG STATUS SCAN PAIR CONF   the lines of PALM/Keyboard/state from the three JSON answers,
--                                                      and, while the program is off, the paired ones from its file
--   keyboard.lua encode                            a name from the Palm (Windows-1252) on stdin, for a web address
-- State lines: tool|0/1, on|0/1, scan|0/1, pair|0/1, pin|NNNNNN, msg|text,
--              p|address|protocol|name|connected (paired), f|address|protocol|name (found)
local floor, char = math.floor, string.char

local function u8(c)
  if c < 128 then return char(c) end
  if c < 2048 then return char(192 + floor(c / 64), 128 + c % 64) end
  return char(224 + floor(c / 4096), 128 + floor(c / 64) % 64, 128 + c % 64)
end

local function json(s)   -- a small decoder; nil for anything that is not JSON
  local i = 1
  local function ws() i = s:find("[^ \t\r\n]", i) or #s + 1 end
  local value
  local function str()
    local out = {}
    i = i + 1
    while true do
      local j = s:find('["\\]', i)
      if not j then error("string") end
      out[#out + 1] = s:sub(i, j - 1)
      if s:sub(j, j) == '"' then i = j + 1; return table.concat(out) end
      local e = s:sub(j + 1, j + 1)
      if e == "u" then out[#out + 1] = u8(tonumber(s:sub(j + 2, j + 5), 16) or 63); i = j + 6
      else out[#out + 1] = ({ n = "\n", t = "\t", r = "\r", b = "", f = "" })[e] or e; i = j + 2 end
    end
  end
  function value()
    ws()
    local c = s:sub(i, i)
    if c == '"' then return str() end
    if c == "{" or c == "[" then
      local t, close = {}, c == "{" and "}" or "]"
      i = i + 1; ws()
      if s:sub(i, i) == close then i = i + 1; return t end
      while true do
        if close == "}" then
          ws(); local k = str(); ws()
          if s:sub(i, i) ~= ":" then error("colon") end
          i = i + 1; t[k] = value()
        else t[#t + 1] = value() end
        ws()
        local d = s:sub(i, i); i = i + 1
        if d == close then return t end
        if d ~= "," then error("comma") end
      end
    end
    local word = s:match("^[%w%.%+%-]+", i)
    if not word then error("value") end
    i = i + #word
    if word == "true" then return true end
    if word == "false" or word == "null" then return false end
    return tonumber(word)
  end
  local ok, v = pcall(value)
  if ok and type(v) == "table" then return v end
end

local CP = { 8364, 129, 8218, 402, 8222, 8230, 8224, 8225, 710, 8240, 352, 8249, 338, 141, 381, 143, 144, 8216, 8217, 8220,
             8221, 8226, 8211, 8212, 732, 8482, 353, 8250, 339, 157, 382, 376 }

local function latin(s)   -- a device name for the Palm: Windows-1252, one line, no separator
  local back = {}
  for i, c in ipairs(CP) do back[c] = 127 + i end
  s = tostring(s):gsub("[\192-\247][\128-\191]+", function(seq)
    local a, b, c = seq:byte(1, 3)
    local v = a >= 240 and 0x10000 or a >= 224 and (a - 224) * 4096 + (b - 128) * 64 + (c - 128) or (a - 192) * 64 + (b - 128)
    if v >= 160 and v < 256 then return char(v) end
    return back[v] and char(back[v]) or "?"
  end)
  return (s:gsub("[%z\1-\31|]", " "):sub(1, 30))
end

local function address(a) return type(a) == "string" and a:match("^[%x:]+") or nil end
local function proto(p) return p == "ble" and "ble" or "classic" end

if arg[1] == "encode" then
  local s = io.read("*l") or ""
  s = s:gsub("[\128-\255]", function(b) local n = b:byte(); return u8(n < 160 and CP[n - 127] or n) end)
  io.write((s:gsub("[^%w%-%._~]", function(c) return string.format("%%%02X", c:byte()) end)))
elseif arg[1] == "state" then
  local function read(path) local f = io.open(path, "rb"); if not f then return "" end; local s = f:read("*a"); f:close(); return s end
  local status, scan, pair = json(read(arg[4])) or {}, json(read(arg[5])) or {}, json(read(arg[6])) or {}
  local msg = arg[3]
  local out = { "tool|" .. arg[2], "on|" .. (status.daemon_running and 1 or 0), "scan|" .. (scan.scanning and 1 or 0),
                "pair|" .. (pair.pairing and 1 or 0) }
  if type(pair.pin) == "string" and pair.pin:match("^%d+$") then out[#out + 1] = "pin|" .. pair.pin end
  if msg == "" and scan.ok == false and scan.error ~= "No scan in progress" then msg = "Search failed: " .. tostring(scan.error) end
  if msg == "" and pair.ok == false and pair.error ~= "No pairing in progress" then msg = "Pairing failed" end
  if msg ~= "" then out[#out + 1] = "msg|" .. latin(msg) end
  local linked, paired = {}, {}
  for _, c in ipairs(status.connections or {}) do if address(c.address) then linked[address(c.address):upper()] = true end end
  for _, d in ipairs(status.devices or {}) do
    local a = address(d.address)
    if a then
      paired[a:upper()] = true
      out[#out + 1] = string.format("p|%s|%s|%s|%d", a, proto(d.protocol), latin(d.name or a), linked[a:upper()] and 1 or 0)
    end
  end
  -- the program is off and says nothing: its file of paired keyboards, "ADDRESS PROTOCOL [NAME]"
  if not status.devices then
    for line in read(arg[7] or ""):gmatch("[^\r\n]+") do
      local a, p, name = line:match("^([%x:]+)%s+(%a+)%s*(.-)%s*$")
      if a and not paired[a:upper()] then
        paired[a:upper()] = true
        out[#out + 1] = string.format("p|%s|%s|%s|0", a, proto(p), latin(name ~= "" and name or a))
      end
    end
  end
  for _, d in ipairs(scan.devices or {}) do
    local a = address(d.address)
    if a and not paired[a:upper()] then
      local name = d.name and d.name ~= "" and d.name ~= "Unknown" and d.name or a
      out[#out + 1] = string.format("f|%s|%s|%s", a, proto(d.protocol), latin(name))
    end
  end
  io.write(table.concat(out, "\n"), "\n")
end
