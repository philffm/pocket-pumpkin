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
