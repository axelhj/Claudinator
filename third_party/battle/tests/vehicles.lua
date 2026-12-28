local B=require "battle"
local P=require "soldiers"
local V=require "vehicles"
local T=require "terrain"
local A=require "contacts"
local M=require "motion"
local C=require "combat"
local H=require "command"

local g=B.new(42)
local truck=g.teams[2].units[12]
local foot=g.teams[1].units[23]
local road=g.map.roads[2]
local function position(u,x,y)
    u.x,u.y,u.px,u.py=x,y,x,y
    P.deploy(g,u)
end
g.seconds=60
position(truck,200,T.road(road,200))
local function drive(x,y)
    truck.px,truck.py=truck.x,truck.y
    V.advance(g,truck,{x=x,y=y})
    P.center(truck)
    V.validate(g,truck)
end
drive(400,T.road(road,400))
assert(math.abs(truck.vehicle.distance-900)<1e-6)
for i=0,30 do
    local x,y=M.position(truck,i/30)
    assert(T.onRoad(g.map,x,y,T.roadHalf))
    for _,p in ipairs(truck.people) do
        local px,py=M.position(p,i/30)
        assert(x==px and y==py)
    end
end
local bridge=g.map.bridges[2]
position(truck,bridge.x-T.units(450),bridge.y)
drive(bridge.x+10,bridge.y)
for i=0,100 do assert(not T.water(g.map,M.position(truck,i/100))) end
position(truck,bridge.x,bridge.y)
drive(bridge.x+10,bridge.y+10)
for i=0,100 do assert(not T.water(g.map,M.position(truck,i/100))) end
position(truck,100,100)
drive(180,100)
assert(truck.vehicle.distance<=V.fieldSpeed*g.seconds+1e-6)
local driver=truck.vehicle.driver
driver.disabled=true
local x=truck.x
drive(x+10,100)
assert(truck.x==x and not truck.moving)
driver.disabled=nil
driver.pending=true
P.settle(g,truck,0)
drive(x+10,100)
assert(truck.x==x and not driver.alive and truck.n==19)

-- Replay the original turn 383 pass. The mid-turn separation was 96.6 m,
-- but the endpoints were much farther apart. That is not a discovery.
position(truck,604.78169172939,380.42211509169)
position(foot,607.00122981410,380.52014275750)
truck.px,truck.py=609.02679543912,380.73734551234
foot.px,foot.py=605.26204801002,380.47047784446
truck.moving=true
A.observe(g)
assert(not foot.contact)
local origin=300+T.units(50)
position(truck,origin,300)
position(foot,origin-5,300)
local p=foot.people[1]
p.x,p.y=origin-T.units(99),300
local ridge=75*g.map.cols+76
g.map.elevation[ridge-1],g.map.elevation[ridge],g.map.elevation[ridge+1]=0,200,0
truck.moving=false
A.observe(g)
assert(not foot.contact)
g.rand=function() return 0.1 end
truck.moving=true
A.observe(g)
assert(foot.contact and not foot.contact.visible and foot.contact.person==p)
local team=g.teams[1]
local action=A.order(g,foot,team,C.roles.foot.cost)
assert(action.action=="radio")
local support=false
for _,u in ipairs(team.units) do if u.support then support=true end end
assert(support and A.order(g,foot,team,C.roles.foot.cost).action=="approach")
local flee=A.order(g,truck,g.teams[2],C.roles.armor.cost)
assert(flee.action=="evade" and flee.x>truck.x)
g.map.elevation[ridge]=0
truck.moving=false
A.observe(g)
assert(foot.contact.visible)
local ammo=foot.ammo
local shot=A.order(g,foot,team,C.roles.foot.cost)
assert(shot.fire==truck and shot.observer==p and foot.ammo==ammo-1)
truck.vehicle.driver.stunnedUntil=g.time+60
assert(A.order(g,truck,g.teams[2],C.roles.armor.cost).action=="immobile")
p.x=origin-T.units(101)
A.observe(g)
assert(not foot.contact)

-- A new report is published only on settlement, never during planning.
local scene=B.new(8)
local a,b=scene.teams[1].units[11],scene.teams[2].units[12]
b.x,b.y=a.x+T.units(60),a.y
P.deploy(scene,b)
B.begin(scene)
assert(not a.contact and not next(scene.teams[1].hq.intel))
B.complete(scene)
assert(a.contact and scene.teams[1].hq.intel[b.id])

-- Two vehicles must reach the rendezvous before the column can leave.
local convoy=B.new(42)
local red=convoy.teams[1]
local lead,follow=red.units[12],red.units[14]
H.column(convoy,red)
assert(red.hq.column.action=="rally")
lead.x,lead.y=red.hq.rally.x,red.hq.rally.y
H.column(convoy,red)
assert(not red.hq.formed and H.drive(convoy,red,lead).action=="hold")
follow.x,follow.y=lead.x-T.units(750),lead.y
H.column(convoy,red)
assert(red.hq.formed and red.hq.column.action=="advance")
assert(H.drive(convoy,red,lead).action=="wait")
red.units[18].vehicle.driver.alive=false
local aOrder,bOrder=H.drive(convoy,red,lead),H.drive(convoy,red,follow)
assert(aOrder.x and aOrder.x==bOrder.x and aOrder.y==bOrder.y)
follow.vehicle.driver.alive=false
H.column(convoy,red)
assert(red.hq.column.action=="escort")
