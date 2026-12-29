-- departures.lua: a Transitous answer (JSON on stdin) -> lines for the Departures app (Windows-1252).
-- usage: lua departures.lua find|board|plan|live <seconds east of UTC>
--   find:  "id<TAB>name<TAB>lat,lon": stops, and addresses or places as "@lat,lon"  (up to 6)
--   pos:   "lat,lon" of the stop a board answer is for
--   near:  (arg 3, 4: lat lon) a reverse-geocode answer -> the nearest stops, "id<TAB>name (230 m)"
--   utf8:  Windows-1252 text on stdin (what Palm types) -> UTF-8
--   board and plan: "leaves<TAB>delay<TAB>line<TAB>to<TAB>arrives<TAB>changes<TAB>flag"
--     leaves, arrives: Unix seconds, UTC (arrives 0 on a board); delay in minutes;
--     flag: L live, C cancelled, - timetable
--   board with a file name as arg 3 also writes "leaves<TAB>line<TAB>trip id" for each row there: the key of the route view
--   route: (the answer of /trip) the stops of one service, "name<TAB>arrives<TAB>leaves<TAB>track<TAB>delay<TAB>flag"
--     (arrives 0 at the first stop, leaves 0 at the last; delay in minutes at that stop; flag L live, C stop cancelled, - timetable)
--   plan with a file name as arg 3 also writes the legs of each connection there, for the detail view:
--     "leaves<TAB>arrives<TAB>T|W<TAB>dep<TAB>arr<TAB>line<TAB>headsign<TAB>from<TAB>to<TAB>track<TAB>stops<TAB>delay<TAB>flag"
--     (the first two name the connection)
-- Lua 5.1 (the Kindle's).
local mode, offset = arg[1], tonumber(arg[2]) or 0
local s = io.read("*a")
local pos = 1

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
-- only what is needed is kept: route shapes and stop lists are most of an answer
local skip = { legGeometry = true, steps = true, tokens = true, alerts = true, alternatives = true }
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
      if not skip[k] then t[k] = v end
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
-- with the Unicode plug-in (PALM/Departures/utf8, DEP_UTF8=1) names stay UTF-8, so other scripts can be read
local keep = os.getenv("DEP_UTF8") == "1"
local function clip(t, n)   -- at most n bytes, never a part of a character
  if #t <= n then return t end
  while keep and n > 0 and t:byte(n + 1) >= 128 and t:byte(n + 1) < 192 do n = n - 1 end
  return t:sub(1, n)
end
local function palm(t)   -- UTF-8 -> Windows-1252 (or as it is, see keep), no tabs or newlines
  t = tostring(t or ""):gsub("[\t\r\n]", " ")
  if keep then return t end
  return (t:gsub("[\192-\255][\128-\191]*", function(ch)
    local b = { ch:byte(1, -1) }
    local u = b[1] % (#b == 2 and 32 or #b == 3 and 16 or 8)
    for i = 2, #b do u = u * 64 + b[i] % 64 end
    if u >= 160 and u < 256 then return string.char(u) end
    if win[u] then return string.char(win[u]) end
    return emoji(u) or "?"
  end))
end
local function epoch(t)   -- "2026-12-13T01:53:00Z" -> Unix seconds
  if not t then return nil end
  local y, m, d, H, M, S = t:match("^(%d+)-(%d+)-(%d+)T(%d+):(%d+):?(%d*)")
  if not y then return nil end
  y, m, d = tonumber(y), tonumber(m), tonumber(d)
  if m <= 2 then y = y - 1 end
  local era = math.floor(y / 400)
  local yoe = y - era * 400
  local doy = math.floor((153 * (m > 2 and m - 3 or m + 9) + 2) / 5) + d - 1
  local days = era * 146097 + yoe * 365 + math.floor(yoe / 4) - math.floor(yoe / 100) + doy - 719468
  return days * 86400 + H * 3600 + M * 60 + (tonumber(S) or 0)
end
-- a long-distance train's routeShortName is only its line number ("79"): what is on the platform is the train's name
-- ("ICE 314", in displayName), without the space when that is longer than the app's 7 characters
local LONG = { HIGHSPEED_RAIL = true, LONG_DISTANCE = true, NIGHT_RAIL = true }
local function linename(x)
  local n = x.displayName
  if not (LONG[x.mode or ""] and type(n) == "string" and n ~= "") then return x.routeShortName end
  n = n:gsub("%s*%(.-%)$", "")
  if #n > 7 then n = n:gsub("%s+", "") end
  return n
end

local function line(leaves, sched, name, to, arrives, changes, live, gone)
  local delay = sched and math.floor((leaves - sched) / 60 + 0.5) or 0
  io.write(string.format("%d\t%d\t%s\t%s\t%d\t%d\t%s\n", leaves + offset, delay, clip(palm(name), 7), clip(palm(to), 40),
    arrives and arrives + offset or 0, changes, gone and "C" or live and "L" or "-"))
end

-- latin: what Home and the lock screen read is Windows-1252; a byte that is not UTF-8 stays as it is
if mode == "latin" then
  keep = false
  io.write((s:gsub("[\194-\244][\128-\191]+", function(ch) return palm(ch) end)))
  os.exit(0)
end
if mode == "utf8" then
  local high = {}
  for u, b in pairs(win) do high[b] = u end
  local i = 1
  while i <= #s do   -- what is already UTF-8 stays; only a lone byte is taken as Windows-1252
    local c = s:byte(i)
    local n = c >= 240 and 3 or c >= 224 and 2 or 1
    local tail = s:sub(i + 1, i + n)
    if c >= 194 and c <= 244 and #tail == n and tail:match("^[\128-\191]+$") then io.write(s:sub(i, i + n)); i = i + n + 1
    else io.write(c < 128 and s:sub(i, i) or utf8char(high[c] or c)); i = i + 1 end
  end
  os.exit(0)
end
if mode == "net" then skip.polyline = true end   -- the network is drawn stop to stop; a long train's way is huge
local j = value()
if mode == "net" then
  -- (the answer of /v1/map/trips over a few minutes; arg 3, 4: the place's lat and lon) -> the rail network of the area:
  -- "H<TAB>x<TAB>y" (the place), "S<TAB>x<TAB>y<TAB>1 where kinds meet, else 0<TAB>name<TAB>lines ending here" per station,
  -- "E<TAB>a<TAB>b<TAB>kind" per stretch between two of them (a, b: station numbers from 0; kind T tram, S suburban,
  -- U underground, in the order they are drawn). x, y: km east and south of the network's middle, spread (r^0.6) so the
  -- centre is readable, times 100
  -- the app holds 500 stations, 800 stretches and 32 KB (net.h): a town with more is drawn without its trams
  local centre
  local function build(kinds)
  local rank = { S = 1, U = 2, T = 3 }
  local segs = {}
  for _, t in ipairs(j) do
    local k = kinds[t.mode or ""]
    if k and t.from and t.to and t.from.lat and t.to.lat then
      segs[#segs + 1] = { k = k, from = t.from, to = t.to, line = t.trips and t.trips[1] and t.trips[1].routeShortName or "" }
    end
  end
  if #segs == 0 then return nil end
  table.sort(segs, function(a, b)   -- rail first, so a station takes its station name; the same answer for the same data
    if a.k ~= b.k then return rank[a.k] < rank[b.k] end
    if a.from.name ~= b.from.name then return a.from.name < b.from.name end
    return a.to.name < b.to.name
  end)
  -- the town's name in front of most stops says nothing: "Town (River) " goes
  local pre, total = {}, 0
  for _, g in ipairs(segs) do
    total = total + 1
    local p = g.from.name:match("^(%S+ %b() )") or g.from.name:match("^(%S+ )")
    if p then pre[p] = (pre[p] or 0) + 1 end
  end
  local town
  for p, n in pairs(pre) do if n > total * 0.4 then town = p end end
  local function clean(n)
    if town and n:sub(1, #town) == town then n = n:sub(#town + 1) end
    n = n:gsub(" tief$", ""):gsub(" Bahnhof$", ""):gsub(" %(Taunus%)", "")
    return n
  end
  local st = {}
  local function station(x)
    local n = clean(x.name)
    for i, s in ipairs(st) do
      local dy, dx = (x.lat - s.lat) * 111000, (x.lon - s.lon) * 111000 * math.cos(math.rad(x.lat))
      local d = dx * dx + dy * dy
      if d < 90 * 90 or (s.name == n and d < 450 * 450) then return i end
    end
    st[#st + 1] = { name = n, lat = x.lat, lon = x.lon, kinds = {}, nk = 0, nb = {} }
    return #st
  end
  local edges, order = {}, {}
  for _, g in ipairs(segs) do
    local a, b = station(g.from), station(g.to)
    if a ~= b then
      local key = math.min(a, b) .. " " .. math.max(a, b) .. " " .. g.k
      if not edges[key] then edges[key] = { a = a, b = b, k = g.k }; order[#order + 1] = edges[key] end
      for _, p in ipairs({ { a, b }, { b, a } }) do
        local s = st[p[1]]
        if not s.kinds[g.k] then s.kinds[g.k] = true; s.nk = s.nk + 1 end
        s.nb[g.line] = s.nb[g.line] or {}
        s.nb[g.line][p[2]] = true
      end
    end
  end
  local out = {}
  local function median(f)
    local v = {}
    for _, s in ipairs(st) do v[#v + 1] = f(s) end
    table.sort(v)
    return v[math.floor((#v + 1) / 2)]
  end
  local cla, clo = median(function(s) return s.lat end), median(function(s) return s.lon end)
  centre = { cla, clo }
  local cs = math.cos(math.rad(cla))
  local function spread(la, lo)
    local x, y = (lo - clo) * cs * 111, -(la - cla) * 111
    local r = math.sqrt(x * x + y * y)
    if r > 0 then local f = r ^ 0.6 / r; x, y = x * f, y * f end
    return math.floor(x * 100 + 0.5), math.floor(y * 100 + 0.5)
  end
  out[#out + 1] = (string.format("H\t%d\t%d\n", spread(tonumber(arg[3]) or cla, tonumber(arg[4]) or clo)))
  local function lineorder(a, b)
    local pa, na = a:match("^(%D*)(%d*)")
    local pb, nb = b:match("^(%D*)(%d*)")
    if pa ~= pb then return pa < pb end
    return (tonumber(na) or 0) < (tonumber(nb) or 0)
  end
  for _, s in ipairs(st) do
    local ends = {}
    for line, nb in pairs(s.nb) do
      local n = 0
      for _ in pairs(nb) do n = n + 1 end
      if n == 1 then ends[#ends + 1] = line end
    end
    table.sort(ends, lineorder)
    local x, y = spread(s.lat, s.lon)
    out[#out + 1] = (string.format("S\t%d\t%d\t%d\t%s\t%s\n", x, y, s.nk > 1 and 1 or 0, clip(palm(s.name), 27), clip(palm(table.concat(ends, " ")), 27)))
  end
  local stretches = 0
  for _, k in ipairs({ "T", "S", "U" }) do
    for _, e in ipairs(order) do
      if e.k == k then out[#out + 1] = (string.format("E\t%d\t%d\t%s\n", e.a - 1, e.b - 1, k)) end
    end
  end
  out = table.concat(out)
  return out, #st <= 480 and #order <= 780 and #out <= 30000
  end
  local out, fits = build({ TRAM = "T", SUBWAY = "U", METRO = "S", SUBURBAN = "S" })
  if not fits then out = build({ SUBWAY = "U", METRO = "S", SUBURBAN = "S" }) or out end
  if not out then os.exit(1) end
  io.write(out)
  io.write(string.format("C\t%.5f\t%.5f\n", centre[1], centre[2]))   -- the spread's centre: what moves is placed with it
elseif mode == "find" then
  local seen, n = {}, 0
  for _, x in ipairs(j) do
    local area = nil
    for _, a in ipairs(x.areas or {}) do if a.default then area = a.name end end
    local name = x.name
    if area and not name:find(area, 1, true) then name = name .. ", " .. area end
    local stop = x.type == "STOP"
    local key = (stop and "s " or "a ") .. name   -- a house number often comes several times: once is enough
    if n < 6 and not seen[key] then
      seen[key], n = true, n + 1
      local id = stop and x.id or string.format("@%.6f,%.6f", x.lat, x.lon)
      io.write(id, "\t", clip(palm(name), 40), "\t", x.lat and string.format("%.4f,%.4f", x.lat, x.lon) or "", "\n")
    end
  end
elseif mode == "near" then
  local lat, lon, list = tonumber(arg[3]), tonumber(arg[4]), {}
  for _, x in ipairs(j) do
    local dy, dx = (x.lat - lat) * 111200, (x.lon - lon) * 111200 * math.cos(math.rad(lat))
    list[#list + 1] = { d = math.sqrt(dx * dx + dy * dy), id = x.id, name = x.name, lat = x.lat, lon = x.lon }
  end
  table.sort(list, function(a, b) return a.d < b.d end)
  local seen, n = {}, 0
  for _, x in ipairs(list) do
    if not seen[x.name] and n < 6 then
      seen[x.name] = true; n = n + 1
      io.write(x.id, "\t", clip(palm(x.name), 40), " (", math.floor(x.d / 10 + 0.5) * 10, " m)\t", string.format("%.4f,%.4f", x.lat, x.lon), "\n")
    end
  end
elseif mode == "pos" then
  local p = ((j.stopTimes or {})[1] or {}).place or j.place or {}
  if p.lat then io.write(string.format("%.4f,%.4f\n", p.lat, p.lon)) end
elseif mode == "route" then
  local last
  for _, leg in ipairs(j.legs or {}) do
    local live = leg.realTime and "L" or "-"
    local function stop(x, last_)
      if not x then return end
      local arr, dep = epoch(x.arrival), epoch(x.departure)
      local sa, sd = epoch(x.scheduledArrival), epoch(x.scheduledDeparture)
      local late = (arr and sa and arr - sa) or (dep and sd and dep - sd) or 0
      io.write(string.format("%s\t%d\t%d\t%s\t%d\t%s\n", clip(palm(x.name or ""), 40), arr and arr + offset or 0, dep and dep + offset or 0,
        clip(palm(x.track or x.scheduledTrack or ""), 7), math.floor(late / 60 + 0.5), x.cancelled and "C" or live))
    end
    local f = leg.from or {}
    if f.name ~= last then stop(f) end   -- a service that goes on as another one: the stop between is listed once
    for _, x in ipairs(leg.intermediateStops or {}) do stop(x) end
    stop(leg.to)
    last = (leg.to or {}).name
  end
elseif mode == "where" then
  -- (the answer of /v5/trip; arg 3: now) -> "lat lon state": where the service is by the times of its stops; R under way,
  -- W not left its first stop, E arrived
  local now, stops = tonumber(arg[3]) or os.time(), {}
  for _, leg in ipairs(j.legs or {}) do
    local function add(x)
      if x and tonumber(x.lat) and tonumber(x.lon) then
        stops[#stops + 1] = { tonumber(x.lat), tonumber(x.lon), epoch(x.arrival) or epoch(x.departure), epoch(x.departure) or epoch(x.arrival) }
      end
    end
    add(leg.from)
    for _, x in ipairs(leg.intermediateStops or {}) do add(x) end
    add(leg.to)
  end
  local n = #stops
  if n > 0 and stops[1][4] and stops[n][3] then
    local la, lo, state = stops[n][1], stops[n][2], "E"
    if now <= stops[1][4] then la, lo, state = stops[1][1], stops[1][2], "W"
    elseif now < stops[n][3] then
      state = "R"
      for i = 1, n - 1 do
        local a, b = stops[i], stops[i + 1]
        if a[4] and b[3] and now <= (b[4] or b[3]) then
          local u = b[3] > a[4] and (now - a[4]) / (b[3] - a[4]) or 1
          u = u < 0 and 0 or u > 1 and 1 or u
          la, lo = a[1] + (b[1] - a[1]) * u, a[2] + (b[2] - a[2]) * u
          break
        end
      end
    end
    print(string.format("%.5f %.5f %s", la, lo, state))
  end
elseif mode == "live" then
  -- (the answer of /v1/map/trips; arg 3: now, Unix seconds; arg 4-7: the box, south west north east) -> the vehicles that are
  -- moving now, each placed on its way by the time: "lat<TAB>lon<TAB>line<TAB>kind<TAB>flag<TAB>late<TAB>kmh<TAB>dep<TAB>arr<TAB>from<TAB>to"
  -- (kind: T tram, U underground, B bus, S suburban, R regional, F fast, C coach, W boat; flag L live, - timetable; late: minutes behind
  -- the timetable at the end of this stretch, negative when ahead; kmh: the average of this stretch from its length and time, 0 when not
  -- known; dep, arr: Unix seconds of the stretch; from, to: its stops), the nearest to the box's centre first, up to 80
  local now = tonumber(arg[3]) or os.time()
  local la0, lo0, la1, lo1 = tonumber(arg[4]), tonumber(arg[5]), tonumber(arg[6]), tonumber(arg[7])
  local kinds = { TRAM = "T", SUBWAY = "U", METRO = "S", BUS = "B", SUBURBAN = "S", REGIONAL_RAIL = "R", RAIL = "R", HIGHSPEED_RAIL = "F",
    LONG_DISTANCE = "F", NIGHT_RAIL = "F", COACH = "C", FERRY = "W" }
  local function decode(q)   -- Google's encoded polyline, 5 digits
    local pts, i, la, lo = {}, 1, 0, 0
    while i <= #q do
      for k = 1, 2 do
        local r, sh = 0, 0
        while true do
          local b = q:byte(i) - 63; i = i + 1
          r = r + (b % 32) * 2 ^ sh; sh = sh + 5
          if b < 32 then break end
        end
        local v = (r % 2 == 1) and -math.floor((r + 1) / 2) or r / 2
        if k == 1 then la = la + v else lo = lo + v end
      end
      pts[#pts + 1] = { la / 1e5, lo / 1e5 }
    end
    return pts
  end
  local want_id, rail = arg[8], arg[9] == "rail"   -- rail: only what the network plan draws
  local out, cla, clo = {}, ((la0 or 0) + (la1 or 0)) / 2, ((lo0 or 0) + (lo1 or 0)) / 2
  -- where a stretch is at time T: lat, lon, the way it heads, its length
  local function place(t, T)
    local dep, arr = epoch(t.departure), epoch(t.arrival)
    t.pts = t.pts or decode(t.polyline)
    local pts = t.pts
    local f = arr > dep and (T - dep) / (arr - dep) or 0
    f = f < 0 and 0 or f > 1 and 1 or f
    local cos = math.cos(math.rad(pts[1][1]))
    local len, cum = 0, { 0 }
    for i = 2, #pts do
      local dy, dx = pts[i][1] - pts[i - 1][1], (pts[i][2] - pts[i - 1][2]) * cos
      len = len + math.sqrt(dy * dy + dx * dx); cum[i] = len
    end
    local want, la, lo = f * len, pts[#pts][1], pts[#pts][2]
    local head = ""
    local function heading(a, b)
      local dy, dx = a[1] - b[1], (b[2] - a[2]) * cos
      if dx ~= 0 or dy ~= 0 then head = string.char(65 + math.floor((math.atan2 or math.atan)(dy, dx) / (math.pi / 16) + 0.5) % 32) end
    end
    heading(pts[1], pts[#pts])
    for i = 2, #pts do
      if cum[i] >= want then
        local seg = cum[i] - cum[i - 1]
        local u = seg > 0 and (want - cum[i - 1]) / seg or 0
        heading(pts[i - 1], pts[i])
        la = pts[i - 1][1] + (pts[i][1] - pts[i - 1][1]) * u
        lo = pts[i - 1][2] + (pts[i][2] - pts[i - 1][2]) * u
        break
      end
    end
    return la, lo, head, len
  end
  -- the answer holds the next stretches of each trip too: from them, where it will be in the seconds to come
  local trips = {}
  local function tid(t) return t.trips and t.trips[1] and t.trips[1].tripId end
  local function usable(t) return epoch(t.departure) and epoch(t.arrival) and type(t.polyline) == "string" and #t.polyline > 3 end
  for _, t in ipairs(j) do
    local id = tid(t)
    if id and usable(t) then trips[id] = trips[id] or {}; table.insert(trips[id], t) end
  end
  local function later(t, T)   -- on the stretch under way at T, else at the end of the last one before it
    local best = t
    for _, x in ipairs(trips[tid(t) or false] or {}) do
      local dep = epoch(x.departure)
      if dep <= T and dep > epoch(best.departure) then best = x end
    end
    return place(best, T)
  end
  for _, t in ipairs(j) do
    local dep, arr = epoch(t.departure), epoch(t.arrival)
    if usable(t) and dep <= now and now <= arr then
      local la, lo, head, len = place(t, now)
      local cos = math.cos(math.rad(t.pts[1][1]))
      if (not rail or ({ S = 1, U = 1, T = 1 })[kinds[t.mode] or ""]) and (not la0 or la >= la0 and la <= la1) and (not lo0 or lo >= lo0 and lo <= lo1) then
        local name = t.trips and t.trips[1] and t.trips[1].routeShortName or ""
        local sarr = epoch(t.scheduledArrival)
        local late = sarr and math.floor((arr - sarr) / 60 + 0.5) or 0
        local kmh = arr > dep and math.floor(len * 111195 / (arr - dep) * 3.6 + 0.5) or 0   -- the length of the polyline of this stretch (t.distance is the whole trip's)
        local from, to = t.from and t.from.name or "", t.to and t.to.name or ""
        local mine = want_id and t.trips and t.trips[1] and t.trips[1].tripId == want_id
        out[#out + 1] = { t = t, la = la, lo = lo, id = tid(t), d = mine and -1 or (la - cla) ^ 2 + ((lo - clo) * cos) ^ 2, s = string.format("%.5f\t%.5f\t%s\t%s\t%s\t%d\t%d\t%d\t%d\t%s\t%s%s\n", la, lo,
          clip(palm(name), 7), (kinds[t.mode] or "?") .. head, t.realTime and "L" or "-", late, kmh, dep, arr, clip(palm(from), 30), clip(palm(to), 30), mine and "\t*" or "\t-") }
      end
    end
  end
  table.sort(out, function(a, b) return a.d < b.d end)
  local cla, clo = tonumber(arg[10]), tonumber(arg[11])   -- the network plan's centre: then "x<TAB>y<TAB>line<TAB>kind" in its coordinates
  local ids = arg[12] and io.open(arg[12], "w")   -- the plan's vehicles again with their trip: "x y line id", for netdest
  local function onplan(la, lo)
    local x, y = (lo - clo) * math.cos(math.rad(cla)) * 111, -(la - cla) * 111
    local r = math.sqrt(x * x + y * y)
    if r > 0 then local f = r ^ 0.6 / r; x, y = x * f, y * f end
    return math.floor(x * 100 + 0.5), math.floor(y * 100 + 0.5)
  end
  for i = 1, math.min(#out, rail and 250 or 80) do
    local v, ahead = out[i], {}
    local x0, y0
    if cla then x0, y0 = onplan(v.la, v.lo) end
    for k = 1, 9 do   -- every ten seconds for a minute and a half, as steps from where it is now
      local la, lo, head = later(v.t, now + 10 * k)
      if cla then
        local x, y = onplan(la, lo)
        ahead[k] = string.format("%d:%d", x - x0, y - y0)
      else
        ahead[k] = string.format("%d:%d:%s", math.floor((la - v.la) * 1e5 + 0.5), math.floor((lo - v.lo) * 1e5 + 0.5), head)
      end
    end
    ahead = table.concat(ahead, ";")
    if not cla then io.write((v.s:gsub("\n$", "")), "\t", ahead, "\n")
    else
      local _, _, name, kind = v.s:match("^([^\t]*)\t([^\t]*)\t([^\t]*)\t([^\t]*)")
      io.write(string.format("%d\t%d\t%s\t%s\t%s\n", x0, y0, name, kind, ahead))
      if ids and v.id then ids:write(string.format("%d\t%d\t%s\t%s\n", x0, y0, name, (v.id:gsub("[%c]", "")))) end
    end
  end
  if ids then ids:close() end
elseif mode == "dest" then   -- (the answer of /v1/trip) where that service ends: its headsign, else its last stop
  local last
  for _, leg in ipairs(j.legs or {}) do
    local h = leg.headsign
    if type(h) ~= "string" or h == "" then h = leg.to and leg.to.name end
    if type(h) == "string" then last = h end
  end
  if last then print(clip(palm(last), 40)) end
elseif mode == "board" then
  local ids = arg[3] and io.open(arg[3], "w")
  for _, x in ipairs(j.stopTimes or {}) do
    local p = x.place or {}
    local t = epoch(p.departure or p.scheduledDeparture)
    if t then
      line(t, epoch(p.scheduledDeparture), linename(x), x.headsign, nil, 0, x.realTime, x.cancelled or x.tripCancelled)
      if ids and x.tripId then ids:write(string.format("%d\t%s\t%s\n", t + offset, clip(palm(linename(x)), 7), (x.tripId:gsub("[%c]", "")))) end
    end
  end
  if ids then ids:close() end
else
  local out = arg[3] and io.open(arg[3], "w")
  local function detail(it, leaves, arrives)
    for _, leg in ipairs(it.legs or {}) do
      local f, t = leg.from or {}, leg.to or {}
      local dep, arr = epoch(f.departure or leg.startTime), epoch(t.arrival or leg.endTime)
      local walk = leg.mode == "WALK"
      if dep and arr then
        local sched = epoch(f.scheduledDeparture or leg.scheduledStartTime)
        local function place(x) local n = x.name or ""; return (n == "START" or n == "END") and "" or clip(palm(n), 40) end
        out:write(table.concat({ leaves, arrives, walk and "W" or "T", dep + offset, arr + offset,
          walk and "" or clip(palm(linename(leg)), 7), walk and "" or clip(palm(leg.headsign), 40), place(f), place(t),
          clip(palm(f.track or f.scheduledTrack or ""), 7), leg.intermediateStops and #leg.intermediateStops + 1 or 0,
          sched and math.floor((dep - sched) / 60 + 0.5) or 0, leg.cancelled and "C" or leg.realTime and "L" or "-" }, "\t"), "\n")
      end
    end
  end
  for _, it in ipairs(j.itineraries or {}) do
    for _, leg in ipairs(it.legs or {}) do
      if leg.mode ~= "WALK" then
        local f = leg.from or {}
        local t = epoch(f.departure or leg.startTime)
        if t then
          local arrives = epoch(it.endTime)
          line(t, epoch(f.scheduledDeparture or leg.scheduledStartTime), linename(leg), leg.headsign, arrives, it.transfers or 0, leg.realTime, leg.cancelled)
          if out then detail(it, t + offset, arrives and arrives + offset or 0) end
        end
        break
      end
    end
  end
  if out then out:close() end
end
