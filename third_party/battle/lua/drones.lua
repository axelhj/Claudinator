-- Operators remain on the ground. Only an expendable aircraft follows
-- this track. A leg is fixed until everybody reaches the next boundary.
local T=require "terrain"
local S=require "supply"
local P=require "soldiers"
local D={preparation=600}
local types={
    quad={endurance=42000,speed=16,radius=65,view=1500,power=1},
    wing={endurance=90000,speed=42,radius=100,view=2600,power=1.35}
}

-- A satellite link lets the fixed-wing crew stay 30–50 km behind the
-- leading infantry. The aircraft still flies from the crew's actual site.
function D.station(team,u)
    local dir=team.side==1 and 1 or -1
    local front
    for _,v in ipairs(team.units) do
        if v.role=="foot" and v.n>0 and (not front or dir*(v.x-front)>0) then front=v.x end
    end
    if front then
        local gap=dir*(front-u.x)*T.metres
        if gap<30000 or gap>50000 then
            return {action="relocate",x=front-dir*T.units(40000),y=u.lane}
        end
    end
    return {action="standby"}
end

local function aim(f,time,x,y)
    f.departure,f.tx,f.ty=time,x,y
    local travel=T.dist(f.x,f.y,x,y)*T.metres/f.speed
    f.arrival=time+math.max(1,math.ceil(travel))
end

function D.prepare(g,u,v)
    local kind=u.airframe
    local spec=types[kind]
    local launch=g.time+D.preparation
    local f={kind=kind,speed=spec.speed,air=true,unmanned=true,x=u.x,y=u.y,px=u.x,py=u.y,
        source=u,target=v,side=u.side,launch=launch,
        expires=launch+math.ceil(spec.endurance/spec.speed),strength=g.teams[u.side].dronePower*spec.power}
    aim(f,launch,v.x,v.y)
    u.flight=f
    g.flights[#g.flights+1]=f
    g:report(g.teams[u.side].name.." preparing drone",u.side)
end

function D.position(f,time)
    local t=math.max(0,math.min(1,(time-f.departure)/(f.arrival-f.departure)))
    return f.x+(f.tx-f.x)*t,f.y+(f.ty-f.y)*t
end

function D.validate(g,f)
    assert(f.source.flight==f and f.source.side==f.side and f.target.side~=f.side,"invalid flight")
    assert(f.unmanned and not f.people and f.kind==f.source.airframe
        and types[f.kind] and f.speed==types[f.kind].speed,"invalid drone")
    assert(f.arrival>g.time and f.arrival>f.departure and f.expires>g.time
        and T.integer(f.launch,0,1e9) and T.integer(f.arrival,1,1e9)
        and f.expires==f.launch+math.ceil(types[f.kind].endurance/f.speed) and f.departure==math.max(g.time,f.launch)
        and T.dist(f.x,f.y,f.tx,f.ty)*T.metres<=f.speed*(f.arrival-f.departure)+1e-6,
        "invalid flight segment")
end

-- Detection and course changes happen after settlement. An active crew
-- can relay a sighting. After crew loss only the aircraft's own view works.
function D.observe(g)
    for _,team in ipairs(g.teams) do
        for _,u in ipairs(team.units) do u.droneContact=nil end
    end
    for _,f in ipairs(g.flights) do
        if g.time>=f.launch then
            if g.time==f.launch then g:report(g.teams[f.side].name.." drone launched",f.side) end
            local spec=types[f.kind]
            local enemy=g.teams[3-f.side]
            local best,chosen=math.huge,nil
            f.guidance="Last sighting"
            for _,u in ipairs(enemy.units) do
                if u.n>0 and not u.air then
                    local d=T.dist(u.x,u.y,f.x,f.y)*T.metres
                    local visible=d<=spec.view and (not u.hidden or d<300)
                    if visible then u.spotted,u.source=true,"drone" end
                    local relay=u.spotted and f.source.n>0 and not f.source.disabled
                    if visible or relay then
                        local score=d+(u==f.target and 0 or 3000)
                        if score<best then
                            best,chosen=score,u
                            f.guidance=visible and "Onboard" or f.kind=="wing" and "Satellite" or "Crew report"
                        end
                    end
                    local aa=u.role=="aa"
                    if (aa or u.role=="foot" or u.role=="ops") and not u.disabled
                        and d<=(aa and 5500 or 400) and not u.droneContact then
                        if not f.spotted and g.rand()<(aa and 0.85 or 0.38) then
                            f.spotted=true
                            g:report(enemy.name.." spots drone",enemy.side)
                        end
                        if f.spotted then u.droneContact=f end
                    end
                end
            end
            if chosen then
                f.target=chosen
                aim(f,g.time,chosen.x,chosen.y)
            end
        end
    end
end

function D.order(g,u,team,cost)
    local f=u.droneContact
    if not f or not f.spotted then return end
    u.inRange=true
    if g.time>=u.ready and S.consume(team,u,cost) then return {fire=f} end
end

function D.fire(g,u,f)
    local hit=g.rand()<(u.role=="aa" and 0.72 or 0.27)
    f.intercepted=f.intercepted or hit
    g.shots[#g.shots+1]={role=u.role,side=u.side,x=u.x,y=u.y,tx=f.x,ty=f.y,
        hit=hit,target=f,intercept=true}
end

local function remove(g,i,f)
    table.remove(g.flights,i)
    f.source.flight=nil
end

function D.resolve(g,damage)
    for i=#g.flights,1,-1 do
        local f=g.flights[i]
        if f.intercepted then
            g:report("Drone intercepted",3-f.side)
            remove(g,i,f)
        elseif g.time>=f.launch then
            f.x,f.y=D.position(f,g.time)
            f.px,f.py=f.x,f.y
            if g.time>=f.arrival or g.time>=f.expires then
                local v=f.target
                local radius=types[f.kind].radius
                local hit=v.n>0 and T.dist(f.x,f.y,v.x,v.y)*T.metres<=radius
                if hit then
                    v.seen,v.hidden=g.time+1800,false
                    P.hit(v,f.x,f.y,math.ceil(f.strength*(1-S.protection(v))*(0.6+0.4*g.rand())))
                end
                local blast={role="drone",side=f.side,x=f.x,y=f.y,tx=f.x,ty=f.y,hit=hit,heavy=true,target=v}
                damage(g,blast,v)
                g.impacts[#g.impacts+1]=blast
                g:report(hit and "Drone hit" or "Drone missed",f.side)
                remove(g,i,f)
            elseif g.time>f.departure then
                f.departure=g.time
            end
        end
    end
end

function D.afterLosses(g)
    for i=#g.flights,1,-1 do
        local f=g.flights[i]
        if g.time<=f.launch and f.source.n==0 then remove(g,i,f) end
    end
end
return D
