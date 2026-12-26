#!/bin/sh
# mail.sh: network side of the Mail app (IMAP and SMTP through curl). Started by run.sh. The account is an account of the
# Accounts app (accounts/mail.conf, mode 600, encrypted with the rest when the device is: see syncconf.sh); older versions kept it in
# /mnt/us/mail.conf and mail.netrc, which the first start takes over. Palm OS never sees the password, and it is never on a
# command line: a netrc file made from the account (accounts/.mail.netrc) is what curl reads (--netrc-file).
# The app writes lines to PALM/Mail/request:
#   setup              read PALM/Mail/setup.txt (address, password, IMAP server[:port], SMTP server[:port], "ssl" or "none"), keep it, sign in once
#   check [<box>]      the newest 40 messages of a folder into PALM/Mail/index (uid|flag|name|address|date|subject|id|in-reply-to), flag column: N unread or -, then F flagged or -
#   folders            PALM/Mail/boxes: the folders of the account, one per line: name|flags (the server's, e.g. \Archive \All \Trash)
#   open <box> <uid>   the message as flat text into PALM/Mail/msg (Windows-1252), marks it read
#   read|unread <box> <uid>        flag it
#   star|unstar <box> <uid>        the follow-up flag (\Flagged); in index the second letter of the flag column is F when it is set
#   trash|archive <box> <uid>[,<uid>...]   move it (a list of UIDs goes in one request) to the Trash or the archive folder (the one in PALM/Mail/archive, else the server's \Archive or \All (Gmail: All Mail), else Archive)
#   send               PALM/Mail/send.txt ("To:", "Subject:", "In-Reply-To:", blank line, text) goes out; a copy is kept in Sent
#   signout            forget the account
#   rsvp <uid> <yes|no|maybe> <box>   answer the invitation in the message (a mail with an iCalendar REPLY goes to the organizer); the result is one line
#                      in PALM/Mail/rsvpres: "<uid> <answer> ok" or "<uid> <answer> error <why>"
#   book <uid> <n> <box>   the n-th EPUB of the message into the books folder (BOOK_DIR, else /mnt/us/documents), where Reader finds it;
#                      the answer is one line in PALM/Mail/bookres: "<uid> <n> ok <name>" or "<uid> <n> error <why>"
# and reads PALM/Mail/status: "ok <address>", "setup", "busy ...", "error ...".
PAUSE_LOCKED=1   # nobody asks this helper anything while the screen is locked
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }   # a wait that starts no program (see pause.sh)
cd "$(dirname "$0")"
. ./syncconf.sh
D=${MAIL_DIR:-./vfs/app_card/PALM/Mail}
CONF=
NETRC=${MAIL_NETRC:-$ACC_DIR/.mail.netrc}
OLDCONF=/mnt/us/mail.conf; OLDNETRC=/mnt/us/mail.netrc
log() { echo "$(date '+%Y-%m-%d %H:%M:%S') $*" >> ./mail.log; }   # never a password, never a message
status() { echo "$*" > "$D/status.tmp"; mv "$D/status.tmp" "$D/status"; }
# the app asks for UTF-8 text (it has the Unicode plugin) with the file PALM/Mail/utf8; texts kept in the other form are dropped
u8() { m=0; [ -f "$D/utf8" ] && m=1; [ "$(cat "$D/.mode" 2>/dev/null)" = "h$m" ] || { rm -rf "$D/msg"; echo "h$m" > "$D/.mode"; }; echo $m; }
# the account of the Mail app: MAIL_CONF (a test) or accounts/<id>.conf with the use "mail"; the first time the old files are taken over
resolve() {
  if [ -n "${MAIL_CONF:-}" ]; then CONF=$MAIL_CONF; return; fi
  acc_migrate
  CONF=$(acc_find mail) || {
    pw=; [ -f "$OLDNETRC" ] && pw=$(sed -n 's/^.* password \(.*\)$/\1/p' "$OLDNETRC" | head -n 1)
    acc_take mail "$OLDCONF" mail Mail "MAIL_PASS=$(acc_q "$pw")"
    CONF=$(acc_find mail) || CONF=
  }
}
# the netrc curl reads, made from the account (MAIL_PASS); next to the account, so it is encrypted with it
mk_netrc() {
  [ -z "${MAIL_CONF:-}" ] && [ -n "$MAIL_PASS" ] && [ -n "$MAIL_USER" ] || return 0
  ( umask 077
    { echo "machine $(host "$MAIL_IMAP") login $MAIL_USER password $MAIL_PASS"
      [ "$(host "$MAIL_IMAP")" = "$(host "$MAIL_SMTP")" ] || echo "machine $(host "$MAIL_SMTP") login $MAIL_USER password $MAIL_PASS"; } > "$NETRC.tmp" && mv "$NETRC.tmp" "$NETRC" )
}
load() {
  MAIL_USER=; MAIL_PASS=; MAIL_IMAP=; MAIL_SMTP=; MAIL_TLS=ssl; MAIL_NAME=
  resolve; [ -n "$CONF" ] && [ -f "$CONF" ] && . "$CONF"
  if [ -z "$CONF" ] && [ -z "${MAIL_CONF:-}" ]; then rm -f "$NETRC"; else mk_netrc; fi
}
host() { echo "$1" | sed 's/:.*//'; }
imap_url() { case $MAIL_TLS in none) echo "imap://$MAIL_IMAP";; *) echo "imaps://$MAIL_IMAP";; esac; }
smtp_url() { case $MAIL_TLS in none) echo "smtp://$MAIL_SMTP";; *) case $MAIL_SMTP in *:587) echo "smtp://$MAIL_SMTP";; *:*) echo "smtps://$MAIL_SMTP";; *) echo "smtps://$MAIL_SMTP:465";; esac;; esac; }
cu() { curl -sS -m 60 --netrc-file "$NETRC" "$@" 2>>./mail.log; }
box_ok() { case $1 in *[!A-Za-z0-9._\ -]*|"") return 1;; esac; return 0; }   # a folder name from the app: letters, digits, . _ - and space only
dest_ok() { case $1 in *[!A-Za-z0-9._\ /\[\]-]*|"") return 1;; esac; return 0; }   # a folder name from the server or the chosen archive: also / [ ]
set_ok() { case $1 in *[!0-9,]*|""|,*|*,,*|*,) return 1;; esac; return 0; }   # one UID or a list 3,5,9 (one request for all of them)
uid_ok() { case $1 in *[!0-9]*|"") return 1;; esac; return 0; }

save() {  # save ADDRESS PASSWORD IMAP SMTP TLS
  umask 077
  if [ -n "${MAIL_CONF:-}" ]; then   # a test: the settings and the netrc as before
    { echo "MAIL_USER='$1'"; echo "MAIL_IMAP='$3'"; echo "MAIL_SMTP='$4'"; echo "MAIL_TLS='$5'"; echo "MAIL_NAME='${6:-}'"; } > "$CONF.tmp" && mv "$CONF.tmp" "$CONF"
    { echo "machine $(host "$3") login $1 password $2"; [ "$(host "$3")" = "$(host "$4")" ] || echo "machine $(host "$4") login $1 password $2"; } > "$NETRC.tmp" && mv "$NETRC.tmp" "$NETRC"
    chmod 600 "$CONF" "$NETRC"
  else
    svc_put "" mail mail Mail "MAIL_USER=$(acc_q "$1")" "MAIL_PASS=$(acc_q "$2")" "MAIL_IMAP=$(acc_q "$3")" "MAIL_SMTP=$(acc_q "$4")" "MAIL_TLS=$(acc_q "$5")" "MAIL_NAME=$(acc_q "${6:-}")"
  fi
}

setup() {
  [ -s "$D/setup.txt" ] || { status "error: nothing to set up"; return; }
  addr=$(sed -n 1p "$D/setup.txt" | tr -d '\r'); pw=$(sed -n 2p "$D/setup.txt" | tr -d '\r'); imap=$(sed -n 3p "$D/setup.txt" | tr -d '\r')
  smtp=$(sed -n 4p "$D/setup.txt" | tr -d '\r'); tls=$(sed -n 5p "$D/setup.txt" | tr -d '\r'); rm -f "$D/setup.txt"   # the password is out of the app's folder at once
  case $addr$imap$smtp in *[!A-Za-z0-9@.:_+-]*|"") status "error: the address or a server has a letter I can't use"; return;; esac
  case $pw in *" "*|"") status "error: the password is empty or has a space"; return;; esac
  [ "$tls" = none ] || tls=ssl
  status "busy signing in"
  save "$addr" "$pw" "$imap" "$smtp" "$tls" ""
  load
  if cu "$(imap_url)/" > "$D/boxes.raw"; then
    sed -n 's/^\* LIST (\([^)]*\)) "[^"]*" "\{0,1\}\([^"]*\)"\{0,1\}.*/\2|\1/p' "$D/boxes.raw" | tr -d '\r' > "$D/boxes"; rm -f "$D/boxes.raw"
    status "ok $MAIL_USER"
  else
    svc_del "${MAIL_CONF:-}" mail; rm -f "$NETRC" "$D/boxes.raw"; status "error: $imap didn't take the address and password"
  fi
}

folders() { cu "$(imap_url)/" | sed -n 's/^\* LIST (\([^)]*\)) "[^"]*" "\{0,1\}\([^"]*\)"\{0,1\}.*/\2|\1/p' | tr -d '\r' > "$D/boxes.tmp" && mv "$D/boxes.tmp" "$D/boxes"; }

check() {  # check BOX
  box=${1:-INBOX}; box_ok "$box" || return
  H="$D/hdr/$(echo "$box" | tr ' ' _)"; mkdir -p "$H"
  status "busy checking $box"
  all=$(cu -X "UID SEARCH ALL" "$(imap_url)/$(echo "$box" | sed 's/ /%20/g')" | sed -n 's/^\* SEARCH *//p' | tr -d '\r')
  [ -n "$all" ] || { : > "$D/index.tmp"; mv "$D/index.tmp" "$D/index"; echo "$box" > "$D/index.box"; status "ok $MAIL_USER"; return; }
  uids=$(echo $all | tr ' ' '\n' | sort -n | tail -n 40)
  unseen=$(cu -X "UID SEARCH UNSEEN" "$(imap_url)/$(echo "$box" | sed 's/ /%20/g')" | sed -n 's/^\* SEARCH *//p' | tr -d '\r')
  flagged=$(cu -X "UID SEARCH FLAGGED" "$(imap_url)/$(echo "$box" | sed 's/ /%20/g')" | sed -n 's/^\* SEARCH *//p' | tr -d '\r')
  want=
  for u in $uids; do [ -s "$H/$u.hdr" ] || want="${want:+$want,}$u"; done
  if [ -n "$want" ]; then   # one connection for all the headers that are new
    cu "$(imap_url)/$(echo "$box" | sed 's/ /%20/g');UID={$want};SECTION=HEADER.FIELDS%20(FROM%20SUBJECT%20DATE%20MESSAGE-ID%20IN-REPLY-TO)" -o "$H/#1.hdr" >/dev/null \
      || { log "headers of $box failed"; status "error: couldn't load the headers"; return; }
  fi
  files=; for u in $uids; do files="$files $H/$u.hdr"; done
  MAIL_UTF8=$(u8) lua ./mail.lua hdr $files 2>>./mail.log | sort -t'|' -k4,4r | awk -F'|' -v un=" $unseen " -v fl=" $flagged " 'BEGIN{OFS="|"} { f = (index(un, " " $1 " ") ? "N" : "-") (index(fl, " " $1 " ") ? "F" : "-"); print $1, f, $2, $3, $4, $5, $6, $7 }' > "$D/index.tmp"
  mv "$D/index.tmp" "$D/index"; echo "$box" > "$D/index.box"
  # headers of messages that fell out of the newest 40 are dropped
  for f in "$H"/*.hdr; do u=$(basename "$f" .hdr); echo " $uids " | tr '\n' ' ' | grep -q " $u " || rm -f "$f"; done
  status "ok $MAIL_USER"
}

openmsg() {  # openmsg BOX UID
  box_ok "$1" && uid_ok "$2" || return
  b=$(echo "$1" | sed 's/ /%20/g'); status "busy opening"
  cu "$(imap_url)/$b;UID=$2" -o "$D/.eml" || { status "error: couldn't load the message"; return; }
  mkdir -p "$D/msg"; rm -f "$D/msg/$2.html" "$D/msg/$2.html.tmp"
  # the page first: the app takes the plain text's arrival as "the message is here"
  MAIL_UTF8=$(u8) lua ./mail.lua body "$D/.eml" "$D/msg/$2.html.tmp" > "$D/msg/$2.tmp" 2>>./mail.log && {
    [ -s "$D/msg/$2.html.tmp" ] && mv "$D/msg/$2.html.tmp" "$D/msg/$2.html"; mv "$D/msg/$2.tmp" "$D/msg/$2"; }
  rm -f "$D/.eml"; cu -X "UID STORE $2 +FLAGS (\\Seen)" "$(imap_url)/$b" >/dev/null
  status "ok $MAIL_USER"
}

rsvpres() { echo "$*" > "$D/rsvpres.tmp"; mv "$D/rsvpres.tmp" "$D/rsvpres"; }
rsvp() {  # rsvp BOX UID yes|no|maybe: the answer to an invitation goes to the organizer (the message is loaded again for its event)
  box_ok "$1" && uid_ok "$2" || return
  case $3 in yes|no|maybe) ;; *) return;; esac
  b=$(echo "$1" | sed 's/ /%20/g'); rsvpres "$2 $3 busy"
  cu "$(imap_url)/$b;UID=$2" -o "$D/.rsvp.eml" || { rm -f "$D/.rsvp.eml"; rsvpres "$2 $3 error the message did not load"; return; }
  MAIL_UTF8=$(u8) lua ./mail.lua rsvp "$D/.rsvp.eml" "$MAIL_USER" "$MAIL_NAME" "$3" > "$D/.rsvp.out" 2>>./mail.log; rc=$?; rm -f "$D/.rsvp.eml"
  rcpt=$(sed -n 's/^To: *//p' "$D/.rsvp.out" | head -1 | tr -d '\r' | sed -n 's/.*<\([^>]*\)>.*/\1/p')
  if [ $rc -ne 0 ] || [ -z "$rcpt" ]; then rm -f "$D/.rsvp.out"; rsvpres "$2 $3 error this invitation can't be answered"; return; fi
  case $MAIL_TLS in none) tlsflag=;; *) tlsflag="--ssl-reqd";; esac
  if cu $tlsflag --mail-from "$MAIL_USER" --mail-rcpt "$rcpt" -T "$D/.rsvp.out" "$(smtp_url)"; then rsvpres "$2 $3 ok"; log "rsvp sent"
  else rsvpres "$2 $3 error it didn't go out, try again"; fi
  rm -f "$D/.rsvp.out"
}
bookres() { echo "$*" > "$D/bookres.tmp"; mv "$D/bookres.tmp" "$D/bookres"; }
savebook() {  # savebook BOX UID N: an EPUB of the message into the books folder (the message is loaded again, only the one book is kept)
  box_ok "$1" && uid_ok "$2" || return
  case $3 in [1-3]) ;; *) return;; esac
  dir=${BOOK_DIR:-/mnt/us/documents}; mkdir -p "$dir" 2>/dev/null
  b=$(echo "$1" | sed 's/ /%20/g'); bookres "$2 $3 busy"
  cu "$(imap_url)/$b;UID=$2" -o "$D/.book.eml" || { rm -f "$D/.book.eml"; bookres "$2 $3 error the message did not load"; return; }
  r=$(lua ./mail.lua savebook "$D/.book.eml" "$3" "$dir" 2>>./mail.log | tail -n 1); rm -f "$D/.book.eml"
  case $r in
    ok\|*) bookres "$2 $3 ok ${r#ok|}"; log "book saved";;   # the name of a book is not logged
    error\|*) bookres "$2 $3 error ${r#error|}";;
    *) bookres "$2 $3 error no answer from the helper";;
  esac
}

flag() {  # flag read|unread BOX UID
  box_ok "$2" && uid_ok "$3" || return
  case $1 in read) op="+FLAGS";; *) op="-FLAGS";; esac
  cu -X "UID STORE $3 $op (\\Seen)" "$(imap_url)/$(echo "$2" | sed 's/ /%20/g')" >/dev/null
}

star() {  # star|unstar BOX UID: the follow-up flag (Flagged: the star in Thunderbird and Gmail, the flag in Outlook and Apple Mail)
  box_ok "$2" && uid_ok "$3" || return
  case $1 in star) op="+FLAGS";; *) op="-FLAGS";; esac
  cu -X "UID STORE $3 $op (\\Flagged)" "$(imap_url)/$(echo "$2" | sed 's/ /%20/g')" >/dev/null
}

special() {  # special NAME-OF-FLAG...: the first folder the server marks with one of the flags (\Archive, \All, \Trash), else empty
  [ -s "$D/boxes" ] || folders
  for fl in "$@"; do r=$(grep -i "|.*\\\\$fl\( \|\$\)" "$D/boxes" | head -1 | cut -d'|' -f1); [ -n "$r" ] && { echo "$r"; return; }; done
}

move() {  # move trash|archive BOX UID[,UID...]
  box_ok "$2" && set_ok "$3" || return
  case $1 in
    trash) to=$(special Trash); [ -n "$to" ] || to=Trash;;
    *) to=$(head -n1 "$D/archive" 2>/dev/null | tr -d '\r'); [ -n "$to" ] || to=$(special Archive All); [ -n "$to" ] || to=Archive;;   # PALM/Mail/archive: the folder you chose
  esac
  dest_ok "$to" || { log "no folder to move to: $to"; return; }
  b=$(echo "$2" | sed 's/ /%20/g')
  cu -X "UID MOVE $3 \"$to\"" "$(imap_url)/$b" >/dev/null || { cu -X "UID COPY $3 \"$to\"" "$(imap_url)/$b" >/dev/null && cu -X "UID STORE $3 +FLAGS (\\Deleted)" "$(imap_url)/$b" >/dev/null && cu -X "EXPUNGE" "$(imap_url)/$b" >/dev/null; }
}

send() {
  [ -s "$D/send.txt" ] || return
  status "busy sending"
  MAIL_UTF8=$(u8) lua ./mail.lua build "$MAIL_USER" "$MAIL_NAME" < "$D/send.txt" > "$D/.out.eml" 2>>./mail.log
  rcpt=$(sed -n 's/^To: *//p' "$D/.out.eml" | head -1 | tr -d '\r' | tr ',;' '\n\n' | sed -n 's/.*<\([^>]*\)>.*/\1/p; t; s/^ *\([^ ]*@[^ ]*\) *$/\1/p')
  [ -n "$rcpt" ] || { status "error: who is it to? (To: needs an address)"; rm -f "$D/.out.eml"; return; }
  args=; for r in $rcpt; do args="$args --mail-rcpt $r"; done
  case $MAIL_TLS in none) tlsflag=;; *) tlsflag="--ssl-reqd";; esac
  if cu $tlsflag --mail-from "$MAIL_USER" $args -T "$D/.out.eml" "$(smtp_url)"; then
    rm -f "$D/send.txt"
    cu -T "$D/.out.eml" "$(imap_url)/Sent" >/dev/null || log "copy to Sent failed"
    status "ok $MAIL_USER"
  else
    log "send failed"; status "error: it didn't go out (it's kept, try again)"   # send.txt stays: the outbox
  fi
  rm -f "$D/.out.eml"
}

mkdir -p "$D"
load
if [ -f "$NETRC" ] && [ -n "$MAIL_USER" ]; then status "ok $MAIL_USER"; else status "setup"; fi
log "mail started"
while :; do
  if [ -f "$D/request" ]; then
    reqs=$(cat "$D/request"); rm -f "$D/request"
    echo "$reqs" | while read -r cmd a1 a2; do
      load
      case $cmd in
        setup) setup;;
        signout) svc_del "${MAIL_CONF:-}" mail; rm -f "$NETRC" "$D/index" "$D/index.box" "$D/boxes" "$D/send.txt"; rm -rf "$D/hdr" "$D/msg"; status "setup";;
        check) [ -f "$NETRC" ] && check "$(echo "$a1 $a2" | sed 's/ *$//')";;
        folders) [ -f "$NETRC" ] && folders;;
        open) [ -f "$NETRC" ] && openmsg "$a1" "$a2";;
        rsvp) [ -f "$NETRC" ] && rsvp "$(echo "${a2#* }" | tr -d '\r')" "$a1" "${a2%% *}";;   # rsvp <uid> <yes|no|maybe> <box>
        book) [ -f "$NETRC" ] && savebook "$(echo "${a2#* }" | tr -d '\r')" "$a1" "${a2%% *}";;   # book <uid> <n> <box>
        read|unread) [ -f "$NETRC" ] && flag "$cmd" "$a1" "$a2";;
        star|unstar) [ -f "$NETRC" ] && star "$cmd" "$a1" "$a2";;
        trash|archive) [ -f "$NETRC" ] && move "$cmd" "$a1" "$a2";;
        send) [ -f "$NETRC" ] && send;;
      esac
    done
  fi
  pause 2
done
