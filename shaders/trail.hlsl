Texture2D GuiTexture : register(t0);
SamplerState Sampler : register(s0);

cbuffer resdata : register(b0) {
  float4x4 camera;
  float4x4 persp;
  float4 charpos;
  float4 data;
  float4 color;
  float2 nearFarFades;
  float fadeOutBubble;
  float width;
  float uvScale;
  float width2d;
}

float rayspheredepth(float3 o, float3 d) {
  if (fadeOutBubble == 0) return 1;
  float4 c = mul(camera, charpos + float4(0, 1, 0, 0));
  c /= c.w;
  float r = 2.00;
  float3 oc = o - c.xyz;
  float discriminant = dot(oc, d) * dot(oc, d) - (dot(oc, oc) - r * r);
  if (discriminant < 0) return 1;
  float t1 = -dot(d, oc) - sqrt(discriminant);
  float t2 = -dot(d, oc) + sqrt(discriminant);
  return saturate(1 - abs(t2 - t1) / r / 2.0);
}

struct VSIN {
  float4 Position : POSITIONT;
  float2 UV : TEXCOORD0;
  float4 Pos2 : TEXCOORD1;
  float4 Color : COLOR0;
};

struct VSOUT {
  float4 Position : SV_POSITION;
  float2 UV : TEXCOORD0;
  float4 Color : COLOR0;
  float4 p : TEXCOORD1;
};

VSOUT vsmain(VSIN x) {
  VSOUT k;
  k.p = k.Position = mul(camera, (x.Position - x.Pos2) * width + x.Pos2);
  k.p /= k.p.w;
  float4 p2 = mul(camera, x.Pos2);
  p2 /= p2.w;
  k.Position = mul(persp, (k.Position - p2) * width2d + p2);
  k.UV = float2(x.UV.x, x.UV.y * uvScale);
  k.Color = x.Color;
  k.p /= k.p.w;
  return k;
}

float4 psmain(VSOUT x) : SV_TARGET0 {
  float farFade =
      saturate(1.0 - (x.p.z - nearFarFades.x) / (nearFarFades.y - nearFarFades.x));
  float a = rayspheredepth(0, normalize(x.p.xyz));
  a *= farFade;
  return x.Color * GuiTexture.Sample(Sampler, x.UV + float2(0, data.x)) *
         color * float4(1, 1, 1, a);
}
