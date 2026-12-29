// Turning the picture (PALM/rotate: 0, 90, 180, 270). Everything is still drawn the same way, only into a buffer of
// the turned size; what changes is copied, turned, into the panel's memory right before each refresh. Upright there is
// no buffer and nothing is different.
#define TURN_POLL_MS 300

// a rectangle of the turned picture, as it lies on the panel
static void turn_rect(kfb_t *f, int *x, int *y, int *w, int *h) {
  int x0 = *x, y0 = *y, w0 = *w, h0 = *h;
  if (f->rot == 90) { *x = f->hw_sw - y0 - h0; *y = x0; *w = h0; *h = w0; }
  else if (f->rot == 270) { *x = y0; *y = f->hw_sh - x0 - w0; *w = h0; *h = w0; }
  else if (f->rot == 180) { *x = f->hw_sw - x0 - w0; *y = f->hw_sh - y0 - h0; }
}

// a touch on the panel, in the turned picture
static void turn_touch(kfb_t *f, int *px, int *py) {
  int x = *px, y = *py;
  if (f->rot == 90) { *px = y; *py = f->hw_sw - 1 - x; }
  else if (f->rot == 270) { *px = f->hw_sh - 1 - y; *py = x; }
  else if (f->rot == 180) { *px = f->hw_sw - 1 - x; *py = f->hw_sh - 1 - y; }
}

static void turn_blit(kfb_t *f, int x0, int y0, int x1, int y1) {
  int x, y;
  if (x0 < 0) x0 = 0;
  if (y0 < 0) y0 = 0;
  if (x1 > f->sw) x1 = f->sw;
  if (y1 > f->sh) y1 = f->sh;
  for (y = y0; y < y1; y++) {
    const uint8_t *src = f->fbp + (size_t)y * f->stride + x0;
    for (x = x0; x < x1; x++, src++) {
      int hx = f->rot == 90 ? f->hw_sw - 1 - y : f->rot == 270 ? y : f->hw_sw - 1 - x;
      int hy = f->rot == 90 ? x : f->rot == 270 ? f->hw_sh - 1 - x : f->hw_sh - 1 - y;
      f->hw[(size_t)hy * f->hw_stride + hx] = *src;
    }
  }
}

// scale and place of the Palm screen for the size the picture has now
static void turn_fit(kfb_t *f) {
  int s;
  f->lw = f->rot == 90 || f->rot == 270 ? ((f->lh * f->lh) / f->lw0) & ~1 : f->lw0;   // as pumpkin.c turned_width()
  kb_wide = f->rot == 90 || f->rot == 270 ? 0 : f->lw0;
  f->bar_y = f->sh - f->barh;
  s = (f->sw * 1024) / f->lw;
  if ((f->bar_y * 1024) / f->lh < s) s = (f->bar_y * 1024) / f->lh;
  if (f->want_scale > 0 && f->want_scale * 1024 < s) s = f->want_scale * 1024;
  f->scale = s;
  f->ox = (f->sw - (f->lw * s) / 1024) / 2;
  f->oy = (f->bar_y - (f->lh * s) / 1024) / 2;
}

// looks at the setting now and then; returns 1 when the picture was turned
static int turn_poll(kfb_t *f) {
  FILE *file;
  int deg = 0, side, wasSide;
  uint8_t *buf;
  static time_t seen;
  static long seen_ns;
  struct stat st;
  int changed;
  if (!f->hw || f->bpp != 8) return 0;
  // another program had the panel while Palm OS was frozen (the Mac full screen, mac.sh): all of it goes out again
  if (access("/tmp/pumpkin-repaint", F_OK) == 0) {
    unlink("/tmp/pumpkin-repaint");
    if (f->shadow) { xfree(f->shadow); f->shadow = NULL; }
    mark_dirty(f, 0, 0, f->sw, f->sh);
    f->first = 1;
    f->used_at = mono_ms();   // the time away was not idle time
  }
  // a setting just written is read at once: the turn must be here before Palm OS's first drawing in the new width
  // arrives, or that drawing is wiped and nobody sends it again (a dock or a title left white)
  changed = stat("vfs/app_card/PALM/rotate", &st) == 0 && st.st_size > 0 && (st.st_mtim.tv_sec != seen || st.st_mtim.tv_nsec != seen_ns);
  if (changed) { seen = st.st_mtim.tv_sec; seen_ns = st.st_mtim.tv_nsec; }
  else if (mono_ms() - f->turn_looked < TURN_POLL_MS) return 0;
  f->turn_looked = mono_ms();
  if ((file = fopen("vfs/app_card/PALM/rotate", "r")) != NULL) {
    if (fscanf(file, "%d", &deg) != 1) deg = 0;
    fclose(file);
  }
  if (deg != 90 && deg != 180 && deg != 270) deg = 0;
  if (deg == f->rot) return 0;
  {   // the screens before Palm OS (start, passphrase) come up the same way next time
    const char *last = getenv("PUMPKIN_ROTLAST");
    FILE *to = last ? fopen(last, "w") : NULL;
    if (to) { fprintf(to, "%d\n", deg); fclose(to); }
  }
  side = deg == 90 || deg == 270;
  wasSide = f->rot == 90 || f->rot == 270;
  {
    int sw = side ? f->hw_sh : f->hw_sw, sh = side ? f->hw_sw : f->hw_sh, y;
    buf = xcalloc(1, (size_t)sw * sh);
    if (!buf) return 0;
    xmemset(buf, (f->inverted != f->dark) ? 0x00 : 0xff, (size_t)sw * sh);
    if (side == wasSide)   // a half turn: the same picture, the other way round
      for (y = 0; y < sh; y++) xmemcpy(buf + (size_t)y * sw, f->fbp + (size_t)y * f->stride, sw);
    if (f->fbp != f->hw) xfree(f->fbp);
    f->rot = deg;
    f->sw = sw;
    f->sh = sh;
    if (deg) { f->fbp = buf; f->stride = sw; }
    else {
      f->fbp = f->hw;
      f->stride = f->hw_stride;
      for (y = 0; y < sh; y++) xmemcpy(f->fbp + (size_t)y * f->stride, buf + (size_t)y * sw, sw);
      xfree(buf);
    }
  }
  if (f->shadow) { xfree(f->shadow); f->shadow = NULL; }
  turn_fit(f);
  dock_band_top = 0;
  f->diatop = 0;
  draw_bar(f);
  f->dirty = 0;
  mark_dirty(f, 0, 0, f->sw, f->sh);
  f->first = 1;
  debug(DEBUG_INFO, "KINDLE", "turned %d: %dx%d logical %dx%d scale %d/1024", deg, f->sw, f->sh, f->lw, f->lh, f->scale);
  return 1;
}
