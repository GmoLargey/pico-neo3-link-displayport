// The last step before the panel: sharpening and colours, for both eyes in one pass. Built into picture_shader.h by
// tools/shader.sh. The sharpening follows AMD FidelityFX CAS (MIT licence, see THIRD-PARTY.txt): the stronger the
// contrast already is around a pixel, the less it adds.
Texture2D<float4> picture : register(t0);

// eye: height of one eye's picture, the panel stands upright with the eyes above each other
cbuffer Values : register(b0) {
  float sharpness, brightness, contrast, saturation, vibrance;
  int width, eye, unused;
};

float4 vs(uint n : SV_VertexID) : SV_Position { return float4(n == 1 ? 3 : -1, n == 2 ? -3 : 1, 0, 1); }

float4 ps(float4 at : SV_Position) : SV_Target {
  int2 p = (int2)at.xy;
  int top = p.y < eye ? 0 : eye;
  int2 lo = int2(0, top), hi = int2(width - 1, top + eye - 1); // the eyes do not mix
#define AT(x, y) load(clamp(p + int2(x, y), lo, hi))
#define load(q) (picture.Load(int3(q, 0)).rgb)
  float3 e = AT(0, 0);
  if (sharpness > 0) { // in linear light, where squares are close enough
    float3 a = AT(-1, -1), b = AT(0, -1), c = AT(1, -1), d = AT(-1, 0), f = AT(1, 0), g = AT(-1, 1), h = AT(0, 1),
           i = AT(1, 1);
    e *= e;
    a *= a;
    b *= b;
    c *= c;
    d *= d;
    f *= f;
    g *= g;
    h *= h;
    i *= i;
    float3 n = min(min(min(d, e), min(f, b)), h), x = max(max(max(d, e), max(f, b)), h);
    n += min(n, min(min(a, c), min(g, i)));
    x += max(x, max(max(a, c), max(g, i)));
    float3 w = sqrt(saturate(min(n, 2 - x) / max(x, 1e-5))) * (-1 / lerp(8, 5, sharpness));
    e = saturate(((b + d + f + h) * w + e) / (1 + 4 * w));
    e = sqrt(e);
  }
  e = saturate(e * sqrt(brightness));
  e = (e - 0.5) * contrast + 0.5;
  float grey = dot(e, float3(0.2126, 0.7152, 0.0722)),
        strong = saturate(max(e.r, max(e.g, e.b)) - min(e.r, min(e.g, e.b)));
  return float4(saturate(lerp(grey.xxx, e, saturation * (1 + vibrance * (1 - strong)))),
                1); // vibrance: mostly the colours that are still pale
}
