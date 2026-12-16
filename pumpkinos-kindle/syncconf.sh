# syncconf.sh: where the account of the sync helpers is kept. Sourced by ncsync.sh and audio.sh (sh, not bash).
#
#   /mnt/us/sync.conf   the account (mode 600, outside the pumpkin folder so updates keep it):
#       SYNC_KIND=nextcloud          nextcloud, later also caldav or webdav
#       SYNC_URL=https://cloud.example.com
#       SYNC_USER=you
#       SYNC_PASS=app-password
#     other settings (NC_DEFAULT_CAL, NC_CALENDARS ...) keep their names.
#   /mnt/us/nextcloud.conf   what 0.82.2 and earlier wrote (NC_URL, NC_USER, NC_PASS). It is never changed or deleted
#     here: the first start with no sync.conf copies it to sync.conf (checked before it is put in place), and the
#     old name is still read when sync.conf is missing, so going back to an older version keeps working.
#
# Several accounts (0.83): /mnt/us/accounts/<id>.conf, one file each (mode 600), the same keys plus
#     SYNC_NAME="Fastmail"        what the list shows
#     SYNC_USES="calendar contacts"   what this account is used for: calendar contacts notes deck files readlater ...
#   Every use belongs to one account at a time. acc_for <use> prints the file of the account that has it.
#   The first start with only sync.conf (or nextcloud.conf) makes accounts/nextcloud.conf from it, with every
#   Nextcloud use switched on; the old file stays where it is. With ACC_DIR set by run.sh (encrypted data, a copy in
#   memory) that folder is used as it is.
#
# sync_conf          prints the file to read: $SYNC_CONF or $NC_CONF when run.sh sets one (the encrypted copy in memory),
#                    otherwise sync.conf (made from nextcloud.conf first, when only that exists)
# sync_map           after ". $file": SYNC_URL/USER/PASS become NC_URL/USER/PASS, which the helpers use inside
SYNC_NEW=${SYNC_NEW:-/mnt/us/sync.conf}
SYNC_OLD=${SYNC_OLD:-/mnt/us/nextcloud.conf}

sync_migrate() {
  [ -f "$SYNC_NEW" ] && return 0
  [ -f "$SYNC_OLD" ] || return 0
  _t="$SYNC_NEW.new.$$"
  ( umask 077
    if grep -q '^SYNC_URL=' "$SYNC_OLD"; then cat "$SYNC_OLD"   # an encrypted copy brought back under the old name
    else { echo "SYNC_KIND=nextcloud"; sed -e 's/^NC_URL=/SYNC_URL=/' -e 's/^NC_USER=/SYNC_USER=/' -e 's/^NC_PASS=/SYNC_PASS=/' "$SYNC_OLD"; }
    fi > "$_t" ) 2>/dev/null || { rm -f "$_t"; return 1; }
  # only a copy that gives the same account is put in place
  _a=$( NC_URL= NC_USER= NC_PASS= SYNC_URL= SYNC_USER= SYNC_PASS=; . "$SYNC_OLD" 2>/dev/null; echo "${SYNC_URL:-$NC_URL}|${SYNC_USER:-$NC_USER}|${SYNC_PASS:-$NC_PASS}" )
  _b=$( NC_URL= NC_USER= NC_PASS= SYNC_URL= SYNC_USER= SYNC_PASS=; . "$_t" 2>/dev/null; echo "$SYNC_URL|$SYNC_USER|$SYNC_PASS" )
  if [ "$_a" != "||" ] && [ "$_a" = "$_b" ]; then chmod 600 "$_t" 2>/dev/null; mv "$_t" "$SYNC_NEW"; else rm -f "$_t"; return 1; fi
}

ACC_DIR=${ACC_DIR:-/mnt/us/accounts}
ACC_FIRST_USES="calendar contacts notes deck files"

acc_migrate() {
  [ -d "$ACC_DIR" ] && return 0
  _src=""
  if [ -f "$SYNC_NEW" ]; then _src=$SYNC_NEW; elif [ -f "$SYNC_OLD" ]; then sync_migrate; [ -f "$SYNC_NEW" ] && _src=$SYNC_NEW; fi
  [ -n "$_src" ] || return 0
  _d="$ACC_DIR.new.$$"; _f="$_d/nextcloud.conf"
  ( umask 077; mkdir "$_d" && { cat "$_src"; echo; echo "SYNC_NAME=Nextcloud"; echo "SYNC_USES=\"$ACC_FIRST_USES\""; } > "$_f" ) 2>/dev/null || { rm -rf "$_d"; return 1; }
  _a=$( SYNC_URL= SYNC_USER= SYNC_PASS=; . "$_src" 2>/dev/null; echo "$SYNC_URL|$SYNC_USER|$SYNC_PASS" )
  _b=$( SYNC_URL= SYNC_USER= SYNC_PASS= SYNC_USES=; . "$_f" 2>/dev/null; echo "$SYNC_URL|$SYNC_USER|$SYNC_PASS|$SYNC_USES" )
  if [ "$_a" != "||" ] && [ "$_b" = "$_a|$ACC_FIRST_USES" ]; then chmod 700 "$_d"; chmod 600 "$_f"; mv "$_d" "$ACC_DIR"; else rm -rf "$_d"; return 1; fi
}

# acc_for <use>: the file of the account used for it, nothing when none is. Without an accounts folder (the single
# file of 0.82.4 and earlier) that file is the account for every use.
acc_for() {
  if [ -z "${SYNC_CONF:-}" ] && [ -z "${NC_CONF:-}" ]; then acc_migrate; fi
  if [ -d "$ACC_DIR" ]; then
    for _f in "$ACC_DIR"/*.conf; do
      [ -f "$_f" ] || continue
      _u=$( SYNC_USES=; . "$_f" 2>/dev/null; echo " $SYNC_USES " )
      case $_u in *" $1 "*) echo "$_f"; return 0;; esac
    done
    return 1
  fi
  _p=$(sync_conf); [ -f "$_p" ] && echo "$_p"
}

sync_conf() {
  if [ -n "${SYNC_CONF:-}" ]; then echo "$SYNC_CONF"; return; fi
  if [ -n "${NC_CONF:-}" ]; then echo "$NC_CONF"; return; fi
  sync_migrate
  if [ ! -f "$SYNC_NEW" ] && [ -f "$SYNC_OLD" ]; then echo "$SYNC_OLD"; else echo "$SYNC_NEW"; fi   # nothing yet: the new name
}

sync_map() {
  [ -n "${SYNC_URL:-}" ] && NC_URL=$SYNC_URL
  [ -n "${SYNC_USER:-}" ] && NC_USER=$SYNC_USER
  [ -n "${SYNC_PASS:-}" ] && NC_PASS=$SYNC_PASS
  return 0
}

# ---- writing accounts (the Accounts app's helper, and the Nextcloud sign-in)
acc_q() { printf "'%s'" "$(printf '%s' "$1" | sed "s/'/'\\\\''/g")"; }   # a value safe for ". file"
acc_id() { printf '%s' "$1" | LC_ALL=C tr 'A-Z' 'a-z' | LC_ALL=C tr -c 'a-z0-9_-' '-' | sed 's/^-*//; s/-*$//' | cut -c1-30; }

# acc_save <id> <name> <kind> <url> <user> <pass> "<uses>" [more lines of KEY=value, already quoted]
# Written to a new file, then renamed (mode 600). A use belongs to one account: it is taken away from the others.
acc_save() {
  _id=$(acc_id "$1"); [ -n "$_id" ] || return 1
  mkdir -p "$ACC_DIR" && chmod 700 "$ACC_DIR" 2>/dev/null
  _t="$ACC_DIR/.$_id.new.$$"; _n=$2; _k=$3; _l=$4; _u=$5; _p=$6; _uses=$7; shift 7
  ( umask 077
    { echo "SYNC_NAME=$(acc_q "$_n")"; echo "SYNC_KIND=$(acc_q "$_k")"; echo "SYNC_URL=$(acc_q "$_l")"
      echo "SYNC_USER=$(acc_q "$_u")"; echo "SYNC_PASS=$(acc_q "$_p")"; echo "SYNC_USES=$(acc_q "$_uses")"
      for _x in "$@"; do echo "$_x"; done; } > "$_t" ) || { rm -f "$_t"; return 1; }
  mv "$_t" "$ACC_DIR/$_id.conf" || { rm -f "$_t"; return 1; }
  for _f in "$ACC_DIR"/*.conf; do   # the uses that moved here leave the others
    [ -f "$_f" ] && [ "$_f" != "$ACC_DIR/$_id.conf" ] || continue
    _old=$( SYNC_USES=; . "$_f" 2>/dev/null; echo "$SYNC_USES" ); _new=""
    for _w in $_old; do case " $_uses " in *" $_w "*) ;; *) _new="$_new $_w";; esac; done
    _new=${_new# }
    [ "$_new" = "$_old" ] || acc_set_uses_file "$_f" "$_new"
  done
}
acc_set_uses_file() {   # <file> "<uses>": only the SYNC_USES line changes
  _t="$1.new.$$"
  ( umask 077; grep -v '^SYNC_USES=' "$1" > "$_t"; echo "SYNC_USES=$(acc_q "$2")" >> "$_t" ) && mv "$_t" "$1"
}
acc_remove() { _id=$(acc_id "$1"); [ -n "$_id" ] && [ -f "$ACC_DIR/$_id.conf" ] && rm -f "$ACC_DIR/$_id.conf"; }
acc_list() {   # id|name|kind|uses, one account a line
  for _f in "$ACC_DIR"/*.conf; do
    [ -f "$_f" ] || continue
    ( SYNC_NAME= SYNC_KIND= SYNC_USES=; . "$_f" 2>/dev/null; echo "$(basename "$_f" .conf)|$SYNC_NAME|$SYNC_KIND|$SYNC_USES" )
  done
}

acc_set_uses() {   # <id> "<uses>": these uses belong to this account, and leave the others
  _id=$(acc_id "$1"); [ -f "$ACC_DIR/$_id.conf" ] || return 1
  acc_set_uses_file "$ACC_DIR/$_id.conf" "$2" || return 1
  for _f in "$ACC_DIR"/*.conf; do
    [ -f "$_f" ] && [ "$_f" != "$ACC_DIR/$_id.conf" ] || continue
    _old=$( SYNC_USES=; . "$_f" 2>/dev/null; echo "$SYNC_USES" ); _new=""
    for _w in $_old; do case " $2 " in *" $_w "*) ;; *) _new="$_new $_w";; esac; done
    _new=${_new# }
    [ "$_new" = "$_old" ] || acc_set_uses_file "$_f" "$_new"
  done
}
