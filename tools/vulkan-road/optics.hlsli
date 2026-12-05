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
