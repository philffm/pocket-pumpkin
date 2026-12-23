# tlsget.sh: the one way to download code, and the lists that decide which code runs: the software update
# (latest.txt and the package), Shelf's lists and apps, ffmpeg and baresip. Sourced by shelf.sh, audio.sh, phone.sh.
# Always with the certificate check, never curl -k: the SHA-256 that checks a download comes from the same server,
# so on a hostile Wi-Fi a forged certificate must stop the download, not switch the check off.
#   vget URL OUT [curl args]   curl's own exit code; OUT is whole only when it is 0. Errors go to stderr.
#   tls_bad CODE               true when CODE is curl's code for a certificate or TLS failure
# The certificates: pumpkin/etc/cacert.pem when the package brings one, then the Kindle's own bundles, then curl's
# built-in list. The next one is tried only when curl could not verify the server (60) or not read the file (77),
# so every try is checked. PUMPKIN_CAFILE (a list) replaces the files.
TLS_CAFILES=${PUMPKIN_CAFILE:-"${PUMPKIN_HOME:-.}/etc/cacert.pem /etc/ssl/certs/ca-certificates.crt /etc/pki/tls/certs/ca-bundle.crt /etc/ssl/cert.pem"}
vget() {
  vget_u=$1; vget_o=$2; shift 2; vget_r=77
  for vget_ca in $TLS_CAFILES -; do
    if [ "$vget_ca" = - ]; then curl -fsS "$@" -o "$vget_o" "$vget_u"; vget_r=$?
    elif [ -s "$vget_ca" ]; then curl -fsS --cacert "$vget_ca" "$@" -o "$vget_o" "$vget_u"; vget_r=$?
    else continue; fi
    case $vget_r in 60|77) ;; *) return $vget_r;; esac
  done
  return $vget_r
}
tls_bad() { case $1 in 35|51|53|54|58|59|60|64|66|77|80|82|83|90|91) return 0;; esac; return 1; }
