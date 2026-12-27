// raylib structs do not cross the live ABI. Colors are packed AARRGGBB.
static Font title,body;
static Color unpack(unsigned v) { return (Color){v>>16,v>>8,v,v>>24}; }
static Vector2 pt(double x,double y) { return (Vector2){x,y}; }
static void line(double x,double y,double u,double v,double thick,unsigned c) {
    DrawLineEx(pt(x,y),pt(u,v),thick,unpack(c));
}
static void disk(double x,double y,double radius,unsigned c) {
    DrawCircleV(pt(x,y),radius,unpack(c));
}
static void glow(double x,double y,double radius,unsigned c) {
    DrawCircleGradient(pt(x,y),radius,unpack(c),Fade(unpack(c),0));
}
static void arc(double x,double y,double r,double thick,double a,double b,unsigned c) {
    DrawRing(pt(x,y),r-thick,r,a,b,64,unpack(c));
}
static void tri(double x,double y,double u,double v,double a,double b,unsigned c) {
    if ((u-x)*(b-y)>(v-y)*(a-x)) DrawTriangle(pt(x,y),pt(a,b),pt(u,v),unpack(c));
    else DrawTriangle(pt(x,y),pt(u,v),pt(a,b),unpack(c));
}
static void rect(double x,double y,double w,double h,unsigned c) {
    DrawRectangle(x,y,w,h,unpack(c));
}
static void gradient(double x,double y,double w,double h,unsigned c,unsigned d) {
    DrawRectangleGradientV(x,y,w,h,unpack(c),unpack(d));
}
static void label(int bold,const char *s,double x,double y,double size,double spacing,unsigned c) {
    DrawTextEx(bold?title:body,s,pt(x,y),size,spacing,unpack(c));
}
static const char *number(int value,int width) { return TextFormat("%0*d",width,value); }

static void graphics(void) {
    bind_symbol("line",line,IMPORT "void line(double,double,double,double,double,unsigned);");
    bind_symbol("disk",disk,IMPORT "void disk(double,double,double,unsigned);");
    bind_symbol("glow",glow,IMPORT "void glow(double,double,double,unsigned);");
    bind_symbol("arc",arc,IMPORT "void arc(double,double,double,double,double,double,unsigned);");
    bind_symbol("tri",tri,IMPORT "void tri(double,double,double,double,double,double,unsigned);");
    bind_symbol("rect",rect,IMPORT "void rect(double,double,double,double,unsigned);");
    bind_symbol("gradient",gradient,IMPORT "void gradient(double,double,double,double,unsigned,unsigned);");
    bind_symbol("label",label,IMPORT "void label(int,const char*,double,double,double,double,unsigned);");
    bind_symbol("number",number,IMPORT "const char *number(int,int);");
    bind_symbol("rem",fmod,IMPORT "double rem(double,double);");
}
