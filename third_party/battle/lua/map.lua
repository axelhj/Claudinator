local T = require "terrain"
local Z = require "territory"
local M = {}
local line,rect,circle,text=gfx.line,gfx.rect,gfx.circle,gfx.text
local sin,cos,pi=math.sin,math.cos,math.pi
local ink,paper,stream=0x98b4be,0x060b10,0x417c96
local green,brown=0x498970,0x927549

local contours=require "contours"
local function landscape(m,z)
    local x0,y0,x1,y1=gfx.viewport()
    contours.draw(m,z,x0,y0,x1,y1)
    if T.units(10)*z>=3 then
        local pad=T.units(6)
        T.crowns(m,x0-pad,y0-pad,x1+pad,y1+pad,function(a,b,r)
            if 2*r*z>=3 then circle(a,b,r,green,185) end
        end)
    end
    for _,p in ipairs(m.fields) do
        if p.x+p.w>=x0 and p.x-p.w<=x1 and p.y+p.pad>=y0 and p.y-p.pad<=y1 then
            local x,y,w,h=p.x,p.y,p.w,p.h
            local function row(i,color,alpha)
                line(x-w,y+i-w*p.slope,x+w,y+i+w*p.slope,color,alpha)
            end
            for i=-h,h,4 do row(i,0x958053,104) end
            row(-h,brown,160); row(h,brown,160)
            for _,k in ipairs({-w,w}) do line(x+k,y-h+k*p.slope,x+k,y+h+k*p.slope,brown,160) end
            local half=T.ditchHalf
            if half*z<0.7 then row(0,ink,205)
            else row(-half,ink,205); row(half,ink,205) end
        end
    end
end

local function paths(m,z)
    local x0,y0,x1,y1=gfx.viewport()
    local step=math.min(4,6/math.sqrt(z))
    if m.half>0 then
        local w=m.half
        local fill=({0x122836,0x103044,0x113956})[m.depth]
        for y=math.floor(y0/step)*step,y1,step do
            local x,n=T.river(m,y),T.river(m,y+step)
            if w*z<1 then
                line(x,y,n,y+step,stream,255,1.8/z)
            else
                gfx.band(x,y,n,y+step,w,fill)
                line(x-w,y,n-w,y+step,stream)
                line(x+w,y,n+w,y+step,stream)
                if w*z>6 and y%12<8 then line(x-w*0.6,y,n-w*0.6,y+step,stream,145) end
            end
        end
    end
    for _,f in ipairs(m.fences) do
        line(f.x,f.y-f.h,f.x,f.y+f.h,ink,180)
        for y=f.y-f.h,f.y+f.h,8 do line(f.x-3/z,y-2/z,f.x+3/z,y+2/z,ink,180) end
    end
    local width=math.max(1.3/z,T.roadHalf*2)
    local function road(x,y,nx,ny)
        line(x,y,nx,ny,0x69838d,220,width)
        if width*z>=3 then line(x,y,nx,ny,0x1b2b36,255,width-2/z) end
    end
    for _,r in ipairs(m.links) do
        for y=math.floor(y0/step)*step,y1,step do road(T.crossroad(r,y),y,T.crossroad(r,y+step),y+step) end
    end
    for _,r in ipairs(m.roads) do
        for x=math.floor(x0/step)*step,x1,step do road(x,T.road(r,x),x+step,T.road(r,x+step)) end
    end
    for i,b in ipairs(m.bridges) do
        local x,y=b.x,b.y
        local span=m.half+T.units(15)
        local half=T.deckHalf
        if half*z>=1.5 then
            rect(x-span,y-half,span*2,half*2,ink)
            rect(x-span,y-half+1/z,span*2,half*2-2/z,paper)
            for j=-span,span,T.units(10) do line(x+j,y-half,x+j,y+half,ink,146) end
        else
            line(x-span,y,x+span,y,ink,255,2/z)
        end
        rect(x-11/z,y-half-17/z,22/z,14/z,ink)
        text(x-8/z,y-half-14/z,8,"B"..i,paper)
    end
end

local perimeter={}
do
    local half=math.acos(144/Z.radius)
    for s,x in ipairs(Z.centers) do
        local start=half+(s-1)*pi
        for i=0,158,2 do
            local a=start+(pi-half)*i/80
            local b=start+(pi-half)*(i+1)/80
            perimeter[#perimeter+1]={x+cos(a)*Z.radius,388+sin(a)*Z.radius,
                x+cos(b)*Z.radius,388+sin(b)*Z.radius,s}
        end
    end
end

local function bounds(g,colors,z)
    local x0,y0,x1,y1=gfx.viewport()
    -- Keep dashes in the window layer so their edges scale like the cells.
    local pad=3/z
    for _,d in ipairs(perimeter) do
        if math.max(d[1],d[3])>=x0-pad and math.min(d[1],d[3])<=x1+pad
            and math.max(d[2],d[4])>=y0-pad and math.min(d[2],d[4])<=y1+pad then
            line(d[1],d[2],d[3],d[4],colors[d[5]],185,2/z)
        end
    end
    local h=Z.pitch/2
    local margin=h+pad
    for _,c in ipairs(g.cells) do
        if c.x>=x0-margin and c.x<=x1+margin and c.y>=y0-margin and c.y<=y1+margin then
            local x,y=c.x-h,c.y-h
            rect(x,y,Z.pitch,Z.pitch,colors[c.owner],c.owner==c.home and 21 or 56)
            if c.contested then
                for n=1,3 do
                    local d=n*h/2
                    line(x,y+d,x+d,y,ink,90,1/z)
                    line(x+h*2-d,y+h*2,x+h*2,y+h*2-d,ink,90,1/z)
                end
            end
            if c.left and c.left.owner~=c.owner then line(x,y,x,y+2*h,ink,225,2/z) end
            if c.up and c.up.owner~=c.owner then line(x,y,x+2*h,y,ink,225,2/z) end
        end
    end
end

local function works(g,z,elapsed)
    for _,w in ipairs(g.works) do
        local p=w.parts
        local k=math.max(T.units(1),1/z)
        local dir=w.side==1 and 1 or -1
        local x,y=w.x+dir*11*k,w.y
        if not w.complete then
            rect(x-1*k,y-11*k,3*k,22*k,ink,75)
            rect(x-1*k,y-11*k,3*k,22*k*math.min(1,(w.elapsed+elapsed)/w.duration),0xffce65)
        else
            if p.ditch then rect(x-1*k,y-11*k,2*k,22*k,0xefbe7f) end
            if p.wall then
                line(x+dir*4*k,y-11*k,x+dir*4*k,y+11*k,ink,255,2*k)
                for i=-1,1,2 do line(x+dir*4*k,y+11*i*k,x,y+13*i*k,ink,255,2*k) end
            end
            if z>=2 then
                if p.bags then
                    for i=-2,2 do rect(x+dir*6*k-k,y+i*4*k-k,2*k,3*k,brown) end
                end
                if p.plate then rect(x+dir*9*k-k,y-5*k,2*k,10*k,0xb5c4dd) end
                if p.shelter then
                    rect(x-3*k,y+12*k,6*k,5*k,ink)
                    rect(x-k,y+13*k,2*k,4*k,paper)
                end
            end
            if w.damage>0 then
                line(x-3*k,y-3*k,x+3*k,y+3*k,0xb35431,255,1.5*k)
                line(x+3*k,y-3*k,x-3*k,y+3*k,0xb35431,255,1.5*k)
            end
        end
    end
end

local function background(m,z)
    rect(0,0,T.width,T.height,paper)
    for x=56,1110,112 do
        line(x,0,x,T.height,ink,34)
        text(x-4/z,9/z,9,string.char(65+(x-56)/112),ink)
    end
    for y=52,776,112 do
        line(0,y,T.width,y,ink,34)
        text(10/z,y-4/z,9,tostring(math.floor(y/112)+1),ink)
    end
    if z>3 then
        local x0,y0,x1,y1=gfx.viewport()
        local step=z<12 and 22.4 or z<55 and 4.48 or 1.12
        for x=math.ceil(x0/step)*step,x1,step do
            for y=math.ceil(y0/step)*step,y1,step do
                line(x-3/z,y,x+3/z,y,ink,62)
                line(x,y-3/z,x,y+3/z,ink,62)
            end
        end
    end
    landscape(m,z)
    paths(m,z)
end

function M.draw(g,colors,z,elapsed)
    gfx.backdrop(g.seed,function() background(g.map,z) end)
    bounds(g,colors,z)
    for side,team in ipairs(g.teams) do
        local h=team.hq
        line(h.x,h.y,h.x,h.y-21/z,colors[side],240,2/z)
        rect(h.x,h.y-21/z,24/z,14/z,colors[side])
        text(h.x+4/z,h.y-18/z,8,"HQ",paper)
        if h.hot and h.hot.heat>1 and z<6 then
            circle(h.hot.x,h.hot.y,18/z,colors[side],160)
        end
    end
    works(g,z,elapsed or 0)
    for _,p in ipairs(g.marks) do
        circle(p.x,p.y,4/math.sqrt(z),0xe26e44,136)
        local r=2/math.sqrt(z)
        line(p.x-r,p.y-r,p.x+r,p.y+r,0xe26e44,155,1/z)
    end
end
return M
