#!/bin/sh
set -eu
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
if tools/live/run > "$tmp/out" 2>"$tmp/err" <<'C'
int n=0;
int *address=&n;
int next(void) {return ++n;}
int twice(void) {return next()+next();}
twice()
int next(void) {return n+=10;}
twice()
*address
int next(void) {return bad_edit;}
next()
.undo next
next()
int fact(int x) {return x<2 ? 1 : x*fact(x-1);}
fact(6)
typedef struct {double x; double y;} Point;
Point p={3,4};
double length(Point *v) {return sqrt(v->x*v->x+v->y*v->y);}
length(&p)
double xs[4]={1,2,3,4};
double total(void){
    double t=0;
    for(int i=0;i<4;i++) t+=xs[i];
    return t;
}
.watch total()
xs[2]=8
double total(void){return xs[0];}
.undo total
.watch off
char *s="still here";
int *mem=malloc(16);
mem[0]=91
mem[0]
free(mem)
void greet(void){puts(s);}
greet()
C
then echo "bad edit accepted"; exit 1; fi
test "$(grep -c 'cell rejected' "$tmp/err")" = 1 || { cat "$tmp/err"; exit 1; }
grep -q bad_edit "$tmp/err"
diff -u - "$tmp/out" <<'RESULT'
3
34
22
32
33
720
5
watch = 10
8
watch = 15
watch = 1
watch = 15
91
91
still here
RESULT
{
    echo 'int n=0;'
    echo 'int plus(void){return n+1;}'
    echo 'int old(void){return plus();}'
    echo '.status'
    for i in $(seq 1 130); do
        echo "int plus(void){return n+$i;}"
        echo 'old()'
    done
    echo '.status'
} | tools/live/run > "$tmp/log"
awk 'NR==1 {host=$1; worker=$2; next}
     NR<=131 {if ($1!=NR-1) exit 1; next}
     END {if (NR!=132 || host!=$1 || worker==$2 || $3!="builds=263") exit 1}' "$tmp/log"
echo "PASS: stable globals, recursion, function slots, errors, undo, watches, structs, arrays, heap, 130 replacements"
