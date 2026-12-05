#include "sdl_window.h"

namespace ht2 {

SdlWindow::SdlWindow()
    : SdlWindow(SDL_CreateWindow("HT2 window and input", 800, 600, SDL_WINDOW_RESIZABLE))
{}

SdlWindow::SdlWindow(SDL_Window* window) : window_(window)
{
    if (!window_) return;
    id_ = SDL_GetWindowID(window_);
    SDL_GetWindowSize(window_, &width_, &height_);
    focused_ = (SDL_GetWindowFlags(window_) & SDL_WINDOW_INPUT_FOCUS) != 0;
    running_ = true;
    openGamepad();
}

SdlWindow::~SdlWindow()
{
    if (pad_) SDL_CloseGamepad(pad_);
    if (window_) SDL_DestroyWindow(window_);
}

void SdlWindow::openGamepad()
{
    if (pad_) return;
    int count = 0;
    SDL_JoystickID* devices = SDL_GetGamepads(&count);
    for (int i = 0; i < count && !pad_; ++i) {
        pad_ = SDL_OpenGamepad(devices[i]);
        if (pad_) padId_ = devices[i];
    }
    SDL_free(devices);
}

void SdlWindow::clearInput()
{
    left_ = right_ = up_ = down_ = false;
    leftCtrl_ = rightCtrl_ = keyboardSteering_ = false;
    axes_ = {};
}

bool SdlWindow::useStickSteering() const
{
    return pad_ && !left_ && !right_ && !keyboardSteering_;
}

DrivingInput SdlWindow::input() const
{
    DrivingInput result = axes_;
    if (left_ || right_) result.steering = float(int(right_) - int(left_));
    if (up_) result.throttle = 1.0f;
    if (down_) result.brake = 1.0f;
    return result;
}

void SdlWindow::handle(const SDL_Event& event)
{
    if (!running_) return;
    switch (event.type) {
    case SDL_EVENT_QUIT:
        running_ = false;
        break;
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        if (event.window.windowID == id_) running_ = false;
        break;
    case SDL_EVENT_WINDOW_RESIZED:
        if (event.window.windowID == id_) {
            width_ = event.window.data1;
            height_ = event.window.data2;
        }
        break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
    case SDL_EVENT_WINDOW_FOCUS_GAINED:
        if (event.window.windowID == id_) {
            focused_ = event.type == SDL_EVENT_WINDOW_FOCUS_GAINED;
            if (!focused_) clearInput();
        }
        break;
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP: {
        if (!focused_ || event.key.windowID != id_ || event.key.repeat) break;
        const bool pressed = event.type == SDL_EVENT_KEY_DOWN;
        switch (event.key.scancode) {
        case SDL_SCANCODE_LEFT:
        case SDL_SCANCODE_RIGHT:
            if (event.key.scancode == SDL_SCANCODE_LEFT) left_ = pressed;
            else right_ = pressed;
            // A centred stick must not cut short the keyboard's return to centre.
            keyboardSteering_ = left_ || right_ || axes_.steering == 0;
            break;
        case SDL_SCANCODE_LCTRL: leftCtrl_ = pressed; break;
        case SDL_SCANCODE_RCTRL: rightCtrl_ = pressed; break;
        case SDL_SCANCODE_UP: up_ = pressed; break;
        case SDL_SCANCODE_DOWN: down_ = pressed; break;
        case SDL_SCANCODE_ESCAPE: if (pressed) running_ = false; break;
        }
        break;
    }
    case SDL_EVENT_GAMEPAD_ADDED:
        openGamepad();
        break;
    case SDL_EVENT_GAMEPAD_REMOVED:
        if (event.gdevice.which == padId_) {
            SDL_CloseGamepad(pad_);
            pad_ = nullptr;
            padId_ = 0;
            axes_ = {};
            openGamepad();
        }
        break;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION: {
        if (!focused_ || !pad_ || event.gaxis.which != padId_) break;
        const int value = event.gaxis.value;
        switch (event.gaxis.axis) {
        case SDL_GAMEPAD_AXIS_LEFTX:
            axes_.steering = value / (value < 0 ? 32768.0f : 32767.0f);
            if (value && !left_ && !right_) keyboardSteering_ = false;
            break;
        case SDL_GAMEPAD_AXIS_RIGHT_TRIGGER: axes_.throttle = value / 32767.0f; break;
        case SDL_GAMEPAD_AXIS_LEFT_TRIGGER: axes_.brake = value / 32767.0f; break;
        }
        break;
    }
    }
    if (!running_) clearInput();
}

} // namespace ht2
