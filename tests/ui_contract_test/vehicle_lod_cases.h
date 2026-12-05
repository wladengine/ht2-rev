extern bool forceHighestVehicleLOD;
extern bool forceHighestWorldLOD;
extern "C" int __fastcall Lod_Draw(BYTE*,void*,int,BYTE*);
extern "C" int __fastcall Sce_5f9630(BYTE*,void*,int,int);
extern "C" int __fastcall Sce_5f9680(BYTE*,void*,int,int,int,int);
extern "C" int __fastcall Sce_5f8f10(BYTE*,void*,int,BYTE*);
extern "C" int __fastcall Sce_5f8f70(BYTE*,void*,int,int,int,int);

namespace vehicle_lod {
static BYTE* drawn;
static int __fastcall Draw(BYTE* node,void*,int,int) { drawn=node; return 1; }
static int __fastcall Draw56(BYTE* node,void*,int,int,int,int) { drawn=node; return 1; }

static bool World() {
    // An aa.b3d building uses the same Gate_3 mesh name in successively
    // larger spherical bands. Distances here are synthetic.
    BYTE spheres[2][68]={}, meshes[2][88]={}, view[8460]={}, lod[84]={};
    float shapes[2][4]={{0,0,0,20},{0,0,0,30}};
    float matrix[12]={1,0,0,0,1,0,0,0,1};
    void* leaves[15]={}, *nodes[15]={};
    leaves[12]=(void*)Draw; leaves[14]=(void*)Draw56;
    nodes[12]=(void*)Sce_5f8f10; nodes[14]=(void*)Sce_5f8f70;
    BYTE* branches[2][2]={{meshes[0],spheres[1]},{meshes[1],nullptr}};
    for(int i=0;i<2;++i) {
        F(void**,spheres[i],0)=nodes; F(int,spheres[i],16)=8;
        F(BYTE**,spheres[i],48)=branches[i]; F(int,spheres[i],52)=2;
        F(int,spheres[i],56)=1; F(float*,spheres[i],64)=shapes[i];
        F(void**,meshes[i],0)=leaves; F(int,meshes[i],16)=3;
        F(const char*,meshes[i],12)="Gate_3";
    }
    BYTE* bands[]={meshes[0],meshes[1]};
    float thresholds[]={10,20};
    F(BYTE**,lod,48)=bands; F(int,lod,52)=2; F(float*,lod,80)=thresholds;
    const float distances[]={5,20,25,30,35};
    int errors=0, cases=0;
    for(int force=0;force<2;++force) {
        forceHighestWorldLOD=force!=0;
        for(int matching=0;matching<2;++matching) for(float distance:distances) {
            F(const char*,meshes[1],12)=matching ? "Gate_3" : "Other";
            F(float,view,3236)=distance; matrix[9]=-distance;
            BYTE* want=distance>30 ? nullptr : distance<=20 || (force && matching) ? meshes[0] : meshes[1];
            drawn=nullptr; Sce_5f8f10(spheres[0],nullptr,0,view);
            errors+=drawn!=want;
            drawn=nullptr; Sce_5f8f70(spheres[0],nullptr,0,(int)matrix,0,(int)view);
            errors+=drawn!=want; cases+=2;
        }
        // Axis-distance selects the first band near, projected size the last.
        for(int mode=0;mode<2;++mode) for(int distant=0;distant<2;++distant) {
            F(int,lod,56)=mode; F(float,lod,76)=5;
            F(float,view,4248)=distant ? 15.f : 5.f;
            F(float,view,2240+40)=distant ? 30.f : 10.f;
            F(float,view,4256)=1; F(int,view,1960)=99<<19;
            int idx=force || !distant ? mode : 1-mode;
            drawn=nullptr; Lod_Draw(lod,nullptr,0,view);
            errors+=drawn!=bands[idx]; ++cases;
        }
    }
    forceHighestWorldLOD=false;
    printf("world LOD draw selections=%d mismatches=%d\n",cases,errors);
    return errors==0;
}
static bool Run() {
    BYTE selector[64]={}, sphere[68]={}, high[88]={}, low[88]={}, preset[88]={};
    BYTE view[8460]={};
    float volume[4]={0,0,0,1200}, matrix[12]={1,0,0,0,1,0,0,0,1};
    BYTE* levels[]={sphere,preset};
    BYTE* meshes[]={high,low};
    void* leafMethods[15]={}, *sphereMethods[15]={};
    leafMethods[12]=(void*)Draw; leafMethods[14]=(void*)Draw56;
    sphereMethods[12]=(void*)Sce_5f8f10; sphereMethods[14]=(void*)Sce_5f8f70;
    F(void**,high,0)=F(void**,low,0)=F(void**,preset,0)=leafMethods;
    F(int,high,16)=17;
    F(void**,sphere,0)=sphereMethods;
    F(int,sphere,16)=8; F(int,sphere,56)=1; F(float*,sphere,64)=volume;
    F(BYTE**,sphere,48)=meshes; F(int,sphere,52)=2;
    F(BYTE**,selector,48)=levels; F(int,selector,52)=2;
    const float distances[]={1.f,1200.f,1201.f,8000.f};
    int errors=0, cases=0;
    for (int force=0; force<2; ++force) for (int geometry=0; geometry<2; ++geometry)
    for (int quality=0; quality<2; ++quality) for (float distance : distances)
    for (int hidden=0; hidden<2; ++hidden) {
        forceHighestVehicleLOD=force!=0;
        F(const char*,selector,12)=geometry ? "refer_GeometryKey" : "refer_DamageRKey";
        F(int,selector,56)=quality; sphere[40]=(BYTE)hidden;
        F(float,view,3236)=distance; matrix[9]=-distance;
        BYTE* expected=force && geometry ? high : quality ? preset : distance<=volume[3] ? high : low;
        if (hidden && expected!=preset) expected=nullptr;
        drawn=nullptr;
        Sce_5f9630(selector,nullptr,0,(int)view);
        errors+=drawn!=expected;
        drawn=nullptr;
        Sce_5f9680(selector,nullptr,0,(int)matrix,0,(int)view);
        errors+=drawn!=expected;
        cases+=2;
    }
    forceHighestVehicleLOD=false;
    printf("vehicle LOD draw selections=%d mismatches=%d\n",cases,errors);
    return errors==0;
}
}
