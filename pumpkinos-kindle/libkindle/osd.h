// What changed by key is shown for a moment: the front light (PALM/light) and the volume (PALM/Audio/volume), as a
// picture and a row of segments near the top. Drawn here, so it shows over every app. Not right after a touch (Quick
// settings and the dock's panel show their own bars) and not on a locked screen.
#define OSD_MS 1500
#define OSD_W 600
#define OSD_H 128

static void osd_box(uint8_t *p, int x, int y, int w, int h, uint8_t v) {
  int i, j;
  for (j = y; j < y + h; j++) for (i = x; i < x + w; i++) if (i >= 0 && i < OSD_W && j >= 0 && j < OSD_H) p[j * OSD_W + i] = v;
}

// the picture: kind 0 a sun (light), 1 a speaker (volume); on of n segments filled
static void osd_picture(uint8_t *p, int kind, int on, int n, uint8_t ink, uint8_t paper) {
  int i, x, y, sw = (OSD_W - 150) / n;
  osd_box(p, 0, 0, OSD_W, OSD_H, ink);
  osd_box(p, 6, 6, OSD_W - 12, OSD_H - 12, paper);
  if (!kind) {
    for (y = -22; y <= 22; y++) for (x = -22; x <= 22; x++) if (x * x + y * y <= 22 * 22) osd_box(p, 62 + x, 64 + y, 1, 1, ink);
    osd_box(p, 58, 20, 8, 16, ink); osd_box(p, 58, 92, 8, 16, ink); osd_box(p, 18, 60, 16, 8, ink); osd_box(p, 90, 60, 16, 8, ink);
    for (i = 30; i < 40; i++) { osd_box(p, 62 - i, 64 - i, 7, 7, ink); osd_box(p, 56 + i, 64 - i, 7, 7, ink); osd_box(p, 62 - i, 58 + i, 7, 7, ink); osd_box(p, 56 + i, 58 + i, 7, 7, ink); }
  } else {
    osd_box(p, 28, 48, 24, 32, ink);
    for (i = 0; i < 28; i++) osd_box(p, 52 + i, 48 - i, 1, 32 + 2 * i, ink);
    if (on) { osd_box(p, 90, 46, 6, 36, ink); }
    if (on > n / 2) { osd_box(p, 104, 34, 6, 60, ink); }
  }
  for (i = 0; i < n; i++) {
    x = 126 + i * sw;
    osd_box(p, x, 36, sw - 6, 56, ink);
    if (i >= on) osd_box(p, x + 3, 39, sw - 12, 50, paper);
  }
}

static void osd_end(kfb_t *f) {   // put back what was under it, except where something new was drawn meanwhile
  int x, y;
  if (!f->osd_on) return;
  f->osd_on = 0;
  if (f->osd_sw != f->sw || !f->fbp) return;   // the picture was turned: it is gone with the old one
  for (y = 0; y < OSD_H; y++) {
    uint8_t *row = f->fbp + (size_t)(f->osd_y + y) * f->stride + f->osd_x;
    for (x = 0; x < OSD_W; x++) if (row[x] == f->osd_drawn[y * OSD_W + x]) row[x] = f->osd_under[y * OSD_W + x];
  }
  mark_dirty(f, f->osd_x, f->osd_y, f->osd_x + OSD_W, f->osd_y + OSD_H);
}

static void osd_show(kfb_t *f, int kind, int on, int n) {
  int x, y, inv = f->inverted != f->dark;
  if (f->bpp != 8 || !f->fbp || f->sw < OSD_W || f->sh < OSD_H + 48) return;
  if (!f->osd_under) f->osd_under = xmalloc(OSD_W * OSD_H);
  if (!f->osd_drawn) f->osd_drawn = xmalloc(OSD_W * OSD_H);
  if (!f->osd_under || !f->osd_drawn) return;
  if (f->osd_on && f->osd_sw != f->sw) f->osd_on = 0;
  if (!f->osd_on) {
    f->osd_x = (f->sw - OSD_W) / 2; f->osd_y = 48; f->osd_sw = f->sw;
    for (y = 0; y < OSD_H; y++) xmemcpy(f->osd_under + y * OSD_W, f->fbp + (size_t)(f->osd_y + y) * f->stride + f->osd_x, OSD_W);
  } else {   // what the app drew since the last one stays
    for (y = 0; y < OSD_H; y++) {
      uint8_t *row = f->fbp + (size_t)(f->osd_y + y) * f->stride + f->osd_x;
      for (x = 0; x < OSD_W; x++) if (row[x] != f->osd_drawn[y * OSD_W + x]) f->osd_under[y * OSD_W + x] = row[x];
    }
  }
  osd_picture(f->osd_drawn, kind, on, n, inv ? 0xff : 0x00, inv ? 0x00 : 0xff);
  for (y = 0; y < OSD_H; y++) xmemcpy(f->fbp + (size_t)(f->osd_y + y) * f->stride + f->osd_x, f->osd_drawn + y * OSD_W, OSD_W);
  f->osd_on = 1;
  f->osd_until = mono_ms() + OSD_MS;
  mark_dirty(f, f->osd_x, f->osd_y, f->osd_x + OSD_W, f->osd_y + OSD_H);
}

static void osd_poll(kfb_t *f) {
  FILE *file;
  int vol = -1, light = f->light, quiet;
  if (f->osd_on && (mono_ms() >= f->osd_until || f->locked)) osd_end(f);
  if (mono_ms() - f->osd_looked < 200) return;
  f->osd_looked = mono_ms();
  if ((file = fopen("vfs/app_card/PALM/Audio/volume", "r")) != NULL) {
    if (fscanf(file, "%d", &vol) != 1) vol = -1;
    fclose(file);
  }
  quiet = !f->locked && !f->down && mono_ms() - f->touch_at > 2000;
  // what is stored is one more than the value, so that 0 means nothing seen yet
  if (light >= 0 && f->osd_light && light + 1 != f->osd_light && quiet) osd_show(f, 0, (light + 1) / 2, 12);
  if (vol >= 0 && vol <= 100 && f->osd_vol && vol + 1 != f->osd_vol && quiet) osd_show(f, 1, (vol + 5) / 10, 10);
  if (light >= 0) f->osd_light = light + 1;
  if (vol >= 0) f->osd_vol = vol + 1;
}
