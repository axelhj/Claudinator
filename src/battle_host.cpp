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

// Battle owns all orders and combat rolls. Explicit losses inflicted by
// the player enter through this bridge between worker turns.
constexpr char bridge[]=R"lua(
local B=require "battle"
local Air=require "aircraft"
local Drone=require "drones"
local g=B.new(scenarioSeed)
for i=1,openingTurns do if g.result then break end B.step(g) end
function externalLoss(side,group,id)
    local team=g.teams[side]
    if group==3 and id==0 then
        -- A fighter is a separate asset. Its ground staff remain on duty.
        local a=team.aircraft
        a.lost,a.loaded,a.route,a.spotted,a.state=true,false,nil,nil,"lost"
        B.validate(g)
        return
    end
    local u=team.units[group]
    for _,p in ipairs(u.people) do
        if p.alive and (id==0 or p.id==id) then
            p.alive,p.cause,p.lost=false,"Combat",g.turn
            u.n=u.n-1
            u.rifles=math.min(u.rifles,u.n)
            team.total=team.total-1
            g.voters=g.voters-1
        end
    end
    B.validate(g)
end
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
    local workIds={}
    for i,w in ipairs(g.works) do
        workIds[w]=i
        local p=w.parts
        work(i,w.side,w.crew,w.x,w.y,w.complete,p.ditch,p.wall,p.bags,p.plate,p.shelter)
    end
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
                    local seats=0
                    for _,p in ipairs(u.people) do
                        if p.alive then seats=seats+2^(p.id-1) end
                    end
                    unit(u.id==14 and "truck" or "tank",side,u.id,0,
                        u.px,u.py,u.x,u.y,u.vehicle.heading,false,seats)
                else
                    local angle=side==1 and 0 or math.pi
                    local dug=u.dug and not u.moving
                    local position=dug and workIds[u.site] or 0
                    if u.role=="aa" or u.role=="tube" then
                        unit(u.role,side,u.id,0,u.px,u.py,u.x,u.y,angle)
                    end
                    for _,p in ipairs(u.people) do
                        if p.alive then
                            local role=u.role
                            if role=="aa" or role=="tube" or ((role=="drone" or role=="plane") and p.id>2) then
                                role="crew"
                            end
                            unit(role,side,u.id,p.id,p.px,p.py,p.x,p.y,p.heading or angle,false,0,
                                 dug,u.hidden or u.sheltered or p.state=="hide" or p.state=="cover",
                                 position,p.state=="shelter")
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
    bind("work",[](lua_State* l) {
        State::self(l).works_.push_back({number(l,1),number(l,2),number(l,3),pair(l,4),
            flag(l,6),flag(l,7),flag(l,8),flag(l,9),flag(l,10),flag(l,11)});
        return 0;
    });
    bind("unit",[](lua_State* l) {
        State::self(l).units_.push_back({kind(lua_tostring(l,1)),number(l,2),number(l,3),number(l,4),
            pair(l,5),pair(l,7),lua_tonumber(l,9),flag(l,10),
            Key(lua_tointeger(l,11)),flag(l,12),flag(l,13),number(l,14),flag(l,15)});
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
    works_.clear();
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

void Turn::retire(Key who) {
    const auto member=[&](const Unit& u){return u.side==sideOf(who) && u.group==groupOf(who);};
    const int id=personOf(who);
    std::erase_if(units_,[&](Unit& u){
        if (!member(u)) return false;
        if (!id && u.group==3) return u.kind==Kind::Jet;
        if (u.crew && id) {
            u.crew&=~seat(id);
            return !u.crew;
        }
        return !id || u.id==id;
    });
    if (std::none_of(units_.begin(),units_.end(),[&](const Unit& u){return member(u) && u.id;}))
        std::erase_if(units_,[&](const Unit& u){return member(u) && (u.kind==Kind::Gun || u.kind==Kind::AA);});
}

void Host::remove(Key who) {
    auto* l=state_->lua;
    lua_getglobal(l,"externalLoss");
    lua_pushinteger(l,sideOf(who));
    lua_pushinteger(l,groupOf(who));
    lua_pushinteger(l,personOf(who));
    checked(l,lua_pcall(l,3,0,0));
    retire(who);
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
