extern "C" void Ai_TruckerNextOrder(BYTE*);
extern "C" void Ai_TakeOrder(int, const BYTE*);
extern "C" int Player_SwapVehicles(BYTE*, BYTE*, int);
extern "C" int Player_Hire(BYTE*, BYTE*);
extern "C" void Player_GrantLicences(BYTE*, double, int);
extern "C" int Ai_LoadPresent(BYTE*, BYTE*, int*);
extern "C" BYTE** Player_RandomTradePartner2(BYTE**, BYTE*, BYTE*, BYTE*, DWORD*);
extern "C" int Ai_GetPlayerOrderInfo(BYTE*, unsigned, BYTE*);
extern "C" BYTE* __fastcall Fx_InitState(BYTE*, void*);
extern "C" void Car_ApplyPlayerSettings(BYTE*);
extern "C" float Car_BestGear(int, float, int*, float*);
extern "C" double Car_EngineTorque(float, float, float, float);
extern "C" double Car_WheelForce(int, float, int);
extern "C" double Car_Resistance(int, float, float);
extern "C" void Road_PositionCostBest(int, RoadPosition, RoadPosition, double*);
extern "C" void Player_Place(BYTE*, RoadPosition);
extern "C" void Ai_AddCompetitor();
extern "C" int Ai_ProcessMove(int);
extern "C" void Ai_CalculatePlayerSpeedsAndFares();
#ifndef STOCK_WORLD
extern bool gradualFreightRivals;
extern bool useFreightRivalDrivetrain;
extern bool useFreightManualGears;
#endif

#ifndef STOCK_WORLD
#include "../../src/ai/freight_admission.h"
#include "../../src/ai/kiosk_hires.h"
extern "C" void AI_SaveToStorage(IStorage*);
#endif

namespace fleet_review {
#ifndef STOCK_WORLD
extern "C" bool Ai_KioskNearestHire(int, const char**, const char**, double*, int*, int*);
extern "C" int Ai_KioskRingStatus(int*);
static void kiosk(BYTE* driver, int depot, BYTE* head)
{
    BYTE** markets = field<BYTE**>(global(0x68cc98), 0);
    BYTE** end = field<BYTE**>(global(0x68cc9c), 0);
    BYTE* bay = nullptr;
    int market = -1;
    for (BYTE** m = markets; m != end; ++m) {
        BYTE* first = field<BYTE*>(*m, 28);
        for (BYTE* b = first; b != field<BYTE*>(*m, 32); b += 36) {
            field<unsigned>(b, 4) = 0;
            if (!bay) { bay = b; market = int(m - markets); }
        }
    }
    require(bay != nullptr, "market bay");
    const char *name, *town;
    double distance = -1.;
    int sector, wait;
    require(!Ai_KioskNearestHire(depot,&name,&town,&distance,&sector,&wait), "empty market");
    field<BYTE*>(bay,8)=driver;
    field<unsigned>(bay,4)=2;
    field<int>(driver,100)=257;
    field<BYTE*>(driver,176)=head;
    field<int>(driver,120)=market;
    field<int>(driver,124)=0;
    field<unsigned>(driver,96)&=~0x400u;
    require(!Ai_KioskNearestHire(depot,&name,&town,&distance,&sector,&wait),"en route reservation");
    field<const char*>(driver,272)="Anton";
    field<unsigned>(driver,96)|=0x400;
    bool shown=false;
    for (BYTE** m=markets; m!=end && !shown; ++m) {
        BYTE* first=field<BYTE*>(*m,28);
        for (BYTE* b=first; b!=field<BYTE*>(*m,32) && !shown; b+=36) {
            field<BYTE*>(b,8)=driver;
            field<unsigned>(b,4)=2;
            field<int>(driver,120)=int(m-markets);
            field<int>(driver,124)=int(b-first)/36;
            RoadPosition at={-1,field<int>(b,0),0.,0,0,0,-1};
            field<RoadPosition>(driver,40)=at;
            shown=Ai_KioskNearestHire(depot,&name,&town,&distance,&sector,&wait);
            if (!shown) field<unsigned>(b,4)=0;
        }
    }
    require(shown && name==field<char*>(driver,272) &&
            *name && *town && distance>=0,"arrived driver and map town");
    fprintf(report,"arrived driver notice distance %.2f m\n",distance);
    // Three independent sites at the same reachable junction. Market and bay order
    // break the road-distance tie, even when all nine drivers share a name.
    BYTE occupants[9][320] = {};
    BYTE lots[3][40] = {};
    BYTE slots[3][4][36] = {};
    BYTE* testMarkets[] = {lots[0], lots[1], lots[2]};
    for (int m = 0, n = 0; m < 3; ++m) {
        int size = m == 2 ? 1 : 4;
        field<BYTE*>(lots[m],28) = slots[m][0];
        field<BYTE*>(lots[m],32) = slots[m][0] + size * 36;
        for (int j = 0; j < size; ++j, ++n) {
            memcpy(occupants[n], driver, sizeof occupants[n]);
            field<int>(occupants[n],120) = m;
            field<int>(occupants[n],124) = j;
            field<int>(slots[m][j],0) = field<RoadPosition>(driver,40).node;
            field<unsigned>(slots[m][j],4) = 2;
            field<BYTE*>(slots[m][j],8) = occupants[n];
        }
    }
    field<BYTE**>(global(0x68cc98),0) = testMarkets;
    field<BYTE**>(global(0x68cc9c),0) = testMarkets + 3;
    KioskHireOffer offers[9];
    require(Ai_KioskHireOffers(depot,offers,9) == 8, "two complete markets, third excluded");
    for (int i = 0; i < 8; ++i)
        require(offers[i].market == i / 4 && offers[i].metres == distance, "stable site and bay order");
    field<unsigned>(occupants[0],96) &= ~0x400u;
    require(Ai_KioskHireOffers(depot,offers,9) == 7 && offers[3].market == 1,
            "3+4 drivers, third market still excluded");
    for (int i = 1; i < 4; ++i) field<unsigned>(occupants[i],96) &= ~0x400u;
    require(Ai_KioskHireOffers(depot,offers,9) == 5 && offers[0].market == 1 && offers[4].market == 2,
            "empty market does not use a place");
    field<BYTE**>(global(0x68cc98),0) = markets;
    field<BYTE**>(global(0x68cc9c),0) = end;
    fprintf(report,"kiosk 4+4 and 3+4 bays, two-site cap, empty market and reservation passed\n");
    field<BYTE*>(driver,176)=driver;
    require(!Ai_KioskNearestHire(depot,&name,&town,&distance,&sector,&wait),"hired driver removed");
    int minutes;
    field<int>(global(0x66c6e0),0)=2;
    field<double>(global(0x66c6d8),0)=field<double>(global(0x68a820),0);
    field<double>(global(0x66c6f8),0)=90.;
    require(Ai_KioskRingStatus(&minutes)==2 && minutes>0,"ring countdown");
    field<int>(global(0x66c6e0),0)=1;
    require(Ai_KioskRingStatus(&minutes)==1 && minutes==0,"race in progress");
    fprintf(report,"kiosk reserved / arrived / hired / countdown / racing passed\n");
}
#endif

// Straight, level, full-throttle reference for a future road-controlled
// rival. These are steady force samples, without clutch or shift delays.
static void rivalModels() {
    for (int model : {19, 24, 31, 34}) {
        BYTE* tech = global(0x6978c8) + model * 2416;
        const char* name = reinterpret_cast<char*>(tech + 2206);
        require(!strcmp(name, model == 19 ? "KamazR" : model == 24 ? "DafR" :
                              model == 31 ? "Kamaz" : "Daf"), "known model from vehicle.tech");
        for (float cargo : {0.f, 5000.f}) {
            const float mass = field<float>(tech, 0) + cargo;
            int gear = 0;
            float rpm = 0;
            const float top = ROUTINE(Car_BestGear, 0x507710)(model, mass, &gear, &rpm);
            require(top > 0 && gear >= 2 && mass > 5000, "loaded drivetrain table");
            fprintf(report, "%s mass=%.0f top_kmh=%.2f", name, mass, top * 3.6);
            for (float speed : {10.f, 20.f}) {
                double force = 0;
                for (int g = 2; g <= field<int>(tech, 48); ++g) {
                    const float shaft = float(speed * field<float>(tech, 108) * field<float>(tech, 112 + 4*g)
                                              / (6.2831852 * field<float>(tech, 4)));
                    const float torque = float(ROUTINE(Car_EngineTorque, 0x507380)(
                        shaft, field<float>(tech, 172), field<float>(tech, 96), 1.f));
                    const double candidate = ROUTINE(Car_WheelForce, 0x507490)(model, torque, g);
                    if (candidate > force) force = candidate;
                }
                const double drag = ROUTINE(Car_Resistance, 0x5074d0)(model, speed, mass);
                fprintf(report, " a%.0f=%.4f", speed, (force - drag) / mass);
            }
            fprintf(report, "\n");
        }
    }
}
static void checkOrderDeadline(BYTE* human) {
    BYTE order[144] = {}, info[192] = {};
    BYTE* hold = field<BYTE*>(human, 520);
    if (!hold || field<int>(hold, 4) == -1)
        hold = field<BYTE*>(human, 516);
    require(hold && field<int>(hold, 4) >= 0, "active vehicle for order deadline");
    field<int>(order, 4) = field<int>(order, 8) = -1;
    field<int>(order, 12) = 1;
    field<double>(order, 56) = 1.;
    field<unsigned long long>(order, 72) = 0x7ff8000000000051ull;
    field<BYTE*>(hold, 28) = order;
    field<BYTE*>(hold, 32) = field<BYTE*>(hold, 36) = order + sizeof order;
    ROUTINE(Fx_InitState, 0x4d06a0)(info, nullptr);
    int result = ROUTINE(Ai_GetPlayerOrderInfo, 0x442350)(human, 0, info);
    unsigned short status;
    __asm fnstsw status
    require(result == 0 && info[184] == 1 && field<unsigned long long>(info, 168) == 0 &&
            (status & 0x4500) == 0x4500, "unordered remaining time becomes positive zero");
    fprintf(report, "order deadline valid=%u remaining=0 relation=%04x\n", info[184], status & 0x4500);
}

static void checkVehicleSettingsRounding() {
    BYTE car[20640] = {};
    field<BYTE*>(car, 20636) = field<BYTE*>(global(0x68b990), 0);
    double value = 1.00000009;
    float rounded;
    unsigned short before, after;
    __asm {
        fld value
        fstp rounded
        fnstsw before
    }
    ROUTINE(Car_ApplyPlayerSettings, 0x520000)(car);
    __asm fnstsw after
    require((before & 0x200) && before == after, "no-driver settings preserve incoming x87 state");
    fprintf(report, "vehicle settings incoming=%04x outgoing=%04x\n", before, after);
}

static int count(BYTE* p, int off, int stride) {
    return int(field<BYTE*>(p, off + 4) - field<BYTE*>(p, off)) / stride;
}
#ifndef STOCK_WORLD
static void reloadAdmission(BYTE* settings, bool expired) {
    IStorage* storage=nullptr;
    require(SUCCEEDED(StgOpenStorage(L"admission.stg",nullptr,STGM_READ|STGM_SHARE_EXCLUSIVE,0,0,&storage)),
            "open saved admission in fresh process");
    gradualFreightRivals=true;
    settings[24]=1;
    ROUTINE(Ai_StartGame,0x434780)((const char*)storage,0,settings);
    storage->Release();
    const auto& w=freight_admission::Current();
    BYTE* head=field<BYTE*>(global(0x68b990),0);
    BYTE* human=nullptr;
    BYTE* next=nullptr;
    for (BYTE* p=field<BYTE*>(head,0); p!=head; p=field<BYTE*>(p,0)) {
        if (field<int>(p,92)==1) human=p;
        BYTE* cab=field<BYTE*>(p,516);
        if (!next && field<int>(p,92)==2 && !field<BYTE*>(p,520) && cab &&
            !count(cab,28,144) && !field<BYTE>(p,496) && field<int>(p,100)<5) next=p;
    }
    auto roster=[] { return field<BYTE**>(global(0x68a984),0)-field<BYTE**>(global(0x68a980),0); };
    require(human && next && roster()==1 && w.gate>=0 && w.sourceTown>=0,"restored roster and active posting");
    BYTE* goods=field<BYTE*>(field<BYTE*>(human,516),28);
    require(field<int>(goods,0)==w.cargo && field<int>(goods,12)==w.destination &&
            field<double>(goods,80)==w.pickup,"posting matches loaded consignment and rebased pickup");
    BYTE* town=field<BYTE**>(global(0x68cec0),0)[w.sourceTown];
    BYTE* gate=field<BYTE*>(town,28)+w.gate*16;
    BYTE* offer=field<BYTE*>(gate,12);
    require(offer && field<double>(offer,16)==w.closes,"warehouse and admission deadlines rebase together");
    BYTE* cab=field<BYTE*>(next,516);
    field<int>(cab,0)=field<int>(cab,4)=8;
    field<int>(next,128)=field<int>(town,24);
    field<int>(next,132)=w.gate;
    RoadPosition start={-1,field<int>(gate,0),0.,0,0,0,-1};
    ROUTINE(Player_Place,0x4786a0)(next,start);
    field<int>(next,100)=3;
    field<double>(global(0x68a820),0)=w.closes+(expired ? 1. : -1.);
    ROUTINE(Ai_ActOnArrival,0x419cb0)(next);
    Ai_AddCompetitor();
    require(count(cab,28,144)==1 && roster()==(expired ? 1 : 2),"loaded race respects original posting cutoff");
    fprintf(report,"reload %s: cargo=%d roster=%d\n",expired ? "expired" : "open",w.cargo,int(roster()));
}
#endif

static void hiring(BYTE* human) {
    BYTE* head = field<BYTE*>(global(0x68b990), 0);
    BYTE* ai[3] = {};
    int n = 0;
    for (BYTE* p = field<BYTE*>(head, 0); p != head && n < 3; p = field<BYTE*>(p, 0))
        if (field<int>(p, 92) == 2 && field<BYTE*>(p, 176) == head && !count(p, 160, 16) && field<BYTE*>(p, 516))
            ai[n++] = p;
    require(n == 3, "three independent AI drivers");
    BYTE* boss = ai[0];
    BYTE* driver = ai[1];
    BYTE* savedLicenceEnd = field<BYTE*>(human,148);
    field<BYTE*>(human,148) = field<BYTE*>(human,144);
    const double originalMoney = field<double>(human,136);
    const int originalStaff = count(human,160,16);
    require(ROUTINE(Player_Hire,0x476bc0)(human,driver)==-3 &&
            count(human,144,8)==0 && field<double>(human,136)==originalMoney &&
            count(human,160,16)==originalStaff && field<BYTE*>(driver,176)==head,
            "no licence: refused without payment or transfer");
    field<BYTE*>(human,148) = savedLicenceEnd;
    fprintf(report,"no licence: fee=0 staff change=0 driver independent\n");
    for (BYTE* p : {human, boss}) {
        field<double>(p, 136) = 10000000.;
        ROUTINE(Player_GrantLicences, 0x4774e0)(p, 300., 2);
    }
    const int availableLicences = count(human,144,8);
    const double driverBalance = field<double>(driver,136);
    field<double>(human,136) = 0.;
    require(ROUTINE(Player_Hire,0x476bc0)(human,driver)==-6 &&
            field<double>(human,136)==0. && field<double>(driver,136)==driverBalance &&
            count(human,144,8)==availableLicences && count(human,160,16)==originalStaff &&
            field<BYTE*>(driver,176)==head, "unaffordable hire preserves money, licence and employment");
    fprintf(report,"unaffordable hire: refused, no licence or funds transferred\n");
    field<double>(human,136) = 10000000.;
    require(ROUTINE(Player_Hire, 0x476bc0)(human, driver) == 0, "employee joins human");
    require(ROUTINE(Player_Hire, 0x476bc0)(boss, ai[2]) == 0, "rival forms firm");
    double money = field<double>(boss, 136);
    int licences = count(boss, 144, 8);
    int result = ROUTINE(Player_Hire, 0x476bc0)(boss, driver);
    require(result == -4 && field<BYTE*>(driver, 176) == human && count(boss, 160, 16) == 1 &&
                count(human, 160, 16) == 1 && licences == count(boss, 144, 8) && money == field<double>(boss, 136),
            "rival cannot take contracted employee");
    fprintf(report, "hire free=0 employed=%d original_owner=1 rival_staff=1 fee=0 licences_spent=0\n", result);

    // Limit the real selector to one uninstantiated road vehicle outside the human fleet.
    BYTE* rival = boss;
    field<int>(rival, 84) = -1;
    field<int>(rival, 96) &= ~1;
    rival[496] = 0;
    BYTE* end = field<BYTE*>(rival, 0);
    DWORD* rng = reinterpret_cast<DWORD*>(global(0x68b9c8));
    BYTE* ownHold = field<BYTE*>(human, 516);
    BYTE* otherHold = field<BYTE*>(rival, 516);
    auto roster = reinterpret_cast<BYTE***>(global(0x68a980));
    // One passenger-car competitor (ai[2]) to exercise the mixed-field branch.
    BYTE* row[1] = {ai[2]};
    field<int>(field<BYTE*>(ai[2], 516), 4) = 8;
    for (int actor : {8, 12, 92})
        for (int opponent : {92, 140})
            for (int occupied : {0, 1}) {
                field<int>(ownHold, 4) = actor;
                field<int>(otherHold, 4) = opponent;
                field<int>(rival, 100) = 0;
                roster[0] = row;
                roster[1] = row + occupied;
                BYTE* picked = nullptr;
                ROUTINE(Player_RandomTradePartner2, 0x45e520)(&picked, rival, end, human, rng);
                fprintf(report, "rival player_model=%d candidate_model=%d light_in_field=%d selected=%d\n", actor,
                        opponent, occupied, picked == rival);
                require(picked == ((opponent == 92 && (actor == 92 || occupied)) ? rival : end),
                        "vehicle eligibility");
            }
    field<int>(rival, 100) = 5;
    BYTE* picked;
    ROUTINE(Player_RandomTradePartner2, 0x45e520)(&picked, rival, end, human, rng);
    require(picked == end, "Ring driver excluded");
}
extern "C" double Ai_CarTargetSpeed(int);
static double accelerationTestTarget(int) { return 28.; }

static void driveFreightRival(BYTE* racer, bool daf, bool limited, int milliseconds) {
    // Both engines receive the same request throughout the eight-second acceleration
    // run. The independent race fixture exercises actual cornering and route choice.
    approach::frameDouble(ROUTINE(Ai_CarTargetSpeed,0x4d5c50),accelerationTestTarget);
    const int model = daf ? 24 : 19;
    BYTE** types = field<BYTE**>(global(0x68cfd8), 0);
    BYTE** end = field<BYTE**>(global(0x68cfdc), 0);
    int vehicle = -1;
    for (BYTE** it = types; it != end; ++it)
        if (field<int>(*it, 64) == model) { vehicle = int(it - types); break; }
    BYTE* truck = field<BYTE*>(racer, 516);
    require(vehicle >= 0 && truck && !field<BYTE*>(racer, 520) && field<int>(racer, 100) == 4,
            "road racer with single loaded truck");
    field<int>(truck, 0) = field<int>(truck, 4) = vehicle;
    require(count(truck, 28, 144) == 1, "one consignment for acceleration comparison");
    BYTE* order = field<BYTE*>(truck, 28);
    BYTE* goods = field<BYTE*>(global(0x68ccb8), 0) + 104 * field<int>(order, 0);
    field<double>(order, 56) = 5000. / field<double>(goods, 16);
    Point initial;
    ROUTINE(Road_PointOf, 0x435bf0)(&initial, field<RoadPosition>(racer, 40));
    field<Point>(racer, 288) = initial;
    field<Point>(racer, 352) = {};
#ifndef STOCK_WORLD
    useFreightRivalDrivetrain = limited;
#endif
    const double start = field<double>(global(0x68a820), 0);
    char filename[80];
    sprintf(filename, "rival-drive-%s-%s-%d.txt", daf ? "daf" : "kamaz",
            limited ? "limited" : "classic", milliseconds);
    FILE* samples = fopen(filename, "w");
    require(samples != nullptr, "rival speed trace");
    for (int elapsed = milliseconds; elapsed <= 8000; elapsed += milliseconds) {
        field<double>(global(0x68d0f0), 0) = start + (elapsed - milliseconds) * .001;
        field<double>(global(0x68a820), 0) = start + elapsed * .001;
        field<double>(global(0x66c6a0), 0) = 20.;
        ROUTINE(Ai_ProcessMove, 0x41ae60)(int(racer));
        ROUTINE(Ai_CalculatePlayerSpeedsAndFares, 0x423f40)();
        const Point v = field<Point>(racer, 352);
        if (elapsed == milliseconds || elapsed % 1000 == 0)
            fprintf(samples, "%d %.9f\n", elapsed, sqrt(v.x*v.x + v.y*v.y + v.z*v.z));
    }
    fclose(samples);
}

static BYTE* hireEmptyTruck(BYTE* human) {
    BYTE* head = field<BYTE*>(global(0x68b990), 0);
    BYTE* driver = field<BYTE*>(head, 0);
    for (; driver != head; driver = field<BYTE*>(driver, 0)) {
        BYTE* hold = field<BYTE*>(driver, 516);
        if (field<int>(driver, 92) == 2 && field<BYTE*>(driver, 176) == head && !count(driver, 160, 16) && hold &&
            !count(hold, 28, 144) && !field<BYTE*>(driver, 520))
            break;
    }
    require(driver != head, "independent driver with empty vehicle");
    field<double>(human, 136) = 10000000.;
    ROUTINE(Player_GrantLicences, 0x4774e0)(human, 300., 1);
    require(ROUTINE(Player_Hire, 0x476bc0)(human, driver) == 0, "employee for garage exchange");
    return driver;
}
static void salary(BYTE* human, bool lightControl, bool exchangeBack, bool raceStart, bool atWarehouse) {
    approach::frameDouble(ROUTINE(Copter_ApplyCargo, 0x56f6d0), fuel_freight::skipCabUpdate);
    approach::frameDouble(ROUTINE(displayScreenMessage, 0x483cb0), fuel_freight::skipBanner);
    approach::frameDouble(ROUTINE(Messages_Add, 0x56ae60), fuel_freight::skipBanner);
    BYTE* own = field<BYTE*>(human, 516);
    field<int>(own, 0) = field<int>(own, 4) = 8;
    BYTE* head = field<BYTE*>(global(0x68b990), 0);
    BYTE* driver = hireEmptyTruck(human);
    BYTE* truck = field<BYTE*>(driver, 516);
    field<int>(truck, 0) = field<int>(truck, 4) = 92;
    field<double>(global(0x68a820), 0) += 60.;
    ROUTINE(Task_FormOrders, 0x41b720)();
    BYTE** towns = field<BYTE**>(global(0x68cec0), 0);
    BYTE** end = field<BYTE**>(global(0x68cec4), 0);
    fuel_freight::Gate gate;
    // Use the generated light-car salary offer and its own destination.
    BYTE* chosen = nullptr;
    int pickupNode = -1;
    for (BYTE** t = towns; t != end; ++t) {
        BYTE* first = field<BYTE*>(*t, 28);
        for (BYTE* g = first; g != field<BYTE*>(*t, 32); g += 16) {
            BYTE* offer = field<BYTE*>(g, 12);
            if (!offer || (g[4] & 1) || field<int>(offer, 0) != 68)
                continue;
            chosen = offer;
            pickupNode = field<int>(g, 0);
            gate = {field<int>(*t, 24), int(g - first) / 16};
        }
    }
    require(chosen != nullptr, "light-car freight offer");
    fprintf(report, "salary original_goods=%d\n", field<int>(chosen, 0));
    fprintf(report, "destination=%s\n", field<char*>(towns[field<int>(chosen, 12)], 12));
    if (raceStart) {
        if (atWarehouse) {
            RoadPosition start = {-1, pickupNode, 0., 0, 0, 0, -1};
            ROUTINE(Player_Place, 0x4786a0)(human, start);
            ROUTINE(Road_PointOf, 0x435bf0)(reinterpret_cast<Point*>(global(0x68bab0)), start);
        }
        // Choose an initial field of three, with seven places available.
        // The pickup and all candidate filtering and placement run normally.
        field<unsigned>(global(0x68d15c), 0) = 7;
        field<unsigned>(global(0x68d160), 0) = 3;
        require(field<BYTE**>(global(0x68a980), 0) == field<BYTE**>(global(0x68a984), 0) &&
                !field<unsigned>(global(0x68d164), 0), "empty freight grid before pickup");
    }
#ifndef STOCK_WORLD
    if (strstr(GetCommandLineA(), "-gradual")) {
        if (strstr(GetCommandLineA(), "-kiosk")) {
            kiosk(driver,gate.town,head);
            return;
        }
        gradualFreightRivals = true;
        BYTE* arrivals[2] = {driver, nullptr};
        for (BYTE* p = field<BYTE*>(head, 0); p != head; p = field<BYTE*>(p, 0)) {
            BYTE* cab = field<BYTE*>(p, 516);
            if (p != driver && field<int>(p, 92) == 2 && !field<BYTE*>(p, 520) && cab &&
                !count(cab, 28, 144) && !field<BYTE>(p, 496) && field<int>(p, 100) < 5) {
                arrivals[1] = p;
                break;
            }
        }
        require(arrivals[1] != nullptr, "second empty truck");
        auto arrive = [&](BYTE* p) {
            BYTE* cab = field<BYTE*>(p, 516);
            field<int>(cab, 0) = field<int>(cab, 4) = 8;
            field<int>(p, 128) = gate.town;
            field<int>(p, 132) = gate.index;
            RoadPosition start = {-1, pickupNode, 0., 0, 0, 0, -1};
            ROUTINE(Player_Place, 0x4786a0)(p, start);
            field<int>(p, 100) = 3;
            ROUTINE(Ai_ActOnArrival, 0x419cb0)(p);
            require(field<int>(p, 100) == 4 && count(cab, 28, 144) == 1, "real arrival loaded freight");
        };
        auto size = []() { return field<BYTE**>(global(0x68a984), 0) - field<BYTE**>(global(0x68a980), 0); };
        bool existing = strstr(GetCommandLineA(), "-existing") != nullptr;
        bool deadline = strstr(GetCommandLineA(),"-deadline") != nullptr;
        double now = field<double>(global(0x68a820),0);
        field<double>(chosen,16)=now+250.;
        if (strstr(GetCommandLineA(), "-progress")) {
            require(fuel_freight::transfer(human,gate,1.)==0 && size()==0,"fresh cargo dispatch");
            BYTE* cab=field<BYTE*>(driver,516);
            field<int>(cab,0)=field<int>(cab,4)=8;
            RoadPosition origin={-1,pickupNode,0.,0,0,0,-1};
            ROUTINE(Player_Place,0x4786a0)(driver,origin);
            ROUTINE(Road_PointOf,0x435bf0)(&field<Point>(driver,312),origin);
            BYTE* target=towns[field<int>(chosen,12)];
            BYTE* gates=field<BYTE*>(target,28);
            require(gates!=field<BYTE*>(target,32),"destination has a gate");
            RoadPosition farGate={-1,field<int>(gates,0),0.,0,0,0,-1};
            auto countChoices=[&](RoadPosition where) {
                ROUTINE(Player_Place,0x4786a0)(human,where);
                int matches=0;
                for(int k=0;k<256;++k) {
                    Ai_TruckerNextOrder(driver);
                    require(field<int>(driver,128)==gate.town,"same dispatch town");
                    matches+=field<int>(driver,132)==gate.index;
                }
                return matches;
            };
            int nearChoices=countChoices(origin), farChoices=countChoices(farGate);
            field<double>(global(0x68a820),0)=now+251.;
            int expiredChoices=countChoices(farGate);
            fprintf(report,"source gate chosen near=%d far=%d expired=%d of 256\n",nearChoices,farChoices,expiredChoices);
            require(farChoices>expiredChoices+64 && farChoices>nearChoices+64,"travel progress raises matching gate preference");
            return;
        }
        if (strstr(GetCommandLineA(), "-late-grid")) {
            // Supply three off-camera, independent passenger cars with no pending pickup.
            int available=0;
            for (BYTE* p=field<BYTE*>(head,0); p!=head && available<3; p=field<BYTE*>(p,0)) {
                BYTE* cab=field<BYTE*>(p,516);
                if (p==driver || !cab || field<int>(p,92)!=2 || field<BYTE*>(p,176)!=head ||
                    field<BYTE*>(p,520) || count(cab,28,144) || field<BYTE>(p,496)) continue;
                field<int>(cab,0)=field<int>(cab,4)=8;
                field<int>(p,100)=0;
                field<int>(p,84)=-1;
                field<unsigned>(p,96)&=~1u;
                ++available;
            }
            field<double>(chosen,16)=now+0.01;
            require(available==3 && fuel_freight::transfer(human,gate,1.)==0,"late pickup with available drivers");
            fprintf(report,"late roster %d\n",int(size()));
            require(size()>0 && size()<=3,"late start behind eligible rivals");
            const RoadPosition origin=field<RoadPosition>(human,40);
            BYTE* destination=towns[field<int>(chosen,12)];
            BYTE* gates=field<BYTE*>(destination,28);
            require(gates!=field<BYTE*>(destination,32),"destination gate exists");
            RoadPosition finish={-1,field<int>(gates,0),0.,0,0,0,-1};
            double initial=0.;
            ROUTINE(Road_PositionCostBest,0x487500)(0,origin,finish,&initial);
            for (BYTE** it=field<BYTE**>(global(0x68a980),0); it!=field<BYTE**>(global(0x68a984),0); ++it) {
                double remaining=0.;
                ROUTINE(Road_PositionCostBest,0x487500)(0,field<RoadPosition>(*it,40),finish,&remaining);
                fprintf(report,"late starter road advantage %.1f m\n",initial-remaining);
                require(remaining>=0. && remaining<initial,"late starter is ahead on the delivery route");
            }
            return;
        }
        if (strstr(GetCommandLineA(), "-chassis")) {
            arrive(driver);
            BYTE** models=field<BYTE**>(global(0x68cfd8),0);
            BYTE** modelsEnd=field<BYTE**>(global(0x68cfdc),0);
            auto choose=[&](int kind) {
                for (BYTE** m=models; m!=modelsEnd; ++m)
                    if (field<int>(*m,32)==kind) {
                        field<int>(truck,4)=field<int>(truck,0)=int(m-models);
                        return;
                    }
                require(false,"requested chassis exists in vehicle data");
            };
            choose(3);
            require(fuel_freight::transfer(human,gate,1.)==0 && size()==0,"tractor excluded");
            choose(2);
            Ai_AddCompetitor();
            require(size()==0,"rigid truck excluded from passenger consignment");
            BYTE* merch=field<BYTE*>(global(0x68ccb8),0)+field<int>(chosen,0)*104;
            field<BYTE>(merch,48)=(field<BYTE>(merch,48)&~8u)|16u;
            choose(1);
            Ai_AddCompetitor();
            require(size()==0,"car excluded from synthetic truck-only consignment");
            choose(3);
            Ai_AddCompetitor();
            require(size()==0,"tractor excluded from truck consignment");
            choose(2);
            Ai_AddCompetitor();
            require(size()==1,"rigid truck admitted");
            fprintf(report,"passenger/rigid/tractor class restrictions passed\n");
            return;
        }
        if (existing) arrive(driver);
        require(fuel_freight::transfer(human, gate, 1.) == 0, "human took generated offer");
        require(size() == int(existing), "only previous carrier joins at pickup");
        if (!existing) arrive(driver);
        require(size() == 1 && *field<BYTE**>(global(0x68a980), 0) == driver, "first carrier registered");
        Ai_AddCompetitor();
        require(size() == 1, "periodic call leaves single entrant");
        if (strstr(GetCommandLineA(),"-checkpoint")) {
            IStorage* storage=nullptr;
            require(SUCCEEDED(StgCreateDocfile(L"admission.stg",STGM_CREATE|STGM_READWRITE|STGM_SHARE_EXCLUSIVE,0,&storage)),
                    "create active freight checkpoint");
            AI_SaveToStorage(storage);
            storage->Release();
            fprintf(report,"checkpoint saved with one carrier and open warehouse\n");
            return;
        }
        if (deadline) field<double>(global(0x68a820),0)=now+251.;
        arrive(arrivals[1]);
        Ai_AddCompetitor();
        if (deadline) {
            require(size()==1 && !field<BYTE>(arrivals[1],496),"expired offer must not admit second arrival");
            fprintf(report,"second pickup past deadline, roster=1\n");
            return;
        }
        require(size() == 2 && field<BYTE>(arrivals[1], 496), "second arrival registered once");
        fprintf(report, "human pickup=%d first carrier=1 second arrival=2 target=7\n", int(existing));
        return;
    }
#endif
    require(fuel_freight::transfer(human, gate, 1.) == 0, "salary loads into light car");
    if (raceStart) {
        BYTE** first = field<BYTE**>(global(0x68a980), 0);
        BYTE** end = field<BYTE**>(global(0x68a984), 0);
        fprintf(report, "pickup field=%d target=7 initial=3\n", int(end - first));
        require(end - first == (atWarehouse ? 3 : 7), "initial freight field at source and away");
        for (BYTE** entry = first; entry != end; ++entry) {
            BYTE* racer = *entry;
            fprintf(report, "racer=%s listed=%d road=%d t=%.6f\n", field<char*>(racer, 8),
                    int(field<BYTE>(racer, 496)), field<int>(racer, 40), field<double>(racer, 48));
        }
        ROUTINE(Ai_AddCompetitor, 0x4262a0)();
        fprintf(report, "next call field=%d\n", int(field<BYTE**>(global(0x68a984), 0) -
                                                    field<BYTE**>(global(0x68a980), 0)));
        const char* args = GetCommandLineA();
        if (strstr(args, "-drive-"))
            driveFreightRival(*field<BYTE**>(global(0x68a980), 0), strstr(args, "-daf") != nullptr,
                             strstr(args, "-limited") != nullptr, strstr(args, "-20ms") ? 20 : 10);
        return;
    }
    BYTE* order = field<BYTE*>(own, 28);
    const int dest = field<int>(order, 12);
    const double lightAmount = field<double>(order, 56), lightFee = field<double>(order, 64);
    if (lightControl) {
        if (exchangeBack) {
            require(ROUTINE(Player_SwapVehicles, 0x4738c0)(human, driver, 1) == 0 &&
                    field<BYTE*>(driver, 516) == own, "employee holds active salary order");
            require(ROUTINE(Player_SwapVehicles, 0x4738c0)(human, driver, 1) == 0 &&
                    field<BYTE*>(human, 516) == own, "original manifest returns to human");
        }
        require(count(own, 28, 144) == 1 && field<int>(order, 0) == 68 &&
                field<int>(order, 12) == dest && field<double>(order, 56) == lightAmount &&
                field<double>(order, 64) == lightFee, "active salary unchanged");
        const double cash = field<double>(human, 136), employeeCash = field<double>(driver, 136);
        const fuel_freight::Gate destination = {field<int>(towns[dest], 24), 0};
        require(fuel_freight::transfer(human, destination, -1.) == 0 && !count(own, 28, 144),
                "light-car salary delivered");
        const double balance = field<double>(human, 136);
        require(balance > cash && fuel_freight::transfer(human, destination, -1.) == 0 &&
                field<double>(human, 136) == balance && field<double>(driver, 136) == employeeCash,
                "human paid exactly once");
        fprintf(report, "dest=%d quantity=%.6f quote=%.6f payout=%.6f employee_delta=0 repeat_delta=0\n",
                dest, lightAmount, lightFee, balance - cash);
        return;
    }
    ROUTINE(Ai_TakeOrder, 0x425820)(int(driver), order);
    BYTE* freight = field<BYTE*>(truck, 28);
    const double largeAmount = field<double>(freight, 56), largeFee = field<double>(freight, 64);
    require(largeAmount > lightAmount && largeFee > lightFee, "competitor carries larger salary order");
    require(ROUTINE(Player_SwapVehicles, 0x4738c0)(human, driver, 1) == 0, "garage after truck pickup");
    require(field<BYTE*>(human, 516) == truck &&
                count(truck, 28, 144) == 1 && field<double>(field<BYTE*>(truck, 28), 64) == largeFee,
            "garage transfers loaded truck");
    BYTE* town = towns[dest];
    const double employeeMoney = field<double>(driver, 136);
    double money = field<double>(human, 136);
    require(fuel_freight::transfer(human, {field<int>(town, 24), 0}, -1.) == 0 && count(truck, 28, 144) == 0,
            "employee salary unloaded by human");
    double paid = field<double>(human, 136) - money;
    fprintf(report, "salary car_quantity=%.6f car_quote=%.2f truck_quantity=%.6f truck_quote=%.2f payout=%.2f\n",
            lightAmount, lightFee, largeAmount, largeFee, paid);
    require(paid > lightFee, "higher salary fee credited");
    require(field<double>(driver, 136) == employeeMoney, "employee balance unchanged on human delivery");
    require(fuel_freight::transfer(human, {field<int>(town, 24), 0}, -1.) == 0 &&
            field<double>(human, 136) == money + paid && field<double>(driver, 136) == employeeMoney,
            "repeat delivery has no second recipient or payment");
    fprintf(report, "goods=68 dest=%d employee_delta=0 repeat_delta=0\n", dest);
}
static void checkTwoFreightPayments(BYTE* human,BYTE* hold,BYTE** towns,bool swap) {
    BYTE* driver=hireEmptyTruck(human);
    if (swap) {
        require(ROUTINE(Player_SwapVehicles,0x4738c0)(human,driver,1)==0 && field<BYTE*>(driver,516)==hold,
                "employee receives both consignments");
        require(ROUTINE(Player_SwapVehicles,0x4738c0)(human,driver,1)==0 && field<BYTE*>(human,516)==hold,
                "loaded truck returns to human");
    }
    require(count(hold,28,144)==2,"two consignments remain on truck");
    const double employeeBalance=field<double>(driver,136);
    while (count(hold,28,144)) {
        BYTE* order=field<BYTE*>(hold,28);
        const int dest=field<int>(order,12), cargo=field<int>(order,0), before=count(hold,28,144);
        const double cash=field<double>(human,136);
        fuel_freight::Gate unload={field<int>(towns[dest],24),0};
        require(fuel_freight::transfer(human,unload,-1.)==0 && count(hold,28,144)<before,"matching cargo unloaded");
        const double balance=field<double>(human,136);
        require(balance>cash && field<double>(driver,136)==employeeBalance,"human alone receives freight payment");
        require(fuel_freight::transfer(human,unload,-1.)==0 && field<double>(human,136)==balance &&
                field<double>(driver,136)==employeeBalance,"repeated unloading gives no payment");
        fprintf(report,"delivered cargo=%d town=%d remaining=%d paid=%.2f\n",cargo,dest,count(hold,28,144),balance-cash);
    }
}
static void cargo(BYTE* human, bool warehouse, bool identical, bool mixed, bool depots) {
    approach::frameDouble(ROUTINE(Copter_ApplyCargo, 0x56f6d0), fuel_freight::skipCabUpdate);
    approach::frameDouble(ROUTINE(displayScreenMessage, 0x483cb0), fuel_freight::skipBanner);
    approach::frameDouble(ROUTINE(Messages_Add, 0x56ae60), fuel_freight::skipBanner);
    BYTE* hold = field<BYTE*>(human, 516);
    require(hold && !count(hold, 28, 144), "empty truck");
    field<int>(hold, 0) = field<int>(hold, 4) = 92;
    BYTE* goods = field<BYTE*>(global(0x68ccb8), 0);
    BYTE* goodsEnd = field<BYTE*>(global(0x68ccbc), 0);
    int light = -1, dense = -1;
    auto density = [&](int id) { return field<double>(goods + id * 104, 16) / field<double>(goods + id * 104, 24); };
    for (int id = 0; goods + id * 104 != goodsEnd; ++id) {
        BYTE* rec = goods + id * 104;
        if ((field<int>(rec, 48) & 5) || field<double>(rec, 16) <= 0 || field<double>(rec, 24) <= 0)
            continue;
        if (light < 0 || density(id) < density(light))
            light = id;
        if (dense < 0 || density(id) > density(dense))
            dense = id;
    }
    require(light >= 0 && dense >= 0, "container goods catalogue");
    const auto transfer = fuel_freight::transfer;
    if (warehouse) {
        field<double>(global(0x68a820), 0) += 60.;
        ROUTINE(Task_FormOrders, 0x41b720)();
        BYTE** towns = field<BYTE**>(global(0x68cec0), 0);
        BYTE** end = field<BYTE**>(global(0x68cec4), 0);
        if (mixed) {
            fuel_freight::Gate gate;
            int chosen = -1, lightOffer = -1;
            fuel_freight::Gate second;
            for (BYTE** t = towns; t != end; ++t) {
                BYTE* first = field<BYTE*>(*t, 28);
                for (BYTE* g = first; g != field<BYTE*>(*t, 32); g += 16) {
                    BYTE* o = field<BYTE*>(g, 8);
                    if (!o || g[4] & 1)
                        continue;
                    int id = field<int>(o, 0);
                    if (goods[id * 104 + 48] & 5)
                        continue;
                    if (lightOffer < 0 || density(id) < density(lightOffer)) {
                        lightOffer = id;
                        second = {field<int>(*t, 24), int(g - first) / 16};
                    }
                    if (chosen >= 0 && density(chosen) >= density(id))
                        continue;
                    chosen = id;
                    gate = {field<int>(*t, 24), int(g - first) / 16};
                }
            }
            require(chosen >= 0 && transfer(human, gate, 1.) == 0, "dense warehouse order");
            fprintf(report, "warehouse goods=%d orders=1\n", chosen);
            if (depots) {
                int result = transfer(human, second, 1.);
                fprintf(report, "second warehouse goods=%d result=%d orders=%d\n", lightOffer, result,
                        count(hold, 28, 144));
                require(result == 0 && count(hold, 28, 144) == 2,
                        "two complete warehouse orders of different densities");
                if (strstr(GetCommandLineA(),"-payments"))
                    checkTwoFreightPayments(human,hold,towns,strstr(GetCommandLineA(),"-swap")!=nullptr);
                return;
            }
        } else {
            int tried = 0;
            for (BYTE** t = towns; t != end && tried < 2; ++t) {
                BYTE* start = field<BYTE*>(*t, 28);
                for (BYTE* g = start; g != field<BYTE*>(*t, 32) && tried < 2; g += 16) {
                    BYTE* offer = field<BYTE*>(g, 8);
                    if ((g[4] & 1) || !offer || (goods[field<int>(offer, 0) * 104 + 48] & 4))
                        continue;
                    int result = transfer(human, {field<int>(*t, 24), int(g - start) / 16}, 1.);
                    fprintf(report, "warehouse attempt=%d result=%d orders=%d\n", tried + 1, result,
                            count(hold, 28, 144));
                    require(tried ? result == -8 : result == 0, "two ordinary loading gates");
                    ++tried;
                }
            }
            require(tried == 2, "two distinct ordinary offers");
        }
    }
    BYTE* head = field<BYTE*>(global(0x68cf6c), 0);
    BYTE* box = field<BYTE*>(head, 0);
    while (box != head) {
        BYTE* item = field<BYTE*>(box, 8);
        if ((field<int>(item, 8) & 0xf0) == 0x40 && field<BYTE*>(item, 88))
            break;
        box = field<BYTE*>(box, 0);
    }
    require(box != head, "real roadside cargo template");
    BYTE* tmpl = field<BYTE*>(field<BYTE*>(box, 8), 88);
    int dest = field<int>(tmpl, 12);
    for (int i = 0; i < 4; ++i) {
        // Same merchandise, choose distinct valid towns to count separate orders.
        field<int>(tmpl, 12) = identical ? dest : (dest + i) % 10;
        if (mixed)
            field<int>(tmpl, 0) = ((i + int(warehouse)) % 2) ? light : dense;
        int idx = -1;
        int result = ROUTINE(Ai_LoadPresent, 0x442e10)(human, box, &idx);
        double quantity = idx >= 0 ? field<double>(field<BYTE*>(hold, 28) + idx * 144, 56) : 0.;
        fprintf(report, "container attempt=%d goods=%d result=%d orders=%d index=%d quantity=%.8f\n", i + 1,
                field<int>(tmpl, 0), result, count(hold, 28, 144), idx, quantity);
        require(i || (result == 0 && idx >= 0 && quantity > 0.), "first container loads");
        if (!mixed) {
            int accepted = warehouse ? 1 : 2;
            if (i < accepted)
                require(result == 0 && idx >= 0 && quantity > 0. &&
                            count(hold, 28, 144) == (identical ? 1 : i + 1 + int(warehouse)),
                        "expected load or merge");
            else
                require(result == -3 || result == -4, "capacity reached");
        }
        if (mixed) {
            int accepted = warehouse ? 2 : 3;
            if (i < accepted)
                require(result == 0 && idx >= 0 && quantity > 0. && count(hold, 28, 144) == i + 1 + int(warehouse),
                        "mixed freight accepted");
            else
                require(result == -3 || result == -4, "mixed freight reaches capacity");
        }
        if (result < 0)
            break;
    }
}
} // namespace fleet_review
