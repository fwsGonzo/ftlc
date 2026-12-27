#version 450
layout(push_constant) uniform Push { vec2 size; float t; } frame;
layout(location=0) out vec4 result;
const float tau = 6.28318530718;
const vec3 ice = vec3(.32,.85,1.0);
const vec3 amber = vec3(1,.52,.14);
vec3 eye = vec3(0,0,4.7);
vec3 ray, color;
float depth=1e4;
mat2 spin(float a) {return mat2(cos(a),sin(a),-sin(a),cos(a));}
void ball(vec3 p, float r, vec3 dye) {
    vec3 diff = p-eye;
    float b=dot(ray,diff);
    vec3 d=diff-b*ray;
    float h=r*r-dot(d,d);
    if (h < 0.) {
        if (b<depth) color+=.13*dye*exp(-6.*(length(d)-r));
        return;
    }
    float t=b-sqrt(h);
    if(t>depth) return;
    depth=t;
    vec3 n=normalize(ray*t-diff);
    vec3 l=normalize(vec3(-.55,-.8,.55));
    float fres=pow(1.+dot(n,ray),2.);
    color=dye*(.09+.79*max(dot(n,l),0.)+.9*fres);
    color+=vec3(.6,.83,1.)*pow(max(0.,dot(n,normalize(l-ray))),55.);
    color+=ice*max(0.,dot(n,-l))*.22;
}
void main() {
    vec2 uv=(2.*gl_FragCoord.xy-frame.size)/frame.size.y;
    ray=normalize(vec3(uv,-3.45));
    color=vec3(.022,.032,.078)+vec3(.025,.11,.2)*exp(-1.5*dot(uv,uv));
    float a=frame.t*tau;
    ball(vec3(0),.48,ice);
    for(int i=0;i<3;i++) {
        mat2 r=spin(float(i)*tau/3.+a);
        float tilt=.96+.13*cos(a*2.+float(i));
        vec3 n=vec3(r*vec2(0,sin(tilt)),cos(tilt));
        float denom=dot(n,ray);
        float t=-dot(n,eye)/(abs(denom)<.001?.001:denom);
        vec3 point=eye+ray*t;
        float dist=abs(length(point)-1.);
        vec3 dye=i==0?amber:ice;
        float w=clamp(fwidth(dist),.002,.022);
        if(t>0. && t<depth && dist<.2) {
            color+=dye*(.88*(1.-smoothstep(.002,.002+w,dist))+.33*exp(-55.*dist));
        }
        float b=a*2.+float(i)*tau/3.;
        vec3 pos=vec3(r*vec2(cos(b),sin(b)*cos(tilt)),-sin(b)*sin(tilt));
        ball(pos,.096,dye);
    }
    result=vec4(color,1.);
}
