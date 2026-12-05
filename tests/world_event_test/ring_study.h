// Included in saved_world so the study uses the normal campaign and resource loader.
extern "C" void Ai_AdvancePlayer(BYTE*, double*);
extern "C" void Ai_GoToGoodsTown(BYTE*);
extern "C" void AI_SaveToStorage(IStorage*);
extern "C" int Ai_StartRaces();
extern "C" void Copter_ResetPlayers();
static const wchar_t* const checkpointNames[] = {L"formation.stg", L"racing.stg", L"countdown.stg",
                                                 L"cooldown.stg"};

#include "ring_invites.h"
#ifndef STOCK_WORLD
#include "freight_acceleration.h"
#endif

#ifndef STOCK_WORLD
extern "C" void Save_WriteGame(BYTE*, int);
extern "C" void Shell_WriteThumbnail(void*, int, int, int);
static void skipScreen(void*, int, int, int) {}
static void saveWorldStreams(IStorage* checkpoint) {
    static BYTE game[640], cab[21632];
    BYTE*& world = field<BYTE*>(global(0x6d2078), 0);
    BYTE* previous = world;
    field<BYTE*>(game, 616) = cab;
    world = game;
    Save_WriteGame(reinterpret_cast<BYTE*>(checkpoint), 0);
    world = previous;
}
#endif

static void ringStudy(BYTE* settings, QuickSlot& save) {
    approach::frameDouble(ROUTINE(Copter_ApplyCargo, 0x56f6d0), fuel_freight::skipCabUpdate);
    approach::frameDouble(ROUTINE(displayScreenMessage, 0x483cb0), fuel_freight::skipBanner);
    approach::frameDouble(ROUTINE(Messages_Add, 0x56ae60), fuel_freight::skipBanner);

    const char* args = GetCommandLineA();
    bool form = strstr(args, "-form") != nullptr;
    bool mid = strstr(args, "-mid") != nullptr;
    const char* load = strstr(args, "-load");
    bool whole = strstr(args, "-world") != nullptr;
#ifndef STOCK_WORLD
    if (whole)
        approach::frameDouble(Shell_WriteThumbnail, skipScreen);
#endif
    if (load && !whole) {
        int phase = atoi(load + 5);
        require(phase >= 0 && phase < 4, "valid checkpoint");
        IStorage* checkpoint = nullptr;
        require(SUCCEEDED(StgOpenStorage(mid ? (phase == 1 ? L"midrace.stg" : L"midwait.stg")
                                             : checkpointNames[phase],
                                         nullptr, STGM_READ | STGM_SHARE_EXCLUSIVE, nullptr, 0, &checkpoint)),
                "open fresh AI checkpoint");
        settings[24] = 1;
        field<double>(settings, 0) = 1.;
        ROUTINE(Ai_StartGame, 0x434780)(reinterpret_cast<const char*>(checkpoint), 0, settings);
        checkpoint->Release();
    } else
        save.startCampaign(settings);
#ifndef STOCK_WORLD
    if (strstr(args,"-kiosk-cost")) {
        BYTE** towns=field<BYTE**>(global(0x68cec0),0);
        BYTE** end=field<BYTE**>(global(0x68cec4),0);
        LARGE_INTEGER frequency;
        QueryPerformanceFrequency(&frequency);
        for (BYTE** t=towns; t!=end; ++t) {
            int id=field<int>(*t,24), sector=-1, wait=0;
            const char *name=nullptr, *town=nullptr;
            double metres=0.;
            std::vector<double> samples;
            bool found=false;
            for (int i=0; i<=64; ++i) {
                LARGE_INTEGER begin,finish;
                QueryPerformanceCounter(&begin);
                found=fleet_review::Ai_KioskNearestHire(id,&name,&town,&metres,&sector,&wait);
                QueryPerformanceCounter(&finish);
                if (i) samples.push_back(1.e3*(finish.QuadPart-begin.QuadPart)/frequency.QuadPart);
            }
            std::sort(samples.begin(),samples.end());
            fprintf(report,"KIOSK %d found=%d name=%s town=%s metres=%.4f sector=%d wait=%d median=%.3f p95=%.3f\n",
                    id,int(found),found ? name : "-",found ? town : "-",metres,sector,wait,
                    (samples[31]+samples[32])*.5,samples[60]);
        }
        return;
    }
#endif
    bool freight = strstr(args, "-freight") != nullptr;
    BYTE* racers[8] = {};
    bool done[8] = {};
    BYTE* paceDriver = nullptr;
    int paceDestination = -1;
    bool paceArrived = false;
    int racersCount = 0;
    double topSpeed[8] = {};
    if (freight) {
        freightField(true);
#ifndef STOCK_WORLD
        useFreightManualGears = strstr(args,"-gears") != nullptr;
        useFreightRivalDrivetrain = strstr(args, "-limited") != nullptr;
#endif
        if (strstr(args, "-paced")) {
            BYTE* head = field<BYTE*>(global(0x68b990), 0);
            for (BYTE* p = field<BYTE*>(head, 0); p != head; p = field<BYTE*>(p, 0))
                if (field<int>(p, 92) == 1)
                    paceDriver = p;
            require(paceDriver != nullptr, "human route control");
            ROUTINE(Ai_GoToGoodsTown, 0x417ed0)(paceDriver);
            BYTE* end = field<BYTE*>(paceDriver, 28);
            require(end != field<BYTE*>(paceDriver, 24), "route from dispatch to unloading");
            paceDestination = field<int>(end, -12);
        }
        const char* modelChoice = strstr(args, "-kamaz") ? "kamaz" : strstr(args, "-daf") ? "daf" : nullptr;
        if (modelChoice) {
            BYTE* racer = *field<BYTE**>(global(0x68a980), 0);
            BYTE* truck = field<BYTE*>(racer, 516);
            int model = !strcmp(modelChoice, "kamaz") ? 19 : 24;
            BYTE** types = field<BYTE**>(global(0x68cfd8), 0);
            BYTE** end = field<BYTE**>(global(0x68cfdc), 0);
            BYTE** it = types;
            while (it != end && field<int>(*it, 64) != model)
                ++it;
            require(it != end && truck && !field<BYTE*>(racer, 520), "matched chassis without trailer");
            field<int>(truck, 0) = field<int>(truck, 4) = it - types;
            BYTE* order = field<BYTE*>(truck, 28);
            require(order && field<int>(order, 0) == 53, "matched candy at dispatch");
            double cargoKg = 5000.;
            if (strstr(args,"-one-tonne")) cargoKg = 1000.;
            if (strstr(args,"-eight-tonnes")) cargoKg = 8000.;
            field<double>(order, 56) = cargoKg / field<double>(field<BYTE*>(global(0x68ccb8), 0) + 104 * 53, 16);
            fprintf(report,"cargo mass %.0f kg\n",cargoKg);
#ifndef STOCK_WORLD
            if (strstr(args, "-dyno")) {
                freightAcceleration(racer, model, strstr(args,"-hill") ? .05 : 0.,
                                    strstr(args,"-20ms") ? .02 : .01,
                                    strstr(args,"-parked") ? 0. : 20., strstr(args,"-manual") != nullptr);
                return;
            }
#endif
        }
        for (BYTE** it = field<BYTE**>(global(0x68a980), 0); it != field<BYTE**>(global(0x68a984), 0); ++it) {
            BYTE* p = *it;
            racers[racersCount++] = p;
            fprintf(report, "ENTRY %s model=%d road=%d goods=%d\n", field<char*>(p, 8),
                    field<int>(field<BYTE**>(global(0x68cfd8), 0)[field<int>(field<BYTE*>(p, 516), 4)], 64),
                    field<int>(p, 40), freightOnVehicle(p));
        }
    }
    startWeather();
    const char* minutes = strstr(args, "-notice");
    int notice = minutes ? atoi(minutes + 7) : 0;
    bool economic = minutes || strstr(args, "-economy");
    int direction = strstr(args, "-reverse") ? 2 : 1;
    if (notice || strstr(args, "-no-grid")) {
        approach::frameDouble(ROUTINE(Ai_FillStartGrid, 0x4279d0), skipGrid);
        field<int>(global(0x66c6e4), 0) = direction;
    }
    bool day = strstr(args, "-day") != nullptr;
    bool track = strstr(args, "-track") != nullptr;
    BYTE* observer = nullptr;
    if (form) {
        BYTE* head = field<BYTE*>(global(0x68b990), 0);
        for (BYTE* p = field<BYTE*>(head, 0); p != head; p = field<BYTE*>(p, 0))
            if (field<int>(p, 92) == 1)
                observer = p;
        require(observer != nullptr, "Ring observer");
        if (strstr(args, "-load3")) {
            int node;
            ROUTINE(Node_ByName, 0x436510)(&node, "start1_3");
            RoadPosition nearGrid = {-1, node, 0., 0, 0, 0, -1};
            ROUTINE(Player_Place, 0x4786a0)(observer, nearGrid);
            ROUTINE(Road_PointOf, 0x435bf0)(&field<Point>(observer, 624), nearGrid);
        }
    }
    double formingSince = -1., priorHour = field<double>(weather, 88);
    int previousPhase = -1, previousCount = -1;
    const bool reentry = strstr(args, "-reentry") != nullptr;
    bool humanFinished = false, sawCooldown = false;
    int finishes = 0;
    bool racing = false, saved[4] = {};
    const int hz = strstr(args, "-10ms") ? 100 : strstr(args, "-20ms") ? 50 : 4;
    const double dt = 1. / hz;
    const int humanStartFrame = strstr(args, "-delayed") ? 25 * hz : 0;
    for (int frame = 0; frame <= 24 * 3600 * hz + 1; ++frame) {
        tick = frame;
        double now = studySeconds = double(frame) / hz;
        if (freight) {
            int remaining = 0;
            for (int i = 0; i < racersCount; ++i) {
                const auto& v = field<Point>(racers[i], 352);
                double speed = sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
                if (paceDriver && !done[i] && (frame % (60 * hz) == 0 || frame == int(358.64 * hz + .5))) {
                    RoadPosition dest = {-1, paceDestination, 0., 0, 0, 0, -1};
                    double cost = 0;
                    ROUTINE(Road_PositionCostBest, 0x487500)(0, field<RoadPosition>(racers[i], 40), dest,
                                                             &cost);
                    fprintf(report, "SPLIT %.3f %s cost=%.2f speed=%.2f\n", now, field<char*>(racers[i], 8),
                            cost, speed);
                }
                if (!done[i] && speed > topSpeed[i])
                    topSpeed[i] = speed;
                if (!done[i] && freightOnVehicle(racers[i]) != 53) {
                    fprintf(report, "UNLOAD %.2f %s job=%d road=%d node=%d\n", now, field<char*>(racers[i], 8),
                            field<int>(racers[i], 100), field<int>(racers[i], 40), field<int>(racers[i], 44));
                    fprintf(report, "PEAK %s %.3f m/s\n", field<char*>(racers[i], 8), topSpeed[i]);
                    done[i] = true;
                }
                remaining += !done[i];
            }
            if (!remaining)
                return;
        }
        int hour = frame / (3600 * hz);
        double slotTime = day ? now - hour * 3600 : now;
        if (notice && slotTime == 900 - notice * 60 && field<int>(global(0x66c6e0), 0) != 1) {
            memset(tickets, 0, sizeof(tickets));
            invite(direction, now, strstr(args, "-reachable") ? (notice * 60. - 45.) * 14. : 1.e30);
        }
        if (notice && strstr(args, "-rolling") && slotTime > 900 - notice * 60 && slotTime < 855 &&
            frame % (30 * hz) == 0 && field<int>(global(0x66c6e0), 0) != 1)
            invite(direction, now, (900. - slotTime - 45.) * 14.);
        if (notice && slotTime == 900 && !track)
            scheduledStart(now);
        if (economic && frame % (300 * hz) == 0)
            fprintf(report, "ECON %.0f deliveries=%d paid=%d receipts=%.2f\n", now, deliveries, payments,
                    receipts);
        if (economic && now == (day ? 86400 : track ? 2400 : 7200))
            return;
        int phase = field<int>(global(0x66c6e0), 0);
        BYTE** grid = field<BYTE**>(global(0x68cf60), 0);
        int count = field<BYTE**>(global(0x68cf64), 0) - grid;
        if (reentry && phase==1 && count && (frame==1 || frame==60*hz || frame==600*hz)) {
            fprintf(report,"GRID %.2f state=%d cp=%d road=%d flags=%x speed=%.3f\n",now,field<int>(grid[0],100),field<int>(grid[0],724),field<int>(grid[0],40),field<unsigned>(grid[0],96),field<double>(grid[0],336));
        }
        if (reentry) {
            if (!humanFinished && phase==2) {
                require(observer && count>0,"announced field and player");
                field<int>(global(0x696328),0)=0; // Player-started countdown.
                ROUTINE(Copter_ResetPlayers,0x56d6e0)();
                require(field<int>(observer,100)==5,"shell countdown starts human race");
                ROUTINE(Ai_FinishPlayer,0x426b00)((int)observer);
                require(field<int>(observer,100)!=5 && ROUTINE(Ai_StartRaces,0x427520)()==-1,
                        "finished human cannot restart active race");
                fprintf(report,"REENTRY finish %.2f field=%d restart refused\n",now,count);
                humanFinished=true;
            } else if (humanFinished && phase==3 && !sawCooldown) {
                require(count==0 && ROUTINE(Ai_StartRaces,0x427520)()==-1,"empty cooldown rejects re-entry");
                fprintf(report,"REENTRY cooldown %.2f restart refused\n",now);
                sawCooldown=true;
            } else if (sawCooldown && phase==2) {
                ROUTINE(Copter_ResetPlayers,0x56d6e0)();
                require(count>0 && field<int>(observer,100)==5,
                        "new grid admits previous finisher");
                fprintf(report,"REENTRY next start %.2f field=%d\n",now,count);
                return;
            }
        }
        if (form && phase == 0 && formingSince < 0)
            formingSince = now;
        if (form && formingSince >= 0 && now == formingSince + 30.) {
            RoadPosition away = {-1, 252, 0., 0, 0, 0, -1};
            ROUTINE(Player_Place, 0x4786a0)(observer, away);
            ROUTINE(Road_PointOf, 0x435bf0)(&field<Point>(observer, 624), away);
        }
        bool midpoint = mid && !load && (phase == 1 || phase == 2) && previousPhase == phase && !saved[phase] &&
                        now > 0 && frame % (120 * hz) == 0;
        if (midpoint || previousPhase != phase || previousCount != count) {
            fprintf(report, "RING %.2f phase=%d field=%d wait=%.2f since=%.2f", now, phase, count,
                    field<double>(global(0x66c6f8), 0), field<double>(global(0x66c6d8), 0));
            for (int i = 0; i < count; ++i)
                fprintf(report, " %s", field<char*>(grid[i], 8));
            fputc('\n', report);
            fflush(report);
            previousPhase = phase;
            previousCount = count;
            fprintf(report, "CLOCK %.2f hour=%.6f periodHours=%.6f\n", now, field<double>(weather, 88),
                    field<double>(weather, 96));
            if (!freight && ((!load && !mid) || midpoint || (form && phase == 0 && strstr(args, "-load3"))) &&
                !saved[phase]) {
                IStorage* checkpoint = nullptr;
                require(SUCCEEDED(StgCreateDocfile(
                            midpoint ? (phase == 1 ? L"midrace.stg" : L"midwait.stg") : checkpointNames[phase],
                            STGM_CREATE | STGM_READWRITE | STGM_SHARE_EXCLUSIVE, 0, &checkpoint)),
                        "create AI checkpoint");
                ROUTINE(AI_SaveToStorage, 0x4833a0)(checkpoint);
#ifndef STOCK_WORLD
                if (whole)
                    saveWorldStreams(checkpoint);
#endif
                checkpoint->Release();
                saved[phase] = true;
            }
            if (phase == 1)
                racing = true;
            if (racing && phase == 3) {
                racing = false;
                if (!freight && !economic && !reentry && (load || ++finishes == 2))
                    return;
            }
        }
        if (paceDriver && !paceArrived && frame >= humanStartFrame) {
            double step = 20. * dt;
            ROUTINE(Ai_AdvancePlayer, 0x435a90)(paceDriver, &step);
            const RoadPosition pos = field<RoadPosition>(paceDriver, 40);
            Point xyz;
            ROUTINE(Road_PointOf, 0x435bf0)(&xyz, pos);
            field<Point>(paceDriver, 312) = field<Point>(paceDriver, 624) = xyz;
            if (pos.node == paceDestination) {
                paceArrived = true;
                fprintf(report, "HUMAN arrival=%.3f node=%d\n", now + dt, paceDestination);
            }
        }
        double civilHour = field<double>(weather, 88);
        if (!economic && !freight && civilHour < priorHour)
            fprintf(report, "MIDNIGHT %.2f %.6f -> %.6f\n", now, priorHour, civilHour);
        priorHour = civilHour;
        field<double>(view, 2960) = dt;
        field<double>(view, 2968) = double(frame + 1) / hz;
        ROUTINE(Weather_Frame, 0x5a9dc0)(weather, nullptr);
        ROUTINE(Ai_Tick, 0x42d6e0)();
    }
    require(false, "study did not finish before the horizon");
}
