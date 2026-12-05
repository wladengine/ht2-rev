// Study-only tickets. Each worker starts a new process from the same AI checkpoint.
struct Ticket {
    BYTE* driver;
    RoadPosition target;
    double cost, arrival;
};
static Ticket tickets[4];
static double studySeconds;
static int deliveries, payments;
static double receipts;
static int onStudyEvent(BYTE* p, int kind, int argument) {
    if (kind == 11 && argument && field<int>(p, 92) == 2 && field<int>(p, 100) == 4) {
        ++deliveries;
        double paid = field<double>((BYTE*)argument, 32);
        if (paid > 0) {
            ++payments;
            receipts += paid;
        }
        if (p[496])
            fprintf(report, "FREIGHT %.2f %s %.2f\n", studySeconds, field<char*>(p, 8), paid);
    }
    if (kind == 10)
        for (auto& t : tickets) {
            if (t.driver != p || field<int>(p, 44) != t.target.node)
                continue;
            if (t.arrival < 0) {
                t.arrival = studySeconds;
                fprintf(report, "ARRIVE %.2f %s cost=%.1f\n", t.arrival, field<char*>(p, 8), t.cost);
            }
            return 0;
        }
    return event(p, kind, argument);
}
extern "C" int* Node_ByName(int*, const char*);
extern "C" void Player_GoTo(BYTE*, RoadPosition, int);
extern "C" void Ai_FillStartGrid();
extern "C" int Ring_StartWaitingDrivers();
extern "C" int Player_Call477c30(BYTE*);
extern "C" void Ai_TruckerNextOrder(BYTE*);
static void skipGrid() {}
static void invite(int direction, double now, double maxCost) {
    BYTE* head = field<BYTE*>(global(0x68b990), 0);
    int truckers = 0, independent = 0, empty = 0, available = 0;
    for (BYTE* p = field<BYTE*>(head, 0); p != head; p = field<BYTE*>(p, 0)) {
        if (field<int>(p, 92) != 2)
            continue;
        ++truckers;
        if (field<BYTE*>(p, 176) != head)
            continue;
        ++independent;
        if (freightOnVehicle(p) >= 0)
            continue;
        ++empty;
        if (!p[496] && field<int>(p, 100) <= 3 && field<BYTE*>(p, 516))
            ++available;
    }
    fprintf(report, "POOL %.2f truckers=%d independent=%d empty=%d available=%d\n", now, truckers, independent,
            empty, available);
    for (int slot = 0; slot < 4; ++slot) {
        if (tickets[slot].driver)
            continue;
        char name[32];
        sprintf(name, "start%d_%d", direction, slot + 1);
        int node;
        ROUTINE(Node_ByName, 0x436510)(&node, name);
        RoadPosition target = {-1, node, 0., 0, 0, 0, -1};
        auto& t = tickets[slot];
        for (BYTE* p = field<BYTE*>(head, 0); p != head; p = field<BYTE*>(p, 0)) {
            if (field<int>(p, 92) != 2 || p[496] || field<int>(p, 100) > 3 || !field<BYTE*>(p, 516) ||
                freightOnVehicle(p) >= 0 || field<BYTE*>(p, 176) != head)
                continue;
            bool taken = false;
            for (int j = 0; j < slot; ++j)
                if (tickets[j].driver == p)
                    taken = true;
            if (taken)
                continue;
            double cost = 0;
            ROUTINE(Road_PositionCostBest, 0x487500)(0, field<RoadPosition>(p, 40), target, &cost);
            if (cost > 0 && cost <= maxCost && (!t.driver || cost < t.cost))
                t = {p, target, cost, -1};
        }
        if (!t.driver)
            break;
        ROUTINE(Player_GoTo, 0x478260)(t.driver, target, 1);
        fprintf(report, "INVITE %.2f %s job=%d cost=%.1f\n", now, field<char*>(t.driver, 8),
                field<int>(t.driver, 100), t.cost);
    }
}
static void scheduledStart(double now) {
    int n = 0, cp;
    ROUTINE(Node_ByName, 0x436510)(&cp, "check_point1");
    RoadPosition target = {-1, cp, 0., 0, 0, 0, -1};
    for (auto& t : tickets) {
        if (!t.driver)
            continue;
        if (t.arrival >= 0 && field<int>(t.driver, 44) == t.target.node) {
            ROUTINE(Player_Retire, 0x417770)(t.driver);
            field<int>(t.driver, 728) = n++;
            ROUTINE(Player_GoTo, 0x478260)(t.driver, target, 1);
            ROUTINE(Player_Call477c30, 0x477c30)(t.driver);
        } else
            ROUTINE(Ai_TruckerNextOrder, 0x4185d0)(t.driver);
        t.driver = nullptr;
    }
    fprintf(report, "START %.2f field=%d\n", now, n);
    if (n) {
        field<BYTE>(global(0x68d168), 0) = 1;
        ROUTINE(Ring_StartWaitingDrivers, 0x4278b0)();
    }
}
