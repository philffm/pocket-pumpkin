-- mail.lua: the mail parts of mail.sh that a shell can't do. Plain Lua (5.1 to 5.4, no libraries).
--   lua mail.lua hdr FILE...        index lines "uid|name|address|date sortable|subject" from header files named <uid>.hdr
--   lua mail.lua body FILE          a message (RFC 822) as flat text, Windows-1252, for the app; attachments listed at the end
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
local function utf8_to_cp1252(s) if U8 then return (s:gsub("[\240-\247][\128-\191]*", "?")) end return utf8_to_cp1252_(s) end
local function cp1252_to_utf8(s) if U8 then return s end return cp1252_to_utf8_(s) end
local function cp1252_to_u(s) return cp1252_to_utf8_(s) end   -- Latin-1 / Windows-1252 text to UTF-8, always
local function to_cp(text, charset)
  charset = (charset or "utf-8"):lower()
  if charset:find("8859%-15") or charset:find("1252") or charset:find("8859%-1") or charset == "latin1" or charset == "us-ascii" then return U8 and cp1252_to_u(text) or text end
  return utf8_to_cp1252(text)
end

local b64v = {}; do local a = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; for i = 1, 64 do b64v[a:byte(i)] = i - 1 end end
local function unb64(s)
  local out, acc, bits = {}, 0, 0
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
  for line in (head .. "\n"):gmatch("([^\n]*)\n") do
    line = line:gsub("\r$", "")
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

local function strip_html(t)
  t = t:gsub("<[sS][tT][yY][lL][eE].-</[sS][tT][yY][lL][eE]>", ""):gsub("<[sS][cC][rR][iI][pP][tT].-</[sS][cC][rR][iI][pP][tT]>", "")
  t = t:gsub("<[bB][rR]%s*/?>", "\n"):gsub("</[pP]>", "\n\n"):gsub("</[dD][iI][vV]>", "\n"):gsub("</[lL][iI]>", "\n"):gsub("<[lL][iI][^>]*>", "- ")
  t = t:gsub("<[^>]*>", "")
  local ent = { amp = "&", lt = "<", gt = ">", quot = '"', nbsp = " ", apos = "'", euro = "\226\130\172" }
  t = t:gsub("&#(%d+);", function(n) n = tonumber(n); if n < 128 then return string.char(n) end if U8 then if n < 2048 then return string.char(192 + math.floor(n / 64), 128 + n % 64) elseif n < 65536 then return string.char(224 + math.floor(n / 4096), 128 + math.floor(n / 64) % 64, 128 + n % 64) end return "?" end return utf8_to_cp1252_(cp1252_to_utf8_(string.char(n < 256 and n or 63))) end)
  t = t:gsub("&(%a+);", function(e) return ent[e] or "" end)
  return (t:gsub("\n\n\n+", "\n\n"))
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
  if disp:match("^attachment") or (fname and not mime:match("^text/")) then
    acc.att[#acc.att + 1] = { name = decode_header(fname or "attachment"), size = #data }
  elseif mime == "text/plain" then
    if not acc.plain then acc.plain = to_cp(data, param(h["content-type"] or "", "charset")) end
  elseif mime == "text/html" then
    if not acc.html then acc.html = strip_html(to_cp(data, param(h["content-type"] or "", "charset"))) end
  elseif fname then acc.att[#acc.att + 1] = { name = decode_header(fname), size = #data }
  end
end

local function readall(f) local fh = f == "-" and io.stdin or assert(io.open(f, "rb")); local s = fh:read("*a"); if fh ~= io.stdin then fh:close() end; return s end
local function clean(s) return (s:gsub("\r\n", "\n"):gsub("\r", "\n"):gsub("[%z\1-\8\11\12\14-\31]", "")) end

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
  local h = parse_headers(head); local acc = { att = {} }
  walk(head, body, acc)
  local text = clean(acc.plain or acc.html or "")
  local name, addr = address(h["from"]); local tn, ta = address(h["to"])
  io.write("From: ", name, " <", addr, ">\n", "To: ", tn, "\n", "Date: ", (h["date"] or ""):gsub(" [+-]%d%d%d%d.*$", ""), "\n", "Subject: ", decode_header(h["subject"] or ""), "\n\n")
  io.write(text:gsub("%s+$", ""), "\n")
  if #acc.att > 0 then
    io.write("\n---\nAttached:\n")
    for _, a in ipairs(acc.att) do io.write(string.format("  %s (%d KB)\n", a.name, math.max(1, math.floor(a.size / 1024 + 0.5)))) end
  end
  local urls = {}; for u in (acc.plain or acc.html or ""):gmatch("https?://[%w%-%._~:/%?#%[%]@!%$&'%(%)%*%+,;=%%]+") do urls[#urls + 1] = u end
  if #urls > 0 then io.write("\nLinks:\n"); for i = 1, math.min(#urls, 5) do io.write("  ", urls[i], "\n") end end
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
