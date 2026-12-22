// Render directly to each half of the headset pair. The source is the
// game's square shop movie, covering the complete 16:9 display.
cbuffer Panel : register(b0) {
    row_major float4x4 clip;
    float4 depthUV;
    float4 depthRange;
};
Texture2D<float4> movie : register(t0);
Texture2D<float> player : register(t1);
SamplerState linearClamp : register(s0);
struct Vertex {float4 pos : SV_Position; float2 uv : TEXCOORD0;};
Vertex VS(uint id : SV_VertexID) {
    Vertex v;
    v.uv=float2(id&1,id>>1);
    v.pos=mul(float4(2*v.uv.x-1,1-2*v.uv.y,0,1),clip);
    return v;
}
float4 PS(Vertex v) : SV_Target {
    if(depthRange.w>0) {
        int2 xy=int2(v.pos.xy*depthUV.xy+depthUV.zw);
        // SV_Position.w is reciprocal eye distance in metres. Give the
        // contacting finger a quarter inch for the rendered fingertip.
        float z=depthRange.x+depthRange.y/(1/v.pos.w+.00635);
        if(player.Load(int3(xy,0))<z)discard;
    }
    return float4(movie.SampleLevel(linearClamp,v.uv,0).rgb,1);
}
