#include "quick_slot.h"

extern "C" BYTE* __fastcall Resources_Construct(BYTE*, void*);
extern "C" int __cdecl CarType_Number(int);
extern "C" int __fastcall Resources_NewRow(BYTE*, void*, int);
extern "C" void __cdecl Copter_LoadStreams(void* storage);

extern "C" void __fastcall Obj5a8960_Set(BYTE*, void*, int, int, double, int, int, int, int);
extern "C" void __fastcall Weather_Frame(BYTE*, void*);

namespace saved_world {
extern "C" RoadPosition* Ai_GetPositionIdEx(RoadPosition*, int, const Point*);
extern "C" void Road_PositionCostBest(int, RoadPosition, RoadPosition, double*);

static int freightOnVehicle(BYTE* trucker) {
    BYTE* hold = field<BYTE*>(trucker, 520);
    if (!hold) hold = field<BYTE*>(trucker, 516);
    return hold && field<BYTE*>(hold, 28) != field<BYTE*>(hold, 32) ? field<int>(field<BYTE*>(hold, 28), 0) : -1;
}

static void freightField(bool projected) {
    BYTE* head = field<BYTE*>(global(0x68b990), 0);
    BYTE* human = field<BYTE*>(head, 0);
    while (human != head && field<int>(human, 92) != 1) human = field<BYTE*>(human, 0);
    require(human != head && !field<unsigned>(global(0x68d160), 0) &&
            field<unsigned>(global(0x68d15c), 0) == 3, "recorded freight field targets");
    BYTE* manifest = field<BYTE*>(human, 520);
    if (!manifest) manifest = field<BYTE*>(human, 516);
    require(manifest && field<BYTE*>(manifest, 32) != field<BYTE*>(manifest, 28), "recorded active freight");
    RoadPosition& position = field<RoadPosition>(human, 40);
    if (projected) {
        FILE* source = fopen("rival-road-point.txt", "r");
        Point point;
        require(source && fscanf(source, "%lf %lf %lf", &point.x, &point.y, &point.z) == 3, "private recorded position");
        fclose(source);
        ROUTINE(Ai_GetPositionIdEx, 0x4365d0)(&position, -1, &point);
    }
    double cost = 0;
    ROUTINE(Road_PositionCostBest, 0x487500)(0, field<RoadPosition>(field<BYTE*>(manifest, 28), 24), position, &cost);
    require(projected ? cost > 1000 : cost < 1000, "two sides of the freight dispatch threshold");
    require(field<BYTE**>(global(0x68a980), 0) == field<BYTE**>(global(0x68a984), 0), "saved field is empty");
#ifndef STOCK_WORLD
    if (strstr(GetCommandLineA(), "-gradual")) {
        gradualFreightRivals = true;
        struct Before {
            BYTE* driver;
            RoadPosition position;
            int job;
            std::vector<BYTE> cargo[2];
        };
        std::vector<Before> drivers;
        for (BYTE* p = field<BYTE*>(head, 0); p != head; p = field<BYTE*>(p, 0)) {
            if (field<int>(p, 92) != 2) continue;
            Before before = {p, field<RoadPosition>(p, 40), field<int>(p, 100)};
            for (int i = 0; i < 2; ++i) {
                BYTE* hold = field<BYTE*>(p, 516 + i * 4);
                if (hold && field<BYTE*>(hold, 28) != field<BYTE*>(hold, 32))
                    before.cargo[i].assign(field<BYTE*>(hold, 28), field<BYTE*>(hold, 32));
            }
            drivers.push_back(before);
        }
        for (int i = 0; i < 3; ++i) Ai_AddCompetitor();
        require(field<BYTE**>(global(0x68a980), 0) == field<BYTE**>(global(0x68a984), 0), "no artificial recruits");
        for (const Before& before : drivers) {
            BYTE* p = before.driver;
            require(memcmp(p + 40, &before.position, sizeof(RoadPosition)) == 0 &&
                    field<int>(p, 100) == before.job, "preserve route position and job");
            for (int i = 0; i < 2; ++i) {
                BYTE* hold = field<BYTE*>(p, 516 + i * 4);
                size_t size = hold ? field<BYTE*>(hold, 32) - field<BYTE*>(hold, 28) : 0;
                require(size == before.cargo[i].size() && (!size || memcmp(field<BYTE*>(hold, 28),
                        before.cargo[i].data(), size) == 0), "preserve every active order");
            }
        }
        fprintf(report, "cost=%.3f roster=0 unchanged_drivers=%u\n", cost, unsigned(drivers.size()));
        return;
    }
#endif
    struct PriorJob { BYTE* driver; int job, road, freight; };
    std::vector<PriorJob> previous;
    for (BYTE* n = field<BYTE*>(head, 0); n != head; n = field<BYTE*>(n, 0))
        if (field<int>(n, 92) == 2)
            previous.push_back({n, field<int>(n, 100), field<int>(n, 40), freightOnVehicle(n)});
    ROUTINE(Ai_AddCompetitor, 0x4262a0)();
    BYTE** first = field<BYTE**>(global(0x68a980), 0);
    BYTE** end = field<BYTE**>(global(0x68a984), 0);
    fprintf(report, "cost=%.3f roster=%d\n", cost, int(end - first));
    require(end - first == (projected ? 3 : 1), "recorded field size after one recruitment call");
    for (; first != end; ++first) {
        BYTE* p = *first;
        for (const PriorJob& old : previous)
            if (old.driver == p)
                fprintf(report, "%s employed_by_player=%d old_job=%d old_road=%d old_goods=%d new_goods=%d road=%d t=%.6f\n",
                        field<char*>(p, 8), field<BYTE*>(p, 176) == human, old.job, old.road, old.freight,
                        freightOnVehicle(p), field<int>(p, 40), field<double>(p, 48));
    }
}

// Clock initialization from Game_StartWorld, with memory for the sky/light outputs and no
// display, rooms, sounds or event queue. Weather_Frame owns the time-of-day advance.
static BYTE weather[584], sky[160], light[144], ambient[144], thunder[80];
static void startWeather() {
    field<BYTE*>(view, 472) = sky;
    field<BYTE*>(weather, 80) = view;
    field<BYTE*>(weather, 504) = thunder;
    field<BYTE*>(weather, 512) = light;
    field<BYTE*>(weather, 516) = ambient;
    field<BYTE*>(global(0x6f33ac), 0) = weather;
    const unsigned days = GetPrivateProfileIntA("EFFECTS", "days", 50, ".\\TRUCK.INI");
    const double dayPeriod = days * 0.01 * 0.5 + 0.02;
    double wavePeriod;
    ROUTINE(Ini_GetDouble, 0x603cb0)("EFFECTS", "wtemp", 0.1, &wavePeriod, ".\\TRUCK.INI");
    int periods[4];
    memcpy(periods, &dayPeriod, 8);
    memcpy(periods + 2, &wavePeriod, 8);
    ROUTINE(Obj5a8960_Set, 0x5a8960)(weather, nullptr, field<int>(global(0x6f32e8), 0),
            field<int>(global(0x6f32ec), 0), field<double>(global(0x6f32f0), 0),
            periods[0], periods[1], periods[2], periods[3]);
    field<float>(weather, 544) = static_cast<float>(field<double>(global(0x6f32f8), 0));
}

constexpr int ticks = 256;
static int tick; // Zero throughout slot loading.

// Exercise all three twilight bands around the upper ramp and both clock
// phases. Weather_Frame writes the intensity consumed by Weather_LampRain.
static void checkTwilightLamps() {
    startWeather();
    field<float>(weather, 544) = 0.5f;
    field<double>(view, 2960) = 0.02;
    for (double angle : {1.85, 1.92, 2.10}) {
        for (double elapsed : {2.5, 6.5}) {
            field<double>(weather, 104) = angle;
            field<double>(weather, 120) = 0.0;
            field<double>(view, 2968) = elapsed;
            ROUTINE(Weather_Frame, 0x5a9dc0)(weather, nullptr);
            const double darkness = field<double>(weather, 56);
            const float level = field<float>(weather, 532);
            fprintf(report, "twilight angle=%.2f elapsed=%.1f wave=%.12f lamp=%08lx\n",
                    angle, elapsed, darkness, field<DWORD>(weather, 532));
            require(level > 0.0f, "positive lamp intensity across twilight");
        }
    }
}

static unsigned long long bits(const BYTE* p) {
    unsigned long long value;
    memcpy(&value, p, sizeof(value));
    return value;
}

static int onStudyEvent(BYTE*, int, int);
static int playerEvent(BYTE* actor, int kind, int argument) {
    if (strstr(GetCommandLineA(), "rival-replay-study")) return onStudyEvent(actor, kind, argument);
    fprintf(report, "event %d %d %s job=%d", tick, kind, field<char*>(actor, 8), field<int>(actor, 100));
    // Delivery/settlement events carry a record. Its flags and amounts are values across both hosts.
    if (kind == 11 && argument) {
        const BYTE* data = reinterpret_cast<const BYTE*>(argument);
        fprintf(report, " flags=%u amount=%016llx", unsigned(data[0]), bits(data + 32));
    }
    else
        fprintf(report, " arg=%s", argument ? "present" : "0");
    fputc('\n', report);
    return event(actor, kind, argument);
}

static void presentEvent(int handle, int kind) {
    BYTE* record = field<BYTE*>(reinterpret_cast<BYTE*>(handle), 8);
    fprintf(report, "present %d %d id=%d type=%d node=%d\n", tick, kind,
            field<int>(record, 0), field<int>(record, 8), field<int>(record, 24));
}

// Replay the unsigned subtractive generator on a copy. Matching both indices alone
// would miss 55 draws. Compare all 55 words and both cursors at every checkpoint.
struct RandomTrace {
    DWORD address;
    const char* name;
    DWORD previous[57];
    unsigned total;

    void sample() {
        const BYTE* state = global(address);
        unsigned draws = 0;
        if (tick) {
            while (memcmp(previous, state, sizeof previous)) {
                require(draws < 100000, "RNG transition does not follow subtractive draws");
                DWORD i = previous[55] = (previous[55] + 1) % 55;
                DWORD j = previous[56] = (previous[56] + 1) % 55;
                previous[i] -= previous[j];
                ++draws;
            }
        }
        memcpy(previous, state, sizeof previous);
        total += draws;
        fprintf(report, "rng %d %s draws=%u total=%u", tick, name, draws, total);
        if (!tick || tick == ticks)
            for (DWORD word : previous) fprintf(report, " %08lx", word);
        fputc('\n', report);
    }
};

static void snapshot(RandomTrace (&rng)[2]) {
    fprintf(report, "clock %d session=%016llx campaign=%016llx hour=%016llx tick_counter=%d\n", tick,
            bits(global(0x68a820)), bits(global(0x68d190)), bits(weather + 88), field<int>(global(0x68d134), 0));
    for (auto& generator : rng) generator.sample();

    BYTE* head = field<BYTE*>(global(0x68b990), 0);
    unsigned count = 0, humans = 0;
    for (BYTE* p = field<BYTE*>(head, 0); p != head; p = field<BYTE*>(p, 0)) {
        const char* id = field<char*>(p, 8);
        ++count;
        require(id && count <= 512, "saved campaign roster");
        humans += strcmp(id, "$$$_LIVE_0_0") == 0;
        const auto& road = field<RoadPosition>(p, 40);
        const DWORD flags = field<DWORD>(p, 96);
        const BYTE* xyz = p + (flags & 1 ? 624 : 312);
        BYTE* vehicle = field<BYTE*>(p, 516);
        fprintf(report, "pose %d %s model=%d flags=%08lx job=%d road=%d,%d,%016llx,%d,%d,%d,%d xyz=%016llx,%016llx,%016llx\n",
                tick, id, vehicle ? field<int>(vehicle, 4) : -1, flags, field<int>(p, 100),
                road.road, road.node, bits(p + 48), road.segment, road.object, road.flags, road.last,
                bits(xyz), bits(xyz + 8), bits(xyz + 16));
    }
    require(humans == 1, "one human driver from saved slot");
    fprintf(report, "roster %d %u\n", tick, count);
}

static BYTE* activeHold(BYTE* p) {
    for (int offset : {520, 516}) {
        BYTE* vehicle = field<BYTE*>(p, offset);
        if (vehicle && field<int>(vehicle, 4) >= 0) return vehicle + 28;
    }
    return nullptr;
}

static void checkHireDispatch(bool loaded) {
    BYTE* head = field<BYTE*>(global(0x68b990), 0);
    BYTE* human = nullptr;
    BYTE* driver = nullptr;
    for (BYTE* p = field<BYTE*>(head, 0); p != head; p = field<BYTE*>(p, 0)) {
        if (field<int>(p, 92) == 1) human = p;
        if (!strcmp(field<char*>(p, 8), "$$$_AI_33")) driver = p;
    }
    require(human && driver && field<int>(driver, 100) == 257, "Vitek available at the hire market");
    BYTE* hold = activeHold(driver);
    require(hold && field<BYTE*>(hold, 0) == field<BYTE*>(hold, 4), "empty saved truck");
    BYTE* freight = nullptr;
    if (loaded) {
        // Transfer an existing consignment in this disposable campaign.
        for (BYTE* p = field<BYTE*>(head, 0); p != head; p = field<BYTE*>(p, 0)) {
            if (field<int>(p, 92) != 2) continue;
            BYTE* donor = activeHold(p);
            if (!donor || field<BYTE*>(donor, 0) == field<BYTE*>(donor, 4)) continue;
            BYTE temp[12];
            memcpy(temp, hold, 12);
            memcpy(hold, donor, 12);
            memcpy(donor, temp, 12);
            freight = field<BYTE*>(hold, 0);
            break;
        }
        require(freight != nullptr, "loaded-hire control has freight");
        field<double>(human, 136) += 1000000.; // Keep affordability outside this control.
    }
    require(ROUTINE(Player_Hire, 0x476bc0)(human, driver) == 0, "hire from no_hire");
    if (loaded) {
        BYTE* town = field<BYTE**>(global(0x68cec0), 0)[field<int>(freight, 12)];
        BYTE* end = field<BYTE*>(driver, 28);
        require(field<BYTE*>(hold, 0) == freight && field<int>(driver, 100) == 4 &&
                end != field<BYTE*>(driver, 24) && field<int>(end, -12) == field<int>(town, 64),
                "loaded hire continues to the cargo destination");
        return;
    }
#ifdef STOCK_WORLD
    const int expectedPickup = 6;
#else
    const int expectedPickup = 0;
#endif
    BYTE* town = field<BYTE**>(global(0x68cec0), 0)[expectedPickup];
    BYTE* points = field<BYTE*>(town, 28);
    require(field<BYTE*>(town, 32) - points >= 3 * 16, "third loading point");
    const int loadingNode = field<int>(points, 2 * 16);
    BYTE* end = field<BYTE*>(driver, 28);
    require(end != field<BYTE*>(driver, 24) && field<int>(end, -12) == loadingNode,
            "driver route ends at the selected loading point");
    fprintf(report, "first order pickup=%d point=%d destination_node=%d\n",
            field<int>(driver, 128), field<int>(driver, 132), loadingNode);
    require(field<BYTE*>(driver, 176) == human && field<int>(driver, 100) == 3 &&
            field<int>(driver, 128) == expectedPickup && field<int>(driver, 132) == 2, "first empty-hire order");
}

#include "ring_study.h"

static void run(BYTE* settings, bool hireDispatch, bool loadedHire, bool rivalReplay) {
    QuickSlot save(strstr(GetCommandLineA(), "-young") ? L"no_hire" : rivalReplay ? L"rivals_simultaneous" : hireDispatch ? L"no_hire" : L"\x0411.\x0421\x041e\x0425\x0420");
    const char* studyLoad=strstr(GetCommandLineA(),"rival-replay-study-load");
    if(studyLoad && strstr(studyLoad,"-world")) {
        int phase=atoi(studyLoad+strlen("rival-replay-study-load"));
        require(phase>=0 && phase<4,"valid world checkpoint");
        const wchar_t* file=strstr(studyLoad,"-mid") ? (phase==1 ? L"midrace.stg" : L"midwait.stg") : checkpointNames[phase];
        IStorage* restored=nullptr;
        require(SUCCEEDED(StgOpenStorage(file,nullptr,STGM_READ|STGM_SHARE_EXCLUSIVE,nullptr,0,&restored)),"open world checkpoint");
        save.slot->Release();
        save.slot=restored;
    }
    ROUTINE(Resources_Construct, 0x5e4af0)(view + 704, nullptr);
    for (int i = 0; i < field<int>(global(0x6ce34c), 0); ++i)
        ROUTINE(Resources_NewRow, 0x5e50d0)(view + 704, nullptr, 200 + ROUTINE(CarType_Number, 0x52ea90)(i));
    for (int row : {300, 100, 101, 1, 2, 3, 4})
        ROUTINE(Resources_NewRow, 0x5e50d0)(view + 704, nullptr, row);
    ROUTINE(Copter_LoadStreams, 0x571d20)(save.slot);
    unsigned records = 0;
    for (int group = 0; group < 400; ++group) {
        BYTE** table = field<BYTE**>(view + 704, group * 4);
        if (table)
            for (int i = 0; i < 500; ++i) records += table[i] != nullptr;
    }
    require(records > 0, "restored world resource records");
    fprintf(report, "world resources=%u env=%016llx,%016llx,%016llx mode=%d\n", records,
            bits(global(0x6f32e8)), bits(global(0x6f32f0)), bits(global(0x6f32f8)), field<int>(windowState, 1304));
    if (strstr(GetCommandLineA(), "rival-replay-study")) {
        ringStudy(settings, save);
        return;
    }
    save.startCampaign(settings);
    if (rivalReplay) {
        freightField(strstr(GetCommandLineA(), "-projected") != nullptr);
        return;
    }
    if (hireDispatch) {
        checkHireDispatch(loadedHire);
        return;
    }
    startWeather();
    // This profile has 50 truckers and one human. The loaded GLBL time survives rebasing.
    require(field<int>(field<BYTE*>(global(0x68cca8), 0), 8) == 50 &&
                field<double>(global(0x68d6c8), 0) > 0, "late-campaign quick slot loaded");
    fprintf(report, "saved clock=%016llx\n", bits(global(0x68d6c8)));
    RandomTrace rng[] = {{0x68b9c8, "player"}, {0x68a870, "world"}};
    snapshot(rng);
    for (tick = 1; tick <= ticks; ++tick) {
        field<double>(view, 2960) = 0.125;
        field<double>(view, 2968) = tick * 0.125;
        ROUTINE(Weather_Frame, 0x5a9dc0)(weather, nullptr);
        ROUTINE(Ai_Tick, 0x42d6e0)();
        require(field<double>(global(0x68a820), 0) == tick * 0.125, "AI consumed the frame clock");
        snapshot(rng);
    }
}
} // namespace saved_world
