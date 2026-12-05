#include "sdl_window.h"
#include <SDL3/SDL_main.h>
#include <cmath>
#include <cstdio>
#include <stdexcept>

static void check(bool condition, const char* label)
{
    if (!condition) throw std::runtime_error(label);
}

static void pump(ht2::SdlWindow& window)
{
    SDL_Event e;
    while (SDL_PollEvent(&e)) window.handle(e);
}

static void send(ht2::SdlWindow& window, SDL_Event event)
{
    check(SDL_PushEvent(&event), "push SDL event");
    pump(window);
}

static void key(ht2::SdlWindow& window, SDL_Scancode code, bool down,
                bool repeat = false, SDL_WindowID id = 0)
{
    SDL_Event e{};
    e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    e.key.windowID = id ? id : SDL_GetWindowID(window.native());
    e.key.scancode = code;
    e.key.down = down;
    e.key.repeat = repeat;
    send(window, e);
}

static void focus(ht2::SdlWindow& window, bool gained)
{
    SDL_Event e{};
    e.type = gained ? SDL_EVENT_WINDOW_FOCUS_GAINED : SDL_EVENT_WINDOW_FOCUS_LOST;
    e.window.windowID = SDL_GetWindowID(window.native());
    send(window, e);
}

static void test()
{
    ht2::SdlWindow window;
    check(window.native(), "create window");
    pump(window);
    focus(window, true);
    key(window, SDL_SCANCODE_LEFT, true);
    key(window, SDL_SCANCODE_UP, true);
    key(window, SDL_SCANCODE_DOWN, true);
    check(window.input().steering == -1 && window.input().throttle == 1 &&
          window.input().brake == 1, "three simultaneous keys");
    key(window, SDL_SCANCODE_RIGHT, true);
    check(window.input().steering == 0 && window.steerLeft() && window.steerRight() &&
          !window.useStickSteering(), "opposing steering keys remain distinct actions");
    key(window, SDL_SCANCODE_LCTRL, true);
    key(window, SDL_SCANCODE_RCTRL, true);
    key(window, SDL_SCANCODE_LCTRL, false);
    check(window.fastSteering(), "right Ctrl remains held");
    key(window, SDL_SCANCODE_LEFT, false);
    check(window.input().steering == 1, "release one steering key");
    key(window, SDL_SCANCODE_RIGHT, false);
    key(window, SDL_SCANCODE_LEFT, true, true);
    key(window, SDL_SCANCODE_LEFT, true, false, SDL_GetWindowID(window.native()) + 1);
    check(window.input().steering == 0, "repeat and foreign window");
    key(window, SDL_SCANCODE_UP, false);
    key(window, SDL_SCANCODE_DOWN, false);
    check(window.input().throttle == 0 && window.input().brake == 0, "release pedals");

    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.name = "HT2 input fixture";
    desc.vendor_id = 0xf00d;
    desc.product_id = 0x1234;
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
    check(id != 0, "attach virtual gamepad");
    pump(window);
    SDL_Joystick* joystick = SDL_OpenJoystick(id);
    check(joystick, "open virtual joystick");
    auto axis = [&](SDL_GamepadAxis code, Sint16 sample) {
        check(SDL_SetJoystickVirtualAxis(joystick, code, sample), "write virtual axis");
        SDL_UpdateJoysticks();
        pump(window);
    };
    axis(SDL_GAMEPAD_AXIS_LEFTX, -32768);
    check(window.input().steering == -1, "full left");
    axis(SDL_GAMEPAD_AXIS_LEFTX, 32767);
    axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 0);
    axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 32767);
    check(window.input().steering == 1 && std::abs(window.input().throttle - 0.5f) < 0.001f &&
          window.input().brake == 1, "steering and independent pedal ranges");
    key(window, SDL_SCANCODE_LEFT, true);
    check(window.input().steering == -1, "keyboard override");
    key(window, SDL_SCANCODE_LEFT, false);
    check(window.input().steering == 1 && window.useStickSteering(), "release restores deflected stick");
    axis(SDL_GAMEPAD_AXIS_LEFTX, 0);
    key(window, SDL_SCANCODE_LEFT, true);
    key(window, SDL_SCANCODE_LEFT, false);
    check(!window.useStickSteering(), "centred stick allows digital return");
    axis(SDL_GAMEPAD_AXIS_LEFTX, 16384);
    check(window.useStickSteering(), "moving the stick takes control");
    key(window, SDL_SCANCODE_UP, true);
    focus(window, false);
    key(window, SDL_SCANCODE_DOWN, true);
    axis(SDL_GAMEPAD_AXIS_LEFTX, -10000);
    focus(window, true);
    check(window.focused() && window.input().steering == 0 && window.input().throttle == 0 &&
          window.input().brake == 0 && !window.fastSteering() && !window.steerLeft(),
          "focus transition clears and gates both devices");
    axis(SDL_GAMEPAD_AXIS_LEFTX, 16384);
    check(std::abs(window.input().steering - 0.5f) < 0.001f, "new sample after focus gain");
    SDL_JoystickID spare = SDL_AttachVirtualJoystick(&desc);
    check(spare != 0, "attach second gamepad");
    pump(window);
    SDL_Joystick* other = SDL_OpenJoystick(spare);
    check(other, "open second virtual joystick");
    check(SDL_SetJoystickVirtualAxis(other, SDL_GAMEPAD_AXIS_LEFTX, -32768), "move second stick");
    SDL_UpdateJoysticks();
    pump(window);
    check(std::abs(window.input().steering - 0.5f) < 0.001f, "ignore inactive gamepad");
    key(window, SDL_SCANCODE_UP, true);
    SDL_CloseJoystick(joystick);
    check(SDL_DetachVirtualJoystick(id), "detach virtual gamepad");
    pump(window);
    check(window.input().steering == 0 && window.input().throttle == 1,
          "detach clears axes and preserves keyboard");
    check(SDL_SetJoystickVirtualAxis(other, SDL_GAMEPAD_AXIS_LEFTX, 32767), "move replacement stick");
    SDL_UpdateJoysticks();
    pump(window);
    check(window.input().steering == 1, "switch to remaining gamepad");
    SDL_CloseJoystick(other);
    check(SDL_DetachVirtualJoystick(spare), "detach replacement gamepad");
    pump(window);
    check(SDL_SetWindowSize(window.native(), 701, 451), "set window size");
    check(SDL_SyncWindow(window.native()), "sync window size");
    pump(window);
    check(window.width() == 701 && window.height() == 451, "resize delivered");
    key(window, SDL_SCANCODE_ESCAPE, true);
    check(!window.running(), "escape exits");
    ht2::SdlWindow second;
    check(second.native(), "create second window");
    SDL_Event quit{};
    quit.type = SDL_EVENT_QUIT;
    send(second, quit);
    check(!second.running(), "application quit exits");
}

int main(int, char**)
{
    SDL_SetHint(SDL_HINT_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT, "0xf00d/0x1234");
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    int result = 0;
    try {
        check(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD), "initialize SDL");
        test();
        std::puts("PASS keyboard, virtual gamepad, focus gating, resize, Escape and quit");
    } catch (const std::exception& error) {
        std::fprintf(stderr, "FAIL %s (SDL: %s)\n", error.what(), SDL_GetError());
        result = 1;
    }
    SDL_Quit();
    return result;
}
