# bluesky.awk: a Bluesky (AT Protocol) answer (JSON, UTF-8) -> one line per post for the Palm app, in the same form as
# mastodon.awk (Windows-1252):
#   id <TAB> handle <TAB> name <TAB> created <TAB> replies <TAB> reposts <TAB> likes <TAB> liked (0/1) <TAB> reposted (0/1)
#   <TAB> reposted by (name, or empty) <TAB> text (\n for a new line)
# The id is the post's record key. What the helper needs to answer, like or repost it goes to the file named by -v ids=:
#   id <TAB> uri <TAB> cid <TAB> root uri <TAB> root cid <TAB> my like <TAB> my repost
# The JSON reader is mastodon.awk's. Run with LC_ALL=C and -v mode=home or mentions, -f emoji.awk before this file.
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
function days(y, m, d,  era, yoe, doy) {
  if (m <= 2) y--
  era = int(y / 400); yoe = y - era * 400
  doy = int((153 * (m > 2 ? m - 3 : m + 9) + 2) / 5) + d - 1
  return era * 146097 + yoe * 365 + int(yoe / 4) - int(yoe / 100) + doy - 719468
}
function epoch(t) {   # 2026-12-12T09:30:00.000Z
  return days(substr(t, 1, 4) + 0, substr(t, 6, 2) + 0, substr(t, 9, 2) + 0) * 86400 + substr(t, 12, 2) * 3600 + substr(t, 15, 2) * 60 + substr(t, 18, 2)
}
function text(s) { s = clean(s); gsub(/\n/, "\\n", s); return s }
function who(b,  n) { n = clean(val[b ".author.displayName"]); gsub(/\n/, " ", n); return n != "" ? n : clean(val[b ".author.handle"]) }
function extra(b,  t) {   # what else a post carries, in words: the Palm shows no pictures here
  t = val[b ".record.embed.$type"]
  if (t ~ /images/) return "\\n[picture]"
  if (t ~ /video/) return "\\n[video]"
  if (t ~ /external/) return "\\n[link] " text(val[b ".record.embed.external.title"])
  if (t ~ /record/) return "\\n[quoted post]"
  return ""
}
function post(b, booster,  id, n, parts, ru, rc, o) {
  n = split(val[b ".uri"], parts, "/"); id = parts[n]
  if (id == "") return
  ru = val[b ".record.reply.root.uri"]; rc = val[b ".record.reply.root.cid"]
  if (ru == "") { ru = val[b ".uri"]; rc = val[b ".cid"] }
  if (ids != "") print id "\t" val[b ".uri"] "\t" val[b ".cid"] "\t" ru "\t" rc "\t" val[b ".viewer.like"] "\t" val[b ".viewer.repost"] > ids
  o = id "\t" clean(val[b ".author.handle"]) "\t" who(b) "\t" epoch(val[b ".record.createdAt"]) "\t" (val[b ".replyCount"] + 0) "\t" (val[b ".repostCount"] + 0)
  o = o "\t" (val[b ".likeCount"] + 0) "\t" (val[b ".viewer.like"] != "") "\t" (val[b ".viewer.repost"] != "") "\t" booster
  print o "\t" text(val[b ".record.text"]) extra(b)
}
{ J = $0; len = length(J); pos = 1; value("") }
END {
  print "#now " now
  if (mode == "mentions") {
    for (i = 0; ((".notifications." i ".uri") in val); i++) {
      r = val[".notifications." i ".reason"]
      if (r == "mention" || r == "reply" || r == "quote") post(".notifications." i, "")
    }
  } else {
    for (i = 0; ((".feed." i ".post.uri") in val); i++) {
      b = ".feed." i
      post(b ".post", val[b ".reason.$type"] ~ /reasonRepost/ ? clean(val[b ".reason.by.displayName"] != "" ? val[b ".reason.by.displayName"] : val[b ".reason.by.handle"]) : "")
    }
  }
}
