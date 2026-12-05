#include "sdl_window.h"
#include <SDL3/SDL_main.h>
#include <cstdio>

static int run()
{
    ht2::SdlWindow window;
    if (!window.native()) {
        std::fprintf(stderr, "Create window: %s\n", SDL_GetError());
        return 1;
    }
    while (window.running()) {
        auto input = window.input();
        char title[192];
        std::snprintf(title, sizeof(title),
            "HT2 | %dx%d | %s | steer %+.2f throttle %.2f brake %.2f | Arrows / gamepad | Esc exits",
            window.width(), window.height(), window.focused() ? "focused" : "unfocused",
            input.steering, input.throttle, input.brake);
        SDL_SetWindowTitle(window.native(), title);
        SDL_Event event;
        if (!SDL_WaitEvent(&event)) {
            std::fprintf(stderr, "Wait for event: %s\n", SDL_GetError());
            return 1;
        }
        window.handle(event);
        while (SDL_PollEvent(&event)) window.handle(event);
    }
    return 0;
}

int main(int, char**)
{
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    const int result = run();
    SDL_Quit();
    return result;
}
