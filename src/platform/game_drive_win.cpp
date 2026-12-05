#include "king.h"
#include "sdl_window.h"
#include <cstring>
#include <cstdio>

extern "C" void __cdecl Sys_Fatal(const char* fmt, const char* arg);

extern "C" void __fastcall Player_Controls(BYTE*, void*);
KING_VAR(int, splitPedals, 6d2068)
extern "C" void __fastcall Engine_SetKeys(BYTE*, void*, int, int);
struct ArrowBindings { BYTE* key[5]; }; // throttle, left, right, brake, fast controls
KING_VAR(ArrowBindings, firstDrivingKeys, 6d1ec0)
KING_VAR(ArrowBindings, secondDrivingKeys, 6d1f7c)
typedef float* AxisBindings[6];
KING_VAR(AxisBindings, drivingAxes, 6d2038)

namespace {
ht2::SdlWindow* inputWindow;
bool initialized;
#ifdef HT2_DRIVE_FIXTURE
void drainEvents();
#include "../../tests/sdl-drive/virtual_drive.inc"
#endif

FILE* controlsTrace()
{
    static bool checked;
    static FILE* file;
    if (!checked) {
        checked = true;
        wchar_t path[32768];
        const DWORD length = GetEnvironmentVariableW(L"HT2_PLAYTEST_CONTROLS", path, 32768);
        if (length && length < 32768) file = _wfopen(path, L"wb");
        if (file) {
            fputs("sample,uptime_ms,world_time,dt_s,focused,analog_steering,left,right,fast,"
                  "steer,gas,brake,axis_steer,axis_brake,axis_gas,actions_hex,"
                  "stick_command,cab_steer,applied_gas,applied_brake,gear_request,x,y,z\n", file);
            fflush(file);
        }
    }
    return file;
}

extern "C" int __fastcall Controls_ActionState(BYTE*, void*, int);
KING_VAR(BYTE, drivingControls, 6d1db8)

bool snapshotActions(char (&actions)[95])
{
    constexpr char hex[] = "0123456789abcdef";
    bool fast = false;
    for (int i = 0; i < 47; ++i) {
        const int value = Controls_ActionState(&drivingControls, nullptr, i);
        if (i == 4) fast = value != 0;
        actions[2*i] = hex[value >> 4];
        actions[2*i+1] = hex[value & 15];
    }
    actions[94] = 0;
    return fast;
}

void drainEvents()
{
    SDL_Event events[32];
    int count;
    while ((count = SDL_PeepEvents(events, 32, SDL_GETEVENT, SDL_EVENT_FIRST, SDL_EVENT_LAST)) > 0) {
        for (int i = 0; i < count; ++i) {
            const SDL_Event& e = events[i];
            // The game's own window procedure manages menu Escape, close and quit.
            if (e.type == SDL_EVENT_QUIT || e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED ||
                ((e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_KEY_UP) &&
                 e.key.scancode == SDL_SCANCODE_ESCAPE)) continue;
            inputWindow->handle(e);
        }
    }
}
}

void GameDriveShutdown()
{
#ifdef HT2_DRIVE_FIXTURE
    fixtureShutdown();
#endif
    delete inputWindow;
    inputWindow = nullptr;
    if (initialized) SDL_QuitSubSystem(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD);
    initialized = false;
}

void GameDrivePoll(HWND hwnd)
{
    if (!hwnd) return;
    if (!inputWindow) {
        SDL_SetHint(SDL_HINT_WINDOWS_ENABLE_MESSAGELOOP, "0");
#ifdef HT2_DRIVE_FIXTURE
        fixtureHints();
#endif
        if (!SDL_InitSubSystem(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD))
            Sys_Fatal("SDL driving input: %s", SDL_GetError());
        initialized = true;
        const SDL_PropertiesID props = SDL_CreateProperties();
        SDL_SetPointerProperty(props, SDL_PROP_WINDOW_CREATE_WIN32_HWND_POINTER, hwnd);
        SDL_Window* wrapper = SDL_CreateWindowWithProperties(props);
        SDL_DestroyProperties(props);
        if (!wrapper) Sys_Fatal("SDL game window: %s", SDL_GetError());
        inputWindow = new ht2::SdlWindow(wrapper);
    }
    SDL_UpdateJoysticks();
    drainEvents();
}

void GameDrivePlayer(BYTE* player)
{
    if (!inputWindow) {
        Player_Controls(player, nullptr);
        return;
    }
#ifdef HT2_DRIVE_FIXTURE
    fixtureInput(*inputWindow);
    SDL_UpdateJoysticks();
    drainEvents();
#endif
    const auto input = inputWindow->input();
    // Controls_Axis(0..2) reads steering, brake, throttle. Separate legacy
    // pedals run from -1 at rest to +1 fully pressed.
    const bool analogSteering = inputWindow->useStickSteering();
    // The vehicle's positive steering direction is left. Keep neutral at +0.
    float values[] = {analogSteering && input.steering != 0 ? -input.steering : 0.0f,
                      2 * input.brake - 1, 2 * input.throttle - 1};
    AxisBindings saved;
    memcpy(saved, drivingAxes, sizeof(saved));
    const int previousMode = splitPedals;
    for (int i = 0; i < 3; ++i) {
        drivingAxes[i] = &values[i];
        drivingAxes[i + 3] = nullptr;
    }
    splitPedals = 1;
    // Digital steering integrates held keys and eases back after release.
    // The two pedal axes keep their independent analog channel.
    const auto first = firstDrivingKeys, second = secondDrivingKeys;
    firstDrivingKeys = {};
    secondDrivingKeys = {};
    BYTE left = inputWindow->steerLeft(), right = inputWindow->steerRight();
    BYTE fast = inputWindow->fastSteering();
    firstDrivingKeys.key[1] = &left;
    firstDrivingKeys.key[2] = &right;
    if (inputWindow->focused()) {
        firstDrivingKeys.key[4] = fast ? &fast : first.key[4];
        secondDrivingKeys.key[4] = second.key[4];
    }
    auto* car = reinterpret_cast<KingObj6d2078*>(player)->m_616;
    auto* cab = car->m_21600;
    Engine_SetKeys(reinterpret_cast<BYTE*>(cab) + 9984, nullptr, 1, analogSteering);
    FILE* trace = controlsTrace();
    char actions[95];
    const bool fastAction = trace && snapshotActions(actions);
    Player_Controls(player, nullptr);
    if (trace) {
        static unsigned sequence;
        const BYTE* body = reinterpret_cast<const BYTE*>(cab);
        const BYTE* item = reinterpret_cast<const BYTE*>(car) + 16;
        const float* pose = reinterpret_cast<const float*>(item + (*reinterpret_cast<const int*>(item+1440) ? 1792 : 500));
        fprintf(trace, "%u,%lu,%.17g,%.17g,%d,%d,%d,%d,%d,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%s,"
                "%.9g,%.9g,%.9g,%.9g,%d,%.9g,%.9g,%.9g\n",
                sequence++, GetTickCount(), g_pMainView->m_2968, Game_FrameTime(), inputWindow->focused(),
                analogSteering, left, right, fastAction,
                input.steering, input.throttle, input.brake, values[0], values[1], values[2], actions,
                *reinterpret_cast<const float*>(body + 10012), *reinterpret_cast<const float*>(body + 10720),
                *reinterpret_cast<const float*>(body + 9996),
                *reinterpret_cast<const float*>(body+10000), *reinterpret_cast<const short*>(body+10054),
                pose[9], pose[10], pose[11]);
        // Independent of renderer cadence; bound the loss on a fatal exit.
        if (sequence == 1 || sequence % 16 == 0) fflush(trace);
    }
    firstDrivingKeys = first;
    secondDrivingKeys = second;
    splitPedals = previousMode;
    memcpy(drivingAxes, saved, sizeof(saved));
}
