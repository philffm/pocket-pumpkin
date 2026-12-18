-- wiki.lua: a Wikipedia or Wikivoyage API answer (JSON on stdin) -> what the Wiki app reads (Windows-1252).
-- usage: lua wiki.lua find|page|meta "site lang"     (or utf8: Windows-1252 text on stdin -> UTF-8)
--   find: "#site lang", then "title<TAB>snippet" a line
--   page: the title, "site lang", then the article; a heading is a line starting with byte 1
--   meta: "c<TAB>category" and "l<TAB>linked article" lines, and "q<TAB>Q123" (the Wikidata item: the same thing in every language)
--   facts (action=parse, section 0): "f<TAB>label<TAB>value" lines from the article's infobox (Type, Place of origin, ...)
-- Lua 5.1 (the Kindle's). The JSON reader is the one of departures.lua.
local mode, from = arg[1], arg[2] or ""
local s = io.read("*a")
local pos = 1
local MAX = 60000   -- bytes of an article kept: more doesn't fit the reader

local function utf8char(u)
  if u < 128 then return string.char(u) end
  if u < 2048 then return string.char(192 + math.floor(u / 64), 128 + u % 64) end
  return string.char(224 + math.floor(u / 4096), 128 + math.floor(u / 64) % 64, 128 + u % 64)
end
local esc = { n = "\n", t = "\t", r = "\r", b = "\b", f = "\f" }
local function str()   -- at the opening quote
  local out = {}
  pos = pos + 1
  while true do
    local i = s:find('["\\]', pos)
    if not i then error("bad JSON") end
    out[#out + 1] = s:sub(pos, i - 1)
    if s:sub(i, i) == '"' then pos = i + 1; return table.concat(out) end
    local c = s:sub(i + 1, i + 1)
    if c == "u" then out[#out + 1] = utf8char(tonumber(s:sub(i + 2, i + 5), 16) or 63); pos = i + 6
    else out[#out + 1] = esc[c] or c; pos = i + 2 end
  end
end
local function value()
  pos = s:find("[^ \t\r\n]", pos)
  local c = s:sub(pos, pos)
  if c == '"' then return str() end
  if c == "{" or c == "[" then
    local t, close, n = {}, c == "{" and "}" or "]", 0
    pos = s:find("[^ \t\r\n]", pos + 1)
    if s:sub(pos, pos) == close then pos = pos + 1; return t end
    while true do
      local k
      if c == "{" then pos = s:find('"', pos); k = str(); pos = s:find(":", pos, true) + 1
      else n = n + 1; k = n end
      local v = value()
      t[k] = v
      local i = s:find("[,%]}]", pos)
      pos = i + 1
      if s:sub(i, i) ~= "," then return t end
    end
  end
  local a, b = s:find("^[-+%.%w]+", pos)
  local w = s:sub(a, b); pos = b + 1
  if w == "true" then return true elseif w == "false" then return false elseif w == "null" then return nil end
  return tonumber(w)
end

local win = { [8364] = 128, [8218] = 130, [8222] = 132, [8230] = 133, [352] = 138, [338] = 140, [381] = 142, [8216] = 145, [8217] = 146,
  [8220] = 147, [8221] = 148, [8226] = 149, [8211] = 150, [8212] = 151, [353] = 154, [339] = 156, [382] = 158, [376] = 159 }
local emoji = (pcall(require, "emoji") and require("emoji")) or function() end   -- emoji.lua: text for emoji
local U8 = os.getenv("WIKI_UTF8") == "1"   -- the app shows UTF-8 (Unicode plugin): keep the text as it is
local function u8_one(c)   -- one UTF-8 character that may be an emoji or a joiner: the picture for it, else it stays; beyond the BMP only emoji have a font
  local b, n = c:byte(1), #c
  local v = (b >= 240 and n == 4) and (b - 240) * 262144 + (c:byte(2) - 128) * 4096 + (c:byte(3) - 128) * 64 + (c:byte(4) - 128)
         or (b >= 224 and b < 240 and n == 3) and (b - 224) * 4096 + (c:byte(2) - 128) * 64 + (c:byte(3) - 128) or nil
  if not v then return b >= 240 and "?" or c end
  if v == 0xFEFF then return "" end
  local e = emoji(v, true)
  if e then return e end
  return v >= 0x10000 and "?" or c
end
local function palm_cp(t)   -- UTF-8 -> Windows-1252
  return (tostring(t or ""):gsub("[\192-\255][\128-\191]*", function(ch)
    local b = { ch:byte(1, -1) }
    local u = b[1] % (#b == 2 and 32 or #b == 3 and 16 or 8)
    for i = 2, #b do u = u * 64 + b[i] % 64 end
    if u >= 160 and u < 256 then return string.char(u) end
    if win[u] then return string.char(win[u]) end
    return emoji(u) or "?"
  end))
end
local function palm(t)
  if U8 then return (tostring(t or ""):gsub("[\226\239-\247][\128-\191]*", u8_one)) end
  return palm_cp(t)
end
if mode == "latin" then io.write(palm_cp(s)); os.exit(0) end   -- kept texts back to Windows-1252
if mode == "utf8" then
  local high = {}
  for u, b in pairs(win) do high[b] = u end
  io.write((s:gsub("[\128-\255]", function(c) local b = c:byte(); return utf8char(high[b] or b) end)))
  os.exit(0)
end
local j = value()
if mode == "facts" then
  local h = j.parse and j.parse.text and j.parse.text["*"] or os.exit(1)
  local ent = { amp = "&", lt = "<", gt = ">", quot = '"', nbsp = " ", apos = "'", ndash = "-", mdash = "-" }
  local function clean(x)
    x = x:gsub("<style.-</style>", ""):gsub("<sup.-</sup>", ""):gsub("<br%s*/?>", ", "):gsub("</li>", ", "):gsub("<[^>]*>", "")
    x = x:gsub("&#(%d+);", function(d) return utf8char(tonumber(d)) end):gsub("&#x(%x+);", function(d) return utf8char(tonumber(d, 16)) end)
    x = x:gsub("&(%a+);", function(n) return ent[n] end)
    x = x:gsub("%s+", " "):gsub("^[ ,]+", ""):gsub("[ ,]+$", ""):gsub(" ,", ","):gsub(",,+", ",")
    return x
  end
  local a = h:find('<table class="infobox', 1, true)
  local z = a and h:find("</table>", a, true)
  if not a then os.exit(0) end
  local n = 0
  for row in h:sub(a, z):gmatch("<tr[^>]*>(.-)</tr>") do
    local th, td = row:match("<th[^>]*>(.-)</th>"), row:match("<td[^>]*>(.-)</td>")
    if th and td and n < 8 then
      local l, v = clean(th), clean(td)
      if l ~= "" and v ~= "" and #l <= 32 then
        if #v > 120 then v = v:sub(1, 120):gsub("[\128-\191]*$", ""):gsub("[\192-\255]$", "") .. "..." end
        n = n + 1
        io.write("f\t", (palm(l):gsub("[\t\r\n]", " ")), "\t", (palm(v):gsub("[\t\r\n]", " ")), "\n")
      end
    end
  end
  os.exit(0)
end
local q = j.query or os.exit(1)
if mode == "find" then
  io.write("#", from, "\n")
  for _, x in ipairs(q.search or {}) do
    local snip = tostring(x.snippet or ""):gsub("<[^>]*>", ""):gsub("&quot;", '"'):gsub("&#039;", "'"):gsub("&amp;", "&")
    io.write((palm(x.title):gsub("[\t\r\n]", " ")), "\t", (palm(snip):gsub("[\t\r\n]", " ")), "\n")
  end
elseif mode == "meta" then
  -- what an article hangs together with: "c<TAB>category" (not hidden ones) and "l<TAB>title of an article it links to"
  local p
  for _, v in pairs(q.pages or {}) do p = v end
  if not p then os.exit(1) end
  local n = 0
  if p.pageprops and p.pageprops.wikibase_item then io.write("q\t", p.pageprops.wikibase_item, "\n") end
  for _, c in ipairs(p.categories or {}) do
    if n < 40 then n = n + 1; io.write("c\t", (palm((tostring(c.title or ""):gsub("^[^:]*:", ""))):gsub("[\t\r\n]", " ")), "\n") end
  end
  n = 0
  for _, l in ipairs(p.links or {}) do
    if n < 500 then n = n + 1; io.write("l\t", (palm(l.title):gsub("[\t\r\n]", " ")), "\n") end
  end
else
  local p
  for _, v in pairs(q.pages or {}) do p = v end
  if not p or not p.extract or p.extract == "" then os.exit(1) end
  local text = palm(p.extract):gsub("\r", ""):gsub("\t", " ")
  -- "== History ==" -> a marked line; headings with nothing under them go; one empty line at most
  text = ("\n" .. text .. "\n"):gsub("\n=+ *([^\n]-) *=+ *", "\n\1%1")
  local lines = {}
  for l in text:gmatch("([^\n]*)\n") do if l ~= "" then lines[#lines + 1] = l end end
  local out = {}
  for i, l in ipairs(lines) do
    local heading = l:byte() == 1
    if not (heading and (not lines[i + 1] or lines[i + 1]:byte() == 1)) then out[#out + 1] = l end
  end
  local body = table.concat(out, "\n")
  if #body > MAX then body = body:sub(1, MAX):gsub("[^\n]*$", "") .. "\n(The rest is too long to keep.)" end
  io.write((palm(p.title):gsub("[\t\r\n]", " ")), "\n", from, "\n", body, "\n")
end
