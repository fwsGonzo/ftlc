// Read the submitted source and the published machine code independently.
// On rejection the editor shows the bad text while the trace stays on old code.
static Font mono;
static void panel(int pick) {
    Color white=rgb(0xf5f2ff), muted=rgb(0xa39fc4), jade=rgb(0x60efd2), amber=rgb(0xffc274);
    Color status=rejected?rgb(0xff7972):jade;
    DrawRectangle(0,0,936,76,rgb(0x0c0c20));
    text(title,"FTLC",24,17,32,1,white);
    text(body,"NATIVE CODE SWAP",139,29,17,2,muted);
    text(mono,TextFormat("PID %d   FRAME %05d",getpid(),io.frame),632,26,21,0,white);
    DrawRectangle(0,684,936,96,rgb(0x0c0c20));
    text(body,TextFormat("GAME STATE   /   %u BYTES",layout.size),24,701,18,1,muted);
    text(body,TextFormat("ACTIVE   /   %s",files[pick]),24,736,18,1,white);
    text(body,"LINKED FUNCTION",465,701,18,1,muted);
    text(mono,site.size?site.caller:"No selector loaded",465,731,24,0,jade);
    text(title,TextFormat("v%02d",version),835,712,33,0,amber);

    DrawRectangle(936,0,504,780,rgb(0x15152d));
    DrawRectangle(936,0,1,780,rgb(0x424060));
    int x=962;
    text(body,"01   /   C SOURCE",x,27,18,2,amber);
    text(mono,"choose.c",1314,26,19,0,white);
    DrawRectangle(x,61,452,1,rgb(0x40405a));
    const char *mark="#line 1 \"choose.c\"\n";
    const char *p=strstr(last,mark);
    if (!p) {
        text(title,"No function yet",x,135,32,0,white);
        text(body,"The game is already running.",x,190,21,0,muted);
        text(body,"Waiting for a new C source file...",x,223,21,0,muted);
    } else {
        p+=strlen(mark);
        for (int i=0;i<11 && *p && strncmp(p,"#line ",6);i++) {
            size_t n=strcspn(p,"\n");
            char row[64];
            snprintf(row,sizeof row,"%.*s",(int)(n>58?58:n),p);
            Color tint=strstr(row,"trace_call")?jade:strstr(row,"return")?status:white;
            float width=MeasureTextEx(mono,row,18,0).x;
            text(mono,row,x,84+26*i,width>452?18*452/width:18,0,tint);
            p+=n;
            if (*p) p++;
        }
    }
    DrawRectangle(x,384,452,44,rejected?rgb(0x522433):rgb(0x123638));
    text(body,rejected?"REJECTED   /   PREVIOUS CODE ACTIVE":
         busy?"BUILDING...":site.size?"COMPILED   /   FTLC ARM64":"BASELINE   /   NO PATCH",x+12,396,17,1,status);
    text(body,"02   /   NATIVE CALL TRACE",x,464,18,2,amber);
    DrawRectangle(x,497,452,1,rgb(0x40405a));
    if (!site.size || traced_version!=version) {
        text(body,"No verified calls",x,536,22,0,muted);
        return;
    }
    uint32_t bl;
    memcpy(&bl,(const void*)observed,4);
    text(mono,TextFormat("%s  /  %u bytes",site.caller,site.size),x,511,21,0,white);
    text(mono,previous_words ? TextFormat("%u changed instructions at shared offsets",changed) :
         "First compiled implementation",x,539,17,0,amber);
    text(mono,TextFormat("Entry         0x%llx",(unsigned long long)((uintptr_t)run+site.start)),x,569,19,0,muted);
    text(mono,TextFormat("0x%llx   %08X   BL",(unsigned long long)observed,bl),x,598,20,0,jade);
    text(mono,TextFormat("Return PC     0x%llx",(unsigned long long)(observed+4)),x,627,19,0,muted);
    text(body,"VERIFIED CALLS FROM THIS FUNCTION",x,669,17,2,muted);
    text(title,TextFormat("%llu",hits),x,698,46,0,white);
}
