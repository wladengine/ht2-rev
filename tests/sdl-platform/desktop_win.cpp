#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "sdl_window.h"
#include <SDL3/SDL_main.h>
#include <cstdio>
#include <cstring>
#include <memory>
#include <stdexcept>

static HWND hwnd(SDL_Window* window)
{
    return static_cast<HWND>(SDL_GetPointerProperty(SDL_GetWindowProperties(window),
        SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
}

template<class Pred>
static void awaitState(ht2::SdlWindow& window, Pred ready, const char* message)
{
    const Uint64 start = SDL_GetTicks();
    do {
        SDL_Event e;
        while (SDL_PollEvent(&e)) window.handle(e);
        if (ready()) return;
        SDL_Delay(5);
    } while (SDL_GetTicks() - start < 2000);
    throw std::runtime_error(message);
}

static void activate(HWND target)
{
    // SDL's Windows backend observes the foreground top-level window.
    // SetFocus alone can change thread-local focus while the app is in the background.
    SetForegroundWindow(target);
    SetFocus(target);
}

static void postKey(HWND target, WPARAM key, bool down)
{
    const LPARAM flags = 1 | ((MapVirtualKeyW(UINT(key), MAPVK_VK_TO_VSC) | 0x100) << 16);
    if (!PostMessageW(target, down ? WM_KEYDOWN : WM_KEYUP, key,
                      down ? flags : (flags | LPARAM(0xc0000000u))))
        throw std::runtime_error("post window key message");
}

static int testFocus(ht2::SdlWindow& window)
{
    HWND main = hwnd(window.native());
    activate(main);
    if (GetForegroundWindow() != main) {
        std::puts("SKIP Windows has not granted this process foreground access");
        return 77;
    }
    awaitState(window, [&] { return window.focused() && GetFocus() == main; }, "initial focus");
    postKey(main, VK_UP, true);
    awaitState(window, [&] { return window.input().throttle == 1; }, "native key down");
    postKey(main, VK_UP, false);
    awaitState(window, [&] { return window.input().throttle == 0; }, "native key up");
    postKey(main, VK_LEFT, true);
    awaitState(window, [&] { return window.input().steering == -1; }, "hold native left");
    std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> other(
        SDL_CreateWindow("HT2 focus test", 320, 200, 0), SDL_DestroyWindow);
    if (!other) throw std::runtime_error("create focus test window");
    activate(hwnd(other.get()));
    awaitState(window, [&] { return !window.focused() && window.input().steering == 0; },
               "lose focus while steering");
    activate(main);
    awaitState(window, [&] { return window.focused() && window.input().steering == 0; },
               "regain focus with neutral input");
    std::puts("PASS native key messages and focus transfer");
    return 0;
}

static void testLifecycle(ht2::SdlWindow& window)
{
    HWND main = hwnd(window.native());
    if (!SDL_SetWindowSize(window.native(), 713, 457)) throw std::runtime_error("set size");
    awaitState(window, [&] {
        RECT client{};
        return GetClientRect(main, &client) && client.right == 713 && client.bottom == 457 &&
               window.width() == 713 && window.height() == 457;
    }, "native resize and SDL dimensions");
    if (!PostMessageW(main, WM_CLOSE, 0, 0)) throw std::runtime_error("post close");
    awaitState(window, [&] { return !window.running(); }, "native close request");
    std::puts("PASS native client resize and close");
}

int main(int argc, char** argv)
{
    int result = 0;
    try {
        if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) throw std::runtime_error("initialize");
        ht2::SdlWindow window;
        if (!window.native()) throw std::runtime_error("create main window");
        if (argc == 2 && std::strcmp(argv[1], "--focus") == 0)
            result = testFocus(window);
        else
            testLifecycle(window);
    } catch (const std::exception& error) {
        std::fprintf(stderr, "FAIL %s (SDL: %s)\n", error.what(), SDL_GetError());
        result = 1;
    }
    SDL_Quit();
    return result;
}
