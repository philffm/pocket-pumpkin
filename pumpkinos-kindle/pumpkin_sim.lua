-- PumpkinOS on Kindle (e-ink via FBInk).
-- Default layout "palm": classic Palm screen with Graffiti area (320x544), scaled to the panel height.
-- KINDLE_LAYOUT=bar: full-panel app screen + Kindle button bar (experimental).
function cleanup_callback()
  if pumpkin then
    pumpkin.finish()
  end
end

pit.cleanup(cleanup_callback)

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
  pumpkin.start {
    density = 144, depth = 16, mode = 1, dia = true, hdepth = lib.hdepth,
    width = (544 * lib.screen_width) // lib.screen_height, height = 480,
    launcher = "Home",
  }
end
