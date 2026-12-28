-- Build the drawing cache only for viewed maps. Both outlines and the
-- scanline fill come from the same signed field the soldiers query.
local R=require "relief"
local C={}
local floor,min,max=math.floor,math.min,math.max
local line,rect=gfx.line,gfx.rect
local last,rows
local function prepare(m)
    last,rows=m,{}
    for j=1,m.rows-1 do rows[j]={edges={},levels={}} end
    local function segment(x,y,a,b,level)
        local j=min(#rows,floor((y+b)*0.5/R.step)+1)
        local list=level and rows[j].levels or rows[j].edges
        list[#list+1]={x,y,a,b,level}
    end
    R.contours(m,m.elevation,30,segment)
    R.contours(m,m.woods,nil,function(x,y,a,b) segment(x,y,a,b) end)
end

local function fill(m,edges,y,x0,x1,z,intersections)
    local n=0
    for _,p in ipairs(edges) do
        local b,d=p[2],p[4]
        if (b>y)~=(d>y) then
            local x=p[1]+(p[3]-p[1])*(y-b)/(d-b)
            if x>x0 and x<x1 then
                n=n+1
                local j=n
                while j>1 and intersections[j-1]>x do
                    intersections[j]=intersections[j-1]; j=j-1
                end
                intersections[j]=x
            end
        end
    end
    local start=x0
    local inside=R.wooded(m,x0,y)
    for i=1,n+1 do
        local stop=i>n and x1 or intersections[i]
        if inside then rect(start,y,stop-start,1/z,0x21694d,185) end
        inside,start=not inside,stop
    end
end

function C.draw(m,z,x0,y0,x1,y1)
    if last~=m then prepare(m) end
    local crossings={}
    for i=0,floor((y1-y0)*z)-1 do
        local y=y0+i/z
        local row=rows[floor(y/R.step)+1]
        fill(m,row.edges,y,x0,x1,z,crossings)
    end
    for j=max(1,floor(y0/R.step)+1),min(#rows,floor(y1/R.step)+1) do
        local row=rows[j]
        for _,p in ipairs(row.levels) do
            local h=p[5]
            if (h%60==0 or z>=3) and max(p[1],p[3])>=x0 and min(p[1],p[3])<=x1 then
                local alpha=h%120==0 and 100 or h%60==0 and 67 or 45
                line(p[1],p[2],p[3],p[4],h>=R.high and 0xc49b62 or 0x9d8b63,alpha,1/z)
            end
        end
        for _,p in ipairs(row.edges) do
            if max(p[1],p[3])>=x0 and min(p[1],p[3])<=x1 then
                line(p[1],p[2],p[3],p[4],0x63b27d,202,1/z)
            end
        end
    end
end
return C
