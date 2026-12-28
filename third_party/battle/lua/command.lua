-- Headquarters holds dated reports, never a reference to a hidden opponent.
local T=require "terrain"
local Z=require "territory"
local H={}
local min,max=math.min,math.max
local function cell(x,y)
    return math.floor(x/24)+64*math.floor(y/24)
end

function H.new(team,map)
    local x=team.side==1 and 300 or 812
    local h={x=T.dryX(map,x,388,2),y=388,intel={},events={},crossings={}}
    team.hq=h
    local rx=team.side==1 and 350 or 690
    h.rally={x=T.dryX(map,rx,T.road(map.roads[2],rx),5)}
    h.rally.y=T.road(map.roads[2],h.rally.x)
    for i,b in ipairs(map.bridges) do
        h.crossings[i]={x=b.x,y=b.y,traffic=0}
    end
    for _,u in ipairs(team.units) do
        local goal=team.side==1 and T.dryX(map,370,u.lane,1) or u.x
        u.objective={x=goal,y=u.lane,distance=T.dist(u.x,u.y,goal,u.lane)*T.km}
    end
end

-- A half-width, quarter-height survey, independently sampled around
-- an enemy position. Keep estimates separate from confirmed fire reports.
function H.survey(g)
    for side,team in ipairs(g.teams) do
        local rand=T.random((g.seed+side*7919)%2147483646+1)
        local enemy=g.teams[3-side]
        local anchor=enemy.units[1+math.floor(rand()*#enemy.units)]
        local w,h=T.width/2,T.height/4
        local x=max(0,min(T.width-w,anchor.x-rand()*w))
        local y=max(0,min(T.height-h,anchor.y-rand()*h))
        local area={x=x,y=y,w=w,h=h,reports={}}
        team.hq.survey=area
        local function estimate(v,kind)
            if v.x<x or v.x>x+w or v.y<y or v.y>y+h then return end
            local confidence=0.4+rand()*0.55
            local radius=T.units(15000*(1-confidence))
            local d,a=radius*math.sqrt(rand()),rand()*2*math.pi
            local life=(kind=="Group" and 12 or 48)*3600
            area.reports[#area.reports+1]={
                x=max(x,min(x+w,v.x+d*math.cos(a))),y=max(y,min(y+h,v.y+d*math.sin(a))),
                kind=kind,confidence=confidence,radius=radius,life=life}
        end
        estimate(enemy.hq,"HQ")
        for _,v in ipairs(enemy.units) do
            estimate(v,v.site and "Post" or v.aircraft and "Base" or "Group")
        end
    end
end

local function ageSurvey(h,time)
    local area=h.survey
    if not area then return end
    h.lead=nil
    for i=#area.reports,1,-1 do
        local r=area.reports[i]
        r.score=r.confidence*(1-time/r.life)
        if r.score<=0 then table.remove(area.reports,i)
        elseif not h.lead or h.lead.score<r.score then h.lead=r end
    end
    if not h.lead then h.survey=nil end
end

local function record(h,x,y,weight)
    local id=cell(x,y)
    local event=h.events[id] or {x=x,y=y,heat=0}
    event.heat=event.heat+weight
    h.events[id]=event
    for _,b in ipairs(h.crossings) do
        if T.dist(b.x,b.y,x,y)<T.units(5000) then b.traffic=b.traffic+weight end
    end
end

-- Reports and concentrations are updated only after both forces settle.
function H.update(g)
    local decay=math.exp(-g.seconds/900)
    for side,team in ipairs(g.teams) do
        local h=team.hq
        ageSurvey(h,g.time)
        -- Keep roster order for equal-distance targeting decisions.
        h.fresh,h.reportTime={},g.time
        for _,b in ipairs(h.crossings) do b.traffic=b.traffic*decay end
        for id,e in pairs(h.events) do
            e.heat=e.heat*decay
            if e.heat<0.05 then h.events[id]=nil end
        end
        for _,enemy in ipairs(g.teams[3-side].units) do
            local report=h.intel[enemy.id]
            if enemy.n>0 and (enemy.spotted or (enemy.reportedUntil or -1)>=g.time) then
                if not report then record(h,enemy.x,enemy.y,1) end
                h.fresh[#h.fresh+1]=enemy.id
                h.intel[enemy.id]={x=enemy.x,y=enemy.y,time=g.time,air=enemy.air,source=enemy.source}
            elseif report and (g.time-report.time>=1800 or enemy.n==0) then
                h.intel[enemy.id]=nil
            end
        end
        for _,shot in ipairs(g.shots) do record(h,shot.tx,shot.ty,3) end
        for _,impact in ipairs(g.impacts) do record(h,impact.tx,impact.ty,3) end
        h.hot=nil
        for id,e in pairs(h.events) do
            if not h.hot or e.heat>h.hot.heat or (e.heat==h.hot.heat and id<h.hot.id) then
                e.id=id
                h.hot=e
            end
        end
    end
end

function H.goal(team,u)
    local h=team.hq
    local goal,nearest=nil,math.huge
    for i=1,25 do
        local v=h.intel[i]
        if v and not v.air then
            local distance=T.dist(u.x,u.y,v.x,v.y)
            if distance<nearest then goal,nearest=v,distance end
        end
    end
    if goal then return goal end
    if h.hot and h.hot.heat>=1 then return h.hot end
    return h.lead
end

-- Select a bridge by detour and recent activity. Drivers avoid congestion,
-- while mobile defenders reinforce the threatened crossing.
function H.crossing(team,u)
    local best,chosen=math.huge,nil
    for i,b in ipairs(team.hq.crossings) do
        local weight=team.side==1 and 1 or -1
        local score=T.dist(u.x,u.y,b.x,b.y)+math.abs(b.y-u.lane)
            +weight*min(120,b.traffic*12)
        if score<best then best,chosen=score,i end
    end
    return chosen
end

-- Issue the column a shared destination once per settled turn. A lone
-- surviving truck accompanies a friendly ground group instead of ranging ahead.
function H.column(g,team)
    local h=team.hq
    local active,assembled=0,0
    local lead
    for _,v in ipairs(team.units) do
        if v.vehicle and v.n>0 and v.vehicle.driver.alive and not v.disabled then
            active=active+1
            if T.dist(v.x,v.y,h.rally.x,h.rally.y)<T.units(1300) then assembled=assembled+1 end
            if not lead then lead=v end
        end
    end
    if not lead then return end
    if not h.formed and assembled>=2 then
        h.formed=true
        g:report(team.name.." column assembled",team.side)
    end
    if active==1 then
        local closest,escort=math.huge,nil
        for _,v in ipairs(team.units) do
            if v.n>0 and v.role=="foot" and not v.disabled then
                local d=T.dist(lead.x,lead.y,v.x,v.y)
                if d<closest then closest,escort=d,v end
            end
        end
        h.column=escort and {x=escort.x,y=escort.y,action="escort"} or nil
    elseif not h.formed then
        h.column={x=h.rally.x,y=h.rally.y,action="rally"}
    else
        local objective=H.goal(team,lead)
        if objective then
            h.column={x=objective.x,y=objective.y,action="reinforce"}
        elseif team.side==2 and g.time<51*3600 then
            local bridge=g.map.bridges[H.crossing(team,lead)]
            if bridge and T.dist(bridge.x,bridge.y,Z.centers[2],388)<Z.radius then
                h.column={x=bridge.x+T.units(400),y=bridge.y,action="guard"}
            else h.column={x=610,y=T.road(g.map.roads[2],610),action="guard"} end
        else
            local x=team.side==1 and 680 or 420
            h.column={x=x,y=T.road(g.map.roads[2],x),action="advance"}
        end
    end
end

function H.drive(g,team,u)
    local goal=team.hq.column
    if not goal then return {action="hold"} end
    local d=T.dist(u.x,u.y,goal.x,goal.y)
    local close=false
    for _,v in ipairs(team.units) do
        if v~=u and v.n>0 and not v.air and not v.disabled and (v.role=="foot" or v.vehicle) then
            local separation=T.dist(u.x,u.y,v.x,v.y)
            if separation<T.units(1800) then close=true end
            if team.hq.formed and goal.action~="escort" and v.vehicle and v.vehicle.driver.alive
                and separation>T.units(1200) and T.dist(v.x,v.y,goal.x,goal.y)>d+T.units(800) then
                return {action="wait"}
            end
        end
    end
    if d<T.units(300) or (goal.action=="escort" and close) then return {action="hold"} end
    u.bridge=H.crossing(team,u)
    return {action=goal.action,x=goal.x,y=goal.y}
end
return H
