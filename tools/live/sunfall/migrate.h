// The background compiler never reads the simulation. Copy the current frame
// only after joining it, so movement during a build is retained.
static Layout layout;
static FrameState io;

static const LiveField *find_field(const Layout *l, const char *name) {
    for (unsigned i=0;i<l->n;i++)
        if (!strcmp(name,l->fields[i].name)) return &l->fields[i];
    return NULL;
}

static int migrate(Frame code, const Layout *next) {
    if (!next->n) {
        fprintf(stderr,"Missing state metadata. Rebuild this fork's FTLC.\n");
        return 0;
    }
    if (!memcmp(next,&layout,sizeof layout)) return 1;
    const LiveField *mapping[256];
    for (unsigned i=0;i<layout.n;i++) {
        const LiveField *old=&layout.fields[i], *f=find_field(next,old->name);
        if (!f || f->kind!=old->kind || f->size!=old->size || f->lanes<old->lanes ||
            !!f->stride!=!!old->stride) {
            fprintf(stderr,"State unchanged: cannot migrate %s (removed, retyped or shortened)\n",old->name);
            return 0;
        }
        mapping[i]=f;
    }
    FrameState fresh={.data=calloc(1,next->size),.action=INITIALIZE};
    if (!fresh.data) return 0;
    code(&fresh);
    for (unsigned i=0;i<layout.n;i++) {
        const LiveField *a=&layout.fields[i], *b=mapping[i];
        for (unsigned j=0;j<a->lanes;j++)
            memcpy((char*)fresh.data+b->offset+j*b->stride,
                   (char*)io.data+a->offset+j*a->stride,a->size);
    }
    printf("state %u -> %u bytes, %u existing fields preserved\n",layout.size,next->size,layout.n);
    free(io.data);
    io.data=fresh.data;
    layout=*next;
    return 1;
}

static void invoke(int action) {
    io.action=action;
    run(&io);
}
