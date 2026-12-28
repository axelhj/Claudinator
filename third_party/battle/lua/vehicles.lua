-- One wheeled carrier per vehicle group. Its occupants share a single
-- timed track, including every bend, road entry and bridge crossing.
local T=require "terrain"
local V={roadSpeed=15,fieldSpeed=5.5}
local min,max,abs=math.min,math.max,math.abs
local function clamp(x,lo,hi) return max(lo,min(x,hi)) end

function V.deploy(u)
    u.vehicle=nil
    if u.role~="armor" or u.n==0 then return end
    u.vehicle={driver=u.people[1],gap=math.huge,crew=u.people,heading=u.side==1 and 0 or math.pi}
    for _,p in ipairs(u.people) do
        p.x,p.y,p.px,p.py=u.x,u.y,u.x,u.y
        p.state=p.id==1 and "drive" or "ride"
    end
end

function V.canDrive(u,time)
    local p=u.vehicle.driver
    return p.alive and not p.pending and not p.disabled and not u.disabled
        and (p.stunnedUntil or 0)<=time
end

local function point(road,s)
    if road.curve then return s,T.road(road,s) end
    return T.crossroad(road,s),s
end

-- Compare the cost of the approaches and the road leg with a direct drive.
-- Crossing the river requires one of the three paved bridge approaches.
local function route(m,u,x,y)
    local left=u.x<T.river(m,u.y)
    local other=x<T.river(m,y)
    local crossing=m.half>0 and left~=other
    local best=crossing and math.huge or T.dist(u.x,u.y,x,y)/V.fieldSpeed
    local choice,start,finish
    local function consider(r,a,b)
        if r.curve and m.half>0 then
            local mid=T.river(m,r.y)
            local margin=m.half+T.units(20)
            -- Stay on a bridge once committed until back on dry ground.
            if abs(u.y-r.y)>T.deckHalf then
                a=left and min(a,mid-margin) or max(a,mid+margin)
            end
            if abs(y-r.y)>T.deckHalf then
                b=other and min(b,mid-margin) or max(b,mid+margin)
            end
        end
        local ax,ay=point(r,a)
        local bx,by=point(r,b)
        local cost=(T.dist(u.x,u.y,ax,ay)+T.dist(bx,by,x,y))/V.fieldSpeed
            +T.dist(ax,ay,bx,by)/V.roadSpeed
        if crossing and u.bridge and m.roads[u.bridge]==r then cost=cost-5 end
        if cost<best then choice,start,finish,best=r,a,b,cost end
    end
    for _,r in ipairs(m.roads) do consider(r,u.x,x) end
    if not crossing then
        for _,r in ipairs(m.links) do consider(r,u.y,y) end
    end
    return choice,start,finish
end

local function travel(g,u,x,y)
    local m,v=g.map,u.vehicle
    local r,a,b=route(m,u,x,y)
    local path=v.path
    local state={x=u.x,y=u.y}
    local elapsed=0
    local function add(nx,ny,speed,surface)
        local d=T.dist(state.x,state.y,nx,ny)*T.metres
        if d<1e-7 then return false end
        local seconds=min(g.seconds-elapsed,d/speed)
        local f=min(1,speed*seconds/d)
        local dx,dy=(nx-state.x)*f,(ny-state.y)*f
        elapsed=elapsed+seconds
        state.x,state.y=state.x+dx,state.y+dy
        v.heading=(math.atan2 or math.atan)(dy,dx)
        path[#path+1]={x=state.x,y=state.y,t=elapsed/g.seconds,heading=v.heading,
            speed=speed,surface=surface}
        v.distance=v.distance+seconds*speed
        return elapsed<g.seconds-1e-7
    end
    local function approach(tx,ty)
        while T.dist(state.x,state.y,tx,ty)>1e-7 do
            local land,pace=T.ground(m,state.x,state.y)
            local speed=V.fieldSpeed*min(1,pace)
            local probe={x=state.x,y=state.y}
            T.step(m,probe,tx,ty,T.units(min(500,speed*(g.seconds-elapsed))),true)
            if not add(probe.x,probe.y,speed,land) then return false end
        end
        return true
    end
    -- A new order can arrive halfway across a bridge. First clear the
    -- deck along its axis, even if the new objective is off to one side.
    for _,bridge in ipairs(m.bridges) do
        local span=m.half+T.units(15)
        if abs(state.y-bridge.y)<=T.deckHalf and abs(state.x-bridge.x)<span then
            local dir=math.cos(v.heading)>=0 and 1 or -1
            if not add(bridge.x+dir*span,bridge.y,V.roadSpeed,"road") then return end
            r,a,b=route(m,state,x,y)
            break
        end
    end
    if r then
        if not approach(point(r,a)) then return end
        while abs(a-b)>1e-7 do
            -- Short chords stay within the drawn ten-metre carriageway.
            a=a+clamp(b-a,-1.25,1.25)
            local nx,ny=point(r,a)
            if not add(nx,ny,V.roadSpeed,"road") then return end
        end
    end
    approach(x,y)
end

function V.advance(g,u,order)
    local v=u.vehicle
    v.path={{x=u.x,y=u.y,t=0,heading=v.heading,speed=0}}
    v.distance=0
    local able=V.canDrive(u,g.time)
    if order.x and able then
        travel(g,u,clamp(order.x,1,T.width-1),clamp(order.y,1,T.height-1))
    end
    local last=v.path[#v.path]
    if last.t>1-1e-8 then last.t=1
    else
        v.path[#v.path+1]={x=last.x,y=last.y,t=1,heading=v.heading,speed=0}
    end
    u.moving=v.distance>0
    v.x,v.y=last.x,last.y
    local ground=T.ground(g.map,v.x,v.y)
    for _,p in ipairs(u.people) do
        if p.alive then
            p.px,p.py,p.x,p.y=u.x,u.y,v.x,v.y
            p.alarm=max(0,p.alarm-g.seconds)
            p.moving,p.speed,p.heading=u.moving,v.distance/g.seconds,v.heading
            p.ground,p.cover=ground,0
            p.state=p==v.driver and (able and "drive" or "disabled") or "ride"
            p.path=v.path
        end
    end
    u.path=v.path
    return not able and "immobile" or u.moving and "drive" or "hold"
end

function V.sample(path,t)
    for i=2,#path do
        local b=path[i]
        if t<=b.t then
            local a=path[i-1]
            local f=(t-a.t)/(b.t-a.t)
            return a.x+(b.x-a.x)*f,a.y+(b.y-a.y)*f,b
        end
    end
    local b=path[#path]
    return b.x,b.y,b
end

function V.validate(g,u)
    local v=u.vehicle
    assert(v.crew==u.people and v.driver==u.people[1],"missing driver")
    for _,p in ipairs(v.crew) do
        assert(not p.alive or (p.x==u.x and p.y==u.y and p.path==u.path),"detached occupant")
    end
    if not v.path then return end
    assert(v.path[1].t==0 and v.path[#v.path].t==1,"incomplete trip")
    for i=2,#v.path do
        local a,b=v.path[i-1],v.path[i]
        local d=T.dist(a.x,a.y,b.x,b.y)*T.metres
        assert(b.t>a.t and b.speed<=V.roadSpeed and
            abs(d-b.speed*g.seconds*(b.t-a.t))<1e-5,"invalid vehicle speed")
        assert(not T.water(g.map,b.x,b.y) and not T.water(g.map,(a.x+b.x)/2,(a.y+b.y)/2),
            "vehicle left bridge")
    end
end

return V
