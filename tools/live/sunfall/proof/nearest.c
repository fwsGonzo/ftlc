__attribute__((noinline))
static int choose_NAME(Shot *o, Shot *a, Shot *b) {
    trace_call();
    if (a->visited) return 0;
    if (b->visited) return 1;
    double ax=a->x-o->x, ay=a->y-o->y;
    double bx=b->x-o->x, by=b->y-o->y;
    return ax*ax+ay*ay < bx*bx+by*by;
}
