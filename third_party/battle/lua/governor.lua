-- Everyone advances on one clock. An individual asks for time until their
-- next decision. Voting never changes the amount of time a person receives.
local T=require "terrain"
local P=require "soldiers"
local S=require "supply"
local Air=require "aircraft"
local G={maximum=60,idleMaximum=600}
local min,max,floor,ceil=math.min,math.max,math.floor,math.ceil

function G.new()
    return {count=0,elapsed=0,sum=0,peak=0,heat=0,min=G.idleMaximum,max=0,rows={}}
end

-- Initiative, caution and fatigue differ even between occupants of one truck.
-- Scarce supplies and cover make a soldier less eager to commit to an action.
function G.request(p,urgency,supply,ammo,loss,waiting)
    local stress=min(1,p.alarm/90*(1+loss))
    p.stress=stress
    if urgency==0 and stress==0 then return waiting and G.idleMaximum or G.maximum end
    local response=0.56+0.20*p.initiative+0.11*supply+0.09*ammo
        +0.18*stress-0.09*p.caution-0.08*p.strain-0.10*(p.cover or 0)
    local pressure=max(urgency,0.65*stress)
    return max(1,min(G.maximum,ceil(60*(1-pressure*response)^2)))
end

local function urgency(u,o)
    if o.fire or o.action=="evade" or o.action=="radio" then return 1 end
    if o.action=="approach" or u.contact then return 0.9 end
    if o.x and u.vehicle and u.vehicle.gap<1500 and T.dist(u.x,u.y,o.x,o.y)>T.units(5) then
        return min(1,(1500-u.vehicle.gap)/1150)
    end
    if o.x and not u.vehicle and (u.near or math.huge)<850 then return 0.72 end
    if o.x and u.deck then return 0.15 end
    return 0
end

-- Take the shortest request backed by a quorum. Neither the smallest bid
-- nor the team averages set the clock. Heat also caps the time to reassess.
function G.choose(histogram,total,temperature)
    if temperature==0 and total>0 and histogram[G.idleMaximum]==total then
        return G.idleMaximum,"idle"
    end
    local quorum=max(2,min(12,ceil(total*0.04)))
    local seconds=G.maximum
    for i=1,G.maximum do
        quorum=quorum-(histogram[i] or 0)
        if quorum<=0 then seconds=i; break end
    end
    local cap=max(1,ceil(G.maximum*(1-temperature/100)^2))
    if cap<seconds then return cap,"temperature" end
    return seconds,seconds==G.maximum and "march" or "votes"
end

-- The longer interval requires everyone to be stationary. Check orders
-- first so a normal march never needs speculative individual planning.
local function waiting(g,orders)
    if g.stats.heat>=0.5 then return false end
    for _,team in ipairs(g.teams) do
        if team.broke or team.displaced or team.aircraft.route then return false end
        for _,u in ipairs(team.units) do
            local o=orders[u]
            if o and (o.x or o.fire or u.contact or u.inRange or o.action=="radio") then return false end
        end
    end
    for _,f in ipairs(g.flights) do
        if f.launch<=g.time then return false end
    end
    for _,c in ipairs(g.cells) do if c.contested then return false end end
    for u,o in pairs(orders) do
        if not P.canWait(g.map,u,o,G.idleMaximum) then return false end
    end
    return true
end

function G.negotiate(g,orders)
    local histogram,total,urgent={},0,0
    local idle=waiting(g,orders)
    local due,reason=G.idleMaximum,"idle"
    local function deadline(left,why)
        if left>0 and left<due then due,reason=left,why end
    end
    for _,team in ipairs(g.teams) do
        Air.deadlines(g,team.aircraft,deadline)
        local sum,n=0,0
        if idle then deadline(S.untilEmpty(team),"budget") end
        local supply=team.displaced and 0 or min(1,team.cash/300000)
        for _,u in ipairs(team.units) do
            local o=orders[u]
            if o then
                local pressure=urgency(u,o)
                local ammo=min(1,u.ammo/5)
                local loss=1-u.n/u.capacity
                -- Unpressured soldiers without alarms always bid the same
                -- duration. Count those votes together, keeping inspector
                -- values current even immediately after contact ends.
                local normal=idle and G.idleMaximum or G.maximum
                local group,calm=0,0
                for _,p in ipairs(u.people) do
                    if p.alive then
                        if pressure==0 and p.alarm==0 then
                            p.request,p.stress=normal,0
                            calm=calm+1
                        else
                            local bid=G.request(p,pressure,supply,ammo,loss,idle)
                            p.request=bid
                            histogram[bid]=(histogram[bid] or 0)+1
                            if bid<=10 then urgent=urgent+1 end
                            group=group+bid
                        end
                    end
                end
                if calm>0 then
                    histogram[normal]=(histogram[normal] or 0)+calm
                    group=group+normal*calm
                end
                u.request=group/u.n
                sum,n=sum+group,n+u.n
                if u.site and not u.site.complete then deadline(u.site.duration-u.site.elapsed,"build") end
                if u.disabled then deadline(u.disabled-g.time,"disabled") end
                if u.inRange then deadline(u.ready-g.time,"reload") end
                if idle and o.untilTime then deadline(o.untilTime-g.time,"departure") end
                if idle and u.vehicle then
                    deadline((u.vehicle.driver.stunnedUntil or 0)-g.time,"driver")
                end
            end
        end
        team.request=n>0 and sum/n or G.maximum
        total=total+n
    end
    for _,f in ipairs(g.flights) do
        deadline(f.launch-g.time,"launch")
        local left=f.arrival-g.time
        deadline(left,"arrival")
        if f.expires then
            deadline(f.expires-g.time,"endurance")
            if g.time>=f.launch then
                local metres=left*f.speed
                deadline(metres<=600 and 2 or metres<=3000 and 8 or 30,"guidance")
            end
        end
    end
    g.voters,g.urgent=total,urgent
    g.temperature=min(100,floor(g.stats.heat+min(55,(urgent>1 and urgent or 0)*0.65)+0.5))
    g.seconds,g.reasonForStep=G.choose(histogram,total,g.temperature)
    if due<g.seconds then g.seconds,g.reasonForStep=due,reason end
    assert(T.integer(g.seconds,1,idle and G.idleMaximum or G.maximum),"invalid negotiated duration")
end

function G.record(g)
    local s=g.stats
    s.count=s.count+1
    s.elapsed=s.elapsed+g.seconds
    s.sum=s.sum+g.temperature
    s.peak=max(s.peak,g.temperature)
    s.min,s.max=min(s.min,g.seconds),max(s.max,g.seconds)
    -- Cool by simulated time, independent of the number of short decisions.
    s.heat=min(100,s.heat*math.exp(-g.seconds/60)+16*(#g.shots+#g.impacts))
    s.rows[s.count]={time=g.time,seconds=g.seconds,temperature=g.temperature,
        red=g.teams[1].request,blue=g.teams[2].request,reason=g.reasonForStep,
        voters=g.voters,urgent=g.urgent}
end
return G
