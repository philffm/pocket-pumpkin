-- pdftext.lua: the text of a PDF for the Reader (books.sh). No library: the file is read as it is.
--   lua pdftext.lua FILE [TITLEFILE]      the text on stdout (UTF-8, paragraphs separated by a blank line)
--   exit status: 0 text, 1 unreadable, 2 protected (encrypted), 3 no text in it (a scan, only pictures)
-- What it does: finds every object (also those inside object streams), follows Root > Pages > Kids for the page order,
-- inflates the content streams (FlateDecode, with gzip, which is on the Kindle and on the Mac), reads the text operators
-- (Tj TJ ' " Td TD T* Tm) and turns the character codes into Unicode with each font's ToUnicode table, or as Windows-1252 when
-- there is none. Lines of one paragraph are joined and words broken by a hyphen at the end of a line are put together again.
-- What it cannot do: scanned pages (pictures), text in fonts without ToUnicode and with an odd encoding (it reads wrong),
-- columns (read in the order the file draws them), protected files. A best effort, for reading, not for copying a layout.
local args = { ... }
local path, titlefile = args[1], args[2]
local floor, char, byte, find, sub, gsub = math.floor, string.char, string.byte, string.find, string.sub, string.gsub
local unpack = unpack or table.unpack

local function fail(code, why) io.stderr:write("pdftext: " .. why .. "\n"); os.exit(code) end
local f = io.open(path or "", "rb")
if not f then fail(1, "cannot open") end
local data = f:read("*a"); f:close()
if #data < 100 or sub(data, 1, 5) ~= "%PDF-" and not find(sub(data, 1, 1024), "%%PDF-") then fail(1, "not a PDF") end

local function u8(c)
  if c < 128 then return char(c) end
  if c < 2048 then return char(192 + floor(c / 64), 128 + c % 64) end
  if c < 65536 then return char(224 + floor(c / 4096), 128 + floor(c / 64) % 64, 128 + c % 64) end
  return char(240 + floor(c / 262144), 128 + floor(c / 4096) % 64, 128 + floor(c / 64) % 64, 128 + c % 64)
end
local W1252 = { [128]=8364,[130]=8218,[131]=402,[132]=8222,[133]=8230,[134]=8224,[135]=8225,[136]=710,[137]=8240,[138]=352,
  [139]=8249,[140]=338,[142]=381,[145]=8216,[146]=8217,[147]=8220,[148]=8221,[149]=8226,[150]=8211,[151]=8212,[152]=732,
  [153]=8482,[154]=353,[155]=8250,[156]=339,[158]=382,[159]=376 }
local function latin(b) return u8(W1252[b] or b) end
-- MacRomanEncoding, codes 128 to 255 (some producers write text this way): the Unicode of each
local MACU = { 196,197,199,201,209,214,220,225,224,226,228,227,229,231,233,232, 234,235,237,236,238,239,241,243,242,244,246,245,250,249,251,252,
  8224,176,162,163,167,8226,182,223,174,169,8482,180,168,8800,198,216, 8734,177,8804,8805,165,181,8706,8721,8719,960,8747,170,186,937,230,248,
  191,161,172,8730,402,8776,8710,171,187,8230,160,192,195,213,338,339, 8211,8212,8220,8221,8216,8217,247,9674,255,376,8260,8364,8249,8250,64257,64258,
  8225,183,8218,8222,8240,194,202,193,203,200,205,206,207,204,211,212, 63743,210,218,219,217,305,710,732,175,728,729,730,184,733,731,711 }
local MAC = {}
for i, c in ipairs(MACU) do MAC[127 + i] = u8(c) end

-- ---------------------------------------------------------------- inflate (zlib stream -> text), through gzip
local tmp = os.tmpname()
local function inflate(raw)
  if #raw < 3 then return "" end
  local o = io.open(tmp, "wb")
  o:write("\31\139\8\0\0\0\0\0\0\3", sub(raw, 3)); o:close()   -- gzip header + the deflate data (the 2 zlib header bytes dropped)
  local p = io.popen("gzip -dc < '" .. tmp .. "' 2>/dev/null")
  if not p then return "" end
  local out = p:read("*a") or ""; p:close()
  return out
end

-- ---------------------------------------------------------------- objects
local objs = {}   -- number -> { body = text of the dictionary (and what else is before the stream), stream = raw or nil }
local function stream_of(body, from)
  -- body: text of the object from "obj" to "endobj"; a stream follows its dictionary
  local s, e = find(body, "stream\r?\n", from or 1)
  if not s then return nil end
  local len = tonumber(body:match("/Length%s+(%d+)%s*[/>]")) or nil
  local ref = body:match("/Length%s+(%d+)%s+%d+%s+R")
  if ref and objs[tonumber(ref)] then len = tonumber(objs[tonumber(ref)].body:match("^%s*(%d+)")) end
  local ends = find(body, "endstream", e + 1, true)
  local raw
  if len and sub(body, e + 1 + len, e + 1 + len + 12):find("^%s*endstream") then raw = sub(body, e + 1, e + len)
  else raw = sub(body, e + 1, (ends or #body + 1) - 1):gsub("\r?\n$", "") end
  return raw, sub(body, 1, s - 1)
end
local pos = 1
while true do
  local s, e, num = find(data, "(%d+)%s+%d+%s+obj%f[%A]", pos)
  if not s then break end
  local ends = find(data, "endobj", e, true)
  local body = sub(data, e + 1, (ends or #data + 1) - 1)
  local raw, dict = stream_of(body)
  objs[tonumber(num)] = { body = dict or body, stream = raw }
  pos = (ends or #data) + 6
end
if find(data, "/Encrypt%s", 1) and find(data, "/Encrypt%s+%d+%s+%d+%s+R") or find(data, "/Encrypt%s*<<") then fail(2, "encrypted") end

local function decoded(o)   -- the data of a stream object, inflated when it says FlateDecode
  if not o or not o.stream then return "" end
  if o.cache then return o.cache end
  local t
  if find(o.body, "/FlateDecode", 1, true) or find(o.body, "/Fl%f[%A]") then t = inflate(o.stream)
  elseif find(o.body, "/Filter", 1, true) then t = ""   -- a filter that is not handled (LZW, ASCII85, images)
  else t = o.stream end
  o.cache = t
  return t
end

-- object streams (PDF 1.5): the objects inside are the same as the others
for n, o in pairs(objs) do
  if o.stream and find(o.body, "/ObjStm", 1, true) then
    local first = tonumber(o.body:match("/First%s+(%d+)")) or 0
    local cnt = tonumber(o.body:match("/N%s+(%d+)")) or 0
    local t = decoded(o)
    local hdr, k, list = sub(t, 1, first), 0, {}
    for a, b in hdr:gmatch("(%d+)%s+(%d+)") do k = k + 1; if k > cnt then break end; list[#list + 1] = { tonumber(a), tonumber(b) } end
    for i, it in ipairs(list) do
      local from = first + it[2] + 1
      local to = list[i + 1] and first + list[i + 1][2] or #t
      if not objs[it[1]] then objs[it[1]] = { body = sub(t, from, to) } end
    end
  end
end

local function num_ref(s, key)   -- "/Key 12 0 R" -> 12
  local n = s:match("/" .. key .. "%s+(%d+)%s+%d+%s+R")
  return n and tonumber(n)
end
local function dict_after(s, key)   -- the << >> that follows /Key (balanced), or nil
  local a = find(s, "/" .. key .. "%s*<<")
  if not a then return nil end
  local i = find(s, "<<", a, true)
  local d, k = 0, i
  while k <= #s do
    local two = sub(s, k, k + 1)
    if two == "<<" then d = d + 1; k = k + 2 elseif two == ">>" then d = d - 1; k = k + 2; if d == 0 then return sub(s, i, k - 1) end else k = k + 1 end
  end
  return nil
end

-- ---------------------------------------------------------------- the page order
local order = {}
local seen = {}
local function walk(n, inherited)
  if not n or seen[n] or not objs[n] then return end
  seen[n] = true
  local b = objs[n].body
  local res = dict_after(b, "Resources") or (num_ref(b, "Resources") and objs[num_ref(b, "Resources")] and objs[num_ref(b, "Resources")].body) or inherited
  local kids = b:match("/Kids%s*%[(.-)%]")
  if kids and not find(b, "/Type%s*/Page%f[%A]") then
    for k in kids:gmatch("(%d+)%s+%d+%s+R") do walk(tonumber(k), res) end
  else
    order[#order + 1] = { n = n, res = res }
  end
end
local root
for n, o in pairs(objs) do if find(o.body, "/Type%s*/Catalog") then root = n end end
local pagesRoot = root and num_ref(objs[root].body, "Pages")
if pagesRoot then walk(pagesRoot, nil) end
if #order == 0 then   -- no usable tree: the pages as the file has them
  local ns = {}
  for n, o in pairs(objs) do if find(o.body, "/Type%s*/Page%f[%A]") then ns[#ns + 1] = n end end
  table.sort(ns)
  for _, n in ipairs(ns) do order[#order + 1] = { n = n, res = dict_after(objs[n].body, "Resources") } end
end
if #order == 0 then fail(1, "no pages") end

-- ---------------------------------------------------------------- fonts: ToUnicode
local fontcache = {}
local function hexnum(h) return tonumber(h, 16) or 0 end
local function utf16hex(h)   -- "0041" or "D83DDE00" -> UTF-8
  local out, i = {}, 1
  while i <= #h do
    local c = hexnum(sub(h, i, i + 3)); i = i + 4
    if c >= 0xD800 and c < 0xDC00 and i <= #h then local d = hexnum(sub(h, i, i + 3)); i = i + 4; c = 0x10000 + (c - 0xD800) * 1024 + (d - 0xDC00) end
    out[#out + 1] = u8(c)
  end
  return table.concat(out)
end
local function parse_cmap(t)
  local map, two = {}, false
  for blk in t:gmatch("beginbfchar(.-)endbfchar") do
    for a, b in blk:gmatch("<(%x+)>%s*<(%x+)>") do map[hexnum(a)] = utf16hex(b); if #a > 2 then two = true end end
  end
  for blk in t:gmatch("beginbfrange(.-)endbfrange") do
    for a, b, rest in blk:gmatch("<(%x+)>%s*<(%x+)>%s*(%b<>)") do
      local lo, hi, d = hexnum(a), hexnum(b), rest:sub(2, -2)
      if #a > 2 then two = true end
      local base = hexnum(sub(d, -4)); local head = sub(d, 1, -5)
      if hi - lo > 4096 then hi = lo + 4096 end
      for c = lo, hi do map[c] = utf16hex(head .. string.format("%04X", base + c - lo)) end
    end
    for a, b, arr in blk:gmatch("<(%x+)>%s*<(%x+)>%s*(%b[])") do
      local lo, c = hexnum(a), hexnum(a)
      if #a > 2 then two = true end
      for d in arr:gmatch("<(%x+)>") do map[c] = utf16hex(d); c = c + 1 end
    end
  end
  return map, two
end
local function font_of(res, name)
  if not res then return nil end
  local fd = dict_after(res, "Font")
  if not fd then local r = num_ref(res, "Font"); fd = r and objs[r] and objs[r].body end
  if not fd then return nil end
  local n = fd:match("/" .. name:gsub("[%-%.%+]", "%%%0") .. "%s+(%d+)%s+%d+%s+R")
  if not n then return nil end
  n = tonumber(n)
  if fontcache[n] then return fontcache[n] end
  local fb = objs[n] and objs[n].body or ""
  local ft = { map = nil, two = false, mac = find(fb, "/MacRomanEncoding", 1, true) ~= nil }
  local tu = num_ref(fb, "ToUnicode")
  if tu and objs[tu] then ft.map, ft.two = parse_cmap(decoded(objs[tu])) end
  if not ft.two and find(fb, "/Type0", 1, true) and find(fb, "Identity", 1, true) then ft.two = true end
  fontcache[n] = ft
  return ft
end


-- ---------------------------------------------------------------- pictures
-- With BOOKS_TOOL (imgdither), BOOKS_CACHE and BOOKS_IMGBITS set by books.sh, each image of a page becomes a picture of the book:
-- JPEGs go to imgdither as they are, FlateDecode bitmaps (gray or RGB, 8 bit, with a PNG predictor or none) are made into a BMP first.
-- The text gets a line "[[IMG:id width height]]" where the picture is drawn; books.sh turns it into the Reader's picture line.
local TOOL, CACHE, IMGBITS = os.getenv("BOOKS_TOOL"), os.getenv("BOOKS_CACHE"), os.getenv("BOOKS_IMGBITS") or "1"
local IMGW, IMGH = os.getenv("BOOKS_IMGW") or "370", os.getenv("BOOKS_IMGH") or "330"
local imgdone, nimg = {}, 0
local function le32(v) return char(v % 256, floor(v / 256) % 256, floor(v / 65536) % 256, floor(v / 16777216) % 256) end
local function bmp_of(w, h, comps, px)   -- px: the raw rows, comps 1 (gray) or 3 (RGB), no padding
  local rows, pad = {}, (4 - (w * 3) % 4) % 4
  local padding = string.rep("\0", pad)
  for y = h - 1, 0, -1 do
    local row = sub(px, y * w * comps + 1, (y + 1) * w * comps)
    local o = {}
    if comps == 1 then
      for x = 1, w do local g = sub(row, x, x); o[x] = g .. g .. g end
    else
      for x = 0, w - 1 do o[x + 1] = sub(row, x * 3 + 3, x * 3 + 3) .. sub(row, x * 3 + 2, x * 3 + 2) .. sub(row, x * 3 + 1, x * 3 + 1) end
    end
    rows[#rows + 1] = table.concat(o) .. padding
  end
  local body = table.concat(rows)
  return "BM" .. le32(54 + #body) .. "\0\0\0\0" .. le32(54) .. le32(40) .. le32(w) .. le32(h) .. "\1\0\24\0" .. le32(0) .. le32(#body) .. le32(2835) .. le32(2835) .. le32(0) .. le32(0) .. body
end
local function unpredict(t, w, comps, predictor)   -- PNG predictors 10..15: a filter byte before each row
  if predictor < 10 then return t end
  local rb = w * comps
  local out, prev = {}, string.rep("\0", rb)
  local pos = 1
  while pos + rb <= #t do
    local f = byte(t, pos); local row = {byte(t, pos + 1, pos + rb)}
    local pr = {byte(prev, 1, rb)}
    for i = 1, rb do
      local a = i > comps and row[i - comps] or 0
      local b = pr[i]
      local c = i > comps and pr[i - comps] or 0
      local v = row[i]
      if f == 1 then v = v + a elseif f == 2 then v = v + b elseif f == 3 then v = v + floor((a + b) / 2)
      elseif f == 4 then
        local pa, pb, pc = math.abs(b - c), math.abs(a - c), math.abs(a + b - 2 * c)
        v = v + ((pa <= pb and pa <= pc) and a or (pb <= pc and b or c))
      end
      row[i] = v % 256
    end
    local chunks = {}
    for i = 1, rb, 4096 do chunks[#chunks + 1] = char(unpack(row, i, math.min(i + 4095, rb))) end
    prev = table.concat(chunks); out[#out + 1] = prev
    pos = pos + rb + 1
  end
  return table.concat(out)
end
local function image_line(res, name)
  if not TOOL or not CACHE or IMGBITS == "0" or nimg >= 60 or not res then return nil end
  local xd = dict_after(res, "XObject")
  if not xd then local r = num_ref(res, "XObject"); xd = r and objs[r] and objs[r].body end
  if not xd then return nil end
  local n = xd:match("/" .. name:gsub("[%-%.%+]", "%%%0") .. "%s+(%d+)%s+%d+%s+R")
  n = n and tonumber(n)
  local o = n and objs[n]
  if not o or not o.stream or not find(o.body, "/Subtype%s*/Image") then return nil end
  if imgdone[n] ~= nil then return nil end   -- a logo on every page: once
  imgdone[n] = false
  local b = o.body
  local w, h = tonumber(b:match("/Width%s+(%d+)")) or 0, tonumber(b:match("/Height%s+(%d+)")) or 0
  if w < 24 or h < 24 or w * h > 2400000 then return nil end
  local filt = b:match("/Filter%s*(%b[])") or b:match("/Filter%s*(/%w+)") or ""
  local data
  if find(filt, "DCTDecode", 1, true) or find(filt, "/DCT%f[%A]") then
    if find(filt, "Flate", 1, true) then data = inflate(o.stream) else data = o.stream end
    if sub(data, 1, 2) ~= "\255\216" then return nil end
  elseif filt == "" or filt == "/FlateDecode" or filt == "[/FlateDecode]" or filt == "/Fl" then
    local cs = b:match("/ColorSpace%s*(/%w+)") or ""
    local bpc = tonumber(b:match("/BitsPerComponent%s+(%d+)")) or 8
    local comps = cs == "/DeviceGray" and 1 or cs == "/DeviceRGB" and 3 or nil
    if not comps or bpc ~= 8 then return nil end
    local t = filt == "" and o.stream or inflate(o.stream)
    local pred = tonumber(b:match("/Predictor%s+(%d+)")) or 1
    local cols = tonumber(b:match("/Columns%s+(%d+)")) or w
    if pred >= 10 then t = unpredict(t, cols, comps, pred) end
    if #t < w * h * comps then return nil end
    data = bmp_of(w, h, comps, t)
  else return nil end
  local tmpin = CACHE .. "/.pdfimg"
  local f = io.open(tmpin, "wb"); if not f then return nil end
  f:write(data); f:close()
  local id = string.format("%x", 0xC0DE0000 + n)
  local outp = CACHE .. "/i" .. id
  local pr = io.popen("'" .. TOOL .. "' '" .. tmpin .. "' '" .. outp .. "' " .. IMGW .. " " .. IMGH .. " " .. IMGBITS .. " 2>/dev/null")
  if pr then pr:read("*l"); pr:close() end
  os.remove(tmpin)
  local g = io.open(outp, "rb"); if not g then return nil end
  local hd = g:read(10); g:close()
  if not hd or #hd < 10 or sub(hd, 1, 4) ~= "KIM1" then os.remove(outp); return nil end
  local pw, ph = byte(hd, 5) * 256 + byte(hd, 6), byte(hd, 7) * 256 + byte(hd, 8)
  if pw < 24 or ph < 24 then os.remove(outp); return nil end
  imgdone[n] = true; nimg = nimg + 1
  return "[[IMG:" .. id .. " " .. pw .. " " .. ph .. "]]"
end

-- ---------------------------------------------------------------- content streams
local out, line, lastY, lastSize, para = {}, {}, nil, 12, {}
local function flush_line()
  local s = table.concat(line); line = {}
  s = gsub(s, "%s+$", ""); s = gsub(s, "^%s+", "")
  if s ~= "" then para[#para + 1] = s end
end
local function flush_para()
  flush_line()
  if #para == 0 then return end
  local t = ""
  for i, l in ipairs(para) do
    if t == "" then t = l
    elseif find(t, "%a%-$") and find(l, "^%l") then t = sub(t, 1, -2) .. l   -- a word broken at the end of a line
    else t = t .. " " .. l end
  end
  out[#out + 1] = t; para = {}
end

local function decode_string(str, ft)
  local r = {}
  if ft and ft.map then
    if ft.two then
      for i = 1, #str - 1, 2 do local c = byte(str, i) * 256 + byte(str, i + 1); r[#r + 1] = ft.map[c] or "" end
    else
      for i = 1, #str do local c = byte(str, i); r[#r + 1] = ft.map[c] or (c >= 32 and c < 127 and char(c)) or "" end
    end
  elseif ft and ft.two then
    for i = 1, #str - 1, 2 do local c = byte(str, i) * 256 + byte(str, i + 1); r[#r + 1] = (c >= 32 and c < 0xD800) and u8(c) or "" end
  else
    local mac = ft and ft.mac
    for i = 1, #str do local c = byte(str, i); r[#r + 1] = c < 32 and (c == 9 and " " or "") or c < 128 and char(c) or (mac and MAC[c]) or latin(c) end
  end
  return table.concat(r)
end

local ESC = { n = "\n", r = "\r", t = "\t", b = "\b", f = "\f", ["("] = "(", [")"] = ")", ["\\"] = "\\" }
local function process(content, res)
  local i, n = 1, #content
  local stack, ft = {}, nil
  local y, lead, fs, scale = 0, 0, 12, 1   -- fs: the size of Tf, scale: of the text matrix; their product is the size drawn
  local shown   -- the size of the last text drawn: a heading after a paragraph (or the other way) is a new paragraph
  local function newline(dy)
    if lastY and math.abs(dy) > 0.01 then
      flush_line()
      local changed = shown and math.abs(lastSize - shown) > 0.12 * shown
      if (math.abs(dy) > lastSize * 1.9 or changed) and #para > 0 then flush_para() end
    end
  end
  local function show(s) line[#line + 1] = decode_string(s, ft); shown = lastSize end
  while i <= n do
    local c = sub(content, i, i)
    if c:find("%s") then i = i + 1
    elseif c == "%" then local e = find(content, "[\r\n]", i); i = (e or n) + 1
    elseif c == "(" then
      local d, j, buf = 1, i + 1, {}
      while j <= n and d > 0 do
        local ch = sub(content, j, j)
        if ch == "\\" then
          local nx = sub(content, j + 1, j + 1)
          if nx:find("%d") then
            local oct = content:match("^[0-7][0-7]?[0-7]?", j + 1) or nx
            buf[#buf + 1] = char(tonumber(oct, 8) % 256); j = j + 1 + #oct
          elseif nx == "\r" or nx == "\n" then j = j + 2
          else buf[#buf + 1] = ESC[nx] or nx; j = j + 2 end
        else
          if ch == "(" then d = d + 1 elseif ch == ")" then d = d - 1 end
          if d > 0 then buf[#buf + 1] = ch end
          j = j + 1
        end
      end
      stack[#stack + 1] = { s = table.concat(buf) }; i = j
    elseif c == "<" and sub(content, i + 1, i + 1) ~= "<" then
      local e = find(content, ">", i, true) or n
      local h = gsub(sub(content, i + 1, e - 1), "%s", "")
      if #h % 2 == 1 then h = h .. "0" end
      stack[#stack + 1] = { s = (gsub(h, "%x%x", function(x) return char(tonumber(x, 16)) end)) }; i = e + 1
    elseif c == "<" or c == ">" then i = i + 2   -- << >>
    elseif c == "[" then stack[#stack + 1] = "["; i = i + 1
    elseif c == "]" then
      local arr, k = {}, #stack
      while k > 0 and stack[k] ~= "[" do k = k - 1 end
      for q = k + 1, #stack do arr[#arr + 1] = stack[q] end
      for q = #stack, math.max(k, 1), -1 do stack[q] = nil end
      stack[#stack + 1] = { a = arr }; i = i + 1
    elseif c == "/" then
      local nm = content:match("^/([^%s%[%]<>%(%)/]*)", i)
      stack[#stack + 1] = { name = nm }; i = i + 1 + #nm
    else
      local tok = content:match("^[^%s%[%]<>%(%)/%%]+", i)
      if not tok then i = i + 1 else
        i = i + #tok
        local v = tonumber(tok)
        if v then stack[#stack + 1] = v
        else
          local op = tok
          local function arg(k) return stack[#stack - k] end
          if op == "Tf" then
            local nm, sz = arg(1), tonumber(arg(0))
            ft = nm and nm.name and font_of(res, nm.name) or nil
            if sz and sz ~= 0 then fs = math.abs(sz); lastSize = fs * scale end
          elseif op == "Tj" then local s = arg(0); if type(s) == "table" and s.s then show(s.s) end
          elseif op == "'" or op == '"' then
            local s = arg(0); newline(lastSize * 1.2); lastY = (lastY or 0) - lastSize * 1.2
            if type(s) == "table" and s.s then show(s.s) end
          elseif op == "TJ" then
            local a = arg(0)
            if type(a) == "table" and a.a then
              for _, it in ipairs(a.a) do
                if type(it) == "table" and it.s then show(it.s)
                elseif type(it) == "number" and it < -180 then line[#line + 1] = " " end
              end
            end
          elseif op == "Td" or op == "TD" then
            local tx, ty = tonumber(arg(1)) or 0, tonumber(arg(0)) or 0
            if ty ~= 0 then newline(ty * scale); y = y + ty * scale; lastY = y; lead = -ty
            elseif tx * scale > lastSize * 3 then line[#line + 1] = " " end
          elseif op == "T*" then local dl = (lead ~= 0 and lead * scale or lastSize * 1.2); newline(dl); lastY = (lastY or 0) - dl
          elseif op == "TL" then lead = tonumber(arg(0)) or lead
          elseif op == "Tm" then
            local ny = tonumber(arg(0)) or 0
            local sc = math.abs(tonumber(arg(2)) or 1); if sc == 0 then sc = math.abs(tonumber(arg(3)) or 1) end
            if sc == 0 then sc = 1 end
            scale = sc; lastSize = fs * scale
            if lastY and math.abs(ny - lastY) > 0.01 then newline(ny - lastY) elseif not lastY then lastY = ny end
            y = ny; lastY = ny
          elseif op == "Do" then
            local nm = arg(0)
            local il = type(nm) == "table" and nm.name and image_line(res, nm.name)
            if il then flush_para(); out[#out + 1] = il end
          elseif op == "BT" then y = 0; scale = 1; lastSize = fs; if not lastY then lastY = 0 end
          end
          stack = {}
        end
      end
    end
  end
end

for _, pg in ipairs(order) do
  local b = objs[pg.n].body
  local cn = {}
  local arr = b:match("/Contents%s*(%b[])")
  if arr then for r in arr:gmatch("(%d+)%s+%d+%s+R") do cn[#cn + 1] = tonumber(r) end
  else local r = num_ref(b, "Contents"); if r then cn[1] = r end end
  local parts = {}
  for _, r in ipairs(cn) do parts[#parts + 1] = decoded(objs[r]) end
  lastY = nil
  process(table.concat(parts, "\n"), pg.res or dict_after(b, "Resources"))
  flush_line()   -- a page ends a line, not a paragraph: the next page may go on
end
flush_para()
os.remove(tmp)
local text = table.concat(out, "\n\n")
if not text:find("%S") then fail(3, "no text") end

if titlefile then
  local info = dict_after(data:match("trailer(.*)") or "", "Info") and nil
  local ir = data:match("/Info%s+(%d+)%s+%d+%s+R")
  local title, author = "", ""
  if ir and objs[tonumber(ir)] then
    local ib = objs[tonumber(ir)].body
    local function lit(k) local s = ib:match("/" .. k .. "%s*(%b())"); return s and sub(s, 2, -2) or "" end
    title, author = lit("Title"), lit("Author")
    local function fix(s) if sub(s, 1, 2) == "\254\255" then local r = {}; for q = 3, #s - 1, 2 do r[#r + 1] = u8(byte(s, q) * 256 + byte(s, q + 1)) end; return table.concat(r) end return (gsub(s, "[\128-\255]", function(ch) return latin(byte(ch)) end)) end
    title, author = fix(title), fix(author)
  end
  if title:find("%.%a%a%a?%a?$") or title:find("^Microsoft Word") or title:find("^Untitled") then title = "" end   -- a file name is no title
  if title ~= "" then local o = io.open(titlefile, "w"); if o then o:write(title, "\t", author, "\n"); o:close() end end
end
io.write(text, "\n")
