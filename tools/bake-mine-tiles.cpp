// Run in a disposable game copy with an empty mine-tiles directory.
#include <cstdio>
#include <algorithm>
#include "../src/terrain/mine_tiles.h"
#include "../src/portable/terrain_height.h"
float grid[769][769];
uint16_t data[3][257*257];
float metres(double h){return float((h*1.5259021893143654e-05f-.5)*100+474.8999938964844f);}

#include "../src/portable/mine_toes.h"
#include <map>
#include <array>
#include <chrono>
ht2::MineToes toes;
int ox,oy;
float at(unsigned x,unsigned y){return grid[x][y];}
double Grid_HeightAt(int,int,const float* p){
 double x=ox+p[0]/3.90625,y=oy+p[1]/3.90625;
 unsigned i=std::min(767u,unsigned(x)),j=std::min(767u,unsigned(y));
 // Query the interior limit at the external edge.
 return ht2::physics::terrainCellHeight(i,j,i+1,j+1,x-i,float(y-j),at)+
 toes.correction(std::min(x,767.99999999),std::min(y,767.99999999),at);
}
struct MineVertex{float v[10];};
struct Builder{
 int grid=0;
    static MineVertex midpoint(const MineVertex &a, const MineVertex &b) {
        MineVertex out;
        for (int i = 0; i < 10; ++i)
            out.v[i] = (a.v[i] + b.v[i]) * 0.5f;
        return out;
    }
#include "../src/terrain/mine_subdivision.inc"
};
int main(){
 unsigned checks[580]={1};
 auto start=std::chrono::steady_clock::now();

 for(int t=0;t<3;t++){
  char path[120];sprintf(path,"ENV/terrain%d.raw",t);
  FILE*f=fopen(path,"rb");if(!f||fread(data[t],2,257*257,f)!=257*257)return 1;rewind(f);checks[t+1]=mine_tiles::checksum(f);if(ferror(f))return 1;fclose(f);
 }
 for(unsigned x=0;x<=768;x++)for(unsigned y=0;y<=768;y++){
  unsigned tx=x/257,ty=y/257;
  int tile=tx+ty!=2?2:((tx==0&&771-y<=257-x)||(tx==2&&771-x<=257-y))?1:0;
  auto t=data[tile];int i=x%257*257+y%257;
  {
   float v=metres(t[i]);
   if(x>=629&&x<644&&y>=33&&y<40){
    unsigned a=x&~3u,b=y&~3u;
    auto floor=ht2::physics::terrainCellHeight(a,b,a+4,b+4,(x-a)*.25,(y-b)*.25f,[&](unsigned l,unsigned r){return float(t[(l-514)*257+r]);});
    v=std::max(v,metres(floor));
   }
   grid[x][y]=v;
  }
 }

 toes.prepare(at);
 Builder b; Builder::Patch patch;
 unsigned long long total=0;
 for(ox=0;ox<768;ox+=32)for(oy=0;oy<768;oy+=32){
   std::map<std::array<float,2>,unsigned> ids;
   std::vector<std::array<float,3>> verts;
   std::vector<unsigned> indices,offsets;
   for(int i=0;i<32;++i)for(int j=0;j<32;++j){
     offsets.push_back(indices.size());
     Builder::Point q[4];bool lifted=false;
     for(int k=0;k<4;k++){
       int x=i+(k==1||k==2),y=j+(k>=2);
       MineVertex v={{x*3.90625f,y*3.90625f}};
       float h=float(Grid_HeightAt(0,0,v.v));
       lifted|=h>at(ox+x,oy+y);
       q[k]={v,h,h};
     }
     if((i^j)&4)std::rotate(q,q+1,q+4);
     for(int k=1;k<=2;++k){
       patch.clear();
       if(lifted)b.split(patch,q[0],q[k],q[k+1],0);
       else patch={q[0],q[k],q[k+1]};
       for(auto &pt:patch){
         auto v=pt.source.v;
         auto r=ids.emplace(std::array<float,2>{v[0],v[1]},verts.size());
         if(r.second)verts.push_back({v[0],v[1],pt.height});
         indices.push_back(r.first->second);
       }
     }
   }
   offsets.push_back(indices.size());   std::vector<unsigned> fixed,starts;
   auto stitch=[&](auto&& self,unsigned a,unsigned b,unsigned c,int depth)->void{
      unsigned t[]={a,b,c};
      for(int k=0;k<3 && depth<22;++k){
        unsigned l=t[k],r=t[(k+1)%3],s=t[(k+2)%3];
        auto hit=ids.find({(verts[l][0]+verts[r][0])*.5f,(verts[l][1]+verts[r][1])*.5f});
        if(hit==ids.end()||hit->second==l||hit->second==r||hit->second==s)continue;
        self(self,l,hit->second,s,depth+1);self(self,hit->second,r,s,depth+1);return;
      }
      fixed.insert(fixed.end(),{a,b,c});
   };
   for(unsigned cell=0;cell<1024;++cell){
     starts.push_back(fixed.size());
     for(unsigned j=offsets[cell];j<offsets[cell+1];j+=3)
        stitch(stitch,indices[j],indices[j+1],indices[j+2],0);
   }
   starts.push_back(fixed.size());indices.swap(fixed);offsets.swap(starts);
   total+=indices.size()/3;
   char name[128];sprintf(name,"mine-tiles/%02d-%02d.bin",ox/32,oy/32);
   FILE*f=fopen(name,"wbx");if(!f)return 2;
   unsigned header[]={0x31475448,unsigned(ox),unsigned(oy),unsigned(verts.size()),unsigned(indices.size())};
   fwrite(header,4,5,f);fwrite(offsets.data(),4,offsets.size(),f);
   fwrite(verts.data(),12,verts.size(),f);fwrite(indices.data(),4,indices.size(),f);
   if(ferror(f)||fclose(f))return 3;
   f=fopen(name,"rb");if(!f)return 4;
   checks[4+ox/32*24+oy/32]=mine_tiles::checksum(f);
   if(ferror(f)||fclose(f))return 4;
 }
 FILE* manifest=fopen("mine-tiles/checks.bin","wbx");
 if(!manifest||fwrite(checks,4,580,manifest)!=580||fclose(manifest))return 5;
 printf("%llu triangles %.3f seconds\n",total,std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count());
}
