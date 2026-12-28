local draws,labels,centers=0,{},0
local droneX,droneY,followX,followY
local zoom,cx,cy=1,560,388
local T=require "terrain"
local crowns,tracers=0,0
local function check(...)
    draws=draws+1
    for i=1,select("#",...) do
        local v=select(i,...)
        if type(v)=="number" then assert(v==v and math.abs(v)<2^24) end
    end
end
gfx={band=check,line=check,world=check,circle=check,rect=check,
    backdrop=function(seed,paint) check(seed); paint() end,
    viewport=function() return cx-560/zoom,cy-388/zoom,cx+560/zoom,cy+388/zoom end,
    center=function(x,y) check(x,y); centers=centers+1; followX,followY=x,y; return 0,0 end}
local badges
gfx.line=function(x,y,a,b,color,alpha,...)
    if color==0xffcb65 and alpha==192 then tracers=tracers+1 end
    check(x,y,a,b,color,alpha,...)
end
gfx.rect=function(x,y,w,h,...)
    if badges and w==24 and h==18 then badges[#badges+1]={x+12,y+9} end
    check(x,y,w,h,...)
end
gfx.circle=function(x,y,r,c,...)
    check(x,y,r,c,...)
    if r==12 and (c==0x55bbff or c==0xff705f) then droneX,droneY=x,y end
    if c==0x498970 then
        crowns=crowns+1
        assert(2*r*zoom>=3 and r*T.metres<=5)
    end
end
gfx.text=function(x,y,size,label,...) labels[label]=true; check(x,y,size,label,...) end
start(42,0)
local scenes={}
local result=finish(scenes)
start(42,0)
local _,pausedRate=frame(0.7,1,true,1)
local _,quietRate=frame(0,1,false,1)
local _,midRate=frame(0,1,false,6)
local _,closeRate=frame(0,1,false,20)
local _,fastRate=frame(0,4,false,1)
assert(pausedRate==0 and quietRate==1 and midRate==6 and closeRate==30 and fastRate==30)
frame(0.8,4,false,3)
frame(0.6,2,false,1)
assert(draws>1000)
frame(1,1,false,1)
assert(not pcall(frame,0/0,1,false,1))

-- Pin a group from the overview, then inspect one actual soldier up close.
local B=require "battle"
local g=B.new(42)
local u=g.teams[2].units[6]
start(42,0)
frame(0,1,true,1,u.x,u.y,true)
labels={}
frame(0,1,true,10,-100,-100)
assert(labels["BLUE INTEL   /   1/8 SURVEY"] and labels["WOODS"] and labels["SUPPLY"] and labels["VISIBILITY"])
assert(labels["RIFLES"] and labels["DRONES"] and labels["PRICE / POWER"])
local p=u.people[4]
zoom,cx,cy=960,p.x,p.y
frame(0,1,true,zoom,p.x,p.y,true)
labels={}
frame(0,1,true,zoom,-100,-100,false,true)
assert(labels["SOLDIER"] and labels["FATIGUE"] and centers==1)
labels={}
frame(0.65,4,false,zoom,-100,-100,false,true)
assert(labels["SOLDIER"] and labels["SPEED"] and centers==2)
assert(labels["STRESS / INITIATIVE"] and labels["TURN REQUEST"])
frame(0,1,true,zoom,-100,-100,true)
labels={}
frame(0,1,true,10,-100,-100)
assert(labels["GROUPS"] and labels["HITS / SHOTS"])
-- Inspect a mounted group at both levels of detail.
local truck=g.teams[1].units[12]
start(42,0)
zoom,cx,cy=960,truck.x,truck.y
labels={}
frame(0,1,true,zoom,cx,cy,true)
assert(labels["OCCUPANTS"] and labels["DRIVER"] and labels["COLUMN"] and not labels["SOLDIER"])
labels={}
frame(0.5,3,false,zoom,-100,-100,false,true)
assert(labels["OCCUPANTS"] and labels["MEAN REQUEST"])

-- Inspect the first departure on either team. The camera follows the plane.
zoom,cx,cy=1,560,388
start(42,scenes.takeoff_infantry)
frame(0.5,2,false,1)
for _,team in ipairs(g.teams) do
    local base=team.aircraft.base
    labels={}
    frame(0,1,true,1,base.x,base.y)
    if labels["LAUNCH REPORT"] then
        frame(0,1,true,1,base.x,base.y,true)
        frame(0,1,true,1,-100,-100,false,true)
        assert(T.dist(base.x,base.y,followX,followY)*T.metres>4400)
        break
    end
end
assert(labels["GROUND STAFF"] and labels["LAUNCH REPORT"] and labels["FUEL SPENT"])

-- Playback rates are simulated seconds per real second. Pausing and
-- changing rates must preserve fractional progress inside the current turn.
zoom,cx,cy=1,560,388
start(42,0)
local function clock(dt,rate,paused,expected)
    labels={}
    frame(dt,rate,paused,1)
    assert(labels[expected],expected)
end
clock(1,1,false,"00:00:01")
clock(1,3,true,"00:00:01")
clock(1,2,false,"00:01:01")
clock(1,3,false,"00:06:01")
clock(0.5,4,false,"00:16:01")
clock(0.5,5,false,"01:06:01")

-- Exercise cues for a vehicle, a drone launch, an aircraft and infantry.
-- Seek over the long opening march without rendering thousands of frames.
local sounds={}
for _,name in ipairs({"armor","impact","plane","foot","drone"}) do
    local turn=assert(scenes[name],name)
    start(42,turn)
    for _=1,5 do
        assert(not frame(0.1,4,true,1))
        local value=frame(name=="drone" and 0.001 or 0.05,4,false,1) or 0
        assert(not frame(0,4,false,1))
        for bit=0,4 do
            if math.floor(value/2^bit)%2==1 then sounds[bit]=true end
        end
    end
end
for bit=0,4 do assert(sounds[bit],"missing sound "..bit) end
-- The launch in the final cue scene can be pinned independently of its
-- operators. The camera must follow the moving aircraft and release on impact.
assert(droneX and droneY)
frame(0,4,true,1,droneX,droneY,true)
labels={}
frame(0.5,1,false,1,-100,-100,false,true)
assert(labels["GUIDANCE"] and followX==droneX and followY==droneY)
for _=1,3 do frame(1,4,false,1,-100,-100,false,true) end
labels={}
frame(0,4,true,1,-100,-100,false,true)
assert(labels["GROUPS"])
assert(finish()==result)

-- A single group order displays separate traces for individual shooters.
local firing=B.new(8)
local foot=firing.teams[1].units[11]
local target=firing.teams[2].units[11]
target.x,target.y=foot.x+T.units(200),foot.y
for _,shooter in ipairs(foot.people) do shooter.state="fire" end
require("combat").fire(firing,foot,target)
firing.active=true
require("view").draw(firing,0.35,false,1,1)
assert(tracers>1 and #firing.shots==1)

local crew=firing.teams[1].units[6]
require("combat").fire(firing,crew,target)
local pin={group=crew}
labels={}
require("view").draw(firing,0,false,1,1,nil,nil,pin)
assert(labels["LAUNCH IN"] and labels["Quadcopter"])
firing.time=crew.flight.launch
require("drones").observe(firing)
labels={}
local airborne=require("view").draw(firing,0,false,1,1,crew.flight.x,crew.flight.y)
assert(airborne.group==crew and airborne.flight==crew.flight)
assert(labels["UNMANNED  /  AIRBORNE"])
assert(labels["FLIGHT LEFT"] and labels["GUIDANCE"])

local map=require "map"
local colors={0xff705f,0x55bbff}
crowns=0
map.draw(g,colors,1)
assert(crowns==0)
for i,density in ipairs(g.map.woods) do
    if density>0.65 then
        local step=require("relief").step
        cx,cy=(i-1)%g.map.cols*step,math.floor((i-1)/g.map.cols)*step
        if cx>2 and cy>2 and cx<T.width-2 and cy<T.height-2 then break end
    end
end
zoom=960
map.draw(g,colors,zoom)
assert(crowns>100)

-- Meeting groups must overlap at their exact centers. Hovering the
-- nearest badge changes the drawing order only.
zoom,cx,cy=1,560,388
local markers=require "markers"
local red,blue=g.teams[1].units[12],g.teams[2].units[12]
local meeting={teams={{units={red}},{units={blue}}}}
red.x,red.y,blue.x,blue.y=500,350,502,351
badges={}
local hover=markers.draw(meeting,1,1,500,350,nil,colors)
assert(hover.group==red and #badges==2)
assert(badges[1][1]==502 and badges[1][2]==351 and badges[2][1]==500 and badges[2][2]==350)
blue.x,blue.y=500,350
badges={}
markers.draw(meeting,1,1,nil,nil,nil,colors)
assert(#badges==2 and badges[1][1]==500 and badges[2][1]==500 and badges[1][2]==350 and badges[2][2]==350)

-- Culling an offscreen group badge must leave an isolated member selectable.
local patrol=g.teams[1].units[11]
zoom,cx,cy=960,560,388
local outlier=patrol.people[1]
outlier.x,outlier.y=cx,cy
local found=markers.draw({teams={{units={patrol}}}},1,zoom,cx,cy,nil,colors)
assert(found.group==patrol and found.person==outlier)

-- A long frame may consume several complete turns. It must arrive at the
-- same interpolated positions as a sequence of short frames.
local motion=require "motion"
local function sample(steps)
    local current,progress
    package.loaded.view={draw=function(state,t) current,progress=state,t end}
    start(42,0)
    for i=1,steps do frame(0.0625/steps,7,false,1) end
    assert(current.turn>3 and progress>0 and progress<1)
    local values={current.turn,current.time,progress}
    local function add(point)
        local x,y=motion.position(point,progress)
        values[#values+1]=x
        values[#values+1]=y
    end
    for _,team in ipairs(current.teams) do
        for _,unit in ipairs(team.units) do
            add(unit)
            for _,person in ipairs(unit.people) do add(person) end
        end
    end
    return values
end
local short,long=sample(16),sample(1)
assert(#short==#long)
for i,value in ipairs(short) do assert(math.abs(value-long[i])<1e-9) end
