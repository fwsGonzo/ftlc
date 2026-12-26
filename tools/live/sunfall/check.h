// Exercise the real compiler and frame boundary without opening a window.
static int submit(const char *source, int expect_error) {
    if (!source) return 0;
    observe(strdup(source));
    observe(strdup(source));
    if (!busy) return 0;
    while (!publish()) usleep(1000);
    return rejected==expect_error;
}

static double value(const char *field, unsigned lane) {
    const LiveField *f=find_field(&layout,field);
    if (!f || lane>=f->lanes) abort();
    const char *p=(char*)io.data+f->offset+lane*f->stride;
    if (f->size==sizeof(int)) { int n; memcpy(&n,p,sizeof n); return n; }
    double d;
    if (f->size!=sizeof d) abort();
    memcpy(&d,p,sizeof d);
    return d;
}

static void edit(char **source,const char *from,const char *to) {
    char *s=*source,*at=strstr(s,from);
    if (!at || asprintf(source,"%.*s%s%s",(int)(at-s),s,to,at+strlen(from))<0) abort();
    free(s);
}

static int check_migration(void) {
    char *src=snapshot(1);
    edit(&src,"double x, y, vx","double spin, y, x, vx");
    edit(&src,"double dt, time","int bonus; double time, dt");
    edit(&src,"shots[640]","shots[896]");
    edit(&src,"(void)g;", "g->bonus=713; for(int i=0;i<CAPACITY;i++) g->shots[i].spin=42;");
    edit(&src,"static void draw(Game *g) {","static void draw(Game *g) { g->bonus++; return;");
    Layout old=layout;
    char *saved=malloc(old.size);
    memcpy(saved,io.data,old.size);
    if (!submit(src,0) || old.size==layout.size) return 1;
    unsigned checked=0;
    for (unsigned i=0;i<old.n;i++) {
        LiveField *a=&old.fields[i];
        const LiveField *b=find_field(&layout,a->name);
        if (!b) return 1;
        for (unsigned j=0;j<a->lanes;j++) {
            if (memcmp(saved+a->offset+j*a->stride,
                       (char*)io.data+b->offset+j*b->stride,a->size)) return 1;
            checked++;
        }
    }
    free(saved);
    if (value("bonus",0)!=713 || value("shots.spin",7)!=42 || value("shots.spin",895)!=42 ||
        value("shots.id",895)!=0) return 1;
    invoke(DRAW);
    if (value("bonus",0)!=714) return 1;
    void *ptr=io.data;
    Frame installed=run;
    edit(&src,"int bonus","double bonus");
    if (!submit(src,1)) return 1;
    edit(&src,"double bonus","int bonus");
    edit(&src,"shots[896]","shots[700]");
    if (!submit(src,1)) return 1;
    edit(&src,"shots[700]","shots[896]");
    edit(&src,"double spin, y, x, vx","double y, x, vx");
    edit(&src,"g->shots[i].spin=42;","(void)i;");
    if (!submit(src,1)) return 1;
    edit(&src,"double y, x, vx","double spin, y, x, vx");
    edit(&src,"(void)i;","g->shots[i].spin=42;");
    edit(&src,"int bonus;","int bonus; void *link;");
    if (!submit(src,1)) return 1;
    edit(&src,"int bonus; void *link;","int bonus;");
    edit(&src,"g->bonus++;","bad_renderer();");
    if (!submit(src,1) || ptr!=io.data || installed!=run) return 1;
    invoke(DRAW);
    if (value("bonus",0)!=715) return 1;
    edit(&src,"bad_renderer();","g->bonus+=2;");
    if (!submit(src,0) || io.data!=ptr) return 1;
    invoke(DRAW);
    free(src);
    printf("Verified %u original values, defaults, rollback and a second renderer swap\n",checked);
    return value("bonus",0)!=717;
}

static int check(void) {
    io.dt=1.0/60;
    for (int f=0;f<610;f++) {
        if (f==25 || f==45 || f==60 || f==90 || f==180 || f==210 || f==550) {
            int pick=f==90 || f==180 ? 2 : f==210 ? 3 : 1;
            strcpy(expression,f==25 ? "0" : f==45 ? "-1" : f==180 ? "broken" : "1");
            char *src=snapshot(pick);
            int ok=submit(src,f==180);
            free(src);
            if (!ok) return 1;
        }
        double serial=value("serial",0),y=value("shots.y",7),id=value("shots.id",7);
        int score=io.score;
        invoke(STEP);
        if (value("serial",0)<serial || io.score<score || !isfinite(value("x",0)) || !isfinite(value("hp",0))) return 1;
        double after=value("shots.y",7);
        if (f>=25 && f<60 && (id!=value("shots.id",7) || (f<45 ? after!=y : after>=y))) return 1;
        if (f==180 && io.mode!=2) return 1;
        if (f==210) {
            printf("Mirror redirected %d shots on its first frame\n",io.returned);
            if (!io.returned) return 1;
        }
    }
    printf("frames=%d versions=%d mode=%d score=%d kills=%d\n",io.frame,version,io.mode,io.score,io.kills);
    if (version!=7 || io.mode!=1 || !io.kills) return 1;
    io.manual=1; io.dx=1; io.boost=1;
    double x=value("x",0);
    invoke(STEP);
    if (value("x",0)<=x || value("cooldown",0)<=0) return 1;
    io.boost=0;
    for (int i=0;i<180;i++) invoke(STEP);
    return value("x",0)>1164 || value("cooldown",0)>0 || check_migration();
}
