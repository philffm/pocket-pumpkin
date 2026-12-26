-- web.lua: a web page cut down to its article for the Web app (apps/Web), which draws it with apps/khtml.h. No script is
-- run. Text that a script-built page embeds for search engines (JSON-LD articleBody, <noscript>, the description) is used
-- when the page itself has next to none.
--   lua web.lua address WORDS         the address for what was typed: an address, or a search for the words
--   lua web.lua page FILE URL TYPE    the title (Windows-1252), the address, then the article as small UTF-8 HTML
local PAGEMAX = 48000

local function utf8char(cp)
  if cp < 128 then return string.char(cp) end
  if cp < 2048 then return string.char(192 + math.floor(cp / 64), 128 + cp % 64) end
  if cp < 65536 then return string.char(224 + math.floor(cp / 4096), 128 + math.floor(cp / 64) % 64, 128 + cp % 64) end
  return string.char(240 + math.floor(cp / 262144) % 8, 128 + math.floor(cp / 4096) % 64, 128 + math.floor(cp / 64) % 64, 128 + cp % 64)
end
local high = { [128] = 0x20AC, [130] = 0x201A, [132] = 0x201E, [133] = 0x2026, [145] = 0x2018, [146] = 0x2019, [147] = 0x201C,
  [148] = 0x201D, [149] = 0x2022, [150] = 0x2013, [151] = 0x2014 }
local function fromLatin(s) return (s:gsub("[\128-\255]", function(c) return utf8char(high[c:byte()] or c:byte()) end)) end
local low = {}
for b, cp in pairs(high) do low[cp] = b end
local function toLatin(s)
  return (s:gsub("[\194-\244][\128-\191]+", function(c)
    local a, b, d = c:byte(1, 3)
    local cp = a >= 240 and 0 or a >= 224 and (a % 16) * 4096 + (b % 64) * 64 + (d or 128) % 64 or (a % 32) * 64 + b % 64
    if cp >= 160 and cp < 256 then return string.char(cp) end
    return low[cp] and string.char(low[cp]) or "?"
  end))
end
local function esc(s) return (s:gsub("&", "&amp;"):gsub("<", "&lt;"):gsub(">", "&gt;"):gsub('"', "&quot;")) end
local function encode(s) return (s:gsub("[^%w%-%._~]", function(c) return string.format("%%%02X", c:byte()) end)) end

local function address(words)
  words = words:gsub("^%s+", ""):gsub("%s+$", "")
  if words:match("^[Hh][Tt][Tt][Pp][Ss]?://") then return (words:gsub("%s", "%%20")) end
  if not words:find("%s") and words:match("^[%w%-%.]+%.%a%a+[%d:]*$") or words:match("^[%w%-%.]+%.%a%a+[%d:]*/%S*$") then
    return "https://" .. words
  end
  return "https://lite.duckduckgo.com/lite/?q=" .. encode(fromLatin(words))
end

-- ---- tags
local function lowerTags(s)   -- tag names to lower case, so that one pattern finds them
  return (s:gsub("<(/?)(%a[%w%-]*)", function(c, n) return "<" .. c .. n:lower() end))
end
-- the element that starts at i (s:sub(i) begins "<name"): the index of its last character, counting nested ones
local function elementEnd(s, i, name)
  local depth, p = 0, i
  while true do
    local a, b, close = s:find("<(/?)" .. name .. "%f[^%w%-]", p)
    if not a then return nil end
    local e = s:find(">", b + 1, true)
    if not e then return nil end
    if close == "/" then depth = depth - 1 elseif s:sub(e - 1, e - 1) ~= "/" then depth = depth + 1 end
    if depth <= 0 then return e end
    p = e + 1
  end
end
local function drop(s, name)
  local out, p = {}, 1
  while true do
    local a = s:find("<" .. name .. "%f[^%w%-]", p)
    if not a then break end
    local e = elementEnd(s, a, name)
    if not e then break end
    out[#out + 1] = s:sub(p, a - 1)
    p = e + 1
  end
  out[#out + 1] = s:sub(p)
  return table.concat(out, " ")
end
local function textLength(s) return #(s:gsub("<[^>]*>", ""):gsub("%s+", " ")) end
local function largest(s, name)
  local best, p = nil, 1
  while true do
    local a = s:find("<" .. name .. "%f[^%w%-]", p)
    if not a then return best end
    local e = elementEnd(s, a, name)
    if not e then return best end
    local part = s:sub(a, e)
    if not best or textLength(part) > textLength(best) then best = part end
    p = e + 1
  end
end
local function attribute(tag, name)
  local n = name:gsub("%a", function(c) return "[" .. c:lower() .. c:upper() .. "]" end)
  return tag:match("%s" .. n .. '%s*=%s*"([^"]*)"') or tag:match("%s" .. n .. "%s*=%s*'([^']*)'") or tag:match("%s" .. n .. "%s*=%s*([^%s>\"']+)")
end

local function resolve(base, link)
  link = link:gsub("&amp;", "&"):gsub("^%s+", ""):gsub("%s+$", "")
  if link == "" or link:sub(1, 1) == "#" then return nil end
  local scheme = link:match("^(%a[%w+.%-]*):")
  if scheme then scheme = scheme:lower(); return (scheme == "http" or scheme == "https") and (link:gsub("%s", "%%20")) or nil end
  local proto, host = base:match("^(%a+:)//([^/?#]+)")
  if not proto then return nil end
  local out
  if link:sub(1, 2) == "//" then out = proto .. link
  elseif link:sub(1, 1) == "/" then out = proto .. "//" .. host .. link
  elseif link:sub(1, 1) == "?" then out = base:gsub("[?#].*", "") .. link
  else
    local path = base:gsub("^%a+://[^/?#]+", ""):gsub("[?#].*", ""):gsub("[^/]*$", "")
    if path == "" then path = "/" end
    path = path .. link
    path = path:gsub("/%./", "/"):gsub("^%./", "")
    local n = 1
    while n > 0 do path, n = path:gsub("/[^/]+/%.%./", "/", 1) end
    out = proto .. "//" .. host .. path
  end
  return (out:gsub("%s", "%%20"))
end

-- only what the reader draws, without attributes but the ones it needs
local kept = {}
for w in ("a p br hr div section article h1 h2 h3 h4 h5 h6 ul ol li blockquote pre code b strong i em table tr td th img " ..
          "figure figcaption dl dt dd"):gmatch("%S+") do kept[w] = true end
local function slim(s, base)
  return (s:gsub("<(/?)(%a[%w%-]*)([^>]*)>", function(close, name, attrs)
    if not kept[name] then return " " end
    if close == "/" then return "</" .. name .. ">" end
    local extra = ""
    local style = attribute(" " .. attrs, "style")
    if style and style:lower():gsub("%s", ""):match("display:none") or attrs:match("%shidden%f[%W]") and not attrs:match('="[^"]*hidden') then
      extra = ' style="display:none"'
    end
    if name == "a" then
      local h = attribute(" " .. attrs, "href")
      local u = h and resolve(base, h)
      if u and #u < 398 then extra = extra .. ' href="' .. u:gsub('"', "%%22"):gsub(">", "%%3E") .. '"' end
    elseif name == "img" then
      local alt = attribute(" " .. attrs, "alt")
      if not alt or alt == "" then return " " end
      extra = extra .. ' alt="' .. alt:gsub('[<>"]', " ") .. '"'
    end
    return "<" .. name .. extra .. ">"
  end))
end

local function jsonText(s, key)
  local i = s:find('"' .. key .. '"%s*:%s*"')
  if not i then return nil end
  i = s:find('"', s:find(":", i, true), true) + 1
  local out = {}
  while i <= #s do
    local c = s:sub(i, i)
    if c == '"' then break end
    if c == "\\" then
      local e = s:sub(i + 1, i + 1)
      if e == "u" then out[#out + 1] = utf8char(tonumber(s:sub(i + 2, i + 5), 16) or 63); i = i + 6
      else out[#out + 1] = (e == "n" and "\n") or (e == "t" and " ") or (e == "r" and "") or e; i = i + 2 end
    else
      local j = s:find('["\\]', i) or #s + 1
      out[#out + 1] = s:sub(i, j - 1); i = j
    end
  end
  return table.concat(out)
end

local function article(raw, url, ctype)
  if ctype:lower():match("text/plain") then
    return url:match("([^/]*)$") or url, "<pre>" .. esc(raw:sub(1, PAGEMAX - 2000)) .. "</pre>"
  end
  local cs = (ctype:lower():match("charset=([%w%-_]+)") or raw:sub(1, 4000):lower():match("charset=[\"']?([%w%-_]+)") or "utf-8")
  if cs:find("8859") or cs:find("1252") or cs == "latin1" then raw = fromLatin(raw) end
  raw = lowerTags(raw:gsub("%z", ""):gsub("<!%-%-.-%-%->", ""))
  local title = raw:match('<meta[^>]-property=["\']og:title["\'][^>]-content="([^"]*)"') or raw:match("<title[^>]*>(.-)</title>") or url
  title = title:gsub("%s+", " "):gsub("^ ", ""):gsub(" $", "")
  local ld = jsonText(raw, "articleBody")
  local desc = raw:match('<meta[^>]-name=["\']description["\'][^>]-content="([^"]*)"') or raw:match('<meta[^>]-property=["\']og:description["\'][^>]-content="([^"]*)"')
  local noscript = {}
  for n in raw:gmatch("<noscript[^>]*>(.-)</noscript>") do noscript[#noscript + 1] = n end
  local base = raw:match('<base[^>]-href="([^"]*)"')
  base = base and resolve(url, base) or url

  local s = raw
  for _, n in ipairs({ "script", "style", "noscript", "svg", "template", "iframe", "form", "select", "button", "head" }) do s = drop(s, n) end
  local wiki = s:find('<div[^>]-id="mw%-content%-text"')   -- MediaWiki: the article alone, without the language lists
  local body = wiki and s:sub(wiki, elementEnd(s, wiki, "div") or #s) or largest(s, "article")
  if not body or textLength(body) < 600 then
    local m = largest(s, "main")
    if m and textLength(m) > 400 then body = m end
  end
  if not body or textLength(body) < 400 then
    body = s
    for _, n in ipairs({ "nav", "footer", "aside" }) do body = drop(body, n) end
  else
    for _, n in ipairs({ "nav", "aside", "footer" }) do body = drop(body, n) end
  end
  local out = slim(body, base):gsub("%s+", " ")
  if textLength(out) < 300 then
    if ld and #ld > 300 then
      out = "<p>" .. esc(ld):gsub("\n+", "</p><p>") .. "</p>"
    elseif textLength(table.concat(noscript, " ")) > 300 then
      out = slim(table.concat(noscript, " "), base):gsub("%s+", " ")
    else
      out = (desc and ("<p>" .. desc .. "</p>") or "") .. out ..
        "<hr><p><i>Little to read here. The page may build itself with JavaScript, which this browser does not run.</i></p>"
    end
  end
  return title, out
end

if arg[1] == "address" then
  io.write(address(arg[2] or ""), "\n")
else
  local f = assert(io.open(arg[2], "rb"))
  local raw = f:read(3000000) or ""
  f:close()
  local title, out = article(raw, arg[3], arg[4] or "")
  if #out > PAGEMAX then
    out = out:sub(1, PAGEMAX):gsub("<[^>]*$", ""):gsub("[\194-\244][\128-\191]*$", "") .. "<p><i>(cut here: the page is longer)</i></p>"
  end
  title = title:gsub("&#(%d+);", function(n) return utf8char(tonumber(n)) end):gsub("&#x(%x+);", function(n) return utf8char(tonumber(n, 16)) end)
  title = title:gsub("&amp;", "&"):gsub("&quot;", '"'):gsub("&lt;", "<"):gsub("&gt;", ">")
  io.write(toLatin(title):sub(1, 100), "\n", arg[3], "\n", out:find("<h1", 1, true) and "" or "<h2>" .. esc(title) .. "</h2>", out, "\n")
end
