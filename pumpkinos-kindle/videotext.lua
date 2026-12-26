-- videotext.lua: one teletext page as a 40x24 grid for the Videotext app (apps/Videotext), from ORF's text page,
-- from the community scraper's station file, or made here from the weather and departures files.
--   lua videotext.lua orf  page.html  STATION PAGE SUB STAMP
--   lua videotext.lua snap file.ndjson STATION PAGE SUB
--   lua videotext.lua hr   page.html  PAGE SUB STAMP    (HR's own web teletext)
--   lua videotext.lua feed DIR STATION PAGE STAMP       (pages made from the news feeds in DIR: BBC, ABC, RNZ, Japan Times)
--   lua videotext.lua srf|rtve file PAGE SUB STAMP      (SRF's raw teletext, RTVE's web pages)
--   lua videotext.lua ct   all.json PAGE SUB STAMP      (CT's file with every page)
--   lua videotext.lua toc  file.ndjson STATION SUB     (contents of a station file)
--   lua videotext.lua sources STATION                  (where the pages come from)
--   lua videotext.lua own  APPCARD    PAGE              (APPCARD: the folder that holds Weather/ and Departures/)
-- Output: "station page sub prev next nextsub stamp", then for each of the 24 rows a line of 40 characters and a line
-- of 40 attributes. Characters are Windows-1252; a block graphic is '0' + its mask (bit 0 top left, 1 top right, 2 middle
-- left, 3 middle right, 4 bottom left, 5 bottom right). Attributes: t text, i text on black, m graphic, n graphic on black.

local ROWS, COLS = 24, 40

-- ---- the grid: per cell a character, its kind (t text, m graphic) and the name of its background colour. Black and the
-- colour a page mostly has are the paper (printed white); any other one is printed black.
local ch, kind, back = {}, {}, {}
local function clear()
  for r = 1, ROWS do
    ch[r], kind[r], back[r] = {}, {}, {}
    for c = 1, COLS do ch[r][c], kind[r][c], back[r][c] = " ", "t", false end
  end
end
local function cell(r, c, char, k, bg)   -- bg: a colour, or false for plain paper
  if r >= 1 and r <= ROWS and c >= 1 and c <= COLS then ch[r][c], kind[r][c], back[r][c] = char, k, bg or false end
end
local function text(r, c, s, inv) for i = 1, #s do cell(r, c + i - 1, s:sub(i, i), "t", inv and "bar") end end
local function bar(r, s) for c = 1, COLS do cell(r, c, " ", "t", "bar") end; text(r, 2, s:sub(1, COLS - 2), true) end
local function mask(r, c, m, bg) cell(r, c, string.char(48 + m), "m", bg) end
local function emit(head)
  local count, paper, most = {}, false, 0
  for r = 1, ROWS do for c = 1, COLS do
    local b = back[r][c]
    if b then count[b] = (count[b] or 0) + 1; if count[b] > most then paper, most = b, count[b] end end
  end end
  if most <= ROWS * COLS / 3 then paper = false end   -- no colour covers a third of the page: only black is the paper
  io.write(head, "\n")
  for r = 1, ROWS do
    local at = {}
    for c = 1, COLS do
      local b = back[r][c]
      local dark = b and b ~= paper
      at[c] = kind[r][c] == "m" and (dark and "n" or "m") or (dark and "i" or "t")
    end
    io.write(table.concat(ch[r]), "\n", table.concat(at), "\n")
  end
end

-- ---- characters
local special = { [0x20AC] = 128, [0x201A] = 130, [0x201E] = 132, [0x2026] = 133, [0x0160] = 138, [0x2039] = 139,
  [0x0152] = 140, [0x017D] = 142, [0x2018] = 145, [0x2019] = 146, [0x201C] = 147, [0x201D] = 148, [0x2022] = 149,
  [0x2013] = 150, [0x2014] = 151, [0x0161] = 154, [0x203A] = 155, [0x0153] = 156, [0x017E] = 158, [0x0178] = 159 }
local fold = {}
for plain, list in pairs({ c = { 0x10D, 0x107 }, C = { 0x10C, 0x106 }, d = { 0x10F, 0x111 }, D = { 0x10E, 0x110 }, e = { 0x11B },
  E = { 0x11A }, l = { 0x13A, 0x13E, 0x142 }, L = { 0x139, 0x13D, 0x141 }, n = { 0x148, 0x144 }, N = { 0x147, 0x143 }, o = { 0x151 },
  r = { 0x159, 0x155 }, R = { 0x158, 0x154 }, s = { 0x15B }, t = { 0x165 }, T = { 0x164 }, u = { 0x16F, 0x171 }, U = { 0x16E },
  z = { 0x17A, 0x17C } }) do
  for _, cp in ipairs(list) do fold[cp] = plain end
end
local sextant = {}
do
  local cp = 0x1FB00
  for m = 1, 62 do if m ~= 21 and m ~= 42 then sextant[cp] = m; cp = cp + 1 end end
  sextant[0x258C], sextant[0x2590], sextant[0x2588] = 21, 42, 63
end

local function codepoints(s)
  local i, n = 1, #s
  return function()
    if i > n then return nil end
    local b = s:byte(i)
    local len, cp = 1, b
    if b >= 0xF0 then len, cp = 4, b % 8 elseif b >= 0xE0 then len, cp = 3, b % 16 elseif b >= 0xC0 then len, cp = 2, b % 32 end
    for k = 1, len - 1 do cp = cp * 64 + (s:byte(i + k) or 128) % 64 end
    i = i + len
    return cp
  end
end
local function utf8char(cp)
  if cp < 128 then return string.char(cp) end
  if cp < 2048 then return string.char(192 + math.floor(cp / 64), 128 + cp % 64) end
  if cp < 65536 then return string.char(224 + math.floor(cp / 4096), 128 + math.floor(cp / 64) % 64, 128 + cp % 64) end
  return string.char(240 + math.floor(cp / 262144) % 8, 128 + math.floor(cp / 4096) % 64, 128 + math.floor(cp / 64) % 64, 128 + cp % 64)
end

-- one segment of a row: text in one foreground and background; returns the next column
local function segment(r, c, s, bg, hidden)
  for cp in codepoints(s) do
    if c > COLS then break end
    local m = sextant[cp]
    if cp >= 0xF020 and cp <= 0xF07F then m = (cp % 32) + (math.floor((cp - 0xF000) / 64) % 2) * 32 end
    if m then
      if hidden then cell(r, c, " ", "t", bg) else mask(r, c, m, bg) end
    else
      local out
      if cp == 0xA0 or cp < 32 then out = " "
      elseif cp < 127 or (cp > 0xA0 and cp < 256) then out = string.char(cp)
      else out = special[cp] and string.char(special[cp]) or fold[cp] or " " end
      cell(r, c, hidden and " " or out, "t", bg)
    end
    c = c + 1
  end
  return c
end

-- ---- the scraper's station file: a header line {"page":100,"sub_page":1,...} and then its rows [["wb","text"],...]
local function jsonString(s, i)   -- s:sub(i,i) is the opening quote; returns the value and the index after it
  local out = {}
  i = i + 1
  while i <= #s do
    local c = s:sub(i, i)
    if c == '"' then return table.concat(out), i + 1 end
    if c == "\\" then
      local e = s:sub(i + 1, i + 1)
      if e == "u" then
        local cp = tonumber(s:sub(i + 2, i + 5), 16) or 63
        i = i + 6
        if cp >= 0xD800 and cp < 0xDC00 and s:sub(i, i + 1) == "\\u" then
          cp = 0x10000 + (cp - 0xD800) * 1024 + ((tonumber(s:sub(i + 2, i + 5), 16) or 0xDC00) - 0xDC00)
          i = i + 6
        end
        out[#out + 1] = utf8char(cp)
      else
        out[#out + 1] = (e == "n" or e == "t") and " " or e
        i = i + 2
      end
    else
      local j = s:find('["\\]', i) or #s + 1
      out[#out + 1] = s:sub(i, j - 1)
      i = j
    end
  end
  return table.concat(out), i
end

local function snapRow(r, line)
  local c, i = 1, 1
  while c <= COLS do
    local s, e, colors = line:find('%["(%a%a)",', i)
    if not s then break end
    local q = line:find('"', e + 1, true)
    if not q then break end
    local value, after = jsonString(line, q)
    local fg, bg = colors:sub(1, 1), colors:sub(2, 2)
    c = segment(r, c, value, bg ~= "b" and bg, fg == bg)
    i = after
  end
end

local function fromSnap(file, station, page, sub)
  local pages, subs, rows, stamp, take, r = {}, {}, {}, "", false, 0
  local firstSub
  for line in io.lines(file) do
    local p, s = line:match('^{"page":%s*(%d+),%s*"sub_page":%s*(%d+)')
    if p then
      p, s = tonumber(p), tonumber(s)
      pages[p] = true
      take = false
      if p == page then
        subs[#subs + 1] = s
        if s == sub or (not firstSub and #rows == 0) then
          if s == sub then rows = {} end
          firstSub = firstSub or s
          take, r = true, 0
        end
      end
    elseif take then
      if r < ROWS and line:sub(1, 1) == "[" then rows[#rows + 1] = line; r = r + 1 end
    elseif stamp == "" then
      local y, mo, d, h, mi = line:match('"timestamp":%s*"(%d+)-(%d+)-(%d+)T(%d+):(%d+)')
      if y then   -- the archive keeps UTC; shown in local time, as run.sh sets TZ
        local t = os.time({ year = y, month = mo, day = d, hour = h, min = mi })   -- read as local, then corrected
        stamp = os.date("%d.%m %H:%M", t + os.difftime(t, os.time(os.date("!*t", t))))
      end
    end
  end
  local prev, nxt = 0, 0
  for p = page - 1, 100, -1 do if pages[p] then prev = p; break end end
  for p = page + 1, 899 do if pages[p] then nxt = p; break end end
  local nextsub, shown = 0, sub
  local have = false
  for _, s in ipairs(subs) do if s == sub then have = true end end
  if not have then shown = firstSub or 1 end
  table.sort(subs)
  for _, s in ipairs(subs) do if s > shown then nextsub = s; break end end
  clear()
  if #rows == 0 then
    text(10, 8, "Page " .. page .. " is not there.")
    text(12, 8, "100 is the index.")
  else
    for i, line in ipairs(rows) do snapRow(i, line) end
  end
  emit(table.concat({ station, page, shown, prev, nxt, nextsub, stamp }, " "))
end

-- ---- ORF's own text page (server rendered): lines of runs with data-fg, data-bg, data-length, G1 graphics by code
local named = { amp = "&", lt = "<", gt = ">", quot = '"', apos = "'", nbsp = " ", auml = "\195\164", ouml = "\195\182",
  uuml = "\195\188", Auml = "\195\132", Ouml = "\195\150", Uuml = "\195\156", szlig = "\195\159" }
local function unescape(s)
  return (s:gsub("&(#?)([xX]?)(%w+);", function(hash, x, v)
    if hash == "#" then local n = tonumber(v, x ~= "" and 16 or 10); return n and utf8char(n) or " " end
    return named[x .. v] or " "
  end))
end
local function chars(s) local n = 0; for _ in codepoints(s) do n = n + 1 end; return n end

local function fromOrf(file, station, page, sub, stamp)
  local fh = assert(io.open(file, "rb")); local html = fh:read("*a"); fh:close()
  local start = html:find('id="pagewrapper"', 1, true)
  clear()
  local r = 0
  if start then
    local body = html:sub(start)
    local from = body:find("<div class='line'>", 1, true)
    while from and r < ROWS do
      local nxt = body:find("<div class='line'>", from + 1, true)
      local line = body:sub(from, nxt and nxt - 1 or math.min(#body, from + 20000))
      r = r + 1
      local c = 1
      for attrs, inner in line:gmatch('<div class="run"(.-)>(.-)</div>') do
        local len = tonumber(attrs:match('data%-length="(%d+)"')) or 0
        if len > 0 and c <= COLS then
          len = math.min(len, COLS)
          local fg = (attrs:match('data%-fg="G?(%a+)"') or "white"):lower()
          local bg = (attrs:match('data%-bg="G?(%a+)"') or "black"):lower()
          local code = tonumber(attrs:match('data%-charcode="(%x%x)h"') or "", 16)
          local colour, hidden = bg ~= "black" and bg, fg == bg
          if code and (code % 128 < 0x40 or code % 128 >= 0x60) then
            local m = code % 32 + (code % 128 >= 64 and 32 or 0)
            for _ = 1, len do
              if m == 0 or hidden then cell(r, c, " ", "t", colour) else mask(r, c, m, colour) end
              c = c + 1
            end
          else
            local shown = inner:match('<span aria%-hidden="true">(.-)</span>') or inner
            shown = unescape((shown:gsub("<[^>]*>", "")))
            local n = chars(shown)
            if n < len then shown = string.rep(" ", len - n) .. shown end
            local upto = math.min(COLS + 1, c + len)
            segment(r, c, shown, colour, hidden)
            c = upto
          end
        end
      end
      from = nxt
    end
  end
  if r == 0 then text(10, 6, "Page " .. page .. " is not there.") end
  local function link(class)
    local href = html:match('<a class="' .. class .. '" href="([^"]*)"') or ""
    local p, s = href:match("/page/(%d+)/(%d+)%.html")
    return tonumber(p) or 0, tonumber(s) or 0
  end
  local prev, nxt = link("pp"), link("np")
  local np, ns = link("ns")
  emit(table.concat({ station, page, sub, prev, nxt, np == page and ns or 0, stamp }, " "))
end

-- ---- the pages made here: 100 the index, 400 weather, 500 departures
local function lines(path)
  local out = {}
  local f = io.open(path, "rb")
  if not f then return out end
  for l in f:lines() do out[#out + 1] = (l:gsub("\r$", "")) end
  f:close()
  return out
end
local font = { ["0"] = "###|#.#|#.#|#.#|###", ["1"] = "..#|..#|..#|..#|..#", ["2"] = "###|..#|###|#..|###",
  ["3"] = "###|..#|###|..#|###", ["4"] = "#.#|#.#|###|..#|..#", ["5"] = "###|#..|###|..#|###", ["6"] = "###|#..|###|#.#|###",
  ["7"] = "###|..#|..#|..#|..#", ["8"] = "###|#.#|###|#.#|###", ["9"] = "###|#.#|###|..#|###", ["-"] = "...|...|###|...|..." }
local function big(row, col, s)   -- digits made of block graphics: each "pixel" is one third of a cell high, half wide
  local px = {}
  local x = 0
  for i = 1, #s do
    local g = font[s:sub(i, i)]
    if g then
      local y = 0
      for part in g:gmatch("[^|]+") do
        for k = 1, 3 do if part:sub(k, k) == "#" then
          for dx = 0, 1 do for dy = 0, 1 do px[(x + (k - 1) * 2 + dx) .. "," .. (y * 2 + dy)] = true end end
        end end
        y = y + 1
      end
      x = x + 8
    end
  end
  for cy = 0, 3 do
    for cx = 0, math.floor(x / 2) do
      local m = 0
      for dy = 0, 2 do for dx = 0, 1 do if px[(cx * 2 + dx) .. "," .. (cy * 3 + dy)] then m = m + 2 ^ (dy * 2 + dx) end end end
      if m > 0 then mask(row + cy, col + cx, m) end
    end
  end
  return math.floor(x / 2)
end
local function sky(code)
  if code == 0 then return "clear" end
  if code <= 3 then return "cloudy" end
  if code <= 48 then return "fog" end
  if code <= 67 then return "rain" end
  if code <= 77 then return "snow" end
  if code <= 82 then return "showers" end
  if code <= 86 then return "snow showers" end
  return "thunderstorm"
end

local function own(card, page)
  clear()
  local prev, nxt = 0, 0
  if page == 400 then
    prev, nxt = 100, 500
    local place = lines(card .. "/Weather/place")[1] or ""
    bar(1, "WEATHER  " .. place)
    local now = lines(card .. "/Weather/now")[1]
    local code, temp, hi, lo, rain, when = (now or ""):match("^(%-?%d+) (%-?%d+) (%-?%d+) (%-?%d+) (%-?%d+) (%d+)")
    if code then
      local w = big(4, 3, temp)
      text(5, 5 + w, "\176C")
      text(9, 3, sky(tonumber(code)) .. ", " .. lo .. " to " .. hi .. " \176C")
      if tonumber(rain) >= 0 then text(10, 3, "rain from about " .. rain .. ":00") end
      text(13, 3, "          min  max")
      local names = { "Today", "Tomorrow", "Then" }
      for i, l in ipairs(lines(card .. "/Weather/days")) do
        local c, a, b = l:match("^(%-?%d+) (%-?%d+) (%-?%d+)")
        if c and names[i] then
          text(13 + i * 2, 3, string.format("%-9s %3s  %3s  %s", names[i], b, a, sky(tonumber(c))))
        end
      end
      text(23, 3, "as of " .. when:sub(1, 2) .. ":" .. when:sub(3, 4) .. ", Open-Meteo")
    else
      text(10, 3, "No weather yet.")
      text(12, 3, "Set a place in Home:")
      text(13, 3, "Menu > Weather...")
    end
  elseif page == 500 then
    prev, nxt = 400, 0
    -- favs: labels, stop id, name, nick, key, distance. The board is named by the key. Shown: the place you said you
    -- are at (here holds its key), else the first one labelled Home, else the first.
    local here = lines(card .. "/Departures/here")[1]
    local key, name, rank = nil, nil, 0
    for _, l in ipairs(lines(card .. "/Departures/favs")) do
      local f = {}
      for x in (l .. "\t"):gmatch("([^\t]*)\t") do f[#f + 1] = x end
      local r = (f[5] == here and 3) or (("," .. (f[1] or "") .. ","):lower():find(",%s*home%s*,") and 2) or 1
      if f[5] and f[5] ~= "" and r > rank then key, rank, name = f[5], r, (f[4] and f[4] ~= "" and f[4]) or f[3] end
    end
    bar(1, "DEPARTURES  " .. (name or ""))
    local board = key and lines(card .. "/Departures/board_" .. key) or {}
    text(3, 1, "Time  Line    To")
    local r, stamp = 4, 0
    for _, l in ipairs(board) do
      local t, delay, line, to, _, _, flag = l:match("^(%d+)\t(%-?%d+)\t([^\t]*)\t([^\t]*)\t(%d+)\t(%d+)\t(.)")
      if t and r <= 21 then
        local clock = os.date("%H:%M", tonumber(t))   -- the board keeps UTC; run.sh sets TZ
        local d = tonumber(delay)
        text(r, 1, string.format("%s %-7s %-22s", clock, line:sub(1, 7), to:sub(1, 22)))
        if flag == "C" then text(r, 37, "gone", true) elseif d > 0 then text(r, 37, "+" .. math.min(d, 999), true) end
        r = r + 2
      end
    end
    if r == 4 then
      text(10, 3, "No departures yet.")
      text(12, 3, "Open Transit once to fetch them.")
    else
      text(23, 1, "Times as Transit last fetched them.")
    end
  else
    page = 100
    nxt = 400
    big(2, 14, "100")
    bar(7, "VIDEOTEXT")
    local idx = { { "Weather", "400" }, { "Departures", "500" } }
    for i, e in ipairs(idx) do text(8 + i * 2, 3, e[1] .. " " .. string.rep(".", 30 - #e[1]) .. " " .. e[2]) end
    text(16, 3, "TV stations: tap the button below.")
    text(18, 3, "Tap a page number to open it,")
    text(19, 3, "or type three digits.")
  end
  emit(table.concat({ "me", page, 1, prev, nxt, 0, "-" }, " "))
end

-- ---- HR's own web teletext (hr-text): the page is server-made HTML, 24 <pre class="ttxRow"> with spans "bg4 fg7";
-- a block graphic is a span "g1c470": colour 4, teletext mosaic code 0x70.
local named = { nbsp = 160, amp = 38, lt = 60, gt = 62, quot = 34, apos = 39, auml = 228, ouml = 246, uuml = 252,
  Auml = 196, Ouml = 214, Uuml = 220, szlig = 223, iacute = 237, oacute = 243, uacute = 250, ntilde = 241, iquest = 191, iexcl = 161, Aacute = 193,
  Eacute = 201, Iacute = 205, Oacute = 211, Uacute = 218, Ntilde = 209, ordm = 186, ordf = 170, deg = 176, euro = 8364,
  middot = 183, laquo = 171, raquo = 187, eacute = 233, egrave = 232, agrave = 224, aacute = 225, ccedil = 231,
  deg = 176, sect = 167, euro = 0x20AC, ndash = 0x2013, mdash = 0x2014, hellip = 0x2026, lsquo = 0x2018, rsquo = 0x2019,
  ldquo = 0x201C, rdquo = 0x201D, bdquo = 0x201E, pound = 163, frac12 = 189, plusmn = 177, micro = 181, sup2 = 178, sup3 = 179 }
local function decode(t)
  return (t:gsub("&(#?x?%w+);", function(e)
    local n = e:match("^#x(%x+)$")
    n = n and tonumber(n, 16) or tonumber(e:match("^#(%d+)$") or "") or named[e]
    return n and n < 0x110000 and utf8char(n) or " "
  end))
end

local function hrRow(r, html)
  local c, i, stack = 1, 1, {}
  local top = { bg = false, fg = "7", g = false }
  while i <= #html and c <= COLS do
    local lt = html:find("<", i, true) or #html + 1
    if lt > i then
      local t = decode(html:sub(i, lt - 1))
      if top.g then
        for _ in codepoints(t) do
          if c > COLS then break end
          mask(r, c, top.g % 32 + (math.floor(top.g / 64) % 2) * 32, top.bg)
          c = c + 1
        end
      else c = segment(r, c, t, top.bg, top.bg and top.bg == top.fg) end
    end
    if lt > #html then break end
    local gt = html:find(">", lt, true) or #html
    local tag = html:sub(lt + 1, gt - 1)
    if tag:match("^span") then
      stack[#stack + 1] = top
      local cls = tag:match('class="([^"]*)"') or ""
      local bg, g = cls:match("bg(%d)"), cls:match("g1c%x(%x%x)")
      top = { bg = bg and (bg ~= "0" and bg) or (not bg and top.bg), fg = cls:match("fg(%d)") or top.fg,
        g = g and tonumber(g, 16) or false }
    elseif tag == "/span" then top = table.remove(stack) or top end
    i = gt + 1
  end
end

local function fromHr(file, page, sub, stamp)
  local f = io.open(file, "rb")
  local html = f and f:read("*a") or ""
  if f then f:close() end
  local function val(id) return tonumber(html:match('<pre id="' .. id .. '">%s*(%d+)')) or 0 end
  if val("ttxPageNum") ~= page then os.exit(1) end
  clear()
  local rows = 0
  for n, row in html:gmatch('<pre class="ttxRow" id="row(%d+)">(.-)</pre>') do
    local r = tonumber(n)
    if r < ROWS then hrRow(r + 1, row); rows = rows + 1 end
  end
  if rows == 0 then os.exit(1) end
  local subs = val("ttxNumSubpages")
  emit(string.format("hr %d %d %d %d %d %s", page, sub, val("ttxPrevPageNum"), val("ttxNextPageNum"),
    sub < subs and sub + 1 or 0, stamp))
end

-- ---- BBC: there is no Ceefax any more; these pages are made here from the BBC's news feeds.
-- 100 index, 101..104 the headlines of a section, 110..147 a story each.
-- stations without teletext: their pages are made from news feeds (CACHE/<station>_<section>.xml, see videotext.sh)
local feeds = {
  bbc = { name = "BBC", head = "BBC NEWS", from = "the BBC's news feeds",
    sections = { { "top", "Top stories" }, { "world", "World" }, { "tech", "Technology" }, { "sport", "Sport" } } },
  abc = { name = "ABC", head = "ABC NEWS, AUSTRALIA", from = "ABC's news feed", sections = { { "top", "Top stories" } } },
  rnz = { name = "RNZ", head = "RNZ NEWS, NEW ZEALAND", from = "Radio New Zealand's feeds",
    sections = { { "top", "National" }, { "business", "Business" }, { "sport", "Sport" } } },
  jt = { name = "Japan Times", head = "JAPAN TIMES", from = "the Japan Times feed", sections = { { "top", "Top stories" } } },
}
local function feed(path)
  local f = io.open(path, "rb")
  local x = f and f:read("*a") or ""
  if f then f:close() end
  local items = {}
  for item in x:gmatch("<item>(.-)</item>") do
    local function field(name)
      local v = item:match("<" .. name .. "[^>]*>(.-)</" .. name .. ">") or ""
      v = v:match("^%s*<!%[CDATA%[(.-)%]%]>%s*$") or v
      return (decode(v):gsub("%s+", " "))
    end
    if #items < 8 then items[#items + 1] = { title = field("title"), text = field("description") } end
  end
  return items
end
local function length(s) local n = 0; for _ in codepoints(s) do n = n + 1 end; return n end
local function wrap(s, width)
  local out, line = {}, ""
  for word in s:gmatch("%S+") do
    if line == "" then line = word
    elseif length(line) + 1 + length(word) <= width then line = line .. " " .. word
    else out[#out + 1] = line; line = word end
  end
  if line ~= "" then out[#out + 1] = line end
  return out
end
local function fromFeed(dir, station, page, stamp)
  local src = feeds[station]
  if not src then os.exit(1) end
  local sections = src.sections
  clear()
  local function put(r, c, s) segment(r, c, s, false, false) end
  local list, have = { 100 }, {}
  for n, sec in ipairs(sections) do
    have[n] = feed(dir .. "/" .. station .. "_" .. sec[1] .. ".xml")
    list[#list + 1] = 100 + n
  end
  if #have[1] == 0 then os.exit(1) end
  for n = 1, #sections do for i = 1, #have[n] do list[#list + 1] = 100 + n * 10 + i - 1 end end
  local prev, nxt, found = 0, 0, false
  for _, p in ipairs(list) do
    if p == page then found = true elseif p < page then prev = p elseif nxt == 0 then nxt = p end
  end
  if not found then os.exit(1) end
  local n, i = math.floor(page / 10) % 10, page % 10
  if page == 100 then
    bar(2, src.head)
    put(4, 2, "No teletext here: pages made from")
    put(5, 2, src.from)
    for k, sec in ipairs(sections) do put(5 + k * 2, 2, sec[2] .. " " .. string.rep(".", 33 - #sec[2]) .. " " .. (100 + k)) end
    local r = 15
    for k, it in ipairs(have[1]) do
      for _, l in ipairs(wrap(it.title, 34)) do if r <= ROWS then put(r, 2, l); r = r + 1 end end
      if r <= ROWS then text(r - 1, 37, tostring(109 + k)) end
      if k == 3 or r > ROWS - 2 then break end
      r = r + 1
    end
  elseif n == 0 then
    bar(2, src.name .. " " .. sections[i][2])
    local r = 4
    for k, it in ipairs(have[i]) do
      local lines = wrap(it.title, 34)
      if r + math.min(#lines, 3) - 1 > ROWS then break end
      for j = 1, math.min(#lines, 3) do put(r, 2, lines[j]); r = r + 1 end
      text(r - 1, 37, tostring(100 + i * 10 + k - 1))
      r = r + 1
    end
  else
    local it = have[n][i + 1]
    bar(2, src.name .. " " .. sections[n][2])
    local r = 4
    for _, l in ipairs(wrap(it.title, 38)) do if r <= 9 then bar(r, ""); segment(r, 2, l, "bar", false); r = r + 1 end end
    r = r + 1
    for _, l in ipairs(wrap(it.text, 38)) do if r <= ROWS - 2 then put(r, 2, l); r = r + 1 end end
    put(ROWS, 2, "Back to " .. sections[n][2] .. " " .. string.rep(".", 26 - #sections[n][2]) .. " " .. (100 + n))
  end
  text(1, 2, "Not teletext: made from a news feed")
  emit(string.format("%s %d 1 %d %d 0 %s", station, page, prev, nxt, stamp))
end

-- ---- a station file's table of contents, made from its raw pages: each page's number and first telling line, twenty to
-- a subpage. A line that heads many pages (the station's banner) does not tell them apart and is passed over.
local function letters(s) local n = 0; for _ in s:gmatch("[%a\192-\255]") do n = n + 1 end; return n end
local function fromToc(file, station, sub)
  local order, found, times, page, r, stamp = {}, {}, {}, nil, 0, "-"
  for line in io.lines(file) do
    local p = line:match('^{"page":%s*(%d+)')
    if p then
      p = tonumber(p)
      page, r = nil, 0
      if not found[p] then page = p; found[p] = {}; order[#order + 1] = p end
    elseif page and line:sub(1, 1) == "[" then
      r = r + 1
      if r > 1 and r < ROWS and #found[page] < 5 then
        clear()
        snapRow(1, line)
        for c = 1, COLS do if kind[1][c] ~= "t" then ch[1][c] = " " end end
        local t = table.concat(ch[1]):gsub("%s+", " "):gsub("^ ", ""):gsub("[ %.>]+%d*%-?%d*%s*$", "")
        if letters(t) >= 4 then found[page][#found[page] + 1] = t; times[t] = (times[t] or 0) + 1 end
      end
    elseif stamp == "-" then
      local y, mo, d, h, mi = line:match('"timestamp":%s*"(%d+)-(%d+)-(%d+)T(%d+):(%d+)')
      if y then
        local t = os.time({ year = y, month = mo, day = d, hour = h, min = mi })
        stamp = os.date("%d.%m %H:%M", t + os.difftime(t, os.time(os.date("!*t", t))))
      end
    end
  end
  table.sort(order)
  local list = {}
  for _, p in ipairs(order) do
    for _, t in ipairs(found[p]) do
      if times[t] <= 3 then list[#list + 1] = { p, t }; break end
    end
  end
  if #list == 0 then os.exit(1) end
  local per = 20
  local subs = math.floor((#list + per - 1) / per)
  if sub > subs then sub = 1 end
  clear()
  bar(1, "CONTENTS  " .. sub .. "/" .. subs)
  for i = 1, per do
    local e = list[(sub - 1) * per + i]
    if e then
      local t = e[2]:sub(1, 33)
      text(i + 2, 1, t .. " " .. string.rep(".", 35 - #t) .. " " .. e[1])
    end
  end
  emit(string.format("%s 0 %d 0 0 %d %s", station, sub, sub < subs and sub + 1 or 0, stamp))
end

-- ---- where the pages come from
local function sources(station)
  clear()
  bar(1, "SOURCES")
  local groups = {
    { { "orf1", "orf2", "orfiii", "sportplus" }, "ORF, live", "https://text.orf.at" },
    { { "hr" }, "HR, live", "https://www.hr-text.de" },
    { { "ard" }, "ARD, live (contents: archive)", "https://www.ard-text.de" },
    { { "nos" }, "NOS Teletekst, live", "https://teletekst-data.nos.nl" },
    { { "svt" }, "SVT Text-TV, live via texttv.nu", "https://texttv.nu" },
    { { "srf" }, "SRF, live", "https://api.teletext.ch" },
    { { "ct" }, "CT, live", "https://teletext.ceskatelevize.cz" },
    { { "rtve" }, "RTVE, live", "https://www.rtve.es/teletexto" },
    { { "bbc" }, "BBC, made from its news feeds", "https://feeds.bbci.co.uk" },
    { { "abc", "rnz", "jt" }, "ABC RNZ JapanTimes: news feeds", "abc.net.au rnz.co.nz japantimes.co.jp" },
    { { "wdr", "ndr", "swr_bw", "sr" }, "WDR NDR SWR SR, community archive", "github.com/defgsus/teletext-archive-*" },
    { { "me" }, "My pages", "open-meteo.com, transitous.org" },
  }
  local r = 3
  for _, g in ipairs(groups) do
    local here = false
    for _, id in ipairs(g[1]) do if id == station then here = true end end
    if here then bar(r, g[2]); r = r + 1; text(r, 2, g[3]) else text(r, 2, g[2]) end
    r = r + 1
  end
  text(22, 2, "The pages belong to their broadcasters.")
  text(23, 2, "Fetched by your Kindle, for reading.")
  emit(station .. " 1 1 0 0 0 -")
end

-- what a page file leads to, "page sub" per line, for loading ahead: its next subpage, the next page (from the header
-- line "station page sub prev next nextsub stamp"), and the page numbers its text names (block graphics left out)
local function links(file)
  local f = io.open(file, "rb")
  if not f then return end
  local seen, r = {}, 0
  local function add(p, s)
    local k = p .. " " .. s
    if p >= 100 and p <= 899 and not seen[k] then seen[k] = true; print(k) end
  end
  local _, page, _, _, nxt, nextsub = (f:read("*l") or ""):match("^(%S+) (%d+) (%d+) (%d+) (%d+) (%d+)")
  if page then
    if tonumber(nextsub) > 0 then add(tonumber(page), tonumber(nextsub)) end
    add(tonumber(nxt), 1)
  end
  for line in f:lines() do
    local at = f:read("*l") or ""
    r = r + 1
    if r > 1 then
      local t = line:gsub("()(.)", function(i, c) local k = at:sub(i, i); return (k == "m" or k == "n") and " " or c end)
      for n in (" " .. t .. " "):gmatch("%f[%d]%d+%f[%D]") do
        if #n == 3 then add(tonumber(n), 1) end
      end
    end
  end
  f:close()
end

-- ---- one row of a web teletext given as nested spans. colours(class, outer) -> background (false: paper), foreground.
-- ARD draws block graphics as pictures named for the mosaic code (g1b70.gif).
local function spanRow(r, html, colours)
  local c, i, stack = 1, 1, {}
  local top = { bg = false, fg = "" }
  while i <= #html and c <= COLS do
    local lt = html:find("<", i, true) or #html + 1
    if lt > i then c = segment(r, c, decode(html:sub(i, lt - 1)), top.bg, top.bg and top.bg == top.fg) end
    if lt > #html then break end
    local gt = html:find(">", lt, true) or #html
    local tag = html:sub(lt + 1, gt - 1)
    if tag:match("^span") then
      stack[#stack + 1] = top
      local bg, fg = colours(tag:match("class=[\"']([^\"']*)") or "", top)
      top = { bg = bg, fg = fg }
    elseif tag == "/span" then top = table.remove(stack) or top
    else
      local code = tag:match("^img[^>]-g1%a-(%x%x)%.gif")
      if code and c <= COLS then
        code = tonumber(code, 16)
        mask(r, c, code % 32 + (math.floor(code / 64) % 2) * 32, top.bg)
        c = c + 1
      end
    end
    i = gt + 1
  end
end
local function readAll(file)
  local f = io.open(file, "rb")
  local t = f and f:read("*a") or ""
  if f then f:close() end
  return t
end

local function fromArd(file, page, sub, stamp)
  local html = readAll(file)
  local parts = {}
  for n, at in html:gmatch("<div id=['\"]page_(%d+)['\"]>()") do parts[tonumber(n)] = at end
  if not parts[1] then os.exit(1) end
  local shown = parts[sub] and sub or 1
  clear()
  local rows = 0
  -- each row is a <div> of spans; the page's own </div> follows the last
  local pos = parts[shown]
  while rows < ROWS do
    local row, after = html:match("^%s*<div>(.-)</div>()", pos)
    if not row then break end
    rows = rows + 1
    spanRow(rows, row, function(cls, outer)
      local bg, fg = cls:match("bg(%a+)"), cls:match("fg(%a+)")
      if bg == "b" then bg = false elseif not bg then bg = outer.bg end
      return bg, fg or outer.fg
    end)
    pos = after
  end
  if rows == 0 then os.exit(1) end
  local prev = tonumber(html:match("index%.php%?page=(%d+)&a?m?p?;?dir=bck")) or 0
  local nxt = tonumber(html:match("index%.php%?page=(%d+)&a?m?p?;?dir=fwd")) or 0
  emit(string.format("ard %d %d %d %d %d %s", page, shown, prev, nxt, parts[shown + 1] and shown + 1 or 0, stamp))
end

local function jsonField(t, name)   -- the string value of "name" in a JSON text
  local at = t:find('"' .. name .. '"%s*:%s*"')
  if not at then return "" end
  return (jsonString(t, t:find('"', t:find(":", at, true) + 1, true)))
end

local function lineRows(content, colours)
  clear()
  local r = 0
  for line in (content .. "\n"):gmatch("(.-)\n") do
    r = r + 1
    if r > ROWS then break end
    spanRow(r, line, colours)
  end
  return r
end

local function fromNos(file, page, sub, stamp)
  local t = readAll(file):gsub("\\n", "\\u000a")
  local content = jsonField(t, "content")
  if content == "" then os.exit(1) end
  lineRows(content, function(cls, outer)
    local bg = cls:match("bg%-(%a+)")
    if bg == "black" then bg = false elseif not bg then bg = outer.bg end
    local fg = (" " .. cls .. " "):match(" (%a+) ")
    return bg, fg or outer.fg
  end)
  local nextsub = tonumber(jsonField(t, "nextSubPage"):match("%-(%d+)$")) or 0
  emit(string.format("nos %d %d %d %d %d %s", page, sub, tonumber(jsonField(t, "prevPage")) or 0,
    tonumber(jsonField(t, "nextPage")) or 0, nextsub, stamp))
end

-- SVT through texttv.nu: every subpage in "content". Its block graphics are single pictures without a code, left blank.
local function fromSvt(file, page, sub, stamp)
  local t = readAll(file):gsub("\\n", "\\u000a")
  local at = t:find('"content"%s*:%s*%[')
  if not at then os.exit(1) end
  local parts, i = {}, t:find("[", at, true) + 1
  while t:sub(i, i) == '"' do
    local value, after = jsonString(t, i)
    parts[#parts + 1] = value
    i = t:sub(after, after) == "," and after + 1 or after
  end
  if not parts[1] then os.exit(1) end
  local shown = parts[sub] and sub or 1
  local names = { Bl = false, B = "b", W = "w", Y = "y", C = "c", G = "g", R = "r", M = "m" }
  lineRows(parts[shown], function(cls, outer)
    local bg = cls:match("bg(%u%l?)")
    if bg then bg = names[bg] else bg = outer.bg end
    local fg = (" " .. cls .. " "):match(" (%u%l?) ")
    return bg, fg and names[fg] or outer.fg
  end)
  emit(string.format("svt %d %d %d %d %d %s", page, shown, tonumber(jsonField(t, "prev_page")) or 0,
    tonumber(jsonField(t, "next_page")) or 0, parts[shown + 1] and shown + 1 or 0, stamp))
end

-- SRF: the raw teletext bytes (level 1, German set), base64 in JSON. Control codes take one cell.
local b64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"
local function unbase64(v)
  local out, have, n = {}, 0, 0
  for c in v:gmatch("[%w+/]") do
    have = have * 64 + b64:find(c, 1, true) - 1
    n = n + 6
    if n >= 8 then
      n = n - 8
      local d = 2 ^ n
      out[#out + 1] = string.char(math.floor(have / d))
      have = have % d
    end
  end
  return table.concat(out)
end
local national = { [64] = "\167", [91] = "\196", [92] = "\214", [93] = "\220", [96] = "\176", [123] = "\228", [124] = "\246",
  [125] = "\252", [126] = "\223" }
local alpha = { [0] = "k", "r", "g", "y", "b", "m", "c", "w" }
local function level1Row(r, row)
  local fg, bg, mosaic, hold, held, hidden = "w", false, false, false, 0, false
  local double = false
  for c = 1, math.min(#row, COLS) do
    local b = row:byte(c) % 128
    if b < 32 then
      if b == 28 then bg = false elseif b == 29 then bg = fg ~= "k" and fg or false
      elseif b == 30 then hold = true elseif b == 24 then hidden = true end
      if hold and mosaic and held > 0 and not hidden then mask(r, c, held, bg) else cell(r, c, " ", "t", bg) end
      if b <= 7 then fg, mosaic, hidden, held = alpha[b], false, false, 0
      elseif b >= 16 and b <= 23 then fg, mosaic, hidden = alpha[b - 16], true, false
      elseif b == 31 then hold = false
      elseif b == 13 then double = true end
    elseif mosaic and (b < 64 or b >= 96) then
      local m = b % 32 + (b >= 96 and 32 or 0)
      held = m
      if hidden or m == 0 then cell(r, c, " ", "t", bg) else mask(r, c, m, bg) end
    else
      cell(r, c, hidden and " " or national[b] or (b == 127 and " " or string.char(b)), "t", bg)
    end
  end
  return double
end
local function fromSrf(file, page, sub, stamp)
  local t = readAll(file)
  local parts = {}
  for at in t:gmatch('"ep1Format"%s*:%s*{()') do
    local i = t:match('"content"%s*:%s*()"', at)
    if i then parts[#parts + 1] = (jsonString(t, i)) end
  end
  if not parts[1] then os.exit(1) end
  local shown = parts[sub] and sub or 1
  local raw = unbase64(parts[shown])
  clear()
  text(1, 2, "SRF 1  " .. page)
  local skip = false   -- under a row of double height nothing is shown
  for n = 0, math.min(math.ceil(#raw / COLS), ROWS - 1) - 1 do
    if skip then skip = false else skip = level1Row(n + 2, raw:sub(n * COLS + 1, (n + 1) * COLS)) end
  end
  emit(string.format("srf %d %d %d %d %d %s", page, shown, tonumber(t:match('"previousPage"%s*:%s*(%d+)')) or 0,
    tonumber(t:match('"nextPage"%s*:%s*(%d+)')) or 0, parts[shown + 1] and shown + 1 or 0, stamp))
end

-- CT: one file with every page as plain text, keyed "110", or "100A", "100B" for subpages
local function fromCt(file, page, sub, stamp)
  local t = readAll(file)
  local function find(key) local _, e = t:find('"' .. key .. '"%s*:%s*"<pre>'); return e end
  local at, shown, more = find(page), 1, false
  if not at then
    shown = sub
    at = find(page .. string.char(64 + shown))
    if not at then shown = 1; at = find(page .. "A") end
    more = at and find(page .. string.char(65 + shown))
  end
  if not at then os.exit(1) end
  local stop = t:find("</pre>", at + 1, true)
  local body = t:sub(at + 1, (stop or at + 1) - 1):gsub("\\n", "\n"):gsub('\\(["\\/])', "%1")
  clear()
  local r = 1
  for line in (body .. "\n"):gmatch("([^\n]*)\n") do
    if r > ROWS then break end
    segment(r, 1, line, false, false)
    r = r + 1
  end
  local prev, nxt = 0, 0
  for p in t:gmatch('"(%d%d%d)"%s*:%s*{') do
    p = tonumber(p)
    if p < page and p > prev then prev = p elseif p > page and (nxt == 0 or p < nxt) then nxt = p end
  end
  emit(string.format("ct %d %d %d %d %d %s", page, shown, prev, nxt, more and shown + 1 or 0, stamp))
end

-- RTVE: web pages without a grid: an index is a list of titles and page numbers, an article a few paragraphs
local function fromRtve(file, page, sub, stamp)
  local t = readAll(file)
  local from = t:find("container_txt", 1, true)
  if not from then os.exit(1) end
  t = t:sub(from, (t:find("footer_menu", from, true) or #t + 1) - 1)
  local function plain(v) return (decode((v:gsub("<[^>]*>", " "))):gsub("%s+", " "):gsub("^ ", ""):gsub(" $", "")) end
  local title = ""
  for v in t:gmatch('class="maintitle"[^>]*>(.-)</span>') do title = plain(v) end
  local rows = {}   -- { text, page number or nil, heading }
  for item in t:gmatch('<li class="list_item[^"]*"(.-)</li>') do
    local head = item:match('class="title_index"[^>]*>(.-)</span>')
    local name = item:match('class="list_item_title"[^>]*>(.-)</span>')
    local num = item:match('class="list_item_link"[^>]*>%s*(%d%d%d)')
    if head then rows[#rows + 1] = { "", nil }; rows[#rows + 1] = { plain(head), nil, true }
    elseif name then
      local lines = wrap(plain(name), 33)
      for k, l in ipairs(lines) do rows[#rows + 1] = { l, k == #lines and num or nil } end
    end
  end
  for par in t:gmatch("<p[^>]*>(.-)</p>") do
    for _, l in ipairs(wrap(plain(par), 38)) do rows[#rows + 1] = { l } end
    rows[#rows + 1] = { "" }
  end
  while rows[#rows] and rows[#rows][1] == "" do rows[#rows] = nil end
  if #rows == 0 then os.exit(1) end
  local PER = ROWS - 5
  local count = math.ceil(#rows / PER)
  local shown = (sub >= 1 and sub <= count) and sub or 1
  clear()
  text(1, 2, "RTVE  " .. page)
  bar(2, "")
  segment(2, 2, title, "bar", false)
  for k = 1, PER do
    local row = rows[(shown - 1) * PER + k]
    if not row then break end
    if row[3] then bar(3 + k, ""); segment(3 + k, 2, row[1], "bar", false) else segment(3 + k, 2, row[1], false, false) end
    if row[2] then text(3 + k, 37, row[2]) end
  end
  if count > 1 then text(ROWS, 34, shown .. "/" .. count) end
  emit(string.format("rtve %d %d %d %d %d %s", page, shown, page > 100 and page - 1 or 0, page < 899 and page + 1 or 0,
    shown < count and shown + 1 or 0, stamp))
end

local mode = arg[1]
if mode == "orf" then fromOrf(arg[2], arg[3], tonumber(arg[4]), tonumber(arg[5]), (arg[6] or "-"))
elseif mode == "hr" then fromHr(arg[2], tonumber(arg[3]), tonumber(arg[4]), arg[5] or "-")
elseif mode == "ard" then fromArd(arg[2], tonumber(arg[3]), tonumber(arg[4]), arg[5] or "-")
elseif mode == "nos" then fromNos(arg[2], tonumber(arg[3]), tonumber(arg[4]), arg[5] or "-")
elseif mode == "svt" then fromSvt(arg[2], tonumber(arg[3]), tonumber(arg[4]), arg[5] or "-")
elseif mode == "links" then links(arg[2])
elseif mode == "toc" then fromToc(arg[2], arg[3], tonumber(arg[4]))
elseif mode == "sources" then sources(arg[2])
elseif mode == "feed" then fromFeed(arg[2], arg[3], tonumber(arg[4]), arg[5] or "-")
elseif mode == "srf" then fromSrf(arg[2], tonumber(arg[3]), tonumber(arg[4]), arg[5] or "-")
elseif mode == "ct" then fromCt(arg[2], tonumber(arg[3]), tonumber(arg[4]), arg[5] or "-")
elseif mode == "rtve" then fromRtve(arg[2], tonumber(arg[3]), tonumber(arg[4]), arg[5] or "-")
elseif mode == "snap" then fromSnap(arg[2], arg[3], tonumber(arg[4]), tonumber(arg[5]))
else own(arg[2], tonumber(arg[3])) end
