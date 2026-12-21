#pragma once
namespace Apartment {
inline constexpr const char shaders[]=R"(
cbuffer Camera : register(b0){
 float3 eye; float pad; float3 right; float sx; float3 up; float sy;
 float3 forward; float ox; float oy; float3 spare;
};
struct Lamp { float3 p; float radius; float3 color; float intensity; };
cbuffer Lights : register(b1){ Lamp lamps[12]; };
cbuffer Surface : register(b2){ float3 tint; uint id; uint hasColor,hasNormal; float2 unused; };
Texture2D tex:register(t0);
Texture2D bump:register(t1);
SamplerState wrapSampler:register(s0);
struct Pixel { float4 clip:SV_Position; float3 pos:POSITION; float3 n:NORMAL; float2 uv:TEXCOORD; };
Pixel geometry(float3 p:POSITION,float3 n:NORMAL,float2 uv:TEXCOORD){
 Pixel o;
 float3 d=p-eye;
 float z=dot(d,forward);
 // Reversed infinite projection, near plane 8 game units.
 o.clip=float4(dot(d,right)*sx+ox*z,dot(d,up)*sy+oy*z,8,z);
 o.pos=p;o.n=n;o.uv=uv*(id==9409?8:id==9422?5:1);
 return o;
}
float3 tone(float3 x){
 x*=1.24;
 return sqrt(saturate(x*(2.08*x+.18)/(x*(2.05*x+.54)+.164)));
}
float3 safeUnit(float3 v){return v*rsqrt(max(dot(v,v),1e-15));}
float4 surface(Pixel p):SV_Target{
 if(!id)return float4(.041,.045,.044,1);
 float3 base=tint;
 if(hasColor)base*=tex.Sample(wrapSampler,p.uv).rgb;
 if(id==9680)return float4(base*1.7+float3(.19,.13,.06),1);
 if(id>=9413&&id<=9415)return float4(base*1.07+float3(.056,.045,.02),1);
 if(id==9347)return float4(base*float3(.66,1,.84),1);
 float3 v=eye-p.pos;
 if(id==9433)return float4(.52,.43,.32,.14);
 if(id==9087)return float4(.21,.23,.19,.26);
 if(p.pos.x>6780||length(v)>13600)
    return float4(lerp(float3(.79,.588,.32),base*float3(1.2,.99,.72),exp(-length(v)/54000)),1);
 float3 n=safeUnit(p.n);
 if(dot(n,v)<0)n=-n;
 if(hasNormal){
    float3 a=ddx(p.pos),b=ddy(p.pos);
    float2 x=ddx(p.uv),y=ddy(p.uv);
    float2 grad=bump.Sample(wrapSampler,p.uv).xy-.5;
    grad*=sign(x.x*y.y-y.x*x.y);
    n=safeUnit(n+.9*(grad.x*safeUnit(a*y.y-b*x.y)+grad.y*safeUnit(b*x.x-a*y.x)));
 }
 float3 intensity=float3(.18,.155,.13)*(1+.28*n.z);
 [unroll]for(int i=0;i<12;i++){
    Lamp l=lamps[i];
    float3 d=l.p-p.pos;
    float cut=saturate(1-length(d)/max(l.radius,1));
    intensity+=l.color*(saturate(dot(n,safeUnit(d)))*l.intensity*cut*cut*4);
 }
 float win=0;
 [unroll]for(int j=0;j<3;j++){
    float3 w=float3(6670,4549+1349*j,5500)-p.pos;
    float3 dir=safeUnit(w);
    win+=saturate(dir.x)*saturate(dot(n,dir))*1200000/(dot(w,w)+500000);
 }
 intensity+=float3(1,.823,.61)*(win*2.37+.11*saturate(n.x));
 float3 c=float3(4860,6200,6130)-p.pos;
 intensity+=float3(.21,.204,.172)*saturate(dot(safeUnit(c),n))/(1+dot(c,c)*.00000048);
 float3 t=float3(4669,8050,5036)-p.pos;
 intensity+=float3(.48,.283,.09)*saturate(dot(safeUnit(t),n))/(1+dot(t,t)*.0000025);
 float3 light=base*base*intensity;
 if(id==9428||id==9429||id==9409||id==9411){
    float r=saturate(reflect(-safeUnit(v),n).x);
    light+=float3(.88,.7,.46)*(.005+.04*pow(1-saturate(dot(safeUnit(v),n)),4))*(.12+1.76*r*r);
 }
 return float4(tone(light),1);
}
float4 full(uint i:SV_VertexID):SV_Position{
 return float4(i==1?3:-1,i==2?3:-1,0,1);
}
// Small contact shadows from the depth of this eye only. Symmetric taps
// suppress flat planes and fade across distant edges.
float4 shade(float4 pos:SV_Position):SV_Target{
 int2 p=int2(pos.xy);
 float3 color=tex.Load(int3(p,0)).rgb;
 float z=8/max(bump.Load(int3(p,0)).x,1.e-6);
 if(z>7200)return float4(color,1);
 uint w,h;bump.GetDimensions(w,h);
 float occlusion=0;
 [unroll]for(int i=0;i<6;i++){
    float a=i*2.4;
    float span=10+i*17;
    int2 delta=round(float2(cos(a)*sx*w,sin(a)*sy*h)*span/(2*z));
    float left=8/max(bump.Load(int3(p-delta,0)).x,1.e-6);
    float rightZ=8/max(bump.Load(int3(p+delta,0)).x,1.e-6);
    float2 d=z-float2(left,rightZ);
    float2 s=clamp(d/span,-1,1)*saturate(1-abs(d)/240);
    occlusion+=saturate(s.x+s.y-.04);
 }
 return float4(color*(1-.066*occlusion),1);
}
)";
}
