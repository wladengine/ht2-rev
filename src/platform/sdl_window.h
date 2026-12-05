#pragma once

#include <SDL3/SDL.h>

namespace ht2 {

struct DrivingInput {
    float steering;  // -1 left, +1 right
    float throttle;  // 0 released, 1 pressed
    float brake;
};

// The caller owns SDL_INIT_VIDEO | SDL_INIT_GAMEPAD and pumps on the main thread.
class SdlWindow {
public:
    SdlWindow();
    explicit SdlWindow(SDL_Window* window);  // Takes ownership of the SDL wrapper.
    ~SdlWindow();
    SdlWindow(const SdlWindow&) = delete;
    SdlWindow& operator=(const SdlWindow&) = delete;

    SDL_Window* native() const { return window_; }
    void handle(const SDL_Event& event);
    DrivingInput input() const;
    bool steerLeft() const { return left_; }
    bool steerRight() const { return right_; }
    bool fastSteering() const { return leftCtrl_ || rightCtrl_; }
    bool useStickSteering() const;
    bool running() const { return running_; }
    bool focused() const { return focused_; }
    int width() const { return width_; }
    int height() const { return height_; }

private:
    void openGamepad();
    void clearInput();
    SDL_Window* window_;
    SDL_WindowID id_ = 0;
    SDL_Gamepad* pad_ = nullptr;
    SDL_JoystickID padId_ = 0;
    bool running_ = false;
    bool focused_ = false;
    int width_ = 0, height_ = 0;
    bool left_ = false, right_ = false, up_ = false, down_ = false;
    bool leftCtrl_ = false, rightCtrl_ = false, keyboardSteering_ = false;
    DrivingInput axes_{};
};

} // namespace ht2
