#!/bin/sh
# A clean copy starts with no selector, no route or visited fields and no solver.
set -eu
src=$PWD/proof
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cp *.h *.c "$tmp/"
cd "$tmp"
"$1" proof >session.log &
pid=$!
wait_line() {
    for i in $(seq 1 300); do
        if grep -q "$1" session.log; then return; fi
        if ! kill -0 "$pid" 2>/dev/null; then cat session.log; exit 1; fi
        sleep .05
    done
    cat session.log
    exit 1
}
wait_line 'window ready'
tag=$(od -An -N2 -tu2 /dev/urandom | tr -d ' ')
echo "Adding choose_$tag to the running game."
sleep 2.5
sed "s/choose_NAME/choose_$tag/g" "$src/nearest.c" > choose.c
sed 's/int kind, id;/int visited, kind, id;/;s/Shot shots/int links, route[193]; Shot shots/' state.h > new.h
sed "s/choose_NAME/choose_$tag/g" "$src/connect.c" > next.c
sed 's/update(g);/update(g); connect(g);/;s/draw(g);/draw(g); draw_route(g);/' frame.c >> next.c
mv new.h state.h
mv next.c frame.c
wait_line "FTLC v2 choose_$tag"
sleep 4
sed 's/ax\*ax/missing*ax/' choose.c > next.c
mv next.c choose.c
wait_line "v=2 rejected"
sleep 2
sed "s/choose_NAME/choose_$tag/g" "$src/hull.c" > next.c
mv next.c choose.c
wait_line "FTLC v3 choose_$tag"
cat session.log
echo "Now edit $tmp/choose.c to try your own code. This copy is removed when the window closes."
wait "$pid"
