// Two forward cannons against a rotating sunburst.
static void combat(Game *g) {
    g->mode=1;
    if (g->fire<=0) {
        for (int i=-1;i<=1;i+=2)
            spawn(g,BLUE,g->x+i*13,g->y,1050*cs(g->aim),1050*sn(g->aim),1);
        g->fire=0.105;
    }
    if (g->attack<=0) {
        for (int i=0;i<28;i++) {
            double a=i*TAU/28+g->time*0.42;
            spawn(g,RED,g->bx,g->by,223*cs(a),223*sn(a),4);
        }
        g->attack=0.43;
    }
}
static void steer(Game *g, Shot *s) {}
