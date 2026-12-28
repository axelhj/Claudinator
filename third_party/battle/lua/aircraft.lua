-- One preassigned fixed-wing aircraft per airbase. The ground staff remain
-- in the normal roster. Only the aircraft follows the sortie's flight path.
local T=require "terrain"
local S=require "supply"
local A={
    speed=150, turnRadius=2000, releaseRange=4500, power=18,
    fuelCost=8000, perKm=65, payloadCost=28000, service=7*3600,
    -- Blue keeps more cash for the cost of holding its territory.
    operatingReserve={85000,115000},
    interceptionChance=0.32
}
local pi=math.pi

function A.assign(team,base)
    local a={role="plane",side=team.side,air=true,base=base,x=base.x,y=base.y,
        state="parked",ready=0,loaded=false,sorties=0,heading=team.side==1 and 0 or pi}
    team.aircraft,base.aircraft=a,a
    base.action=a.state
end

-- HQ replaces reports on settlement. A hot sector, an old report and a
-- contact from another vehicle cannot authorize takeoff or payload release.
local function contact(g,team,a,range)
    local best,chosen
    for id,unit in ipairs(g.teams[3-team.side].units) do
        local r=team.hq.intel[id]
        if r and r.time==g.time and not r.air and unit.n>0
            and (r.source=="infantry" or r.source=="drone") then
            local d=T.dist(a.x,a.y,r.x,r.y)
            if d<=range and (not best or d<best.distance) then
                best,chosen={x=r.x,y=r.y,source=r.source,distance=d,time=r.time},unit
            end
        end
    end
    return best,chosen
end

-- A straight pass, two tangent half-circles and a parallel return leg.
-- Distance along this curve drives both settlement and sub-turn playback.
-- Round only the whole trip to clock seconds to preserve constant speed.
local function route(a,fix,time)
    local radius=T.units(A.turnRadius)
    local length=fix.distance
    local x,y=a.base.x,a.base.y
    local margin=3*radius
    if length==0 or math.min(x,y,T.width-x,T.height-y,fix.x,fix.y,
        T.width-fix.x,T.height-fix.y)<margin then return end
    local total=2*(length+pi*radius)
    local duration=math.ceil(total*T.metres/A.speed)
    local rate=total/duration
    return {start=time,finish=time+duration,x=x,y=y,length=length,radius=radius,
        fuel=A.fuelCost+math.ceil(total*T.km*A.perKm),
        ux=(fix.x-x)/length,uy=(fix.y-y)/length,rate=rate,fix=fix,
        approach=time+math.max(1,math.ceil((length-T.units(A.releaseRange)*0.8)/rate)),
        turn=time+math.ceil(length/rate)}
end

function A.position(a,time)
    local p=a.route
    if not p then return a.x,a.y,a.heading end
    local along,offset,angle
    local l,r=p.length,p.radius
    local s=math.max(0,time-p.start)*p.rate
    if time>=p.finish then along,offset,angle=0,0,2*pi
    elseif s<l then along,offset,angle=s,0,0
    elseif s<l+pi*r then
        angle=(s-l)/r
        along,offset=l+r*math.sin(angle),r*(1-math.cos(angle))
    elseif s<2*l+pi*r then
        along,offset,angle=2*l+pi*r-s,2*r,pi
    else
        angle=pi+(s-2*l-pi*r)/r
        along,offset=r*math.sin(angle),r*(1-math.cos(angle))
    end
    return p.x+along*p.ux-offset*p.uy,p.y+along*p.uy+offset*p.ux,
        (math.atan2 or math.atan)(p.uy,p.ux)+angle
end

function A.plan(g,team)
    local a=team.aircraft
    a.px,a.py=a.x,a.y
    local available=not team.displaced and not team.broke
        and a.base.n>0 and not a.base.disabled
    if a.lost then return end
    if not a.route then
        a.state=g.time<a.ready and "service" or "parked"
        local budget=team.cash-A.operatingReserve[team.side]
        if not available or g.time<a.ready or budget<A.fuelCost then return end
        local fix=contact(g,team,a,math.huge)
        local path=fix and route(a,fix,g.time)
        if not path or budget<path.fuel+(a.loaded and 0 or A.payloadCost) then return end
        -- Check the full bill before debiting either ledger entry.
        assert(S.pay(team,path.fuel,"fuel"))
        if not a.loaded then assert(S.pay(team,A.payloadCost,"payload")) end
        a.route,a.loaded,a.state=path,true,"outbound"
        a.sorties=a.sorties+1
        g:report(team.name.." takeoff / "..fix.source,team.side)
    end
    local p=a.route
    if g.time>=p.turn or not a.loaded then a.state="return"
    elseif g.time>=p.approach and available then
        local fix,target=contact(g,team,a,T.units(A.releaseRange))
        if fix then
            a.loaded,a.state=false,"strike"
            return target
        end
    end
end

function A.deadlines(g,a,deadline)
    if a.route then
        deadline(a.route.approach-g.time,"air approach")
        deadline(a.route.turn-g.time,"air pass")
        deadline(a.route.finish-g.time,"landing")
    elseif not a.lost then deadline(a.ready-g.time,"service") end
end

function A.advance(g,a)
    if a.route then a.x,a.y,a.heading=A.position(a,g.time+g.seconds) end
end

-- Air defense sees a flight at a settled endpoint and may engage next turn.
function A.intercept(g,u,a)
    local hit=g.rand()<A.interceptionChance
    a.hit=a.hit or hit
    g.shots[#g.shots+1]={role=u.role,side=u.side,x=u.x,y=u.y,tx=a.x,ty=a.y,
        hit=hit,target=a,intercept=true}
end

function A.settle(g,team,range)
    local a=team.aircraft
    if not a.route then return end
    a.spotted=nil
    if a.hit then
        a.lost,a.loaded,a.route,a.state=true,false,nil,"lost"
        g:report(team.name.." aircraft lost",team.side)
    elseif g.time>=a.route.finish then
        a.route,a.state,a.ready=nil,"service",g.time+A.service
        g:report(team.name.." landed",team.side)
    else
        for _,v in ipairs(g.teams[3-team.side].units) do
            if v.role=="aa" and v.n>0 and not v.disabled
                and T.dist(a.x,a.y,v.x,v.y)<=range then a.spotted=g.time end
        end
    end
end

function A.validate(g,a)
    assert(a.base.aircraft==a and a.side==a.base.side and a.x>=0 and a.x<=T.width
        and a.y>=0 and a.y<=T.height and T.integer(a.sorties,0,g.turn)
        and type(a.loaded)=="boolean","invalid aircraft")
    if a.route then
        local p=a.route
        assert(not a.lost and p.start<=g.time and p.finish>g.time and p.start<p.approach
            and p.approach<=p.turn and p.turn<p.finish and T.integer(p.fuel,A.fuelCost,S.budget)
            and (p.fix.source=="infantry" or p.fix.source=="drone")
            and p.rate>0 and p.rate*T.metres<=A.speed+1e-6 and p.fix.time==p.start,
            "invalid sortie")
        local x,y=A.position(a,g.time+(g.active and g.seconds or 0))
        assert(x==a.x and y==a.y,"aircraft off course")
    elseif a.lost then assert(a.state=="lost" and not a.loaded)
    else assert(a.x==a.base.x and a.y==a.base.y,"aircraft away from base") end
end

return A
