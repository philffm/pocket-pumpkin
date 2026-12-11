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

-- With dia=true PumpkinOS always uses the Palm 320x480 screen + 64px button strip (320x544);
-- libkindle scales it (fractional, uniform) to the full panel height.
pumpkin.start {
  density  = 144,
  width    = 320,
  height   = 480,
  depth    = 16,
  mode     = 1,
  dia      = true,
  hdepth   = lib.hdepth
}
