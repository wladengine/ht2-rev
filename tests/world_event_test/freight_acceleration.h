// Longitudinal rolling-road control. The normal cab engine and automatic
// gearbox drive ideal gripping rollers. Both controllers see the same load.
#include "../../src/truck/rival_shift.h"

extern "C" void __fastcall Car_DriveStep(BYTE*);
extern "C" BYTE* __fastcall History_Construct(BYTE*, void*, int, float, int, int);
extern "C" double Window_Parabola(float), Window_Cosine(float);
extern "C" double Car_RivalRoadStep(int,double,double,double,double,double);
extern "C" void Player_CargoSums(BYTE*,double*,double*);
extern "C" double Ai_PrescribeAdvance(int);

extern "C" double Car_EngineTorque(float,float,float,float);
extern "C" double Car_WheelForce(int,float,int);

static short freightManualShift(BYTE* cab, BYTE* tech, int model, double speed) {
    int gear=field<int>(cab,7196), top=field<int>(tech,48);
    if (field<int>(cab,7204) || gear<2 || gear>top) return 0;
    auto force=[&](int g) {
        float rpm=float(speed*field<float>(tech,112+4*g)*field<float>(tech,108)/
                        (6.2831852*field<float>(tech,4)));
        if (rpm>3*field<float>(tech,172)) return 0.;
        return Car_WheelForce(model,float(Car_EngineTorque(rpm,field<float>(tech,172),field<float>(tech,96),1.f)),g);
    };
    double minimum=force(gear)*1.08;
    if (gear<top && force(gear+1)>minimum) return short(21+gear);
    if (gear>2 && force(gear-1)>minimum) return short(19+gear);
    return 0;
}

static void freightAcceleration(BYTE* racer, int model, double slope, double dt, double pace, bool manual) {
    BYTE* tech = global(0x6978c8) + 2416 * model;
    BYTE clock[3000] = {}, cab[16760] = {};
    BYTE*& gameClock = field<BYTE*>(global(0x6974c4), 0);
    BYTE* previousClock = gameClock;
    gameClock = clock;
    double cargo = 0, volume = 0;
    Player_CargoSums(racer,&cargo,&volume);
    require(fabs(cargo-5000)<.001, "weighed five-tonne cargo");
    const double mass = field<float>(tech,0) + cargo;
    const double grade = slope / sqrt(1+slope*slope);
    field<int>(cab,2252) = model;
    field<float>(cab,9792) = (float)mass;
    // An equivalent driven roller supplies the same speed at every wheel.
    // This stand does not instantiate the chassis, tyre contacts or suspension.
    field<int>(cab,3540) = 1;
    field<int>(cab,7092) = 1;
    field<float>(cab,7024)=field<float>(tech,4);
    field<int>(cab,7192)=field<int>(tech,48);
    for(int g=0;g<=field<int>(cab,7192);++g)
        field<float>(cab,7236+4*g)=field<float>(tech,112+4*g)*field<float>(tech,108);
    field<float>(cab,7304)=field<float>(tech,172);
    field<float>(cab,7308)=field<float>(tech,100);
    field<float>(cab,16060)=field<float>(cab,16072)=field<float>(tech,96);
    field<float>(cab,16112)=field<float>(cab,16124)=1;
    field<float>(cab,16320)=field<float>(cab,16332)=1;
    field<int>(cab,7188)=manual ? 0 : 1; field<int>(cab,7196)=2; field<int>(cab,7200)=-1;
    field<float>(cab,7216)=.5f; field<float>(cab,7220)=.005f; field<float>(cab,7224)=.1f;
    field<float>(cab,7232)=.5f; field<float>(cab,15316)=100;
    field<short>(cab,9988)=1; field<BYTE>(cab,9984)=2; field<float>(cab,9996)=1;
    field<int>(cab,6948)=2; field<int>(cab,10100)=1;
    History_Construct(cab+6960,0,(int)Window_Parabola,.5f,0,0);
    History_Construct(cab+6992,0,(int)Window_Cosine,.7f,0,0);
    RivalShift pacedShift{}, freeShift{};
    auto roadStep = [&](double speed, double request, RivalShift& shift, bool newTick) {
        const double roadGrade = speed > .5 ? grade : 0.;
        if (useFreightManualGears)
            return Car_RivalManualStep(model, mass, speed, roadGrade, dt, request, shift, newTick) / dt;
        return Car_RivalRoadStep(model, mass, speed, roadGrade, dt, request) / dt;
    };
    double vp=0, va=0, freeSpeed=0;
    const double start=field<double>(global(0x68a820),0);
    fprintf(report,"MODEL %d cargo %.3f mass %.3f grade %.6f dt %.3f pace %.3f\n",model,cargo,mass,grade,dt,pace);
    fprintf(report,"tick,player,ai,unrestricted,request,reachable,force,gear,rpm,shift\n");
    for(int tick=1;tick<=int(120/dt+.5);++tick) {
        const double time=tick*dt;
        field<double>(clock,2960)=dt;
        field<double>(clock,2968)=time;
        field<double>(global(0x68d0f0),0)=start+time-dt;
        field<double>(global(0x68a820),0)=start+time;
        field<double>(global(0x66c6a0),0)=pace;
        field<float>(cab,3528)=field<float>(cab,3524)=(float)vp;
        field<short>(cab,10054)=manual ? freightManualShift(cab,tech,model,vp) : 0;
        Car_DriveStep(cab);
        const float force=field<float>(cab,7316);
        vp+=( (force-Car_Resistance(model,(float)vp,(float)mass))/mass - 9.81*grade)*dt;
        if(vp<0) vp=0;
        const double request=Ai_PrescribeAdvance((int)racer)/dt;
        const double reachable=roadStep(va, 1000., pacedShift, true);
        va=roadStep(va, request*dt, pacedShift, false);
        freeSpeed=roadStep(freeSpeed, 1000., freeShift, true);
        require(_finite(vp) && _finite(va) && vp<100 && va>=0 && va<100, "finite rig speed");
        fprintf(report,"%d,%.8f,%.8f,%.8f,%.8f,%.8f,%.3f,%d,%.4f,%d\n",tick,vp,va,freeSpeed,request,reachable,force,field<int>(cab,7196),field<float>(cab,7300),field<int>(cab,7204));
    }
    if (useFreightManualGears && pace > 0)
        require(va > 60. / 3.6 && freeSpeed > 60. / 3.6, "held gear pulls through the climb");
    for (int history : {6960, 6992}) {
        ::operator delete(field<void*>(cab,history+8));
        ::operator delete(field<void*>(cab,history+12));
    }
    gameClock = previousClock;
}
