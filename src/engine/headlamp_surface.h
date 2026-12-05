// Sample fixed-function spotlights on large receiving surfaces near the truck.
#pragma once
#include <algorithm>
#include <array>
#include <map>
#include <cmath>
#include <vector>
#include "../common/scene_lights.h"

namespace headlamp_surface {
struct Vertex {
    float position[3], normal[3], uv[4];
};

inline bool CanReceiveBeam(const Vertex& a, const Vertex& b, const Vertex& c,
                           const float* m, const float* lamp)
{
    auto receiver = [m, lamp](const Vertex& v) {
        const float* n = v.normal;
        const float z = m[2]*n[0] + m[5]*n[1] + m[8]*n[2];
        if (z > .65f) return true;   // Road and shoulder.
        if (z < -.65f) return false;
        const float x = m[0]*n[0] + m[3]*n[1] + m[6]*n[2];
        const float y = m[1]*n[0] + m[4]*n[1] + m[7]*n[2];
        return x*lamp[3] + y*lamp[4] < 0.f; // Wall facing the approaching beam.
    };
    return receiver(a) || receiver(b) || receiver(c);
}

inline Vertex Read(const D3DDRAWPRIMITIVESTRIDEDDATA& streams, unsigned index, bool secondUV)
{
    Vertex v = {};
    auto copy = [index](float* dst, const D3DDP_PTRSTRIDE& src, size_t size) {
        memcpy(dst, static_cast<const BYTE*>(src.lpvData) + index * src.dwStride, size);
    };
    copy(v.position, streams.position, sizeof v.position);
    copy(v.normal, streams.normal, sizeof v.normal);
    copy(v.uv, streams.textureCoords[0], 2*sizeof(float));
    if (secondUV) copy(v.uv+2, streams.textureCoords[1], 2*sizeof(float));
    return v;
}

// Some asphalt ramps have a smooth shading normal steeper than every
// incident face, even in the middle of a planar span. Match the rendered
// plane only at interior stations. Preserve authored normals at grade breaks.
inline bool PlanarRampNormals(const D3DDRAWPRIMITIVESTRIDEDDATA& in, DWORD count,
                              const WORD* indices, DWORD n, std::vector<std::array<float,3>>& normals)
{
    using Point = std::array<float,3>;
    struct Station {
        Point face{};
        bool above = false, below = false, bent = false;
    };
    std::map<Point,Station> stations;
    auto read = [](const D3DDP_PTRSTRIDE& s, DWORD i) {
        Point p;
        memcpy(p.data(), static_cast<const BYTE*>(s.lpvData) + i*s.dwStride, sizeof p);
        return p;
    };
    for (DWORD j=0; j+2<n; j+=3) {
        Point p[3];
        for (int k=0; k<3; ++k) {
            DWORD i = indices ? indices[j+k] : j+k;
            if (i >= count) return false;
            p[k] = read(in.position,i);
            for (float x : p[k]) if (!std::isfinite(x)) return false;
        }
        Point u,v,f;
        for (int k=0; k<3; ++k) { u[k]=p[1][k]-p[0][k]; v[k]=p[2][k]-p[0][k]; }
        for (int k=0; k<3; ++k) f[k]=u[(k+1)%3]*v[(k+2)%3]-u[(k+2)%3]*v[(k+1)%3];
        float len=std::sqrt(f[0]*f[0]+f[1]*f[1]+f[2]*f[2]);
        if (!(std::fabs(f[2]) > .85f*len)) continue;
        const float orientedLength = std::copysign(len,f[2]);
        for (float& x : f) x /= orientedLength;
        for (const Point& corner : p) {
            Station& s=stations[corner];
            if (s.face[2] && s.face[0]*f[0]+s.face[1]*f[1]+s.face[2]*f[2] < .99999f) s.bent=true;
            s.face=f;
            for (const Point& other : p) {
                s.above |= other[2] > corner[2]+.001f;
                s.below |= other[2] < corner[2]-.001f;
            }
        }
    }
    normals.resize(count);
    bool changed=false;
    for (DWORD i=0; i<count; ++i) {
        Point& normal=normals[i];
        normal=read(in.normal,i);
        Point p=read(in.position,i);
        if (!(std::isfinite(p[0]) && std::isfinite(p[1]) && std::isfinite(p[2]))) continue;
        auto it=stations.find(p);
        if (it==stations.end()) continue;
        const Station& s=it->second;
        // Compare slopes rather than the lengths of the stored normals.
        if (s.above && s.below && !s.bent && normal[2]>.85f &&
            (normal[0]*s.face[0]+normal[1]*s.face[1])*s.face[2] >
            normal[2]*(s.face[0]*s.face[0]+s.face[1]*s.face[1])+.001f) {
            normal=s.face;
            changed=true;
        }
    }
    return changed;
}

// Roadside ground can have steep shading normals on almost parallel faces.
inline HeadlampFaceNormal GroundHeadlampNormal(const Vertex& a, const Vertex& b,
                                             const Vertex& c, const float* m, bool gravel = false,
                                             float* twiceArea = nullptr, bool includeSteep = false)
{
    auto edge = [&](const Vertex& v, int axis) {
        return (v.position[0]-a.position[0])*m[axis] +
               (v.position[1]-a.position[1])*m[axis+3] +
               (v.position[2]-a.position[2])*m[axis+6];
    };
    const float bx=edge(b,0), by=edge(b,1), bz=edge(b,2);
    const float cx=edge(c,0), cy=edge(c,1), cz=edge(c,2);
    const float x=by*cz-bz*cy, y=bz*cx-bx*cz, z=bx*cy-by*cx;
    const float lateral=x*x+y*y, vertical=z*z;
    // The gravel strip can have a 15% crossfall on nearly coplanar faces.
    const float fullGrade = gravel ? .16f : .08f;
    const float endGrade = gravel ? .20f : .12f;
    if (!(vertical > 0) || (!includeSteep && !(lateral < endGrade*endGrade*vertical))) return {};
    const float scale=std::copysign(1.f/std::sqrt(lateral+vertical),z);
    if (twiceArea) *twiceArea=std::fabs(1.f/scale);
    const float grade=std::sqrt(lateral/vertical);
    return {x*scale,y*scale,z*scale,(std::max)(0.f,(std::min)(1.f,(endGrade-grade)/(endGrade-fullGrade)))};
}

// Accumulate geometric slopes only within this indexed gravel draw. Using the
// projected triangle area keeps a narrow roadside strip from tipping the field.
using GravelSlope = std::array<float,3>;
// A single material covers both the mine floor and vertical rock. Use
// projected area for the shared slope, and the steepest incident face
// to fade the correction to zero at the foot of a wall.
inline void MineFloorSlopes(const D3DDRAWPRIMITIVESTRIDEDDATA& in, DWORD count,
                            const WORD* ix,DWORD n,const float* m,
                            std::vector<headlamp_surface::GravelSlope>& slopes,
                            std::vector<float>& weights, bool strip=false)
{
    slopes.assign(count,{});
    weights.assign(count,.85f);
    for(DWORD i=0;i+2<n;i+=strip?1:3){
        DWORD a=ix?ix[i]:i,b=ix?ix[i+1]:i+1,c=ix?ix[i+2]:i+2;
        if(a>=count || b>=count || c>=count)continue;
        float area=0.f;
        auto f=GroundHeadlampNormal(Read(in,a,false),Read(in,b,false),Read(in,c,false),m,true,&area,true);
        // Zero-area strip connectors must not disable their neighbours.
        if(strip && !area){
            auto A=Read(in,a,false),B=Read(in,b,false),C=Read(in,c,false);
            bool degenerate=true;
            for(int k=0;k<3;++k){
                int l=(k+1)%3;
                if((B.position[k]-A.position[k])*(C.position[l]-A.position[l]) !=
                   (B.position[l]-A.position[l])*(C.position[k]-A.position[k])) degenerate=false;
            }
            if(degenerate)continue;
        }
        // Full blend below 12 degrees, original lighting above 22 degrees.
        float t=(std::max)(0.f,(std::min)(1.f,(f.z-.92718f)/(.97815f-.92718f)));
        float weight=.85f*t*t*(3.f-2.f*t);
        for(DWORD k : {a,b,c}){
            weights[k]=(std::min)(weights[k],weight);
            if(weight>0.f){
                slopes[k][0]+=f.x*area;
                slopes[k][1]+=f.y*area;
                slopes[k][2]+=f.z*area;
            }
        }
    }
}

inline void GravelCornerSlopes(const D3DDRAWPRIMITIVESTRIDEDDATA& in, DWORD count,
                               const WORD* indices, DWORD n, const float* m,
                               std::vector<GravelSlope>& slopes)
{
    slopes.assign(count, GravelSlope{});
    for (DWORD i=0; i+2<n; i+=3) {
        DWORD corners[]={indices[i],indices[i+1],indices[i+2]};
        if (corners[0]>=count || corners[1]>=count || corners[2]>=count) continue;
        Vertex a=Read(in,corners[0],false), b=Read(in,corners[1],false), c=Read(in,corners[2],false);
        float area=0.f;
        auto normal=GroundHeadlampNormal(a,b,c,m,true,&area);
        if (normal.weight != 1.f) continue;
        for (DWORD corner : corners) {
            auto& sum=slopes[corner];
            sum[0]+=normal.x*area; sum[1]+=normal.y*area; sum[2]+=normal.z*area;
        }
    }
}

// At a material-internal edge the two face slopes measure the actual bend.
// The averaged corner slope can also include unrelated crossfalls at a junction.
using ShallowGravelEdges = std::map<std::pair<WORD,WORD>, HeadlampFaceNormal>;

inline void CollectShallowGravelEdges(const D3DDRAWPRIMITIVESTRIDEDDATA& in, DWORD count,
                                      const WORD* indices, DWORD n, const float* m,
                                      ShallowGravelEdges& edges)
{
    for (DWORD i=0;i+2<n;i+=3) {
        const WORD* tri=indices+i;
        if (tri[0]>=count || tri[1]>=count || tri[2]>=count) continue;
        auto normal=GroundHeadlampNormal(Read(in,tri[0],false),Read(in,tri[1],false),
                                         Read(in,tri[2],false),m,true);
        if (normal.weight!=1.f) continue;
        for (int k=0;k<3;++k) edges.emplace(std::minmax(tri[k],tri[(k+1)%3]),normal);
    }
}

inline GravelSlope GravelEdgeWeights(const WORD* tri, const HeadlampFaceNormal& face,
                                     const ShallowGravelEdges& edges)
{
    GravelSlope weights{};
    if (!(face.z>0.f)) return weights;
    for (int k=0;k<3;++k) {
        int next=(k+1)%3;
        auto neighbor=edges.find(std::minmax(tri[k],tri[next]));
        if (neighbor==edges.end()) continue;
        const auto& n=neighbor->second;
        const float dx=face.x/face.z-n.x/n.z, dy=face.y/face.z-n.y/n.z;
        const float w=(std::max)(0.f,(std::min)(1.f,(.16f-std::sqrt(dx*dx+dy*dy))/.04f));
        weights[k]=(std::max)(weights[k],w);
        weights[next]=(std::max)(weights[next],w);
    }
    return weights;
}

inline void ShadeGravelTriangle(const Vertex& a, const Vertex& b, const Vertex& c,
                                const GravelSlope& na, const GravelSlope& nb, const GravelSlope& nc,
                                const std::vector<Vertex>& vertices, size_t first,
                                std::vector<HeadlampFaceNormal>& faces,
                                const GravelSlope& weights = {1.f,1.f,1.f})
{
    if (!(na[2]>0 && nb[2]>0 && nc[2]>0)) return;
    // Barycentric coordinates in the source plane also apply after subdivision.
    float ab[3], ac[3], cross[3];
    for (int k=0;k<3;++k) {
        ab[k]=b.position[k]-a.position[k]; ac[k]=c.position[k]-a.position[k];
    }
    for (int k=0;k<3;++k) cross[k]=ab[(k+1)%3]*ac[(k+2)%3]-ab[(k+2)%3]*ac[(k+1)%3];
    int axis=0;
    for (int k=1;k<3;++k) if (std::fabs(cross[k])>std::fabs(cross[axis])) axis=k;
    if (!cross[axis]) return;
    const int x=(axis+1)%3, y=(axis+2)%3;
    float inv=1.f/cross[axis];
    const float nx=na[0]/na[2], ny=na[1]/na[2];
    const float bx=nb[0]/nb[2]-nx, by=nb[1]/nb[2]-ny;
    const float cx=nc[0]/nc[2]-nx, cy=nc[1]/nc[2]-ny;
    for (size_t j=first;j<vertices.size();++j) {
        const float dx=vertices[j].position[x]-a.position[x], dy=vertices[j].position[y]-a.position[y];
        const float u=(dx*ac[y]-dy*ac[x])*inv, v=(ab[x]*dy-ab[y]*dx)*inv;
        const float sx=nx+u*bx+v*cx, sy=ny+u*by+v*cy;
        const float z=1.f/std::sqrt(1.f+sx*sx+sy*sy);
        const float weight=weights[0]+u*(weights[1]-weights[0])+v*(weights[2]-weights[0]);
        faces[j]={sx*z,sy*z,z,(std::max)(0.f,(std::min)(1.f,weight))};
    }
}

// At a raised open edge the surface normal must be perpendicular to the
// crest. Preserve the authored cross-slope and remove only tilt along it.
using CrestCorrection = std::array<float,4>;
inline void GravelCrestCorrections(const D3DDRAWPRIMITIVESTRIDEDDATA& in, DWORD count,
                                   const WORD* indices, DWORD n, const float* m,
                                   std::vector<CrestCorrection>& corrections)
{
    struct Edge { unsigned uses = 0; bool raised = false; };
    std::map<std::pair<WORD,WORD>,Edge> edges;
    auto pos = [&](WORD i) { return (const float*)((const BYTE*)in.position.lpvData+i*in.position.dwStride); };
    auto height = [&](WORD i) { auto p=pos(i); return p[0]*m[2]+p[1]*m[5]+p[2]*m[8]; };
    corrections.assign(count,CrestCorrection{});
    for (DWORD i=0;i+2<n;i+=3) {
        const WORD* tri=indices+i;
        if (tri[0]>=count || tri[1]>=count || tri[2]>=count) continue;
        for (int k=0;k<3;++k) {
            WORD a=tri[k], b=tri[(k+1)%3], c=tri[(k+2)%3];
            auto& edge=edges[std::minmax(a,b)];
            ++edge.uses;
            edge.raised=height(a)>height(c) && height(b)>height(c);
        }
    }
    for (const auto& item : edges) {
        if (item.second.uses!=1 || !item.second.raised) continue;
        WORD a=item.first.first, b=item.first.second;
        float d[3], dd=0.f;
        for (int k=0;k<3;++k) { d[k]=pos(b)[k]-pos(a)[k]; dd+=d[k]*d[k]; }
        if (!(dd>0)) continue;
        for (WORD i : {a,b}) {
            auto normal=(const float*)((const BYTE*)in.normal.lpvData+i*in.normal.dwStride);
            float along=(normal[0]*d[0]+normal[1]*d[1]+normal[2]*d[2])/dd;
            for (int k=0;k<3;++k) corrections[i][k]-=along*d[k];
            corrections[i][3]+=1.f;
        }
    }
}

inline GravelSlope CrestHeadlampNormal(const Vertex& vertex, const CrestCorrection& correction,
                                       const float* m, const HeadlampFaceNormal& face)
{
    float n[3];
    for (int k=0;k<3;++k) n[k]=vertex.normal[k]+(correction[3]>0 ? correction[k]/correction[3] : 0.f);
    GravelSlope world{};
    for (int k=0;k<3;++k) {
        const int u=(k+1)%3,v=(k+2)%3;
        world[k]=n[0]*(m[3+u]*m[6+v]-m[3+v]*m[6+u])+
                 n[1]*(m[6+u]*m[v]-m[6+v]*m[u])+n[2]*(m[u]*m[3+v]-m[v]*m[3+u]);
    }
    const float determinant=m[0]*(m[4]*m[8]-m[5]*m[7])+m[1]*(m[5]*m[6]-m[3]*m[8])+
                            m[2]*(m[3]*m[7]-m[4]*m[6]);
    if (!(world[2]*determinant>0.f)) return {};
    const float length=std::sqrt(world[0]*world[0]+world[1]*world[1]+world[2]*world[2]);
    const float scale=std::copysign(1.f-face.weight,determinant)/length;
    return {world[0]*scale+face.weight*face.x, world[1]*scale+face.weight*face.y,
            world[2]*scale+face.weight*face.z};
}

inline Vertex Midpoint(const Vertex& a, const Vertex& b)
{
    Vertex v;
    for (int i = 0; i < 3; ++i) {
        v.position[i] = (a.position[i] + b.position[i]) * .5f;
        v.normal[i] = (a.normal[i] + b.normal[i]) * .5f;
    }
    for (int i = 0; i < 4; ++i) v.uv[i] = (a.uv[i] + b.uv[i]) * .5f;
    return v;
}

inline float EdgeSquared(const Vertex& a, const Vertex& b, const float* m)
{
    float x = a.position[0] - b.position[0], y = a.position[1] - b.position[1], z = a.position[2] - b.position[2];
    float len = 0;
    for (int k = 0; k < 3; ++k) {
        float d = m[k]*x + m[3+k]*y + m[6+k]*z;
        len += d*d;
    }
    return len;
}

// Linear half-space tests keep faces that cross the beam even if each vertex
// is outside it. The lateral margin covers the second lamp and the penumbra.
struct BeamPoint {
    float ahead, side, height;
};

inline BeamPoint InBeamFrame(const Vertex& v, const float* m, const float* lamp)
{
    const float* p = v.position;
    float dx = m[0]*p[0]+m[3]*p[1]+m[6]*p[2]+m[9]-lamp[0];
    float dy = m[1]*p[0]+m[4]*p[1]+m[7]*p[2]+m[10]-lamp[1];
    return {dx*lamp[3]+dy*lamp[4], dx*lamp[4]-dy*lamp[3],
            m[2]*p[0]+m[5]*p[1]+m[8]*p[2]+m[11]-lamp[2]};
}

constexpr float roadSamplingDistance = 85.f;

inline bool InFootprint(const BeamPoint& a, const BeamPoint& b, const BeamPoint& c, float reach = roadSamplingDistance)
{
    if ((a.ahead < -2 && b.ahead < -2 && c.ahead < -2) ||
        (a.ahead > reach && b.ahead > reach && c.ahead > reach) ||
        (a.height > 10 && b.height > 10 && c.height > 10) ||
        (a.height < -10 && b.height < -10 && c.height < -10)) return false;
    const float aw = 4.f+.67f*a.ahead, bw = 4.f+.67f*b.ahead, cw = 4.f+.67f*c.ahead;
    return !(a.side > aw && b.side > bw && c.side > cw) &&
           !(a.side < -aw && b.side < -bw && c.side < -cw);
}

// A spotlight's transition zone gets wider with distance. Sample its near
// field more closely and retain the coarser grid outside the two lamps.
inline float TargetEdgeSquared(const BeamPoint& a, const BeamPoint& b, const BeamPoint& c)
{
    const float nearest = (std::min)(a.ahead,(std::min)(b.ahead,c.ahead));
    const float aw = 2.7f+.16f*a.ahead, bw = 2.7f+.16f*b.ahead, cw = 2.7f+.16f*c.ahead;
    if ((a.side > aw && b.side > bw && c.side > cw) ||
        (a.side < -aw && b.side < -bw && c.side < -cw)) return 4.f;
    const float edge = (std::max)(.65f, (std::min)(2.f, nearest*.035f));
    return edge*edge;
}

// Each midpoint is shared by its two children. Indexing also lets the
// supplemental CPU lighting path shade a shared corner just once.
struct Batch {
    std::vector<Vertex> vertices;
    std::vector<WORD> indices;

    WORD Add(const Vertex& v) {
        WORD index = static_cast<WORD>(vertices.size());
        vertices.push_back(v);
        return index;
    }

    void Triangle(WORD a, WORD b, WORD c) {
        indices.push_back(a); indices.push_back(b); indices.push_back(c);
    }

    void Split(WORD a, WORD b, WORD c, const float* m, const float* lamp, int depth, float reach = roadSamplingDistance) {
        const float ab = EdgeSquared(vertices[a],vertices[b],m);
        const float bc = EdgeSquared(vertices[b],vertices[c],m);
        const float ca = EdgeSquared(vertices[c],vertices[a],m);
        const BeamPoint pa = InBeamFrame(vertices[a],m,lamp), pb = InBeamFrame(vertices[b],m,lamp),
                        pc = InBeamFrame(vertices[c],m,lamp);
        if (!depth || !InFootprint(pa,pb,pc,reach) ||
            (std::max)(ab,(std::max)(bc,ca)) <= TargetEdgeSquared(pa,pb,pc)) {
            Triangle(a,b,c);
            return;
        }
        WORD u = a, v = b, w = c;
        if (bc > ab && bc >= ca) { u = b; v = c; w = a; }
        else if (ca > ab && ca > bc) { u = c; v = a; w = b; }
        WORD mid = Add(Midpoint(vertices[u],vertices[v]));
        Split(u,mid,w,m,lamp,depth-1,reach);
        Split(mid,v,w,m,lamp,depth-1,reach);
    }
};

// A patch owns its source data: streaming can recycle both stream addresses
// and indices. Translation and lamp pose affect selection, not edge lengths.
struct RoadPatch {
    struct Node {
        float longest;
        unsigned edge;
        unsigned children;
        float midpoint[3];
    };
    float positions[3][3];
    float linear[9];
    std::vector<Node> nodes;
    unsigned lastUse = 0;

    void AddNode(const Vertex& a, const Vertex& b, const Vertex& c, const float* m) {
        const float ab = EdgeSquared(a,b,m), bc = EdgeSquared(b,c,m), ca = EdgeSquared(c,a,m);
        Node n = {};
        n.edge = bc > ab && bc >= ca ? 1 : ca > ab && ca > bc ? 2 : 0;
        n.longest = (std::max)(ab,(std::max)(bc,ca));
        nodes.push_back(n);
    }

    void Emit(Batch& batch, unsigned id, WORD a, WORD b, WORD c, const float* m, const float* lamp,
              const BeamPoint& pa, const BeamPoint& pb, const BeamPoint& pc, int depth, float reach) {
        const Node& node = nodes[id];
        if (!depth || node.longest <= .65f*.65f || !InFootprint(pa,pb,pc,reach) ||
            node.longest <= TargetEdgeSquared(pa,pb,pc)) {
            batch.Triangle(a,b,c);
            return;
        }
        WORD corners[] = {a,b,c,a,b};
        const BeamPoint* points[] = {&pa,&pb,&pc,&pa,&pb};
        const unsigned edge = node.edge;
        const WORD u = corners[edge], v = corners[edge+1], w = corners[edge+2];
        unsigned child = node.children;
        if (!child) {
            if (nodes.size()+2 > 1024) {
                batch.Split(a,b,c,m,lamp,depth,reach);
                return;
            }
            child = static_cast<unsigned>(nodes.size());
            Vertex mid = Midpoint(batch.vertices[u],batch.vertices[v]);
            memcpy(nodes[id].midpoint,mid.position,sizeof mid.position);
            nodes[id].children = child;
            AddNode(batch.vertices[u],mid,batch.vertices[w],m);
            AddNode(mid,batch.vertices[v],batch.vertices[w],m);
        }
        // Projected texture coordinates can change every draw at the same road position.
        Vertex vertex;
        memcpy(vertex.position,nodes[id].midpoint,sizeof vertex.position);
        const Vertex& left = batch.vertices[u];
        const Vertex& right = batch.vertices[v];
        for (int k=0;k<3;++k) vertex.normal[k]=(left.normal[k]+right.normal[k])*.5f;
        for (int k=0;k<4;++k) vertex.uv[k]=(left.uv[k]+right.uv[k])*.5f;
        const WORD mid = batch.Add(vertex);
        const BeamPoint pm = InBeamFrame(batch.vertices[mid],m,lamp);
        Emit(batch,child,u,mid,w,m,lamp,*points[edge],pm,*points[edge+2],depth-1,reach);
        Emit(batch,child+1,mid,v,w,m,lamp,pm,*points[edge+1],*points[edge+2],depth-1,reach);
    }
};

inline void DrawRoadPatch(Batch& batch, WORD ia, WORD ib, WORD ic, const float* m, const float* lamp,
                          float reach = roadSamplingDistance) {
    static RoadPatch patches[256];
    const Vertex& a=batch.vertices[ia], &b=batch.vertices[ib], &c=batch.vertices[ic];
    unsigned hash = 2166136261u;
    const Vertex* corners[] = {&a,&b,&c};
    for (const Vertex* corner : corners) {
        for (float coord : corner->position) {
            unsigned bits;
            memcpy(&bits,&coord,sizeof bits);
            hash = (hash ^ bits)*16777619u;
        }
    }
    // Four candidates per set keep adjacent source triangles from evicting
    // each other on successive material passes. Unsigned ages tolerate wrap.
    static unsigned clock;
    ++clock;
    hash ^= hash >> 16;
    hash *= 0x85ebca6bu;
    hash ^= hash >> 13;
    RoadPatch* set = &patches[(hash & 63)*4];
    RoadPatch* selected = set;
    bool hit = false;
    for (int i = 0; i < 4; ++i) {
        RoadPatch& candidate = set[i];
        if (candidate.nodes.empty()) { selected = &candidate; break; }
        if (!memcmp(candidate.positions[0],a.position,sizeof a.position) &&
            !memcmp(candidate.positions[1],b.position,sizeof b.position) &&
            !memcmp(candidate.positions[2],c.position,sizeof c.position) &&
            !memcmp(candidate.linear,m,sizeof candidate.linear)) {
            selected = &candidate;
            hit = true;
            break;
        }
        if (clock - candidate.lastUse > clock - selected->lastUse) selected = &candidate;
    }
    RoadPatch& patch = *selected;
    patch.lastUse = clock;
    if (!hit) {
        for (int i=0;i<3;++i) memcpy(patch.positions[i],corners[i]->position,sizeof a.position);
        memcpy(patch.linear,m,sizeof patch.linear);
        patch.nodes.clear();
        patch.AddNode(a,b,c,m);
    }
    patch.Emit(batch,0,ia,ib,ic,m,lamp,InBeamFrame(a,m,lamp),InBeamFrame(b,m,lamp),InBeamFrame(c,m,lamp),12,reach);
}
}
