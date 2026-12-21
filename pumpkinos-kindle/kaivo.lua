-- kaivo.lua: the JSON, XML and HTML side of kaivo.sh (Kaivou library, read-only).
--   lua kaivo.lua canon PASSFILE               the passphrase in Kaivou's spelling to stdout (six list words: lower case,
--                                              single spaces; anything else exactly as typed), as code.canonicalPassphrase
--   lua kaivo.lua enc TEXT                     TEXT for a URL: every byte but A-Z a-z 0-9 - . _ ~ / as %XX
--   lua kaivo.lua meta FILE                    meta.json -> three lines: salt, iterations, check. Exit 1: not an encrypted place
--   lua kaivo.lua list cloud|dav|s3 FILE DIR   one listing answer -> "name etag size" lines of the record files directly in
--                                              DIR (s3 adds "#next <token>" when the listing goes on)
--   lua kaivo.lua plan LIST STATE OUT MAX [want]
--                                              what to download: "name etag size" lines. Without "want": the files that are
--                                              new or changed since STATE. With "want": the articles that should get a file
--                                              (newest MAX neither read nor archived) and have none yet
--   lua kaivo.lua chunks PLAN DIR              PLAN in pieces DIR/chunk.N of at most 50 files and 1 MB (a larger file alone),
--                                              so /tmp and the memory hold one piece at a time; prints N
--   lua kaivo.lua body CHUNK ROOTDIR           byPhil Cloud: the JSON body of POST /v1/cloud/files for one piece
--   lua kaivo.lua split ANSWER ROOTDIR DIR     a POST /v1/cloud/files answer -> DIR/<name> for every file in it
--   lua kaivo.lua apply STATE LIST PLAN JDIR OUT MAX KEYFILE learn|write
--                                              reads the decrypted records JDIR/<name>.json of one piece and keeps what it
--                                              needs in STATE (learn); write also writes OUT/kv-<id>.html for those of them
--                                              that are among the newest MAX unread, unarchived articles and have no file
--                                              yet. Prints "<written> <failed>".
-- A record is taken only when its file name is the one its key gives (kaivo-dec name): a file copied or swapped on the
-- server is refused, as the KOReader plugin does. Nothing is ever deleted here; the passphrase is never printed but by canon.
package.path = "./lib/?.lua;" .. package.path
local json = require("json")
local function slurp(p) local f = io.open(p, "rb"); if not f then return nil end; local s = f:read("*a"); f:close(); return s end
local function val(v) if v == nil or v == json.null then return nil end return v end
local function str(v) v = val(v); return type(v) == "string" and v or nil end
local function esc(t) return (tostring(t):gsub("&", "&amp;"):gsub("<", "&lt;"):gsub(">", "&gt;"):gsub('"', "&quot;")) end
local function fail(msg) io.stderr:write("kaivo.lua: ", msg, "\n"); os.exit(1) end
local KEY_RX = "^(%a+):([%w_%.:%-]+)$"   -- library.lua's pattern: "type:id"
local TYPES = { article = true, hl = true, coll = true, note = true, activity = true }
local mode = arg[1]

local function enc(s)
  return (tostring(s):gsub("[^%w%-%._~/]", function(c) return string.format("%%%02X", c:byte()) end))
end
local function unxml(s)
  return (s:gsub("&quot;", '"'):gsub("&apos;", "'"):gsub("&lt;", "<"):gsub("&gt;", ">"):gsub("&#(%d+);", function(n)
    n = tonumber(n); return n and n < 128 and string.char(n) or "" end):gsub("&amp;", "&"))
end
local function bare(etag) return (tostring(etag or ""):gsub("^W/", ""):gsub('"', ""):gsub("%s", "")) end
local function urldec(s) return (s:gsub("%%(%x%x)", function(h) return string.char(tonumber(h, 16)) end)) end
local function readLines(p)
  local out = {}
  local f = io.open(p, "rb")
  if not f then return out end
  for l in f:lines() do
    local name, etag, size = l:match("^(%x+) (%S*) (%d+)$")
    if name then out[#out + 1] = { name = name, etag = etag, size = tonumber(size) } end
  end
  f:close()
  return out
end
local function loadState(p)
  local s = json.decode(slurp(p) or "")
  if type(s) ~= "table" or type(s.items) ~= "table" then s = { items = {} } end
  return s
end
local function saveState(p, s)
  local f = io.open(p .. ".tmp", "wb")
  if not f then fail("cannot write the state") end
  f:write(json.encode(s)); f:close()
  os.rename(p .. ".tmp", p)
end
local function safeId(id) return (tostring(id):gsub("[^%w%-_]", "_")) end

-- the articles that should be on the Kindle: newest MAX that are neither read, archived, deleted nor empty
local function wanted(items, max)
  local list = {}
  for name, e in pairs(items) do
    if e.t == "article" and e.i and not e.d and not e.s and not e.r and not e.a then list[#list + 1] = { name = name, id = e.i, ts = e.ts or "" } end
  end
  table.sort(list, function(x, y) return x.ts > y.ts or (x.ts == y.ts and x.id > y.id) end)
  local out = {}
  for i = 1, math.min(max, #list) do out[i] = list[i] end
  return out
end

if mode == "canon" then
  local text = slurp(arg[2] or "") or ""
  text = text:gsub("[\r\n]+$", "")
  local parts = {}
  for p in text:lower():gmatch("[^%s,;%-]+") do parts[#parts + 1] = p end
  local out = text
  if #parts >= 4 then
    local set = {}
    for w in (slurp("./lib/bip39-en.txt") or ""):gmatch("%a+") do set[w] = true end
    local all = true
    for _, p in ipairs(parts) do if not set[p] then all = false; break end end
    if all then out = table.concat(parts, " ") end
  end
  io.write(out, "\n")

elseif mode == "enc" then
  io.write(enc(arg[2] or ""))

elseif mode == "meta" then
  local m = json.decode(slurp(arg[2] or "") or "")
  if type(m) ~= "table" or m.mode ~= "encrypted" or not str(m.salt) or not str(m.check) then fail("not an encrypted Kaivou place") end
  if val(m.kdf) and m.kdf ~= "pbkdf2-sha256" then fail("unknown key derivation") end
  local it = tonumber(val(m.iterations)) or 600000
  if not m.salt:match("^[A-Za-z0-9+/=]+$") or not m.check:match("^[A-Za-z0-9+/=]+$") or it < 1 or it > 10000000 then fail("odd meta.json") end
  print(m.salt); print(string.format("%d", it)); print(m.check)

elseif mode == "list" then
  local kind, text, dir = arg[2], slurp(arg[3] or "") or "", (arg[4] or ""):gsub("^/+", ""):gsub("/+$", "")
  local function emit(name, etag, size)
    if name and name:match("^%x+$") then print(name .. " " .. (bare(etag) ~= "" and bare(etag) or "-") .. " " .. string.format("%d", tonumber(size) or 0)) end
  end
  if kind == "cloud" then
    local r = json.decode(text)
    if type(r) ~= "table" or type(r.files) ~= "table" then fail("the cloud listing is not readable") end
    for _, f in ipairs(r.files) do
      local path = type(f) == "table" and str(f.path)
      local name = path and path:sub(1, #dir + 1) == dir .. "/" and path:sub(#dir + 2)
      if name and not name:find("/", 1, true) then emit(name, str(f.etag), val(f.size)) end
    end
  elseif kind == "dav" then
    for block in text:gmatch("<[%w%-]*:?response[%s>].-</[%w%-]*:?response>") do
      local function pick(tag) return block:match("<[%w%-]*:?" .. tag .. "[^>]*>(.-)</[%w%-]*:?" .. tag .. ">") or "" end
      local href = urldec(unxml(pick("href"))):gsub("/+$", "")
      local isDir = block:find("<[%w%-]*:?collection[%s/>]") ~= nil
      local size, modified = tonumber(pick("getcontentlength")) or 0, pick("getlastmodified")
      local etag = bare(unxml(pick("getetag")))
      if etag == "" then etag = (size .. "@" .. modified):gsub("%s", "_") end   -- a server without ETags: size and date
      if not isDir then emit(href:match("([^/]+)$"), etag, size) end
    end
  elseif kind == "s3" then
    local prefix = dir ~= "" and dir .. "/" or ""
    for block in text:gmatch("<Contents>(.-)</Contents>") do
      local key = unxml(block:match("<Key>(.-)</Key>") or "")
      local name = key:sub(1, #prefix) == prefix and key:sub(#prefix + 1)
      if name and not name:find("/", 1, true) then emit(name, unxml(block:match("<ETag>(.-)</ETag>") or ""), block:match("<Size>(%d+)</Size>")) end
    end
    if text:match("<IsTruncated>%s*true%s*</IsTruncated>") then
      local tok = text:match("<NextContinuationToken>(.-)</NextContinuationToken>")
      if tok and tok ~= "" then print("#next " .. unxml(tok)) end
    end
  else fail("unknown listing") end

elseif mode == "plan" then
  local list, st, out, max, want = readLines(arg[2]), loadState(arg[3]), arg[4], tonumber(arg[5]) or 40, arg[6] == "want"
  local todo = {}
  if not want then
    for _, e in ipairs(list) do
      local have = st.items[e.name]
      if not have or have.e ~= e.etag then todo[e.name] = e end
    end
  else   -- articles that are wanted but have no file (new, newly among the newest MAX, or deleted by hand)
    for _, w in ipairs(wanted(st.items, max)) do
      local f = io.open(out .. "/kv-" .. safeId(w.id) .. ".html", "rb")
      if f then f:close() else todo[w.name] = true end
    end
  end
  for _, e in ipairs(list) do if todo[e.name] then print(e.name .. " " .. e.etag .. " " .. string.format("%d", e.size)) end end

elseif mode == "chunks" then
  local plan, dir = readLines(arg[2]), arg[3]
  local n, lines, size = 0, {}, 0
  local function flush()
    if #lines == 0 then return end
    n = n + 1
    local f = assert(io.open(dir .. "/chunk." .. n, "wb"))
    f:write(table.concat(lines, "\n"), "\n"); f:close()
    lines, size = {}, 0
  end
  for _, e in ipairs(plan) do
    if #lines >= 50 or (#lines > 0 and size + e.size > 1024 * 1024) then flush() end
    lines[#lines + 1] = e.name .. " " .. e.etag .. " " .. string.format("%d", e.size)
    size = size + e.size
  end
  flush()
  print(n)

elseif mode == "body" then
  local plan, root = readLines(arg[2]), (arg[3] or ""):gsub("/+$", "")
  local paths = {}
  for _, e in ipairs(plan) do paths[#paths + 1] = (root ~= "" and root .. "/r/" or "r/") .. e.name end
  io.write(json.encode({ paths = paths }))

elseif mode == "split" then
  local text, root, dir = slurp(arg[2] or "") or "", (arg[3] or ""):gsub("/+$", ""), arg[4]
  local a, b, c, d = text:byte(1, 4)
  if not d then fail("the cloud answer is cut off") end
  local length = a * 16777216 + b * 65536 + c * 256 + d
  local list = json.decode(text:sub(5, 4 + length))
  if type(list) ~= "table" then fail("the cloud answer is not readable") end
  local at, n = 5 + length, 0
  local prefix = (root ~= "" and root .. "/r/" or "r/")
  for _, f in ipairs(list) do
    if type(f) == "table" and f.status == "ok" then
      local size = tonumber(val(f.size)) or -1
      local bytes = size >= 0 and text:sub(at, at + size - 1)
      if not bytes or #bytes ~= size then fail("the cloud answer is cut off") end
      at = at + size
      local path = str(f.path) or ""
      local name = path:sub(1, #prefix) == prefix and path:sub(#prefix + 1)
      if name and name:match("^%x+$") then
        local o = assert(io.open(dir .. "/" .. name, "wb")); o:write(bytes); o:close(); n = n + 1
      end
    end
  end
  print(n)

elseif mode == "apply" then
  local statePath, list, plan, jdir, out, max, keyfile, write = arg[2], readLines(arg[3]), readLines(arg[4]), arg[5], arg[6], tonumber(arg[7]) or 40, arg[8], arg[9] == "write"
  local st = loadState(statePath)
  local listed = {}
  for _, e in ipairs(list) do listed[e.name] = e end
  for name in pairs(st.items) do if not listed[name] then st.items[name] = nil end end   -- gone from the server: forgotten here
  -- the records that came in, checked against their names
  local recs, keys, order = {}, {}, {}
  for _, e in ipairs(plan) do
    local text = slurp(jdir .. "/" .. e.name .. ".json")
    local r = text and json.decode(text)
    local typ, id
    if type(r) == "table" and type(r.key) == "string" then typ, id = r.key:match(KEY_RX) end
    if r and type(r) == "table" and r.aish == "rec/1" and typ and TYPES[typ] and type(r.rev) == "table" then
      recs[e.name] = { rec = r, typ = typ, id = id, etag = e.etag }
      keys[#keys + 1] = r.key; order[#order + 1] = e.name
    elseif text then io.stderr:write("kaivo.lua: not a record: ", e.name, "\n") end
  end
  if #keys > 0 then
    local kf = jdir .. "/keys.txt"
    local f = assert(io.open(kf, "wb")); f:write(table.concat(keys, "\n"), "\n"); f:close()
    local p = assert(io.popen("'" .. (os.getenv("KV_DEC") or "./kaivo-dec"):gsub("'", "'\\''") .. "' name '" .. keyfile:gsub("'", "'\\''") .. "' - < '" .. kf:gsub("'", "'\\''") .. "'", "r"))
    local i = 0
    for line in p:lines() do
      i = i + 1
      local name = order[i]
      if name and line ~= name then io.stderr:write("kaivo.lua: name does not match its record: ", name, "\n"); recs[name] = nil end
    end
    p:close()
    if i ~= #order then fail("kaivo-dec name gave no answer") end
  end
  for name, x in pairs(recs) do
    local r, v = x.rec, type(x.rec.values) == "table" and x.rec.values or {}
    local e = { e = x.etag, t = x.typ }
    if x.typ == "article" then
      e.i = x.id
      if r.deleted == true then e.d = true
      else
        e.ts = str(v.timestamp) or ""
        local ra = val(v.readAt)
        e.r = (ra and ra ~= false and ra ~= 0 and ra ~= "") and true or nil
        e.a = val(v.archived) == true or nil
        local has = (str(v.content) or ""):match("%S") or (str(v.summaryBase) or ""):match("%S") or (str(v.summary) or ""):match("%S")
        e.s = (val(v.feedStub) or val(v.savedOnly) or not has) and true or nil
      end
    end
    st.items[name] = e
  end
  -- the HTML files
  local DROP = { script = true, style = true, iframe = true, frame = true, frameset = true, object = true, embed = true, form = true,
    button = true, select = true, textarea = true, noscript = true, svg = true, canvas = true, video = true, audio = true, template = true, head = true, title = true }
  local function clean(html)
    html = tostring(html or "")
    local low = html:lower()
    local o, pos, len = {}, 1, #html
    while pos <= len do
      local lt = html:find("<", pos, true)
      if not lt then o[#o + 1] = html:sub(pos); break end
      if lt > pos then o[#o + 1] = html:sub(pos, lt - 1) end
      if html:sub(lt, lt + 3) == "<!--" then
        local e = html:find("-->", lt + 4, true); pos = e and e + 3 or len + 1
      else
        local gt = html:find(">", lt + 1, true) or len
        local tag = html:sub(lt, gt)
        local closing, name = low:match("^<(/?)([%a][%w]*)", lt)
        if not name then o[#o + 1] = "&lt;"; pos = lt + 1
        elseif DROP[name] then
          if closing == "" and not tag:find("/>$") then
            local e = low:find("</" .. name .. "%s*>", gt + 1)
            pos = e and (low:find(">", e, true) or len) + 1 or gt + 1
          else pos = gt + 1 end
        elseif name == "img" then   -- no images: their description stays
          local alt = tag:match('%s[aA][lL][tT]%s*=%s*"([^"]*)"') or tag:match("%s[aA][lL][tT]%s*=%s*'([^']*)'")
          if alt and alt:match("%S") then o[#o + 1] = "<i>[" .. alt .. "]</i>" end
          pos = gt + 1
        elseif name == "html" or name == "body" or name == "meta" or name == "link" or name == "base" or name == "input" or name == "picture" or name == "source" then pos = gt + 1
        else   -- the tag without its attributes (no handlers, styles or javascript:), links keep a plain http address
          local keep = ""
          if name == "a" and closing == "" then
            local href = tag:match('%s[hH][rR][eE][fF]%s*=%s*"([^"]*)"') or tag:match("%s[hH][rR][eE][fF]%s*=%s*'([^']*)'")
            if href and href:lower():match("^%s*https?://") then keep = ' href="' .. href:gsub('"', "&quot;") .. '"' end
          end
          o[#o + 1] = "<" .. closing .. name .. keep .. (tag:find("/>$") and "/>" or ">")
          pos = gt + 1
        end
      end
    end
    return table.concat(o)
  end
  local written, failed = 0, 0
  local inPlan = {}
  for _, e in ipairs(plan) do inPlan[e.name] = true end
  for _, w in ipairs(write and wanted(st.items, max) or {}) do
    local path = out .. "/kv-" .. safeId(w.id) .. ".html"
    local have = io.open(path, "rb")
    if have then have:close()
    elseif recs[w.name] then
      local v = recs[w.name].rec.values or {}
      local title = str(v.title) and v.title:match("%S") and v.title or "Untitled"
      local url = str(v.url) or ""
      local summary = str(v.summaryBase) or str(v.summary) or ""
      local content = str(v.content) or ""
      local by = str(v.byline) or str(v.author) or ""
      local f = io.open(path .. ".tmp", "wb")
      if f then
        f:write('<html><head><meta charset="utf-8"><title>', esc(title), '</title></head><body><h1>', esc(title), '</h1>')
        if by ~= "" then f:write("<p><i>", esc(by), "</i></p>") end
        if url ~= "" then f:write("<p>", esc(url), "</p>") end
        if (w.ts or "") ~= "" then f:write("<p>", esc(w.ts:sub(1, 10)), "</p>") end
        if summary:match("%S") then f:write("<h2>Summary</h2>", clean(summary), "<hr/>") end
        if content:match("%S") then f:write(clean(content)) else f:write("<p><i>Only the summary was saved, not the article.</i></p>") end
        f:write("</body></html>\n")
        f:close()
        os.rename(path .. ".tmp", path); written = written + 1
      end
    elseif inPlan[w.name] then
      failed = failed + 1   -- downloaded but not readable this time: tried again at the next sync (it still has no file)
    end
  end
  saveState(statePath, st)
  print(written .. " " .. failed)
else
  fail("usage: canon | enc | meta | list | plan | chunks | body | split | apply")
end
