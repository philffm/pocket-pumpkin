-- booktext.lua: the book text index of booktext.sh.
--   lua booktext.lua low  < text > lower           lower case with the same length, so a hit's place fits both files
--   lua booktext.lua find DIR QUERYFILE UTF8       the books holding the query, "key|title|snippet" a line
local U = { ["\195\132"] = "\195\164", ["\195\150"] = "\195\182", ["\195\156"] = "\195\188", ["\195\137"] = "\195\169",
  ["\195\136"] = "\195\168", ["\195\128"] = "\195\160", ["\195\135"] = "\195\167" }
local function lower(s) return (s:gsub("\195[\128-\159]", U):gsub("%u+", string.lower)) end
local cp = { [8364]=128,[8218]=130,[8222]=132,[8230]=133,[8216]=145,[8217]=146,[8220]=147,[8221]=148,[8226]=149,[8211]=150,[8212]=151 }
local back = {}
for u, b in pairs(cp) do back[b] = u end
local function u8(c)
  local f = math.floor
  if c < 128 then return string.char(c) end
  if c < 2048 then return string.char(192 + f(c / 64), 128 + c % 64) end
  return string.char(224 + f(c / 4096), 128 + f(c / 64) % 64, 128 + c % 64)
end
local function toPalm(s)   -- UTF-8 -> Windows-1252
  return (s:gsub("[\192-\247][\128-\191]+", function(q)
    local a, b, c = q:byte(1, 3)
    local v = a >= 240 and 0x10000 or a >= 224 and (a - 224) * 4096 + (b - 128) * 64 + (c - 128) or (a - 192) * 64 + (b - 128)
    if v >= 160 and v < 256 then return string.char(v) end
    return cp[v] and string.char(cp[v]) or "?"
  end))
end
local function fromPalm(s)
  return (s:gsub("[\128-\255]", function(c) local b = c:byte(); return u8(back[b] or b) end))
end
local function read(p) local f = io.open(p, "rb"); if not f then return nil end; local s = f:read("*a"); f:close(); return s end
local function clean(s) return (s:gsub("[%z\1-\31|]+", " "):gsub("^ +", ""):gsub(" +$", "")) end

if arg[1] == "low" then
  io.write(lower(io.read("*a")))
elseif arg[1] == "find" then
  local dir, utf8 = arg[2], arg[4] == "1"
  local q = (read(arg[3]) or ""):gsub("[\r\n].*", "")
  local needle = lower(utf8 and q or fromPalm(q))
  if #needle < 3 then return end
  local n = 0
  for key in io.lines(dir .. "/keys") do
    local low = read(dir .. "/" .. key .. ".low")
    local at = low and low:find(needle, 1, true)
    if at then
      local title, path = (read(dir .. "/" .. key .. ".meta") or ""):match("^([^|]*)|[^|]*|([^\n]*)")
      local f = path and io.open(path, "rb")   -- a book that was removed is not offered
      if f then
        f:close()
        local text = read(dir .. "/" .. key .. ".text") or low
        local a = math.max(1, at - 12)
        while a < at and text:byte(a) >= 128 and text:byte(a) < 192 do a = a + 1 end
        if a > 1 then a = (text:find(" ", a, true) or a - 1) + 1; if a > at then a = at end end
        local b = math.min(#text, at + #needle + 34)
        while b < #text and text:byte(b + 1) >= 128 and text:byte(b + 1) < 192 do b = b + 1 end
        local snip = clean(text:sub(a, b))
        if not utf8 then title, snip = toPalm(title), toPalm(snip) end
        io.write(key, "|", title:sub(1, 43), "|", snip:sub(1, 60), "\n")
        n = n + 1
        if n == 8 then break end
      end
    end
  end
end
