// juke.h: the party jukebox. Guests on the same Wi-Fi search the songs of this Kindle and queue them in Listen's
// player. Included by games.c; on only while PALM/Audio/party exists (audio.sh, "party on"). Written by audio.sh:
//   PALM/Audio/catalog    "id<TAB>title<TAB>artist" (UTF-8): what guests see
//   PALM/Audio/.catalog   "src|path", line = id: stays on the Kindle, never sent
// A guest sends a number and nothing else; "add <number>" is appended to PALM/Audio/request.
#define JK_EACH 3      // songs one phone may have waiting
#define JK_SHOW 40
static const char *jk_dir;
static struct { char dev[20]; int id; time_t at; } jk_added[64];
static int jk_n;

static const char JK_PAGE[] =
"<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'><title>Jukebox</title>"
"<style>body{margin:0 auto;max-width:560px;padding:12px;font-family:system-ui,sans-serif;background:#fff;color:#000}"
"h1{margin:4px 0 8px}#now{border:2px solid #000;border-radius:10px;padding:10px 12px}#now b{display:block}"
"input{box-sizing:border-box;width:100%;font:inherit;padding:12px;margin:12px 0;border:2px solid #000;border-radius:10px}"
".s{display:flex;align-items:center;gap:10px;border-bottom:1px solid #ccc;padding:8px 0}.s span{flex:1;min-width:0}"
"small{display:block;color:#555}button{font:inherit;font-weight:700;border:2px solid #000;border-radius:8px;background:#000;color:#fff;min-width:64px;min-height:44px}"
"button:disabled{background:#fff;color:#000}#msg{font-weight:700;min-height:1.4em;margin:6px 0}</style>"
"<h1>Jukebox</h1><div id=now></div><input id=q type=search placeholder='Song or artist' aria-label='Search'><div id=msg role=status></div><div id=list></div>"
"<script>var dev='',done={},T;try{dev=localStorage.jk||(localStorage.jk=Math.random().toString(36).slice(2,12))}catch(e){dev=Math.random().toString(36).slice(2,12)}\n"
"function E(s){return String(s).replace(/[&<>\"]/g,function(c){return'&#'+c.charCodeAt(0)+';'})}\n"
"function $(i){return document.getElementById(i)}\n"
"function row(x){return'<b>'+E(x.t)+'</b><small>'+E(x.a)+'</small>'}\n"
"function load(){fetch('/api/juke?q='+encodeURIComponent($('q').value)).then(function(r){return r.json()}).then(function(r){\n"
"if(!r.on){$('now').innerHTML='The party is over.';$('list').innerHTML='';return}\n"
"$('now').innerHTML=(r.now?'<small>Now</small>'+row(r.now):'<small>Nothing playing. Pick a song.</small>')+(r.next.length?'<small>Next</small>'+r.next.map(row).join(''):'');\n"
"$('list').innerHTML=r.songs.map(function(s){return'<div class=s><span>'+row(s)+'</span><button data-i='+s.id+(done[s.id]?' disabled>Added':'>Add')+'</button></div>'}).join('')+(r.total>r.songs.length?'<p><small>'+r.total+' songs: type to find more</small></p>':r.total?'':'<p>'+(r.all?'No song matches.':'The song list is still being collected.')+'</p>')\n"
"}).catch(function(){$('msg').textContent='The jukebox does not answer.'})}\n"
"$('list').onclick=function(e){var i=e.target.getAttribute('data-i');if(!i)return;fetch('/api/juke/add',{method:'POST',body:'id='+i+'&dev='+dev}).then(function(r){return r.json()}).then(function(r){\n"
"$('msg').textContent=r.error||'Added.';if(!r.error)done[i]=1;setTimeout(load,1500);load()})};\n"
"$('q').oninput=function(){clearTimeout(T);T=setTimeout(load,300)};load();setInterval(load,5000)</script>";

static FILE *jk_open(const char *name) { char p[400]; snprintf(p, sizeof p, "%s/%s", jk_dir, name); return fopen(p, "rb"); }
static int jk_on(void) { FILE *f; if (!jk_dir || !(f = jk_open("party"))) return 0; fclose(f); return 1; }
static void jk_text(const char *s, int latin) {   // a JSON string; the player's queue and "now" are Windows-1252
  J("\"");
  for (; *s && jlen < sizeof json - 512; s++) {
    unsigned char c = (unsigned char)*s;
    if (c == '"' || c == '\\') J("\\%c", c);
    else if (c < 32) continue;
    else if (latin && c >= 0xa0) J("%c%c", 0xc0 | c >> 6, 0x80 | (c & 63));
    else if (latin && c >= 0x80) J("'");
    else J("%c", c);
  }
  J("\"");
}
static void jk_song(const char *t, const char *a, int latin) { J("{\"t\":"); jk_text(t, latin); J(",\"a\":"); jk_text(a, latin); }
static void jk_line(char *l) { l[strcspn(l, "\r\n")] = 0; }
static int jk_now(int *playing) {   // the queue entry in play, and whether it runs
  FILE *f = jk_open("now"); char l[512]; int idx = -1;
  *playing = 0;
  if (!f) return -1;
  while (fgets(l, sizeof l, f)) {
    jk_line(l);
    if (!strncmp(l, "index: ", 7)) idx = atoi(l + 7);
    else if (!strncmp(l, "state: ", 7)) *playing = !strcmp(l + 7, "play") || !strcmp(l + 7, "pause");
  }
  fclose(f);
  return idx;
}
static int jk_ref(int id, char *out, size_t n) {   // "src|path" of a song
  FILE *f = jk_open(".catalog"); int k = 0, ok = 0;
  if (!f) return 0;
  while (!ok && fgets(out, (int)n, f)) if (++k == id) { jk_line(out); ok = 1; }
  fclose(f);
  return ok;
}
static int jk_waiting(const char *ref) {   // is this song in play or still to come?
  FILE *f = jk_open(".queue"); char l[1024]; int k = 0, playing, idx = jk_now(&playing), hit = 0;
  size_t n = strlen(ref);
  if (!f) return 0;
  while (fgets(l, sizeof l, f)) { if ((k > idx || (k == idx && playing)) && !strncmp(l, ref, n) && l[n] == '|') hit = 1; k++; }
  fclose(f);
  return hit;
}
// entry k of the queue (src|ref|title|artist). put: 0 only asks whether it is there, 1 writes it, 2 with a comma first
static int jk_entry(int k, int put) {
  FILE *f = jk_open(".queue"); char l[1024], *title, *artist; int i = 0, found = 0;
  if (!f) return 0;
  while (!found && k >= 0 && fgets(l, sizeof l, f)) if (i++ == k) found = 1;
  fclose(f);
  if (!found) return 0;
  jk_line(l);
  if (!(title = strchr(l, '|')) || !(title = strchr(title + 1, '|'))) return 0;
  title++;
  artist = strchr(title, '|'); if (artist) *artist++ = 0; else artist = "";
  if (put) { if (put == 2) J(","); jk_song(title, artist, 1); J("}"); }
  return 1;
}
static void jk_list(int fd, char *query) {
  char want[64], words[64], l[1024], *w[8], *s;
  int nw = 0, total = 0, shown = 0, all = 0, playing, idx, k, n = 0;
  FILE *f;
  jlen = 0;
  if (!jk_on()) { J("{\"on\":0}"); reply_json(fd, "200 OK"); return; }
  param(query, "q", want, sizeof want);
  snprintf(words, sizeof words, "%s", want);
  for (s = strtok(words, " "); s && nw < 8; s = strtok(NULL, " ")) w[nw++] = s;
  idx = jk_now(&playing);
  J("{\"on\":1,\"now\":");
  if (!playing || !jk_entry(idx, 1)) J("null");
  J(",\"next\":[");
  for (k = idx + 1; n < 8 && jk_entry(k, 0); k++) if (jk_entry(k, n ? 2 : 1)) n++;
  J("],\"songs\":[");
  f = jk_open("catalog");
  while (f && fgets(l, sizeof l, f)) {
    char *title, *artist, hay[1024]; int i, id;
    jk_line(l);
    if (!(title = strchr(l, '\t'))) continue;
    *title++ = 0; id = atoi(l); all++;
    artist = strchr(title, '\t'); if (artist) *artist++ = 0; else artist = "";
    snprintf(hay, sizeof hay, "%s %s", title, artist);
    for (i = 0; i < nw && strcasestr(hay, w[i]); i++) ;
    if (i < nw) continue;
    total++;
    if (shown < JK_SHOW && jlen < sizeof json - 1024) { if (shown++) J(","); J("{\"id\":%d,\"t\":", id); jk_text(title, 0); J(",\"a\":"); jk_text(artist, 0); J("}"); }
  }
  if (f) fclose(f);
  J("],\"total\":%d,\"all\":%d}", total, all);
  reply_json(fd, "200 OK");
}
static void jk_add(int fd, char *body) {
  char v[24], dev[20], ref[900], other[900], p[400];
  const char *err = NULL;
  int id, i, mine = 0, fresh = 0;
  time_t now = time(NULL);
  FILE *f;
  param(body, "id", v, sizeof v);
  param(body, "dev", dev, sizeof dev);
  id = v[0] && strspn(v, "0123456789") == strlen(v) && strlen(v) < 7 ? atoi(v) : 0;
  if (!jk_on()) err = "The party is over.";
  else if (id < 1 || !dev[0] || !jk_ref(id, ref, sizeof ref)) err = "No such song.";
  else {
    for (i = 0; i < jk_n; i++) {
      int recent = now - jk_added[i].at < 5;   // not in the queue file yet
      if (recent && jk_added[i].id == id) fresh = 1;
      if (!strcmp(jk_added[i].dev, dev) && (recent || (jk_ref(jk_added[i].id, other, sizeof other) && jk_waiting(other)))) mine++;
    }
    if (fresh || jk_waiting(ref)) err = "That one is already coming.";
    else if (mine >= JK_EACH) err = "Three of yours are waiting. Let one play first.";
  }
  if (!err) {
    snprintf(p, sizeof p, "%s/request", jk_dir);
    if (!(f = fopen(p, "ab"))) err = "The jukebox cannot take songs.";
    else {
      fprintf(f, "add %d\n", id); fclose(f);
      if (jk_n == 64) { memmove(jk_added, jk_added + 1, 63 * sizeof jk_added[0]); jk_n--; }
      snprintf(jk_added[jk_n].dev, sizeof jk_added[0].dev, "%s", dev); jk_added[jk_n].id = id; jk_added[jk_n++].at = now;
    }
  }
  jlen = 0;
  if (err) { J("{\"error\":"); jstr(err); J("}"); } else J("{\"ok\":1}");
  reply_json(fd, "200 OK");
}
static int juke(int fd, const char *path, char *query, char *body, int post) {   // 1: answered
  if (!jk_dir) return 0;
  if (!post && !strcmp(path, "/jukebox")) reply(fd, "200 OK", "text/html; charset=utf-8", JK_PAGE, sizeof JK_PAGE - 1);
  else if (!post && !strcmp(path, "/api/juke")) jk_list(fd, query);
  else if (post && !strcmp(path, "/api/juke/add")) jk_add(fd, body);
  else return 0;
  close(fd);
  return 1;
}
