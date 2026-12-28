local T=require "terrain"
local S=require "supply"
local P=require "soldiers"
local V=require "vehicles"
local D=require "drones"
local Air=require "aircraft"
local C={}
local min,max,abs=math.min,math.max,math.abs

-- Distances enter in metres, travel rates in metres per simulated second.
-- Ground units use ammunition packs. Aircraft pay for a mission at takeoff.
local function role(cost,metres,speed,hit,wait)
    return {cost=cost,range=T.units(metres),speed=speed,hit=hit,wait=wait}
end
C.roles={
    foot =role(105,   400,  1.24,4,60),
    armor=role(530,   450, V.fieldSpeed,5,120),
    tube =role(1030,  7500, 1.08,5,420),
    drone=role(1,     24000,1.15,5,2400),
    aa   =role(450,   11000,1.15,6,300),
    plane=role(Air.payloadCost,Air.releaseRange,Air.speed,Air.power,Air.service),
    ops  =role(140,   450,  1.35,6,75)
}
C.preparation=D.preparation

local function observer(u)
    return not u.disabled and not u.aircraft
end

local function mark(u,v,d)
    u.near=min(u.near,d*T.metres)
    if d<T.units(u.role=="ops" and 450 or 850) then u.watched=true end
    u.spotted=true
    if v.role=="foot" or v.role=="ops" then u.source="infantry" end
end

function C.observe(g)
    for _,team in ipairs(g.teams) do
        for _,u in ipairs(team.units) do
            if u.n>0 then
                if u.x~=u.groundX or u.y~=u.groundY then
                    u.ground,u.pace,u.cover=T.ground(g.map,u.x,u.y)
                    u.groundX,u.groundY=u.x,u.y
                end
                u.watched,u.spotted,u.near,u.source=false,false,math.huge,nil
            end
        end
    end
    -- Geometry is reciprocal, but eligibility and concealment are directional.
    local range=T.units(6000)
    for _,u in ipairs(g.teams[1].units) do
        if u.n>0 then
            local canSee=observer(u)
            for _,v in ipairs(g.teams[2].units) do
                if v.n>0 and abs(u.x-v.x)<range and (canSee or observer(v)) then
                    local d2=T.dist2(u.x,u.y,v.x,v.y)
                    if d2<range*range and T.sight(g.map,u,v) then
                        local d=math.sqrt(d2)
                        if canSee then mark(v,u,d) end
                        if observer(v) then mark(u,v,d) end
                    end
                end
            end
        end
    end
    for s,team in ipairs(g.teams) do
        for _,u in ipairs(team.units) do
            if u.n>0 then
                local concealed=u.role=="ops" or u.dug or u.ground=="trees" or u.ground=="ditch"
                u.hidden=concealed and not u.watched and u.seen<g.time
                if u.hidden then u.spotted,u.source=false,nil end
                if u.role=="ops" and u.watched and u.seen<g.time then
                    g:report(team.name.." ops spotted",s)
                    u.seen=g.time+3600
                end
            end
        end
    end
end

function C.target(g,u)
    local target,score,distance=nil,math.huge,nil
    local r=C.roles[u.role]
    if u.role=="aa" then
        local a=g.teams[3-u.side].aircraft
        if a.route and a.spotted==g.time then
            local d=T.dist(u.x,u.y,a.x,a.y)
            if d<=r.range then u.inRange=true; return a,d end
        end
    end
    local h=g.teams[u.side].hq
    local enemies=g.teams[3-u.side].units
    -- Only settled reports have a current index. Directly seeded scenarios
    -- can also start with reports before the first observation.
    local ids=h.reportTime==g.time and h.fresh
    for i=1,ids and #ids or #enemies do
        local v=enemies[ids and ids[i] or i]
        local report=h.intel[v.id]
        if v.n>0 and report and report.time==g.time and not v.hidden then
            local d=T.dist(u.x,u.y,v.x,v.y)
            local range=u.role=="aa" and T.units(550) or u.airframe=="wing" and T.units(75000) or r.range
            if u.ground=="hill" and not u.air and not u.airframe then range=range*1.12 end
            if d<=range and (u.role=="drone" or T.sight(g.map,u,v)) then
                local rank=d
                if u.role=="drone" or u.role=="tube" then rank=rank+abs(v.y-u.lane)*0.45 end
                if rank<score then target,score,distance=v,rank,d end
            end
        end
    end
    u.inRange=target~=nil
    return target,distance
end

function C.odds(u,v)
    local cover=min(0.74,v.cover+S.protection(v))
    local accuracy=u.moving and 0.53 or 0.74
    if u.ground=="hill" and not u.air then accuracy=accuracy+0.09 end
    if u.dug then accuracy=accuracy+0.07 end
    if u.air then accuracy=0.81 end
    if u.hidden and not u.sheltered then accuracy=accuracy+0.06 end
    local bonus=1
    if u.dug and v.moving then
        local d=T.dist(u.x,u.y,v.x,v.y)*T.km
        if d<=0.1 then accuracy,bonus=0.98,3
        elseif d<0.7 then bonus=1.6 end
    end
    return max(0.08,accuracy-0.58*cover),bonus*(1-0.55*cover)
end

-- Effects are reserved during planning. Damage becomes visible on settlement.
local function damage(g,shot,v)
    if not shot.heavy or v.air then return end
    if shot.hit and v.dug then shot.site=v.site end
    local land=T.ground(g.map,shot.tx,shot.ty)
    local cost=({road=1500,field=900,trees=450,ditch=300})[land]
    if cost then
        g.damage=g.damage+cost*(shot.role=="plane" and 4 or 1)
        g.marks[#g.marks+1]={x=shot.tx,y=shot.ty}
        if #g.marks>80 then table.remove(g.marks,1) end
    end
    if shot.site then S.impact(g,shot.site,shot.role=="plane") end
end

function C.fire(g,u,v,observer)
    local r=C.roles[u.role]
    if not u.air then u.ready=g.time+r.wait end
    if v.unmanned then return D.fire(g,u,v) end
    if v.air then return Air.intercept(g,u,v) end
    if u.role=="drone" then return D.prepare(g,u,v) end
    local chance,power=C.odds(u,v)
    local hit=g.rand()<chance
    -- Damage scales with actual headcount relative to a 20-person volley.
    local loss=hit and math.ceil(r.hit*(0.35+0.65*g.rand())*power*(u.air and 1 or math.sqrt(u.n/20))) or 0
    local x,y=v.x,v.y
    local emitter=u
    local closest=math.huge
    for _,p in ipairs(u.people or {}) do
        if p.alive and p.strain<=0.85 and p.state~="shelter" then
            local d=(p.x-x)^2+(p.y-y)^2
            if d<closest and T.sight(g.map,p,v) then emitter,closest=p,d end
        end
    end
    if observer then emitter=observer end
    P.hit(v,x,y,loss)
    if v.vehicle and hit and not v.vehicle.driver.pending and loss>=5 then
        v.vehicle.driver.stunnedUntil=g.time+90
    end
    if not hit then x=x+T.units(g.rand()*80-40); y=y+T.units(g.rand()*80-40) end
    local heavy=u.role=="tube" or u.air or u.role=="armor"
    local shot={x=emitter.x,y=emitter.y,tx=x,ty=y,side=u.side,role=u.role,hit=hit,heavy=heavy,target=v}
    if u.role=="foot" or u.role=="ops" then shot.source=u end
    if u.air then
        g:report(g.teams[u.side].name.." airstrike",u.side)
        if hit then
            for _,other in ipairs(g.teams[3-u.side].units) do
                if other~=v and other.n>0 and T.dist(x,y,other.x,other.y)<T.units(150) then
                    P.hit(other,x,y,math.ceil(loss*0.4))
                end
            end
        end
    end
    g.shots[#g.shots+1]=shot
end

local function tally(g,role,hit)
    local counts=g.fire[role] or {shots=0,hits=0}
    counts.shots=counts.shots+1
    if hit then counts.hits=counts.hits+1 end
    g.fire[role]=counts
end

function C.resolve(g)
    g.impacts={}
    for _,shot in ipairs(g.shots) do
        damage(g,shot,shot.target)
        tally(g,shot.role,shot.hit)
        if not shot.intercept and (shot.role=="foot" or shot.role=="tube") then
            local label=shot.role=="foot" and " rifle volley" or " mortar"
            g:report(g.teams[shot.side].name..label..(shot.hit and " hit" or " miss"),shot.side)
        end
    end
    for _,f in ipairs(g.flights) do
        if f.intercepted then tally(g,"drone",false) end
    end
    D.resolve(g,damage)
    for _,s in ipairs(g.impacts) do tally(g,"drone",s.hit) end
end

C.afterLosses=D.afterLosses
return C
