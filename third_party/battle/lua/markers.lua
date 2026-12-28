local T=require "terrain"
local motion=require "motion"
local V=require "vehicles"
local Air=require "aircraft"
local M={position=motion.position}
local line,rect,circle=gfx.line,gfx.rect,gfx.circle
local ink,white,gold=0x060b10,0xebf5fa,0xffcb65

function M.symbol(x,y,role,c,k)
    k=k or 1
    local function stroke(a,b,d,e) line(x+a*k,y+b*k,x+d*k,y+e*k,c,255,1.6*k) end
    if role=="foot" then
        stroke(-7,-5,7,5); stroke(-7,5,7,-5)
    elseif role=="armor" then
        -- Cab, cargo body and two wheels in profile on the counter.
        rect(x-9*k,y-5*k,11*k,8*k,c)
        stroke(4,-3,7,-3); stroke(7,-3,9,1); stroke(9,1,9,3); stroke(3,3,9,3)
        for _,w in ipairs({-6,6}) do circle(x+w*k,y+4*k,1.8*k,c) end
    elseif role=="tube" then
        stroke(-5,5,4,-5); stroke(1,-5,7,-5); stroke(4,-5,4,0); stroke(-8,5,-1,5)
    elseif role=="drone" then
        -- A ground control antenna, distinct from either airborne shape.
        stroke(0,-2,0,5); stroke(-4,5,4,5)
        circle(x,y-3*k,1.3*k,c)
        for _,sign in ipairs({-1,1}) do
            stroke(sign*5,-6,sign*7,-3); stroke(sign*7,-3,sign*5,0)
        end
    elseif role=="wing" then
        stroke(-8,5,0,-6); stroke(0,-6,8,5)
        stroke(-8,5,0,2); stroke(0,2,8,5)
    elseif role=="quad" then
        for _,a in ipairs({-1,1}) do
            for _,b in ipairs({-1,1}) do
                stroke(0,0,a*4,b*3); circle(x+a*5*k,y+b*3*k,2.1*k,c)
            end
        end
    elseif role=="aa" then
        stroke(-8,4,0,-5); stroke(0,-5,8,4); stroke(0,-5,0,6)
    elseif role=="ops" then
        stroke(0,-6,7,0); stroke(7,0,0,6); stroke(0,6,-7,0); stroke(-7,0,0,-6)
        rect(x-k,y-k,2*k,2*k,c)
    elseif role=="plane" then
        stroke(0,-7,0,6); stroke(-9,2,0,-3); stroke(0,-3,9,2); stroke(-4,6,4,6)
    end
end

-- Reuse one group's worth of points per frame. Only visible markers
-- need their own record for drawing, picking and inspection.
local function roster(u,t,z,points,clip)
    local n=0
    local xmin,ymin,xmax,ymax=T.width,T.height,0,0
    for _,p in ipairs(u.people) do
        if p.alive then
            local x,y=M.position(p,t)
            n=n+1
            local a=points[n] or {}
            a.person,a.x,a.y=p,x,y
            points[n]=a
            xmin,ymin=math.min(xmin,x),math.min(ymin,y)
            xmax,ymax=math.max(xmax,x),math.max(ymax,y)
        end
    end
    -- Cull only when the representative and every member are off screen.
    if clip and (xmax<clip.x0 or ymax<clip.y0 or xmin>clip.x1 or ymin>clip.y1) then return false,0 end
    if n<2 then return true,n end
    local threshold=(4.5/z)^2
    if ((xmax-xmin)^2+(ymax-ymin)^2)<threshold then return false,0 end
    local isolated=0
    for i=1,n do
        local a=points[i]
        a.separate=true
        for j=1,n do
            local b=points[j]
            if i~=j and (a.x-b.x)^2+(a.y-b.y)^2<threshold then a.separate=false; break end
        end
        if a.separate then isolated=isolated+1 end
    end
    -- A straggler well outside a cluster must remain visible and selectable.
    return isolated*2>=n,n
end

local function drawSoldier(p,x,y,z,c,selected,t)
    local k=math.min(2,math.max(0.64,math.sqrt(z/350)))/z
    local angle=motion.heading(p,t)
    local dx,dy=math.cos(angle)*k,math.sin(angle)*k
    if selected then circle(x,y,10/z,gold) end
    if p.moving and t<1 then
        local trail=math.min(10/z,T.dist(p.px,p.py,x,y))
        line(x-dx*trail/k,y-dy*trail/k,x,y,c,108,1.3/z)
    end
    if z<95 then
        rect(x-2/z,y-2/z,4/z,4/z,ink)
        rect(x-1.9/z,y-1.9/z,3.8/z,3.8/z,c)
        return
    end
    -- Shoulders, helmet and facing. A shelter ring distinguishes hidden crew.
    line(x-3*dy,y+3*dx,x+3*dy,y-3*dx,ink,255,5*k)
    line(x-3*dy,y+3*dx,x+3*dy,y-3*dx,c,255,3*k)
    line(x-2*dy,y+2*dx,x+6*dx-2*dy,y+6*dy+2*dx,p.state=="fire" and gold or white,240,1.2*k)
    rect(x-1.1*k,y-1.1*k,2.2*k,2.2*k,white)
    if p.state=="hide" or p.state=="shelter" then circle(x,y,5*k,c,160) end
end

-- Close view of a single truck. Dots in the bed and cab are occupied seats.
local function truck(u,x,y,t,z,c,selected)
    local v=u.vehicle
    local angle=v.heading
    if u.path then
        local _,_,leg=V.sample(u.path,t)
        angle=leg.heading
    end
    local k=math.min(2.4,1+z/600)/z
    local dx,dy=math.cos(angle)*k,math.sin(angle)*k
    local function stroke(a,b,d,e,color,w)
        line(x+a*dx-b*dy,y+a*dy+b*dx,x+d*dx-e*dy,y+d*dy+e*dx,color,255,w*k)
    end
    if selected then circle(x,y,17*k,gold) end
    stroke(-12,0,13,0,ink,14)
    stroke(-11,0,5,0,c,10)
    stroke(-10,0,4,0,ink,8)
    stroke(6,0,12,0,c,10)
    stroke(9,0,10,0,ink,8)
    for _,side in ipairs({-1,1}) do
        for _,axle in ipairs({-9,-3,9}) do stroke(axle-1.6,6*side,axle+1.6,6*side,white,1.7) end
        stroke(12,side*3,13,side*3,gold,2)
    end
    for i,p in ipairs(v.crew) do
        if p.alive then
            local a,b=7,2*(2*i-3)
            if i>2 then a,b=3-math.floor((i-3)/3)*2.4,((i-3)%3-1)*2.4 end
            stroke(a-0.65,b,a+0.65,b,i==1 and gold or white,1.3)
        end
    end
    if not v.driver.alive then
        stroke(5,-4,12,4,gold,1.4); stroke(5,4,12,-4,gold,1.4)
    end
end

local function counter(v,k,c,picked)
    local x,y,u=v.x,v.y,v.group
    if picked then rect(x-15*k,y-12*k,30*k,24*k,gold) end
    rect(x-13*k,y-10*k,26*k,20*k,ink)
    rect(x-12*k,y-9*k,24*k,18*k,c)
    M.symbol(x,y,u.role,ink,k)
    if u.hidden then
        for i=-10,9,5 do rect(x+i*k,y-8*k,3*k,k,white) end
    end
    rect(x-12*k,y+7*k,24*k,2*k,ink,170)
    rect(x-12*k,y+7*k,24*k*(u.n>0 and u.n or u.before)/u.capacity,2*k,white)
end

-- Airbase personnel stay on the apron. The aircraft is one rigid symbol
-- at every zoom, including when its position coincides with the runway.
local function aircraft(a,time,k,c,pinned,mx,my)
    local b=a.base
    local x,y,heading=Air.position(a,time)
    local function near(xx,yy) return mx and T.dist(xx,yy,mx,my)<=16*k end
    local hover=near(b.x,b.y) or (not a.lost and near(x,y))
    local selected=hover or (pinned and pinned.group==b)
    rect(b.x-16*k,b.y-5*k,32*k,10*k,ink)
    for _,side in ipairs({-1,1}) do
        line(b.x-16*k,b.y+side*5*k,b.x+16*k,b.y+side*5*k,c,220,1.5*k)
    end
    for i=-14,10,8 do line(b.x+i*k,b.y,b.x+(i+4)*k,b.y,white,155) end
    if not a.lost then
        local dx,dy=math.cos(heading)*k,math.sin(heading)*k
        local function stroke(l,s,r,t,w,color)
            line(x+l*dx-s*dy,y+l*dy+s*dx,x+r*dx-t*dy,y+r*dy+t*dx,color,255,w*k)
        end
        for _,color in ipairs({ink,c}) do
            local pad=color==ink and 3 or 0
            stroke(-11,0,12,0,4+pad,color)
            for _,side in ipairs({-1,1}) do
                stroke(4,0,-3,side*12,3+pad,color)
                stroke(-7,0,-11,side*5,2+pad,color)
            end
        end
        stroke(7,0,12,0,2,white)
        if selected then circle(x,y,17*k,gold) end
    end
    if hover then return {group=b} end
end

function M.draw(g,t,z,mx,my,pinned,colors)
    local x0,y0,x1,y1=gfx.viewport()
    local k=1/z
    local clip={x0=x0-15*k,y0=y0-15*k,x1=x1+15*k,y1=y1+15*k}
    local counters,people,trucks,points={},{},{},{}
    local selected,nearest=nil,81
    for _,team in ipairs(g.teams) do
        for _,u in ipairs(team.units) do
            if u.n>0 and not u.aircraft then
                local x,y=M.position(u,t)
                -- Allow for the selection ring on a fully zoomed truck.
                local visible=x>=x0-48*k and y>=y0-48*k and x<=x1+48*k and y<=y1+48*k
                local individual,count
                if not u.vehicle then
                    individual,count=roster(u,t,z,points,not visible and clip)
                    for i=1,count do
                        local a=points[i]
                        if (individual or a.separate) and a.x>clip.x0 and a.y>clip.y0
                            and a.x<clip.x1 and a.y<clip.y1 then
                            local mark={person=a.person,x=a.x,y=a.y,group=u}
                            people[#people+1]=mark
                            local d=mx and ((mx-a.x)^2+(my-a.y)^2)*z*z
                            if d and d<nearest then nearest,selected=d,mark end
                        end
                    end
                end
                if u.vehicle and z>=16 then
                    local v={x=x,y=y,group=u}
                    if visible then trucks[#trucks+1]=v end
                    if mx and T.dist(x,y,mx,my)*z<math.min(40,17*(1+z/600)) and not selected then
                        selected=v
                    end
                elseif individual and visible then
                    if pinned and pinned.group==u and not pinned.person then circle(x,y,13*k,gold) end
                    if u.role~="foot" and u.role~="ops" and z>=6 then
                        M.symbol(x-11*k,y-12*k,u.role,colors[u.side],0.7*k)
                    end
                elseif visible then
                    counters[#counters+1]={x=x,y=y,group=u}
                end
            end
        end
    end
    -- Badges share their group's position even when two groups meet.
    -- Pick the closest center and draw that badge last, without moving it.
    local top
    local closest=math.huge
    local pick=mx and not selected
    for _,v in ipairs(counters) do
        if pinned and pinned.group==v.group then top=v end
        if pick and math.abs(v.x-mx)<14*k and math.abs(v.y-my)<11*k then
            local d=(v.x-mx)^2+(v.y-my)^2
            if d<=closest then closest,selected=d,v end
        end
    end
    if pick and selected then top=selected end
    for _,v in ipairs(counters) do
        if v~=top then counter(v,k,colors[v.group.side],pinned and pinned.group==v.group) end
    end
    if top then counter(top,k,colors[top.group.side],true) end
    for _,v in ipairs(trucks) do
        truck(v.group,v.x,v.y,t,z,colors[v.group.side],v==selected or pinned and pinned.group==v.group)
    end
    for _,a in ipairs(people) do
        local p=a.person
        drawSoldier(p,a.x,a.y,z,colors[a.group.side],a==selected or pinned and pinned.person==p,t)
    end
    local time=g.time and g.time+(g.active and t*g.seconds or 0)
    for side,team in ipairs(g.teams) do
        if team.aircraft then
            selected=aircraft(team.aircraft,time,k,colors[side],pinned,mx,my) or selected
        end
    end
    return selected
end

return M
