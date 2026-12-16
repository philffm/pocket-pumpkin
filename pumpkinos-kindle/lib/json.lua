-- json.lua: a small JSON reader and writer for the helper scripts (Lua 5.1, what the Kindle has; no bit operators).
--   local json = require("json")      (run the helper with package.path = "./lib/?.lua;" .. package.path)
--   local t, err = json.decode(text)  -> a table, string, number, boolean or json.null; nil and a message on bad JSON
--   local s = json.encode(value)      -> JSON text (arrays are tables with 1..n, objects the rest; keys sorted)
-- \uXXXX comes out as UTF-8, surrogate pairs included. Numbers stay Lua numbers. json.null stands for null.
local json = { null = setmetatable({}, { __tostring = function() return "null" end }) }

local function utf8char(u)
  if u < 0x80 then return string.char(u) end
  if u < 0x800 then return string.char(0xC0 + math.floor(u / 64), 0x80 + u % 64) end
  if u < 0x10000 then return string.char(0xE0 + math.floor(u / 4096), 0x80 + math.floor(u / 64) % 64, 0x80 + u % 64) end
  return string.char(0xF0 + math.floor(u / 262144), 0x80 + math.floor(u / 4096) % 64, 0x80 + math.floor(u / 64) % 64, 0x80 + u % 64)
end

local esc = { b = "\b", f = "\f", n = "\n", r = "\r", t = "\t", ['"'] = '"', ["\\"] = "\\", ["/"] = "/" }

function json.decode(s)
  local pos = 1
  local function fail(m) error({ msg = m .. " at " .. pos }, 0) end
  local function ws() pos = s:find("[^ \t\r\n]", pos) or #s + 1 end
  local value
  local function str()
    local out = {}
    pos = pos + 1
    while true do
      local i = s:find('["\\]', pos)
      if not i then fail("unterminated string") end
      out[#out + 1] = s:sub(pos, i - 1)
      if s:sub(i, i) == '"' then pos = i + 1; return table.concat(out) end
      local c = s:sub(i + 1, i + 1)
      if c == "u" then
        local h = s:match("^%x%x%x%x", i + 2)
        if not h then fail("bad \\u escape") end
        local u = tonumber(h, 16); pos = i + 6
        if u >= 0xD800 and u < 0xDC00 then   -- a high surrogate: the low one follows
          local l = s:match("^\\u(%x%x%x%x)", pos)
          if l and tonumber(l, 16) >= 0xDC00 and tonumber(l, 16) < 0xE000 then u = 0x10000 + (u - 0xD800) * 1024 + tonumber(l, 16) - 0xDC00; pos = pos + 6 else u = 0xFFFD end
        elseif u >= 0xDC00 and u < 0xE000 then u = 0xFFFD end
        out[#out + 1] = utf8char(u)
      elseif esc[c] then out[#out + 1] = esc[c]; pos = i + 2
      else fail("bad escape") end
    end
  end
  function value()
    ws()
    local c = s:sub(pos, pos)
    if c == "{" then
      local t = {}
      pos = pos + 1; ws()
      if s:sub(pos, pos) == "}" then pos = pos + 1; return t end
      while true do
        ws()
        if s:sub(pos, pos) ~= '"' then fail("key expected") end
        local k = str(); ws()
        if s:sub(pos, pos) ~= ":" then fail("':' expected") end
        pos = pos + 1; t[k] = value(); ws()
        local d = s:sub(pos, pos); pos = pos + 1
        if d == "}" then return t end
        if d ~= "," then fail("',' or '}' expected") end
      end
    elseif c == "[" then
      local t, n = {}, 0
      pos = pos + 1; ws()
      if s:sub(pos, pos) == "]" then pos = pos + 1; return t end
      while true do
        n = n + 1; t[n] = value(); ws()
        local d = s:sub(pos, pos); pos = pos + 1
        if d == "]" then return t end
        if d ~= "," then fail("',' or ']' expected") end
      end
    elseif c == '"' then return str()
    elseif s:find("^true", pos) then pos = pos + 4; return true
    elseif s:find("^false", pos) then pos = pos + 5; return false
    elseif s:find("^null", pos) then pos = pos + 4; return json.null
    else
      local num = s:match("^-?%d+%.?%d*[eE]?[+-]?%d*", pos)
      if not num or num == "" then fail("unexpected character") end
      pos = pos + #num
      return tonumber(num) or fail("bad number")
    end
  end
  local ok, r = pcall(function() local v = value(); ws(); if pos <= #s then fail("text after the value") end; return v end)
  if ok then return r end
  return nil, type(r) == "table" and r.msg or tostring(r)
end

local function quote(s)
  return '"' .. s:gsub('[%c"\\]', function(c)
    return ({ ['"'] = '\\"', ["\\"] = "\\\\", ["\n"] = "\\n", ["\r"] = "\\r", ["\t"] = "\\t", ["\b"] = "\\b", ["\f"] = "\\f" })[c] or string.format("\\u%04x", c:byte())
  end) .. '"'
end

function json.encode(v)
  local t = type(v)
  if v == json.null or v == nil then return "null"
  elseif t == "boolean" then return tostring(v)
  elseif t == "number" then return (v == math.floor(v) and math.abs(v) < 1e15) and string.format("%d", v) or string.format("%.14g", v)
  elseif t == "string" then return quote(v)
  elseif t == "table" then
    local n, keys = #v, {}
    local isArray = true
    for k in pairs(v) do if type(k) ~= "number" or k < 1 or k > n or k ~= math.floor(k) then isArray = false end; keys[#keys + 1] = k end
    local out = {}
    if isArray and (n > 0 or next(v) == nil) then
      for i = 1, n do out[i] = json.encode(v[i]) end
      return "[" .. table.concat(out, ",") .. "]"
    end
    table.sort(keys, function(a, b) return tostring(a) < tostring(b) end)
    for i, k in ipairs(keys) do out[i] = quote(tostring(k)) .. ":" .. json.encode(v[k]) end
    return "{" .. table.concat(out, ",") .. "}"
  end
  error("cannot encode a " .. t)
end

return json
