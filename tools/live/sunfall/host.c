#include "../live.h"
#include "state.h"
#include "../reload.h"
#include <math.h>
#include <raylib.h>

static const char *files[] = {"","pulse.c","vortex.c","mirror.c"};
static char expression[48]="1";
static char *snapshot(int pick) {
    char *game=read_file("game.c"), *rules=read_file(files[pick]);
    char *src=NULL;
    if (game && rules && asprintf(&src,
        "#line 1 \"flow.c\"\nstatic double flow(Game *g, Shot *s){return (%s);}\n"
        "#line 1 \"game.c\"\n%s\n#line 1 \"%s\"\n%s",expression,game,files[pick],rules)<0) exit(1);
    free(game);
    free(rules);
    return src;
}

static int active_shots(Game *g, int kind) {
    int total=0;
    for (int i=0;i<640;i++) total+=g->shots[i].life>0 && g->shots[i].kind==kind;
    return total;
}

static int check(void) {
    Game g={.dt=1.0/60};
    Shot *tracked=&g.shots[7];
    for (int f=0;f<610;f++) {
        if (f==25 || f==45 || f==60 || f==90 || f==180 || f==210 || f==550) {
            int pick=f==90 || f==180 ? 2 : f==210 ? 3 : 1;
            strcpy(expression,f==25 ? "0" : f==45 ? "-1" : f==180 ? "broken" : "1");
            for (int i=0;i<2;i++) observe(snapshot(pick));
            if (!busy) return 1;
            while (!publish()) usleep(1000);
            if ((f==180)!=rejected) return 1;
        }
        int serial=g.serial, score=g.score, id=tracked->id;
        double y=tracked->y;
        run(&g);
        if (g.serial<serial || g.score<score || !isfinite(g.x) || !isfinite(g.hp)) return 1;
        if (f>=25 && f<60 && (id!=tracked->id || (f<45 ? tracked->y!=y : tracked->y>=y))) return 1;
        if (f==180 && g.mode!=2) return 1;
        if (f==210) {
            printf("Mirror redirected %d shots on its first frame\n",active_shots(&g,4));
            if (!active_shots(&g,4)) return 1;
        }
        g.frame++;
    }
    printf("frames=%d versions=%d mode=%d score=%d kills=%d\n",g.frame,version,g.mode,g.score,g.kills);
    if (version!=7 || g.mode!=1 || !g.kills) return 1;
    g.manual=1; g.dx=1; g.boost=1;
    double x=g.x;
    run(&g);
    if (g.x<=x || g.cooldown<=0) return 1;
    g.boost=0;
    for (int i=0;i<180;i++) run(&g);
    return g.x>1164 || g.cooldown>0;
}

#include "render.h"

int main(int argc,char **argv) {
    state=read_file("state.h");
    if (!state) return 1;
    start_live();
    bind_symbol("sn",sin,IMPORT "double sn(double);");
    bind_symbol("cs",cos,IMPORT "double cs(double);");
    bind_symbol("root",sqrt,IMPORT "double root(double);");
    bind_symbol("angle",atan2,IMPORT "double angle(double,double);");
    if (!load_first("game.c",snapshot(1))) return 1;
    int result=0;
    if (argc>1 && !strcmp(argv[1],"test")) result=check();
    else play();
    finish_reload();
    return result;
}
