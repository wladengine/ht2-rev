// Five float4 attributes are shared by the authored and refined triangle
// streams.
struct Vertex {
  float4 clip : TEXCOORD0;
  float4 worldLayer : TEXCOORD1;
  float4 normalRed : TEXCOORD2;
  float4 uvRG : TEXCOORD3;
  float4 blueGB : TEXCOORD4;
};
struct Pixel {
  float4 pos : SV_Position;
  float4 worldLayer : TEXCOORD0;
  float4 normalRed : TEXCOORD1;
  float4 uvRG : TEXCOORD2;
  float4 blueGB : TEXCOORD3;
};
[[vk::binding(0, 1)]] cbuffer Camera {
  row_major float4x4 worldToClip;
  uint projectFromWorld;
};
Pixel vs(Vertex v) {
  Pixel p;
  p.pos =
      projectFromWorld ? mul(float4(v.worldLayer.xyz, 1), worldToClip) : v.clip;
  p.worldLayer = v.worldLayer;
  p.normalRed = v.normalRed;
  p.uvRG = v.uvRG;
  p.blueGB = v.blueGB;
  return p;
}
[[vk::binding(0, 2)]] StructuredBuffer<float4> nodes;
[[vk::binding(1, 2)]] StructuredBuffer<float4> tris;
[[vk::binding(2, 2)]] StructuredBuffer<uint> atlas;
struct Lamp {
  float4 posRange, right, forward, up, rgb;
};
[[vk::binding(0, 3)]] cbuffer Frame {
  Lamp lamps[2];
  uint mode, nodeCount, shadows, textured;
};
// Stackless walk. lo.w skips the entire subtree and hi.w counts leaf triangles.
bool blocked(float3 origin, float3 end) {
  float3 dir = end + float3(0, 0, .045) - origin;
  float3 inv = 1.0 / (max(abs(dir), 1e-8) * float3(dir.x < 0 ? -1 : 1,
                                                   dir.y < 0 ? -1 : 1,
                                                   dir.z < 0 ? -1 : 1));
  for (uint n = 0; n < nodeCount;) {
    float4 lo = nodes[3 * n], hi = nodes[3 * n + 1];
    float3 a = (lo.xyz - origin) * inv, b = (hi.xyz - origin) * inv,
           mn = min(a, b), mx = max(a, b);
    if (max(0, max(mn.x, max(mn.y, mn.z))) >
        min(1, min(mx.x, min(mx.y, mx.z)))) {
      n = uint(lo.w);
      continue;
    }
    uint first = uint(nodes[3 * n + 2].x);
    for (uint j = first; j < first + uint(hi.w); ++j) {
      float3 t = tris[j * 3].xyz, e1 = tris[j * 3 + 1].xyz - t,
             e2 = tris[j * 3 + 2].xyz - t;
      float3 p = cross(dir, e2), d = origin - t, q = cross(d, e1);
      float det = dot(e1, p);
      if (abs(det) < 1e-7)
        continue;
      float u = dot(d, p) / det, v = dot(dir, q) / det, dist = dot(e2, q) / det;
      if (u >= 0 && v >= 0 && u + v <= 1 && dist > 0 && dist < 1)
        return true;
    }
    ++n;
  }
  return false;
}
// Halogen profile sampled from the same table as src/common/headlamp_optics.h.
float dipped(float side, float up) {
  static const float horizontal[] = {-.55f,  -.175f, -.0875f, 0.f,
                                     .0524f, .0875f, .175f,   .55f};
  static const float vertical[] = {-.55f, -.14f, -.035f, -.00873f,
                                   0.f,   .018f, .07f,   .18f};
  static const float dipped[8][8] = {
      {0, 0, 0, 0, 0, 0, 0, 0},
      {0, .18f, .36f, .50f, .52f, .44f, .23f, 0},
      {0, .25f, .52f, .82f, 1, .89f, .40f, 0},
      {0, .041f, .069f, .117f, .922f, .544f, .141f, 0},
      {0, .021f, .030f, .045f, .177f, .362f, .118f, 0},
      {0, .010f, .017f, .023f, .030f, .038f, .029f, 0},
      {0, .002f, .006f, .010f, .009f, .009f, .005f, 0},
      {0, 0, 0, 0, 0, 0, 0, 0}};
  if (!(side > horizontal[0] && side < horizontal[7] && up > vertical[0] &&
        up < vertical[7]))
    return 0;
  int x = 0, y = 0;
  while (side > horizontal[x + 1])
    ++x;
  while (up > vertical[y + 1])
    ++y;
  const float u = (side - horizontal[x]) / (horizontal[x + 1] - horizontal[x]);
  const float v = (up - vertical[y]) / (vertical[y + 1] - vertical[y]);
  const float bottom = dipped[y][x] + u * (dipped[y][x + 1] - dipped[y][x]);
  const float top =
      dipped[y + 1][x] + u * (dipped[y + 1][x + 1] - dipped[y + 1][x]);
  return bottom + v * (top - bottom);
}
float3 light(Lamp l, float3 p, float3 norm) {
  float3 r = p - l.posRange.xyz;
  float d = length(r), f = dot(r, l.forward.xyz);
  if (f <= 0 || d > l.posRange.w || d < 1e-5)
    return 0;
  float side = dot(r, l.right.xyz) / f, up = dot(r, l.up.xyz) / f;
  float core = max(0, 1 - side * side * 95 - (up + .018) * (up + .018) * 280),
        fill = max(0, 1 - side * side * 10 - (up + .06) * (up + .06) * 28);
  float beam = (.82 * core * core + .28 * fill * fill) / (1 + .0006 * d * d);
  if (d * d * .0018 <= l.posRange.w * l.posRange.w * .0006)
    beam += dipped(side, up) * (4 * 1.65 / 5) / (1 + .0018 * d * d);
  float lambert = max(0, dot(norm, -r / d));
  if (beam * lambert <= 0 || (shadows && blocked(l.posRange.xyz, p)))
    return 0;
  return beam * lambert * l.rgb.rgb;
}
float3 texel(int2 ij, int layer) {
  uint c = atlas[layer * 16384 + ((ij.y & 127) * 128) + (ij.x & 127)];
  return float3(c & 255, (c >> 8) & 255, (c >> 16) & 255) / 255.;
}
float4 ps(Pixel p) : SV_Target {
  float3 rgb = float3(p.uvRG.zw, p.blueGB.x);
  if (mode != 0) {
    float3 material = float3(p.normalRed.w, p.blueGB.yz);
    rgb = saturate(material *
                   (light(lamps[0], p.worldLayer.xyz, p.normalRed.xyz) +
                    light(lamps[1], p.worldLayer.xyz, p.normalRed.xyz)));
  }
  if (textured) {
    float2 uv = p.uvRG.xy * 128 - .5;
    int2 ij = int2(floor(uv));
    float2 f = frac(uv);
    int layer = int(round(p.worldLayer.w));
    rgb *= lerp(lerp(texel(ij, layer), texel(ij + int2(1, 0), layer), f.x),
                lerp(texel(ij + int2(0, 1), layer), texel(ij + 1, layer), f.x),
                f.y);
  }
  return float4(rgb, 1);
}
