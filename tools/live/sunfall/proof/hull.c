__attribute__((noinline))
static int choose_NAME(Shot *o, Shot *a, Shot *b) {
    trace_call();
    double ax=a->x-o->x, ay=a->y-o->y;
    double bx=b->x-o->x, by=b->y-o->y;
    double cross=ax*by-ay*bx;
    if (cross!=0) return cross>0;
    return ax*ax+ay*ay > bx*bx+by*by;
}
