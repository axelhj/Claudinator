#include "draw.hpp"
extern "C" {
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>
}
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

void Camera::pan(float dx, float dy) {
    x = std::clamp(x+dx, width*(1-scale), 0.f);
    y = std::clamp(y+dy, height*(1-scale), 0.f);
}

void Camera::zoom(float mx, float my, float ticks) {
    my -= top;
    if (mx<0 || mx>width || my<0 || my>height || !std::isfinite(ticks)) return;
    const float previous = scale;
    scale = std::clamp(scale*std::pow(1.16f, ticks), 1.f, 960.f);
    pan((mx-x)*(1-scale/previous), (my-y)*(1-scale/previous));
}

namespace {
float number(lua_State* l, int index, float lo = -4096, float hi = 4096) {
    const auto n = luaL_checknumber(l, index);
    luaL_argcheck(l, n>=lo && n<=hi, index, "invalid drawing coordinate");
    return static_cast<float>(n);
}

Draw& context(lua_State* l) {
    return *static_cast<Draw*>(lua_touserdata(l, lua_upvalueindex(1)));
}

void check(lua_State* l, bool ok) {
    if (!ok) luaL_error(l, "SDL draw failed: %s", SDL_GetError());
}

SDL_Color color(lua_State* l, int index) {
    const auto rgb = static_cast<Uint32>(number(l, index, 0, 0xffffff));
    const auto alpha = lua_isnoneornil(l,index+1) ? 255 : int(number(l,index+1,0,255));
    return {Uint8(rgb>>16), Uint8(rgb>>8), Uint8(rgb), Uint8(alpha)};
}

// Geometry and text supply their own colors. Set SDL state only for visible primitives.
void setColor(lua_State* l, SDL_Color c) {
    check(l, SDL_SetRenderDrawColor(context(l).renderer, c.r, c.g, c.b, c.a));
}

float scale(const Draw& d) { return d.map ? d.camera.scale : 1; }

SDL_FPoint point(lua_State* l, int i) {
    const auto& d = context(l);
    const float x = number(l,i), y = number(l,i+1);
    if (!d.map) return {x,y};
    return {x*scale(d)+d.camera.x, y*scale(d)+d.camera.y+Camera::top};
}

int center(lua_State* l) {
    auto& c=context(l).camera;
    const auto p=point(l,1);
    const float x=c.x,y=c.y;
    c.pan(Camera::width/2.f-p.x* c.scale-x, Camera::height/2.f-p.y*c.scale-y);
    lua_pushnumber(l,(x-c.x)/c.scale);
    lua_pushnumber(l,(y-c.y)/c.scale);
    return 2;
}

int viewport(lua_State* l) {
    const auto& c=context(l).camera;
    lua_pushnumber(l,-c.x/c.scale);
    lua_pushnumber(l,-c.y/c.scale);
    lua_pushnumber(l,(Camera::width-c.x)/c.scale);
    lua_pushnumber(l,(Camera::height-c.y)/c.scale);
    return 4;
}

int world(lua_State* l) {
    auto& d = context(l);
    d.map = lua_toboolean(l,1);
    const SDL_Rect clip{0,Camera::top,Camera::width,Camera::height};
    check(l, SDL_SetRenderClipRect(d.renderer, d.map ? &clip : nullptr));
    return 0;
}

// Cache the static terrain and roads at logical resolution. Ownership, units and
// effects are still drawn on the window every frame.
int backdrop(lua_State* l) {
    auto& d = context(l);
    const auto seed = luaL_checknumber(l,1);
    luaL_argcheck(l, seed>=1 && seed<=2147483646 && std::floor(seed)==seed, 1, "invalid seed");
    luaL_checktype(l,2,LUA_TFUNCTION);
    if (!d.terrain) {
        d.terrain.reset(SDL_CreateTexture(d.renderer,SDL_PIXELFORMAT_RGBA8888,
            SDL_TEXTUREACCESS_TARGET,Camera::width,Camera::top+Camera::height));
        if (!d.terrain) {
            lua_pushvalue(l,2);
            lua_call(l,0,0);
            return 0;
        }
        check(l,SDL_SetTextureBlendMode(d.terrain.get(),SDL_BLENDMODE_NONE));
    }
    if (d.terrainSeed!=seed || d.terrainCamera!=d.camera) {
        d.terrainSeed=0;
        auto* previous = SDL_GetRenderTarget(d.renderer);
        check(l,SDL_SetRenderTarget(d.renderer,d.terrain.get()));
        lua_pushvalue(l,2);
        const int status=lua_pcall(l,0,0,0);
        check(l,SDL_SetRenderTarget(d.renderer,previous));
        if (status) return lua_error(l);
        d.terrainCamera=d.camera;
        d.terrainSeed=static_cast<int>(seed);
    }
    const SDL_FRect area{0,Camera::top,Camera::width,Camera::height};
    check(l,SDL_RenderTexture(d.renderer,d.terrain.get(),&area,&area));
    return 0;
}

int rect(lua_State* l) {
    auto& d = context(l);
    const auto p = point(l,1);
    const float w=number(l,3,0)*scale(d), h=number(l,4,0)*scale(d);
    const float x=std::max(0.f,p.x), y=std::max(0.f,p.y);
    const SDL_FRect r{x,y,std::min(p.x+w,1440.f)-x,std::min(p.y+h,900.f)-y};
    const auto c = color(l,5);
    if (r.w<=0 || r.h<=0) return 0;
    setColor(l,c);
    check(l, SDL_RenderFillRect(d.renderer,&r));
    return 0;
}

// Join pairs of horizontal scan lines without seams on tight bends.
int band(lua_State* l) {
    auto& d = context(l);
    const auto p = point(l,1), q = point(l,3);
    const float w = number(l,5,0,100)*scale(d);
    const auto c = color(l,6);
    if (std::max(p.x,q.x)+w<0 || std::min(p.x,q.x)-w>1440 || q.y<0 || p.y>900) return 0;
    const SDL_FColor tint{c.r/255.f,c.g/255.f,c.b/255.f,c.a/255.f};
    const SDL_Vertex vs[] = {{{p.x-w,p.y},tint,{}}, {{q.x-w,q.y},tint,{}},
                             {{q.x+w,q.y},tint,{}}, {{p.x+w,p.y},tint,{}}};
    constexpr int indices[] = {0,1,2,0,2,3};
    check(l, SDL_RenderGeometry(d.renderer,nullptr,vs,4,indices,6));
    return 0;
}

int line(lua_State* l) {
    auto& d = context(l);
    const auto p = point(l,1), q = point(l,3);
    const auto c = color(l,5);
    const float w = lua_isnoneornil(l,7) ? 1 : number(l,7,0,100)*scale(d);
    if (std::max(p.x,q.x)+w<0 || std::min(p.x,q.x)-w>1440 ||
        std::max(p.y,q.y)+w<0 || std::min(p.y,q.y)-w>900) return 0;
    if (w<=1.05f) {
        setColor(l,c);
        check(l, SDL_RenderLine(d.renderer,p.x,p.y,q.x,q.y));
        return 0;
    }
    const float length = std::hypot(q.x-p.x,q.y-p.y);
    if (length<0.001f) return 0;
    const float x=(p.y-q.y)*w/(length*2), y=(q.x-p.x)*w/(length*2);
    const SDL_FColor tint{c.r/255.f,c.g/255.f,c.b/255.f,c.a/255.f};
    const SDL_Vertex vs[] = {{{p.x+x,p.y+y},tint,{}}, {{q.x+x,q.y+y},tint,{}},
                             {{q.x-x,q.y-y},tint,{}}, {{p.x-x,p.y-y},tint,{}}};
    constexpr int indices[] = {0,1,2,0,2,3};
    check(l, SDL_RenderGeometry(d.renderer,nullptr,vs,4,indices,6));
    return 0;
}

int circle(lua_State* l) {
    auto& d = context(l);
    const auto p = point(l,1);
    const float radius = number(l,3,0,1000)*scale(d);
    const auto c = color(l,4);
    if (p.x+radius<0 || p.y+radius<0 || p.x-radius>1440 || p.y-radius>900) return 0;
    setColor(l,c);
    const int steps = std::clamp(int(4*std::sqrt(radius)),10,160);
    std::array<SDL_FPoint,161> points;
    for (int i=0; i<=steps; ++i) {
        const float angle = 2*std::numbers::pi_v<float>*i/steps;
        points[i] = {p.x+radius*std::cos(angle),p.y+radius*std::sin(angle)};
    }
    check(l, SDL_RenderLines(d.renderer,points.data(),steps+1));
    return 0;
}

int text(lua_State* l) {
    auto& d = context(l);
    const auto p = point(l,1);
    const float size = number(l,3,1,64);
    size_t n = 0;
    const char* message = luaL_checklstring(l,4,&n);
    luaL_argcheck(l,n<=256,4,"text too long");
    auto c = color(l,5);
    check(l, d.font.draw(p.x,p.y,size,message,c,lua_toboolean(l,7)));
    return 0;
}
}

void Draw::bind(lua_State* l) {
    lua_newtable(l);
    const luaL_Reg api[] = {{"world",world},{"center",center},{"viewport",viewport},{"backdrop",backdrop},
                            {"band",band},{"line",line},{"rect",rect},
                            {"circle",circle},{"text",text},{nullptr,nullptr}};
    for (auto* f=api; f->name; ++f) {
        lua_pushlightuserdata(l,this);
        lua_pushcclosure(l,f->func,1);
        lua_setfield(l,-2,f->name);
    }
    lua_setglobal(l,"gfx");
}
