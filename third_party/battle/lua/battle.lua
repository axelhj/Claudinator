local T=require "terrain"
local S=require "supply"
local P=require "soldiers"
local C=require "combat"
local Z=require "territory"
local G=require "governor"
local A=require "contacts"
local H=require "command"
local D=require "drones"
local Air=require "aircraft"
local B={seconds=G.maximum,roles=C.roles,centers=Z.centers,radius=Z.radius}
local abs,min,max=math.abs,math.min,math.max
local function clamp(x,lo,hi) return max(lo,min(hi,x)) end
local roster={
    "aa","tube","plane","tube","aa",
    "drone","foot","tube","foot","drone",
    "foot","armor","foot","armor","foot",
    "foot","foot","armor","foot","foot",
    "ops","foot","foot","foot","ops"
}

function B.report(g,text,side)
    -- Refresh repeated events without letting one patrol fill the log.
    for i,entry in ipairs(g.log) do
        if entry.text==text and entry.side==side then table.remove(g.log,i); break end
    end
    table.insert(g.log,1,{turn=g.turn,text=text,side=side})
    if #g.log>6 then table.remove(g.log) end
end

function B.total(team)
    local total=0
    for _,u in ipairs(team.units) do total=total+u.n end
    return total
end

function B.validate(g)
    assert(T.integer(g.turn,0,1000000) and T.integer(g.damage,0,1e9),"invalid ledger")
    assert(T.integer(g.seconds,1,g.temperature==0 and G.idleMaximum or G.maximum)
        and g.stats.count==g.turn-(g.active and 1 or 0)
        and g.time==g.stats.elapsed and T.integer(g.temperature,0,100),"invalid clock")
    assert(#g.teams==2 and #g.cells>0,"invalid sector")
    for role,counts in pairs(g.fire) do
        assert(B.roles[role] and T.integer(counts.shots,1,1e9)
            and T.integer(counts.hits,0,counts.shots),"invalid fire totals")
    end
    for _,f in ipairs(g.flights) do D.validate(g,f) end
    for _,c in ipairs(g.cells) do
        assert(T.integer(c.owner,1,2) and T.integer(c.ticks,0,1799),"invalid ownership")
    end
    for _,w in ipairs(g.works) do
        assert(w.elapsed>=0 and w.elapsed<=w.duration and w.damage>=0 and w.damage<=w.cost)
    end
    for side,team in ipairs(g.teams) do
        S.verify(team)
        Air.validate(g,team.aircraft)
        assert(team.total==B.total(team) and #team.units==25,"invalid force")
        for i,u in ipairs(team.units) do
            assert(u.side==side and u.id==i and B.roles[u.role],"invalid group")
            assert(T.integer(u.n,0,u.capacity) and T.integer(u.ready,0,1e7),"invalid group state")
            assert(T.integer(u.ammo,0,20) and u.rifles==(u.aircraft and 0 or u.n),"invalid inventory")
            assert(u.x>=0 and u.x<=T.width and u.y>=0 and u.y<=T.height,"outside map")
            assert((u.aircraft~=nil)==(u.role=="plane") and (not u.cross or g.map.bridges[u.cross]),"invalid route")
            P.validate(g,u)
            assert(not T.water(g.map,u.x,u.y),"group in water")
        end
    end
end

-- Prefer raised ground over the foot of a hill. Keep the assigned lane
-- when there is no better unoccupied site close to it.
local function position(g,team,id)
    local column,row=math.floor((id-1)/5),(id-1)%5-2
    local x,y=48+column*37+g.rand()*19,388+row*63+g.rand()*36-18
    if team.side==1 then return T.dryX(g.map,x,y,1),y end
    x,y=802-column*39,388+row*50
    local best,bx,by=-math.huge,T.dryX(g.map,x,y,1),y
    for _=1,9 do
        local a,b=x+g.rand()*32-16,y+g.rand()*34-17
        if T.dist(a,b,B.centers[2],388)<B.radius and a==T.dryX(g.map,a,b,1) then
            local score=g.rand()
            if T.onRoad(g.map,a,b,7) then score=score-10 end
            local z=T.heightAt(g.map,a,b)
            local nearby=math.max(T.heightAt(g.map,a-12,b),T.heightAt(g.map,a+12,b),
                T.heightAt(g.map,a,b-12),T.heightAt(g.map,a,b+12))
            score=score+z/140+(z-nearby)/60
            for _,v in ipairs(team.units) do
                if T.dist(a,b,v.x,v.y)<23 then score=score-8 end
            end
            if score>best then best,bx,by=score,a,b end
        end
    end
    return bx,by
end

function B.new(seed)
    local map=T.new(seed)
    local g={seed=seed,map=map,turn=0,time=0,seconds=B.seconds,temperature=0,stats=G.new(),fire={},rand=T.random(seed),
        teams={},cells=Z.new(map),shots={},flights={},impacts={},damage=0,marks={},log={},works={},report=B.report}
    for s=1,2 do
        local team=S.team(s,g.rand)
        g.teams[s]=team
        local infantry=0
        for i,role in ipairs(roster) do
            if role=="foot" then infantry=infantry+1 end
            local size=role=="ops" and 6 or role=="foot" and (infantry<=4 and 23 or 22) or 20
            local x,y=position(g,team,i)
            local u={id=i,side=s,x=x,y=y,px=x,py=y,n=size,capacity=size,role=role,isolated=0,
                ready=0,seen=-1,action="observe",lane=y}
            team.units[i]=u
            if role=="plane" then Air.assign(team,u) end
            S.equip(team,u)
            P.deploy(g,u)
            u.ground,u.pace,u.cover=T.ground(map,x,y)
            u.hidden=role=="ops" or u.ground=="trees"
        end
        H.new(team,map)
    end
    g:report("Forces equipped")
    for _,u in ipairs(g.teams[2].units) do S.build(g,u) end
    H.survey(g)
    g:report(#g.works.." sites underway",2)
    B.validate(g)
    return g
end

local function plan(g,u,team)
    if u.aircraft then return {action=u.aircraft.state} end
    if u.flight then return {action=g.time<u.flight.launch and "prepare" or "flight"} end
    if u.disabled then return {action="disabled"} end
    if u.site and not u.site.complete then return {action="build"} end
    local dir=u.side==1 and 1 or -1
    local r=C.roles[u.role]
    if u.airframe=="wing" then
        local enemy=C.target(g,u)
        if enemy and g.time>=u.ready and S.consume(team,u,r.cost) then return {fire=enemy} end
        return D.station(team,u)
    end
    local response=D.order(g,u,team,r.cost) or A.order(g,u,team,r.cost)
    if response then return response end
    if u.role=="ops" and u.hidden and (u.side==2 or u.objective.reached) and (u.x-560)*dir<210 and g.time<78*3600 then
        local f=g.map.fences[(u.side==1 and 2 or 0)+(u.lane<388 and 1 or 2)]
        return {x=f.x+dir*60,y=f.y}
    end
    local obj=u.objective
    if u.side==1 and not u.vehicle and not obj.reached and (u.near or math.huge)>6000 then
        if T.dist(u.x,u.y,obj.x,obj.y)>T.units(150) then
            return {action="march",x=obj.x,y=obj.y}
        end
        obj.reached=true
    end
    local enemy,d=C.target(g,u)
    if u.dug and u.site.parts.shelter and u.seen>=g.time and u.ready>g.time then
        return {action="shelter"}
    end
    if enemy and g.time>=u.ready and S.consume(team,u,r.cost) then return {fire=enemy} end
    if u.support and u.support.untilTime>g.time then
        return {action="reinforce",x=u.support.x,y=u.support.y}
    end
    if u.vehicle and not enemy then
        if u.side==2 and g.time<7200 then return {action="hold",untilTime=7200} end
        return H.drive(g,team,u)
    end
    if u.deck then return {x=u.x,y=u.y} end
    if u.side==1 and u.x>315 and u.x<450 and u.role=="foot" and not u.site then
        if not u.cross and S.build(g,u) then return {action="build"} end
    end
    if d and d<r.range*0.78 then return {action="observe"} end
    if u.side==2 and u.role~="ops" and g.time<51*3600 then
        return {action=u.hidden and "hide" or "observe",untilTime=51*3600}
    end
    local departure=(u.side==1 and 36 or 75)*3600
    if u.dug and g.time<departure then return {action="hide",untilTime=departure} end
    local goal=H.goal(team,u)
    u.bridge=H.crossing(team,u)
    if goal then return {x=goal.x,y=clamp(goal.y+(u.id%5-2)*T.units(15),35,741)} end
    return {x=B.centers[3-u.side]+100*math.sin(g.time/9600+u.id),y=u.lane}
end

local function settle(g)
    for s,team in ipairs(g.teams) do
        if team.cash==0 and not team.broke then
            team.broke=g.time
            g:report(team.name.." out of funds",s)
        end
        for _,u in ipairs(team.units) do
            u.before=u.n
            if u.n>0 then
                local supplied=Z.supplied(g,team,u)
                u.isolated=supplied and 0 or u.isolated+g.seconds
                local exhausted=P.settle(g,u)
                if exhausted>0 then
                    g:report(string.format("%s %02d exhausted",team.name,u.id),s)
                elseif u.n==0 then
                    g:report(string.format("%s group %02d lost",team.name,u.id),s)
                end
            end
        end
        team.total=B.total(team)
    end
    Z.update(g)
    Z.finish(g)
end

local function act(g,team,u,order)
    local move=P.advance(g,u,order,C.roles[u.role].speed)
    if order.fire then
        u.action=u.flight and "prepare" or "fire"
        u.seen=max(u.seen,g.time+1800)
    elseif order.x then
        u.action=move=="immobile" and move or order.action or move
        if u.moving then u.dug,u.site=false,nil end
        if move=="climb" then g:report(team.name.." ops over fence",u.side) end
        if u.deck and not team.crossed then
            team.crossed=true
            g:report(team.name.." on bridge "..u.cross,u.side)
        end
    else
        u.action=order.action
    end
end

-- Plan once, then let the viewer traverse the interval without ticking rules.
function B.begin(g)
    assert(not g.result and not g.active,"turn already active or match finished")
    g.active=true
    g.turn=g.turn+1
    g.shots={}
    local orders,airTargets={},{}
    for _,team in ipairs(g.teams) do
        H.column(g,team)
        airTargets[team]=Air.plan(g,team)
        for _,u in ipairs(team.units) do
            u.px,u.py=u.x,u.y
            u.inRange=false
            if u.n>0 then orders[u]=plan(g,u,team) end
        end
    end
    G.negotiate(g,orders)
    for _,team in ipairs(g.teams) do S.upkeep(team,g.seconds) end
    -- Freeze both sides' cover and positions until all effects are recorded.
    for _,team in ipairs(g.teams) do
        if airTargets[team] then C.fire(g,team.aircraft,airTargets[team]) end
        for _,u in ipairs(team.units) do
            if orders[u] and orders[u].fire then C.fire(g,u,orders[u].fire,orders[u].observer) end
        end
    end
    for _,team in ipairs(g.teams) do
        Air.advance(g,team.aircraft)
        for _,u in ipairs(team.units) do
            if orders[u] then act(g,team,u,orders[u]) end
        end
    end
    -- Each movement decision used the same starting positions. Publish the
    -- endpoints together only after the last group has moved.
    for u,order in pairs(orders) do P.center(u,order) end
end

function B.complete(g)
    assert(g.active,"no active turn")
    g.active=false
    g.time=g.time+g.seconds
    for _,team in ipairs(g.teams) do
        for _,u in ipairs(team.units) do
            if u.disabled and g.time>=u.disabled then u.disabled=nil end
        end
    end
    C.resolve(g)
    settle(g)
    for _,team in ipairs(g.teams) do Air.settle(g,team,C.roles.aa.range) end
    C.afterLosses(g)
    S.progress(g)
    C.observe(g)
    A.observe(g)
    D.observe(g)
    H.update(g)
    G.record(g)
    B.validate(g)
end

function B.step(g)
    if g.result then return end
    if not g.active then B.begin(g) end
    B.complete(g)
end
return B
