-- mail.lua: the mail parts of mail.sh that a shell can't do. Plain Lua (5.1 to 5.4, no libraries).
--   lua mail.lua hdr FILE...        index lines "uid|name|address|date sortable|subject" from header files named <uid>.hdr
--   lua mail.lua body FILE          a message (RFC 822) as flat text, Windows-1252, for the app; attachments listed at the end
--   lua mail.lua savebook FILE N DIR   the Nth EPUB of a message into DIR ("ok|name" or "error|why")
--   lua mail.lua rsvp FILE FROM NAME yes|no|maybe   the answer to the invitation in a message, as a mail to the organizer (iCalendar METHOD:REPLY)
--   lua mail.lua build FROM NAME    the message to send in send.txt on stdin ("To:", "Subject:", "In-Reply-To:", blank line, text; Windows-1252) -> RFC 822 on stdout
-- Everything handed to the Palm side is Windows-1252, as the app reads it. Passwords never come here.

local cp = { [0x20AC]=128,[0x201A]=130,[0x0192]=131,[0x201E]=132,[0x2026]=133,[0x2020]=134,[0x2021]=135,[0x02C6]=136,[0x2030]=137,
  [0x0160]=138,[0x2039]=139,[0x0152]=140,[0x017D]=142,[0x2018]=145,[0x2019]=146,[0x201C]=147,[0x201D]=148,[0x2022]=149,[0x2013]=150,
  [0x2014]=151,[0x02DC]=152,[0x2122]=153,[0x0161]=154,[0x203A]=155,[0x0153]=156,[0x017E]=158,[0x0178]=159, [0x00A0]=160 }
local back = {}; for u, c in pairs(cp) do back[c] = u end

local emoji = (pcall(require, "emoji") and require("emoji")) or function() end   -- emoji.lua: text for emoji
local U8 = os.getenv("MAIL_UTF8") == "1"   -- the app shows UTF-8 (Unicode plugin): keep the text as it is
local function utf8_to_cp1252_(s)
  local out, i, n = {}, 1, #s
  while i <= n do
    local b = s:byte(i); local v
    if b < 128 then out[#out + 1] = string.char(b); i = i + 1
    else
      if b >= 240 and i + 3 <= n then v = (b - 240) * 262144 + (s:byte(i + 1) - 128) * 4096 + (s:byte(i + 2) - 128) * 64 + (s:byte(i + 3) - 128); i = i + 4
      elseif b >= 224 and i + 2 <= n then v = (b - 224) * 4096 + (s:byte(i + 1) - 128) * 64 + (s:byte(i + 2) - 128); i = i + 3
      elseif b >= 192 and i + 1 <= n then v = (b - 192) * 64 + (s:byte(i + 1) - 128); i = i + 2
      else v = 63; i = i + 1 end
      if v >= 160 and v < 256 then out[#out + 1] = string.char(v)
      elseif cp[v] then out[#out + 1] = string.char(cp[v])
      elseif v == 0xFEFF or v == 0x200B then
      else out[#out + 1] = emoji(v) or "?" end
    end
  end
  return table.concat(out)
end
local function cp1252_to_utf8_(s)
  local out = {}
  for i = 1, #s do
    local b = s:byte(i); local v = b
    if b >= 128 and b < 160 then v = back[b] or 63 end
    if v < 128 then out[#out + 1] = string.char(v)
    elseif v < 2048 then out[#out + 1] = string.char(192 + math.floor(v / 64), 128 + v % 64)
    else out[#out + 1] = string.char(224 + math.floor(v / 4096), 128 + math.floor(v / 64) % 64, 128 + v % 64) end
  end
  return table.concat(out)
end
local function u8_one(c)   -- one UTF-8 character that may be an emoji or a joiner: the text for it, else it stays; beyond the BMP no font has it
  local b, n = c:byte(1), #c
  local v = (b >= 240 and n == 4) and (b - 240) * 262144 + (c:byte(2) - 128) * 4096 + (c:byte(3) - 128) * 64 + (c:byte(4) - 128)
         or (b >= 224 and b < 240 and n == 3) and (b - 224) * 4096 + (c:byte(2) - 128) * 64 + (c:byte(3) - 128) or nil
  if not v then return b >= 240 and "?" or c end
  if v == 0xFEFF then return "" end
  local e = emoji(v, true)
  if e then return e end
  return v >= 0x10000 and "?" or c
end
local function utf8_to_cp1252(s) if U8 then return (s:gsub("[\226\239-\247][\128-\191]*", u8_one)) end return utf8_to_cp1252_(s) end
local function cp1252_to_utf8(s) if U8 then return s end return cp1252_to_utf8_(s) end
local function cp1252_to_u(s) return cp1252_to_utf8_(s) end   -- Latin-1 / Windows-1252 text to UTF-8, always
local function to_cp(text, charset)
  charset = (charset or "utf-8"):lower()
  if charset:find("8859%-15") or charset:find("1252") or charset:find("8859%-1") or charset == "latin1" or charset == "us-ascii" then return U8 and cp1252_to_u(text) or text end
  return utf8_to_cp1252(text)
end

local b64v = {}; do local a = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; for i = 1, 64 do b64v[a:byte(i)] = i - 1 end end
local function unb64(s)
  -- whole groups of four characters in one go (a 10 MB book would take minutes a character at a time), the tail the slow way
  s = s:gsub("[^%w%+/]", "")
  local n = #s - #s % 4
  local head = s:sub(1, n):gsub("....", function(q)
    local a, b, c, d = q:byte(1, 4)
    local v = b64v[a] * 262144 + b64v[b] * 4096 + b64v[c] * 64 + b64v[d]
    return string.char(math.floor(v / 65536), math.floor(v / 256) % 256, v % 256)
  end)
  s = s:sub(n + 1)
  local out, acc, bits = {head}, 0, 0
  for i = 1, #s do
    local v = b64v[s:byte(i)]
    if v then acc = acc * 64 + v; bits = bits + 6
      if bits >= 8 then bits = bits - 8; local d = 2 ^ bits; out[#out + 1] = string.char(math.floor(acc / d) % 256); acc = acc % d end end
  end
  return table.concat(out)
end
local function b64(s)
  local a = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; local out = {}
  for i = 1, #s, 3 do
    local x, y, z = s:byte(i, i + 2); local n = x * 65536 + (y or 0) * 256 + (z or 0)
    local c1, c2, c3, c4 = math.floor(n / 262144) % 64, math.floor(n / 4096) % 64, math.floor(n / 64) % 64, n % 64
    out[#out + 1] = a:sub(c1 + 1, c1 + 1) .. a:sub(c2 + 1, c2 + 1) .. (y and a:sub(c3 + 1, c3 + 1) or "=") .. (z and a:sub(c4 + 1, c4 + 1) or "=")
  end
  return table.concat(out)
end
local function unqp(s, header)
  if header then s = s:gsub("_", " ") else s = s:gsub("=\r?\n", "") end
  return (s:gsub("=(%x%x)", function(h) return string.char(tonumber(h, 16)) end))
end

-- RFC 2047 words in a header: =?charset?B|Q?text?=
local function decode_header(v)
  v = v:gsub("\r?\n[ \t]+", " ")
  v = v:gsub("(=%?[^?]+%?[bBqQ]%?[^?]*%?=)%s+(=%?)", "%1%2")
  v = v:gsub("=%?([^?]+)%?([bBqQ])%?([^?]*)%?=", function(cs, enc, tx)
    local raw = enc:upper() == "B" and unb64(tx) or unqp(tx, true)
    return to_cp(raw, cs)
  end)
  return v
end

local function parse_headers(head)
  local h, last = {}, nil
  for line0 in (head .. "\n"):gmatch("([^\n]*)\n") do
    local line = line0:gsub("\r$", "")   -- a new variable: newer Lua versions do not allow assigning to the loop's
    if line:match("^[ \t]") and last then h[last] = h[last] .. " " .. line:gsub("^[ \t]+", "")
    else local k, v = line:match("^([%w%-]+):%s*(.*)$"); if k then last = k:lower(); if not h[last] then h[last] = v end else last = nil end end
  end
  return h
end
local function split_msg(raw)
  local a, b = raw:find("\r?\n\r?\n")
  if not a then return raw, "" end
  return raw:sub(1, a - 1), raw:sub(b + 1)
end
local function param(v, name)
  local q = v:match(name .. '%s*=%s*"([^"]*)"') or v:match(name .. "%s*=%s*([^;%s]+)")
  return q
end

local months = { Jan=1, Feb=2, Mar=3, Apr=4, May=5, Jun=6, Jul=7, Aug=8, Sep=9, Oct=10, Nov=11, Dec=12 }
local function date_key(d)   -- "Wed, 16 Dec 2026 09:12:00 +0100" -> "20261216 0912" (as written, time zone ignored)
  local day, mon, year, hh, mm = (d or ""):match("(%d+)%s+(%a+)%s+(%d+)%s+(%d+):(%d+)")
  if not day then return "00000000 0000" end
  year = tonumber(year); if year < 100 then year = year + 2000 end
  return string.format("%04d%02d%02d %02d%02d", year, months[mon:sub(1, 1):upper() .. mon:sub(2, 3):lower()] or 0, tonumber(day), tonumber(hh), tonumber(mm))
end
local function address(v)   -- "Name <a@b>" -> name, address
  v = decode_header(v or "")
  local name, addr = v:match('^%s*"?([^"<]-)"?%s*<([^>]*)>')
  if not addr then addr = v:match("([%w%.%+%-_]+@[%w%.%-]+)") or v; name = "" end
  name = (name or ""):gsub("^%s+", ""):gsub("%s+$", "")
  if name == "" then name = addr end
  return name, addr
end

local function ucp(n)   -- a code point as text for what the app shows (UTF-8 for the Unicode plug-in, else Windows-1252)
  if n < 128 then return string.char(n) end
  if U8 then
    if n < 2048 then return string.char(192 + math.floor(n / 64), 128 + n % 64) end
    if n < 65536 then return string.char(224 + math.floor(n / 4096), 128 + math.floor(n / 64) % 64, 128 + n % 64) end
    return emoji(n) or ""
  end
  if n >= 160 and n < 256 then return string.char(n) end
  if cp[n] then return string.char(cp[n]) end
  return emoji(n) or "?"
end
local named = { amp = 38, lt = 60, gt = 62, quot = 34, apos = 39, nbsp = 32, euro = 8364, hellip = 8230, ndash = 8211, mdash = 8212, bull = 8226,
  lsquo = 8216, rsquo = 8217, ldquo = 8220, rdquo = 8221, laquo = 171, raquo = 187, copy = 169, reg = 174, trade = 8482, middot = 183, shy = 0,
  auml = 228, ouml = 246, uuml = 252, Auml = 196, Ouml = 214, Uuml = 220, szlig = 223, eacute = 233, egrave = 232, agrave = 224, ccedil = 231 }
local function entities(t)
  t = t:gsub("&#[xX](%x+);", function(h) return ucp(tonumber(h, 16)) end)
  t = t:gsub("&#(%d+);", function(n) return ucp(tonumber(n)) end)
  return (t:gsub("&(%a+);", function(e) local n = named[e]; if n == nil then return "" end if n == 0 then return "" end return ucp(n) end))
end

-- HTML to plain text with a little structure: headings and header cells start a line with byte 1 (the app draws the
-- paragraph bold), lists get bullets or numbers, a quote gets "> ", table cells are separated by " | ", pictures show their alt text
local function strip_html(t)
  t = t:gsub("<[sS][tT][yY][lL][eE].-</[sS][tT][yY][lL][eE]>", ""):gsub("<[sS][cC][rR][iI][pP][tT].-</[sS][cC][rR][iI][pP][tT]>", ""):gsub("<!%-%-.-%-%->", "")
  t = t:gsub("<[hH][eE][aA][dD].-</[hH][eE][aA][dD]>", "")
  local out, lists, quote, firstcell = {}, {}, 0, true
  local function put(s) out[#out + 1] = s end
  local function brk(n) put("\n" .. (n == 2 and "\n" or "")) end
  local pos = 1
  while true do
    local s, e, tag = t:find("<([^>]*)>", pos)
    local text = t:sub(pos, (s or #t + 1) - 1)
    if text ~= "" then text = text:gsub("%s+", " "); put((entities(text))) end
    if not s then break end
    pos = e + 1
    local close, name = tag:match("^(/?)%s*([%w]+)")
    name = name and name:lower() or ""
    if name == "br" then put("\n")
    elseif name == "p" or name == "div" or name == "section" or name == "article" then brk(close == "/" and name == "p" and 2 or 1)
    elseif name:match("^h[1-6]$") then if close == "" then brk(2); put("\1") else brk(2) end
    elseif name == "ul" or name == "ol" then
      if close == "" then lists[#lists + 1] = { ord = name == "ol", n = 0 }; brk(1) else lists[#lists] = nil; brk(1) end
    elseif name == "li" and close == "" then
      local l = lists[#lists]; local ind = string.rep("  ", math.max(0, #lists - 1))
      if l and l.ord then l.n = l.n + 1; put("\n" .. ind .. l.n .. ". ") else put("\n" .. ind .. ucp(8226) .. " ") end
    elseif name == "blockquote" then if close == "" then quote = quote + 1; put("\3") else quote = quote - 1; put("\4") end brk(1)
    elseif name == "hr" then put("\n--------\n")
    elseif name == "tr" then if close == "" then firstcell = true else brk(1) end
    elseif (name == "td" or name == "th") and close == "" then
      if not firstcell then put(" | ") elseif name == "th" then put("\1") end
      firstcell = false
    elseif name == "img" and close == "" then
      local alt = tag:match('[aA][lL][tT]%s*=%s*"([^"]*)"') or tag:match("[aA][lL][tT]%s*=%s*'([^']*)'")
      if alt and #alt > 1 then put("[" .. entities(alt) .. "]") end
    end
  end
  local text = table.concat(out)
  -- quotes: lines between \3 and \4 get "> "
  local res, depth = {}, 0
  for line0 in (text .. "\n"):gmatch("([^\n]*)\n") do
    local line = line0   -- a copy: newer Lua versions do not allow assigning to the loop's own variable
    local d0 = depth
    for c in line:gmatch("[\3\4]") do depth = depth + (c == "\3" and 1 or -1) end
    line = line:gsub("[\3\4]", ""):gsub("^%s+", ""):gsub("%s+$", "")
    if d0 > 0 or depth > 0 then line = (line ~= "" and (string.rep("> ", math.max(d0, depth)) .. line) or "") end
    res[#res + 1] = line
  end
  text = table.concat(res, "\n")
  return (text:gsub("\n\n\n+", "\n\n"):gsub("^%s+", ""))
end

-- walk the MIME tree: collect the best text and the attachments
local function walk(head, body, acc)
  local h = parse_headers(head)
  local ct = (h["content-type"] or "text/plain"):lower(); local mime = ct:match("^%s*([%w%.%+%-/]+)") or "text/plain"
  local enc = (h["content-transfer-encoding"] or "7bit"):lower()
  if mime:match("^multipart/") then
    local bd = param(h["content-type"], "boundary"); if not bd then return end
    local esc = bd:gsub("%p", "%%%0"); local parts, pos = {}, 1
    local first = body:find("%-%-" .. esc)
    if not first then return end
    pos = first
    while true do
      local s, e = body:find("%-%-" .. esc .. "[^\n]*\n", pos); if not s then break end
      local ns = body:find("\n%-%-" .. esc, e); if not ns then break end
      parts[#parts + 1] = body:sub(e + 1, ns); pos = ns + 1
    end
    for _, p in ipairs(parts) do local ph, pb = split_msg(p); walk(ph, pb, acc) end
    return
  end
  local disp = (h["content-disposition"] or ""):lower()
  local fname = param(h["content-disposition"] or "", "filename") or param(h["content-type"] or "", "name")
  local data = body
  if enc == "base64" then data = unb64(body) elseif enc == "quoted-printable" then data = unqp(body, false) end
  local isbook = mime == "application/epub+zip" or (fname and fname:lower():match("%.epub$"))
  if isbook and not mime:match("^text/") then
    local k = #acc.books + 1
    acc.books[k] = { name = decode_header(fname or "book.epub"), size = #data, data = (acc.want == k) and data or nil }
    acc.att[#acc.att + 1] = { name = acc.books[k].name, size = #data }
  elseif mime == "text/calendar" or (fname and fname:lower():match("%.ics$")) then
    acc.ics = acc.ics or data
  elseif disp:match("^attachment") or (fname and not mime:match("^text/")) then
    acc.att[#acc.att + 1] = { name = decode_header(fname or "attachment"), size = #data }
  elseif mime == "text/plain" then
    if not acc.plain then acc.plain = to_cp(data, param(h["content-type"] or "", "charset")) end
  elseif mime == "text/html" then
    if not acc.html then
      local cs = param(h["content-type"] or "", "charset")
      acc.html = strip_html(to_cp(data, cs))
      local c = (cs or "utf-8"):lower()   -- the page itself for the app's HTML reader, which reads UTF-8
      acc.page = (c:find("8859") or c:find("1252") or c == "latin1" or c == "us-ascii") and cp1252_to_u(data) or data
    end
  elseif fname then acc.att[#acc.att + 1] = { name = decode_header(fname), size = #data }
  end
end

-- an invitation (iCalendar): the first VEVENT as one line  \2EVENT|start|end|allday|repeat|title|place|organizer
-- times are YYYYMMDDHHMM, with a Z when they are UTC (the app turns them into your time); repeat is "type,every,until,days" or 0
local function ics_event(data)
  data = data:gsub("\r\n", "\n"):gsub("\r", "\n"):gsub("\n[ \t]", "")
  local ev = data:match("BEGIN:VEVENT\n(.-)\nEND:VEVENT"); if not ev then return nil end
  local function prop(name)
    for line in ev:gmatch("[^\n]+") do
      local k, v = line:match("^([%w%-]+)[^:]*:(.*)$")
      if k and k:upper() == name then return v, line:match("^[^:]*") end
    end
  end
  local function unesc(v) return ((v or ""):gsub("\\n", " "):gsub("\\N", " "):gsub("\\,", ","):gsub("\\;", ";"):gsub("\\\\", "\\"):gsub("|", "/")) end
  local sv, sp = prop("DTSTART"); if not sv then return nil end
  local allday = sp:upper():find("VALUE=DATE") and not sp:upper():find("DATE%-TIME") or #sv == 8
  local function when(v) local y, m, d, H, M, z = v:match("^(%d%d%d%d)(%d%d)(%d%d)T?(%d*)(%d*)%d*(Z?)"); if not y then return nil end
    H = H ~= "" and H or "00"; M = M ~= "" and M or "00"
    if #H == 1 then H = "0" .. H end
    return y .. m .. d .. H:sub(1, 2) .. (M:sub(1, 2) ~= "" and M:sub(1, 2) or "00") .. (allday and "" or z) end
  local st = when(sv); if not st then return nil end
  local evv = prop("DTEND"); local en = evv and when(evv) or st
  local function dn(y, m, d) -- days since 1970
    y = m <= 2 and y - 1 or y; local era = math.floor(y / 400); local yoe = y - era * 400
    local doy = math.floor((153 * (m > 2 and m - 3 or m + 9) + 2) / 5) + d - 1
    return era * 146097 + yoe * 365 + math.floor(yoe / 4) - math.floor(yoe / 100) + doy - 719468 end
  local function civil(z) z = z + 719468; local era = math.floor(z / 146097); local doe = z - era * 146097
    local yoe = math.floor((doe - math.floor(doe / 1460) + math.floor(doe / 36524) - math.floor(doe / 146096)) / 365)
    local y = yoe + era * 400; local doy = doe - (365 * yoe + math.floor(yoe / 4) - math.floor(yoe / 100)); local mp = math.floor((5 * doy + 2) / 153)
    local d = doy - math.floor((153 * mp + 2) / 5) + 1; local m = mp < 10 and mp + 3 or mp - 9; if m <= 2 then y = y + 1 end
    return y, m, d end
  local rep = "0"
  local rr = prop("RRULE")
  if rr then
    local f = rr:match("FREQ=(%a+)"); local iv = tonumber(rr:match("INTERVAL=(%d+)")) or 1
    local types = { DAILY = 1, WEEKLY = 2, MONTHLY = 4, YEARLY = 5 }
    local ty = types[f or ""]
    if ty then
      local y, m, d = tonumber(st:sub(1, 4)), tonumber(st:sub(5, 6)), tonumber(st:sub(7, 8))
      local days = rr:match("BYDAY=([%w,%-%+]+)"); local mask = 0
      local names = { SU = 0, MO = 1, TU = 2, WE = 3, TH = 4, FR = 5, SA = 6 }
      local ndays = 0
      if days then for dd in days:gmatch("%a%a") do if names[dd] then mask = mask + 2 ^ names[dd]; ndays = ndays + 1 end end end
      local until_ = rr:match("UNTIL=(%d%d%d%d%d%d%d%d)"); local count = tonumber(rr:match("COUNT=(%d+)"))
      if not until_ and count and (ndays <= 1 or ty ~= 2) then
        local last = dn(y, m, d)
        if ty == 1 then last = last + (count - 1) * iv elseif ty == 2 then last = last + (count - 1) * 7 * iv
        elseif ty == 4 then local mm = m - 1 + (count - 1) * iv; local yy, m2 = civil(dn(y + math.floor(mm / 12), mm % 12 + 1, 1)); last = dn(y + math.floor(mm / 12), mm % 12 + 1, math.min(d, 28))
        else last = dn(y + (count - 1) * iv, m, math.min(d, 28)) end
        local ey, em, ed = civil(last); until_ = string.format("%04d%02d%02d", ey, em, ed)
      end
      rep = ty .. "," .. iv .. "," .. (until_ or "0") .. "," .. (ty == 2 and (mask ~= 0 and mask or 0) or 0)
    end
  end
  local org, op = prop("ORGANIZER"); local oname = op and op:match('CN="?([^";:]+)') or nil
  org = oname or (org and org:gsub("^[mM][aA][iI][lL][tT][oO]:", "")) or ""
  -- a ninth field: 1 when the invitation can be answered (an organizer with an address, and a METHOD that asks for an answer)
  local meth = (data:match("\nMETHOD:(%a+)") or "REQUEST"):upper()
  local _, orgline = prop("ORGANIZER"); local ov = prop("ORGANIZER")
  local canrsvp = (ov and ov:lower():find("mailto:", 1, true) and meth == "REQUEST") and "1" or "0"
  return table.concat({ "\2EVENT", st, en, allday and "1" or "0", rep, unesc(prop("SUMMARY") or ""), unesc(prop("LOCATION") or ""), unesc(org), canrsvp }, "|")
end

local function readall(f) local fh = f == "-" and io.stdin or assert(io.open(f, "rb")); local s = fh:read("*a"); if fh ~= io.stdin then fh:close() end; return s end
local function clean(s) return (s:gsub("\r\n", "\n"):gsub("\r", "\n"):gsub("[%z\2-\8\11\12\14-\31]", "")) end

-- the message as a page for the Mail app's HTML reader (apps/khtml.h): who, when and what on top, without the parts that are
-- never shown, and short enough for the Kindle's memory
local PAGEMAX = 48000
local function page(h, acc)
  local function esc(s) return (tostring(s):gsub("&", "&amp;"):gsub("<", "&lt;"):gsub(">", "&gt;")) end
  local function utf(s) return U8 and s or cp1252_to_u(s) end   -- header texts come in the app's charset
  local t = acc.page:gsub("%z", ""):gsub("<!%-%-.-%-%->", "")
  for _, n in ipairs({ "[sS][tT][yY][lL][eE]", "[sS][cC][rR][iI][pP][tT]", "[hH][eE][aA][dD]" }) do t = t:gsub("<" .. n .. "[%s>].-</" .. n .. "%s*>", "") end
  -- what a sender hides (preview text, filler for phones) would be plain text here
  for _, n in ipairs({ "[dD][iI][vV]", "[sS][pP][aA][nN]", "[pP]" }) do
    t = t:gsub("<" .. n .. "%s[^>]->.-</" .. n .. "%s*>", function(e)
      local open = e:match("^<[^>]*>"):lower():gsub("%s", "")
      if open:find("display:none", 1, true) or open:find("visibility:hidden", 1, true) then return "" end
    end)
  end
  t = t:gsub("&zwnj;", ""):gsub("&zwj;", ""):gsub("&shy;", ""):gsub("\226\128[\139\140\141]", "")
  t = t:gsub("%s+", " ")
  if #t > PAGEMAX then t = t:sub(1, PAGEMAX):gsub("<[^>]*$", ""):gsub("[\128-\255]+$", "") .. "<p><i>(cut here: the message is longer)</i></p>" end
  local name, addr = address(h["from"]); local tn = address(h["to"])
  local out = { "<p><b>From:</b> ", esc(utf(name)), " &lt;", esc(addr), "&gt;<br><b>To:</b> ", esc(utf(tn)), "<br><b>Date:</b> ",
    esc((h["date"] or ""):gsub(" [+-]%d%d%d%d.*$", "")), "<br><b>Subject:</b> ", esc(utf(decode_header(h["subject"] or ""))), "</p><hr>", t }
  if #acc.att > 0 then
    out[#out + 1] = "<hr><p><b>Attached:</b></p><ul>"
    for _, a in ipairs(acc.att) do out[#out + 1] = "<li>" .. esc(utf(a.name)) .. string.format(" (%d KB)</li>", math.max(1, math.floor(a.size / 1024 + 0.5))) end
    out[#out + 1] = "</ul>"
  end
  return table.concat(out)
end

local cmd = arg[1]
if cmd == "hdr" then
  for i = 2, #arg do
    local uid = arg[i]:match("(%d+)%.hdr$") or "0"
    local ok, raw = pcall(readall, arg[i])
    if ok then
      local h = parse_headers((split_msg(raw)))
      local name, addr = address(h["from"])
      local subj = decode_header(h["subject"] or ""); if subj == "" then subj = "(no subject)" end
      print(table.concat({ uid, (name:gsub("|", " ")), addr, date_key(h["date"]), (subj:gsub("|", "/")), (h["message-id"] or ""), (h["in-reply-to"] or "") }, "|"))
    end
  end
elseif cmd == "body" then
  local raw = readall(arg[2]); local head, body = split_msg(raw)
  local h = parse_headers(head); local acc = { att = {}, books = {} }
  walk(head, body, acc)
  local text = clean(acc.plain or acc.html or "")
  if arg[3] and acc.page then
    local f = io.open(arg[3], "wb")
    if f then f:write(page(h, acc)); f:close() end
  end
  if acc.ics then local ok, evl = pcall(ics_event, acc.ics); if ok and evl then io.write(evl, "\n") end end
  -- books (EPUB) in the message: \3BOOK|number|name|KB, one line each (the app shows a card with Add to Reader; the first three)
  for i, bk in ipairs(acc.books) do
    if i > 3 then break end
    io.write("\3BOOK|", i, "|", (bk.name:gsub("[|\r\n\1-\8]", " ")), "|", math.max(1, math.floor(bk.size / 1024 + 0.5)), "\n")
  end
  local name, addr = address(h["from"]); local tn, ta = address(h["to"])
  io.write("From: ", name, " <", addr, ">\n", "To: ", tn, "\n", "Date: ", (h["date"] or ""):gsub(" [+-]%d%d%d%d.*$", ""), "\n", "Subject: ", decode_header(h["subject"] or ""), "\n\n")
  io.write(text:gsub("%s+$", ""), "\n")
  if #acc.att > 0 then
    io.write("\n---\nAttached:\n")
    for _, a in ipairs(acc.att) do io.write(string.format("  %s (%d KB)\n", a.name, math.max(1, math.floor(a.size / 1024 + 0.5)))) end
  end
  local urls = {}; for u in (acc.plain or acc.html or ""):gmatch("https?://[%w%-%._~:/%?#%[%]@!%$&'%(%)%*%+,;=%%]+") do urls[#urls + 1] = u end
  if #urls > 0 then io.write("\nLinks:\n"); for i = 1, math.min(#urls, 5) do io.write("  ", urls[i], "\n") end end
elseif cmd == "savebook" then
  -- lua mail.lua savebook FILE NUMBER DIR: the NUMBERth EPUB of the message into DIR; prints "ok|name" or "error|why"
  local raw = readall(arg[2]); local head, body = split_msg(raw)
  local acc = { att = {}, books = {}, want = tonumber(arg[3]) }
  walk(head, body, acc)
  local bk = acc.books[acc.want or 0]
  if not bk or not bk.data then print("error|that book is not in the message"); os.exit(0) end
  if #bk.data < 4 or bk.data:sub(1, 2) ~= "PK" then print("error|that file is not an EPUB"); os.exit(0) end
  -- a file name that is safe on the Kindle: no folders, no odd characters, ends with .epub, never over a book that is there
  local nm = bk.name:gsub("^.*[/\\]", ""):gsub("[^%w%._%- %(%)\128-\255]", "_"):gsub("^%.+", ""):gsub("%s+$", "")
  if nm == "" then nm = "book" end
  if not nm:lower():match("%.epub$") then nm = nm .. ".epub" end
  if #nm > 120 then nm = nm:sub(1, 112) .. ".epub" end
  local dir = arg[4]; local stem, k = nm:gsub("%.[eE][pP][uU][bB]$", ""), 1
  local path = dir .. "/" .. nm
  while true do local fh = io.open(path, "rb"); if not fh then break end; fh:close(); k = k + 1; nm = stem .. "-" .. k .. ".epub"; path = dir .. "/" .. nm end
  local out = io.open(path .. ".part", "wb")
  if not out then print("error|cannot write to the books folder"); os.exit(0) end
  out:write(bk.data); out:close()
  if not os.rename(path .. ".part", path) then os.remove(path .. ".part"); print("error|cannot write to the books folder"); os.exit(0) end
  print("ok|" .. nm)
elseif cmd == "rsvp" then
  -- lua mail.lua rsvp FILE FROM NAME yes|no|maybe: the answer to the invitation in the message, as a mail (To: the organizer) with an
  -- iCalendar part (METHOD:REPLY, PARTSTAT of the answer) that mail programs read as the answer. Nothing printed and exit 1 if it can't be made.
  local raw = readall(arg[2]); local head, body = split_msg(raw)
  local h = parse_headers(head); local acc = { att = {}, books = {} }
  walk(head, body, acc)
  local from, fname, ans = arg[3] or "", arg[4] or "", arg[5]
  local part = ({ yes = "ACCEPTED", no = "DECLINED", maybe = "TENTATIVE" })[ans or ""]
  local verb = ({ yes = "Accepted", no = "Declined", maybe = "Tentative" })[ans or ""]
  if not acc.ics or not part or from == "" then io.stderr:write("rsvp: no invitation\n"); os.exit(1) end
  local data = acc.ics:gsub("\r\n", "\n"):gsub("\r", "\n"):gsub("\n[ \t]", "")
  local ev = data:match("BEGIN:VEVENT\n(.-)\nEND:VEVENT"); if not ev then io.stderr:write("rsvp: no event\n"); os.exit(1) end
  local function line(name) for l in ev:gmatch("[^\n]+") do local k = l:match("^([%w%-]+)"); if k and k:upper() == name then return l end end end
  local ol = line("ORGANIZER"); local to = ol and ol:match("[mM][aA][iI][lL][tT][oO]:([^%s;>]+)")
  if not to then local _, a = address(h["reply-to"] or h["from"] or ""); to = a end
  if not to or not to:match("^[%w%.%+_%-']+@[%w%.%-]+$") then io.stderr:write("rsvp: no organizer address\n"); os.exit(1) end
  local function clean1(v) return (v or ""):gsub("[\r\n\"]", " ") end
  local summary = (line("SUMMARY") or ""):match("^[^:]*:(.*)$") or ""
  local cal = { "BEGIN:VCALENDAR", "PRODID:-//pocket-pumpkin//Mail//EN", "VERSION:2.0", "METHOD:REPLY", "BEGIN:VEVENT" }
  for _, k in ipairs({ "UID", "RECURRENCE-ID", "SEQUENCE" }) do local l = line(k); if l then cal[#cal + 1] = l end end
  cal[#cal + 1] = "DTSTAMP:" .. os.date("!%Y%m%dT%H%M%SZ")
  cal[#cal + 1] = ol or ("ORGANIZER:mailto:" .. to)
  cal[#cal + 1] = "ATTENDEE;PARTSTAT=" .. part .. (fname ~= "" and (";CN=\"" .. clean1(cp1252_to_utf8(fname)) .. "\"") or "") .. ":mailto:" .. from
  for _, k in ipairs({ "DTSTART", "DTEND" }) do local l = line(k); if l then cal[#cal + 1] = l end end
  if summary ~= "" then cal[#cal + 1] = "SUMMARY:" .. summary end
  cal[#cal + 1] = "END:VEVENT"; cal[#cal + 1] = "END:VCALENDAR"
  local function ew(v) if not v:find("[\128-\255]") then return v end return "=?UTF-8?B?" .. b64(cp1252_to_utf8(v)) .. "?=" end
  local sj = decode_header(h["subject"] or ""); local sm = summary:gsub("\\n", " "):gsub("\\,", ","):gsub("\\;", ";"):gsub("\\\\", "\\")
  local who = fname ~= "" and fname or from
  local says = ({ yes = " has accepted: ", no = " has declined: ", maybe = " has tentatively accepted: " })[ans]
  local bd = "=_pp" .. os.time() .. math.random(1000, 9999)
  local out = {}
  out[#out + 1] = "From: " .. (fname ~= "" and (ew(fname) .. " ") or "") .. "<" .. from .. ">"
  out[#out + 1] = "To: <" .. to .. ">"
  out[#out + 1] = "Subject: " .. ew(verb .. ": " .. (sm ~= "" and sm or sj))
  out[#out + 1] = "Date: " .. os.date("!%a, %d %b %Y %H:%M:%S +0000")
  out[#out + 1] = "Message-ID: <" .. os.time() .. "." .. math.random(100000, 999999) .. "@" .. (from:match("@(.*)") or "kindle") .. ">"
  if (h["message-id"] or "") ~= "" then out[#out + 1] = "In-Reply-To: " .. h["message-id"]; out[#out + 1] = "References: " .. h["message-id"] end
  out[#out + 1] = "MIME-Version: 1.0"
  out[#out + 1] = "Content-Type: multipart/alternative; boundary=\"" .. bd .. "\""
  out[#out + 1] = ""
  local function b64lines(t) local e = b64(t); for i = 1, #e, 76 do out[#out + 1] = e:sub(i, i + 75) end end
  out[#out + 1] = "--" .. bd; out[#out + 1] = "Content-Type: text/plain; charset=UTF-8"; out[#out + 1] = "Content-Transfer-Encoding: base64"; out[#out + 1] = ""
  b64lines(cp1252_to_utf8(who .. says .. (sm ~= "" and sm or sj)) .. "\n")
  out[#out + 1] = "--" .. bd; out[#out + 1] = "Content-Type: text/calendar; charset=UTF-8; method=REPLY"; out[#out + 1] = "Content-Transfer-Encoding: base64"; out[#out + 1] = ""
  b64lines(table.concat(cal, "\r\n") .. "\r\n")
  out[#out + 1] = "--" .. bd .. "--"
  io.write(table.concat(out, "\r\n"), "\r\n")
elseif cmd == "build" then
  local from, fname = arg[2] or "me@example.com", arg[3] or ""
  local inp = clean(readall("-")); local head, body = inp:match("^(.-)\n\n(.*)$"); if not head then head, body = inp, "" end
  local to, subj, irt = "", "", ""
  for line in head:gmatch("[^\n]+") do
    local k, v = line:match("^(%a[%w%-]*):%s*(.*)$"); k = k and k:lower()
    if k == "to" then to = v elseif k == "subject" then subj = v elseif k == "in-reply-to" then irt = v end
  end
  local function ew(v) if not v:find("[\128-\255]") then return v end return "=?UTF-8?B?" .. b64(cp1252_to_utf8(v)) .. "?=" end
  local out = {}
  out[#out + 1] = "From: " .. (fname ~= "" and (ew(fname) .. " ") or "") .. "<" .. from .. ">"
  out[#out + 1] = "To: " .. to
  out[#out + 1] = "Subject: " .. ew(subj)
  out[#out + 1] = "Date: " .. os.date("!%a, %d %b %Y %H:%M:%S +0000")
  out[#out + 1] = "Message-ID: <" .. os.time() .. "." .. math.random(100000, 999999) .. "@" .. (from:match("@(.*)") or "kindle") .. ">"
  if irt ~= "" then out[#out + 1] = "In-Reply-To: " .. irt; out[#out + 1] = "References: " .. irt end
  out[#out + 1] = "MIME-Version: 1.0"; out[#out + 1] = "Content-Type: text/plain; charset=UTF-8"; out[#out + 1] = "Content-Transfer-Encoding: base64"
  out[#out + 1] = ""
  local enc = b64(cp1252_to_utf8(body:gsub("%s+$", "") .. "\n"))
  for i = 1, #enc, 76 do out[#out + 1] = enc:sub(i, i + 75) end
  io.write(table.concat(out, "\r\n"), "\r\n")
else
  io.stderr:write("mail.lua hdr|body|build\n"); os.exit(1)
end
