local R=require "relief"
local T = {width = 1120, height = 776, km = 500/1120}
local abs, sqrt, sin, cos = math.abs, math.sqrt, math.sin, math.cos

function T.integer(value, lo, hi)
    return type(value) == "number" and value >= lo and value <= hi and value % 1 == 0
end

-- Convert measurements at the boundary of the logical drawing canvas.
T.metres=T.km*1000
function T.units(metres) return metres/T.metres end
T.roadHalf=T.units(5)
T.deckHalf=T.units(7)
T.ditchHalf=T.units(1.5)

-- Park-Miller stays exact on Lua runtimes using doubles.
function T.random(seed)
    assert(T.integer(seed, 1, 2147483646), "invalid seed")
    return function()
        seed = (seed * 48271) % 2147483647
        return seed / 2147483647
    end
end

function T.dist2(x,y,a,b)
    return (x-a)^2 + (y-b)^2
end

function T.dist(x,y,a,b)
    return sqrt(T.dist2(x,y,a,b))
end

function T.river(m,y)
    return m.riverX + m.drift*(y-T.height/2) + 44*sin(y/109 + m.bend) + 10*sin(y/41 + m.bend*3)
end

-- Keep a site and its immediate surroundings on the nearest bank.
function T.dryX(m,x,y,pad)
    if m.half==0 then return x end
    local mid=T.river(m,y)
    local margin=m.half+pad
    if abs(x-mid)>=margin then return x end
    return mid+(x<mid and -margin or margin)
end

function T.road(r,x)
    -- Straight approaches across the entire meander belt.
    local d = math.max(0, abs(x-r.axis)-100)
    return r.y + r.curve * (1-cos(d/64)) + r.slope * (x-r.axis) * d/400
end

function T.crossroad(r,y)
    return r.x + 23*sin(y/124+r.bend)
end

function T.onRoad(m,x,y,pad)
    for _,r in ipairs(m.roads) do
        if abs(T.road(r,x)-y) < pad then return true end
    end
    for _,r in ipairs(m.links) do
        if abs(T.crossroad(r,y)-x) < pad then return true end
    end
    return false
end

function T.water(m,x,y)
    if m.half==0 then return false end
    -- The two sine terms in T.river can shift the channel by at most 54.
    -- Reject distant points cheaply while validating every soldier every turn.
    if abs(x-(m.riverX+m.drift*(y-T.height/2)))>54+m.half then return false end
    if abs(x-T.river(m,y))>=m.half then return false end
    for _,b in ipairs(m.bridges) do
        if abs(y-b.y) <= T.deckHalf then return false end
    end
    return true
end

local function clear(m,x,y,pad)
    if (m.half>0 and abs(x-T.river(m,y)) < m.half+12+pad) or T.onRoad(m,x,y,pad+8) then return false end
    for _,f in ipairs(m.fences) do
        if abs(x-f.x) < pad+5 and abs(y-f.y) < f.h+pad then return false end
    end
    return true
end

T.heightAt=R.height
T.wooded=R.wooded
T.sight=R.sight

function T.ground(m,x,y)
    if T.onRoad(m,x,y,T.roadHalf) then return "road",1.3,0 end
    local height,woods,pace=R.surface(m,x,y)
    if woods then return "trees",0.8*pace,0.3 end
    local nearby=m.spatial[math.floor(y/48)*32+math.floor(x/48)]
    if nearby then
        for _,p in ipairs(nearby) do
            local dx=x-p.x
            local dy=abs(y-p.y-dx*p.slope)
            if abs(dx)<=p.w and dy<=p.h then
                if dy<T.ditchHalf then return "ditch",0.65*pace,0.45 end
                return "field",pace,0
            end
        end
    end
    if height>=R.high then return "hill",0.9*pace,0.18 end
    return "grass",pace,0
end

-- Farm plots occupy open, lower ground. Their pitched edges and central
-- ditch are the same in the renderer and in ground queries.
local function fields(m,rand)
    for _=1,225 do
        local w,h=7+rand()*20,4+rand()*12
        local x,y=40+rand()*(T.width-80),35+rand()*(T.height-70)
        local slope=(rand()-0.5)*0.45
        local pad=h+w*abs(slope)
        local ok=clear(m,x,y,10)
        for _,q in ipairs(m.fields) do
            if abs(x-q.x)<w+q.w+5 and abs(y-q.y)<pad+q.pad+5 then ok=false; break end
        end
        if ok then
            for j=math.floor((y-pad)/R.step),math.ceil((y+pad)/R.step) do
                for i=math.floor((x-w)/R.step),math.ceil((x+w)/R.step) do
                    local k=j*m.cols+i+1
                    if m.woods[k]>0 or m.elevation[k]>=R.high or not clear(m,i*R.step,j*R.step,0) then
                        ok=false; break
                    end
                end
                if not ok then break end
            end
        end
        if ok then
            local p={x=x,y=y,w=w,h=h,pad=pad,slope=slope}
            m.fields[#m.fields+1]=p
            for j=math.floor((y-pad)/48),math.floor((y+pad)/48) do
                for i=math.floor((x-w)/48),math.floor((x+w)/48) do
                    local key=j*32+i
                    local bucket=m.spatial[key] or {}
                    bucket[#bucket+1]=p
                    m.spatial[key]=bucket
                end
            end
        end
    end
end

-- Sample a stable grid only within visible woodland. Nearby frames and zoom
-- levels see the same crowns without storing millions of off-screen trees.
T.treeSpacing=T.units(24)
function T.crowns(m,x0,y0,x1,y1,draw)
    local step=T.treeSpacing
    local left=math.floor(math.max(x0,0)/step)
    local right=math.floor(math.min(x1,T.width)/step)
    local top=math.floor(math.max(y0,0)/step)
    local bottom=math.floor(math.min(y1,T.height)/step)
    for j=top,bottom do
        for i=left,right do
            local rand=T.random((m.seed+i*15731+j*789221+i*j*131+i*i*31+j*j*127)%2147483646+1)
            rand()
            local x,y=(i+0.22+0.56*rand())*step,(j+0.22+0.56*rand())*step
            if x<=T.width and y<=T.height and R.wooded(m,x,y) then draw(x,y,T.units(2+3*rand())) end
        end
    end
end

function T.validate(m)
    assert(T.integer(m.cols,2,1000) and T.integer(m.rows,2,1000)
        and m.cols*m.rows==#m.elevation and #m.woods==#m.elevation,"invalid terrain mesh")
    for i,z in ipairs(m.elevation) do
        assert(z>=0 and z<2000 and abs(m.woods[i])<10,"invalid terrain sample")
    end
    assert(m.riverX>=160 and m.riverX<=T.width-160 and abs(m.drift)<=0.1,"invalid river course")
    assert(m.half>=0 and m.half<=T.units(200) and T.integer(m.depth,0,3) and (m.half==0)==(m.depth==0))
    assert(#m.roads==3 and #m.bridges==(m.half>0 and 3 or 0) and #m.links==2,"invalid road network")
    for i,b in ipairs(m.bridges) do
        assert(b.y>0 and b.y<T.height and b.x==T.river(m,b.y)
            and T.road(m.roads[i],b.x)==b.y,"invalid bridge")
        assert(i==1 or b.y-m.bridges[i-1].y>75,"crossings too close")
    end
    for _,p in ipairs(m.fields) do
        assert(p.w>0 and p.h>0 and clear(m,p.x,p.y,10) and T.ground(m,p.x,p.y)=="ditch","invalid field")
    end
end

function T.new(seed)
    local rand=T.random(seed)
    rand()
    -- Drainage is chosen before deployment and knows nothing about ownership.
    local wet=rand()<0.6
    local axis=160+(T.width-320)*rand()
    local depth=wet and 1+math.floor(rand()*3) or 0
    local half=wet and T.units(math.floor(15+rand()*45+depth^2*14)) or 0
    local m={seed=seed,half=half,depth=depth,bend=rand()*6.28,drift=0.2*rand()-0.1,
        riverX=axis,roads={},links={},bridges={},fields={},spatial={},fences={}}
    for i=1,3 do
        local y=388+(i-2)*124+(rand()-0.5)*36
        local anchor=wet and axis or T.width/2
        local reach=math.max(anchor,T.width-anchor)
        m.roads[i]={y=y,axis=anchor,curve=rand()*34-17,slope=(rand()-0.5)*0.12*(560/reach)^2}
        if wet then m.bridges[i]={x=T.river(m,y),y=y} end
    end
    for i=1,2 do
        local x=i==1 and 204 or 916
        if wet then x=i==1 and math.min(x,axis-125) or math.max(x,axis+125) end
        m.links[i]={x=x,bend=rand()*6.28}
        for j=1,2 do
            local y=(m.roads[j].y+m.roads[j+1].y)/2
            local fx=(i==1 and 355 or 730)+rand()*36-18
            m.fences[#m.fences+1]={x=T.dryX(m,fx,y,25),y=y,h=26}
        end
    end
    R.generate(T,m,rand)
    fields(m,rand)
    T.validate(m)
    return m
end

-- Route across dry approaches, then directly over a bridge. A committed
-- crossing survives changes of target until the far bank is clear.
function T.waypoint(m,u,x,y,river)
    if u.air or m.half==0 then return x,y end
    local dir = u.x < (river or T.river(m,u.y)) and 1 or -1
    if not u.cross and (x-T.river(m,y))*dir > 0 then
        local best = math.huge
        for i,b in ipairs(m.bridges) do
            local d = T.dist(u.x,u.y,b.x,b.y) + T.dist(b.x,b.y,x,y)
            if i==u.preferred then d=d-80 end
            if d < best then best=d; u.cross=i; u.dir=dir end
        end
    end
    if u.cross then
        local b = m.bridges[u.cross]
        local lane=b.y+(u.laneOffset or 0)
        local span=m.half+T.units(15)
        if not u.deck then
            local bank = b.x-u.dir*span
            if T.dist(bank,lane,u.x,u.y)>1e-7 then return bank,lane end
            u.deck=true
        end
        if (u.x-b.x)*u.dir < span-1e-7 then return b.x+u.dir*span,lane end
        u.cross,u.deck=nil,nil
    end
    return x,y
end

function T.step(m,u,x,y,speed,watched,river)
    if m.half>0 and not river then river=T.river(m,u.y) end
    local a,b = T.waypoint(m,u,x,y,river)
    local d = T.dist(u.x,u.y,a,b)
    if d < 1e-7 then return "hold" end
    if u.deck then speed=speed/(1+m.depth*0.22) end
    local amount = math.min(1,speed/d)
    local nx,ny = u.x+(a-u.x)*amount,u.y+(b-u.y)*amount
    local action = "move"
    if not u.air then
        for _,f in ipairs(m.fences) do
            if (nx-f.x)*(u.x-f.x) <= 0 and nx ~= u.x then
                local hit = u.y+(ny-u.y)*(f.x-u.x)/(nx-u.x)
                if abs(hit-f.y)<=f.h then
                    if u.role=="ops" and not watched then
                        action="climb"
                    else
                        local sign = u.y < f.y and -1 or 1
                        nx,ny = u.x,u.y+sign*math.min(speed,math.max(T.units(2),f.h+T.units(2)-abs(u.y-f.y)))
                    end
                end
            end
        end
        -- Follow the bank if the straight approach would cut through a bend.
        if m.half>0 and not u.deck then
            local side = u.x<river and -1 or 1
            -- The river's second derivative is bounded by 0.01. Allow for
            -- curvature between endpoints and charge sidesteps to the stride.
            local clearance=m.half+0.005*(ny-u.y)^2
            local bank=T.river(m,ny)
            if side*(nx-bank)<clearance then
                nx=bank+side*(clearance+T.units(1))
                local scale=math.min(1,speed/T.dist(u.x,u.y,nx,ny))
                nx,ny=u.x+(nx-u.x)*scale,u.y+(ny-u.y)*scale
            end
        end
    end
    u.x,u.y=nx,ny
    return action
end

return T
