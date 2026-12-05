// Included only in the regression executable. One new sample per player control frame.
SDL_Joystick* fixtureStick;
SDL_JoystickID fixtureId;
unsigned fixtureTick;
struct DriveSample {
    Sint16 steering, brake, throttle;
    Uint16 keys;
};
static_assert(sizeof(DriveSample) == 8, "four little-endian 16-bit words per sample");
DriveSample* fixtureCycle;
Uint16 fixtureKeys;
double fixtureClock;
KING_VAR(BYTE*, fixtureView, 6974c4)

void fixtureShutdown()
{
    if (fixtureStick) SDL_CloseJoystick(fixtureStick);
    if (fixtureId) SDL_DetachVirtualJoystick(fixtureId);
    fixtureStick = nullptr;
    fixtureId = 0;
    fixtureTick = 0;
    SDL_free(fixtureCycle);
    fixtureCycle = nullptr;
    fixtureKeys = 0;
}

void fixtureHints()
{
    SDL_SetHint(SDL_HINT_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT, "0xf00d/0x1234");
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
}

void fixtureInput(ht2::SdlWindow& window)
{
    const bool extended = SDL_getenv("HT2_FIXTURE_LONG") != nullptr;
    if (extended && !fixtureCycle) {
        size_t size = 0;
        fixtureCycle = static_cast<DriveSample*>(SDL_LoadFile("drive-cycle.bin", &size));
        if (!fixtureCycle || size != 2048 * sizeof(DriveSample))
            Sys_Fatal("Invalid 2048-step SDL driving fixture: %s", SDL_GetError());
    }
    if (extended) {
        double clock;
        memcpy(&clock, fixtureView + 2968, sizeof clock);
        if (fixtureTick && clock == fixtureClock) return;
        fixtureClock = clock;
    }
    const unsigned tick = fixtureTick++;
    SDL_Event focus{};
    focus.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
    focus.window.windowID = SDL_GetWindowID(window.native());
    window.handle(focus);
    if (SDL_getenv("HT2_FIXTURE_KEYBOARD")) {
        auto key = [&](SDL_Scancode code, bool pressed) {
            SDL_Event event{};
            event.type = pressed ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
            event.key.windowID = focus.window.windowID;
            event.key.scancode = code;
            event.key.down = pressed;
            if (!SDL_PushEvent(&event)) Sys_Fatal("Virtual driving key: %s", SDL_GetError());
        };
        Uint16 held = 0;
        if (extended) {
            held = SDL_Swap16LE(fixtureCycle[tick % 2048].keys);
        } else {
            if (tick >= 8 && tick < 180) held |= 1;
            if (tick >= 96 && tick < 120) held |= 2;
            if (tick >= 136 && tick < 160) held |= 4;
            if (tick >= 200 && tick < 240) held |= 8;
            if (tick >= 144 && tick < 156) held |= 16;
        }
        const SDL_Scancode codes[] = {SDL_SCANCODE_UP, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT,
                                     SDL_SCANCODE_DOWN, SDL_SCANCODE_LCTRL};
        for (int i = 0; i < 5; ++i)
            if ((held ^ fixtureKeys) & (1u << i)) key(codes[i], (held & (1u << i)) != 0);
        fixtureKeys = held;
        return;
    }
    if (!fixtureStick) {
        SDL_VirtualJoystickDesc desc;
        SDL_INIT_INTERFACE(&desc);
        desc.name = "HT2 drive regression";
        desc.vendor_id = 0xf00d;
        desc.product_id = 0x1234;
        desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
        desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        fixtureId = SDL_AttachVirtualJoystick(&desc);
        fixtureStick = fixtureId ? SDL_OpenJoystick(fixtureId) : nullptr;
        if (!fixtureStick) Sys_Fatal("Virtual driving controller: %s", SDL_GetError());
        drainEvents();
    }
    Sint16 steer = tick >= 96 && tick < 136 ? 16384 : tick >= 136 && tick < 176 ? -16384 : 0;
    Sint16 gas = tick >= 8 && tick < 180 ? 32767 : -32768;
    Sint16 brake = tick >= 200 && tick < 240 ? 32767 : -32768;
    if (extended) {
        const DriveSample& sample = fixtureCycle[tick % 2048];
        steer = static_cast<Sint16>(SDL_Swap16LE(sample.steering));
        brake = static_cast<Sint16>(SDL_Swap16LE(sample.brake));
        gas = static_cast<Sint16>(SDL_Swap16LE(sample.throttle));
    }
    if (!SDL_SetJoystickVirtualAxis(fixtureStick, SDL_GAMEPAD_AXIS_LEFTX, steer) ||
        !SDL_SetJoystickVirtualAxis(fixtureStick, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, gas) ||
        !SDL_SetJoystickVirtualAxis(fixtureStick, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, brake))
        Sys_Fatal("Virtual driving sample: %s", SDL_GetError());
}
