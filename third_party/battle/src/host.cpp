#include "host.hpp"
#include "draw.hpp"

extern "C" {
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>
}
#include <stdexcept>

namespace {
int trace(lua_State* lua) {
    lua_getglobal(lua, "debug");
    lua_getfield(lua, -1, "traceback");
    lua_pushvalue(lua, 1);
    lua_pushinteger(lua, 2);
    lua_call(lua, 2, 1);
    return 1;
}

[[noreturn]] void error(lua_State* lua) {
    const char* message = lua_tostring(lua, -1);
    std::string text = message ? message : "unknown Lua error";
    lua_settop(lua, 1);
    throw std::runtime_error(text);
}

// The traceback function stays at index 1 across protected calls.
void call(lua_State* lua, int args, int results = 0) {
    if (lua_pcall(lua, args, results, 1) != 0) error(lua);
}
}

struct Host::State {
    lua_State* lua = luaL_newstate();
    std::unique_ptr<Draw> draw;
    int fps=30;
    ~State() { if (lua) lua_close(lua); }
};

Host::Host(SDL_Renderer* renderer) : state_(std::make_unique<State>()) {
    auto* lua = state_->lua;
    if (!lua) throw std::runtime_error("Lua initialization failed");
    luaL_openlibs(lua);
    lua_pushcfunction(lua, trace);
    lua_getglobal(lua, "package");
    lua_pushstring(lua, BATTLE_ROOT "/lua/?.lua");
    lua_setfield(lua, -2, "path");
    lua_pop(lua, 1);
    if (renderer) {
        state_->draw = std::make_unique<Draw>(renderer);
        state_->draw->bind(lua);
    }
    run("lua/main.lua");
}

Host::~Host() = default;

void Host::run(const char* relativeFile) {
    auto* lua = state_->lua;
    const auto path = std::string(BATTLE_ROOT "/") + relativeFile;
    if (luaL_loadfile(lua, path.c_str()) != 0) error(lua);
    call(lua, 0);
}

void Host::start(int seed, int turn) {
    auto* lua = state_->lua;
    lua_getglobal(lua, "start");
    lua_pushinteger(lua, seed);
    lua_pushinteger(lua, turn);
    call(lua, 2);
}

int Host::frame(double delta, int rate, bool paused, bool select, bool follow) {
    auto* lua = state_->lua;
    if (!state_->draw) throw std::logic_error("frame requires a renderer");
    const auto& d = *state_->draw;
    float x=0, y=0;
    SDL_GetMouseState(&x,&y);
    float mx=-1, my=-1;
    if (SDL_RenderCoordinatesFromWindow(d.renderer,x,y,&mx,&my)
        && mx>=0 && mx<Camera::width && my>=Camera::top && my<Camera::top+Camera::height) {
        mx=(mx-d.camera.x)/d.camera.scale;
        my=(my-Camera::top-d.camera.y)/d.camera.scale;
    } else {
        mx=my=-1000;
    }
    lua_getglobal(lua, "frame");
    lua_pushnumber(lua, delta);
    lua_pushinteger(lua, rate);
    lua_pushboolean(lua, paused);
    lua_pushnumber(lua, state_->draw->camera.scale);
    lua_pushnumber(lua, mx);
    lua_pushnumber(lua, my);
    lua_pushboolean(lua, select);
    lua_pushboolean(lua, follow);
    call(lua, 8, 2);
    int sounds = int(lua_tointeger(lua, -2));
    state_->fps = int(lua_tointeger(lua, -1));
    lua_pop(lua, 2);
    return sounds;
}

int Host::frameRate() const { return state_->fps; }

std::string Host::finish() {
    auto* lua = state_->lua;
    lua_getglobal(lua, "finish");
    call(lua, 0, 1);
    const char* summary = lua_tostring(lua, -1);
    if (!summary) error(lua);
    std::string result(summary);
    lua_pop(lua, 1);
    return result;
}

void Host::zoom(float x, float y, float ticks) { state_->draw->camera.zoom(x, y, ticks); }
void Host::pan(float dx, float dy) { state_->draw->camera.pan(dx, dy); }
void Host::resetCamera() { state_->draw->camera = {}; }
