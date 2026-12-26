#include "../live.h"
#include "bridge.h"
#include "../reload.h"
#include <math.h>
#include <raylib.h>

#include "graphics.h"
#include "migrate.h"

static const char *files[] = {"","pulse.c","vortex.c","mirror.c"};
static char expression[48]="1";
static char *snapshot(int pick) {
    const char *paths[]={"state.h","flow.c","game.c",files[pick],"art.h","frame.c"};
    char *src=NULL;
    size_t size;
    FILE *out=open_memstream(&src,&size);
    for (int i=0;i<6;i++) {
        fprintf(out,"#line 1 \"%s\"\n",paths[i]);
        if (i==1) {
            fprintf(out,"static double flow(Game *g, Shot *s){return (%s);}\n",expression);
        } else {
            char *part=read_file(paths[i]);
            if (!part) { fclose(out); free(src); return NULL; }
            fprintf(out,"%s\n",part);
            free(part);
        }
    }
    fclose(out);
    return src;
}

#include "check.h"
#include "render.h"

int main(int argc,char **argv) {
    state=read_file("bridge.h");
    install=migrate;
    if (!state) return 1;
    start_live();
    graphics();
    bind_symbol("sn",sin,IMPORT "double sn(double);");
    bind_symbol("cs",cos,IMPORT "double cs(double);");
    bind_symbol("root",sqrt,IMPORT "double root(double);");
    bind_symbol("angle",atan2,IMPORT "double angle(double,double);");
    if (!load_first("game.c",snapshot(1))) return 1;
    int result=0;
    if (argc>1 && !strcmp(argv[1],"test")) result=check();
    else play();
    finish_reload();
    free(io.data);
    return result;
}
