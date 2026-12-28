local B=require "battle"
local G=require "governor"
local S=require "supply"
local C=require "combat"
local H=require "command"
local T=require "terrain"

-- The opening march is a long-distance objective on a single common clock.
local g=B.new(42)
B.begin(g)
assert(g.seconds==60 and g.temperature==0 and g.voters==1000 and g.urgent==0)
assert(#g.shots==0 and not next(g.teams[1].hq.intel))
assert(g.teams[1].units[11].objective.distance>50)
assert(g.teams[1].units[11].action=="march")
for _,team in ipairs(g.teams) do
    for _,u in ipairs(team.units) do
        for _,p in ipairs(u.people) do assert(p.request==60) end
    end
end
B.complete(g)
assert(g.time==60 and g.stats.count==1 and g.stats.rows[1].time==60)
assert(G.choose({[1]=1,[60]=999},1000,0)==60)
assert(G.choose({[1]=25,[60]=975},1000,0)==1)
assert(G.choose({[3]=11,[6]=15,[60]=974},1000,0)==6)
assert(G.choose({[60]=1000},1000,90)<10)

-- A completely stationary force can skip quiet time. A recovery stops
-- that wait exactly, then a single movement order restores the minute cap.
local still=B.new(42)
for _,team in ipairs(still.teams) do
    for _,u in ipairs(team.units) do u.disabled=1200 end
end
still.teams[1].units[11].disabled=673
B.step(still)
assert(still.time==600 and still.reasonForStep=="idle" and still.temperature==0)
assert(still.stats.min==600 and still.stats.max==600 and still.voters==1000)
for _,team in ipairs(still.teams) do
    for _,u in ipairs(team.units) do
        for _,p in ipairs(u.people) do assert(p.request==600 and p.x==p.px and p.y==p.py) end
    end
end
B.step(still)
assert(still.time==673 and still.seconds==73 and still.reasonForStep=="disabled")
B.step(still)
assert(still.seconds==60 and still.teams[1].units[11].moving)

local idle=B.new(42)
local waiting={}
for _,team in ipairs(idle.teams) do
    for _,u in ipairs(team.units) do waiting[u]={action="disabled"} end
end
idle.stats.heat=1
G.negotiate(idle,waiting)
assert(idle.seconds<=60)
idle.stats.heat=0
local sentry=idle.teams[1].units[11]
waiting[sentry]={action="observe"}
local p1=sentry.people[1]
p1.seed,p1.caution,p1.stress=1,0,1
G.negotiate(idle,waiting)
assert(p1.stress==0 and p1.request==60)
assert(idle.seconds==60 and p1.seed==1,"a patrol must interrupt a wait without consuming randomness")
waiting[sentry]={action="disabled",untilTime=257}
G.negotiate(idle,waiting)
assert(idle.seconds==257 and idle.reasonForStep=="departure")
idle.teams[1].cash=100
G.negotiate(idle,waiting)
assert(idle.seconds==92 and idle.reasonForStep=="budget")

-- A single stressed group asks for a shorter interval. Every clock,
-- including unrelated marches, passengers and construction, uses it.
local shared=B.new(42)
local alert=shared.teams[1].units[11]
for _,soldier in ipairs(alert.people) do soldier.alarm=90 end
B.begin(shared)
local step=shared.seconds
assert(step<60 and shared.voters==1000 and shared.teams[2].request==60)
local count=0
for _,team in ipairs(shared.teams) do
    for _,u in ipairs(team.units) do
        for _,soldier in ipairs(u.people) do
            assert((soldier.request<60)==(u==alert))
            local distance=u.vehicle and u.vehicle.distance
                or T.dist(soldier.px,soldier.py,soldier.x,soldier.y)*T.metres
            assert(math.abs(soldier.speed*step-distance)<1e-6)
            assert(soldier.alarm==(u==alert and 90-step or 0))
            count=count+1
        end
    end
end
B.complete(shared)
assert(count==1000 and shared.time==step and shared.stats.rows[1].seconds==step)
for _,site in ipairs(shared.works) do assert(site.elapsed==step) end

local p={initiative=0.1,caution=0.7,alarm=0,strain=0.1,cover=0.2}
local low=G.request(p,0.8,0,0,0)
p.initiative=0.95
local high=G.request(p,0.8,0,0,0)
assert(high<low and G.request(p,0.8,1,1,0)<high)
p.alarm=90
assert(G.request(p,0.8,1,1,0)<high and p.stress==1)
-- A single personal request and an entire fast group have different weight.
local orders={}
for _,team in ipairs(g.teams) do
    for _,u in ipairs(team.units) do orders[u]={action="observe"} end
end
local group=g.teams[1].units[11]
group.people[1].alarm=120
G.negotiate(g,orders)
assert(g.seconds==60)
orders[group]={fire=g.teams[2].units[12]}
G.negotiate(g,orders)
assert(g.seconds<=10 and g.teams[1].request<g.teams[2].request)
orders[group]={action="observe"}
g.flights={{launch=g.time+1,arrival=g.time+60}}
G.negotiate(g,orders)
assert(g.seconds==1 and g.reasonForStep=="launch")

-- Duration splitting must not multiply upkeep.
local a,b=S.team(1,T.random(1)),S.team(1,T.random(1))
a.total,b.total=413,413
S.upkeep(a,60)
for _=1,60 do S.upkeep(b,1) end
assert(a.cash==b.cash and a.accrued==b.accrued)

-- An old report retains a position, cannot authorize fire, and expires.
local test=B.new(8)
local team=test.teams[1]
local enemy=test.teams[2].units[7]
local scout=team.units[12]
enemy.x,enemy.y=scout.x+T.units(200),scout.y
enemy.spotted,enemy.hidden=true,false
H.update(test)
assert(C.target(test,scout)==enemy)
local last=team.hq.intel[enemy.id].x
enemy.spotted=false
enemy.x=enemy.x+T.units(10)
test.time=30
H.update(test)
assert(team.hq.intel[enemy.id].x==last and not C.target(test,scout))
test.time=1800
H.update(test)
assert(not team.hq.intel[enemy.id])
assert(not H.crossing(team,scout))

local river=B.new(42)
local bridge=river.map.bridges[1]
local blue=river.teams[2]
blue.units[12].x,blue.units[12].y=bridge.x,bridge.y
river.shots={{tx=bridge.x,ty=bridge.y}}
H.update(river)
assert(blue.hq.hot and blue.hq.crossings[1].traffic>0 and H.crossing(blue,blue.units[12])==1)

-- The survey is reproducible and estimates expire independently of sightings.
local briefing=B.new(42)
local repeatMap=B.new(42)
for side,army in ipairs(briefing.teams) do
    local area=army.hq.survey
    assert(area.w*area.h==T.width*T.height/8 and #area.reports>0)
    assert(area.x>=0 and area.x+area.w<=T.width and area.y>=0 and area.y+area.h<=T.height)
    for i,r in ipairs(area.reports) do
        assert(r.x>=area.x and r.x<=area.x+area.w and r.y>=area.y and r.y<=area.y+area.h)
        assert(r.confidence>=0.4 and r.confidence<=0.95 and r.radius>0)
        local copy=repeatMap.teams[side].hq.survey.reports[i]
        assert(copy.x==r.x and copy.y==r.y and copy.confidence==r.confidence)
    end
end
H.update(briefing)
local army=briefing.teams[1]
local lead=H.goal(army,army.units[10])
assert(lead and not next(army.hq.intel) and not C.target(briefing,army.units[10]))
assert(not require("aircraft").plan(briefing,army) and not army.aircraft.route)
briefing.time=3600
H.update(briefing)
assert(lead.score<lead.confidence)
briefing.time=48*3600
H.update(briefing)
assert(not army.hq.survey and not H.goal(army,army.units[10]))
