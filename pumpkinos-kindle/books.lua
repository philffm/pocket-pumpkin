-- books.lua: the Reader app's converter. Books and KOReader's files are only read.
--   meta FILE          a KOReader metadata.<ext>.lua -> "percent<TAB>title<TAB>author" then "m<TAB>highlight" lines
--   container          (stdin: META-INF/container.xml) -> the path of the OPF
--   opf                (stdin: the OPF) -> "t<TAB>title", "a<TAB>author", "s<TAB>href" in reading order
--   html | txt | md    (stdin) -> the text in Windows-1252; a heading is a line starting with byte 1; a picture is a line
--                      "byte 3, id, width, height" (html EPUB-FILE CHAPTER-PATH makes it: the picture is taken out of the
--                      EPUB and made small by imgdither into CACHE/i<id>; settings come from BOOKS_* environment variables)
--   split DIR          (stdin: that text, byte 12 between chapters) -> DIR/c1.txt ..; "c<TAB>start" for each piece,
--                      "h<TAB>offset<TAB>heading" for the chapter list, "l<TAB>length"
--   koback FILE XPOINTER FRACTION   writes where you read to into KOReader's notes FILE (last_xpointer, percent_finished): only
--                      those two lines are changed, in the text of the file; the result must parse and hold the same keys,
--                      or nothing is written. Prints "ok", or "skip: why".
-- Lua 5.1 (the Kindle's).
local mode, arg2 = arg[1], arg[2]

local function utf8char(u)
  if u < 128 then return string.char(u) end
  if u < 2048 then return string.char(192 + math.floor(u / 64), 128 + u % 64) end
  if u < 65536 then return string.char(224 + math.floor(u / 4096), 128 + math.floor(u / 64) % 64, 128 + u % 64) end
  if u < 1114112 then return string.char(240 + math.floor(u / 262144), 128 + math.floor(u / 4096) % 64, 128 + math.floor(u / 64) % 64, 128 + u % 64) end
  return "?"
end
local U8 = os.getenv("BOOKS_UTF8") == "1"   -- the app shows UTF-8 (Unicode plugin): keep the text as it is
local win = { [8364] = 128, [8218] = 130, [402] = 131, [8222] = 132, [8230] = 133, [8224] = 134, [8225] = 135, [710] = 136,
  [8240] = 137, [352] = 138, [8249] = 139, [338] = 140, [381] = 142, [8216] = 145, [8217] = 146, [8220] = 147, [8221] = 148,
  [8226] = 149, [8211] = 150, [8212] = 151, [732] = 152, [8482] = 153, [353] = 154, [8250] = 155, [339] = 156, [382] = 158, [376] = 159,
  [8208] = 45, [8209] = 45, [8210] = 150, [8213] = 151, [8722] = 45, [160] = 32, [8201] = 32, [8202] = 32, [8239] = 32,
  [173] = false, [8203] = false, [65279] = false }
local emoji = (pcall(require, "emoji") and require("emoji")) or function() end   -- emoji.lua: text for emoji
local function palm_u8(t)   -- UTF-8 stays; emoji become the plugin's pictures (or a word), joiners and soft hyphens go, beyond the BMP only emoji have a font
  return (tostring(t or ""):gsub("[\226\239-\247][\128-\191]*", function(c)
    local b, n = c:byte(1), #c
    local v = (b >= 240 and n == 4) and (b - 240) * 262144 + (c:byte(2) - 128) * 4096 + (c:byte(3) - 128) * 64 + (c:byte(4) - 128)
           or (b >= 224 and b < 240 and n == 3) and (b - 224) * 4096 + (c:byte(2) - 128) * 64 + (c:byte(3) - 128) or nil
    if not v then return b >= 240 and "?" or c end
    if win[v] == false then return "" end
    local e = emoji(v, true)
    if e then return e end
    return v >= 0x10000 and "?" or c
  end):gsub("\194\173", ""))
end
local function palm(t)   -- UTF-8 -> Windows-1252 (or kept as UTF-8)
  if U8 then return palm_u8(t) end
  return (tostring(t or ""):gsub("[\192-\255][\128-\191]*", function(ch)
    local b = { ch:byte(1, -1) }
    local u = b[1] % (#b == 2 and 32 or #b == 3 and 16 or 8)
    for i = 2, #b do u = u * 64 + b[i] % 64 end
    local w = win[u]
    if w == false then return "" end
    if w then return string.char(w) end
    if u >= 160 and u < 256 then return string.char(u) end
    return emoji(u) or "?"
  end))
end
local high = {}   -- Windows-1252 bytes 128-159 -> Unicode
for i, u in ipairs({ 8364, 0, 8218, 402, 8222, 8230, 8224, 8225, 710, 8240, 352, 8249, 338, 0, 381, 0, 0, 8216, 8217, 8220, 8221, 8226,
                     8211, 8212, 732, 8482, 353, 8250, 339, 0, 382, 376 }) do if u > 0 then high[127 + i] = u end end
local function field(t) return (palm(t):gsub("[\1-\31|]", " "):gsub("^ +", ""):gsub(" +$", "")) end

local named = { amp = 38, lt = 60, gt = 62, quot = 34, apos = 39, ndash = 8211, mdash = 8212, hellip = 8230, lsquo = 8216,
  rsquo = 8217, sbquo = 8218, ldquo = 8220, rdquo = 8221, bdquo = 8222, bull = 8226, euro = 8364, trade = 8482, OElig = 338,
  oelig = 339, Scaron = 352, scaron = 353, lsaquo = 8249, rsaquo = 8250, thinsp = 8201, ensp = 32, emsp = 32 }
do   -- the Latin-1 names, in the order of their codes from 160
  local u = 160
  for n in ([[nbsp iexcl cent pound curren yen brvbar sect uml copy ordf laquo not shy reg macr deg plusmn sup2 sup3 acute
    micro para middot cedil sup1 ordm raquo frac14 frac12 frac34 iquest Agrave Aacute Acirc Atilde Auml Aring AElig
    Ccedil Egrave Eacute Ecirc Euml Igrave Iacute Icirc Iuml ETH Ntilde Ograve Oacute Ocirc Otilde Ouml times Oslash
    Ugrave Uacute Ucirc Uuml Yacute THORN szlig agrave aacute acirc atilde auml aring aelig ccedil egrave eacute ecirc
    euml igrave iacute icirc iuml eth ntilde ograve oacute ocirc otilde ouml divide oslash ugrave uacute ucirc uuml
    yacute thorn yuml]]):gmatch("%S+") do named[n] = u; u = u + 1 end
end
local function entities(t)
  return (t:gsub("&(#?)([xX]?)(%w+);", function(hash, x, w)
    local u
    if hash == "#" then u = tonumber(w, x ~= "" and 16 or 10) else u = named[x .. w] end
    return u and utf8char(u) or " "
  end))
end

local function attrof(tag, name) return tag:match("%s" .. name .. '%s*=%s*"([^"]*)"') or tag:match("%s" .. name .. "%s*=%s*'([^']*)'") end
local function shq(t) return "'" .. t:gsub("'", "'\\''") .. "'" end
local function pdec(t) return (t:gsub("%%(%x%x)", function(h) return string.char(tonumber(h, 16)) end)) end
local function norm(path)   -- a/b/../c -> a/c
  local out = {}
  for part in path:gmatch("[^/]+") do
    if part == ".." then out[#out] = nil elseif part ~= "." then out[#out + 1] = part end
  end
  return table.concat(out, "/")
end
-- a picture of the book: the line for it, or "" (not a picture we can use, or Pictures are off)
local ctx   -- set for html with an EPUB: { epub, dir, cache, unzip, tool, w, h, bits }
local function picture(src, alt)
  local line = ""
  if alt and alt:find("%S") then line = "\n[" .. alt:gsub("[\n\1-\31]", " "):sub(1, 80) .. "]\n" end
  if not ctx or ctx.bits == "0" or not src or src:find("^%a[%w+.-]*:") then return line end
  local zp = norm(ctx.dir .. pdec((entities(src):gsub("#.*", ""))))
  local h = 5381
  for i = 1, #zp do h = (h * 33 + zp:byte(i)) % 4294967296 end
  local id = string.format("%x", h)
  local out = ctx.cache .. "/i" .. id
  local f = io.open(out, "rb")
  if not f then
    local tmp = ctx.cache .. "/.in"
    os.execute(ctx.unzip .. " -p " .. shq(ctx.epub) .. " " .. shq((zp:gsub("[%[%]*?\\]", "\\%0"))) .. " > " .. shq(tmp) .. " 2>/dev/null")
    local pr = io.popen(shq(ctx.tool) .. " " .. shq(tmp) .. " " .. shq(out) .. " " .. ctx.w .. " " .. ctx.h .. " " .. ctx.bits .. " 2>/dev/null")
    if pr then pr:read("*l"); pr:close() end
    os.remove(tmp)
    f = io.open(out, "rb")
  end
  if not f then return line end
  local hd = f:read(10); f:close()
  if not hd or #hd < 10 or hd:sub(1, 4) ~= "KIM1" then os.remove(out); return line end
  local w, ht = hd:byte(5) * 256 + hd:byte(6), hd:byte(7) * 256 + hd:byte(8)
  if w < 24 or ht < 24 then os.remove(out); return "" end   -- a bullet, a rule, a spacer
  return "\n\3" .. id .. " " .. w .. " " .. ht .. "\n"
end

local function html(s)
  s = s:gsub("^\239\187\191", "")
  if s:find('charset=["\']?[Ii][Ss][Oo]%-8859') or s:find('charset=["\']?[Ww]indows%-125') or s:find('encoding=["\'][Ii][Ss][Oo]%-8859') then
    s = s:gsub("[\128-\255]", function(c) local b = c:byte(); return utf8char(b) end)
  end
  s = s:gsub("<!%-%-.-%-%->", ""):gsub("<(/?)(%a[%w:]*)", function(a, n) return "<" .. a .. n:lower() end)
  s = s:gsub("<svg[%s>].-</svg%s*>", function(b)   -- a cover is often an svg with one image
    local tag = b:match("<image[%s/][^>]*>")
    local src = tag and (attrof(tag, "xlink:href") or attrof(tag, "href"))
    return src and ('<img src="' .. src .. '">') or " "
  end)
  for _, t in ipairs({ "head", "script", "style", "svg" }) do
    s = s:gsub("<" .. t .. "[%s>].-</" .. t .. "%s*>", " "):gsub("<" .. t .. ">.-</" .. t .. "%s*>", " ")
  end
  s = s:gsub("<[?!][^>]*>", ""):gsub("[\1-\32]+", " ")
  s = s:gsub("<h[1-6][^>]*>", "\n\1"):gsub("</h[1-6]%s*>", "\n")
  s = s:gsub("<li[%s>/][^>]*>", "\n\226\128\162 "):gsub("<li>", "\n\226\128\162 ")
  s = s:gsub("<img[%s/][^>]*>", function(tag) return picture(attrof(tag, "src"), attrof(tag, "alt")) end)
  local block = { p = true, div = true, br = true, tr = true, blockquote = true, section = true, article = true, table = true,
    ul = true, ol = true, li = true, hr = true, dt = true, dd = true, pre = true, figure = true, figcaption = true, body = true }
  s = s:gsub("</?([%a][%w:]*)[^>]*>", function(n) return block[n] and "\n" or "" end)
  s = palm(entities(s))
  s = s:gsub(" *\n[ \n]*", "\n"):gsub("  +", " "):gsub("\1 +", "\1")
  s = s:gsub("\n\1\n", "\n"):gsub("^[ \n]+", ""):gsub("[ \n]+$", "")
  return s
end

local function txt(s)
  s = s:gsub("^\239\187\191", ""):gsub("\r\n", "\n"):gsub("\r", "\n"):gsub("\t", " "):gsub("[%z\1-\8\11-\31]", "")
  local rest = s:gsub("[\194-\223][\128-\191]", ""):gsub("[\224-\239][\128-\191][\128-\191]", "")
    :gsub("[\240-\244][\128-\191][\128-\191][\128-\191]", "")
  if not rest:find("[\128-\255]") then s = palm(s)   -- UTF-8
  elseif U8 then s = s:gsub("[\128-\255]", function(c) local b = c:byte(); return utf8char(high[b] or b) end)   -- Windows-1252: to UTF-8
  end   -- else it is Windows-1252 already, as the app wants it
  local _, lines = s:gsub("\n", "")
  local _, blank = s:gsub("\n *\n", "")
  if blank > lines / 40 and #s / (lines + 1) < 80 then   -- wrapped by hand: join the lines of a paragraph
    s = s:gsub("\n *\n[ \n]*", "\2"):gsub(" *\n *", " "):gsub("\2", "\n")
  end
  return (s:gsub("\n\n\n+", "\n\n"):gsub("^[ \n]+", ""):gsub("[ \n]+$", ""))
end

local SIZE = 30000
local function split(s, dir)
  local out, toc, pos, start, n = {}, {}, 1, 0, 0
  local buf = {}
  local size = 0
  local spine = {}   -- the text offset where each chapter after the first starts (a byte 12 ends one): DIR/spine, for koback
  local function flush()
    if size == 0 then return end
    n = n + 1
    local f = assert(io.open(dir .. "/c" .. n .. ".txt", "w"))
    f:write(table.concat(buf)); f:close()
    out[#out + 1] = "c\t" .. start
    start = start + size
    buf, size = {}, 0
  end
  while pos <= #s do
    local i = s:find("[\n\12]", pos)
    local line = s:sub(pos, i and i - 1 or #s)
    local mark = i and s:sub(i, i) or ""
    pos = i and i + 1 or #s + 1
    while #line > SIZE - 2 do   -- a paragraph longer than a piece: cut at a space
      flush()
      local cut = line:sub(1, SIZE - 2):match(".*() ") or SIZE - 2
      while cut > 1 and line:byte(cut + 1) and line:byte(cut + 1) >= 128 and line:byte(cut + 1) < 192 do cut = cut - 1 end   -- not inside a UTF-8 character
      buf, size = { line:sub(1, cut) }, cut
      line = line:sub(cut + 1)
    end
    if size + #line + 1 > SIZE then flush() end
    if (line:byte() == 1 or line:byte() == 8) and #toc < 100 and #line > 1 then toc[#toc + 1] = "h\t" .. (start + size) .. "\t" .. line:sub(2, 60) end
    if #line > 0 then buf[#buf + 1] = line; buf[#buf + 1] = "\n"; size = size + #line + 1 end
    if mark == "\12" then spine[#spine + 1] = start + size end
    if mark == "\12" and size > 4000 then flush() end   -- a chapter starts a new piece, unless tiny
  end
  flush()
  do local sf = io.open(dir .. "/spine", "w"); if sf then sf:write(table.concat(spine, "\n"), #spine > 0 and "\n" or ""); sf:close() end end
  for _, l in ipairs(out) do io.write(l, "\n") end
  for _, l in ipairs(toc) do io.write(l, "\n") end
  io.write("l\t", start, "\n")
end

-- Markdown (a .md file, as the user's guide is written). One line of the text is one kind of thing; its first byte says which:
--   byte 1  a heading (# ...)           byte 8  a chapter opener ("# 2. Home": a number, a dot, the title)
--   byte 5  a link line: a list item or paragraph that is only [text](#heading); it shows the heading's own text
--   byte 6  a note (> [!TIP], > [!NOTE], > [!CAUTION], or > **Tip**): the word, then the text
--   byte 7  an app button: [Open Clock](app:Clock), alone or after a few words: "text<TAB>label<TAB>App name"
--   byte 3  a picture: ![Figure 1-1 The Home screen](dir/home.png) (the file next to the .md, made small and dithered like an
--           EPUB's pictures); the alt text follows as a caption (byte 2: a centred line)
--   byte 2  a centred line: a paragraph that starts with "~ "     byte 4  a letter bar of the index (#### A)
--   byte 11 a key row: a table row whose first cell is `code`: `Cmd`+`Tab` | what it does -> "Cmd + Tab<TAB>what it does"
--   byte 19 + number an answer line (___ in the file)   byte 18 a spacer (air between blocks)     byte 14 a page break: <!-- page -->     byte 15 a centred big heading (~# text)
--   byte 16/17 a step with an open / ticked box (- [ ] text, - [x] text): a tap ticks it (while the book is open)
-- Also: - [ ] and - [x] keep their boxes; **bold**, *italic*, `code` and other links lose their marks; other tables
-- become "a - b" lines; a picture the tool can't make is "[alt]".
local function md(s, dir)
  local answers = 0
  s = s:gsub("^\239\187\191", ""):gsub("\r\n", "\n"):gsub("\r", "\n"):gsub("\t", "    "):gsub("[%z\1-\8\11-\31]", "")
  local function slug(t) return (t:lower():gsub("[^%w%s%-]", ""):gsub("%s+", "-")) end
  local function inline(t)
    t = t:gsub("!%[([^%]]*)%]%b()", "[%1]"):gsub("%[([^%]]*)%]%b()", "%1")
    t = t:gsub("%*%*([^*]+)%*%*", "%1"):gsub("__([^_]+)__", "%1"):gsub("%*([^*]+)%*", "%1"):gsub("`([^`]*)`", "%1")
    return (t:gsub("^%s+", ""):gsub("%s+$", ""))
  end
  local heads, fence = {}, false
  for line in (s .. "\n"):gmatch("([^\n]*)\n") do
    if line:match("^```") then fence = not fence end
    local h = not fence and line:match("^#+%s+(.-)%s*#*%s*$")
    if h then heads[slug(inline(h))] = inline(h) end
  end
  local out, para, quote, code = {}, {}, false, false
  local function flush()
    if #para > 0 then out[#out + 1] = (quote and "\6" or "") .. table.concat(para, " "); para = {} end
  end
  local function linkLine(t)   -- "[text](#heading)" and nothing else: the line, or nil
    local target = t:match("^%[[^%]]*%]%(#([^)]*)%)%s*$")
    local h = target and heads[target:lower()]
    local label = inline(t:match("^%[([^%]]*)%]") or "")
    return h and ("\5" .. ((label ~= "" and label ~= h) and (label .. "\t" .. h) or h)) or nil
  end
  local function appLine(t)   -- "words [label](app:Name)": the button line, or nil
    local before, label, name, after = t:match("^(.-)%[([^%]]*)%]%(app:([^)]*)%)(.*)$")
    if not name or after:find("%S") then return nil end
    return "\7" .. inline(before) .. "\t" .. inline(label) .. "\t" .. name
  end
  local function pic(alt, src)   -- "\n\3id w h" + caption, or the alt text as a line
    local cap = alt:find("%S") and ("\2" .. inline(alt)) or nil
    local tool, cache = os.getenv("BOOKS_TOOL"), os.getenv("BOOKS_CACHE")
    local bits = os.getenv("BOOKS_IMGBITS") or "1"
    if not (tool and cache and dir and bits ~= "0") or src:find("^%a[%w+.-]*:") then return cap and ("[" .. inline(alt) .. "]") or nil end
    local path = src:sub(1, 1) == "/" and src or (dir .. "/" .. src)
    local h = 5381
    for i = 1, #path do h = (h * 33 + path:byte(i)) % 4294967296 end
    local id = string.format("%x", h)
    local o = cache .. "/i" .. id
    local f = io.open(o, "rb")
    if not f then
      local pr = io.popen(shq(tool) .. " " .. shq(path) .. " " .. shq(o) .. " " .. (os.getenv("BOOKS_IMGW") or "370") .. " " .. (os.getenv("BOOKS_IMGH") or "330") .. " " .. bits .. " 2>/dev/null")
      if pr then pr:read("*l"); pr:close() end
      f = io.open(o, "rb")
    end
    if not f then return cap and ("[" .. inline(alt) .. "]") or nil end
    local hd = f:read(10); f:close()
    if not hd or #hd < 10 or hd:sub(1, 4) ~= "KIM1" then os.remove(o); return cap and ("[" .. inline(alt) .. "]") or nil end
    local line = "\3" .. id .. " " .. (hd:byte(5) * 256 + hd:byte(6)) .. " " .. (hd:byte(7) * 256 + hd:byte(8))
    return cap and (line .. "\n" .. cap) or line
  end
  for line in (s .. "\n"):gmatch("([^\n]*)\n") do
    if line:match("^```") then flush(); code = not code
    elseif code then out[#out + 1] = line
    elseif line:match("^%s*$") then flush(); quote = false
    elseif line:match("^<!%-%-%s*page%s*%-%->") then flush(); quote = false; out[#out + 1] = "\14"
    elseif line:match("^____*%s*[^_%s]?.-$") and line:match("^_+") and #line:match("^_+") >= 3 then   -- an answer line, numbered in its book; the words after it: chip|title of the form
      flush(); quote = false; answers = answers + 1
      local words = line:gsub("^_+%s*", ""):gsub("%s+$", "")
      local chip, ttl = words:match("^([^|]*)|?(.*)$")
      out[#out + 1] = "\19" .. answers .. (chip ~= "" and ("\t" .. chip .. "\t" .. ttl) or "")
    elseif line:match("^#### ") then flush(); quote = false; out[#out + 1] = "\4" .. inline(line:match("^####%s+(.-)%s*$"))
    elseif line:match("^#+%s") then
      flush(); quote = false
      local t = inline(line:match("^#+%s+(.-)%s*#*%s*$") or "")
      out[#out + 1] = (line:match("^# ") and t:match("^%d+%.%s") and "\8" or "\1") .. t
    elseif line:match("^%-%-%-+%s*$") or line:match("^%*%*%*+%s*$") then flush(); out[#out + 1] = "* * *"
    elseif line:match("^%s*|") then
      flush()
      if not line:match("^%s*|[%s%-:|]+$") then
        local raw, cells = {}, {}
        for c in (line:gsub("^%s*|", ""):gsub("|%s*$", "") .. "|"):gmatch("([^|]*)|") do raw[#raw + 1] = c; cells[#cells + 1] = inline(c) end
        if not table.concat(cells):find("%S") then
        elseif raw[1] and raw[1]:match("^%s*`") and #cells >= 2 then
          local keys = raw[1]:gsub("`([^`]*)`", "%1"):gsub("%s*%+%s*", " + "):gsub("^%s+", ""):gsub("%s+$", "")
          out[#out + 1] = "\11" .. keys .. "\t" .. table.concat(cells, " - ", 2)
        else
          out[#out + 1] = table.concat(cells, " - ")
        end
      end
    elseif line:match("^>") then
      local c = line:gsub("^>%s?", "")
      if not quote then flush(); quote = true end
      local kind = c:match("^%[!(%u+)%]%s*$")
      if kind then para[#para + 1] = kind .. ":" elseif c:match("%S") then para[#para + 1] = inline(c) else flush() quote = true end
    elseif line:match("^%s*[%-%*%+]%s+") then
      flush(); quote = false
      local t = line:gsub("^%s*[%-%*%+]%s+", "")
      local box, rest = t:match("^%[([ xX])%]%s+(.*)$")
      out[#out + 1] = linkLine(t) or appLine(t) or (box and ((box == " " and "\16" or "\17") .. inline(rest))) or ("\226\128\162 " .. inline(t))
    elseif line:match("^%s*%d+[%.%)]%s+") then
      flush(); quote = false
      local n, t = line:match("^%s*(%d+)[%.%)]%s+(.*)$")
      out[#out + 1] = linkLine(t) or appLine(t) or (n .. ". " .. inline(t))
    else
      local t = line:gsub("^%s+", "")
      local alt, src = t:match("^!%[([^%]]*)%]%(([^)%s]+)[^)]*%)%s*$")
      local l = linkLine(t) or appLine(t)
      if alt then flush(); quote = false; local pl = pic(alt, src); if pl then out[#out + 1] = pl end
      elseif l then flush(); quote = false; out[#out + 1] = l
      elseif t:match("^~#%s") then flush(); quote = false; out[#out + 1] = "\15" .. inline(t:sub(4))
      elseif t:match("^~%s") then flush(); quote = false; out[#out + 1] = "\2" .. inline(t:sub(3))
      else para[#para + 1] = inline(t) end
    end
  end
  flush()
  -- air between the blocks: a spacer line (byte 18) where one kind of block meets another, and between two paragraphs;
  -- none after a heading, around a page break, between a picture and its caption, or inside a list, a run of links, steps or keys
  local function kind(l)
    local b = l:byte()
    if b == 1 or b == 8 or b == 15 then return "head" elseif b == 4 then return "bar" elseif b == 3 then return "pic"
    elseif b == 2 then return "ctr" elseif b == 5 then return "link" elseif b == 6 then return "note" elseif b == 7 then return "app"
    elseif b == 11 then return "key" elseif b == 19 then return "ans" elseif b == 14 then return "brk" elseif b == 16 or b == 17 then return "step"
    elseif l:find("^\226\128\162 ") or l:find("^%d+%. ") then return "list" end
    return "para"
  end
  local spaced = {}
  for i, l in ipairs(out) do
    local a = spaced[#spaced]
    if a then
      local ka, kb = kind(a), kind(l)
      local gap = ka ~= "head" and ka ~= "bar" and ka ~= "brk" and kb ~= "brk" and ka ~= "spc"
        and not (ka == "pic" and kb == "ctr") and (ka ~= kb or ka == "para" or ka == "note")
      if gap and not (ka == "ctr" and kb == "ctr") then spaced[#spaced + 1] = "\18" end
    end
    spaced[#spaced + 1] = l
  end
  return palm(table.concat(spaced, "\n")) .. "\n"
end

local function load_meta(path)
  local f = io.open(path, "rb")
  if not f then return nil end
  local code = f:read("*a"); f:close()
  if code:byte() == 27 then return nil end   -- compiled code is not KOReader's and can't be boxed in
  local chunk = loadstring(code)
  if not chunk then return nil end
  setfenv(chunk, {})
  local ok, t = pcall(chunk)
  return ok and type(t) == "table" and t or nil
end

local function meta(path, out)   -- false when the file is not a KOReader table we can read
  local t = load_meta(path)
  if not t then return false end
  local p = type(t.doc_props) == "table" and t.doc_props or {}
  local pct = tonumber(t.percent_finished)
  out:write(pct and string.format("%.4f", math.max(0, math.min(1, pct))) or "-", "\t", field(p.title or ""):sub(1, 60), "\t",
    field((tostring(p.authors or ""):gsub("\n.*", ""))):sub(1, 40), "\n")
  local n = 0
  for _, a in ipairs(type(t.annotations) == "table" and t.annotations or {}) do
    if type(a) == "table" and a.drawer and type(a.text) == "string" and n < 200 then
      for part in a.text:gmatch("[^\n]+") do
        local m = field(part)
        if #m > 3 then out:write("m\t", m:sub(1, 300), "\n"); n = n + 1 end
      end
    end
  end
  return true
end

if mode == "meta" then os.exit(meta(arg2, io.stdout) and 0 or 1) end
if mode == "metas" then   -- stdin: "OUT<TAB>SIDECAR" lines; each OUT gets what "meta SIDECAR" prints, or is removed (one Lua for all)
  for l in io.lines() do
    local out, path = l:match("^([^\t]+)\t(.+)$")
    if out then
      local ok, f = false, io.open(out .. ".part", "wb")
      if f then ok = meta(path, f); f:close() end
      -- a note we can't read is remembered as such (OUT.bad), so it is not read again until it changes
      if ok then os.rename(out .. ".part", out); os.remove(out .. ".bad")
      else os.remove(out .. ".part"); os.remove(out); f = io.open(out .. ".bad", "w"); if f then f:close() end end
    end
  end
  os.exit(0)
end
if mode == "names" then   -- stdin: book paths; stdout: for each, the title made from its file name, one a line
  -- the same as  printf %s "$name" | tr '_|' '  ' | lua books.lua txt  for each one (txt looks at one name at a time)
  for l in io.lines() do
    local name = l:match("[^/]*$")
    name = name:match("^(.*)%.[^.]*$") or name
    io.write((txt((name:gsub("[_|]", " ")))):gsub("\n", " "), "\n")
  end
  os.exit(0)
end

local s = io.read("*a")
if mode == "container" then
  local path = s:match('full%-path%s*=%s*"([^"]*)"') or s:match("full%-path%s*=%s*'([^']*)'")
  if not path then os.exit(1) end
  io.write(entities(path), "\n")
elseif mode == "opf" then
  s = s:gsub("<!%-%-.-%-%->", "")
  local function attr(tag, name) return tag:match("%s" .. name .. '%s*=%s*"([^"]*)"') or tag:match("%s" .. name .. "%s*=%s*'([^']*)'") end
  local title, who = s:match("<dc:title[^>]*>([^<]*)"), s:match("<dc:creator[^>]*>([^<]*)")
  io.write("t\t", field(entities(title or "")):sub(1, 60), "\n", "a\t", field(entities(who or "")):sub(1, 40), "\n")
  local items, coverHref = {}, nil
  for tag in s:gmatch("<[%w]*:?item%s[^>]*>") do
    local id, href = attr(tag, "id"), attr(tag, "href")
    if id and href then items[id] = href end
    if href and (attr(tag, "properties") or ""):find("cover%-image") then coverHref = href end   -- EPUB 3
  end
  if not coverHref then   -- EPUB 2: <meta name="cover" content="the id of an item"/>
    for tag in s:gmatch("<meta%s[^>]*>") do
      if attr(tag, "name") == "cover" and items[attr(tag, "content") or ""] then coverHref = items[attr(tag, "content")] end
    end
  end
  if coverHref then   -- the cover: "c<TAB>href" (books.sh makes the lock screen picture of it)
    io.write("c\t", (entities(coverHref):gsub("#.*", ""):gsub("%%(%x%x)", function(h) return string.char(tonumber(h, 16)) end)), "\n")
  end
  for tag in s:gmatch("<[%w]*:?itemref%s[^>]*>") do
    local href = items[attr(tag, "idref") or ""]
    if href then
      href = entities(href):gsub("#.*", ""):gsub("%%(%x%x)", function(h) return string.char(tonumber(h, 16)) end)
      io.write("s\t", href, "\n")
    end
  end
elseif mode == "html" then
  if arg2 and os.getenv("BOOKS_TOOL") then   -- an EPUB chapter: its pictures come out of the book
    local cp = arg[3] or ""
    ctx = { epub = arg2, dir = (cp:match("^(.*/)") or ""), cache = os.getenv("BOOKS_CACHE"), unzip = os.getenv("BOOKS_UNZIP"),
      tool = os.getenv("BOOKS_TOOL"), w = os.getenv("BOOKS_IMGW") or "370", h = os.getenv("BOOKS_IMGH") or "330",
      bits = os.getenv("BOOKS_IMGBITS") or "1" }
  end
  io.write(html(s))
elseif mode == "opds" then   -- a Project Gutenberg OPDS list (books.sh find): "id|title|author" lines
  for e in s:gmatch("<entry>(.-)</entry>") do
    local id = e:match("<id>[^<]-/ebooks/(%d+)%.opds</id>")
    local title = e:match("<title>(.-)</title>")
    local who = e:match("<content[^>]*>(.-)</content>") or ""
    if id and title then io.write(id, "|", field(entities(title)), "|", field(entities(who)), "\n") end
  end
elseif mode == "feed" then   -- any OPDS catalogue (books.sh opds): arg2 is the feed's own address. Lines:
  -- "f|url|title|" a folder, "b|url|title|author" an EPUB, "n|url||" the next page, "s|url|type|" how it is searched
  local base = arg2 or ""
  local origin = base:match("^(https?://[^/?#]+)") or ""
  local function resolve(h)
    h = entities(h):gsub("#.*", "")
    if h:match("^%a[%w+.-]*:") then if not h:match("^https?://") then return nil end
    elseif h:sub(1, 2) == "//" then h = (base:match("^(https?:)") or "") .. h
    elseif h:sub(1, 1) == "/" then h = origin .. h
    elseif h:sub(1, 1) == "?" then h = base:gsub("[?#].*", "") .. h
    else local d = base:gsub("[?#].*", ""); d = d:match("^(https?://.*/)") or (d .. "/"); h = d .. h end
    return (h:gsub("[%c |]", function(c) return string.format("%%%02X", c:byte()) end))
  end
  local function links(x)
    local t = {}
    for tag in x:gmatch("<link%s[^>]*>") do
      local h = attrof(tag, "href")
      if h then t[#t + 1] = { href = h, rel = attrof(tag, "rel") or "", type = attrof(tag, "type") or "" } end
    end
    return t
  end
  if not s:match("<feed[%s>]") then os.exit(1) end
  for _, l in ipairs(links((s:gsub("<entry[%s>].-</entry>", "")))) do
    local u = resolve(l.href)
    if u and l.rel == "next" then io.write("n|", u, "||\n")
    elseif u and l.rel == "search" then io.write("s|", u, "|", l.type:match("opensearchdescription") and "osd" or "url", "|\n") end
  end
  local n = 0
  for e in s:gmatch("<entry[%s>](.-)</entry>") do
    local title = field(entities(e:match("<title[^>]*>(.-)</title>") or ""))
    local who = field(entities(e:match("<author>.-<name>(.-)</name>") or ""))
    local book, folder
    for _, l in ipairs(links(e)) do
      if l.rel:match("opds%-spec%.org/acquisition") and l.type:match("^application/epub") then book = book or l.href
      elseif l.type:match("atom%+xml") or l.type:match("profile=opds%-catalog") then folder = folder or l.href end
    end
    local u = resolve(book or folder or "")
    if (book or folder) and u and title ~= "" and n < 76 then
      n = n + 1
      io.write(book and "b|" or "f|", u, "|", title:sub(1, 90), "|", book and who:sub(1, 60) or "", "\n")
    end
  end
elseif mode == "osd" then   -- an OpenSearch description: the address that answers with a feed
  for tag in s:gmatch("<Url%s[^>]*>") do
    local t, ty = attrof(tag, "template"), attrof(tag, "type") or ""
    if t and ty:match("atom") then io.write((entities(t)), "\n") break end
  end
elseif mode == "txt" then io.write(txt(s))
elseif mode == "md" then io.write(md(s, arg2))
elseif mode == "split" then split(s, arg2)
elseif mode == "koback" then
  local path, xp, frac = arg[2], arg[3] or "", tonumber(arg[4] or "")
  local function say(t) io.write(t, "\n") os.exit(0) end
  if not path or not frac or not xp:match("^/body/DocFragment%[%d+%]/body$") then say("skip: bad arguments") end
  local f = io.open(path, "rb")
  if not f then say("skip: no notes file") end
  local code = f:read("*a"); f:close()
  if #code > 3000000 or code:byte() == 27 then say("skip: not a notes file we write") end
  local before = load_meta(path)
  if not before then say("skip: the notes file does not parse") end
  local nkeys = 0
  for _ in pairs(before) do nkeys = nkeys + 1 end
  local fr = string.format("%.15g", frac)
  local out, n1 = code:gsub('(%["last_xpointer"%]%s*=%s*)"[^"]*"', function(a) return a .. '"' .. xp .. '"' end, 1)
  local n2
  out, n2 = out:gsub('(%["percent_finished"%]%s*=%s*)[%d%.eE+%-]+', function(a) return a .. fr end, 1)
  local added = 0
  if n1 == 0 or n2 == 0 then   -- a key that is not there yet: put it before the table's last }
    local close = out:match(".*()}")
    if not close then say("skip: no closing brace") end
    local add = ""
    if n1 == 0 then add = add .. '    ["last_xpointer"] = "' .. xp .. '",\n'; added = added + 1 end
    if n2 == 0 then add = add .. '    ["percent_finished"] = ' .. fr .. ',\n'; added = added + 1 end
    out = out:sub(1, close - 1) .. add .. out:sub(close)
  end
  local tmp = path .. ".pumpkin.tmp"
  local w = io.open(tmp, "wb")
  if not w then say("skip: can't write beside the notes file") end
  w:write(out); w:close()
  local after = load_meta(tmp)
  local ok = after and after.last_xpointer == xp and math.abs((after.percent_finished or -1) - tonumber(fr)) < 1e-9
  if ok then local c = 0; for _ in pairs(after) do c = c + 1 end; ok = c == nkeys + added end
  if not ok then os.remove(tmp); say("skip: the result did not check out") end
  if not os.rename(tmp, path) then os.remove(tmp); say("skip: could not put it in place") end
  say("ok")
else os.exit(2) end
