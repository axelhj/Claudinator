local B=require "battle"
local C=require "combat"
local T=require "terrain"
local S=require "supply"
local P=require "soldiers"
local Z=require "territory"

local g=B.new(42)
for side,team in ipairs(g.teams) do
    assert(B.total(team)==500 and team.cash+team.spent==1000000)
    for _,u in ipairs(team.units) do
        assert(u.rifles==(u.aircraft and 0 or u.n))
        assert(u.n==u.capacity and #u.people==u.n)
        if u.role=="ops" then assert(u.n==6)
        elseif u.role=="foot" then assert(u.n==22 or u.n==23)
        else assert(u.n==20) end
        local d=T.dist(u.x,u.y,Z.centers[side],388)
        if side==1 then assert(d>Z.radius) else assert(d<=Z.radius) end
    end
end
assert(g.teams[1].ledger.kit>g.teams[2].ledger.kit)
g.fire.foot={shots=1,hits=2}
assert(not pcall(B.validate,g))
g.fire.foot=nil
assert(#g.works>=10 and g.teams[2].ledger.works>=230000)
local w=g.works[1]
assert(w.side==2 and not w.complete)
B.step(g)
assert(w.elapsed==B.seconds and g.works[2].elapsed==B.seconds)
while g.time<7200 do B.step(g) end
assert(w.complete and g.teams[2].units[w.crew].dug)
for _,site in ipairs(g.works) do
    if site.parts.shelter and site.complete then
        local u=g.teams[site.side].units[site.crew]
        u.sheltered=true
        local protection=S.protection(u)
        S.impact(g,site,true)
        assert(u.disabled and not site.parts.shelter and S.protection(u)<protection)
        local cost=site.cost
        S.impact(g,site,true)
        S.impact(g,site,true)
        assert(site.damage==cost and not u.dug)
        break
    end
end

local function duel()
    local game=B.new(7)
    for _,team in ipairs(game.teams) do
        for _,u in ipairs(team.units) do u.n=0; u.rifles=0 end
    end
    local a,b=game.teams[1].units[12],game.teams[2].units[12]
    a.n,b.n=1,1; a.rifles,b.rifles=1,1
    a.x,b.x=300,300+T.units(300)
    a.y,b.y=258,258
    for _,team in ipairs(game.teams) do
        for _,u in ipairs(team.units) do
            P.deploy(game,u)
            if u.n>0 then u.people[1].x,u.people[1].y=u.x,u.y end
        end
    end
    -- Start this fixture at a settled boundary with reciprocal sightings.
    require("combat").observe(game)
    require("command").update(game)
    local sequence={0.01,0.98,0.01,0.98}
    game.rand=function() return table.remove(sequence,1) end
    return game,a,b
end

-- The same sight line can yield a report on only one side.
local d,a,b=duel()
a.disabled=60
C.observe(d)
assert(a.spotted and a.watched and not b.spotted and not b.watched)
a.disabled,b.disabled=nil,60
C.observe(d)
assert(b.spotted and b.watched and not a.spotted and not a.watched)
d,a,b=duel()
B.step(d)
assert(#d.shots==2 and a.n==0 and b.n==0 and d.result=="Draw")
B.step(d)
assert(d.turn==1)
d,a,b=duel()
b.ready=2
B.step(d)
assert(d.result=="Red wins" and a.n==1 and b.n==0)

local broke=B.new(19)
local team=broke.teams[1]
assert(S.pay(team,team.cash-1,"operations"))
B.step(broke)
assert(team.cash==0 and not broke.result and team.total==500)
-- Even a stationary airbase loses staff when reserves run out.
for _,u in ipairs(team.units) do u.isolated=27*3600 end
B.step(broke)
assert(team.total==12 and not broke.result and team.units[3].n==0)
for _,u in ipairs(team.units) do u.isolated=53*3600 end
B.step(broke)
assert(broke.result=="Blue wins" and team.total==0)
local both=B.new(8)
for _,t in ipairs(both.teams) do
    assert(S.pay(t,t.cash,"operations"))
    for _,u in ipairs(t.units) do u.isolated=53*3600 end
end
B.step(both)
assert(both.result=="Draw" and both.reason=="Mutual elimination")

d,a,b=duel()
a.role="ops"; a.people[1].role="ops"; a.vehicle=nil
d.teams[1].hq.intel={}
d.teams[2].hq.intel={}
a.x,b.x=180,380
a.people[1].x,b.people[1].x=a.x,b.x
B.step(d)
assert(a.hidden)
b.x,b.y=a.x+T.units(180),a.y
b.people[1].x,b.people[1].y=b.x,b.y
B.step(d)
assert(not a.hidden and a.seen>=d.time)
for _,bad in ipairs({-2,1.5,2147483647,math.huge}) do assert(not pcall(B.new,bad)) end
for _,pair in ipairs({{"n",-1},{"n",21},{"x",0/0},{"y",math.huge},{"role","?"},{"ammo",-1}}) do
    local test=B.new(99)
    test.teams[1].units[1][pair[1]]=pair[2]
    assert(not pcall(B.validate,test))
end
d,a,b=duel()
local deck=d.map.bridges[2].x
a.x,b.x=deck,deck+T.units(300)
a.y,b.y=d.map.bridges[2].y,d.map.bridges[2].y
a.people[1].x,a.people[1].y=a.x,a.y
b.people[1].x,b.people[1].y=b.x,b.y
B.step(d)
assert(d.damage==3000 and #d.marks==2)

local test=B.new(19)
local red=test.teams[1]
local plane=red.units[3]
local cash=red.cash
assert(plane.aircraft==red.aircraft and S.equipment.plane.price==0)
assert(not S.consume(red,plane,C.roles.plane.cost) and red.cash==cash)
red.displaced=1
assert(not S.consume(red,plane,C.roles.plane.cost))
assert(not S.pay(red,1,"operations"))
local drone=red.units[6]
assert(S.consume(red,drone,1) and drone.ammo==red.droneStock-1)
assert(red.cash==cash)

-- Cut-off troops can spend remaining rounds, but cannot buy another pack.
local away=B.new(45)
local army=away.teams[2]
local patrol=army.units[21]
patrol.x,patrol.y=1030,100
assert(not Z.supplied(away,army,patrol))
patrol.isolated=24*3600
assert(P.settle(away,patrol)==0 and patrol.n==6)
patrol.ammo=1
assert(S.consume(army,patrol,1) and not S.consume(army,patrol,1))
local home=away.cells[#away.cells]
patrol.x,patrol.y=home.x,home.y
assert(Z.supplied(away,army,patrol))
for _,p in ipairs(patrol.people) do p.x,p.y=home.x,home.y end
B.step(away)
assert(patrol.isolated==0 and S.consume(army,patrol,1))
local ordinary=army.units[11]
ordinary.isolated=ordinary.people[1].reserve-1
P.settle(away,ordinary)
local member=ordinary.people[1]
assert(member.alive and member.strain<1)
ordinary.isolated=ordinary.isolated+1
P.settle(away,ordinary)
assert(not member.alive and member.cause=="Exhaustion" and member.strain>=1)

local c={owner=2,ticks=0}
Z.contest(c,10,0,60)
assert(c.contested and c.owner==2)
Z.contest(c,1,1,60)
assert(c.ticks==0 and c.contested)
for _=1,30 do Z.contest(c,1,0,60) end
assert(c.owner==1 and not c.contested)
for _,cell in ipairs(test.cells) do cell.owner=2 end
Z.update(test)
assert(red.control==0 and red.displaced)
test.time=red.displaced+4800
Z.finish(test)
assert(not test.result and red.total>0)
local morale=B.new(3)
morale.teams[2].total=10
for _=1,50 do Z.finish(morale) end
assert(not morale.result)

d,a,b=duel()
a.cover,b.cover=0,0
a.moving=true
local running=C.odds(a,b)
a.moving=false
assert(C.odds(a,b)>running)
a.ground="hill"
local elevated=C.odds(a,b)
a.ground="grass"
assert(elevated>C.odds(a,b))
a.dug,b.moving=true,true
b.x=a.x+0.2
local _,near=C.odds(a,b)
assert(near>2)

-- A nearby group on the opposite bank cannot claim a cell. On reaching
-- the same bank it must still hold the cell for thirty minutes.
local river=B.new(1)
local target
for _,cell in ipairs(river.cells) do
    local offset=cell.x-T.river(river.map,cell.y)
    if cell.home==2 and offset>15 and offset<40 then target=cell; break end
end
assert(target)
for _,group in ipairs(river.teams) do
    for _,unit in ipairs(group.units) do unit.n=0 end
end
local scout=river.teams[1].units[1]
scout.x,scout.y,scout.n=T.river(river.map,target.y)-18,target.y,20
for _=1,30 do Z.update(river) end
assert(target.owner==2)
scout.x=T.river(river.map,target.y)+18
for _=1,30 do Z.update(river) end
assert(target.owner==1)
-- A stationary footprint still responds to casualties and disablement.
scout.n=3
Z.update(river)
assert(target.red==3)
scout.disabled=60
Z.update(river)
assert(target.red==0)

-- Stock is consumed before replenishment, at the team's actual price.
local fresh=B.new(20).teams[2]
local pilot=fresh.units[6]
local initial=fresh.cash
for _=1,fresh.droneStock do assert(S.consume(fresh,pilot,1)) end
assert(fresh.cash==initial and pilot.ammo==0)
assert(S.consume(fresh,pilot,1) and fresh.cash==initial-fresh.dronePrice)
assert(not pcall(S.pay,fresh,-1,"kit"))
