-- matrix.lua: the Matrix side of the Chat app, the parts that read and write JSON (chat.sh does the requests with curl).
-- It writes the same files as pumpkin-chat does for XMPP (docs/CHAT.md), into PALM/Chat/matrix. No end-to-end encryption:
-- an encrypted message is shown as such, and nothing is sent into an encrypted room.
--   matrix.lua login USER PASSWORDFILE                 the JSON body of the sign-in
--   matrix.lua token RESPONSE                          two lines: the access token, the user id
--   matrix.lua sync STATE RESPONSE DIR TZMINUTES       take in one /sync answer and write the files
--   matrix.lua open STATE DIR ID TZMINUTES             open a room; prints the event to mark as read
--   matrix.lua close STATE
--   matrix.lua view STATE DIR TZMINUTES                write the files again
--   matrix.lua get STATE since|encrypted ID            one value
--   matrix.lua text DIR LINE                           the JSON body of a message typed in the app
--   matrix.lua status DIR TEXT
package.path = "./lib/?.lua;" .. package.path
local json = require("json")

local function read(p) local f = io.open(p, "rb"); if not f then return nil end; local s = f:read("*a"); f:close(); return s end
local function write(p, s)
  local f = assert(io.open(p .. ".tmp", "wb"))
  f:write(s); f:close()
  assert(os.rename(p .. ".tmp", p))
end

-- the app reads Windows-1252 unless it says it has the Unicode plugin (PALM/Chat/utf8)
local cp = { [0x20AC]=0x80, [0x201A]=0x82, [0x192]=0x83, [0x201E]=0x84, [0x2026]=0x85, [0x2020]=0x86, [0x2021]=0x87, [0x2C6]=0x88,
  [0x2030]=0x89, [0x160]=0x8A, [0x2039]=0x8B, [0x152]=0x8C, [0x17D]=0x8E, [0x2018]=0x91, [0x2019]=0x92, [0x201C]=0x93, [0x201D]=0x94,
  [0x2022]=0x95, [0x2013]=0x96, [0x2014]=0x97, [0x2DC]=0x98, [0x2122]=0x99, [0x161]=0x9A, [0x203A]=0x9B, [0x153]=0x9C, [0x17E]=0x9E, [0x178]=0x9F }
local back = {}
for u, b in pairs(cp) do back[b] = u end
local function utf8(dir) return read(dir .. "/../utf8") ~= nil end
local function toApp(dir, s)
  if utf8(dir) then return s end
  return (s:gsub("[\194-\244][\128-\191]*", function(c)
    local b = c:byte(1)
    local u = b % (b >= 240 and 8 or b >= 224 and 16 or 32)
    for i = 2, #c do u = u * 64 + c:byte(i) % 64 end
    if u >= 0xA0 and u < 0x100 then return string.char(u) end
    if u >= 0xFE00 and u <= 0xFE0F then return "" end
    return cp[u] and string.char(cp[u]) or "?"
  end))
end
local function fromApp(dir, s)
  if utf8(dir) then return s end
  return (s:gsub("[\128-\255]", function(c)
    local b = c:byte()
    local u = back[b] or b
    if u < 0x800 then return string.char(192 + math.floor(u / 64), 128 + u % 64) end
    return string.char(224 + math.floor(u / 4096), 128 + math.floor(u / 64) % 64, 128 + u % 64)
  end))
end

local function field(s) return (tostring(s or ""):gsub("[%z\1-\31|]", " ")) end
local function str(v) return type(v) == "string" and v or "" end
local function tab(v) return type(v) == "table" and v ~= json.null and v or {} end

local function load(p)
  local s = json.decode(read(p) or "")
  if type(s) ~= "table" then s = {} end
  s.rooms = tab(s.rooms)
  return s
end

local function stamp(sec, tz)
  if not sec or sec == 0 then return "" end
  local d, n = os.date("!*t", sec + tz * 60), os.date("!*t", os.time() + tz * 60)
  if d.year == n.year and d.yday == n.yday then return string.format("%02d:%02d", d.hour, d.min) end
  return string.format("%02d.%02d.", d.day, d.month)
end

local function short(id) return (str(id):match("^@([^:]+)") or str(id)) end
local function memberName(r, id) local m = tab(r.members)[id]; return m and m ~= "" and m or short(id) end
local function roomName(r, id, me)
  if r.name and r.name ~= "" then return r.name end
  if r.alias and r.alias ~= "" then return r.alias end
  local others = {}
  for user in pairs(tab(r.members)) do if user ~= me then others[#others + 1] = memberName(r, user) end end
  table.sort(others)
  if #others > 0 then return table.concat(others, ", ", 1, math.min(#others, 3)) end
  return id
end

local function views(s, dir, tz)
  local ids = {}
  for id in pairs(s.rooms) do ids[#ids + 1] = id end
  table.sort(ids, function(a, b)
    local x, y = s.rooms[a].when or 0, s.rooms[b].when or 0
    if x ~= y then return x > y end
    return a < b
  end)
  local convs, roster = {}, {}
  for _, id in ipairs(ids) do
    local r = s.rooms[id]
    local name = field(roomName(r, id, s.me))
    local unread = r.invite and 1 or (s.open == id and 0 or r.unread or 0)
    local last = r.invite and "Invitation: open it to join" or r.last or ""
    convs[#convs + 1] = table.concat({ id, name, stamp(r.when, tz), unread, 1, "-", field(last), r.when or 0 }, "|")
    roster[#roster + 1] = table.concat({ id, name, r.invite and "Invitations" or "Rooms", "-", "", unread }, "|")
  end
  write(dir .. "/convs", toApp(dir, table.concat(convs, "\n") .. (#convs > 0 and "\n" or "")))
  write(dir .. "/roster", toApp(dir, table.concat(roster, "\n") .. (#roster > 0 and "\n" or "")))
  local r = s.open and s.rooms[s.open]
  if r then
    local out = { table.concat({ s.open, field(roomName(r, s.open, s.me)), 1, "-", r.encrypted and "encrypted: read only" or "" }, "|") }
    for _, m in ipairs(tab(r.msgs)) do
      local mine = m.from == s.me
      out[#out + 1] = table.concat({ stamp(m.at, tz), mine and "o" or "i", mine and "You" or field(memberName(r, m.from)), field(m.text) }, "|")
    end
    write(dir .. "/chat", toApp(dir, table.concat(out, "\n") .. "\n"))
  end
end

local function takeState(r, e)
  local c, t = tab(e.content), e.type
  if t == "m.room.name" then r.name = str(c.name)
  elseif t == "m.room.canonical_alias" then r.alias = str(c.alias)
  elseif t == "m.room.encryption" then r.encrypted = true
  elseif t == "m.room.member" and type(e.state_key) == "string" then
    r.members = tab(r.members)
    if c.membership == "join" or c.membership == "invite" then
      local n = 0
      for _ in pairs(r.members) do n = n + 1 end
      if n < 60 or r.members[e.state_key] then r.members[e.state_key] = str(c.displayname) end
    else r.members[e.state_key] = nil end
  end
end

local function takeMessage(r, e)
  local c, text = tab(e.content), nil
  if e.type == "m.room.encrypted" then text = "[encrypted: this app cannot read it]"
  elseif e.type == "m.room.message" then
    local kind = str(c.msgtype)
    if kind == "m.text" or kind == "m.notice" then text = str(c.body)
    elseif kind == "m.emote" then text = "* " .. str(c.body)
    elseif kind == "m.image" then text = "[picture] " .. str(c.body)
    else text = "[file] " .. str(c.body) end
    -- an answer quotes what it answers above its own words: only the words are kept
    if text:sub(1, 2) == "> " then text = text:match("\n\n(.*)") or text end
  end
  if not text or text == "" then return end
  r.msgs = tab(r.msgs)
  local id = str(e.event_id)
  for _, m in ipairs(r.msgs) do if m.id == id then return end end
  local at = math.floor((tonumber(e.origin_server_ts) or 0) / 1000)
  if #text > 2000 then
    local cut = 2000
    while cut > 1 and (text:byte(cut + 1) or 0) >= 128 and (text:byte(cut + 1) or 0) < 192 do cut = cut - 1 end
    text = text:sub(1, cut)
  end
  r.msgs[#r.msgs + 1] = { id = id, from = str(e.sender), text = text, at = at }
  while #r.msgs > 100 do table.remove(r.msgs, 1) end
  if at >= (r.when or 0) then
    r.when = at
    local short_ = text:gsub("[\r\n]+", " ")
    if #short_ > 100 then
      local cut = 100
      while cut > 1 and (short_:byte(cut + 1) or 0) >= 128 and (short_:byte(cut + 1) or 0) < 192 do cut = cut - 1 end
      short_ = short_:sub(1, cut)
    end
    r.last = (str(e.sender) == r.me and "You: " or (memberName(r, e.sender) .. ": ")) .. short_
  end
end

local mode = arg[1]
if mode == "login" then
  io.write(json.encode({ type = "m.login.password", identifier = { type = "m.id.user", user = arg[2] },
    password = (read(arg[3]) or ""):gsub("[\r\n]+$", ""), initial_device_display_name = "Kindle (pocket-pumpkin)" }))
elseif mode == "token" then
  local a = tab(json.decode(read(arg[2]) or ""))
  if type(a.access_token) ~= "string" or not a.access_token:match("^[%w%._~+/=%-]+$") then os.exit(1) end
  io.write(a.access_token, "\n", str(a.user_id), "\n")
elseif mode == "sync" then
  local s, a, dir, tz = load(arg[2]), json.decode(read(arg[3]) or ""), arg[4], tonumber(arg[5]) or 0
  if type(a) ~= "table" or type(a.next_batch) ~= "string" then os.exit(1) end
  s.me = os.getenv("MATRIX_ME") or s.me
  local rooms = tab(a.rooms)
  for id, j in pairs(tab(rooms.join)) do
    if not id:match("[%s|]") then
      local r = s.rooms[id] or {}
      s.rooms[id], r.invite, r.me = r, nil, s.me
      for _, e in ipairs(tab(tab(j.state).events)) do takeState(r, e) end
      for _, e in ipairs(tab(tab(j.timeline).events)) do
        if e.state_key ~= nil then takeState(r, e) else takeMessage(r, e) end
      end
      local n = tab(j.unread_notifications).notification_count
      if type(n) == "number" then r.unread = n end
    end
  end
  for id, j in pairs(tab(rooms.invite)) do
    if not id:match("[%s|]") then
      local r = { invite = true, when = os.time(), members = {} }
      for _, e in ipairs(tab(tab(j.invite_state).events)) do takeState(r, e) end
      s.rooms[id] = r
    end
  end
  for id in pairs(tab(rooms.leave)) do s.rooms[id] = nil end
  s.since = a.next_batch
  write(arg[2], json.encode(s))
  views(s, dir, tz)
elseif mode == "open" then
  local s, dir, id, tz = load(arg[2]), arg[3], arg[4], tonumber(arg[5]) or 0
  local r = s.rooms[id]
  if not r then os.exit(1) end
  s.open, r.unread = id, 0
  write(arg[2], json.encode(s))
  views(s, dir, tz)
  local m = tab(r.msgs)[#tab(r.msgs)]
  if r.invite then io.write("invite\n") elseif m then io.write(m.id, "\n") end
elseif mode == "close" then
  local s = load(arg[2]); s.open = nil; write(arg[2], json.encode(s))
elseif mode == "view" then views(load(arg[2]), arg[3], tonumber(arg[4]) or 0)
elseif mode == "get" then
  local s = load(arg[2])
  if arg[3] == "since" then io.write(s.since or "")
  else io.write(not s.rooms[arg[4]] and "unknown" or s.rooms[arg[4]].encrypted and "yes" or "no") end
elseif mode == "text" then
  io.write(json.encode({ msgtype = "m.text", body = fromApp(arg[2], arg[3] or "") }))
elseif mode == "status" then write(arg[2] .. "/status", toApp(arg[2], (arg[3] or "") .. "\n"))
end
