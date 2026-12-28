-- Keep compiled paths across the seed sweep on LuaJIT.
if jit and jit.opt then jit.opt.start("maxtrace=4000","maxmcode=8192") end
local B=require "battle"
local T=require "terrain"
local P=require "soldiers"
local M=require "motion"
local seen={}
-- Displacement alone must never end a battle.
local occupied=B.new(45)
for _,c in ipairs(occupied.cells) do c.owner=2 end
while not occupied.result and occupied.time<5400 do B.step(occupied) end
assert(not occupied.result and occupied.teams[1].displaced and occupied.teams[1].total>0)
-- Each batch covers both winners. The first also covers every rare event.
local seeds={
    13,26,27,
    1,2,31,
    7,32,51,
    40,45,46,
}
local seedsPerBatch=3
local batch=tonumber(os.getenv("BATTLE_TEST_BATCH") or "0")
assert(T.integer(batch,0,#seeds/seedsPerBatch),"invalid match batch")
local first,last=1,#seeds
if batch>0 then
    last=batch*seedsPerBatch
    first=last-seedsPerBatch+1
end
for i=first,last do
    local seed=seeds[i]
    local g=B.new(seed)
    local prev={500,500}
    local lastDamage,lastTime=0,0
    while not g.result do
        assert(g.time<2000000,"match stalled on seed "..seed)
        B.step(g)
        assert(g.damage>=lastDamage and g.time-lastTime==g.seconds and T.integer(g.seconds,1,600))
        if g.seconds>60 then assert(g.temperature==0 and #g.shots==0) end
        lastDamage,lastTime=g.damage,g.time
        for s,team in ipairs(g.teams) do
            assert(team.cash+team.spent==1000000)
            local a=team.aircraft
            if a.route then
                assert(g.seconds<=60 and a.state~="hold")
                local source=a.route.fix.source
                assert(source=="infantry" or source=="drone")
                seen[source.."Flight"]=true
            end
            if a.lost then seen.shotDown=true end
            if team.broke then seen.bank=true end
            local n=B.total(team)
            assert(n<=prev[s])
            prev[s]=n
            for _,u in ipairs(team.units) do
                seen[u.action]=true
                if u.n>0 and not u.air then
                    for _,p in ipairs(u.people) do
                        if p.alive then
                            local metres=T.metres*T.dist(p.px,p.py,p.x,p.y)
                            if g.seconds>60 then assert(metres==0,"motion during an idle turn") end
                            if p.role~="armor" then assert(metres<=P.walkLimit*g.seconds+1e-6) end
                            assert(not T.water(g.map,M.position(p,0.5)),
                                "soldier in water on seed "..seed)
                        end
                    end
                    for i=1,3 do
                        local t=i/4
                        assert(not T.water(g.map,M.position(u,t)),
                            "wet crossing on seed "..seed)
                    end
                end
            end
        end
        if #g.impacts>0 then seen.drone=true end
        for _,shot in ipairs(g.shots) do seen[shot.role]=true end
    end
    seen.damage=seen.damage or g.damage>0
    assert(prev[1]==0 or prev[2]==0)
    seen[g.reason]=true
    if prev[1]+prev[2]==0 then assert(g.result=="Draw") end
    seen[g.result]=true
end
assert(seen["Elimination"] and not seen["Surrender"] and not seen["Territory lost"])
assert(seen.damage and seen.bank and seen["Red wins"] and seen["Blue wins"])
if batch==0 or batch==1 then
    for role in pairs(B.roles) do assert(seen[role],role) end
    for _,event in ipairs({"infantryFlight","droneFlight","shotDown","shelter","disabled"}) do
        assert(seen[event],"missing event: "..event)
    end
end

if batch~=0 and batch~=4 then return end

-- Sample the actual playback paths through an entire river match. Check
-- continuity at every boundary and the speed limit between solver ticks.
local g=B.new(42)
local previous,spare
B.begin(g)
while not g.result do
    local shown=M.snapshot(g,spare)
    B.complete(g)
    if not g.result then B.begin(g) end
    M.connect(shown,previous,g.active and g or nil)
    for side,team in ipairs(shown.teams) do
        for i,u in ipairs(team.units) do
            for j,p in ipairs(u.people) do
                if p.alive and not p.air then
                    local x,y=M.position(p,0)
                    if previous then
                        local last=previous.teams[side].units[i].people[j]
                        assert(x==last.x and y==last.y,"jump between turns")
                    end
                    for k=1,10 do
                        local nx,ny=M.position(p,k/10)
                        assert(not T.water(shown.map,nx,ny),"path entered water")
                        local speed=T.dist(x,y,nx,ny)*T.metres*10/shown.seconds
                        assert(u.role=="armor" or speed<=P.walkLimit+1e-8,"spline exceeded walking speed")
                        x,y=nx,ny
                    end
                end
            end
        end
    end
    previous,spare=shown,previous
end
