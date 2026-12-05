struct ColorVertex { float4 position, normal, face; };
struct ColorLight { float4 position, right, forward, up, rgb, attenuation, direction, cone; };
struct Params { uint vertices, lights, nodes, receiver; float4 material; };
[[vk::push_constant]] ConstantBuffer<Params> params;
[[vk::binding(0,0)]] StructuredBuffer<ColorVertex> vertices;
[[vk::binding(1,0)]] StructuredBuffer<float4> nodes;
[[vk::binding(2,0)]] StructuredBuffer<float4> tris;
[[vk::binding(3,0)]] StructuredBuffer<ColorLight> lights;
[[vk::binding(4,0)]] RWStructuredBuffer<uint> outputColor;
#define nodeCount params.nodes
#include "optics.hlsli"

[numthreads(64,1,1)]
void colors(uint index : SV_DispatchThreadID) {
    if (index>=params.vertices) return;
    ColorVertex v=vertices[index];
    float3 rgb=0;
    float len=length(v.normal.xyz);
    float3 n=len>0 ? v.normal.xyz/len : 0;
    float3 ground=v.face.xyz;
    if (params.receiver==3 && v.face.w>0 && n.z>0) {
        float limit=n.z*dot(ground.xy,ground.xy);
        float t=limit>0 ? saturate(dot(n.xy,ground.xy)*ground.z/limit) : 0;
        ground=normalize(float3(t*ground.xy,ground.z));
    }
    for (uint j=0;j<params.lights && len>0;j++) {
        ColorLight l=lights[j];
        bool directional=l.attenuation.w==3;
        float3 delta=directional ? -l.direction.xyz : l.position.xyz-v.position.xyz;
        float d=length(delta);
        if (d<=0 || (!directional && d>l.position.w)) continue;
        float atten=directional ? 1 : l.attenuation.x+d*(l.attenuation.y+d*l.attenuation.z);
        if (atten<=0) continue;
        float weight=1/atten;
        float3 normal=n;
        if(l.forward.w!=0) {
            float ahead=-dot(delta,l.forward.xyz);
            if(ahead<=0) continue;
            float side=-dot(delta,l.right.xyz)/ahead*l.right.w;
            float up=-dot(delta,l.up.xyz)/ahead;
            if(l.forward.w==2) {
                float core=max(0,1-side*side*95-(up+.018)*(up+.018)*280);
                float fill=max(0,1-side*side*10-(up+.06)*(up+.06)*28);
                weight*=(.82*core*core+.28*fill*fill);
                if(l.up.w>0 && d*d*.0018<=l.position.w*l.position.w*.0006)
                    weight+=dipped(side,up)*l.up.w/(1+d*d*.0018);
            } else weight*=dipped(side,up);
            if(params.receiver==2 && n.z>0)
                normal=lerp(n,float3(0,0,1),smoothstep(.67,.86,n.z));
            if(n.z>0) normal=lerp(normal,ground,v.face.w);
        } else if(l.attenuation.w==2) {
            float cosine=-dot(delta,l.direction.xyz)*l.direction.w/d;
            if(cosine<l.cone.x) continue;
            if(cosine<l.cone.y && l.cone.y>l.cone.x)
                weight*=pow(saturate((cosine-l.cone.x)/(l.cone.y-l.cone.x)),l.cone.z);
        }
        float contribution=weight*dot(normal,delta/d);
        if(contribution<=0) continue;
        if(params.nodes && l.forward.w!=0 && l.rgb.w && blocked(l.position.xyz,v.position.xyz)) continue;
        if(l.rgb.w && params.receiver==1) contribution*=8;
        rgb+=l.rgb.xyz*contribution;
    }
    uint3 packed=uint3(saturate(rgb*params.material.xyz)*255+.5);
    outputColor[index]=(packed.r<<16)|(packed.g<<8)|packed.b;
}
