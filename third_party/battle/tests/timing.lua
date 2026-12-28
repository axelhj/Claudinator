local T=require "terrain"
local B=require "battle"
local C=require "combat"
local P=require "soldiers"
local M=require "motion"

-- Quiet travel uses the full minute. Committing the
-- lookahead cannot leak casualties or construction into the displayed turn.
local g=B.new(42)
B.begin(g)
B.validate(g)
local shown=M.snapshot(g)
local p=shown.teams[1].units[11].people[3]
local x,y=p.x,p.y
B.complete(g)
B.begin(g)
M.connect(shown,nil,g)
assert(shown.time==0 and g.time==B.seconds and shown.works[1].elapsed==0)
assert(p.x==x and p.y==y and shown.teams[2].units[7].site==shown.works[1])
local nx,ny=M.position(g.teams[1].units[11].people[3],0)
assert(x==nx and y==ny)

-- Recycle a retired frame. Mutable fields and interpolation handles must
-- be refreshed, while crew and cell links remain inside the new snapshot.
p.ax,p.ay,p.bx,p.by=1,2,3,4
local cell=shown.cells[1]
cell.owner,cell.ticks,cell.contested=3-cell.owner,100,true
local recycled=M.snapshot(g,shown)
local truck=recycled.teams[1].units[12]
assert(recycled.teams[1].units[11].people[3]==p and not (p.ax or p.ay or p.bx or p.by))
assert(truck.vehicle.crew==truck.people and truck.vehicle.driver==truck.people[1])
assert(truck.vehicle.driver~=g.teams[1].units[12].vehicle.driver)
assert(recycled.cells[1]==cell and cell~=g.cells[1])
assert(cell.owner==g.cells[1].owner and cell.ticks==g.cells[1].ticks and cell.contested==g.cells[1].contested)
for key,c in pairs(g.cells.index) do
    local copy=recycled.cells.index[key]
    assert(copy~=c and copy.x==c.x and copy.y==c.y)
    if c.left then assert(copy.left==recycled.cells.index[key-1]) end
end

-- A curved route meets both endpoints exactly, shares its tangent with
-- the adjacent step and never gives a walker extra speed between samples.
local map={half=0,fences={}}
local a={px=1,py=1,x=2,y=1,alive=true}
local b={px=2,py=1,x=3,y=1.5,alive=true}
local c={x=4,y=2,alive=true}
local limit=T.units(600*P.walkLimit)
M.curve(map,a,nil,b,limit)
M.curve(map,b,a,c,limit)
local _,mid=M.position(a,0.5)
assert(mid<1)
local epsilon=1e-5
local x1,y1=M.position(a,1-epsilon)
local x2,y2=M.position(b,epsilon)
assert(T.dist(2-x1,1-y1,x2-2,y2-1)<1e-8)
local fast={px=0,py=0,x=limit*0.99,y=0}
M.curve(map,fast,{px=0,py=0},nil,limit)
for _,path in ipairs({a,b,fast}) do
    x,y=M.position(path,0)
    assert(x==path.px and y==path.py)
    for i=1,100 do
        nx,ny=M.position(path,i/100)
        assert(T.dist(x,y,nx,ny)*100<=limit+1e-7)
        x,y=nx,ny
    end
    assert(x==path.x and y==path.y)
end
local heading=M.heading({previousHeading=math.pi-0.1,heading=-math.pi+0.1},0.1)
assert(math.abs(heading-math.pi)<1e-8)
local bridge=g.map.bridges[1]
local deck={px=bridge.x-1,py=bridge.y,x=bridge.x+1,y=bridge.y}
M.curve(g.map,deck,nil,{x=deck.x+1,y=deck.y+1,alive=true},limit)
assert(not deck.ax)
for i=0,100 do assert(not T.water(g.map,M.position(deck,i/100))) end

-- A crew prepares on the ground, then its aircraft flies independently.
-- One target moves while in sight, another is hidden beyond the last fix.
local function sortie(mode)
    local battle=B.new(8)
    local source=battle.teams[1].units[6]
    local target=battle.teams[2].units[7]
    for _,team in ipairs(battle.teams) do
        for _,u in ipairs(team.units) do
            if u~=source and u~=target then u.n,u.rifles,u.people=0,0,{} end
        end
        team.total=B.total(team)
    end
    source.x,source.y=target.x-T.units(20000),target.y
    P.deploy(battle,source)
    source.objective.reached=true
    battle.teams[1].hq.intel[target.id]={x=target.x,y=target.y,time=0}
    target.site.elapsed=target.site.duration
    target.site.complete,target.dug=true,true
    battle.rand=function() return mode=="intercept" and 0.1 or 0.98 end
    local ammo=source.ammo
    local operator=source.people[1]
    local sx,sy=operator.x,operator.y
    B.begin(battle)
    local f=source.flight
    assert(f and f.kind=="quad" and not f.people and source.action=="prepare")
    assert(f.launch==600 and f.arrival==1850 and f.speed==16)
    assert(source.ammo==ammo-1 and #battle.shots==0)
    local startX,startY=M.drone(f,599)
    assert(startX==f.x and startY==f.y)
    local mx,my=M.drone(f,1225)
    assert(math.abs(T.dist(f.x,f.y,mx,my)*T.metres-10000)<1e-6)
    while battle.time<1780 do
        B.step(battle)
        assert(#battle.impacts==0 and #battle.flights==1)
        assert(target.n==target.capacity and target.hidden and battle.damage==0)
        assert(sx==operator.x and sy==operator.y and not operator.air)
    end
    local initialX=f.tx
    if mode=="evade" or mode=="guide" then
        local shift=T.units(mode=="guide" and 180 or 2500)
        target.x,target.site.x=target.x+shift,target.site.x+shift
        P.deploy(battle,target)
        B.begin(battle)
        assert(f.tx==initialX,"guidance used a mid-turn position")
        B.complete(battle)
        assert(f.guidance=="Last sighting" and f.tx==initialX)
    end
    local detected,shot=false,false
    while source.flight do
        local previousX,previousY=f.x,f.y
        B.begin(battle)
        if #battle.shots>0 then
            assert(detected and battle.shots[1].intercept)
            shot=true
        end
        B.complete(battle)
        assert(T.dist(previousX,previousY,f.x,f.y)*T.metres<=f.speed*battle.seconds+1e-6)
        detected=detected or target.droneContact==f
        assert(battle.time<2200)
    end
    assert(#battle.flights==0 and source.ammo==ammo-1 and battle.fire.drone.shots==1)
    if mode=="intercept" then
        assert(shot and f.intercepted and #battle.impacts==0 and target.n==target.capacity)
        assert(battle.fire.drone.hits==0)
    elseif mode=="evade" then
        assert(#battle.impacts==1 and not battle.impacts[1].hit and target.n==target.capacity)
    else
        assert(#battle.impacts==1 and battle.impacts[1].hit and target.n<target.capacity)
        assert(battle.fire.drone.hits==1)
        if mode=="guide" then assert(f.guidance=="Onboard" and f.tx>initialX+T.units(100)) end
    end
end
sortie("stationary")
sortie("evade")
sortie("guide")
sortie("intercept")
local wingGame=B.new(8)
local wingCrew=wingGame.teams[1].units[10]
C.fire(wingGame,wingCrew,wingGame.teams[2].units[7])
assert(wingCrew.flight.kind=="wing" and wingCrew.flight.speed>16 and not wingCrew.flight.people)
assert(math.abs(C.roles.foot.range*T.metres-400)<1e-6)

-- Only a working crew can relay a distant report. An autonomous aircraft
-- can acquire a different visible group after the original target is lost.
local D=require "drones"
local f=wingCrew.flight
wingGame.time=f.launch
local target=f.target
target.spotted=true
target.x,target.y=f.x+T.units(7000),f.y
D.observe(wingGame)
assert(f.tx==target.x and f.guidance=="Satellite")
local last=f.tx
wingCrew.disabled=wingGame.time+100
target.x=target.x+1
D.observe(wingGame)
assert(f.tx==last and f.guidance=="Last sighting")
local visible=wingGame.teams[2].units[11]
visible.x,visible.y,visible.hidden=f.x+T.units(1000),f.y,false
D.observe(wingGame)
assert(f.target==visible and f.tx==visible.x and f.guidance=="Onboard")
local speed=f.speed
f.speed=0
assert(not pcall(D.validate,wingGame,f))
f.speed=speed
D.validate(wingGame,f)

-- Destroying the crew before takeoff cancels preparation. Once launched,
-- losing the crew cannot remove a drone already in the air.
local function crewLoss(time)
    local battle=B.new(8)
    local crew=battle.teams[1].units[6]
    C.fire(battle,crew,battle.teams[2].units[7])
    crew.n=0
    battle.time=time
    C.afterLosses(battle)
    return #battle.flights
end
assert(crewLoss(C.preparation)==0)
assert(crewLoss(C.preparation+B.seconds)==1)

-- Satellite crews hold at a distance behind infantry. Only fixed wings
-- can launch from here, and have enough endurance for the outbound leg.
local remote=B.new(42)
local army=remote.teams[1]
local crew,quad=army.units[10],army.units[6]
local enemy=remote.teams[2].units[7]
for _,v in ipairs(army.units) do if v.role=="foot" then v.x=500 end end
crew.x=500
local order=D.station(army,crew)
assert(order.action=="relocate" and math.abs((500-order.x)*T.metres-40000)<1e-6)
crew.x,quad.x,quad.y=order.x,order.x,crew.y
assert(D.station(army,crew).action=="standby")
enemy.x,enemy.y,enemy.hidden=crew.x+T.units(60000),crew.y,false
army.hq.intel[enemy.id]={time=0,x=enemy.x,y=enemy.y}
assert(C.target(remote,crew)==enemy and not C.target(remote,quad))
C.fire(remote,crew,enemy)
assert(crew.flight.arrival<crew.flight.expires)
