-- Soldiers own their routes and decide locally how to respond to a group order.
local T=require "terrain"
local V=require "vehicles"
local P={walkLimit=1.65}
local min,max,sqrt=math.min,math.max,math.sqrt

local function random(p)
    p.seed=p.seed*48271%2147483647
    return p.seed/2147483647
end

function P.deploy(g,u)
    u.people={}
    u.leader=nil
    for i=1,u.n do
        local seed=(g.seed+u.side*314159+u.id*8191+i*271)%2147483646+1
        local p={id=i,side=u.side,role=u.role,seed=seed,alive=true,
            state="observe",strain=0,alarm=0,heading=u.side==1 and 0 or math.pi}
        -- Mix the stream before sampling positions so adjacent IDs do not line up.
        random(p); random(p); random(p)
        local angle=random(p)*6.28318530718
        local spread=sqrt(random(p))*T.units(65)
        p.dx,p.dy=math.cos(angle)*spread,math.sin(angle)*spread
        p.x,p.y=u.x+p.dx,u.y+p.dy
        if T.water(g.map,p.x,p.y) then p.x,p.y=u.x,u.y end
        p.px,p.py=p.x,p.y
        p.laneOffset=p.dy*0.08
        p.pace=0.88+random(p)*0.24
        p.caution=random(p)
        p.initiative=random(p)
        -- One day of field reserves, twice that for special operations.
        p.reserve=math.floor((22+4*p.initiative)*3600)*(u.role=="ops" and 2 or 1)
        u.people[i]=p
    end
    V.deploy(u)
end

local function nearestCover(map,p)
    local x,y,score=p.x+p.dx,p.y+p.dy,0
    for i=0,7 do
        local angle=math.pi*i/4
        local a,b=p.x+math.cos(angle)*T.units(90),p.y+math.sin(angle)*T.units(90)
        local _,_,cover=T.ground(map,a,b)
        if cover>score and not T.water(map,a,b) then x,y,score=a,b,cover end
    end
    return x,y
end

local function intent(g,u,p,order)
    if order.action=="prepare" or order.action=="flight" or u.flight then
        return order.action or "prepare"
    end
    if order.action=="disabled" then return "disabled" end
    local dx,dy=p.x-u.x,p.y-u.y
    local far=dx*dx+dy*dy>T.units(700)^2
    if p.deck then return "cross",p.x,p.y end
    if far then
        -- An old approach order must not send a straggler across a river
        -- while the group is still on this bank. Finish a committed deck first.
        p.cross=nil
        return "regroup",u.x+p.dx,u.y+p.dy
    end
    if order.action=="build" then
        return "build",u.site.x+p.dx*0.45,u.site.y+p.dy*0.45
    end
    if order.action=="shelter" or (p.alarm>0 and p.caution>0.38) then
        if u.site and u.site.complete and u.site.parts.shelter then
            return "shelter",u.site.x+p.dx*0.28,u.site.y+p.dy*0.28
        end
        if p.cover>0 then return "hide" end
        local x,y=nearestCover(g.map,p)
        return "cover",x,y
    end
    if order.fire then
        if p.strain>0.85 then return "rest" end
        return "fire"
    end
    if p.strain>=1 then return "rest" end
    if order.x then
        local distance=T.dist(p.x,p.y,order.x,order.y)
        -- Each soldier aims for a different point and steers back if separated.
        local x,y=order.x+p.dx,order.y+p.dy
        local river
        local lead=T.units(1200)
        if distance>lead then
            x=p.x+(x-p.x)*lead/distance-dx*0.34+p.dx*0.4
            y=p.y+(y-p.y)*lead/distance-dy*0.34+p.dy*0.4
            -- Preserve the destination bank for bridge selection.
            if g.map.half>0 then
                river=T.river(g.map,p.y)
                if (order.x-(order.river or T.river(g.map,order.y)))*(p.x-river)<0 then
                    x,y=order.x+p.dx,order.y+p.dy
                end
            end
        end
        return "move",x,y,river
    end
    if u.dug and u.site then
        return "hide",u.site.x+p.dx*0.5,u.site.y+p.dy*0.5
    end
    if p.cover>0 and p.caution>0.45 then return "hide" end
    if random(p)<0.25*g.seconds/600 then
        return "patrol",u.x+p.dx+(random(p)-0.5)*T.units(35),u.y+p.dy+(random(p)-0.5)*T.units(35)
    end
    return "observe"
end

-- Preview autonomous decisions without advancing a soldier's random stream.
-- Even a single patrol, regroup or unfinished crossing ends a long wait.
function P.canWait(map,u,order,seconds)
    if u.vehicle or u.aircraft then return true end
    local preview={map=map,seconds=seconds}
    for _,p in ipairs(u.people) do
        if p.alive then
            if p.alarm>0 or p.deck then return false end
            local copy=setmetatable({},{__index=p})
            if p.moving or not p.ground then
                copy.ground,copy.terrainPace,copy.cover=T.ground(map,p.x,p.y)
            end
            local _,x,y=intent(preview,u,copy,order)
            if x and (x~=p.x or y~=p.y) then return false end
        end
    end
    return true
end

-- Sight matters only for climbing. The largest possible stride bounds
-- every attempted fence crossing, including a sidestep along another fence.
local function nearFence(map,x,stride)
    for _,f in ipairs(map.fences) do
        if math.abs(x-f.x)<=stride+1e-7 then return true end
    end
    return false
end

local function move(g,u,p,order,speed)
    p.px,p.py,p.previousHeading=p.x,p.y,p.heading
    if p.moving or not p.ground then
        p.ground,p.terrainPace,p.cover=T.ground(g.map,p.x,p.y)
    end
    local pace=p.terrainPace
    local state,x,y,river=intent(g,u,p,order)
    p.state=state
    p.alarm=max(0,p.alarm-g.seconds)
    if x then
        local paceMS=speed*p.pace*(0.94+random(p)*0.12)*pace
        if state=="cover" or state=="patrol" then paceMS=min(paceMS,0.8) end
        if state=="regroup" then paceMS=paceMS*1.12 end
        local stride=T.units(min(P.walkLimit,paceMS)*g.seconds)
        local watched=u.watched
        if p.role=="ops" and nearFence(g.map,p.x,stride) then
            watched=false
            for _,enemy in ipairs(g.teams[3-u.side].units) do
                if enemy.n>0 and T.dist2(p.x,p.y,enemy.x,enemy.y)<T.units(450)^2 and T.sight(g.map,p,enemy) then
                    watched=true; break
                end
            end
        end
        if not p.cross and u.bridge then p.preferred=u.bridge end
        local action=T.step(g.map,p,max(1,min(T.width-1,x)),max(1,min(T.height-1,y)),stride,watched,river)
        if action=="climb" then p.state="climb" end
    end
    local dx,dy=p.x-p.px,p.y-p.py
    local distance=sqrt(dx*dx+dy*dy)*T.metres
    p.speed=distance/g.seconds
    p.moving=distance>0.01
    if p.moving then
        p.heading=(math.atan2 or math.atan)(dy,dx)
        p.strain=min(1.2,p.strain+distance/(11500-3000*p.caution))
    elseif state=="fire" then
        p.heading=(math.atan2 or math.atan)(order.fire.py-p.y,order.fire.px-p.x)
    else
        p.strain=max(0,p.strain-g.seconds/1800)
    end
end

-- Use a living member nearest the center as the group reference. A plain
-- average can land in the river while the group is crossing a bridge.
function P.center(u,order)
    if u.aircraft then return end
    if u.vehicle and u.role=="armor" then
        u.x,u.y=u.vehicle.x or u.x,u.vehicle.y or u.y
        return
    end
    if u.n==0 then return end
    -- Movement already accumulated the endpoints. After casualties,
    -- recompute from the surviving members instead.
    local x,y=0,0
    if order and order.sumX then
        x,y=order.sumX,order.sumY
    else
        for _,p in ipairs(u.people) do
            if p.alive then x,y=x+p.x,y+p.y end
        end
    end
    x,y=x/u.n,y/u.n
    local leader=order and order.unchanged and u.leader
    if not leader or not leader.alive then
        local best=math.huge
        for _,p in ipairs(u.people) do
            if p.alive then
                local d=(p.x-x)^2+(p.y-y)^2
                if d<best then leader,best=p,d end
            end
        end
        u.leader=leader
    end
    u.px,u.py=leader.px,leader.py
    u.x,u.y=leader.x,leader.y
    u.cross,u.deck,u.dir=leader.cross,leader.deck,leader.dir
end

function P.advance(g,u,order,speed)
    if u.aircraft then
        for _,p in ipairs(u.people) do
            p.speed,p.state,p.alarm=0,"base",max(0,p.alarm-g.seconds)
        end
        return "base"
    end
    if u.role=="armor" then return V.advance(g,u,order) end
    local moving,climbed,sheltered=0,false,0
    local x,y,unchanged=0,0,true
    if order.x and g.map.half>0 then order.river=T.river(g.map,order.y) end
    for _,p in ipairs(u.people) do
        if p.alive then
            move(g,u,p,order,speed)
            x,y=x+p.x,y+p.y
            if p.x~=p.px or p.y~=p.py then unchanged=false end
            if p.moving then moving=moving+1 end
            if p.state=="climb" then climbed=true end
            if p.state=="shelter" then sheltered=sheltered+1 end
        end
    end
    order.sumX,order.sumY,order.unchanged=x,y,unchanged
    u.moving=moving>u.n/2
    u.sheltered=sheltered>u.n/2
    if climbed then return "climb" end
    return u.moving and "move" or "hold"
end

-- Select actual casualties using the pre-move snapshot. Exposed soldiers
-- near the impact are more likely to be lost than their sheltered peers.
function P.hit(u,x,y,loss)
    for _,p in ipairs(u.people) do
        if p.alive then
            p.alarm=max(p.alarm,p.caution>0.75 and 120 or 60)
            p.risk=((p.x-x)^2+(p.y-y)^2)*T.metres^2+random(p)*2100+(p.cover or 0)*3200
            if p.state=="shelter" then p.risk=p.risk+2100 end
        end
    end
    for _=1,min(loss,u.n) do
        local victim
        for _,p in ipairs(u.people) do
            if p.alive and not p.pending and (not victim or p.risk<victim.risk) then victim=p end
        end
        if not victim then break end
        victim.pending=true
    end
end

function P.settle(g,u)
    local n,exhausted=0,0
    for _,p in ipairs(u.people) do
        if p.alive then
            -- Rest cannot undo accumulated fatigue without local supplies.
            if u.isolated>0 then
                p.strain=max(p.strain,min(1,u.isolated/p.reserve))
            end
            local spent=u.isolated>=p.reserve and p.strain>=1
            if p.pending or spent then
                if not p.pending then exhausted=exhausted+1 end
                p.cause=p.pending and "Combat" or "Exhaustion"
                p.alive,p.pending,p.lost=false,nil,g.turn
            else
                n=n+1
            end
        end
    end
    if u.n~=n then
        u.n,u.rifles=n,u.aircraft and 0 or n
        P.center(u)
    end
    return exhausted
end

function P.validate(g,u)
    if u.role=="armor" and u.n>0 then V.validate(g,u) end
    local n=0
    for i,p in ipairs(u.people) do
        if p.alive then
            n=n+1
            assert(i==p.id and p.x>=0 and p.x<=T.width and p.y>=0 and p.y<=T.height,"invalid soldier")
            if p.role~="armor" then
                assert((p.speed or 0)<=P.walkLimit+1e-8,"excessive foot speed")
            end
            assert(not T.water(g.map,p.x,p.y),"soldier in water")
        end
    end
    assert(n==u.n,"group count differs from roster")
end
return P
