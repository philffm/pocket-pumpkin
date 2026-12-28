#!/bin/sh
# audio.sh's Nextcloud folder listing and index, with a stand-in curl. Run as: sh tools/audio_index_test.sh
T=$(mktemp -d); A="$(cd "$(dirname "$0")/.." && pwd)/pumpkinos-kindle/audio.sh"
mkdir -p $T/bin $T/D; cd $T || exit 1
cat > bin/curl <<S
#!/bin/sh
echo x >> $T/asked
cat $T/answer
S
chmod +x bin/curl; PATH=$T/bin:$PATH; D=$T/D NC_URL=https://cloud.example NC_USER=ann
sed -n '/^urlenc() {/,/^}/p; /^davurl() /p; /^ncls() {/,/^}/p; /^idxfile() /p; /^ncindex() {/,/^}/p; /^ncfolder() {/,/^}/p' "$A" > f.sh; . ./f.sh
fail=0; chk() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got '$2' want '$3'"; fail=1; fi; }
e() { printf '<d:response><d:href>/nc/remote.php/dav/files/ann/%s</d:href><d:propstat><d:resourcetype>%s</d:resourcetype></d:propstat></d:response>\n' "$1" "$2"; }
{ echo '<?xml version="1.0"?><d:multistatus xmlns:d="DAV:">'; e Music/ '<d:collection/>'; e Music/Bon%20Iver/ '<d:collection/>'
  e 'Music/What%27s%20Up%3f.OGG' ''; e Music/list.m3u ''; e Music/.hidden.mp3 ''; e Music/cover.jpg ''; echo '</d:multistatus>'; } > answer
chk "folders, songs and playlists; not itself, hidden or pictures" "$(ncls Music | tr '\n' ';')" "d|Bon Iver;f|What's Up?.OGG;p|list.m3u;"
chk "folders only" "$(ncls Music dirs | tr '\n' ';')" "d|Bon Iver;"
: > asked; ncfolder Music >/dev/null; ncfolder Music >/dev/null
chk "the index answers the second time" "$(grep -c . asked)" 1
ncindex Music; chk "asked again, nothing new" "$?" 2
{ echo '<d:multistatus>'; e Music/ '<d:collection/>'; e Music/new.mp3 ''; echo '</d:multistatus>'; } > answer
ncindex Music; chk "asked again, changed" "$?|$(ncfolder Music)" "0|f|new.mp3"
echo oops > answer; ncindex Music; chk "no answer: the index stays" "$?|$(ncfolder Music)" "1|f|new.mp3"
cd /; rm -rf $T; exit $fail
