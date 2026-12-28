-- Two continuous fields share a triangular mesh. Height is in metres.
-- The zero contour of the woodland field is the forest boundary.
local R={step=4,high=300}
local floor,ceil,abs,min,max=math.floor,math.ceil,math.abs,math.min,math.max

-- Rotate each octave independently to avoid aligning features with the map.
local function noise(rand,scale)
    local gx,gy,perm={},{},{}
    for i=0,255 do
        local angle=rand()*2*math.pi
        gx[i],gy[i]=math.cos(angle),math.sin(angle)
        local k=floor(rand()*(i+1))
        perm[i]=perm[k]
        perm[k]=i
    end
    local angle=rand()*2*math.pi
    local c,s=math.cos(angle)/scale,math.sin(angle)/scale
    local ox,oy=rand()*256,rand()*256
    return function(x,y)
        local a,b=ox+c*x+s*y,oy-s*x+c*y
        local i,j=floor(a),floor(b)
        local u,v=a-i,b-j
        local l,r=perm[i%256]+j,perm[(i+1)%256]+j
        local p,q=perm[l%256],perm[r%256]
        local t,w=perm[(l+1)%256],perm[(r+1)%256]
        local bl,br=gx[p]*u+gy[p]*v,gx[q]*(u-1)+gy[q]*v
        local tl,tr=gx[t]*u+gy[t]*(v-1),gx[w]*(u-1)+gy[w]*(v-1)
        local f,g=u*u*(3-2*u),v*v*(3-2*v)
        return 2*((bl+f*(br-bl))*(1-g)+(tl+f*(tr-tl))*g)
    end
end

function R.generate(T,m,rand)
    local broad,fold,detail=noise(rand,170),noise(rand,73),noise(rand,29)
    local warpX,warpY=noise(rand,83),noise(rand,90)
    local grove,edge,glade=noise(rand,66),noise(rand,23),noise(rand,9)
    local cols,rows=T.width/R.step+1,T.height/R.step+1
    local heights,woods={},{}
    local k=0
    for j=0,rows-1 do
        local y=j*R.step
        local river=T.river(m,y)
        for i=0,cols-1 do
            local x=i*R.step
            local a,b=x+21*warpX(x,y),y+23*warpY(x,y)
            local region=broad(a,b)
            local ridge=1-abs(fold(a,b))
            local z=135+108*region+ridge*ridge*(145+75*region)+32*detail(a,b)
            z=math.sqrt(z*z+225)
            local d=abs(x-river)
            if m.half>0 then
                local valley=min(1,d/48)
                local bed=18+18*(1-y/T.height)
                z=bed+abs(z-bed)*valley*(2-valley)
            end
            local density=grove(a,b)+0.52*edge(x,y)+0.32*glade(x,y)-0.38
            -- Leave water, road surfaces and their shoulders open.
            if (m.half>0 and d<6) or T.onRoad(m,x,y,4.5) then density=min(-0.25,density) end
            k=k+1
            heights[k],woods[k]=z,density
        end
    end
    m.cols,m.rows,m.elevation,m.woods=cols,rows,heights,woods
end

-- The diagonal of every cell connects its northeast and southwest corners.
-- Return the right-angle vertex, the two strides and the interpolation weights.
local function triangle(m,x,y)
    local a,b=x/R.step,y/R.step
    local col,row=min(floor(a),m.cols-2),min(floor(b),m.rows-2)
    local u,v=a-col,b-row
    local i=1+row*m.cols+col
    if u+v<=1 then return i,1,m.cols,u,v end
    return i+m.cols+1,-1,-m.cols,1-u,1-v
end

local function sample(values,i,dx,dy,u,v)
    local v0=values[i]
    return v0+(values[i+dx]-v0)*u+(values[i+dy]-v0)*v
end

function R.height(m,x,y)
    return sample(m.elevation,triangle(m,x,y))
end

function R.wooded(m,x,y)
    return sample(m.woods,triangle(m,x,y))>0
end

function R.surface(m,x,y)
    local i,dx,dy,u,v=triangle(m,x,y)
    local h=m.elevation
    local z=h[i]
    local a,b=h[i+dx]-z,h[i+dy]-z
    local pace=1-min(0.16,0.004*math.sqrt(a*a+b*b))
    return z+a*u+b*v,sample(m.woods,i,dx,dy,u,v)>0,pace
end

-- Within each triangle the height difference to the sight line is linear.
-- Testing each crossed mesh edge catches even a narrow ridge between samples.
local function clearEdges(m,x,y,dx,dy,z,dz,origin,delta)
    if delta==0 then return true end
    local step=R.step
    local edge
    if delta>0 then edge=(floor(origin/step)+1)*step
    else edge=(ceil(origin/step)-1)*step; step=-step end
    for at=edge,origin+delta,step do
        local t=(at-origin)/delta
        if R.height(m,x+t*dx,y+t*dy)>z+t*dz then return false end
    end
    return true
end

function R.sight(m,a,b)
    if a.air or b.air then return true end
    local x,y=a.x,a.y
    local dx,dy=b.x-x,b.y-y
    local start=R.height(m,x,y)
    local dz=R.height(m,b.x,b.y)-start
    local eye=start+1.8
    return clearEdges(m,x,y,dx,dy,eye,dz,x,dx)
        and clearEdges(m,x,y,dx,dy,eye,dz,y,dy)
        and clearEdges(m,x,y,dx,dy,eye,dz,x+y,dx+dy)
end

-- Intersect the actual simulation triangles with a contour level. The
-- caller can draw these once-built segments at any camera magnification.
local function cut(x,y,s,a,b,c,level,emit)
    local aboveA,aboveB=a>level,b>level
    local aboveC=c>level
    if aboveA==aboveB and aboveB==aboveC then return end
    local dx,dy
    if aboveA~=aboveB then dx=s*(level-a)/(b-a) end
    if aboveA~=aboveC then dy=s*(level-a)/(c-a) end
    if dx and dy then emit(x+dx,y,x,y+dy,level)
    else
        local t=s*(level-b)/(c-b)
        emit(x+(dx or 0),y+(dy or 0),x+s-t,y+t,level)
    end
end

function R.contours(m,field,interval,emit)
    local n,s=m.cols,R.step
    for row=0,m.rows-2 do
        for col=0,n-2 do
            local i=row*n+col+1
            local a,b,c,d=field[i],field[i+1],field[i+n],field[i+n+1]
            local lo,hi=min(a,b,c,d),max(a,b,c,d)
            local first=interval and ceil(lo/interval)*interval or 0
            if first<=hi and (interval or lo<=0) then
                local x,y=col*s,row*s
                for level=first,interval and hi or 0,interval or 1 do
                    cut(x,y,s,a,b,c,level,emit)
                    cut(x+s,y+s,-s,d,c,b,level,emit)
                end
            end
        end
    end
end
return R
