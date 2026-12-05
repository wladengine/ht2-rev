
struct Lamp {
  float4 posRange, right, forward, up, rgb, attenuation;
};
struct DeviceLamp { float4 position, direction, diffuse, ambient, attenuation, cone; };
[[vk::binding(0, 0)]] cbuffer Frame {
  row_major float4x4 worldView;
  row_major float4x4 projection;
  Lamp lamps[2];
  float4 material;
  uint nodeCount;
  float fogStart, fogEnd, framePadding;
  float4 baseAmbient, materialAmbient, fogColor, detailFactor;
  DeviceLamp deviceLights[8];
};
[[vk::binding(1, 0)]] StructuredBuffer<float4> nodes;
[[vk::binding(2, 0)]] StructuredBuffer<float4> tris;
[[vk::binding(3, 0)]] Texture2D baseTex;
[[vk::binding(4, 0)]] SamplerState baseSample;
[[vk::binding(5, 0)]] Texture2D<float> shadowDepth;
struct ShadowPush { uint lamp; };
[[vk::push_constant]] ConstantBuffer<ShadowPush> shadowDraw;

// Positive Vulkan viewport height in the atlas. Both passes use the same
// orientation. Infinite far plane and a 10 cm near plane in lamp space.
float4 lampClip(Lamp lamp, float3 worldPoint) {
  float3 offset = worldPoint - lamp.posRange.xyz;
  float forward = dot(offset, lamp.forward.xyz);
  return float4(dot(offset, lamp.right.xyz) / .75,
                dot(offset, lamp.up.xyz) / .65, forward - .1, forward);
}
float4 shadowVs(float3 worldPoint : POSITION) : SV_Position {
  return lampClip(lamps[shadowDraw.lamp], worldPoint);
}
float mapSample(Lamp lamp, float3 receiver, float3 planeNormal, out float nearby) {
  nearby = 0;
  float4 clip = lampClip(lamp, receiver + float3(0, 0, .045));
  if (clip.z <= 0) return 1;
  float3 ndc = clip.xyz / clip.w;
  if (any(abs(ndc.xy) >= 1)) return 1;
  uint width, size;
  shadowDepth.GetDimensions(width, size);
  float2 pixel = (ndc.xy * .5 + .5) * size - .5;
  int2 first = int2(floor(pixel));
  float2 mix = frac(pixel);
  int tile = int(lamp.attenuation.w) - 1;
  // Project the same receiver plane to each filter tap. At a grazing
  // angle even adjacent depth samples can be several metres apart.
  float3 offset = receiver + float3(0, 0, .045) - lamp.posRange.xyz;
  float planeDistance = dot(planeNormal, offset);
  float2 depthGradient = 0;
  if (abs(planeDistance) > 1e-8)
    depthGradient = (-.2 / (size * planeDistance)) *
      float2(.75 * dot(planeNormal, lamp.right.xyz),
             .65 * dot(planeNormal, lamp.up.xyz));
  float visibility = 0;
  [unroll] for (int y=0; y<2; ++y) {
    [unroll] for (int x=0; x<2; ++x) {
      int2 texel = clamp(first + int2(x,y), 0, int(size)-1);
      float reference = ndc.z + dot(depthGradient, float2(texel) - pixel);
      texel.x += tile * int(size);
      float depth = shadowDepth.Load(int3(texel,0));
      float weight = (x ? mix.x : 1-mix.x) * (y ? mix.y : 1-mix.y);
      if (reference <= depth + .000001)
        visibility += weight;
      else {
        // Invert the infinite-far lamp projection. Only local blockers
        // may contribute to the softening budget of this receiver.
        float gap = abs(clip.w - .1 / max(1-depth, 1e-7));
        nearby += weight * (1-smoothstep(5,9,gap));
      }
    }
  }
  return visibility;
}
struct Pixel {
  float4 pos : SV_Position;
  float3 world : TEXCOORD0;
  float3 normal : TEXCOORD1;
  float2 uv : TEXCOORD2;
  float depth : TEXCOORD3;
};
// Match DXVK's D3D9 fixed-function vertex shader. Both passes test against
// the same depth buffer, so the order and rounding of each operation matter.
float4 fixedFunctionTransform(float4 position, float4x4 transform) {
  precise float4 value = position.x * transform[0];
  value = mad(position.y, transform[1], value);
  value = mad(position.z, transform[2], value);
  return mad(position.w, transform[3], value);
}

Pixel vs(float3 w : POSITION, float3 n : NORMAL, float2 uv : TEXCOORD0,
         float3 local : TEXCOORD1) {
  Pixel p;
  p.pos = fixedFunctionTransform(fixedFunctionTransform(float4(local, 1), worldView), projection);
  p.depth = p.pos.w;
  p.world = w;
  p.normal = n;
  p.uv = uv;
  return p;
}
// Stackless walk. lo.w skips the entire subtree and hi.w counts leaf triangles.
#include "optics.hlsli"
// A shallow fold can cast a hard stripe across an upward facing slope.
// Sample a vertical footprint, keeping distant blockers opaque and
// leaving the exact-ray reference and fully lit receivers untouched.
float mapVisibility(Lamp l, float3 p, float3 planeNormal) {
  float nearby;
  float visibility = mapSample(l,p,planeNormal,nearby);
  float up = abs(planeNormal.z) * rsqrt(max(dot(planeNormal,planeNormal),1e-20));
  float weight = smoothstep(.75,.90,up);
  if (nearby<=0 || weight<=0) return visibility;
  float sum = visibility;
  [loop] for (int i=1;i<=8;++i) {
    float unused;
    sum += mapSample(l,p+float3(0,0,.04*i),planeNormal,unused);
  }
  return visibility + weight * min(nearby,max(0,sum/9-visibility));
}

float3 light(Lamp l, float3 p, float3 norm, float3 planeNormal) {
  float3 r = p - l.posRange.xyz;
  float d = length(r), f = dot(r, l.forward.xyz);
  if (f <= 0 || d > l.posRange.w || d < 1e-5)
    return 0;
  float side = dot(r, l.right.xyz) / f * l.right.w, up = dot(r, l.up.xyz) / f;
  float core = max(0, 1 - side * side * 95 - (up + .018) * (up + .018) * 280),
        fill = max(0, 1 - side * side * 10 - (up + .06) * (up + .06) * 28);
  float attenuation =
      l.attenuation.x + d * (l.attenuation.y + d * l.attenuation.z);
  if (attenuation <= 0)
    return 0;
  bool high = l.forward.w == 2;
  float beam =
      (high ? .82 * core * core + .28 * fill * fill : dipped(side, up)) /
      attenuation;
  if (high && l.up.w > 0 &&
      d * d * .0018 <= l.posRange.w * l.posRange.w * .0006)
    beam += dipped(side, up) * l.up.w / (1 + d * d * .0018);
  float lambert = max(0, dot(norm, -r / d));
  if (beam * lambert <= 0)
    return 0;
  float visibility = 1;
#ifndef HT2_VK_AUDIT_SHADOW_MAPS
  if (nodeCount)
    visibility = l.attenuation.w > 0 ? mapVisibility(l,p,planeNormal)
                                    : (blocked(l.posRange.xyz,p) ? 0 : 1);
#endif
  return visibility * beam * lambert * l.rgb.rgb;
}

float4 ps(Pixel p) : SV_Target {
  float3 planeNormal = cross(ddx(p.world), ddy(p.world));
#ifdef HT2_VK_AUDIT_SHADOW_MAPS
  // Restrict the comparison to receivers illuminated by both working lamps.
  if (!nodeCount || lamps[0].attenuation.w <= 0 || lamps[1].attenuation.w <= 0)
    discard;
  if (!any(light(lamps[0],p.world,p.normal,planeNormal)>0) ||
      !any(light(lamps[1],p.world,p.normal,planeNormal)>0))
    discard;
  float exact0 = blocked(lamps[0].posRange.xyz,p.world) ? 0 : 1;
  float exact1 = blocked(lamps[1].posRange.xyz,p.world) ? 0 : 1;
  return float4((1+2*exact0+4*exact1)/8, mapVisibility(lamps[0],p.world,planeNormal),
                mapVisibility(lamps[1],p.world,planeNormal), 1);
#else
  float3 rgb =
      light(lamps[0], p.world, p.normal, planeNormal) + light(lamps[1], p.world, p.normal, planeNormal);
  float4 texel=baseTex.Sample(baseSample,p.uv);
  return float4(saturate(rgb * material.rgb) *
                    texel.rgb * lerp(1,texel.a,material.a) *
                    (fogEnd > fogStart ? saturate((fogEnd - p.depth) / (fogEnd - fogStart)) : 1.0),
                0);
#endif
}

[[vk::binding(6,0)]] SamplerState roadSampler;
[[vk::binding(7,0)]] Texture2D detailTex;
struct BasePixel {
  float2 detailUv : TEXCOORD2;
  float4 pos : SV_Position;
  float2 uv : TEXCOORD0;
  float3 color : COLOR0;
  float fog : TEXCOORD1;
};
BasePixel baseVs(float3 w : POSITION, float2 uv : TEXCOORD0, float3 local : TEXCOORD1,
                 float4 supplemental : COLOR0, float3 n : NORMAL1, float du : TEXCOORD2, float dv : TEXCOORD3) {
  BasePixel p;
  p.detailUv=float2(du,dv);
  float4 eye=fixedFunctionTransform(float4(local,1),worldView);
  p.pos=fixedFunctionTransform(eye,projection);
  p.uv=uv;
  if (materialAmbient.w && dot(n,n)>0) n=normalize(n);
  float3 rgb=baseAmbient.rgb+supplemental.rgb;
  for(uint i=0;i<uint(baseAmbient.w);i++) {
    DeviceLamp l=deviceLights[i];
    bool directional=l.direction.w==3;
    float3 delta=directional ? -l.direction.xyz : l.position.xyz-w;
    float d=length(delta);
    if(!directional && d>l.position.w) continue;
    float3 dir=d>0 ? delta/d : 0;
    float atten=directional ? 1 : rcp(l.attenuation.x+d*(l.attenuation.y+d*l.attenuation.z));
    if(l.direction.w==2) {
      float rho=-dot(dir,l.direction.xyz);
      atten*=rho>l.cone.y ? (rho>l.cone.x ? 1 : pow(saturate((rho-l.cone.y)/(l.cone.x-l.cone.y)),l.cone.z)) : 0;
    }
    rgb+=atten*(materialAmbient.rgb*l.ambient.rgb+saturate(dot(n,dir))*material.rgb*l.diffuse.rgb);
  }
  p.color=saturate(rgb);
  float depth=fogColor.w?length(eye.xyz):abs(eye.z);
  p.fog=fogEnd>fogStart?saturate((fogEnd-depth)/(fogEnd-fogStart)):1;
  return p;
}
float4 basePs(BasePixel p) : SV_Target {
  float3 color=p.color*baseTex.Sample(roadSampler,p.uv).rgb;
  color=lerp(color,detailTex.Sample(roadSampler,p.detailUv).rgb,detailFactor.x);
  return float4(lerp(fogColor.rgb,color,p.fog),1);
}
