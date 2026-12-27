#!/bin/sh
# Open a real window and edit an isolated copy while the frame loop runs.
set -eu
host=$1
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cp game.c "$tmp/play.c"
LIVE_FRAMES=210 "$host" "$tmp/play.c" >"$tmp/log" &
pid=$!
wait_for() {
    for i in $(seq 1 100); do
        if grep -q "$1" "$tmp/log"; then return; fi
        sleep .05
    done
    cat "$tmp/log"
    exit 1
}
wait_for "version=1"
sleep .90
sed 's/#define PADDLE 144/#define PADDLE 300/;s/#define SPEED 325/#define SPEED 160/' game.c > "$tmp/play.c"
wait_for 'version=2 loaded'
echo 'void ftl_cell(Game *g) { bad_edit; }' > "$tmp/play.c"
wait_for 'version=2 rejected'
sleep .35
sed 's/#define BAT .*/#define BAT 0xff709aff/;s/#define PADDLE 144/#define PADDLE 400/;s/g->score += 10/g->score += 100/' game.c > "$tmp/play.c"
wait_for 'version=3 loaded'
wait "$pid"
cat "$tmp/log"
awk '
NR==1 {pid=$1; state=$3; next}
{
    split($4,f,"="); split($5,s,"=");
    if ($1!=pid || $8!=state || f[2]<=frame || s[2]<score || s[2]==0) exit 1
    if ($3=="rejected") before=$6
    if ($2=="version=3" && $3=="loaded" && before==$6) exit 1
    frame=f[2]; score=s[2]
}
END { if (frame!=210 || NR!=5) exit 1 }
' "$tmp/log"
