#include "../../src/terrain/mine_tiles.h"

int main() {
    using mine_tiles::exteriorWeight;
    if (exteriorWeight(-1,28)!=1 || exteriorWeight(0,28)!=1 ||
        exteriorWeight(14,28)!=.5f || exteriorWeight(28,28)!=0 ||
        exteriorWeight(29,28)!=0) return 15;
    for(int i=1;i<=280;++i)
        if(exteriorWeight(i*.1f,28)>exteriorWeight((i-1)*.1f,28))return 16;
    auto within = [](float x,float y){
        return mine_tiles::nearGrid(x,y,2050,5050,-6000,-3000,28);
    };
    if (within(1986,-3736) || !within(2022,-3750) || !within(2050,-3750) ||
        !within(4598,-5867) || within(5079,-4000) || within(2500,-6029) ||
        within(2500,-2971)) return 14;
    mine_tiles::Route route;
    route.buildMask();
    if(route.weight(2050,-3750)!=1 || route.weight(3495,-4131)!=1 ||
       route.weight(4120,-5505)!=1 || route.weight(4598,-5867)!=1 ||
       route.weight(4900,-3200)!=0 || route.weight(2049,-3750)!=0)return 12;
    for(int x=2050;x<5050;x+=13)for(int y=-6000;y<-3000;y+=13)
        if(route.weight(float(x),float(y))>0 &&
           !route.overlaps(float(x-1),float(x+1),float(y-1),float(y+1)))return 13;
    mine_tiles::Dune dune;
    auto ridge=[](double x,double){return 460.-std::fabs(x-520.);};
    dune.prepare(ridge);
    if(dune.contains(540,120) || !dune.contains(520,120))return 8;
    double cut=460-dune.height(520,120);
    if(cut<=0 || cut>.0601 || dune.height(520,114)!=460)return 9;
    dune.prepare([](double x,double){return 460.-std::fabs(x-530.);});
    if(dune.height(530,120)!=460)return 10;
    for(size_t i=0;i<dune.mesh.index.size();i+=3){
        double x=0,y=0,z=0;
        for(int j=0;j<3;++j){
            auto v=dune.mesh.xyz[dune.mesh.index[i+j]];
            x+=v[0];y+=v[1];z+=v[2];
        }
        if(std::fabs(dune.height(504+x/11.71875,114+y/11.71875)-z/3)>1e-6)return 11;
    }
    using S=mine_tiles::Shore;
    if(S::weight(3495,-4140)!=1 || S::weight(3495,-4250)!=0 ||
       S::weight(3495,-4242.1875f)!=.5f || S::weight(2550,-4100)!=0) return 7;
    mine_tiles::Cliff c{};
    double z=0;
    if(c.height(416,480,z)) return 1;
    auto& t=c.tiles[1];
    constexpr float h=3.90625f;
    t.xyz={{0,0,450},{h,0,450},{0,h,450},{h,h,458}};
    t.index={0,1,2,3,1,2};
    t.start[1]=6;
    c.active=true;
    if(!c.height(416.25,480.25,z) || z!=450) return 2;
    if(!c.height(416.75,480.75,z) || z!=454) return 3;
    if(!c.height(416.5,480.5,z) || z!=450) return 4;
    if(c.height(448,480,z) || c.height(416,512,z)) return 5;
    if(c.weight(416,500)!=1 || c.weight(384,500)!=0 ||
       c.weight(386,500)!=.5f) return 6;
}
