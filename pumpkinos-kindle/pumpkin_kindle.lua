-- PumpkinOS on Kindle (e-ink via FBInk).
-- No Palm silkscreen/DIA: the app screen fills the panel at 3x, and libkindle draws its own
-- button bar at the bottom (HOME, MENU, FIND, KEYS, UP, DOWN).
function cleanup_callback()
  if pumpkin then
    pumpkin.finish()
  end
end

pit.cleanup(cleanup_callback)

lib = pit.loadlib("libkindle")
if not lib then
  print("could not load libkindle")
  pit.finish(0)
  return
end

scale = 3
barh  = 120   -- physical pixels for the button bar
lib.setup(scale, barh)

pit.mount("./vfs/", "/")

pumpkin = pit.loadlib("libos")
pumpkin.init()

pumpkin.start {
  density  = 144,
  width    = lib.screen_width // scale,
  height   = (lib.screen_height - barh) // scale,
  depth    = 16,
  mode     = 1,
  dia      = false,
  hdepth   = lib.hdepth
}
