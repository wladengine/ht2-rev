#pragma once
#include <cstdio>
#include <cmath>
#include <array>
#include <vector>
#include <map>
#include <algorithm>

namespace mine_tiles {
// A portal can submit the exterior grid from inside a tunnel. Keep a
// transition margin, then use the original indexed draw for distant grids.
inline bool nearGrid(float x,float y,float west,float east,float south,float north,float margin){
    return x>=west-margin && x<=east+margin && y>=south-margin && y<=north+margin;
}

// Match the indexed surface with zero slope at the outside cutoff.
// Inside the grid the original detailed heights remain unchanged.
inline float exteriorWeight(float distance, float margin) {
    if (distance <= 0) return 1;
    if (distance >= margin) return 0;
    const float t = (margin-distance)/margin;
    return t*t*(3-2*t);
}
// HTG1 little-endian geometry, 32 x 32 fine cells per tile.
struct Tile {
    unsigned start[1025];
    std::vector<std::array<float,3>> xyz;
    std::vector<unsigned> index;
    unsigned used=0;
};
inline unsigned checksum(FILE* f){
    unsigned a=1,b=0;
    unsigned char buf[4096];
    size_t n;
    while((n=fread(buf,1,sizeof(buf),f))){
        for(size_t i=0;i<n;++i){a+=buf[i];b+=a;}
        a%=65521;b%=65521;
    }
    return (b<<16)|a;
}
class Store {
    unsigned sums[579],clock=0;
    std::map<int,Tile> tiles;
public:
    unsigned capacity=9;
    bool ready=false;
    void reset(){
        tiles.clear();ready=false;
        FILE*f=fopen("mine-tiles/checks.bin","rb");
        if(!f)return;
        unsigned version=0;
        bool ok=fread(&version,4,1,f)==1 && version==1 && fread(sums,4,579,f)==579;
        fclose(f);
        for(int i=0;i<3&&ok;++i){
            char path[64];sprintf(path,"ENV/terrain%d.raw",i);
            f=fopen(path,"rb");if(!f)return;
            ok=checksum(f)==sums[i]&&!ferror(f);fclose(f);
        }
        ready=ok;
    }
    const Tile* get(int x,int y){
        int k=x*24+y;
        auto it=tiles.find(k);
        if(it!=tiles.end()){it->second.used=++clock;return &it->second;}
        if(tiles.size()>=capacity){
            auto oldest=tiles.begin();
            for(auto i=tiles.begin();i!=tiles.end();++i)
                if(i->second.used<oldest->second.used)oldest=i;
            tiles.erase(oldest);
        }
        ready=false;
        char path[80];sprintf(path,"mine-tiles/%02d-%02d.bin",x,y);
        FILE*f=fopen(path,"rb");if(!f)return nullptr;
        unsigned h[5]; Tile&t=tiles[k];t.used=++clock;
        bool ok=checksum(f)==sums[3+k]&&!ferror(f);
        rewind(f);
        ok=ok&&fread(h,4,5,f)==5&&h[0]==0x31475448&&h[1]==32*x&&h[2]==32*y&&
            h[3]<=100000&&h[4]<=600000&&fread(t.start,4,1025,f)==1025;
        if(ok){
            t.xyz.resize(h[3]);t.index.resize(h[4]);
            ok=fread(t.xyz.data(),12,h[3],f)==h[3]&&fread(t.index.data(),4,h[4],f)==h[4]&&
               t.start[0]==0&&t.start[1024]==h[4];
            for(int i=1;i<=1024;++i)ok=ok&&t.start[i]>t.start[i-1]&&t.start[i]%3==0;
            for(unsigned i:t.index)ok=ok&&i<h[3];
            for(auto v:t.xyz)ok=ok&&v[0]>=0&&v[0]<=125&&v[1]>=0&&v[1]<=125&&v[2]>=400&&v[2]<=550;
        }
        fclose(f);ready=ok;
        return ok?&t:nullptr;
    }
};
// Two pinned HTG1 tiles for the cliff pilot. No eviction during a drive.
struct Cliff {
    Tile tiles[2];
    bool active=false;
    static float weight(double x,double y) {
        double d=(std::min)((std::min)(x-384,448-x),(std::min)(y-480,512-y));
        double t=d<=0?0:d>=4?1:d*.25;
        return float(t*t*(3-2*t));
    }
    const Tile* tile(int x,int y) const {
        return active && y==15 && x>=12 && x<=13 ? &tiles[x-12] : nullptr;
    }
    bool height(double gx,double gy,double& z) const {
        if(!active || gx<384 || gx>=448 || gy<480 || gy>=512)return false;
        int i=int(gx),j=int(gy),cell=(i%32)*32+j%32;
        const Tile& t=tiles[i/32-12];
        double x=(gx-i/32*32)*3.90625,y=(gy-480)*3.90625;
        for(unsigned k=t.start[cell];k<t.start[cell+1];k+=3){
            auto a=t.xyz[t.index[k]],b=t.xyz[t.index[k+1]],c=t.xyz[t.index[k+2]];
            double bx=b[0]-a[0],by=b[1]-a[1],cx=c[0]-a[0],cy=c[1]-a[1];
            double det=bx*cy-by*cx;
            if(!det)continue;
            double u=((x-a[0])*cy-(y-a[1])*cx)/det;
            double v=((y-a[1])*bx-(x-a[0])*by)/det;
            if(u>=-1e-9 && v>=-1e-9 && u+v<=1+1e-9){
                z=a[2]+u*(b[2]-a[2])+v*(c[2]-a[2]);return true;
            }
        }
        return false;
    }
};
extern Cliff cliff;

// Northern lake approach. Preserve the baked sand and lake bed verbatim.
// The shared cliff tile takes precedence where the two areas overlap.
struct Shore {
    Store pinned;
    bool active=false;
    static constexpr float west=3375, east=3575, south=-4250, north=-4060;
    static float weight(float x,float y) {
        float d=(std::min)((std::min)(x-west,east-x),(std::min)(y-south,north-y));
        float t=d<=0?0:d>=15.625f?1:d/15.625f;
        return t*t*(3-2*t);
    }
    void prepare(){
        active=false;
        pinned.reset();
        if(!pinned.ready)return;
        for(int x=10;x<=12;++x)
            for(int y=14;y<=15;++y)
                if(!cliff.tile(x,y) && !pinned.get(x,y))return;
        active=true;
    }
    const Tile* tile(int x,int y){
        return active && x>=10 && x<=12 && y>=14 && y<=15
               ? pinned.get(x,y) : nullptr;
    }
};
extern Shore shore;

// Fixed 4.8 km pilot. Coordinates are in the original fine grid.
struct Dune {
    enum { west=504,east=540,south=114,north=132,sub=4,
           nx=(east-west)*sub,ny=(north-south)*sub };
    bool active=false;
    Tile mesh;
    static double ramp(double d){
        double t=d<=0?0:d>=1?1:d;
        return t*t*(3-2*t);
    }
    static double weight(double x,double y){
        return ramp(.5*(std::min)((std::min)(x-west,east-x),(std::min)(y-south,north-y)));
    }
    bool contains(double x,double y)const{
        return active && x>=west && x<east && y>=south && y<north;
    }
    static int cell(int x,int y){return (x-west)*(north-south)+y-south;}
    static int vertex(int x,int y){return x*(ny+1)+y;}
    template<class Height> void prepare(Height base){
        active=false;
        mesh.xyz.resize((nx+1)*(ny+1));
        mesh.index.clear();
        mesh.index.reserve(nx*ny*6);
        for(int i=0;i<=nx;++i)for(int j=0;j<=ny;++j){
            double x=west+i*.25,y=south+j*.25,h=base(x,y),sum=0;
            // Separable 3x3 binomial footprint, sigma 0.69 metres.
            for(int u=-1;u<=1;++u)for(int v=-1;v<=1;++v)
                sum+=(u?1:2)*(v?1:2)*base(x+u*.25,y+v*.25);
            // Protect the two crest cross sections and fade at the perimeter.
            double lock=ramp(2*(std::min)(fabs(x-528.),fabs(x-530.)));
            double dz=.06*tanh((sum/16-h)/.06)*weight(x,y)*lock;
            mesh.xyz[vertex(i,j)]={float(i*.9765625),float(j*.9765625),float(h+dz)};
        }
        for(int x=west;x<east;++x)for(int y=south;y<north;++y){
            int k=cell(x,y);
            mesh.start[k]=unsigned(mesh.index.size());
            for(int i=0;i<sub;++i)for(int j=0;j<sub;++j){
                unsigned a=vertex((x-west)*sub+i,(y-south)*sub+j);
                unsigned b=a+ny+1,c=a+1,d=b+1;
                if((x^y)&4)mesh.index.insert(mesh.index.end(),{a,b,c,d,c,b});
                else mesh.index.insert(mesh.index.end(),{a,b,d,a,d,c});
            }
            mesh.start[k+1]=unsigned(mesh.index.size());
        }
        active=true;
    }
    double height(double x,double y)const{
        double u=(x-west)*sub,v=(y-south)*sub;
        int i=int(u),j=int(v);u-=i;v-=j;
        int k=vertex(i,j);
        double a=mesh.xyz[k][2],b=mesh.xyz[k+ny+1][2],
               c=mesh.xyz[k+1][2],d=mesh.xyz[k+ny+2][2];
        if((int(x)^int(y))&4)
            return u+v<=1?a+u*(b-a)+v*(c-a):d+(1-u)*(c-d)+(1-v)*(b-d);
        return u>=v?a+u*(b-a)+v*(d-b):a+v*(c-a)+u*(d-c);
    }
};
extern Dune dune;

// World-space corridor, independent of camera and physics. Rasterize
// once at load so overlap tests never scan the polyline during draws.
struct Route {
    Store pinned;
    bool active=false;
    float mask[121][121]{};
    bool resident[24][24]{};
    void buildMask(){
        static const int path[][2]={
          {2050,-3750},{2200,-3775},{2325,-3825},{2425,-3950},{2500,-4075},
          {2625,-4050},{2775,-4050},{3025,-4200},{3175,-4200},{3325,-4175},
          {3475,-4125},{3625,-4075},{3750,-4050},{3900,-4125},{3950,-4250},
          {3925,-4400},{3975,-4525},{4100,-4625},{4325,-4825},{4400,-4950},
          {4350,-5075},{4400,-5225},{4450,-5350},{4375,-5475},{4225,-5525},
          {4075,-5500},{4050,-5625},{4125,-5750},{4275,-5800},{4400,-5850},
          {4550,-5875},{4600,-5875}};
        for(int i=0;i<=120;++i)for(int j=0;j<=120;++j){
            double best=1e9;
            for(unsigned k=1;k<sizeof(path)/sizeof(*path);++k){
                double dx=path[k][0]-path[k-1][0],dy=path[k][1]-path[k-1][1];
                double x=2050+i*25-path[k-1][0],y=j*25-6000-path[k-1][1];
                double t=(x*dx+y*dy)/(dx*dx+dy*dy);
                t=t<0?0:t>1?1:t;
                x-=t*dx;y-=t*dy;
                best=(std::min)(best,x*x+y*y);
            }
            mask[i][j]=float(Dune::ramp((120-sqrt(best))/35));
        }
    }
    static int cell(float u){return u<0?0:u>=120?119:int(u);}
    float weight(float x,float y)const{
        float u=(x-2050)/25,v=(y+6000)/25;
        if(u<0||v<0||u>120||v>120)return 0;
        int i=cell(u),j=cell(v);u-=i;v-=j;
        float a=mask[i][j]+u*(mask[i+1][j]-mask[i][j]);
        float b=mask[i][j+1]+u*(mask[i+1][j+1]-mask[i][j+1]);
        return a+v*(b-a);
    }
    bool overlaps(float x,float X,float y,float Y)const{
        if(X<=2050||x>=5050||Y<=-6000||y>=-3000)return false;
        int i1=cell((X-2050)/25)+1,j1=cell((Y+6000)/25)+1;
        for(int i=cell((x-2050)/25);i<=i1;++i)
            for(int j=cell((y+6000)/25);j<=j1;++j)
                if(mask[i][j]>0)return true;
        return false;
    }
    void prepare(){
        active=false;
        buildMask();
        pinned.capacity=576;
        pinned.reset();
        if(!pinned.ready)return;
        for(int i=0;i<24;++i)for(int j=0;j<24;++j){
            float x=2050.f+i*125,y=-6000.f+j*125;
            // Include the maximum clipped source triangle extent.
            resident[i][j]=overlaps(x-32,x+157,y-32,y+157);
            if(resident[i][j] && !pinned.get(i,j))return;
        }
        active=true;
    }
};
extern Route route;
// Clip in barycentric coordinates of the original material triangle.
// This preserves UV seams and winding even when the diagonals differ.
struct Corner { double u,v,z; };
inline double side(Corner p,int k){return k==0?p.u:k==1?p.v:1-p.u-p.v;}
inline int clip(Corner* p,int count,int k){
    Corner out[10];int n=0;
    for(int i=0;i<count;++i){
        Corner a=p[i],b=p[(i+1)%count];
        double l=side(a,k),r=side(b,k);
        if(l>=0)out[n++]=a;
        if((l<0&&r>0)||(l>0&&r<0)){
            double t=l/(l-r);
            out[n++]={a.u+t*(b.u-a.u),a.v+t*(b.v-a.v),a.z+t*(b.z-a.z)};
        }
    }
    std::copy(out,out+n,p);
    return n;
}
}
