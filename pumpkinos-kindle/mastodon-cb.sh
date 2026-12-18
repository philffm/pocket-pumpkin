#!/bin/sh
# mastodon-cb.sh: answers ONE request on the sign-in port (nc -e runs it with the connection on stdin and stdout).
# The phone's browser arrives here after "Authorize" with ?code=...&state=...; a code with our state is left in
# $MASTO_CODE for mastodon.sh. Anything else gets "not found" and changes nothing.
read -r method path rest
while read -r line; do line=$(printf '%s' "$line" | tr -d '\r'); [ -z "$line" ] && break; done
page() { printf 'HTTP/1.0 %s\r\nContent-Type: text/html; charset=utf-8\r\nConnection: close\r\n\r\n<!DOCTYPE html><meta name="viewport" content="width=device-width"><body style="font:20px sans-serif;margin:40px">%s' "$1" "$2"; }
q() { printf '%s' "$path" | sed -n "s/.*[?&]$1=\\([A-Za-z0-9_-]*\\).*/\\1/p"; }
case "$method $path" in
  "GET /mastodon?"*)
    code=$(q code); state=$(q state)
    if [ -n "$code" ] && [ -n "$state" ] && [ "$state" = "$MASTO_STATE" ]; then
      echo "$code" > "$MASTO_CODE"
      page "200 OK" "<h2>Done</h2><p>Your Kindle has the sign-in. You can close this page.</p>"
      exit 0
    fi ;;
esac
page "404 Not Found" "<p>Nothing here.</p>"
