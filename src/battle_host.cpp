#include "battle_host.hpp"

extern "C" {
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>
}

#include <stdexcept>
#include <string>

namespace battle {
namespace {
constexpr const char* modules[]={
#include "battle_modules.inc"
};

// Host glue only. All decisions, trajectories, casualties and hit rolls
// belong to the unmodified upstream modules in package.preload.
constexpr char bridge[]=R"lua(
local B=require "battle"
local Air=require "aircraft"
local Drone=require "drones"
local g=B.new(scenarioSeed)
for i=1,openingTurns do B.step(g) end
local function fire(events,incoming)
    for _,s in ipairs(events) do
        if not s.intercept and not s.target.air then
            event(s.x,s.y,s.tx,s.ty,s.side,s.heavy,s.role=="plane",s.hit,incoming)
        end
    end
end
function nextFrame()
    if g.active then
        B.complete(g)
        fire(g.shots)
        fire(g.impacts)
    end
    if not g.result then B.begin(g); fire(g.shots,true) end
    for side,team in ipairs(g.teams) do
        local a=team.aircraft
        base(side,a.base.x,a.base.y)
        if not a.lost then
            local x,y=Air.position(a,g.time)
            unit("jet",side,3,0,x,y,a.x,a.y,a.heading,a.route~=nil)
        end
        for _,u in ipairs(team.units) do
            if u.n>0 then
                if u.vehicle then
                    unit(u.id==14 and "truck" or "tank",side,u.id,0,
                        u.px,u.py,u.x,u.y,u.vehicle.heading)
                else
                    local angle=side==1 and 0 or math.pi
                    if u.role=="aa" or u.role=="tube" then
                        unit(u.role,side,u.id,0,u.px,u.py,u.x,u.y,angle)
                    end
                    for _,p in ipairs(u.people) do
                        if p.alive then
                            local role=u.role
                            if role=="aa" or role=="tube" or ((role=="drone" or role=="plane") and p.id>2) then
                                role="crew"
                            end
                            unit(role,side,u.id,p.id,p.px,p.py,p.x,p.y,p.heading or angle)
                        end
                    end
                end
            end
        end
    end
    for _,f in ipairs(g.flights) do
        if g.time>=f.launch then
            local x,y=Drone.position(f,g.time+g.seconds)
            unit(f.kind=="wing" and "wing" or "quad",f.side,f.source.id,0,
                f.x,f.y,x,y,(math.atan2 or math.atan)(y-f.y,x-f.x),true)
        end
    end
    return g.turn,g.seconds,g.result~=nil
end
)lua";
using V=glm::dvec2;
V pair(lua_State* l,int i) { return {lua_tonumber(l,i),lua_tonumber(l,i+1)}; }
int number(lua_State* l,int i) { return int(lua_tointeger(l,i)); }
bool flag(lua_State* l,int i) { return lua_toboolean(l,i)!=0; }
void checked(lua_State* l,int result) {
    if (result) throw std::runtime_error(std::string("Battle host failed - ")+lua_tostring(l,-1));
}
Kind kind(const std::string_view name) {
    if (name=="ops") return Kind::Ops;
    if (name=="drone") return Kind::Operator;
    if (name=="plane") return Kind::Pilot;
    if (name=="crew") return Kind::Crew;
    if (name=="tank") return Kind::Tank;
    if (name=="truck") return Kind::Truck;
    if (name=="tube") return Kind::Gun;
    if (name=="aa") return Kind::AA;
    if (name=="quad") return Kind::Quad;
    if (name=="wing") return Kind::Wing;
    if (name=="jet") return Kind::Jet;
    return Kind::Infantry;
}
}

struct Host::State {
    lua_State* lua=luaL_newstate();
    ~State() { if (lua) lua_close(lua); }
    static Host& self(lua_State* l) {
        return *static_cast<Host*>(lua_touserdata(l,lua_upvalueindex(1)));
    }
};

Host::Host(int seed,int warmup) : state_(std::make_unique<State>()) {
    auto* l=state_->lua;
    if (!l) throw std::runtime_error("Cannot initialize Battle Lua state");
    luaL_openlibs(l);
    lua_pushinteger(l,seed);
    lua_setglobal(l,"scenarioSeed");
    lua_pushinteger(l,warmup);
    lua_setglobal(l,"openingTurns");
    units_.reserve(1050);
    events_.reserve(64);
    const auto bind=[&](const char* name,lua_CFunction fn) {
        lua_pushlightuserdata(l,this);
        lua_pushcclosure(l,fn,1);
        lua_setglobal(l,name);
    };
    bind("base",[](lua_State* l) {
        State::self(l).bases_[number(l,1)-1]=pair(l,2);
        return 0;
    });
    bind("unit",[](lua_State* l) {
        State::self(l).units_.push_back({kind(lua_tostring(l,1)),number(l,2),number(l,3),number(l,4),
            pair(l,5),pair(l,7),lua_tonumber(l,9),flag(l,10)});
        return 0;
    });
    bind("event",[](lua_State* l) {
        auto& sim=State::self(l);
        auto& events=flag(l,9) ? sim.incoming_ : sim.events_;
        events.push_back({pair(l,1),pair(l,3),number(l,5),flag(l,6),flag(l,7),flag(l,8)});
        return 0;
    });
    for (auto* module:modules) checked(l,luaL_dostring(l,module));
    checked(l,luaL_dostring(l,bridge));
    readTurn();
}

Host::~Host()=default;
void Host::readTurn() {
    units_.clear();
    incoming_.clear();
    auto* l=state_->lua;
    lua_getglobal(l,"nextFrame");
    checked(l,lua_pcall(l,0,3,0));
    turn_=number(l,1);
    duration_=lua_tonumber(l,2);
    ended_=flag(l,3);
    lua_settop(l,0);
}

void Host::advance(double seconds) {
    events_.clear();
    elapsed_+=std::max(0.,seconds);
    while (!ended_ && elapsed_>=duration_) {
        elapsed_-=duration_;
        readTurn();
    }
}
}
