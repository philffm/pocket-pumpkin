-- PumpkinOS on Kindle (e-ink via FBInk).
-- Default layout "palm": classic Palm screen with Graffiti area (320x544), scaled to the panel height.
-- KINDLE_LAYOUT=bar: full-panel app screen + Kindle button bar (experimental).
function cleanup_callback()
  if pumpkin then
    pumpkin.finish()
  end
end

pit.cleanup(cleanup_callback)

-- Pixel style (System > Look > Pixel style, the file PALM/pixelstyle; docs/SHARP.md). The grid is chosen once, here:
--   retro (default, also for a missing or unknown word): 544 tall, the width from the panel's aspect (402 x 544 on a
--         1072 x 1448 panel, scale 2.667)
--   sharp: every logical pixel is 2 x 2 panel pixels (536 x 724 on 1072 x 1448): smaller controls, more on screen.
--         Retro instead when the screen is turned at start (90 or 270: only the width follows a turn, so the scale
--         would be uneven) or when the app area would be lower than 480 (Palm apps need that much).
-- With encryption on, this runs in the unlocked copy (run.sh opens it before Palm OS starts), so the file is there.
function first_word(path)
  local f = io and io.open(path, "r")
  if not f then return nil end
  local s = f:read("l")
  f:close()
  return s and s:match("^%s*(%S+)")
end

function pixel_grid(style, rot, sw, sh)
  local retro = { width = (544 * sw) // sh, height = 480 }
  if style == "retro" then return retro, "retro" end   -- Sharp is the default: no file, an empty one or any other word is Sharp
  if rot == 90 or rot == 270 then return retro, "retro (sharp wanted, but the screen is turned)" end
  local w, h = sw // 2, sh // 2 - 64
  if h < 480 then return retro, "retro (sharp wanted, but the panel is too small: " .. h .. " high)" end
  return { width = w, height = h }, "sharp"
end

lib = pit.loadlib("libkindlesim")
if not lib then
  print("could not load libkindle")
  pit.finish(0)
  return
end

pit.mount("./vfs/", "/")

pumpkin = pit.loadlib("libos")
pumpkin.init()

if pit.getenv("KINDLE_LAYOUT") == "bar" then
  scale, barh = 3, 120
  lib.setup(scale, barh)
  pumpkin.start {
    density = 144, depth = 16, mode = 1, dia = false, hdepth = lib.hdepth,
    width   = lib.screen_width // scale,
    height  = (lib.screen_height - barh) // scale,
  }
else
  -- Palm DIA layout (544 tall incl. Graffiti + icon bar); width stretched to the panel's aspect,
  -- the 320px Graffiti strip is centered. The down-arrow in the strip collapses the Graffiti pad.
  lib.setup(0, 0)
  local grid, why = pixel_grid(first_word("vfs/app_card/PALM/pixelstyle"), tonumber(first_word("vfs/app_card/PALM/rotate")),
                               lib.screen_width, lib.screen_height)
  print("pixel style: " .. why .. ", " .. grid.width .. "x" .. grid.height)
  pumpkin.start {
    density = 144, depth = 16, mode = 1, dia = true, hdepth = lib.hdepth,
    width = grid.width, height = grid.height,
    launcher = "Home",
  }
end
