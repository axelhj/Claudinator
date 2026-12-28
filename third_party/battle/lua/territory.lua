local T=require "terrain"
local Z={radius=75/T.km,centers={416,704},pitch=24}

function Z.new(map)
    local cells,index={home={0,0}},{}
    for j=-7,7 do
        for i=-13,12 do
            local x,y=560+(i+0.5)*Z.pitch,388+j*Z.pitch
            local home=x<560 and 1 or 2
            if T.dist(x,y,Z.centers[home],388)<=Z.radius then
                local key=32*j+i
                local c={x=x,y=y,home=home,owner=home,ticks=0,left=index[key-1],up=index[key-32]}
                c.bank=map.half==0 and 0 or x<T.river(map,y) and -1 or 1
                cells.home[home]=cells.home[home]+1
                cells[#cells+1]=c
                index[key]=c
            end
        end
    end
    cells.index=index
    return cells
end

-- Two competing groups contest a cell. Only uninterrupted occupation
-- transfers ownership. A passing scout cannot take an entire district.
function Z.contest(cell,red,blue,seconds)
    local side=red>0 and blue==0 and 1 or blue>0 and red==0 and 2 or nil
    cell.contested=red>0 and blue>0
    if side and side~=cell.owner then
        cell.ticks=cell.ticks+seconds
        cell.contested=true
        if cell.ticks>=1800 then
            cell.owner,cell.ticks,cell.contested=side,0,false
        end
    else
        cell.ticks=0
    end
end

-- Cache only the geometry, never headcount, ownership or capture time.
-- Recompute on any movement, including a change of group representative.
local function footprint(g,u)
    local list=u.footprint
    if list and list.x==u.x and list.y==u.y then return list end
    list=list or {}
    list.x,list.y=u.x,u.y
    local bank=g.map.half==0 and 0 or u.x<T.river(g.map,u.y) and -1 or 1
    local col=math.floor((u.x-560)/Z.pitch)
    local row=math.floor((u.y-388)/Z.pitch+0.5)
    local n=0
    for j=math.max(-7,row-2),math.min(7,row+2) do
        for i=math.max(-13,col-2),math.min(12,col+2) do
            local c=g.cells.index[32*j+i]
            if c and c.bank==bank and T.dist2(c.x,c.y,u.x,u.y)<60^2 then
                n=n+1
                list[n]=c
            end
        end
    end
    for i=n+1,#list do list[i]=nil end
    u.footprint=list
    return list
end

function Z.update(g)
    local home,held,present=g.cells.home,{0,0},{0,0}
    for _,c in ipairs(g.cells) do
        c.red,c.blue=0,0
    end
    for s,team in ipairs(g.teams) do
        local key=s==1 and "red" or "blue"
        for _,u in ipairs(team.units) do
            if u.n>0 and not u.aircraft and u.role~="ops" and not u.disabled then
                if T.dist(u.x,u.y,Z.centers[s],388)<=Z.radius then present[s]=present[s]+u.n end
                local cells=footprint(g,u)
                for _,c in ipairs(cells) do c[key]=c[key]+u.n end
            end
        end
    end
    for _,c in ipairs(g.cells) do
        Z.contest(c,c.red,c.blue,g.seconds)
        if c.home==c.owner then held[c.home]=held[c.home]+1 end
    end
    for s,team in ipairs(g.teams) do
        team.control=held[s]/home[s]
        if present[s]>0 then team.entered=true end
        local driven=team.entered and present[s]==0 and team.control<0.7
        if team.control<0.5 or driven then
            if not team.displaced then
                team.displaced=g.time
                g:report(team.name.." displaced",s)
            end
        elseif team.displaced and present[s]>0 and team.control>=0.6 then
            team.displaced=nil
            g:report(team.name.." resupplied",s)
        end
    end
end

-- Red stages west of its home territory. Elsewhere only friendly cells
-- provide local supplies. Isolation continues even on a full treasury.
function Z.supplied(g,team,u)
    if team.broke or team.displaced then return false end
    local i=math.floor((u.x-560)/Z.pitch)
    local j=math.floor((u.y-388)/Z.pitch+0.5)
    local c=i>=-13 and i<=12 and g.cells.index[32*j+i]
    if c then return c.owner==team.side end
    return team.side==1 and u.x<=Z.centers[1] and math.abs(u.y-388)<=Z.radius
end

function Z.finish(g)
    local a,b=g.teams[1].total,g.teams[2].total
    if a>0 and b>0 then return end
    g.result=a==b and "Draw" or a==0 and "Blue wins" or "Red wins"
    g.reason=a==b and "Mutual elimination" or "Elimination"
    g:report(g.result)
end

return Z
