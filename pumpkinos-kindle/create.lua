-- create.lua: the text work of create.sh (Lua 5.1 and up, no libraries).
--   create.lua ask MODEL GUIDE SAY [OLD]   the request for an OpenAI-compatible server (stdout)
--   create.lua bridge SAY [OLD]            the request for the Claude bridge
--   create.lua openai < answer.json        the app's Lua out of the server's answer, for the Palm (Windows-1252)
--   create.lua code < app.lua              the bridge's answer, for the Palm
--   create.lua heard < words.txt           what the bridge heard, for the Palm
-- SAY and OLD are as the app wrote them (Windows-1252).
local CP = { 8364, 129, 8218, 402, 8222, 8230, 8224, 8225, 710, 8240, 352, 8249, 338, 141, 381, 143, 144, 8216, 8217, 8220,
             8221, 8226, 8211, 8212, 732, 8482, 353, 8250, 339, 157, 382, 376 }
local floor, char = math.floor, string.char
local function u8(c)
  if c < 128 then return char(c) end
  if c < 2048 then return char(192 + floor(c / 64), 128 + c % 64) end
  return char(224 + floor(c / 4096), 128 + floor(c / 64) % 64, 128 + c % 64)
end
local function utf8(s) return (s:gsub("[\128-\255]", function(b) local n = b:byte(); return u8(n < 160 and CP[n - 127] or n) end)) end
local function latin(s)
  local back = {}
  for i, c in ipairs(CP) do back[c] = 127 + i end
  return (s:gsub("[\192-\247][\128-\191]+", function(seq)
    local a, b, c = seq:byte(1, 3)
    local v = a >= 240 and 0x10000 or a >= 224 and (a - 224) * 4096 + (b - 128) * 64 + (c - 128) or (a - 192) * 64 + (b - 128)
    if v >= 160 and v < 256 then return char(v) end
    return back[v] and char(back[v]) or "?"
  end))
end

local function read(path) local f = assert(io.open(path, "rb")); local s = f:read("*a"); f:close(); return s end
local function quote(s)
  return '"' .. s:gsub('[%z\1-\31\\"]', function(c)
    if c == '"' then return '\\"' elseif c == "\\" then return "\\\\" elseif c == "\n" then return "\\n" end
    return string.format("\\u%04x", c:byte())
  end) .. '"'
end

-- the first "content" string of a chat completion
local function content(json)
  local at = json:find('"content"%s*:%s*"')
  if not at then return nil end
  at = json:find('"', json:find(":", at + 9) + 1) + 1
  local out, high = {}, nil
  local simple = { n = "\n", t = "\t", r = "", b = "", f = "", ['"'] = '"', ["\\"] = "\\", ["/"] = "/" }
  while at <= #json do
    local plain = json:match('^[^"\\]+', at)
    if plain then out[#out + 1] = plain; at = at + #plain end
    local c = json:sub(at, at)
    if c == '"' then return table.concat(out) end
    local e = json:sub(at + 1, at + 1)
    if e == "u" then
      local v = tonumber(json:sub(at + 2, at + 5), 16) or 63
      if v >= 0xD800 and v < 0xDC00 then high = v
      elseif v >= 0xDC00 and v < 0xE000 and high then out[#out + 1] = "?"; high = nil
      else out[#out + 1] = u8(v) end
      at = at + 6
    else out[#out + 1] = simple[e] or ""; at = at + 2 end
  end
end

local function app(answer)
  local code = answer:match("```lua%s*\n(.-)```") or answer:match("```%s*\n(.-)```") or answer
  code = code:gsub("^%s+", ""):gsub("%s+$", "") .. "\n"
  if not code:find("app%s*[{(]") then io.stderr:write("the AI did not return an app\n"); os.exit(1) end
  if #code > 16000 then io.stderr:write("the app is too long\n"); os.exit(1) end
  return latin(code)
end

local mode = arg[1]
if mode == "ask" then
  local model, guide, say, old = arg[2], read(arg[3]), utf8(read(arg[4])), arg[5] and utf8(read(arg[5]))
  local prompt = old and ("This app exists:\n```lua\n" .. old .. "```\nChange it: " .. say) or say
  io.write('{"model":', quote(model), ',"messages":[{"role":"system","content":', quote(guide),
           '},{"role":"user","content":', quote(prompt), "}]}")
elseif mode == "bridge" then
  io.write('{"description":', quote(utf8(read(arg[2]))), ',"previous":', arg[3] and quote(utf8(read(arg[3]))) or "null", "}")
elseif mode == "openai" then
  local c = content(io.read("*a"))
  if not c then io.stderr:write("the server sent no answer text\n"); os.exit(1) end
  io.write(app(c))
elseif mode == "code" then
  io.write(app(io.read("*a")))
elseif mode == "heard" then
  io.write((latin((io.read("*a"):gsub("%s+", " "):gsub("^ ", ""):gsub(" $", "")))))
end
