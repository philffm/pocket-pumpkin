-- PumpkinOS on Kindle (e-ink via FBInk). Logical Palm screen 320x480 (hi-res+ with DIA),
-- scaled up by an integer factor to fill the panel.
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

pit.mount("./vfs/", "/")

pumpkin = pit.loadlib("libos")
pumpkin.init()

-- fill the panel: logical size = panel / 3 (3x pixel scaling), minus the 64px DIA strip PumpkinOS adds
scale = 3
lib.scale(scale)
lw = lib.screen_width // scale
lh = lib.screen_height // scale - 64

pumpkin.start {
  density  = 144,
  width    = lw,
  height   = lh,
  depth    = 16,
  mode     = 1,
  dia      = true,
  hdepth   = lib.hdepth
}
