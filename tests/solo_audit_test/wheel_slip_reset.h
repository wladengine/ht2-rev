extern "C" int __fastcall Body_StartSteps(BYTE*);
extern "C" void __fastcall Body_PlainStep(BYTE*);
extern "C" void __fastcall Car_CheckDamage(BYTE*, void*);
extern "C" void __fastcall Car_PedalStep(BYTE*);
extern "C" void __fastcall Body_UpdateContacts(BYTE*, void*);
extern "C" double __fastcall Body_SteerAngle(BYTE*, void*);

namespace wheel_slip_reset {
static const DWORD reachedSteering = 0xe0005857;
static void __fastcall NoUpdate(BYTE*) {}
static double __fastcall AfterWheelReset(BYTE*, void*) {
    RaiseException(reachedSteering, 0, 0, nullptr);
    return 0;
}

// Stop at the next reader after the frame's wheel-initialization loop.
// This fixture runs last because it substitutes the steering calculation.
static bool Check() {
    BYTE view[3100] = {};
    gameplay::SetWorld(0x6974c4, view + 0);
    F(double, view, 2960) = 0.02;
    Redirect((void*)0x501930, (void*)NoUpdate);
    Redirect((void*)Car_CheckDamage, (void*)NoUpdate);
    Redirect((void*)0x500850, (void*)NoUpdate);
    Redirect((void*)Car_PedalStep, (void*)NoUpdate);
    Redirect((void*)0x4f0ce0, (void*)NoUpdate);
    Redirect((void*)Body_UpdateContacts, (void*)NoUpdate);
    Redirect((void*)0x4f0090, (void*)AfterWheelReset);
    Redirect((void*)Body_SteerAngle, (void*)AfterWheelReset);
    int errors = 0, cases = 0;
    for (int count : {2, 3, 4, 5, 6, 8}) {
        for (bool plain : {false, true}) for (bool stock : {false, true}) {
            alignas(double) BYTE body[17000] = {};
            F(int, body, 3540) = count;
            memset(body + 6595, 0x5a, 10);
            bool reached = false;
            __try {
                if (plain) {
                    auto step = stock ? reinterpret_cast<decltype(&Body_PlainStep)>(0x4fdc80) : Body_PlainStep;
                    step(body);
                } else {
                    auto start = stock ? reinterpret_cast<decltype(&Body_StartSteps)>(0x4f5820) : Body_StartSteps;
                    start(body);
                }
            }
            __except (GetExceptionCode() == reachedSteering ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
                reached = true;
            }
            if (!reached || body[6595] != 0x5a || body[6604] != 0x5a) ++errors;
            for (int i = 0; i < 8; ++i)
                if (body[6596+i] != (i < count ? 0 : 0x5a)) ++errors;
            ++cases;
        }
    }
    printf("wheel slip reset cases=%d byte errors=%d\n", cases, errors);
    return errors == 0;
}
}
