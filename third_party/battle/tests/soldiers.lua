local B=require "battle"
local P=require "soldiers"
local T=require "terrain"
assert(T.width*T.km==500 and math.abs(B.radius*T.km-75)<1e-8)
local g=B.new(42)
local u=g.teams[1].units[11]
assert(#u.people==23)
local a,b,c=u.people[1],u.people[2],u.people[3]
a.strain=1
b.alarm,b.caution=2,0.98
local x,y=a.x,a.y
P.advance(g,u,{x=u.x+80,y=u.y},10)
assert(a.state=="rest" and x==a.x and y==a.y)
assert(b.state=="cover" or b.state=="hide")
assert(c.moving and c.state=="move")
assert(c.px~=c.x and c.py~=c.y)
-- A soldier's exposure decides who leaves the roster, independently of ID order.
for _,p in ipairs(u.people) do p.x,p.y=100,100 end
b.x,b.y=200,200
P.hit(u,b.x,b.y,1)
assert(b.pending and b.alive)
P.settle(g,u)
assert(not b.alive and a.alive and u.n==22 and u.rifles==22)
local deadX,deadY=b.x,b.y
P.advance(g,u,{x=170,y=90},10)
assert(b.x==deadX and b.y==deadY)
P.validate(g,u)
a.x=0/0
assert(not pcall(P.validate,g,u))

-- Issuing a regroup order cancels a stale approach on the same bank.
-- A soldier already on the deck must reach the far bank first.
g=B.new(42)
u=g.teams[1].units[11]
a=u.people[1]
a.x,a.y=u.x-T.units(1200),u.y
a.cross,a.dir=1,1
P.advance(g,u,{x=800,y=400},B.roles.foot.speed)
assert(a.state=="regroup" and not a.cross and a.x>a.px)
local bridge=g.map.bridges[1]
a.x,a.y,a.cross,a.dir,a.deck=bridge.x,bridge.y,1,1,true
P.advance(g,u,{x=200,y=400},B.roles.foot.speed)
assert(a.state=="cross" and a.x>bridge.x and not T.water(g.map,a.x,a.y))
