-- videotext.lua: one teletext page as a 40x24 grid for the Videotext app (apps/Videotext), from ORF's text page,
-- from the community scraper's station file, or made here from the weather and departures files.
--   lua videotext.lua orf  page.html  STATION PAGE SUB STAMP
--   lua videotext.lua snap file.ndjson STATION PAGE SUB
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
    if m then
      if hidden then cell(r, c, " ", "t", bg) else mask(r, c, m, bg) end
    else
      local out
      if cp == 0xA0 or cp < 32 then out = " "
      elseif cp < 127 or (cp > 0xA0 and cp < 256) then out = string.char(cp)
      else out = special[cp] and string.char(special[cp]) or " " end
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

local mode = arg[1]
if mode == "orf" then fromOrf(arg[2], arg[3], tonumber(arg[4]), tonumber(arg[5]), (arg[6] or "-"))
elseif mode == "snap" then fromSnap(arg[2], arg[3], tonumber(arg[4]), tonumber(arg[5]))
else own(arg[2], tonumber(arg[3])) end
