-- Keep one planned turn ahead of playback. Freeze mutable state for the
-- viewer, sharing static geography and preserving references within a turn.
local T=require "terrain"
local P=require "soldiers"
local V=require "vehicles"
local M={}

-- Copy only the soldier fields used by interpolation, markers and inspection.
-- Shared truck paths are immutable once V.advance has published them.
local function roster(u,people,copies)
    people=people or {}
    copies[u.people]=people
    if u.path then copies[u.path]=u.path end
    for i,p in ipairs(u.people) do
        local dest=people[i]
        if not dest then
            dest={id=p.id,side=p.side,role=p.role,initiative=p.initiative,reserve=p.reserve}
            people[i]=dest
        end
        copies[p]=dest
        dest.alive,dest.cause,dest.state=p.alive,p.cause,p.state
        dest.x,dest.y,dest.px,dest.py=p.x,p.y,p.px,p.py
        dest.heading,dest.previousHeading=p.heading,p.previousHeading
        dest.speed,dest.moving,dest.ground=p.speed,p.moving,p.ground
        dest.strain,dest.stress,dest.request=p.strain,p.stress,p.request
        dest.path,dest.disabled,dest.stunnedUntil=p.path,p.disabled,p.stunnedUntil
        dest.ax,dest.ay,dest.bx,dest.by=nil,nil,nil,nil
    end
end

-- Pass an older frame from the same battle to recycle its large arrays.
-- Never overwrite the immediately preceding frame used by connect().
function M.snapshot(g,reuse)
    local copies={[g.map]=g.map}
    -- Append-only history is read only up to the snapshot's frozen count.
    if g.stats then copies[g.stats.rows]=g.stats.rows end
    for side,team in ipairs(g.teams) do
        for i,u in ipairs(team.units) do
            roster(u,reuse and reuse.teams[side].units[i].people,copies)
        end
    end
    if reuse then
        -- Cell geometry and neighbour links are fixed for the whole map.
        copies[g.cells]=reuse.cells
        for i,c in ipairs(g.cells) do
            local dest=reuse.cells[i]
            dest.owner,dest.ticks,dest.contested=c.owner,c.ticks,c.contested
            dest.red,dest.blue=c.red,c.blue
        end
    end
    -- Preserve aliases between vehicles, crews, sites, shots and aircraft.
    local function copy(value)
        if type(value)~="table" then return value end
        if copies[value] then return copies[value] end
        local result={}
        copies[value]=result
        for k,v in pairs(value) do
            if k~="footprint" then result[k]=copy(v) end
        end
        return result
    end
    return copy(g)
end

-- Keep the original legal segment near barriers. The margin covers both
-- Bezier handles, the swept segment and the slope of the river.
local function clear(map,x,y,length)
    if map.half>0 and math.abs(x-T.river(map,y))<=map.half+length*4 then return false end
    for _,f in ipairs(map.fences) do
        if math.abs(x-f.x)<=length*2 and math.abs(y-f.y)<=f.h+length*2 then return false end
    end
    return true
end

local function tangent(ax,ay,bx,by)
    if ax*bx+ay*by<=0 then return 0,0 end
    local a,b=T.dist(0,0,ax,ay),T.dist(0,0,bx,by)
    local scale=math.min(a,b)*0.5
    return (ax/a+bx/b)*scale,(ay/a+by/b)*scale
end

function M.curve(map,p,prev,nextPoint,limit,priorRatio,nextRatio)
    local x,y=p.px,p.py
    local dx,dy=p.x-x,p.y-y
    local length=T.dist(0,0,dx,dy)
    if length==0 or not clear(map,x,y,length) then return end
    local a,b=dx,dy
    local c,d=0,0
    if prev then
        local ratio=priorRatio or 1
        a,b=tangent((x-prev.px)*ratio,(y-prev.py)*ratio,dx,dy)
    end
    if nextPoint and nextPoint.alive~=false and nextPoint.n~=0 then
        local ratio=nextRatio or 1
        c,d=tangent(dx,dy,(nextPoint.x-p.x)*ratio,(nextPoint.y-p.y)*ratio)
    end
    -- The derivative is a quadratic Bezier. Bound all three velocity
    -- controls by blending the end tangents toward constant velocity.
    local peak=math.max(T.dist(0,0,a,b),T.dist(0,0,c,d),T.dist(0,0,3*dx-a-c,3*dy-b-d))
    local blend=1
    if peak>limit then blend=math.max(0,(limit-length)/(peak-length)) end
    p.ax,p.ay=(a-dx)*blend,(b-dy)*blend
    p.bx,p.by=(dx-c)*blend,(dy-d)*blend
end

-- A counter can change its representative as the group spreads.
-- Keep it continuous in open terrain and on its leader at a crossing.
local function origin(map,u,prev)
    if not u.path and prev and not u.cross and not prev.cross
        and clear(map,prev.x,prev.y,T.dist(prev.x,prev.y,u.x,u.y)) then
        return prev.x,prev.y
    end
    return u.px,u.py
end

-- A fully consumed interval only supplies the incoming tangents of the
-- next one. Read the previous origin before reusing the history in place.
function M.history(g,previous,history)
    history=history or {teams={{units={}},{units={}}}}
    history.seconds=g.seconds
    for side,team in ipairs(g.teams) do
        local units=history.teams[side].units
        for i,u in ipairs(team.units) do
            local prev=previous and previous.teams[side].units[i]
            local h=units[i] or {people={}}
            h.px,h.py=origin(g.map,u,prev)
            h.x,h.y,h.cross=u.x,u.y,u.cross
            for j,p in ipairs(u.people) do
                local point=h.people[j] or {}
                point.px,point.py=p.px,p.py
                h.people[j]=point
            end
            units[i]=h
        end
    end
    return history
end

function M.connect(g,previous,following)
    -- Express adjacent velocities in units of this negotiated interval.
    local before=previous and g.seconds/previous.seconds
    local after=following and g.seconds/following.seconds
    for side,team in ipairs(g.teams) do
        for i,u in ipairs(team.units) do
            local prev=previous and previous.teams[side].units[i]
            local nextUnit=following and following.teams[side].units[i]
            u.px,u.py=origin(g.map,u,prev)
            if u.n>0 and not u.path then M.curve(g.map,u,prev,nextUnit,math.huge,before,after) end
            for j,p in ipairs(u.people) do
                if p.alive and p.moving and not p.path then
                    local limit=T.units(P.walkLimit*g.seconds)
                    M.curve(g.map,p,prev and prev.people[j],nextUnit and nextUnit.people[j],limit,before,after)
                end
            end
        end
    end
end

function M.position(p,t)
    if p.alive==false or t>=1 then return p.x,p.y end
    if p.path then return V.sample(p.path,t) end
    local x,y=p.px+(p.x-p.px)*t,p.py+(p.y-p.py)*t
    if not p.ax then return x,y end
    local a,b=t*(1-t)^2,t*t*(1-t)
    return x+a*p.ax+b*p.bx,y+a*p.ay+b*p.by
end

function M.heading(p,t)
    local start=p.previousHeading or p.heading
    local delta=(p.heading-start+math.pi)%(2*math.pi)-math.pi
    return start+delta*math.min(1,t*5)
end

M.drone=require("drones").position
return M
