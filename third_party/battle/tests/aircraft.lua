local B=require "battle"
local T=require "terrain"
local P=require "soldiers"
local C=require "combat"
local H=require "command"
local D=require "drones"
local Air=require "aircraft"

-- Keep normal turn negotiation and settlement, with quiet ground formations.
local function scene()
    local g=B.new(8)
    local red=g.teams[1]
    local a=red.aircraft
    for _,team in ipairs(g.teams) do
        for _,u in ipairs(team.units) do
            if u~=a.base then u.disabled=100000 end
        end
    end
    local target=g.teams[2].units[2]
    target.x,target.y=a.x+T.units(45000),a.y
    P.deploy(g,target)
    return g,red,a,target
end

local function report(g,team,target,source)
    target.spotted,target.source=true,source
    H.update(g)
    assert(team.hq.intel[target.id].time==g.time)
end

local g,red,a,target=scene()
local observer=red.units[11]
observer.x,observer.y,observer.disabled=target.x-T.units(100),target.y,nil
C.observe(g)
H.update(g)
assert(red.hq.intel[target.id].source=="infantry")
observer.disabled=100000
local other=red.units[1]
other.x,other.y,other.disabled=observer.x,observer.y,nil
C.observe(g)
H.update(g)
assert(not red.hq.intel[target.id].source)
red.hq.hot={x=target.x,y=target.y,heat=10}
assert(not Air.plan(g,red) and not a.route)
other.disabled=100000

-- A drone has to observe the contact itself. Its operator is not an
-- independent source of aircraft intelligence.
local crew=red.units[6]
D.prepare(g,crew,target)
local f=crew.flight
g.time=f.launch
f.x,f.y=observer.x,observer.y
C.observe(g)
D.observe(g)
H.update(g)
assert(red.hq.intel[target.id].source=="drone")

g,red,a,target=scene()
local cash=red.cash
report(g,red,target,"infantry")
red.hq.intel[target.id].time=-1
assert(not Air.plan(g,red) and not a.route)
report(g,red,target,"drone")
red.displaced=1
assert(not Air.plan(g,red) and not a.route)
red.displaced=nil
red.cash=Air.operatingReserve[red.side]+Air.fuelCost
assert(not Air.plan(g,red) and not a.route and red.ledger.fuel==0)
red.cash=cash
assert(Air.operatingReserve[2]>Air.operatingReserve[1])

-- The pilot gets one pass. Lost contact means no release and a reusable
-- payload. The complete round trip, including turns, is prepaid once.
local staff=a.base.people[1]
local sx,sy=staff.x,staff.y
B.begin(g)
B.validate(g)
local path=a.route
assert(path and path.fix.source=="drone" and a.state=="outbound")
assert(path.fuel==Air.fuelCost+math.ceil((90000+2*math.pi*Air.turnRadius)/1000*Air.perKm))
assert(red.ledger.fuel==path.fuel and red.ledger.payload==Air.payloadCost)
local lastX,lastY,lastHeading=Air.position(a,0)
for i=1,(path.finish-path.start)*4 do
    local x,y,heading=Air.position(a,i/4)
    local speed=T.dist(x,y,lastX,lastY)*T.metres*4
    assert(math.abs(speed-path.rate*T.metres)<0.01,"uneven flight speed")
    assert(math.abs(heading-lastHeading)*4<=Air.speed/Air.turnRadius+1e-8,"aircraft snapped")
    lastX,lastY,lastHeading=x,y,heading
end
assert(lastX==a.base.x and lastY==a.base.y)
while a.route do
    if not g.active then B.begin(g) end
    assert(g.seconds<=60 and a.state~="hold" and #g.shots==0)
    local x,y=Air.position(a,g.time+g.seconds)
    assert(a.x==x and a.y==y and staff.x==sx and staff.y==sy)
    B.complete(g)
end
assert(a.loaded and a.state=="service" and a.ready==g.time+Air.service)
report(g,red,target,"infantry")
assert(not Air.plan(g,red) and not a.route)
while g.time<a.ready do B.step(g) end
assert(g.time==a.ready)
report(g,red,target,"infantry")
B.step(g)
assert(a.sorties==2 and red.ledger.payload==Air.payloadCost and red.ledger.fuel==path.fuel*2)
local strikes=0
while a.route do
    report(g,red,target,"infantry")
    B.begin(g)
    for _,s in ipairs(g.shots) do
        if s.role=="plane" then
            strikes=strikes+1
            assert(s.target==target and not a.loaded and a.state=="strike")
            assert(T.dist(a.x,a.y,a.px,a.py)>0,"stopped during attack")
        end
    end
    B.complete(g)
end
assert(strikes==1 and not a.loaded and a.state=="service")

-- AA fires only after discovery. A hit removes this airframe permanently.
g,red,a,target=scene()
local aa=g.teams[2].units[1]
aa.x,aa.y,aa.disabled=a.x+T.units(9000),a.y,nil
P.deploy(g,aa)
report(g,red,target,"infantry")
B.begin(g)
assert(not a.spotted and #g.shots==0)
B.complete(g)
assert(a.spotted==g.time and C.target(g,aa)==a)
g.rand=function() return 0.01 end
B.step(g)
assert(a.lost and not a.route and a.state=="lost" and a.base.n==20)
report(g,red,target,"drone")
assert(not Air.plan(g,red) and a.sorties==1)
a.x=0/0
assert(not pcall(Air.validate,g,a))
