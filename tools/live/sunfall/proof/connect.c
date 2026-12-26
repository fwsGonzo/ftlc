// Start at the leftmost hostile shot. The user's comparator determines the route.
static int in_range(Game *g, Shot *s) {
    double x=s->x-g->x,y=s->y-g->y;
    return s->life>0 && s->kind==RED && s->y>100 && s->y<620 && x*x+y*y<430*430;
}

static void connect(Game *g) {
    Shot *p=g->shots;
    int first=-1;
    g->links=0;
    for (int i=0;i<CAPACITY;i++) {
        p[i].visited=0;
        if (in_range(g,&p[i]) && (first<0 || p[i].x<p[first].x ||
            (p[i].x==p[first].x && p[i].y<p[first].y))) first=i;
    }
    if (first<0) return;
    int at=first;
    while (g->links<192) {
        g->route[g->links++]=at;
        p[at].visited=1;
        int best=-1;
        for (int i=0;i<CAPACITY;i++) {
            if (!in_range(g,&p[i]) || i==at) continue;
            if (p[i].visited && (i!=first || g->links<3)) continue;
            if (best<0 || choose_NAME(&p[at],&p[i],&p[best])) best=i;
        }
        if (best<0) break;
        if (best==first) {g->route[g->links++]=first; break;}
        at=best;
    }
}

static void draw_route(Game *g) {
    for (int i=1;i<g->links;i++) {
        Shot *a=&g->shots[g->route[i-1]], *b=&g->shots[g->route[i]];
        line(a->x,a->y,b->x,b->y,10,0x5000eaff);
        line(a->x,a->y,b->x,b->y,3,0xff84ffef);
        disk(b->x,b->y,5,0xffffffff);
    }
}
