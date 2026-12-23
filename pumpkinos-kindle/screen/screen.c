// pumpkin-screen: the Kindle's screen as a web page on the local network (System > Connections > Screen in browser).
// With SCREEN_CONTROL set, clicks and typing on the page go to the Kindle through the pipe libkindle reads.
// Usage: SCREEN_CODE=123456 pumpkin-screen port [picture.pgm]   (the picture file stands in for /dev/fb0 in tests)
// "Sound" on the page: while somebody listens, audio.sh plays into a pipe (44.1 kHz, 16 bit, stereo) that is
// passed on to the page instead of the speaker.
// A new picture is sent only when the screen changed. After 30 wrong codes nothing is served any more, and after
// 30 minutes with nobody looking it ends. GPL-3.0.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#ifndef IDLE_END
#define IDLE_END (30 * 60)
#endif
#define MAX_WRONG 30
#define MAX_KIDS 6

static int W, H, stride, control;
static const uint8_t *screen;
static const char *code, *pgm;
static struct { volatile int wrong; volatile time_t used, wrote; } *shared;   // wrote: when PALM/Screen/connected was last written

static int open_screen(void) {
  if (pgm) {
    FILE *f = fopen(pgm, "rb");
    int max;
    static uint8_t *p;
    if (!f || fscanf(f, "P5 %d %d %d", &W, &H, &max) != 3 || W <= 0 || H <= 0 || W > 4096 || H > 4096) return 0;
    fgetc(f);
    p = malloc((size_t)W * H);
    if (!p || fread(p, 1, (size_t)W * H, f) != (size_t)W * H) return 0;
    fclose(f);
    screen = p; stride = W;
    return 1;
  }
  struct fb_var_screeninfo v;
  struct fb_fix_screeninfo x;
  int fd = open("/dev/fb0", O_RDONLY);
  if (fd < 0 || ioctl(fd, FBIOGET_VSCREENINFO, &v) || ioctl(fd, FBIOGET_FSCREENINFO, &x) || v.bits_per_pixel != 8) return 0;
  uint8_t *m = mmap(NULL, x.smem_len, PROT_READ, MAP_SHARED, fd, 0);
  if (m == MAP_FAILED) return 0;
  W = v.xres; H = v.yres; stride = x.line_length;
  screen = m + (size_t)v.yoffset * stride + v.xoffset;
  return 1;
}

static uint32_t hash_rows(int phase, int step) {   // every step-th row, from row 'phase'
  uint32_t h = 2166136261u;
  if (pgm) open_screen();
  for (int y = phase; y < H; y += step) {
    const uint8_t *p = screen + (size_t)y * stride;
    int x = 0;
    for (; x + 4 <= W; x += 4) { uint32_t w; memcpy(&w, p + x, 4); h = (h ^ w) * 16777619u; h ^= h >> 15; }
    for (; x < W; x++) h = (h ^ p[x]) * 16777619u;
  }
  return h ? h : 1;
}
static uint32_t hash_screen(void) { return hash_rows(0, 1); }

// ---------------------------------------------------------------- a small PNG writer: fixed Huffman codes, and only
// two kinds of repeat (the byte before, the row above), which is what a page of text mostly is
static uint8_t *out;
static size_t olen;
static uint32_t bitbuf;
static int bitcount;
static void bits(uint32_t v, int n) {   // least significant bit first
  bitbuf |= v << bitcount;
  bitcount += n;
  while (bitcount >= 8) { out[olen++] = bitbuf; bitbuf >>= 8; bitcount -= 8; }
}
static void huff(uint32_t c, int n) {   // Huffman codes go in most significant bit first
  uint32_t r = 0;
  for (int i = 0; i < n; i++) r |= ((c >> i) & 1) << (n - 1 - i);
  bits(r, n);
}
static void literal(int s) {
  if (s < 144) huff(0x30 + s, 8);
  else if (s < 256) huff(0x190 + s - 144, 9);
  else if (s < 280) huff(s - 256, 7);
  else huff(0xC0 + s - 280, 8);
}
static void match(int len, int dist) {
  static const int lbase[] = { 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258 };
  static const int lext[] = { 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0 };
  static const int dbase[] = { 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577 };
  static const int dext[] = { 0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13 };
  int i = 28, d = 29;
  while (lbase[i] > len) i--;
  while (dbase[d] > dist) d--;
  literal(257 + i); bits(len - lbase[i], lext[i]);
  huff(d, 5); bits(dist - dbase[d], dext[d]);
}
static uint32_t crc(const uint8_t *p, size_t n) {
  static uint32_t t[256];
  uint32_t c = 0xFFFFFFFFu;
  if (!t[1]) for (int i = 0; i < 256; i++) { uint32_t k = i; for (int j = 0; j < 8; j++) k = k & 1 ? 0xEDB88320u ^ (k >> 1) : k >> 1; t[i] = k; }
  while (n--) c = t[(c ^ *p++) & 255] ^ (c >> 8);
  return ~c;
}
static void be32(uint32_t v) { out[olen++] = v >> 24; out[olen++] = v >> 16; out[olen++] = v >> 8; out[olen++] = v; }
static size_t chunk_start(const char *type) { be32(0); memcpy(out + olen, type, 4); olen += 4; return olen - 4; }
static void chunk_end(size_t at) {
  uint32_t n = olen - at - 4;
  out[at - 4] = n >> 24; out[at - 3] = n >> 16; out[at - 2] = n >> 8; out[at - 1] = n;
  be32(crc(out + at, olen - at));
}
static size_t png(void) {
  size_t row = (size_t)W + 1, n = row * H;
  uint8_t *raw = malloc(n);
  out = malloc(n + n / 4 + 1024);   // fixed codes grow a byte to 9 bits at worst
  if (!raw || !out) return 0;
  if (pgm) open_screen();
  for (int y = 0; y < H; y++) { raw[y * row] = 0; memcpy(raw + y * row + 1, screen + (size_t)y * stride, W); }
  memcpy(out, "\x89PNG\r\n\x1a\n", 8); olen = 8; bitbuf = 0; bitcount = 0;
  size_t at = chunk_start("IHDR");
  be32(W); be32(H); out[olen++] = 8; out[olen++] = 0; out[olen++] = 0; out[olen++] = 0; out[olen++] = 0;
  chunk_end(at);
  at = chunk_start("IDAT");
  out[olen++] = 0x78; out[olen++] = 0x01;
  bits(1, 1); bits(1, 2);   // one last block, fixed codes
  uint32_t a = 1, b = 0;
  for (size_t i = 0; i < n; i++) { a += raw[i]; if (a >= 65521) a -= 65521; b += a; if (b >= 65521) b -= 65521; }
  for (size_t i = 0; i < n;) {
    int max = n - i < 258 ? (int)(n - i) : 258, one = 0, up = 0;
    if (i) while (one < max && raw[i + one] == raw[i + one - 1]) one++;
    if (i >= row && row <= 32768) while (up < max && raw[i + up] == raw[i + up - row]) up++;
    if (up >= 3 && up > one) { match(up, row); i += up; }
    else if (one >= 3) { match(one, 1); i += one; }
    else literal(raw[i++]);
  }
  literal(256);
  if (bitcount) bits(0, 8 - bitcount);
  be32(b << 16 | a);
  chunk_end(at);
  at = chunk_start("IEND"); chunk_end(at);
  free(raw);
  return olen;
}

// ---------------------------------------------------------------- the web side
static const char PAGE[] =
  "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width'><title>Palm OS screen</title>"
  "<style>body{margin:0;background:#222;display:flex;justify-content:center;align-items:center;height:100vh}"
  "img{max-width:100%;max-height:100vh;background:#fff}p{position:fixed;top:4px;left:8px;color:#ccc;font:14px sans-serif}</style>"
  "<img id=s alt=''><p id=m></p><canvas id=z style='display:none;position:fixed;top:0;left:0;width:100%;height:100%'></canvas>"
  "<div id=p style='position:fixed;bottom:8px;right:8px;opacity:.85'><button id=d style='display:none'>Kindle display: on</button><button id=v style='display:none'>Visuals</button><button id=b style='font-size:16px'>Sound: off</button></div><script>"
  "var q=location.search,h=0,u,R=0;function next(){var x=new XMLHttpRequest();x.open('GET','/f'+q+'&h='+h);x.responseType='blob';x.timeout=40000;"
  "x.onload=function(){if(x.status==200){h=x.getResponseHeader('X-Hash');R=+x.getResponseHeader('X-Rot')||0;var n=URL.createObjectURL(x.response),i=document.getElementById('s');"
  "i.onload=function(){if(u)URL.revokeObjectURL(u);u=n;lay()};i.src=n}document.getElementById('m').textContent='';"
  "setTimeout(next,x.status==200||x.status==204?0:3000)};"
  "x.onerror=x.ontimeout=function(){document.getElementById('m').textContent='No answer from the Kindle';setTimeout(next,3000)};x.send()}next();"
  // control: the pointer and the keys, sent in order, one request at a time
  "var i=document.getElementById('s'),line=[],busy=0,down=0,moved=0;"
  "function flush(){if(busy||!line.length)return;busy=1;var x=new XMLHttpRequest();x.open('POST','/i'+q);x.timeout=5000;"
  "x.onloadend=function(){busy=0;flush()};x.send(line.splice(0,20).join('\\n')+'\\n')}"
  "function send(s){if(line.length<200)line.push(s);flush()}"
  // the picture is the panel as it lies in memory; when Palm OS is turned (R = 90, 180, 270 degrees) it is turned back here,
  // and a click is turned the other way into the panel's own coordinates
  "function fit(){var a=i.naturalWidth,b=i.naturalHeight,sd=R==90||R==270;return Math.min(innerWidth/(sd?b:a),innerHeight/(sd?a:b))}"
  "function lay(){var a=i.naturalWidth,b=i.naturalHeight;if(!a)return;var s=fit();"
  "i.style.cssText='touch-action:none;position:fixed;left:50%;top:50%;max-width:none;max-height:none;width:'+a*s+'px;height:'+b*s+'px;transform:translate(-50%,-50%) rotate('+(-R)+'deg)'}"
  "onresize=lay;i.draggable=false;"
  "function at(e){var a=i.naturalWidth,b=i.naturalHeight,s=fit(),dx=e.clientX-innerWidth/2,dy=e.clientY-innerHeight/2,"
  "c=Math.round(Math.cos(R*Math.PI/180)),n=Math.round(Math.sin(R*Math.PI/180)),X=Math.floor(a/2+(dx*c-dy*n)/s),Y=Math.floor(b/2+(dx*n+dy*c)/s);"
  "return Math.max(0,Math.min(a-1,X))+' '+Math.max(0,Math.min(b-1,Y))}"
  "i.onpointerdown=function(e){e.preventDefault();down=1;i.setPointerCapture(e.pointerId);send('d '+at(e))};"
  "i.onpointermove=function(e){if(down&&Date.now()-moved>80){moved=Date.now();send('m '+at(e))}};"
  "i.onpointerup=i.onpointercancel=function(e){if(down){down=0;send('u '+at(e))}};"
  "var N={Enter:'enter',Backspace:'back',Delete:'back',Tab:'tab',ArrowLeft:'left',ArrowRight:'right',ArrowUp:'up',ArrowDown:'down',PageUp:'up',PageDown:'down',Escape:'esc',Home:'home',ContextMenu:'menu'};"
  "document.onkeydown=function(e){var k=e.key,c;if(vis){if(k=='Escape')show(0);return}"
  "if((e.ctrlKey||e.metaKey)&&!e.altKey){c=k.toLowerCase();if(c==' ')k='find';else if(c=='m')k='menu';else if(/^[a-z]$/.test(c)&&c!='r')k='cmd '+c;else return}"
  "else if(N[k])k=N[k];else if(k.length==1&&k.charCodeAt(0)<256)k=k.charCodeAt(0);else return;"
  "e.preventDefault();send('k '+k)};"
  // sound: the raw stream, played piece by piece a quarter of a second behind
  "var b=document.getElementById('b'),A=window.AudioContext||window.webkitAudioContext,ac=null,stop=null;"
  "function play(c){var t=0,rest=new Uint8Array(0),ab=new AbortController();stop=function(){ab.abort()};"
  "fetch('/a'+q,{signal:ab.signal}).then(function(r){if(!r.ok||r.headers.get('Content-Type')!='application/octet-stream')return;var rd=r.body.getReader();return rd.read().then(function step(x){if(x.done)return;"
  "var d=new Uint8Array(rest.length+x.value.length);d.set(rest);d.set(x.value,rest.length);var n=d.length>>2;rest=d.slice(n*4);"
  "if(n){var v=new DataView(d.buffer),B=c.createBuffer(2,n,44100),l=B.getChannelData(0),R=B.getChannelData(1),j;"
  "for(j=0;j<n;j++){l[j]=v.getInt16(j*4,true)/32768;R[j]=v.getInt16(j*4+2,true)/32768}"
  "var s=c.createBufferSource();s.buffer=B;s.connect(c.an);if(t<c.currentTime+.05)t=c.currentTime+.25;s.start(t);t+=B.duration}"
  "return rd.read().then(step)})}).catch(function(){}).then(function(){if(ac===c)setTimeout(function(){if(ac===c)play(c)},2000)})}"
  "function toggle(){b.blur();if(ac){var c=ac;ac=null;stop();c.close();b.textContent='Sound: off'}else if(A){ac=new A();ac.an=ac.createAnalyser();ac.an.fftSize=4096;ac.an.smoothingTimeConstant=.7;ac.an.connect(ac.destination);var sp=ac.createChannelSplitter(2);ac.an.connect(sp);ac.al=ac.createAnalyser();ac.ar=ac.createAnalyser();sp.connect(ac.al,0);sp.connect(ac.ar,1);ac.resume();b.textContent='Sound: on';play(ac)}}"
  "b.onclick=toggle;"
  "var DB=document.getElementById('d'),dn=1;DB.onclick=function(){DB.blur();var x=new XMLHttpRequest();x.open('POST','/d'+q);"
  "x.onload=function(){if(x.status==204){dn=!dn;DB.textContent='Kindle display: '+(dn?'on':'off')}else DB.textContent='Kindle display: needs Control'};x.send(dn?'off':'on')};"
  // visuals: the sound that is playing, the song above it, in the colours of an old handheld. Three styles (vis 1..3): 64 bars,
  // an oscilloscope with the two channels against each other, and a waterfall of the frequencies over time
  "var z=document.getElementById('z'),g=z.getContext('2d'),V=document.getElementById('v'),vis=0,run=0,song='',by='',peaks=[],last=0;"
  "var SH=['#b9c4a4','#8c9679','#545e47','#1d2418'],wf=document.createElement('canvas'),w=wf.getContext('2d');wf.width=128;wf.height=96;"
  "var flag=0;function now(){fetch('/n'+q).then(function(r){return r.arrayBuffer()}).then(function(a){var t=new TextDecoder('windows-1252').decode(a);"
  "song=(t.match(/^title: (.*)$/m)||[0,''])[1];by=(t.match(/^artist: (.*)$/m)||[0,''])[1];"
  "var f=+(t.match(/^visuals: ([1-3])$/m)||[0,0])[1];if(f!=flag){flag=f;show(f)}"
  "if(/CrKey/.test(navigator.userAgent))document.getElementById('p').style.display=/^tvpanel: 1$/m.test(t)?'block':'none'}).catch(function(){}).then(function(){setTimeout(now,2000)})}"
  "function put(t,y,px){g.font='bold '+px+'px monospace';g.textAlign='center';g.fillText(t,z.width/2,y,z.width*.9)}"
  // the level at bin x of the spectrum, between two bins where a bar is narrower than one
  "function level(d,lo,hi){var m=0,k,x=(lo+hi)/2,i=x|0;if(hi-lo<1)return(d[i]||0)*(1-x+i)+(d[i+1]||0)*(x-i);for(k=lo|0;k<hi&&k<d.length;k++)if(d[k]>m)m=d[k];return m}"
  "function spectrum(an){var d=new Uint8Array(an?an.frequencyBinCount:0);if(an)an.getByteFrequencyData(d);return d}"
  "function edge(i,n){return 4*Math.pow(380,i/n)}"
  "function bars(W,H,an){var d=spectrum(an),N=W<600?32:64,cw=W*.92/N,u=Math.max(3,H*.56/40),i,j;"
  "for(i=0;i<N;i++){var n=Math.round(Math.max(0,level(d,edge(i,N),edge(i+1,N))-40)/215*40);peaks[i]=Math.max(n,(peaks[i]||0)-.6);"
  "for(j=0;j<Math.max(1,n);j++)g.fillRect(W*.04+i*cw,H*.9-(j+1)*u,cw*.75,u*.7);g.fillRect(W*.04+i*cw,H*.9-(Math.ceil(peaks[i])+1)*u,cw*.75,u*.3)}}"
  "function wave(a){var d=new Uint8Array(a?2048:0);if(a)a.getByteTimeDomainData(d);return d}"
  "function scope(W,H){var d=wave(ac&&ac.an),l=wave(ac&&ac.al),r=wave(ac&&ac.ar),p=Math.max(3,Math.round(H/160)),n=Math.round(W*.92/p),s=0,i,y,was;"
  // start at a rising zero crossing, so that a steady tone stands still
  "for(i=1;i<d.length/2;i++)if(d[i-1]<128&&d[i]>=128){s=i;break}"
  "for(i=0;i<=n;i++){y=H*.45+((d.length?d[s+(i*(d.length/2)/n|0)]:128)-128)/128*H*.3;y=Math.max(H*.28,Math.min(H*.62,y));y=Math.round(y/p)*p;"
  "if(!i)was=y;g.fillRect(W*.04+i*p,Math.min(y,was),p,Math.abs(y-was)+p);was=y}"
  "var R=H*.14,cx=W/2,cy=H*.79;g.strokeStyle=SH[1];g.lineWidth=p/2;g.strokeRect(cx-R,cy-R,R*2,R*2);"
  "for(i=0;i<l.length;i+=4){var X=Math.max(-.7,Math.min(.7,(l[i]-r[i])/128)),Y=Math.max(-.8,Math.min(.8,(l[i]+r[i]-256)/128));g.fillRect(cx+Math.round(X*R*1.4/p)*p,cy-Math.round(Y*R*1.2/p)*p,p,p)}}"
  "function fall(W,H,an){var d=spectrum(an),i;w.drawImage(wf,0,1);for(i=0;i<128;i++){var v=level(d,edge(i,128),edge(i+1,128));"
  "w.fillStyle=SH[v<90?0:v<140?1:v<190?2:3];w.fillRect(i,0,1,1)}g.imageSmoothingEnabled=false;g.drawImage(wf,W*.04,H*.29,W*.92,H*.65)}"
  "function draw(ms){if(!vis){run=0;return}requestAnimationFrame(draw);if(ms-last<33)return;last=ms;"
  "var W=z.width=z.clientWidth,H=z.height=z.clientHeight,an=ac&&ac.an;g.fillStyle=SH[0];g.fillRect(0,0,W,H);g.fillStyle=SH[3];"
  "put(song||(ac?'':'Sound is off'),H*.14,Math.max(20,H/14));put(by,H*.22,Math.max(14,H/26));"
  "if(vis==1)bars(W,H,an);else if(vis==2)scope(W,H);else fall(W,H,an)}"
  "function show(n){var el=document.documentElement;vis=n;z.style.display=n?'block':'none';V.textContent=['Visuals','Scope','Waterfall','Screen'][n];"
  "if(n){if(!ac)toggle();if(n==3){w.fillStyle=SH[0];w.fillRect(0,0,128,96)}if(!run){run=1;requestAnimationFrame(draw);"
  "if(el.requestFullscreen&&!/CrKey/.test(navigator.userAgent))el.requestFullscreen().catch(function(){})}}"
  "else if(document.fullscreenElement)document.exitFullscreen()}"
  "V.onclick=function(){V.blur();show((vis+1)%4)};z.onclick=function(){show(0)};"
  "if(/CrKey/.test(navigator.userAgent)){document.getElementById('p').style.display='none';toggle()}now()</script>";

static const char ASK[] =
  "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'><title>Palm OS screen</title>\n"
  "<style>\n"
  "html,body{height:100%;margin:0}\n"
  "body{background:#fff;display:flex;align-items:center;justify-content:center;font:bold 18px/1.3 'Courier New',ui-monospace,monospace;color:#000}\n"
  "#lcd{background:#fff;width:min(92vw,340px);border:2px solid #000;border-radius:6px;overflow:hidden}\n"
  "#bar{background:#000;color:#fff;padding:6px 12px;font-size:17px;letter-spacing:1px}\n"
  "#in{padding:14px 16px 16px;text-align:center}\n"
  "p{margin:0 0 12px;font-size:15px;font-weight:normal}\n"
  "#d{display:flex;gap:6px;justify-content:center;margin-bottom:14px}\n"
  "#d i{width:34px;height:44px;border:2px solid #000;border-radius:4px;font:bold 28px/44px 'Courier New',monospace;font-style:normal;background:#fff}\n"
  "#d i.on{box-shadow:inset 0 -4px 0 #000}\n"
  "#k{display:grid;grid-template-columns:repeat(3,1fr);gap:8px}\n"
  "#k button,#ok{font:bold 22px 'Courier New',monospace;color:#000;background:#fff;border:2px solid #000;border-radius:9px;padding:9px 0;cursor:pointer}\n"
  "#k button:active,#ok:active{background:#000;color:#fff}\n"
  "#ok{width:100%;margin-top:10px;font-size:20px}\n"
  "#h{display:block;position:absolute;opacity:0;pointer-events:none}\n"
  "</style>\n"
  "<div id=lcd><div id=bar>Palm OS screen</div><div id=in>\n"
  "<p>Type the code shown on the Kindle.</p>\n"
  "<form id=f><input id=h name=c inputmode=numeric maxlength=6 autocomplete=off autofocus>\n"
  "<div id=d></div><div id=k></div><button id=ok>OK</button></form></div></div>\n"
  "<script>\n"
  "var h=document.getElementById('h'),d=document.getElementById('d'),k=document.getElementById('k'),f=document.getElementById('f'),i;\n"
  "for(i=0;i<6;i++)d.appendChild(document.createElement('i'));\n"
  "function show(){var c=d.children,j;for(j=0;j<6;j++){c[j].textContent=h.value[j]?'\\u2022':'';c[j].className=j==h.value.length?'on':''}}\n"
  "function add(t){if(t=='<')h.value=h.value.slice(0,-1);else if(h.value.length<6)h.value+=t;show();if(h.value.length==6)f.submit()}\n"
  "'123456789<0>'.split('').forEach(function(t){var b=document.createElement('button');b.type='button';b.textContent=t=='<'?'\\u232b':t=='>'?'':t;if(t=='>')b.style.visibility='hidden';else b.onclick=function(){add(t)};k.appendChild(b)});\n"
  "h.oninput=function(){h.value=h.value.replace(/\\D/g,'');show();if(h.value.length==6)f.submit()};\n"
  "document.onkeydown=function(e){if(e.target!=h&&e.key>='0'&&e.key<='9')add(e.key);else if(e.target!=h&&e.key=='Backspace')add('<')};\n"
  "show();\n"
  "</script>\n";

static void send_all(int fd, const void *p, size_t n) {
  const char *c = p;
  while (n) { ssize_t k = write(fd, c, n); if (k <= 0) _exit(0); c += k; n -= k; }
}
static void reply(int fd, const char *status, const char *type, const char *extra, const void *body, size_t n) {
  char h[320];
  int k = snprintf(h, sizeof(h), "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nCache-Control: no-store\r\n"
    "Referrer-Policy: no-referrer\r\nConnection: close\r\n%s\r\n", status, type, n, extra);
  send_all(fd, h, k);
  send_all(fd, body, n);
}

// ---------------------------------------------------------------- sound
#define SOUND_PIPE "/tmp/pumpkin-screen.audio"
#define LISTEN "/tmp/pumpkin-screen.listen"   // the process that passes the sound on: audio.sh looks for it
#define BYTES_PER_SEC (44100 * 4)
static volatile sig_atomic_t quit;
static void on_quit(int s) { (void)s; quit = 1; }
static double seconds(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return t.tv_sec + t.tv_nsec / 1e9;
}
static int listener(void) {
  FILE *f = fopen(LISTEN, "r");
  int p = 0;
  if (f) { if (fscanf(f, "%d", &p) != 1) p = 0; fclose(f); }
  return p;
}
// read the pipe no faster than the sound plays, so that the player is held back as by a speaker
static void stream(int fd) {
  static const char head[] = "HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n";
  static char buf[8192];
  double t0 = 0, last = 0;
  long long sent = 0;
  alarm(0);
  prctl(PR_SET_PDEATHSIG, SIGTERM);
  signal(SIGTERM, on_quit);
  mkfifo(SOUND_PIPE, 0600);
  int in = open(SOUND_PIPE, O_RDWR | O_NONBLOCK);
  FILE *f = in < 0 ? NULL : fopen(LISTEN, "w");
  if (!f) return;
  fprintf(f, "%d\n", (int)getpid());
  fclose(f);
  send_all(fd, head, sizeof(head) - 1);
  while (!quit && listener() == getpid()) {   // until the page goes away or another one takes over
    char gone;
    ssize_t k = recv(fd, &gone, 1, MSG_DONTWAIT);
    if (k == 0 || (k < 0 && errno != EAGAIN && errno != EINTR)) break;
    double now = seconds();
    if (now - last > 0.5) { t0 = now; sent = 0; }   // after a silence: start counting anew
    long long room = (long long)((now - t0 + 0.3) * BYTES_PER_SEC) - sent;
    if (room >= 4) {
      ssize_t n = read(in, buf, room > (long long)sizeof(buf) ? sizeof(buf) : (size_t)room);
      if (n > 0) {
        if (write(fd, buf, n) != n) break;
        sent += n; last = now;
        shared->used = time(NULL);   // only what goes out counts: a listener that vanished must not keep the server up
        continue;
      }
    }
    usleep(20000);
  }
  if (listener() == getpid()) {
    unlink(LISTEN);
    sleep(3);   // the pipe stays open while audio.sh turns the sound back to the speaker
  }
  close(in);
}

// only well formed lines reach the pipe
static void input_lines(char *body) {
  char out[1024], *l, *save = NULL;
  int n = 0, fd = open("/tmp/pumpkin-remote", O_WRONLY | O_NONBLOCK);
  if (fd < 0) return;
  for (l = strtok_r(body, "\n", &save); l && n < (int)sizeof(out) - 40; l = strtok_r(NULL, "\n", &save)) {
    size_t len = strlen(l);
    if (len < 3 || len > 24 || l[1] != ' ' || !strchr("dmuk", l[0]) || strspn(l, " abcdefghijklmnopqrstuvwxyz0123456789") != len) continue;
    n += sprintf(out + n, "%s\n", l);
  }
  if (n && write(fd, out, n) != n) { /* the pipe is full: these are dropped */ }
  close(fd);
}

static void serve(int fd) {
  static char req[4096];
  char *q, *c, *end, *body = NULL;
  size_t got = 0, want = 0;
  int post;
  while (got < sizeof(req) - 1) {
    ssize_t k = read(fd, req + got, sizeof(req) - 1 - got);
    if (k <= 0) break;
    got += k; req[got] = 0;
    if (!body && (end = strstr(req, "\r\n\r\n")) != NULL) {
      char *cl = strcasestr(req, "\nContent-Length:");
      body = end + 4;
      want = cl && cl < end ? strtoul(cl + 16, NULL, 10) : 0;
      if (want > 2000) return;
    }
    if (body && got >= (size_t)(body - req) + want) break;
  }
  req[got] = 0;
  post = !strncmp(req, "POST /", 6);
  if (!post && strncmp(req, "GET /", 5)) return;
  char *path = req + (post ? 5 : 4);
  if ((end = strchr(path, ' ')) != NULL) *end = 0;
  q = strchr(path, '?');
  c = q ? strstr(q, "c=") : NULL;
  if (shared->wrong >= MAX_WRONG) { reply(fd, "403 Forbidden", "text/plain", "", "Too many wrong codes. Turn it off and on again on the Kindle.\n", 61); return; }
  if (!c || strncmp(c + 2, code, strlen(code)) || (c[2 + strlen(code)] && c[2 + strlen(code)] != '&')) {
    if (c) { __sync_add_and_fetch(&shared->wrong, 1); sleep(1); }
    reply(fd, "200 OK", "text/html", "", ASK, sizeof(ASK) - 1);
    return;
  }
  shared->used = time(NULL);
  {   // tells the Kindle that a browser is in, so it can hide the code (every few seconds is enough)
    if (shared->used - shared->wrote >= 5) {
      FILE *cf = fopen("vfs/app_card/PALM/Screen/connected", "w");
      shared->wrote = shared->used;
      if (cf) { fprintf(cf, "%ld\n", (long)shared->used); fclose(cf); }
    }
  }
  if (post) {
    if (!body || (strncmp(path, "/i?", 3) && strncmp(path, "/d?", 3))) return;
    if (!control) { reply(fd, "403 Forbidden", "text/plain", "", "", 0); return; }
    if (!strncmp(path, "/d?", 3)) {   // the Kindle's own display off or on: libkindle leaves the panel alone while this file is there
      if (!strncmp(body, "off", 3)) { FILE *h = fopen("vfs/app_card/PALM/Screen/headless", "w"); if (h) { fputs("1\n", h); fclose(h); } }
      else remove("vfs/app_card/PALM/Screen/headless");
      reply(fd, "204 No Content", "text/plain", "", "", 0);
      return;
    }
    input_lines(body);
    reply(fd, "204 No Content", "text/plain", "", "", 0);
    return;
  }
  if (!strncmp(path, "/a?", 3)) { stream(fd); return; }
  if (!strncmp(path, "/n?", 3)) {   // what plays, as the Audio app has it
    static char now[1024];
    int in = open("vfs/app_card/PALM/Audio/now", O_RDONLY);
    ssize_t n = in < 0 ? 0 : read(in, now, sizeof(now) - 24);   // room for the two 12-byte lines below
    if (in >= 0) close(in);
    if (n < 0) n = 0;
    char style = 0;   // Listen > TV pictures (PALM/Audio/visuals): 1 bars, 2 scope, 3 waterfall
    int v = open("vfs/app_card/PALM/Audio/visuals", O_RDONLY);
    if (v >= 0) { if (read(v, &style, 1) != 1) style = 0; close(v); }
    if (style >= '1' && style <= '3') { memcpy(now + n, "\nvisuals: 1\n", 12); now[n + 10] = style; n += 12; }
    if (access("vfs/app_card/PALM/Screen/tvpanel", F_OK) == 0) { memcpy(now + n, "\ntvpanel: 1\n", 12); n += 12; }   // the buttons at the bottom of the page, on a television
    reply(fd, "200 OK", "text/plain; charset=windows-1252", "", now, n > 0 ? n : 0);
    return;
  }
  if (strncmp(path, "/f?", 3)) { reply(fd, "200 OK", "text/html", "", PAGE, sizeof(PAGE) - 1); return; }
  char *hp = strstr(q, "&h=");
  uint32_t have = hp ? strtoul(hp + 3, NULL, 10) : 0, now = 0;
  uint32_t base[4];
  now = hash_screen();
  if (now == have) {   // nothing new yet: look every 25 ms at a quarter of the rows (a different quarter each time), for up to 20 s
    for (int k = 0; k < 4; k++) base[k] = hash_rows(k, 4);
    for (int i = 0; i < 800; i++) {
      usleep(25000);
      if (hash_rows(i & 3, 4) != base[i & 3]) { now = 0; break; }
    }
    if (now) { reply(fd, "204 No Content", "text/plain", "", "", 0); return; }
  }
  usleep(25000);   // let a redraw that has just started finish
  now = hash_screen();
  size_t n = png();
  char extra[96];
  int rot = 0;   // how Palm OS is turned (PALM/rotate): the page turns the picture back
  FILE *rf = fopen("vfs/app_card/PALM/rotate", "r");
  if (rf) { if (fscanf(rf, "%d", &rot) != 1) rot = 0; fclose(rf); }
  if (rot != 90 && rot != 180 && rot != 270) rot = 0;
  snprintf(extra, sizeof(extra), "X-Hash: %u\r\nX-Rot: %d\r\n", now, rot);
  if (n) reply(fd, "200 OK", "image/png", extra, out, n);
}

int main(int argc, char **argv) {
  int port = argc > 1 ? atoi(argv[1]) : 0, on = 1, kids = 0;
  code = getenv("SCREEN_CODE");
  control = getenv("SCREEN_CONTROL") != NULL;
  pgm = argc > 2 ? argv[2] : NULL;
  if (port <= 0 || !code || strlen(code) < 6) { fprintf(stderr, "usage: SCREEN_CODE=123456 pumpkin-screen port [picture.pgm]\n"); return 2; }
  if (!open_screen()) { fprintf(stderr, "no screen to read\n"); return 1; }
  shared = mmap(NULL, sizeof(*shared), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
  if (shared == MAP_FAILED) return 1;
  shared->used = time(NULL);
  signal(SIGPIPE, SIG_IGN);
  int s = socket(AF_INET, SOCK_STREAM, 0);
  struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(port) };
  setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
  if (s < 0 || bind(s, (struct sockaddr *)&a, sizeof(a)) || listen(s, 8)) { perror("listen"); return 1; }
  for (;;) {
    fd_set r;
    struct timeval t = { 5, 0 };
    while (kids && waitpid(-1, NULL, WNOHANG) > 0) kids--;
    if (time(NULL) - shared->used > IDLE_END) return 0;
    FD_ZERO(&r); FD_SET(s, &r);
    if (select(s + 1, &r, NULL, NULL, &t) <= 0) continue;
    int fd = accept(s, NULL, NULL);
    if (fd < 0) continue;
    while (kids && waitpid(-1, NULL, WNOHANG) > 0) kids--;
    if (kids >= MAX_KIDS) { close(fd); continue; }
    pid_t p = fork();
    if (p == 0) {
      struct timeval io = { 10, 0 };
      close(s);
      setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &io, sizeof(io));
      setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &io, sizeof(io));
      alarm(45);
      serve(fd);
      close(fd);
      _exit(0);
    }
    if (p > 0) kids++;
    close(fd);
  }
}
