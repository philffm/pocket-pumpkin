-- readlater.lua: the JSON side of readlater.sh.
--   lua readlater.lua token FILE              prints the access token of Wallabag's /oauth/v2/token answer
--   lua readlater.lua entries FILE DIR [MAX]  writes one HTML file wb-<id>.html into DIR for each entry of
--                                             /api/entries.json that is not there yet; prints how many it wrote
-- The HTML is what Reader already knows how to open (books.lua turns it into pages). Nothing is deleted here.
package.path = "./lib/?.lua;" .. package.path
local json = require("json")
local function slurp(p) local f = io.open(p, "rb"); if not f then return nil end; local s = f:read("*a"); f:close(); return s end
local function esc(t) return (tostring(t):gsub("&", "&amp;"):gsub("<", "&lt;"):gsub(">", "&gt;")) end
local mode, file = arg[1], arg[2]
local t = json.decode(slurp(file) or "")
if type(t) ~= "table" then io.stderr:write("bad answer\n"); os.exit(1) end
if mode == "token" then
  local a = t.access_token
  if type(a) == "string" and a:match("[^%w%._~%+/=%-]") then io.stderr:write("odd token\n"); os.exit(1) end   -- it goes into curl's config file
  if type(a) ~= "string" or a == "" then io.stderr:write(tostring(t.error_description or t.error or "no token"), "\n"); os.exit(1) end
  print(a)
elseif mode == "entries" then
  local dir, max = arg[3], tonumber(arg[4] or "") or 40
  local items = t._embedded and t._embedded.items or {}
  local n = 0
  for _, e in ipairs(items) do
    local id = tonumber(e.id)
    if id and n < max then
      local path = dir .. "/wb-" .. string.format("%d", id) .. ".html"
      local have = io.open(path, "rb")
      if have then have:close()
      else
        local title = (type(e.title) == "string" and e.title ~= "") and e.title or "Untitled"
        local content = type(e.content) == "string" and e.content or ""
        local url = type(e.url) == "string" and e.url or ""
        local tmp = path .. ".tmp"
        local f = io.open(tmp, "wb")
        if f then
          f:write('<html><head><meta charset="utf-8"><title>', esc(title), '</title></head><body><h1>', esc(title), '</h1>')
          if url ~= "" then f:write("<p>", esc(url), "</p>") end
          f:write(content, "</body></html>")
          f:close()
          os.rename(tmp, path); n = n + 1
        end
      end
    end
  end
  print(n)
end
