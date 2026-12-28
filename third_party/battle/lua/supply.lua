local T=require "terrain"
local S={budget=1000000}
-- All prices and capacities are game values. A round is one group action.
local equipment={
    foot={name="Infantry",price=0,capacity=9},
    armor={name="Troop truck",price=20000,capacity=8},
    plane={name="Airbase",price=0,capacity=0},
    tube={name="Mortar",price=6000,capacity=6},
    aa={name="Air defense",price=7500,capacity=8},
    drone={name="Drone crew",price=5000,capacity=1},
    ops={name="Special ops",price=2000,capacity=6}
}
S.equipment=equipment
local works={ditch=12000,wall=8000,bags=3000,plate=4000,shelter=7000}
S.parts={"ditch","wall","bags","plate","shelter"}

function S.team(s,rand)
    local dronePrice=(s==1 and 3500 or 2800)+math.floor(rand()*1000)
    return {name=s==1 and "Red" or "Blue",side=s,cash=S.budget,spent=0,units={},total=500,
        ledger={kit=0,works=0,supply=0,operations=0,fuel=0,payload=0},control=1,
        allocation=s==1 and 68000 or 408000,dronePrice=dronePrice,
        dronePower=4+math.floor(rand()*4),droneStock=math.floor((s==1 and 18000 or 24000)/dronePrice)}
end

function S.pay(team,amount,category)
    assert(T.integer(amount,0,S.budget) and team.ledger[category],"invalid purchase")
    if team.cash<amount or team.displaced or team.broke then return false end
    team.cash=team.cash-amount
    team.spent=team.spent+amount
    team.ledger[category]=team.ledger[category]+amount
    return true
end

-- Rates are cents per 600 simulated seconds. Keep fractional dollars
-- across turns so subdividing an interval adds no rounding surcharge.
local function rate(team)
    return team.side==1 and 36500+team.total*58 or 6500+team.total*40
end

function S.untilEmpty(team)
    return math.max(1,math.ceil((team.cash*60000-(team.accrued or 0))/rate(team)))
end

function S.upkeep(team,seconds)
    local accrued=(team.accrued or 0)+rate(team)*seconds
    team.accrued=accrued%60000
    S.pay(team,math.min(team.cash,math.floor(accrued/60000)),"operations")
end

function S.equip(team,u)
    local spec=equipment[u.role]
    u.rifles=u.aircraft and 0 or u.n
    u.ammo=u.role=="drone" and team.droneStock or spec.capacity
    -- Blue owns some of its kit before the mobilization budget opens.
    local kit=spec.price+u.rifles*(u.side==1 and 535 or 180)
    if u.role=="drone" then
        u.airframe=u.id==6 and "quad" or "wing"
        kit=kit+u.ammo*team.dronePrice
    end
    assert(S.pay(team,kit,"kit"))
end

function S.consume(team,u,cost)
    if u.aircraft then return false end
    local count=equipment[u.role].capacity
    local refill=u.role=="drone" and team.dronePrice or cost*count
    if u.ammo==0 then
        if u.isolated>0 then return false end
        -- Hold back operating funds before buying another costly sortie.
        if u.role=="drone" and team.cash-refill<85000 then return false end
        if not S.pay(team,refill,"supply") then return false end
        u.ammo=count
    end
    u.ammo=u.ammo-1
    return true
end

function S.build(g,u)
    local team=g.teams[u.side]
    if u.role~="foot" or u.site or u.n==0 or u.deck or u.cross then return false end
    if T.onRoad(g.map,u.x,u.y,7) or T.water(g.map,u.x,u.y) then return false end
    for _,other in ipairs(g.works) do
        if T.dist(u.x,u.y,other.x,other.y)<9 then return false end
    end
    local parts={ditch=true,wall=true,bags=true,plate=u.id%2==0,shelter=u.id%3~=0}
    local cost=0
    for _,part in ipairs(S.parts) do if parts[part] then cost=cost+works[part] end end
    if cost>team.allocation or not S.pay(team,cost,"works") then return false end
    team.allocation=team.allocation-cost
    local w={x=u.x,y=u.y,side=u.side,parts=parts,cost=cost,elapsed=0,
        duration=5400+600*(u.id%4),length=20,width=2,crew=u.id,damage=0}
    g.works[#g.works+1]=w
    u.site=w
    u.action="build"
    return true
end

function S.progress(g)
    for _,w in ipairs(g.works) do
        local u=g.teams[w.side].units[w.crew]
        if not w.complete and u.n>0 and u.site==w then
            w.elapsed=math.min(w.duration,w.elapsed+g.seconds)
            if w.elapsed==w.duration then
                w.complete=true
                u.dug=true
                if not g.firstWork then
                    g:report("First works ready",w.side)
                    g.firstWork=g.turn
                end
            end
        end
    end
end

function S.protection(u)
    if not u.dug then return 0 end
    local p=u.site.parts
    return (p.ditch and 0.13 or 0)+(p.wall and 0.15 or 0)+(p.bags and 0.06 or 0)
        +(p.plate and 0.06 or 0)+(u.sheltered and p.shelter and 0.22 or 0)
end

function S.impact(g,w,strong)
    if not w or not w.complete then return end
    local u=g.teams[w.side].units[w.crew]
    local hits=strong and 3 or 1
    for _,part in ipairs({"wall","shelter","bags","plate","ditch"}) do
        if hits>0 and w.parts[part] then
            w.parts[part]=false
            w.damage=w.damage+works[part]
            g.damage=g.damage+works[part]
            if part=="shelter" and u.site==w and u.sheltered then
                u.disabled=g.time+1800
                u.sheltered=false
                g:report("Shelter disabled",u.side)
            end
            hits=hits-1
        end
    end
    if w.damage==w.cost and u.site==w then u.dug=false end
end

function S.verify(team)
    local total=0
    for _,value in pairs(team.ledger) do
        assert(T.integer(value,0,S.budget),"invalid ledger entry")
        total=total+value
    end
    assert(team.cash+total==S.budget and total==team.spent and team.cash>=0,"unbalanced ledger")
    assert(team.allocation>=0 and team.control>=0 and team.control<=1)
end

return S
