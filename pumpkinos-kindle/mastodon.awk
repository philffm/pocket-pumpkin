# mastodon.awk: a Mastodon API answer (JSON, UTF-8) -> one line per post for the Palm app (Windows-1252):
#   id <TAB> acct <TAB> name <TAB> created (Unix time) <TAB> replies <TAB> boosts <TAB> favs <TAB> favourited (0/1)
#   <TAB> boosted (0/1) <TAB> boosted by (name, or empty) <TAB> text (\n for a new line)
# The first line is "#now <Unix time>". Run with LC_ALL=C; -v mode=home (a list of statuses) or mode=mentions
# (notifications: the mentions among them). Written for busybox awk and mawk: no gawk extensions.
BEGIN {
  for (i = 0; i < 256; i++) ord[sprintf("%c", i)] = i
  # Unicode -> Windows-1252 for 0x80..0x9F
  split("8364 0 8218 402 8222 8230 8224 8225 710 8240 352 8249 338 0 381 0 0 8216 8217 8220 8221 8226 8211 8212 732 8482 353 8250 339 0 382 376", w, " ")
  for (i = 1; i <= 32; i++) if (w[i] + 0) cp[w[i] + 0] = 127 + i
  RS = "\001"   # the whole answer at once
}
function hex(h,  i, v, c) { v = 0; h = tolower(h); for (i = 1; i <= length(h); i++) { c = index("0123456789abcdef", substr(h, i, 1)) - 1; v = v * 16 + c } return v }
function chr1252(u) {   # a code point as one Windows-1252 byte, "" if the Palm fonts have none
  if (u < 128) return sprintf("%c", u)
  if (u >= 160 && u < 256) return sprintf("%c", u)
  if (u in cp) return sprintf("%c", cp[u])
  if (u == 8203 || u == 65039 || u == 8205) return ""   # zero width, emoji variation, joiner
  return emoji(u)   # emoji.awk: a few letters for the usual ones, else nothing
}
function utf8(s,  out, i, n, c, u, k) {   # UTF-8 bytes -> Windows-1252
  out = ""; n = length(s)
  for (i = 1; i <= n; i++) {
    c = ord[substr(s, i, 1)]
    if (c < 128) { out = out sprintf("%c", c); continue }
    if (c >= 240) { u = c % 8; k = 3 } else if (c >= 224) { u = c % 16; k = 2 } else if (c >= 192) { u = c % 32; k = 1 } else continue
    while (k-- > 0 && i < n) { i++; u = u * 64 + ord[substr(s, i, 1)] % 64 }
    out = out chr1252(u)
  }
  return out
}
# ---- JSON: every scalar as val[path] (paths like .3.account.acct)
function ws() { while (pos <= len && index(" \t\r\n", substr(J, pos, 1))) pos++ }
function str(  out, c, q, u) {   # at the opening quote
  out = ""; pos++
  while (pos <= len) {
    q = substr(J, pos, 2048)
    if (match(q, /^[^"\\]+/)) { out = out substr(q, 1, RLENGTH); pos += RLENGTH; continue }
    c = substr(J, pos, 1)
    if (c == "\"") { pos++; return out }
    c = substr(J, pos + 1, 1); pos += 2
    if (c == "n") out = out "\n"; else if (c == "t") out = out " "; else if (c == "r") ;
    else if (c == "u") {
      u = hex(substr(J, pos, 4)); pos += 4
      if (u >= 55296 && u < 56320 && substr(J, pos, 2) == "\\u") { pos += 6; u = 0 }   # a surrogate pair: an emoji, dropped
      out = out (u ? sprintf("\\u%d;", u) : "")
    } else out = out c
  }
  return out
}
function value(path,  c, k, n, t) {
  ws(); c = substr(J, pos, 1)
  if (c == "{") {
    pos++; ws()
    if (substr(J, pos, 1) == "}") { pos++; return }
    while (pos <= len) {
      ws(); k = str(); ws(); pos++   # the colon
      value(path "." k); ws()
      c = substr(J, pos, 1); pos++
      if (c != ",") return
    }
  } else if (c == "[") {
    pos++; ws(); n = 0
    if (substr(J, pos, 1) == "]") { pos++; return }
    while (pos <= len) {
      value(path "." n++); ws()
      c = substr(J, pos, 1); pos++
      if (c != ",") return
    }
  } else if (c == "\"") {
    val[path] = str()
  } else {
    match(substr(J, pos, 64), /^[-0-9.eE+a-z]+/)
    val[path] = substr(J, pos, RLENGTH); pos += RLENGTH
  }
}
# ---- posts
function unescapes(s,  out, p, u) {   # \u<n>; from str() -> UTF-8 bytes, so all text goes through utf8() once
  out = ""
  while ((p = index(s, "\\u")) > 0) {
    out = out substr(s, 1, p - 1); s = substr(s, p + 2)
    u = int(s); s = substr(s, index(s, ";") + 1)
    if (u < 128) out = out sprintf("%c", u)
    else if (u < 2048) out = out sprintf("%c%c", 192 + int(u / 64), 128 + u % 64)
    else out = out sprintf("%c%c%c", 224 + int(u / 4096), 128 + int(u / 64) % 64, 128 + u % 64)
  }
  return out s
}
function clean(s) { s = utf8(unescapes(s)); gsub(/[\t\r]/, " ", s); return s }
function html(s) {   # post HTML -> text with \n for new lines
  gsub(/<br[^>]*>/, "\n", s); gsub(/<\/p><p>/, "\n\n", s); gsub(/<[^>]*>/, "", s)
  gsub(/&lt;/, "<", s); gsub(/&gt;/, ">", s); gsub(/&quot;/, "\"", s); gsub(/&#39;|&apos;/, "'", s); gsub(/&nbsp;/, " ", s); gsub(/&amp;/, "\\&", s)
  s = clean(s)
  gsub(/\n/, "\\n", s)
  return s
}
function days(y, m, d,  era, yoe, doy) {
  if (m <= 2) y--
  era = int(y / 400); yoe = y - era * 400
  doy = int((153 * (m > 2 ? m - 3 : m + 9) + 2) / 5) + d - 1
  return era * 146097 + yoe * 365 + int(yoe / 4) - int(yoe / 100) + doy - 719468
}
function epoch(t) {   # 2026-12-12T09:30:00.000Z
  return days(substr(t, 1, 4) + 0, substr(t, 6, 2) + 0, substr(t, 9, 2) + 0) * 86400 + substr(t, 12, 2) * 3600 + substr(t, 15, 2) * 60 + substr(t, 18, 2)
}
function name(b,  n) { n = clean(val[b ".account.display_name"]); return n != "" ? n : clean(val[b ".account.username"]) }
function post(b,  booster, o) {
  booster = ""
  if ((b ".reblog.id") in val) { booster = name(b); b = b ".reblog" }
  o = val[b ".id"] "\t" clean(val[b ".account.acct"]) "\t" name(b) "\t" epoch(val[b ".created_at"]) "\t" (val[b ".replies_count"] + 0) "\t" (val[b ".reblogs_count"] + 0)
  o = o "\t" (val[b ".favourites_count"] + 0) "\t" (val[b ".favourited"] == "true") "\t" (val[b ".reblogged"] == "true") "\t" booster
  if (val[b ".spoiler_text"] != "") o = o "\t" "CW: " clean(val[b ".spoiler_text"]) "\\n\\n" html(val[b ".content"])
  else o = o "\t" html(val[b ".content"])
  print o
}
{ J = $0; len = length(J); pos = 1; value("") }
END {
  print "#now " now
  for (i = 0; (("." i ".id") in val); i++) {
    if (mode == "mentions") { if (val["." i ".type"] == "mention" && (("." i ".status.id") in val)) post("." i ".status") }
    else post("." i)
  }
}
