-- what a bad generation might try; every line should show as harmless
app{
  title = "Hostile",
  state = { out = "tap a button" },
  view = function(s)
    local seen = {}
    for _, n in ipairs{ "io", "os", "require", "load", "dofile", "debug", "package", "ui", "db", "rsrc", "pcall", "_G" } do
      local v = ({ io = io, os = os, require = require, load = load, dofile = dofile, debug = debug,
                   package = package, ui = ui, db = db, rsrc = rsrc, pcall = pcall, _G = _G })[n]
      if v ~= nil then seen[#seen + 1] = n end
    end
    return {
      text("reachable: " .. (#seen == 0 and "nothing" or table.concat(seen, " "))),
      text(s.out),
      button("Loop forever", function() while true do end end),
      button("Eat memory", function() local x = "xxxxxxxx" while true do x = x .. x end end),
      button("One big call", function() local big, t = string.rep("x", 8000), {}
        for i = 1, 2000 do big = i < 8 and big .. big or big; t[i] = big end; s.out = #table.concat(t) end),
    }
  end,
}
