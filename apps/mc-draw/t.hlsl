cbuffer Globals : register(b0) { float4 FogColor; float4 Size; float FogS, FogE, RdS, RdE; float2 AtlasSize; };
cbuffer Section : register(b1) { float2 Origin; float Z; float Visibility; int Start; int Cell; float Dist; float Shade; };
Buffer<uint4> Verts : register(t0);
Texture2D Atlas : register(t1);
Texture2D Sky : register(t2);
Texture2D<float> Mask : register(t3);
SamplerState S0 : register(s0);
struct V { float4 pos : SV_Position; float dist : D0; float4 col : COLOR0; float2 uv : TEXCOORD0; float vis : VIS0; };
V vs_terrain(uint id : SV_VertexID) {
  uint face = id >> 2, corner = id & 3;
  uint4 p = Verts.Load(Start + face);
  float2 c = float2(corner == 1 || corner == 2, corner >= 2);
  float2 px = float2(p.xy) + c * p.z;
  V o; float w = 5;
  float2 ndc = (Origin + px) * Size.zw * 2 - 1;
  o.pos = float4(ndc.x, -ndc.y, Z, 1) * w;
  o.dist = Dist; o.col = float4(Shade, Shade, Shade, 1);
  o.uv = (float2(Cell * 16, 0) + px / 4) / AtlasSize; o.vis = Visibility;
  return o;
}
float lin(float d, float s, float e) { if (d <= s) return 0; else if (d >= e) return 1; return (d - s) / (e - s); }
float4 ps_terrain(V i) : SV_Target {
#ifdef FULL
  float4 color = Atlas.SampleGrad(S0, i.uv, ddx(i.uv), ddy(i.uv)) * i.col;
#else
  float4 color = Atlas.Sample(S0, i.uv) * i.col;
#endif
#ifdef CUTOUT
  if (color.a < CUTOUT) discard;
#endif
#ifdef WATERMASK
  if (i.pos.z <= Mask.Load(int3(i.pos.xy, 0))) discard;
#endif
#ifdef FULL
  float env = lin(i.dist, FogS, FogE), rd = lin(i.dist, RdS, RdE);
  float envb = smoothstep(0.9, 1.0, env), fog = max(env, rd), bf = max(envb, rd);
  if (bf > 0 || i.vis < 1) {
    float3 bg = Sky.Load(int3(i.pos.xy, 0)).rgb;
    float3 target = lerp(FogColor.rgb, bg, bf);
    color.rgb = lerp(bg, lerp(color.rgb, target, fog), i.vis);
  } else color.rgb = lerp(color.rgb, FogColor.rgb, fog);
#endif
  return color;
}
struct T { float4 pos : SV_Position; float2 uv : TEXCOORD0; };
T vs_tri(uint id : SV_VertexID) { float2 p = float2((id << 1) & 2, id & 2) * 2 - 1; T o; o.pos = float4(p.x, -p.y, 0, 1); o.uv = p * 0.5 + 0.5; return o; }
float4 ps_skycopy(T i) : SV_Target { return Sky.Sample(S0, i.uv); }
float4 ps_skymake(T i) : SV_Target { return float4(0.4 + 0.3 * i.uv.y, 0.6 + 0.2 * i.uv.x, 1, 1); }
