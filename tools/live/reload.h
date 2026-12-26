// Shared by the two games after including their FrameState declaration.
// The compiler writes only to the inactive bank. Publish between frames.
#pragma once
#include <pthread.h>
#include <stdatomic.h>
typedef void (*Frame)(FrameState *);
static const char *state, *source_name;
static char *pending;
static int slot;
static Frame ready;
static Layout next_layout;
static const char *trace_target;
static CallSite site, next_site;
static int (*install)(Frame, const Layout *);
static atomic_bool done;

static void *compile_frame(void *unused) {
    (void)unused;
    char *src;
    size_t len;
    FILE *out = open_memstream(&src, &len);
    fprintf(out, "%s\nvoid ftl_cell(FrameState *);\n", state);
    for (int i=0;i<count;++i) fprintf(out, "%s\n", symbols[i].decl);
    fprintf(out, "#line 1 \"%s\"\n%s\n", source_name, pending);
    fclose(out);
    next_site=(CallSite){.target=trace_target};
    ready = compile_record(src, slot, &next_layout, trace_target ? &next_site : NULL);
    free(src);
    atomic_store(&done, 1);
    return NULL;
}

static Frame run;
static int active, version, busy, rejected;
static pthread_t task;
static char *last, *candidate;

static int load_first(const char *name, char *initial) {
    source_name = name;
    pending = last = initial;
    if (!last) { perror(name); return 0; }
    compile_frame(NULL);
    if (ready && install && !install(ready,&next_layout)) return 0;
    run = ready;
    site = next_site;
    version = 1;
    return run != NULL;
}

static int publish(void) {
    if (!busy || !atomic_load(&done)) return 0;
    pthread_join(task,NULL);
    busy = 0;
    if (ready && install && !install(ready,&next_layout)) ready = NULL;
    rejected = !ready;
    if (ready) { run = ready; site = next_site; active = slot; ++version; }
    return 1;
}

// Takes ownership of the latest snapshot, including unchanged reads.
static void observe(char *now) {
    if (busy) { free(now); return; }
    if (!now || !strcmp(now,last)) {
        free(candidate);
        candidate = NULL;
        free(now);
    } else if (!candidate || strcmp(candidate,now)) {
        free(candidate);
        candidate = now;
    } else {
        free(candidate);
        candidate = NULL;
        free(last);
        pending = last = now;
        slot = 1-active;
        atomic_store(&done,0);
        int rc = pthread_create(&task,NULL,compile_frame,NULL);
        if (rc) { fprintf(stderr, "reload: %s\n", strerror(rc)); exit(1); }
        busy = 1;
    }
}

static void finish_reload(void) {
    if (busy) pthread_join(task,NULL);
    free(candidate);
    free(last);
}
