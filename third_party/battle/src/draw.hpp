#pragma once
#include <SDL3/SDL.h>
#include <memory>

struct lua_State;
class Font {
public:
    explicit Font(SDL_Renderer* renderer);
    ~Font();
    bool draw(float x, float y, float size, const char* text, SDL_Color color, bool right);

private:
    struct Atlas;
    std::unique_ptr<Atlas> atlas_;
};

struct Camera {
    static constexpr int width = 1120, height = 776, top = 72;
    float scale = 1, x = 0, y = 0;
    bool operator==(const Camera&) const = default;
    void pan(float dx, float dy);
    void zoom(float mx, float my, float ticks);
};

struct Draw {
    SDL_Renderer* renderer;
    Font font;
    Camera camera;
    std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> terrain{nullptr, SDL_DestroyTexture};
    Camera terrainCamera;
    int terrainSeed = 0;
    bool map = false;
    explicit Draw(SDL_Renderer* r) : renderer(r), font(r) {}
    void bind(lua_State* lua);
};
