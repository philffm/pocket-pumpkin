-- listen.lua: the text and JSON side of listen.sh (Lua 5.1, what the Kindle has). Everything kept for the helper is UTF-8;
-- everything written for the Palm app is Windows-1252 with "|" and line breaks taken out.
--   lua listen.lua stations FILE           radio-browser.info /json/stations/search answer -> "url|name|info|uuid" lines
--                                          (only streams audio.sh's FFmpeg plays: MP3, AAC, AAC+, OGG, OPUS, FLAC; no HLS,
--                                          none that failed radio-browser's last check)
--   lua listen.lua clickurl FILE           the stream address of a /json/url/<uuid> answer (empty when none)
--   lua listen.lua servers FILE            the host names of a /json/servers answer
--   lua listen.lua feed FILE               an RSS (or Atom) podcast feed -> "#title<TAB>name", then
--                                          "guid<TAB>url<TAB>pub<TAB>secs<TAB>title" lines, newest first, at most 150
--   lua listen.lua dirsearch FILE OUTDIR   gpodder.net /search.json answer -> OUTDIR/podfound ("title|info") and
--                                          OUTDIR/pod/found (the feed addresses, one a line, same order)
--   lua listen.lua librivox FILE OUTDIR    LibriVox /api/feed/audiobooks answer -> OUTDIR/podfound ("title|author, language, length") and
--                                          OUTDIR/pod/found (the RSS addresses, same order): a book is a podcast, its chapters are episodes
--   lua listen.lua views DIR [ID]          DIR/podcasts for the app (and DIR/episodes for podcast ID) from DIR/pod
--   lua listen.lua palm                    stdin UTF-8 -> stdout Windows-1252 (one line)
--   lua listen.lua subsin FILE             GPodderSync GET subscriptions -> "ts N", then "+url" / "-url" lines
--   lua listen.lua subsout FILE            "+url" / "-url" lines -> the JSON body of subscription_change/create
--   lua listen.lua actsin FILE DIR         GPodderSync GET episode_action -> merged into DIR/pod/pos (latest wins);
--                                          prints "ts N" and "changed N"
--   lua listen.lua actsout FILE            pending actions (TSV) -> the JSON body of episode_action/create
--   lua listen.lua ts FILE                 the "timestamp" of an answer
--   lua listen.lua mbrainz FILE ARTIST TITLE  the same line from a MusicBrainz recording search (when iTunes has none)
--   lua listen.lua icy                     stdin: a stream fetched with "Icy-MetaData: 1" and curl -i -> "artist<TAB>title"
--                                          of the song playing (nothing when the station names none)
--   lua listen.lua itunes FILE ARTIST TITLE  an iTunes search answer -> "year|artist|title|seconds" of the earliest release by
--                                          that artist under that title (nothing when unsure)
package.path = "./lib/?.lua;" .. package.path
local json = require("json")
local floor = math.floor

local function slurp(p) local f = io.open(p, "rb"); if not f then return nil end; local s = f:read("*a"); f:close(); return s end
local function put(p, s) local f = io.open(p .. ".tmp", "wb"); if not f then return false end; f:write(s); f:close(); return os.rename(p .. ".tmp", p) end
local function str(v) return type(v) == "string" and v or (type(v) == "number" and tostring(v) or "") end

-- ------------------------------------------------------------------ text
local function u8(c)
  if c < 128 then return string.char(c) end
  if c < 2048 then return string.char(192 + floor(c / 64), 128 + c % 64) end
  if c < 65536 then return string.char(224 + floor(c / 4096), 128 + floor(c / 64) % 64, 128 + c % 64) end
  return string.char(240 + floor(c / 262144), 128 + floor(c / 4096) % 64, 128 + floor(c / 64) % 64, 128 + c % 64)
end
local cp, back = {}, {}   -- Unicode -> Windows-1252 bytes 128-159, and back
do
  local u = { 8364, 0, 8218, 402, 8222, 8230, 8224, 8225, 710, 8240, 352, 8249, 338, 0, 381, 0, 0, 8216, 8217, 8220, 8221, 8226, 8211, 8212, 732, 8482, 353, 8250, 339, 0, 382, 376 }
  for i, v in ipairs(u) do if v > 0 then cp[v] = 127 + i; back[127 + i] = v end end
end
-- a few letters Palm fonts lack, close enough
local near = { [8203] = "", [8239] = " ", [8201] = " ", [8202] = " ", [8194] = " ", [8195] = " ", [8212] = "\151", [8722] = "-", [8208] = "-", [8209] = "-",
               [8242] = "'", [8243] = '"', [8228] = ".", [8260] = "/", [8470] = "No.", [8211] = "\150" }
local function palm(s)   -- UTF-8 -> Windows-1252; four-byte letters (emoji) left out, the rest "?"
  s = s:gsub("[\240-\247][\128-\191][\128-\191][\128-\191]", "")
  s = s:gsub("[\192-\239][\128-\191]+", function(q)
    local a, b, c = q:byte(1, 3)
    local v
    if a >= 224 then if not c then return "?" end; v = (a - 224) * 4096 + (b - 128) * 64 + (c - 128)
    else v = (a - 192) * 64 + (b - 128) end
    if v >= 160 and v < 256 then return string.char(v) end
    if cp[v] then return string.char(cp[v]) end
    if near[v] then return near[v] end
    if v >= 0x300 and v < 0x370 then return "" end   -- combining accents
    if v == 0xFE0F or v == 0x200D then return "" end
    return "?"
  end)
  return (s:gsub("[\128-\255]", function(c)   -- a lone byte that was not UTF-8: Latin-1 already, keep it
    return c end))
end
local function latin1to8(s) return (s:gsub("[\128-\255]", function(c) local b = c:byte(); return u8(back[b] or b) end)) end
local function isutf8(s)
  local i, n = 1, #s
  while i <= n do
    local c = s:byte(i)
    local k = c < 128 and 0 or (c >= 194 and c <= 223) and 1 or (c >= 224 and c <= 239) and 2 or (c >= 240 and c <= 244) and 3 or -1
    if k < 0 then return false end
    for j = 1, k do local d = s:byte(i + j); if not d or d < 128 or d > 191 then return false end end
    i = i + k + 1
  end
  return true
end
local function oneline(s) return (str(s):gsub("[%z\1-\31|]+", " "):gsub("  +", " "):gsub("^%s+", ""):gsub("%s+$", "")) end
local function cut(s, n)   -- at most n bytes, not inside a UTF-8 letter
  if #s <= n then return s end
  local i = n
  while i > 0 and s:byte(i + 1) and s:byte(i + 1) >= 128 and s:byte(i + 1) < 192 do i = i - 1 end
  return s:sub(1, i)
end
local function field(s, n) return (palm(cut(oneline(s), n or 120)):gsub("  +", " "):gsub("^ ", ""):gsub(" $", "")) end

local ents = { amp = "&", lt = "<", gt = ">", quot = '"', apos = "'", nbsp = "\194\160" }
local function unent(s)
  s = s:gsub("&#[xX](%x+);", function(h) local v = tonumber(h, 16); return v and v < 1114112 and u8(v) or "" end)
  s = s:gsub("&#(%d+);", function(d) local v = tonumber(d); return v and v < 1114112 and u8(v) or "" end)
  return (s:gsub("&(%a+);", function(n) return ents[n] or ("&" .. n .. ";") end))
end
local function xmltext(s)   -- the text of an element: CDATA kept as it is, tags and entities of the rest resolved
  if not s then return "" end
  local out, pos = {}, 1
  while true do
    local a, b = s:find("<!%[CDATA%[", pos, false)
    if not a then out[#out + 1] = unent((s:sub(pos):gsub("<[^>]*>", ""))); break end
    out[#out + 1] = unent((s:sub(pos, a - 1):gsub("<[^>]*>", "")))
    local e = s:find("]]>", b + 1, true)
    out[#out + 1] = s:sub(b + 1, (e or #s + 1) - 1)
    pos = e and e + 3 or #s + 1
  end
  return table.concat(out)
end

-- ------------------------------------------------------------------ dates
local function days(y, m, d)   -- days since 1970-01-01
  if m <= 2 then y = y - 1 end
  local era = floor((y >= 0 and y or y - 399) / 400)
  local yoe = y - era * 400
  local doy = floor((153 * (m + (m > 2 and -3 or 9)) + 2) / 5) + d - 1
  local doe = yoe * 365 + floor(yoe / 4) - floor(yoe / 100) + doy
  return era * 146097 + doe - 719468
end
local mons = { jan = 1, feb = 2, mar = 3, apr = 4, may = 5, jun = 6, jul = 7, aug = 8, sep = 9, oct = 10, nov = 11, dec = 12 }
local zones = { gmt = 0, ut = 0, utc = 0, z = 0, est = -5, edt = -4, cst = -6, cdt = -5, mst = -7, mdt = -6, pst = -8, pdt = -7, cet = 1, cest = 2 }
local function rfcdate(s)   -- "Wed, 12 Dec 2026 08:00:00 +0100" (RFC 822) or "2026-12-12T08:00:00Z" (ISO 8601) -> unix UTC, 0 when unreadable
  s = oneline(s)
  local d, mo, y, h, mi, se, z = s:match("(%d+)%s+(%a+)%s+(%d+)%s+(%d+):(%d+):?(%d*)%s*([%+%-]?%w*)")
  local mon
  if d then mon = mons[mo:sub(1, 3):lower()] end
  if not mon then
    local Y, M, D, hh, mm, ss, zz = s:match("(%d%d%d%d)%-(%d%d)%-(%d%d)[T ](%d%d):(%d%d):?(%d*)%.?%d*%s*(%S*)")
    if not Y then return 0 end
    y, mon, d, h, mi, se, z = Y, tonumber(M), D, hh, mm, ss, zz
  end
  y = tonumber(y); if y < 100 then y = y + 2000 end
  local t = days(y, mon, tonumber(d)) * 86400 + tonumber(h) * 3600 + tonumber(mi) * 60 + (tonumber(se) or 0)
  z = z or ""
  local sign, zh, zm = z:match("^([%+%-])(%d%d):?(%d%d)$")
  if sign then
    local off = tonumber(zh) * 3600 + tonumber(zm) * 60
    t = sign == "+" and t - off or t + off
  elseif zones[z:lower()] then t = t - zones[z:lower()] * 3600 end
  return t
end
local function dur(s)   -- itunes:duration: "3605", "60:05" or "1:00:05"
  s = oneline(s)
  local a, b, c = s:match("^(%d+):(%d+):(%d+)")
  if a then return tonumber(a) * 3600 + tonumber(b) * 60 + tonumber(c) end
  a, b = s:match("^(%d+):(%d+)")
  if a then return tonumber(a) * 60 + tonumber(b) end
  a = s:match("^(%d+)")
  return a and tonumber(a) or 0
end

-- ------------------------------------------------------------------ feeds
local function attr(tag, name)
  return tag:match("%s" .. name .. '%s*=%s*"([^"]*)"') or tag:match("%s" .. name .. "%s*=%s*'([^']*)'")
end
local function elem(block, name)   -- the inside of the first <name ...>...</name> (name may have a prefix: itunes:duration)
  local pat = name:gsub("%-", "%%-")
  local _, b = block:find("<" .. pat .. "[%s/>]")
  if not b then return nil end
  local gt = block:find(">", b, true)
  if not gt then return nil end
  if block:sub(gt - 1, gt - 1) == "/" then return "" end
  local e = block:find("</" .. pat .. "%s*>", gt + 1)
  return e and block:sub(gt + 1, e - 1) or nil
end
local function parsefeed(x)
  local enc = (x:sub(1, 200):match('encoding%s*=%s*["\']([^"\']+)') or ""):lower()
  if enc:match("8859") or enc:match("1252") or (enc == "" and not isutf8(x)) then x = latin1to8(x) end
  x = x:gsub("^\239\187\191", "")
  x = x:gsub("<!%-%-.-%-%->", "")
  local first = x:find("<item[%s>]") or x:find("<entry[%s>]") or #x
  local head = x:sub(1, first)
  local title = xmltext(elem(head, "title") or "")
  local eps = {}
  local function add(block, atom)
    local t = oneline(xmltext(elem(block, "title") or ""))
    local url, guid, pub, secs
    if atom then
      for tag in block:gmatch("<link[^>]*>") do if (attr(tag, "rel") or "") == "enclosure" then url = attr(tag, "href"); break end end
      guid = xmltext(elem(block, "id") or "")
      pub = rfcdate(xmltext(elem(block, "published") or elem(block, "updated") or ""))
    else
      local tag = block:match("<enclosure%s[^>]*>")
      url = tag and attr(tag, "url")
      if not url then local mc = block:match("<media:content%s[^>]*>"); url = mc and attr(mc, "url") end
      guid = xmltext(elem(block, "guid") or "")
      pub = rfcdate(xmltext(elem(block, "pubDate") or elem(block, "dc:date") or ""))
    end
    secs = dur(xmltext(elem(block, "itunes:duration") or ""))
    if not url or url == "" then return end
    url = oneline(unent(url)):gsub(" ", "%%20")
    if not url:match("^[Hh][Tt][Tt][Pp][Ss]?://") then return end   -- nothing but web addresses goes on to the player
    guid = oneline(guid); if guid == "" then guid = url end
    if t == "" then t = "Episode" end
    eps[#eps + 1] = { guid = guid:gsub("\t", " "), url = url, pub = pub, secs = secs, title = t:gsub("\t", " ") }
  end
  for block in x:gmatch("<item[%s>].-</item>") do add(block, false) end
  if #eps == 0 then for block in x:gmatch("<entry[%s>].-</entry>") do add(block, true) end end
  -- newest first; a feed without dates (LibriVox's chapters) is in reading order: by the first number of the title
  local undated = true
  local last = 0   -- a title without a number ("Preface", "Epilogue") stays where the feed has it, after the chapter before it
  for i, e in ipairs(eps) do e.i = i; e.n = tonumber(str(e.title):match("(%d+)")) or last; last = e.n; if e.pub ~= 0 then undated = false end end
  table.sort(eps, function(a, b)
    if undated then if a.n ~= b.n then return a.n < b.n end return a.i < b.i end
    if a.pub ~= b.pub then return a.pub > b.pub end
    return a.i < b.i
  end)
  return oneline(title), eps
end

-- ------------------------------------------------------------------ the helper's files
local function lines(p)
  local t = {}
  local f = io.open(p, "rb")
  if not f then return t end
  for l in f:lines() do if l ~= "" then t[#t + 1] = l end end
  f:close()
  return t
end
local function split(l)
  local t = {}
  for v in (l .. "\t"):gmatch("([^\t]*)\t") do t[#t + 1] = v end
  return t
end
-- pod/pos: "key<TAB>pos<TAB>total<TAB>played<TAB>ts", key = the guid (the address when there is none), ts = unix of the change
local function readpos(dir)
  local pos = {}
  for _, l in ipairs(lines(dir .. "/pod/pos")) do
    local f = split(l)
    if f[1] ~= "" then pos[f[1]] = { pos = tonumber(f[2]) or 0, total = tonumber(f[3]) or 0, played = f[4] == "1", ts = tonumber(f[5]) or 0 } end
  end
  return pos
end
local function writepos(dir, pos)
  local keys, out = {}, {}
  for k in pairs(pos) do keys[#keys + 1] = k end
  table.sort(keys)
  for _, k in ipairs(keys) do local p = pos[k]; out[#out + 1] = string.format("%s\t%d\t%d\t%s\t%d\n", k, p.pos, p.total, p.played and "1" or "0", p.ts) end
  put(dir .. "/pod/pos", table.concat(out))
end

local function views(dir, want)
  local pos = readpos(dir)
  local out = {}
  for _, l in ipairs(lines(dir .. "/pod/subs")) do   -- "id<TAB>feed<TAB>title<TAB>seen<TAB>fetched"
    local s = split(l)
    local eps = lines(dir .. "/pod/" .. s[1] .. ".eps")
    local new, unplayed, last = 0, 0, 0
    for _, e in ipairs(eps) do
      local f = split(e)
      local p = pos[f[1]]
      local pub = tonumber(f[3]) or 0
      if pub > last then last = pub end
      if not (p and p.played) then
        unplayed = unplayed + 1
        if pub > (tonumber(s[4]) or 0) and not (p and p.pos > 0) then new = new + 1 end
      end
    end
    -- id|new|unplayed|count|newest pub|fetched|title
    out[#out + 1] = string.format("%s|%d|%d|%d|%d|%s|%s\n", s[1], new, unplayed, #eps, last, tonumber(s[5]) or 0, field(s[3] ~= "" and s[3] or s[2], 80))
    if s[1] == want then
      local e2 = { "#pod " .. s[1] .. "\n", "#title " .. field(s[3] ~= "" and s[3] or s[2], 80) .. "\n" }
      for _, e in ipairs(eps) do
        local f = split(e)
        local p = pos[f[1]] or { pos = 0, total = 0, played = false }
        local secs = tonumber(f[4]) or 0
        if secs == 0 then secs = p.total end
        -- pub|secs|pos|played|new|title
        e2[#e2 + 1] = string.format("%d|%d|%d|%s|%s|%s\n", tonumber(f[3]) or 0, secs, p.pos, p.played and "1" or "0",
          ((tonumber(f[3]) or 0) > (tonumber(s[4]) or 0) and not p.played and p.pos == 0) and "1" or "0", field(f[5], 100))
      end
      put(dir .. "/episodes", table.concat(e2))
    end
  end
  put(dir .. "/podcasts", table.concat(out))
end

-- ------------------------------------------------------------------ main
local mode = arg[1]
-- ------------------------------------------------------------------ the song a live station names (Backspin's radio)
local function simple(x)   -- for comparing names: lower case, letters and digits only (other alphabets kept as they are)
  return (x:lower():gsub("&", "and"):gsub("[%z\1-\47\58-\64\91-\96\123-\127]", ""))
end
local function bare(x)   -- without "(Radio Edit)", "[live]", "feat. ...", "- 2011 Remaster"
  x = x:gsub("%s*%b()", ""):gsub("%s*%b[]", "")
  x = x:gsub("%s+[Ff][Ee]?[Aa]?[Tt]%.? .*$", ""):gsub("%s+%-%s+[^%-]*[Rr]emaster.*$", "")
  return (x:gsub("^%s+", ""):gsub("%s+$", ""))
end
if mode == "icy" then
  local r = io.stdin
  local step
  local function header()   -- one block of header lines; true when another one follows
    local line = r:read("*l")
    while line and line ~= "\r" and line ~= "" do
      local n = line:lower():match("^icy%-metaint:%s*(%d+)")
      if n then step = tonumber(n) end
      line = r:read("*l")
    end
  end
  local first = r:read(4)
  while first == "HTTP" or first == "ICY " do   -- redirects give one block each; an old server says ICY
    step = nil
    header()
    if step then break end
    first = r:read(4)
  end
  if not step or step > 65536 then os.exit(0) end
  for _ = 1, 4 do
    local audio = r:read(step)
    if not audio or #audio < step then break end
    local len = r:read(1)
    if not len then break end
    local meta = len:byte() > 0 and r:read(len:byte() * 16) or ""
    local song = meta and meta:match("StreamTitle='(.-)';")
    if song and song ~= "" then
      if not isutf8(song) then song = latin1to8(song) end
      local a, t = song:match("^(.-)%s+%-%s+(.+)$")
      local x, y = (a or ""):lower(), (t or ""):lower()   -- placeholders some stations send are no song
      if x:find("^unknown") or x:find("^various") or x == "artist" or y:find("^track%s*%d*$") or y:find("^unknown")
        or y:find("^untitled") or y:find("^no title") or y == "title" or x:find("commercial") or y:find("listener") then a = nil end   -- or the station's own slogan
      if a and simple(bare(a)) ~= "" and simple(bare(t)) ~= "" then io.write(oneline(bare(a)), "\t", oneline(bare(t)), "\n") end
      break
    end
  end
  os.exit(0)
end

if mode == "palm" then
  io.write(field(io.read("*l") or "", 200), "\n")
  return
end
if mode == "utf8" then   -- what the app typed (Windows-1252) -> UTF-8
  local s = io.read("*l") or ""
  if not isutf8(s) then s = latin1to8(s) end
  io.write(oneline(s), "\n")
  return
end
if mode == "subsout" then
  local add, rem = {}, {}
  for _, l in ipairs(lines(arg[2])) do
    local s, u = l:sub(1, 1), l:sub(2)
    if s == "+" then add[#add + 1] = u elseif s == "-" then rem[#rem + 1] = u end
  end
  io.write(json.encode({ add = add, remove = rem }))
  return
end
if mode == "actsout" then   -- TSV: feed, episode, guid, action, unix, started, position, total
  local acts = {}
  for _, l in ipairs(lines(arg[2])) do
    local f = split(l)
    if f[1] and f[2] and f[2] ~= "" then
      local a = { podcast = f[1], episode = f[2], action = f[4] ~= "" and f[4] or "play", timestamp = os.date("!%Y-%m-%dT%H:%M:%S", tonumber(f[5]) or 0) }
      if f[3] ~= "" and f[3] ~= f[2] then a.guid = f[3] end
      if a.action == "play" then a.started = tonumber(f[6]) or 0; a.position = tonumber(f[7]) or 0; a.total = tonumber(f[8]) or 0 end
      acts[#acts + 1] = a
    end
  end
  if #acts == 0 then io.write("[]") else io.write(json.encode(acts)) end
  return
end
if mode == "views" then views(arg[2], arg[3]); return end

local raw = slurp(arg[2] or "") or ""
if mode == "feed" then
  local title, eps = parsefeed(raw)
  if #eps == 0 and not raw:find("<rss", 1, true) and not raw:find("<feed", 1, true) and not raw:find("<channel", 1, true) then
    io.stderr:write("not a feed\n"); os.exit(1)
  end
  io.write("#title\t", (title:gsub("\t", " ")), "\n")
  for i, e in ipairs(eps) do
    if i > 150 then break end
    io.write(e.guid, "\t", e.url, "\t", e.pub, "\t", e.secs, "\t", e.title, "\n")
  end
  return
end

local t, err = json.decode(raw)
if t == nil then io.stderr:write("bad answer: ", tostring(err), "\n"); os.exit(1) end
if mode == "deezer" then   -- a Deezer search: the ids of the first three tracks with that title
  local ti, n = simple(arg[4] or ""), 0
  for _, x in ipairs(type(t) == "table" and type(t.data) == "table" and t.data or {}) do
    if n < 3 and simple(bare(str(x.title))) == ti and tonumber(x.id) then io.write(string.format("%.0f\n", tonumber(x.id))); n = n + 1 end
  end
elseif mode == "deezertrack" then
  local y = str(type(t) == "table" and t.release_date):match("^(%d%d%d%d)")
  local who = type(t) == "table" and type(t.artist) == "table" and str(t.artist.name) or ""
  if y and tonumber(y) > 1900 and simple(who):find(simple(arg[3] or ""), 1, true) then
    io.write(y, "|", field(who, 60), "|", field(bare(str(t.title)), 60), "|", tostring(floor(tonumber(t.duration) or 0)), "\n")
  end
elseif mode == "mbrainz" then   -- a MusicBrainz recording search: the earliest first release of that artist's song
  local a, ti, best = simple(arg[3] or ""), simple(arg[4] or ""), nil
  for _, x in ipairs(type(t) == "table" and type(t.recordings) == "table" and t.recordings or {}) do
    local y, who = str(x["first-release-date"]):match("^(%d%d%d%d)"), nil
    for _, c in ipairs(type(x["artist-credit"]) == "table" and x["artist-credit"] or {}) do
      if simple(str(c.name)):find(a, 1, true) then who = str(c.name) end
    end
    if y and who and simple(bare(str(x.title))) == ti and (not best or y < best.y) then
      best = { y = y, a = who, t = bare(str(x.title)), s = floor((tonumber(x.length) or 0) / 1000) }
    end
  end
  if best then io.write(best.y, "|", field(best.a, 60), "|", field(best.t, 60), "|", tostring(best.s), "\n") end
elseif mode == "itunes" then
  local a, ti, best = simple(arg[3] or ""), simple(arg[4] or ""), nil
  for _, x in ipairs(type(t) == "table" and type(t.results) == "table" and t.results or {}) do
    local y = str(x.releaseDate):match("^(%d%d%d%d)")
    if y and simple(str(x.artistName)):find(a, 1, true) and simple(bare(str(x.trackName))) == ti and (not best or y < best.y) then
      best = { y = y, a = str(x.artistName), t = bare(str(x.trackName)), s = floor((tonumber(x.trackTimeMillis) or 0) / 1000) }
    end
  end
  if best then io.write(best.y, "|", field(best.a, 60), "|", field(best.t, 60), "|", tostring(best.s), "\n") end
elseif mode == "stations" then
  local ok = { MP3 = true, AAC = true, ["AAC+"] = true, OGG = true, OPUS = true, FLAC = true }
  local n = 0
  for _, s in ipairs(type(t) == "table" and t or {}) do
    local url = oneline(str(s.url_resolved) ~= "" and str(s.url_resolved) or str(s.url))
    local codec = str(s.codec):upper()
    if url ~= "" and ok[codec] and tonumber(s.hls) ~= 1 and tonumber(s.lastcheckok) ~= 0 and not url:lower():find("%.m3u8") and n < 40 then
      local place = oneline(str(s.state))
      local country = oneline(str(s.country))
      if country == "" then country = oneline(str(s.countrycode)) end
      if place ~= "" and country ~= "" then place = place .. ", " .. country elseif place == "" then place = country end
      local br = tonumber(s.bitrate) or 0
      local info = place .. (place ~= "" and " \194\183 " or "") .. codec .. (br > 0 and (" " .. br .. " k") or "")
      io.write(url:gsub(" ", "%%20"), "|", field(s.name, 60), "|", field(info, 70), "|", oneline(str(s.stationuuid)):gsub("[^%w%-]", ""), "\n")
      n = n + 1
    end
  end
elseif mode == "clickurl" then
  if type(t) == "table" then io.write(oneline(str(t.url)):gsub(" ", "%%20"), "\n") end
elseif mode == "servers" then
  local seen = {}
  for _, s in ipairs(type(t) == "table" and t or {}) do
    local n = str(s.name)
    if n:match("^[%w%-%.]+$") and not seen[n] then seen[n] = true; io.write(n, "\n") end
  end
elseif mode == "dirsearch" then
  local dir = arg[3]
  local a, b = {}, {}
  for _, p in ipairs(type(t) == "table" and t or {}) do
    local u = oneline(str(p.url))
    if u:match("^https?://") and #a < 30 then
      local info = oneline(str(p.author))
      local subs = tonumber(p.subscribers) or 0
      if subs > 0 then info = info .. (info ~= "" and " \194\183 " or "") .. subs .. " listeners" end
      a[#a + 1] = field(p.title ~= "" and p.title or u, 80) .. "|" .. field(info, 80) .. "\n"
      b[#b + 1] = u .. "\n"
    end
  end
  put(dir .. "/pod/found", table.concat(b))
  put(dir .. "/podfound", table.concat(a))
  io.write(#a, "\n")
elseif mode == "librivox" then
  local dir = arg[3]
  local a, b = {}, {}
  for _, p in ipairs(type(t) == "table" and type(t.books) == "table" and t.books or {}) do
    local u = oneline(str(p.url_rss)):gsub("\\", "")
    if type(p) == "table" and u:match("^https?://") and #a < 30 then
      local au = type(p.authors) == "table" and p.authors[1]
      local who = type(au) == "table" and oneline(str(au.first_name) .. " " .. str(au.last_name)) or ""
      local secs = tonumber(p.totaltimesecs) or 0
      local info = who
      local lang = oneline(str(p.language))
      if lang ~= "" and lang ~= "English" then info = info .. (info ~= "" and ", " or "") .. lang end
      if secs > 0 then info = info .. (info ~= "" and ", " or "") .. floor(secs / 3600 + 0.5) .. " h" end
      a[#a + 1] = field(str(p.title) ~= "" and str(p.title) or u, 80) .. "|" .. field(info, 80) .. "\n"
      b[#b + 1] = u .. "\n"
    end
  end
  put(dir .. "/pod/found", table.concat(b))
  put(dir .. "/podfound", table.concat(a))
  io.write(#a, "\n")
elseif mode == "ts" then
  io.write(tostring(floor(tonumber(t.timestamp) or 0)), "\n")
elseif mode == "subsin" then
  io.write("ts ", tostring(floor(tonumber(t.timestamp) or 0)), "\n")
  for _, u in ipairs(type(t.add) == "table" and t.add or {}) do if type(u) == "string" then io.write("+", oneline(u), "\n") end end
  for _, u in ipairs(type(t.remove) == "table" and t.remove or {}) do if type(u) == "string" then io.write("-", oneline(u), "\n") end end
elseif mode == "actsin" then
  local dir = arg[3]
  local pos = readpos(dir)
  -- the episodes we know: the address leads to the key (guid) as well
  local byurl = {}
  for _, l in ipairs(lines(dir .. "/pod/subs")) do
    local s = split(l)
    for _, e in ipairs(lines(dir .. "/pod/" .. s[1] .. ".eps")) do local f = split(e); byurl[f[2]] = f[1]; byurl[f[1]] = f[1] end
  end
  local changed = 0
  for _, a in ipairs(type(t.actions) == "table" and t.actions or {}) do
    if type(a) == "table" and str(a.action):lower() == "play" then
      local key = byurl[str(a.guid)] or byurl[str(a.episode)] or (str(a.guid) ~= "" and str(a.guid)) or str(a.episode)
      local ts = rfcdate(str(a.timestamp))
      local p = pos[key]
      if key ~= "" and (not p or ts > p.ts) then
        local position, total = floor(tonumber(a.position) or 0), floor(tonumber(a.total) or 0)
        if position < 0 then position = 0 end
        if total < 0 then total = 0 end
        local played = total > 0 and position >= total - 30
        local np = played and 0 or position
        if not (p and p.pos == np and p.played == played) then   -- our own action coming back changes nothing
          pos[key] = { pos = np, total = total > 0 and total or (p and p.total or 0), played = played, ts = ts }
          changed = changed + 1
        end
      end
    end
  end
  if changed > 0 then writepos(dir, pos) end
  io.write("ts ", tostring(floor(tonumber(t.timestamp) or 0)), "\nchanged ", changed, "\n")
else
  io.stderr:write("unknown mode\n"); os.exit(2)
end
