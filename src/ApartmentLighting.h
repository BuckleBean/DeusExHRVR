#pragma once
namespace Apartment {
// Shadow and floor coverage are fixed in apartment coordinates. The three
// reflections use the corresponding eye's pose and asymmetric projection.
inline constexpr char roomLighting[]=R"(
cbuffer Camera : register(b0){
 float3 eye; float pad; float3 right; float sx; float3 up; float sy;
 float3 forward; float ox; float oy; float fade; float rays; float dim;
};
struct Lamp { float3 p; float radius; float3 color; float intensity; };
cbuffer Lights : register(b1){ Lamp lamps[12]; };
cbuffer Surface : register(b2){ float3 tint; uint id; uint hasColor,hasNormal; float2 unused; };
cbuffer PassData : register(b3){uint stage; float2 invsize; uint padPass;};
Texture2D tex:register(t0);
Texture2D bump:register(t1);
Texture2D<float> sun:register(t2);
Texture2D wood:register(t3);
Texture2D windowImage:register(t4);
Texture2D table:register(t5);
#ifdef ROOM_OPTIMIZE
Texture3D<uint> localLights:register(t6);
#endif
Texture2D<float> under:register(t8);
Texture2D contact:register(t9);
SamplerState wrapSampler:register(s0);
SamplerComparisonState compare:register(s1);
SamplerState clampSampler:register(s2);
struct Pixel { float4 clip:SV_Position; float3 pos:POSITION; float3 n:NORMAL; float2 uv:TEXCOORD; float cut:SV_ClipDistance; };
float3 projectSun(float3 p){
 float dx=6671-p.x;
 return float3(((p.yz+float2(-.37,.425)*dx)-float2(5680,5390))/float2(5400,-3220)+.5, dx/4850);
}
float4 shadowVS(float3 p:POSITION):SV_Position{
 float3 v=projectSun(p);return float4(2*v.x-1,1-2*v.y,v.z,1);
}
float2 footprint(float2 p){return (p-float2(2500,3750))/4608;}
float4 upwardVS(float3 p:POSITION):SV_Position{
 float2 uv=footprint(p.xy);
 return float4(2*uv.x-1,1-2*uv.y,(p.z-4406)/580,1);
}
// Integrate low obstructions above the carpet once, in room coordinates.
float4 occlude(float4 screen:SV_Position):SV_Target{
 float2 uv=screen.xy/1024;float cover=0;
 [loop]for(int i=0;i<64;i++){
  float phase=i*2.39996;
  float radius=1.5+124*pow((i+.5)/64,1.6);
  float d=580*under.SampleLevel(clampSampler,uv+float2(cos(phase),sin(phase))*(radius/4608),0);
  cover+=exp2(-d/(62+radius*.58));
 }
 return saturate(1.-.92*cover/64);
}
float3 mirrored(float3 p){
 if(stage==1)p.z=2*4393.1-p.z;
 if(stage==2)p.x=2*6670.9-p.x;
 if(stage==3)p.z=2*4529.2-p.z;
 return p;
}
Pixel geometry(float3 p:POSITION,float3 n:NORMAL,float2 uv:TEXCOORD){
 Pixel o;
 float3 d=mirrored(p)-eye;
 float z=dot(d,forward);
 o.clip=float4(dot(d,right)*sx+ox*z,dot(d,up)*sy+oy*z,8,z);
 o.pos=p;o.n=n;o.uv=uv*(id==9409?8:id==9422?5:1);
 o.cut=stage==1?p.z-4394:stage==2?6670-p.x:stage==3?p.z-4530:1;
 return o;
}
float3 tone(float3 x){
 x=max(0,x)*(dim?.91:1.24);
 return sqrt(saturate(x*(2.08*x+.18)/(x*(2.05*x+.54)+.164)));
}
float3 unit(float3 v){return v*rsqrt(max(dot(v,v),1e-15));}
float sunlight(float3 p,float3 n){
 float3 s=projectSun(p+n*1.6);
 if(any(s<=0)||any(s>=1))return 0;
 float z=s.z-.00052;
 float d=max(0,z-sun.SampleLevel(clampSampler,s.xy,0));
 if(stage)return sun.SampleCmpLevelZero(compare,s.xy,z);
 // Distance from blocker controls penumbra in the room's fixed light space.
 float2 r=(1.6+min(d*19,8))/float2(5400,3220);
 float a=0;
 [unroll]for(int i=0;i<12;i++){
  float angle=2.39996*i;
  float2 delta=float2(cos(angle),sin(angle))*sqrt((i+.5)/12)*r;
  a+=sun.SampleCmpLevelZero(compare,s.xy+delta,z);
 }
 return a/12;
}
float3 floorReflection(float2 uv){
 float3 c=0;
 [unroll]for(int k=0;k<7;k++)c+=wood.SampleLevel(clampSampler,uv+float2(cos(k*2.4)*.002,sin(k*2.4)*.005)*sqrt(k),0).rgb;
 return c/7;
}
float4 lighting(Pixel p){
 float2 screen=p.clip.xy*invsize;
 float3 P=p.pos;
 // The live UI sits in front, on its own XR quads. Only its warm glow
 // is reflected. No game picture or pointer is baked into the room.
 if(!id)return stage?float4(.52,.32,.085,1):float4(.041,.045,.044,1);
 float3 base=tint;
 if(hasColor)base*=tex.Sample(wrapSampler,p.uv).rgb;
 float3 v=mirrored(eye)-P;
 float dist=length(v);v=unit(v);
 float3 n=unit(p.n);if(dot(n,v)<0)n=-n;
 const float3 sunDir=normalize(float3(1,-.37,.425));
 float alignment=saturate(dot(-v,sunDir));
 if(id==9680)return float4(base*1.65+float3(.215,.14,.063)+pow(alignment,48)*float3(.73,.49,.195),1);
 if(id>=9413&&id<=9415)return float4(base*1.12+float3(.09,.06,.026),1);
 if(id==9347)return float4(base*float3(.66,1,.84),1);
 if(id==9433){
  float f=pow(1-saturate(abs(v.x)),4);
  if(!stage&&P.x>6600){
   float3 reflected=windowImage.SampleLevel(clampSampler,screen,0).rgb;
   return float4(reflected*1.08+float3(.08,.071,.05),.15+.38*f);
  }
  return float4(.54,.39,.205,.07);
 }
 if(id==9087){
  if(!stage&&P.z<4531&&P.z>4520&&P.x>4400){
   float3 reflected=table.SampleLevel(clampSampler,screen,0).rgb;
   float f=pow(1-saturate(abs(v.z)),3);
   return float4(reflected*.91+float3(.021,.029,.021),.25+.50*f);
  }
  return float4(.29,.26,.2,.18);
 }
 if(P.x>6780||dist>13600){
  float3 city=lerp(float3(.92,.665,.33),base*float3(1.1,.94,.72),exp(-dist/46000));
  return float4(city*(dim?1.14:1.)+pow(alignment,28)*float3(.28,.17,.061),1);
 }
 float3 geom=n;
 if(hasNormal){
    float3 a=ddx(P),b=ddy(P);
    float2 x=ddx(p.uv),y=ddy(p.uv);
    float2 grad=bump.Sample(wrapSampler,p.uv).xy-.5;
    grad*=sign(x.x*y.y-y.x*x.y);
    n=unit(n+.81*(grad.x*unit(a*y.y-b*x.y)+grad.y*unit(b*x.x-a*y.x)));
 }
 float3 intensity=(dim?float3(.032,.029,.024):float3(.122,.113,.104))*(1+.31*n.z);
#ifdef ROOM_OPTIMIZE
 // LampGrid uses 160-unit cells. Outside the grid keep every lamp.
 int3 cell=(int3)floor((P-float3(-1600,0,1800))/160);
 uint pending=all(cell>=0)&&all(cell<int3(64,64,32))?localLights.Load(int4(cell,0)):0xfff;
 [loop]while(pending){
    uint i=firstbitlow(pending);
    pending&=pending-1;
#else
 [unroll]for(int i=0;i<12;i++){
#endif
    Lamp l=lamps[i];
    float3 d=l.p-P;
    float cut=saturate(1-length(d)/max(l.radius,1));
    intensity+=l.color*(saturate(dot(n,unit(d)))*l.intensity*cut*cut*(dim?1.38:3.4));
 }
 float win=0,glint=0;
 [unroll]for(int j=0;j<3;j++){
    float3 w=float3(6670,4549+1349*j,5500)-P;
    float3 dir=unit(w);
    float solid=saturate(dir.x)*1200000/(dot(w,w)+500000);
    win+=saturate(dot(n,dir))*solid;
    glint+=pow(saturate(dot(n,unit(dir+v))),32)*solid;
 }
 intensity+=float3(1,.822,.655)*(win*(dim?.30:1.52)+(dim?.012:.08)*saturate(n.x));
 float3 c=float3(4860,6200,6130)-P;
 intensity+=(dim?float3(.032,.027,.021):float3(.155,.135,.125))*saturate(dot(unit(c),n))/(1+dot(c,c)*.00000048);
 float3 t=float3(4669,8050,5036)-P;
 intensity+=(dim?float3(.28,.135,.027):float3(.60,.285,.065))*saturate(dot(unit(t),n))/(1+dot(t,t)*.00000225);
 if(P.z<4406&&geom.z>.7)intensity*=contact.SampleLevel(clampSampler,footprint(P.xy),0).r;
 float sunAmt=sunlight(P,geom);
 float3 gold=float3(1,.60,.252);
 intensity+=gold*(sunAmt*(dim?2.6:4.7)*saturate(dot(n,sunDir)));
 // A soft bounced contribution from sunlit wood, and warm window specular.
 intensity+=(dim?float3(.017,.011,.005):float3(.090,.048,.023))*(1-saturate(n.z))*saturate(1-(P.z-4380)/1480);
 float3 light=base*base*intensity;
 float shine=(id==9409?.095:id==9411?.05:id==9428||id==9429?.012:.018);
 light+=shine*((dim?.39:1.)*glint*float3(1,.76,.48)+4*sunAmt*gold*pow(saturate(dot(n,unit(sunDir+v))),48));
 if(id==9409&&P.z<4440&&!stage){
   float2 offset=(n-geom).xy*.016;
   float3 ref=floorReflection(screen+offset);
   float f=pow(1-saturate(dot(geom,v)),3);
   light+=ref*ref*(dim?.043+.13*f:.07+.19*f);
 }
 float3 outRGB=tone(light);
 float veil=(1-exp(-dist/16000))*(dim?.067+.15*alignment*alignment:.23+.64*alignment*alignment);
 return float4(lerp(outRGB,float3(1,.73,.36),veil),1);
}
// Integral of light density over the intersection of a view ray
// with the three openings projected along the static sunlight direction.
float densityIntegral(float2 bounds,float start,float rate){
 float2 x=saturate(start+bounds*rate);
 return max(0,bounds.y-bounds.x)*(x.x*x.x+x.y*x.y+x.x*x.y)*(1./3);
}
float2 clipRay(float2 ab,float origin,float invRate,float width){
 float center=-origin*invRate;
 float span=width*abs(invRate);
 return float2(max(ab.x,center-span),min(ab.y,center+span));
}
// Clamp nearly parallel directions before clipping the ray to each pane.
float2 safeInverse(float2 v){
 return rcp(v+float2(abs(v.x)<1e-6?2e-6:0,abs(v.y)<1e-6?2e-6:0));
}
float3 windowRays(float3 c,float3 pos){
 float3 ray=pos-eye;
 float len=length(ray);ray=unit(ray);
 float through=min(min(len,4800),max(0,6670.88-eye.x)/max(.0001,ray.x));
 float first=ray.x>0?max(0,(4070-eye.x)/ray.x):0;
 if(ray.x<0)through=min(through,max(0,eye.x-4070)/-ray.x);
 if(through<=first)return c;
 float2 o=eye.yz+float2(-.37,.425)*(6670.88-eye.x);
 float2 d=ray.yz+float2(.37,-.425)*ray.x;
 // Use the same projected sunlight direction as the room shadow map.
 float2 inv=safeInverse(d);
 float2 slants=safeInverse(float2(d.y+d.x,d.y-d.x));
 float2 diag=safeInverse(float2(d.y-1.32*d.x,d.y+1.32*d.x));
 float start=(eye.x-4070)/2600,rate=ray.x/2600;
 // Three window openings at x=6670.88. Approximate the arches with
 // diagonal cuts and subtract the horizontal, vertical and slanted bars.
 float2 slab=clipRay(float2(first,through),o.y-5451,inv.y,760);
#ifdef ROOM_OPTIMIZE
 // Empty intervals integrate to zero, including their bars and arch cuts.
 [branch] if(slab.y<=slab.x)return c;
#endif
 float2 horizontal=clipRay(slab,o.y-5810,inv.y,23);
 float toward=saturate(dot(ray,normalize(float3(1,-.37,.425))));
 float amount=0;
 [unroll]for(int w=0;w<3;w++){
  float dy=o.x-(w==0?4548.73:w==1?5897.58:7264.65);
  float2 b=clipRay(slab,dy,inv.x,413);
#ifdef ROOM_OPTIMIZE
  [branch] if(b.y<=b.x)continue;
#endif
  b=clipRay(b,o.y+dy-5080,slants.x,1315);
  b=clipRay(b,o.y-dy-5080,slants.y,1315);
#ifdef ROOM_OPTIMIZE
  [branch] if(b.y<=b.x)continue;
#endif
  float2 below=clipRay(b,o.y-5240,inv.y,570);
  float2 above=clipRay(b,o.y-6010,inv.y,200);
  float2 vertical=clipRay(below,dy,inv.x,18);
  float2 leftBar=clipRay(above,o.y-5810-1.32*dy,diag.x,25);
  float2 rightBar=clipRay(above,o.y-5810+1.32*dy,diag.y,25);
  float2 across=clipRay(horizontal,dy,inv.x,413);
  // Light softens around the narrow frame.
  amount+=max(0,densityIntegral(b,start,rate)-.83*densityIntegral(vertical,start,rate)-.84*densityIntegral(across,start,rate)
           -.9*(densityIntegral(leftBar,start,rate)+densityIntegral(rightBar,start,rate)));
 }
 amount=amount*(.00018+.00052*pow(toward,6));
 float3 amber=float3(1,.775,.40);
 return lerp(c,amber,1-exp(-amount));
}
[earlydepthstencil]
float4 surface(Pixel p):SV_Target{
 float4 lit=lighting(p);
 if(!stage){
   // Stop at visible geometry. Skip reflected scenes and the TV surface.
   [branch] if(rays&&id)lit.rgb=windowRays(lit.rgb,p.pos);
   lit.rgb*=fade;
 }
 return lit;
}
)";
}
