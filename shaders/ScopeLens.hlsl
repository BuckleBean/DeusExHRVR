// Lens scope (ScopeLensDraw.h): the gun's scope picture drawn as a round lens into one
// eye of the headset image. The mapping mirrors ScopeLens::LensUv (src/ScopeLens.h).
// Compiled into src/ScopeLensBlobs.h with fxc /T vs_4_0 /E VS and /T ps_4_0 /E PS (/O3).
Texture2D picture:register(t0);
SamplerState smooth:register(s0);
cbuffer Lens:register(b0) {
    float4 row0,row1,row2; // eye axes to scope axes
    float4 tangents;       // the eye image's left, right, up, down tangents
    float4 lens;           // x tangent of the lens's half angle, y picture scale, z screen half height (0 = round)
    float4 window;         // eyepiece centre from this eye in scope axes, w radius (0 = none)
    float4 area;           // x first row of this eye in the image, y width, z height
};
float4 VS(uint id:SV_VertexID):SV_POSITION {
    float2 p=float2((id<<1)&2,id&2);
    return float4(p*float2(2,-2)+float2(-1,1),0,1);
}
float4 PS(float4 position:SV_POSITION):SV_TARGET {
    float u=position.x/area.y,v=(position.y-area.x)/area.z;
    float3 d=float3(lerp(tangents.x,tangents.y,u),lerp(tangents.z,tangents.w,v),-1);
    float3 s=float3(dot(row0.xyz,d),dot(row1.xyz,d),dot(row2.xyz,d));
    if(!(s.z<0))discard;
    float2 t=s.xy/-s.z;
    float edge;
    if(window.w>0) {
        // The eyepiece's disc: where this eye's ray crosses its plane (ScopeLens::LensUv).
        if(!(window.z<0))discard;
        float2 h=(window.z/s.z)*s.xy-window.xy;
        if(lens.z>0) {
            // A flat screen (the rocket launcher's sight): the picture laid on the rectangle.
            edge=max(abs(h.x)/window.w,abs(h.y)/lens.z);
            if(!(edge<=1))discard;
            float most=max(window.w,lens.z);
            float3 c=picture.SampleLevel(smooth,float2(.5+.5*h.x/most,.5-.5*h.y/most),0).rgb;
            c*=1-smoothstep(.97,1,edge);
            return float4(c,1);
        }
        edge=length(h)/window.w;
    } else {
        edge=length(t)/lens.x;
    }
    if(!(edge<=1))discard;
    float2 uv=float2(.5+.5*t.x*lens.y,.5-.5*t.y*lens.y);
    float3 c=picture.SampleLevel(smooth,uv,0).rgb; // past the picture's edge: border, black
    c*=1-smoothstep(.9,1,edge); // darkened rim
    return float4(c,1);
}
