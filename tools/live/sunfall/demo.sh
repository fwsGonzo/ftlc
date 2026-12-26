#!/bin/sh
# Run from sunfall/ with a compiled host. All edits happen in a private copy.
set -eu
demo=$(mktemp -d)
trap 'rm -rf "$demo"' EXIT
cp *.h *.c "$demo/"
cd "$demo"
"$1" &
pid=$!
sleep 2.5
# First change the scenery without touching either state record.
sed -e 's/0xad4366/0x116381/g;s/0xe87266/0x16c4ac/g;s/0xffb575/0x70f7de/g' \
    -e 's/0xff6741/0x3c9fff/g;s/0xffdc89/0xafffff/g;s/0x9a4261/0x287592/g' \
    -e 's/0x572d54/0x195077/g;s/0x71355e/0x145866/g;s/0xffb161/0x6dfcff/g' \
    -e 's/0xffbc5e/0x41eaff/g;s/0xffebbd/0xbfffff/g;s/0xff483d/0x9a56ff/g' \
    -e 's/0x301e45/0x142c56/g;s/0xffaf91/0x9bfcff/g' art.h > moon.h
mv moon.h art.h
sleep 2
# Move x and y, insert fields at the front, and grow the array.
sed -e 's/double x, y,/double spin, y, x,/' \
    -e 's/double dt, time,/int drones; double orbit, time, dt,/' \
    -e 's/shots\[640\]/shots[896]/' \
    -e 's/(void)g;/g->drones=4; for(int i=0;i<CAPACITY;i++) g->shots[i].spin=i*2.4;/' state.h > expanded.h
mv expanded.h state.h
sed 's/g->time+=dt;/g->time+=dt; g->orbit+=dt*2.2;/' game.c > flight.c
mv flight.c game.c
sed -e 's/disk(x,y,4.7f,c);/double a=s->spin+4*g->time; double u=8*cs(a),v=8*sn(a); tri(x+u,y+v,x-v,y+u,x-u,y-v,c); tri(x+u,y+v,x+v,y-u,x-u,y-v,c);/' \
    -e 's/    hud(g);/    satellites(g); hud(g);/' \
    -e '/^static void draw(Game/i\
static void satellites(Game *g) {\
    Color ice=rgb(0x79fff4);\
    label(0,"ORBITAL ARRAY",29,95,17,1,ice);\
    label(1,number(g->drones,2),195,92,20,1,WHITE);\
    arc(g->x,g->y,83,1,0,360,Fade(ice,0.45));\
    for (int i=0;i<g->drones;i++) {\
        double a=g->orbit+i*TAU/g->drones;\
        double x=g->x+83*cs(a), y=g->y+83*sn(a);\
        arc(g->x,g->y,85,4,a/DEG2RAD-32,a/DEG2RAD,ice);\
        glow(x,y,30,Fade(ice,0.6));\
        tri(x,y-16,x-13,y+9,x+13,y+9,ice);\
        tri(x,y-10,x-8,y+10,x+8,y+10,rgb(0x25245a));\
        disk(x,y+2,3,WHITE);\
    }\
}' art.h > fleet.h
mv fleet.h art.h
sleep 2
# An incompatible edit must keep the same running simulation.
sed 's/int drones;/double drones;/' state.h > incompatible.h
cp state.h good.h
mv incompatible.h state.h
sleep 1.5
mv good.h state.h
sleep 1
# Reorder once more. The new orbit phase must survive too.
sed 's/double orbit, time, dt,/double time, dt, orbit,/' state.h > reordered.h
mv reordered.h state.h
wait "$pid"
