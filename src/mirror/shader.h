// Compiled when the window opens (Engine::open). clang-format leaves the text alone.
#pragma once

static const char *kShader = R"(
cbuffer C : register(b0) {
  float4 r0, r1, r2; // turn from the shown view to the head
  float4 g;          // tangents of the game's picture
  float4 v;          // tangents of the view, flags
};

Texture2D t : register(t0);
SamplerState s : register(s0);

struct O {
  float4 p : SV_Position;
  float2 u : T;
};

O vs(uint i : SV_VertexID) {
  O o;
  float2 q = float2(i & 1, i >> 1);
  o.u = q;
  o.p = float4(q.x * 2 - 1, 1 - q.y * 2, 0, 1);
  return o;
}

// light to sRGB and back
float3 enc(float3 c) {
  c = saturate(c);
  return c < .0031308 ? c * 12.92 : 1.055 * pow(max(c, 1e-6), 1 / 2.4) - .055;
}

float3 dec(float3 c) { return c < .04045 ? c / 12.92 : pow(max((c + .055) / 1.055, 1e-6), 2.4); }

// SteamVR's mirror into a smaller picture, four samples a pixel
float4 take(O i) : SV_Target {
  float2 d = float2(ddx(i.u.x), ddy(i.u.y)) * .25;
  float3 c = 0;
  for (int k = 0; k < 4; k++) {
    float3 a = t.SampleLevel(s, i.u + d * float2(k & 1 ? 1 : -1, k & 2 ? 1 : -1), 0).rgb;
    c += v.z > 0 ? a : dec(a);
  }
  return float4(c / 4, 1);
}

// a tiny grey picture of the middle, to tell which record belongs to it
float tiny(O i) : SV_Target {
  float a = 0;
  for (int y = 0; y < 4; y++)
    for (int x = 0; x < 4; x++) {
      float2 q = (i.u - .5) * 1.2 + (float2(x, y) - 1.5) / 4 * (1.2 / 192);
      a += dot(enc(t.SampleLevel(s, float2((q.x - g.x) / (g.y - g.x), (q.y - g.z) / (g.w - g.z)), 0).rgb),
               float3(.3, .6, .1));
    }
  return a / 16;
}

// the game's picture as the steady camera sees it, black outside
float3 look(float2 u) {
  float3 a = float3((u.x * 2 - 1) * v.x, (1 - u.y * 2) * v.y, -1),
         d = float3(dot(r0.xyz, a), dot(r1.xyz, a), dot(r2.xyz, a));
  float2 q = float2(d.x, -d.y) / max(-d.z, .01), p = float2((q.x - g.x) / (g.y - g.x), (q.y - g.z) / (g.w - g.z));
  return any(abs(p - .5) > .5) || d.z > 0 ? 0 : enc(t.SampleLevel(s, p, 0).rgb);
}

// for the window
float4 show(O i) : SV_Target { return float4(look(i.u), 1); }

// for the video: brightness and colour apart (NV12, BT.709)
float luma(O i) : SV_Target { return (16 + 219 * dot(look(i.u), float3(.2126, .7152, .0722))) / 255; }

float2 chroma(O i) : SV_Target {
  float3 c = look(i.u);
  float y = dot(c, float3(.2126, .7152, .0722));
  return (128 + 224 * float2((c.b - y) / 1.8556, (c.r - y) / 1.5748)) / 255;
}
)";
