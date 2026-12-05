#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>
#ifdef HT2_VULKAN_ROAD
#include "vulkan_road_abi.h"
#endif


namespace headlamp_shadow {
using Point = std::array<float,3>;
struct Triangle { Point a,b,c; };

// Only static ground from the last rendered frame is used. This keeps the
// result independent of the order in which the road and riverbank are drawn.
class Terrain {
    struct Node {
        Point low, high;
        int first, end, left, right;
    };
    std::vector<Triangle> pending, triangles;
    std::vector<Node> nodes;

    // Visibility belongs to one terrain snapshot and one exact lamp origin.
    // The two lamps share receiver keys but keep independent result bits.
    struct Sample {
        Point end;
        unsigned char known, blocked;
    };
    std::vector<Sample> samples;
    size_t used=0;
    Point lamps[2]{};
    unsigned lampCount=0;

    static size_t slot(const Point& p, size_t mask) {
        uint32_t hash=2166136261u;
        for (float value : p) {
            uint32_t bits=0;
            if (value!=0.f) std::memcpy(&bits,&value,sizeof(bits));
            hash=(hash^bits)*16777619u;
        }
        hash^=hash>>16;
        hash*=0x85ebca6bu;
        return (hash^(hash>>13))&mask;
    }
    Sample& find(const Point& p) {
        const size_t mask=samples.size()-1;
        size_t i=slot(p,mask);
        while (samples[i].known && samples[i].end!=p) i=(i+1)&mask;
        return samples[i];
    }
    void grow() {
        std::vector<Sample> old;
        old.swap(samples);
        samples.resize(old.empty()?256:old.size()*2);
        for (const Sample& sample : old)
            if (sample.known) find(sample.end)=sample;
    }
    int build(int first, int end) {
        Node node{triangles[first].a, triangles[first].a, first, end, -1, -1};
        for (int i=first;i<end;++i)
            for (const auto& p : {triangles[i].a,triangles[i].b,triangles[i].c})
                for (int k=0;k<3;++k) {
                    node.low[k]=(std::min)(node.low[k],p[k]);
                    node.high[k]=(std::max)(node.high[k],p[k]);
                }
        const int index=static_cast<int>(nodes.size());
        nodes.push_back(node);
        if (end-first>8) {
            int axis=0;
            for (int k=1;k<3;++k)
                if (node.high[k]-node.low[k]>node.high[axis]-node.low[axis]) axis=k;
            const int mid=first+(end-first)/2;
            std::nth_element(triangles.begin()+first,triangles.begin()+mid,triangles.begin()+end,
                [axis](const Triangle& a,const Triangle& b) {
                    return a.a[axis]+a.b[axis]+a.c[axis]<b.a[axis]+b.b[axis]+b.c[axis];
                });
            int left=build(first,mid), right=build(mid,end);
            nodes[index].left=left;
            nodes[index].right=right;
        }
        return index;
    }
    static Point difference(const Point& a,const Point& b) {
        return {a[0]-b[0],a[1]-b[1],a[2]-b[2]};
    }
    static Point cross(const Point& a,const Point& b) {
        return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};
    }
    static float dot(const Point& a,const Point& b) {
        return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
    }
    bool hit(int index,const Point& origin,const Point& dir,const Point& inv) const {
        const Node& node=nodes[index];
        float nearT=0.f,farT=1.f;
        for (int k=0;k<3;++k) {
            if (dir[k]==0.f) {
                if (origin[k]<node.low[k] || origin[k]>node.high[k]) return false;
                continue;
            }
            float a=(node.low[k]-origin[k])*inv[k],b=(node.high[k]-origin[k])*inv[k];
            if (a>b) std::swap(a,b);
            nearT=(std::max)(nearT,a);
            farT=(std::min)(farT,b);
            if (nearT>farT) return false;
        }
        if (node.left>=0) return hit(node.left,origin,dir,inv) || hit(node.right,origin,dir,inv);
        for (int i=node.first;i<node.end;++i) {
            const auto& tri=triangles[i];
            const Point ab=difference(tri.b,tri.a), ac=difference(tri.c,tri.a);
            const Point p=cross(dir,ac), offset=difference(origin,tri.a);
            const float det=dot(ab,p);
            if (std::fabs(det)<1.e-7f) continue;
            const float u=dot(offset,p)/det;
            if (u<0 || u>1) continue;
            const Point q=cross(offset,ab);
            const float v=dot(dir,q)/det;
            if (v<0 || u+v>1) continue;
            const float t=dot(ac,q)/det;
            if (t>0 && t<1) return true;
        }
        return false;
    }
public:

#ifdef HT2_VULKAN_ROAD
    void exportTree(std::vector<RoadShadow>& packed, std::vector<RoadPoint>& points) {
        packed.clear();
        points.clear();
        if (triangles.empty()) return;
        if (nodes.empty()) build(0, static_cast<int>(triangles.size()));

        // The shader walks nodes in preorder. A missed box jumps directly
        // past the subtree, whose end is also the end of its right child.
        packed.resize(nodes.size());
        for (int i = static_cast<int>(nodes.size()) - 1; i >= 0; --i) {
            const auto& node = nodes[i];
            auto& target = packed[i];
            memcpy(target.low, node.low.data(), 3 * sizeof(float));
            memcpy(target.high, node.high.data(), 3 * sizeof(float));
            target.low[3] = node.right < 0 ? float(i + 1) : packed[node.right].low[3];
            target.high[3] = node.left < 0 ? float(node.end - node.first) : 0;
            target.leaf[0] = float(node.first);
        }
        for (const auto& triangle : triangles) {
            for (const auto& point : {triangle.a, triangle.b, triangle.c})
                points.push_back({{point[0], point[1], point[2], 0}});
        }
    }
#endif
    void add(const Point& a,const Point& b,const Point& c) { pending.push_back({a,b,c}); }
    void finishFrame() {
        triangles.swap(pending);
        pending.clear();
        nodes.clear();
        if (used) std::fill(samples.begin(),samples.end(),Sample{});
        used=0;
        lampCount=0;
    }
    bool blocks(const float* lamp,const double* receiver) {
        if (triangles.empty()) return false;
        if (nodes.empty()) build(0,static_cast<int>(triangles.size()));
        Point origin={lamp[0],lamp[1],lamp[2]};
        // A small vertical bias keeps a lit terrain vertex off its own plane.
        Point end={float(receiver[0]),float(receiver[1]),float(receiver[2])+.045f};
        unsigned lampIndex=0;
        while (lampIndex<lampCount && lamps[lampIndex]!=origin) ++lampIndex;
        if (lampIndex==lampCount && lampCount<2) lamps[lampCount++]=origin;
        if (lampIndex==2) return blockedSegment(origin,end);
        if (samples.empty() || used*4>=samples.size()*3) grow();
        Sample& sample=find(end);
        const unsigned char bit=static_cast<unsigned char>(1u<<lampIndex);
        if (!(sample.known&bit)) {
            if (!sample.known) { sample.end=end; ++used; }
            if (blockedSegment(origin,end)) sample.blocked|=bit;
            sample.known|=bit;
        }
        return (sample.blocked&bit)!=0;
    }
private:
    bool blockedSegment(const Point& origin,const Point& end) const {
        Point dir=difference(end,origin), inv{};
        for (int k=0;k<3;++k) if (dir[k]!=0.f) inv[k]=1.f/dir[k];
        return hit(0,origin,dir,inv);
    }
};
}
