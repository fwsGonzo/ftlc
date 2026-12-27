// Reverse every hostile projectile over 0.52 seconds old, even mid-flight.
static void combat(Game *g) {
    g->mode=3;
    if (g->fire<=0) {
        damage(g,2);
        burst(g,g->bx,g->by+30,5);
        g->fire=0.08;
    }
    if (g->attack<=0) {
        for (int i=0;i<16;i++) {
            double a=i*TAU/16+g->time;
            spawn(g,RED,g->bx,g->by,530*cs(a),530*sn(a),3);
        }
        g->attack=0.37;
    }
}
static void steer(Game *g, Shot *s) {
    if (s->kind==RED && s->age>0.52) s->kind=RETURN;
    if (s->kind==RETURN) {
        double a=angle(g->by-s->y,g->bx-s->x);
        s->vx=720*cs(a); s->vy=720*sn(a);
    }
}
