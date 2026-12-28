local T=require "terrain"
for _,seed in ipairs({1,8,42,99,2147483646}) do
    local m=T.new(seed)
    assert(#m.roads==3 and #m.bridges==(m.depth==0 and 0 or 3) and #m.links==2)
    assert(m.half*2*T.metres<=400 and #m.fields>0)
    local R=require "relief"
    local low,high,forest=math.huge,0,0
    local x,y
    for i,z in ipairs(m.elevation) do
        low,high=math.min(low,z),math.max(high,z)
        if m.woods[i]>0 then forest=forest+1 end
        if not x and m.woods[i]>0.6 then
            local a,b=(i-1)%m.cols*R.step,math.floor((i-1)/m.cols)*R.step
            if a>1 and b>1 and a<T.width-1 and b<T.height-1 then x,y=a,b end
        end
    end
    assert(high-low>200 and forest>#m.woods/12 and forest<#m.woods/2)
    assert(T.ground(m,x,y)=="trees")
    for _,p in ipairs(m.fields) do
        local land,pace,cover=T.ground(m,p.x,p.y)
        assert(land=="ditch" and pace<1 and cover>0)
    end
    local function sample()
        local list={}
        T.crowns(m,x-0.5,y-0.5,x+0.5,y+0.5,function(a,b,r)
            assert(r*T.metres>=2 and r*T.metres<=5)
            assert(T.wooded(m,a,b) and not T.water(m,a,b) and not T.onRoad(m,a,b,T.roadHalf))
            list[#list+1]=a+b+r
        end)
        return list
    end
    local a,b=sample(),sample()
    assert(#a>100 and #a==#b and a[1]==b[1])
    -- Every rendered segment lies on the same simulation boundary.
    local count=0
    R.contours(m,m.elevation,60,function(ax,ay,bx,by,height)
        assert(math.abs(T.heightAt(m,(ax+bx)/2,(ay+by)/2)-height)<1e-6)
        count=count+1
    end)
    assert(count>1000)
    local cuts=0
    R.contours(m,m.woods,nil,function(ax,ay,bx,by)
        local cx,cy=(ax+bx)/2,(ay+by)/2
        local dx,dy=(by-ay)*1e-5,(ax-bx)*1e-5
        if T.wooded(m,cx+dx,cy+dy)~=T.wooded(m,cx-dx,cy-dy) then cuts=cuts+1 end
    end)
    assert(cuts>1000)
    for i,b in ipairs(m.bridges) do
        assert(T.river(m,b.y)==b.x and T.road(m.roads[i],b.x)==b.y)
        assert(not T.water(m,b.x,b.y) and T.water(m,T.river(m,b.y+11),b.y+11))
        local y=b.y+T.units(8)
        assert(T.water(m,T.river(m,y),y))
        assert(not T.water(m,b.x,b.y+T.units(6)))
        for _,sign in ipairs({1,-1}) do
            local u={x=b.x-sign*80,y=b.y+20}
            local goal=b.x+sign*80
            for _=1,28 do
                local x,y=u.x,u.y
                T.step(m,u,goal,b.y+20,10,false)
                assert(T.dist(x,y,u.x,u.y)<=10+1e-8)
                assert(not T.water(m,u.x,u.y))
            end
            assert(math.abs(u.x-goal)<0.01)
        end
    end
    local f=m.fences[1]
    local u={x=f.x-3,y=f.y,role="ops"}
    assert(T.step(m,u,f.x+10,f.y,6,true)~="climb" and u.x<f.x)
    assert(T.step(m,u,f.x+10,f.y,6,false)=="climb" and u.x>f.x)
    u.role="foot"
    T.step(m,u,f.x-10,f.y,6,false)
    assert(u.x>f.x)
end
local bad=T.new(42)
bad.bridges[1].x=0
assert(not pcall(T.validate,bad))
-- A narrow intervening crest blocks either direction. A soldier on the
-- crest can see down both slopes. Airborne observers remain exempt.
local land={cols=3,rows=2,elevation={12,60,10,12,60,10}}
local a,b,hill={x=0,y=2},{x=8,y=2},{x=4,y=2}
assert(not T.sight(land,a,b) and not T.sight(land,b,a))
assert(T.sight(land,hill,b) and T.sight(land,a,hill))
assert(T.sight(land,{air=true},b))
assert(T.heightAt(land,1,1)==24 and T.heightAt(land,4,0)==60)
assert(T.new(8).depth==0 and T.new(1).depth==3)
local wet,west,east,central=0,0,0,0
for seed=1,50 do
    local map=T.new(seed)
    if map.half>0 then
        wet=wet+1
        local x=T.river(map,388)
        if x<400 then west=west+1 elseif x>720 then east=east+1 end
        if math.abs(x-560)<T.units(10000) then central=central+1 end
        for _,r in ipairs(map.links) do
            for y=0,T.height,3 do assert(not T.water(map,T.crossroad(r,y),y)) end
        end
    end
end
assert(wet>10 and wet<40 and west>3 and east>3 and central<wet/4)
