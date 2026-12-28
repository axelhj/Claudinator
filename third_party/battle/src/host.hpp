#pragma once

#include <memory>
#include <string>

struct lua_State;
struct SDL_Renderer;

class Host {
public:
    explicit Host(SDL_Renderer* renderer = nullptr);
    ~Host();
    Host(const Host&) = delete;
    Host& operator=(const Host&) = delete;

    void run(const char* relativeFile);
    void start(int seed, int turn);
    int frame(double delta, int rate, bool paused, bool select = false, bool follow = false);
    int frameRate() const;
    std::string finish();
    void zoom(float x, float y, float ticks);
    void pan(float dx, float dy);
    void resetCamera();

private:
    struct State;
    std::unique_ptr<State> state_;
};
