// Ask the FTLC worker for the offsets and strides it compiled.
void __ftl_live_layout(Game *g) {}

void ftl_cell(FrameState *io) {
    Game *g=io->data;
    if (io->action==INITIALIZE) { defaults(g); return; }
    if (io->action==DRAW) { draw(g); return; }
    if (io->action==STEP) {
        g->dt=io->dt; g->dx=io->dx; g->dy=io->dy;
        g->boost=io->boost; g->manual=io->manual;
        update(g);
        g->frame++;
    }
    io->frame=g->frame; io->score=g->score; io->mode=g->mode;
    io->shields=g->shields; io->kills=g->kills; io->defeat=g->defeat;
    io->hostile=io->returned=0;
    for (int i=0;i<CAPACITY;i++) {
        if (g->shots[i].life<=0) continue;
        io->hostile+=g->shots[i].kind==RED;
        io->returned+=g->shots[i].kind==RETURN;
    }
}
