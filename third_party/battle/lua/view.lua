local B = require "battle"
local T = require "terrain"
local map = require "map"
local V = {}
local S=require "supply"
local Air=require "aircraft"
local vehicles=require "vehicles"
local line,rect,circle,text=gfx.line,gfx.rect,gfx.circle,gfx.text
local pi=math.pi
local motion=require "motion"
local fmt=string.format
local ink,muted,white,gold=0x101b26,0x99aebe,0xebf5fa,0xffcb65
local colors={0xff705f,0x55bbff}
local roles={"foot","armor","tube","drone","plane","aa","ops"}
local labels={"Infantry","Troop truck","Mortar","Drone crew","Aircraft","Air defense","Special ops"}

local function right(x,y,size,str,c) text(x,y,size,str,c,255,true) end
local function money(n)
    if n>=1000000 then return "$1,000,000" end
    if n<1000 then return "$"..n end
    return fmt("$%d,%03d",math.floor(n/1000),n%1000)
end

local markers=require "markers"
local symbol=markers.symbol
V.position=markers.position

local function burst(p,t,z)
    if t<0 or t>=1 then return end
    local x,y=p.tx,p.ty
    local radius=p.role=="plane" and 145 or p.heavy and 45 or 10
    local r=math.max(13/z,T.units(radius))*(0.2+t)
    local fade=math.floor(255*(1-t))
    circle(x,y,r,white,fade)
    if p.hit then
        circle(x,y,r*0.82,0xf48922,fade)
        if p.heavy then
            circle(x,y,r*1.18,0xb35431,fade)
            if p.role=="plane" then circle(x,y,r*1.45,white,fade) end
        end
        for j=0,7 do
            local a=j*pi/4
            line(x,y,x+math.cos(a)*r,y+math.sin(a)*r,gold,fade,1.5/z)
        end
    end
end

-- Show the shared objective on inspection. A bearing can cross obstacles,
-- while actual movement still follows the group's route.
local function objective(g,u,t,z,time)
    local x,y=motion.position(u,t)
    local tx,ty
    if u.aircraft and u.aircraft.route then
        local a=u.aircraft
        x,y=Air.position(a,time)
        local destination=a.state=="return" and a.base or a.route.fix
        tx,ty=destination.x,destination.y
    elseif u.flight then
        local f=u.flight
        x,y=motion.drone(f,time)
        tx,ty=f.tx,f.ty
    elseif u.vehicle and u.vehicle.driver.alive then
        local goal=g.teams[u.side].hq.column
        if goal then tx,ty=goal.x,goal.y end
    end
    if not tx or T.dist(x,y,tx,ty)*z<20 then return end
    line(x,y,tx,ty,gold,148,1/z)
    circle(tx,ty,8/z,gold)
    circle(tx,ty,3/z,gold)
end

-- One ammo charge and hit roll cover the group volley. Show the people
-- actually firing, using their positions at the start of the turn.
local function volley(map,p,f,z)
    if not p.source then return false end
    local range=B.roles[p.role].range*(p.source.ground=="hill" and 1.12 or 1)
    local shown=false
    for _,soldier in ipairs(p.source.people) do
        if soldier.alive and soldier.state=="fire" then
            local x,y=soldier.px,soldier.py
            local dx,dy=p.tx-x,p.ty-y
            if dx*dx+dy*dy<=range*range and T.sight(map,soldier,{x=p.tx,y=p.ty}) then
                shown=true
                local step=(f-0.07*(soldier.id%5))*1.4
                if step>0 and step<1 then
                    local endX,endY=x+dx*step,y+dy*step
                    local trail=math.min(step,0.2)
                    line(endX-dx*trail,endY-dy*trail,endX,endY,gold,192,1/z)
                    if step<0.24 then circle(x,y,3/z,gold,200) end
                end
            end
        end
    end
    return shown
end

local function effects(g,t,z,time,mx,my)
    if not g.active then return end
    local hover
    for _,f in ipairs(g.flights) do
        if time<f.launch then
            circle(f.x,f.y,(14+3*t)/z,gold,195)
        else
            local x,y=motion.drone(f,time)
            line(f.x,f.y,x,y,colors[f.side],165,1.5/z)
            rect(x-12/z,y-12/z,24/z,24/z,ink)
            circle(x,y,12/z,colors[f.side])
            symbol(x,y,f.kind,gold,1.25/z)
            if f.spotted then circle(x,y,15/z,0xff7965,240) end
            if mx and T.dist(x,y,mx,my)*z<=12 then hover={group=f.source,flight=f} end
        end
    end
    for _,p in ipairs(g.impacts) do burst(p,t*3,z) end
    for i,p in ipairs(g.shots) do
        local f=(t-(i%4)*0.07)*1.7
        if f>0 and f<1 and not volley(g.map,p,f,z) then
            local dx,dy=p.tx-p.x,p.ty-p.y
            local x,y=p.x+dx*f,p.y+dy*f
            local trail=math.min(f,0.16)
            line(x-dx*trail,y-dy*trail,x,y,gold,255,1.7/z)
            rect(x-2/z,y-2/z,4/z,4/z,colors[p.side])
        elseif f>=1 then
            burst(p,(f-1)*3,z)
        end
    end
    return hover
end

local function header(g,paused,rate,selected,follow,time)
    rect(0,0,1440,72,ink)
    for i=0,2 do
        line(24,43-i*8,36,35-i*8,gold,255,3)
        line(36,35-i*8,48,43-i*8,gold,255,3)
    end
    text(64,22,26,"BATTLE",white)
    line(224,16,224,55,muted)
    text(248,19,11,({"DRY VALLEY","SHALLOW RIVER","RIVER SECTOR","DEEP RIVER"})[g.map.depth+1],gold)
    text(248,40,11,fmt("SEED   %d",g.seed),white)
    if selected then
        local u,person,flight=selected.group,selected.person,selected.flight
        local title
        for i,role in ipairs(roles) do if role==u.role then title=labels[i] end end
        if flight then title=flight.kind=="quad" and "Quadcopter" or "Fixed wing" end
        text(440,19,11,fmt("%s %02d   /   %s",u.side==1 and "RED" or "BLUE",u.id,title:upper()),gold)
        local status=u.spotted and "Spotted" or u.hidden and "Hidden" or u.dug and "Dug in" or u.ground or "Ready"
        if flight then
            text(440,40,11,flight.spotted and "UNMANNED  /  SPOTTED" or "UNMANNED  /  AIRBORNE",white)
        elseif u.aircraft then
            text(440,40,11,"FIXED WING  /  "..u.aircraft.state:upper(),white)
        elseif person then
            local state=person.alive and person.state:upper() or (person.cause or "Lost"):upper()
            text(440,40,11,fmt("SOLDIER %02d   /   %s",person.id,state),white)
        else
            text(440,40,11,fmt("%d / %d    %s    %s",u.n,u.capacity,u.action:upper(),status),white)
        end
    else
        text(440,29,10,follow and "Click to follow" or "Click a group for intel and supplies",0x9eb7c9)
    end
    text(732,20,10,"TURN",0x9eb7c9)
    text(732,37,15,fmt("%03d",g.turn),white)
    text(828,20,10,"SIM TIME",0x9eb7c9)
    text(828,37,16,fmt("%02d:%02d:%02d",math.floor(time/3600),math.floor(time/60)%60,math.floor(time)%60),white)
    text(1000,20,10,"PLAYBACK",0x9eb7c9)
    text(1000,37,16,rate.."x",white)
    rect(1120,0,320,72,0x182b39)
    rect(1146,31,10,10,(paused or g.result) and gold or 0x7ee0a4)
    text(1170,29,13,g.result and g.result:upper() or paused and "PAUSED" or "LIVE  /  AUTONOMOUS",white)
end

local function details(mapData,u,team,person,time,elapsed,t)
    local y=382
    text(1146,y,12,fmt("%s %02d   /   %s",u.side==1 and "RED" or "BLUE",u.id,S.equipment[u.role].name:upper()),colors[u.side])
    local function row(name,value)
        y=y+24
        text(1146,y,10,name,muted)
        right(1414,y,11,tostring(value),white)
    end
    local px,py=motion.position(person or u,t)
    local altitude=fmt("%.0f m",T.heightAt(mapData,px,py))
    if u.aircraft then
        local a=u.aircraft
        row("GROUND STAFF",fmt("%d / %d",u.n,u.capacity))
        row("AIRCRAFT",a.state:upper())
        if a.route then
            row("LAUNCH REPORT",a.route.fix.source:upper())
            row("SPEED",fmt("%.0f km/h",a.route.rate*T.metres*3.6))
        else
            row("SORTIES",a.sorties)
            row("SERVICE LEFT",fmt("%d min",math.max(0,math.ceil((a.ready-time)/60))))
        end
        row("PAYLOAD",a.loaded and "Loaded" or "--")
        row("FUEL SPENT",money(team.ledger.fuel))
        row("PAYLOAD SPENT",money(team.ledger.payload))
        return
    end
    if u.vehicle then
        local v=u.vehicle
        local leg
        if u.path then local _,_,sample=vehicles.sample(u.path,t); leg=sample end
        local driver=v.driver
        local column=team.hq.column
        row("COLUMN",column and v.driver.alive and column.action:upper() or "--")
        row("DRIVER",not driver.alive and "Lost" or (driver.disabled or (driver.stunnedUntil or 0)>time)
            and "Incapacitated" or fmt("Soldier %02d",driver.id))
        row("OCCUPANTS",fmt("%d / %d",u.n,u.capacity))
        row("SPEED",fmt("%.1f km/h",leg and leg.speed*3.6 or 0))
        row("SURFACE",(leg and leg.surface or u.ground or "Parked").."  /  "..altitude)
        row("VOLLEYS LEFT",u.ammo)
        row("MEAN REQUEST",fmt("%.1f s",u.request or 60))
        return
    end
    if person then
        row("SOLDIER",fmt("%02d / %02d",u.id,person.id))
        row("SPEED",fmt("%.1f km/h",person.alive and (person.speed or 0)*3.6 or 0))
        row("TERRAIN",(person.ground or "Deployment").."  /  "..altitude)
        row("FATIGUE",fmt("%.0f%%",math.min(1,person.strain)*100))
        row("STRESS / INITIATIVE",fmt("%.0f%% / %.0f%%",(person.stress or 0)*100,person.initiative*100))
        row("TURN REQUEST",person.alive and person.request and fmt("%d s",person.request) or "--")
        row(u.role=="drone" and "DRONES" or "VOLLEYS LEFT",u.ammo)
        return
    end
    row("ORDER",u.n==0 and "Lost" or u.action:upper())
    row("RIFLES",u.rifles)
    row(u.role=="drone" and "DRONES" or "VOLLEYS LEFT",u.ammo)
    row("TERRAIN",(u.ground or "Deployment").."  /  "..altitude)
    local w=u.site
    if w then
        row("WORKS",w.complete and money(w.cost-w.damage) or fmt("%.0f%% built",100*math.min(1,(w.elapsed+elapsed)/w.duration)))
        row("20 x 2 m",w.parts.ditch and "Ditch" or "Damaged")
        local active={}
        for _,name in ipairs({"wall","bags","plate","shelter"}) do
            if w.parts[name] then active[#active+1]=name end
        end
        text(1146,y+25,10,table.concat(active,"  /  "):upper(),muted)
    else
        if u.role=="drone" then
            local kind=u.airframe=="quad" and "Quadcopter" or "Wing / satellite"
            row("AIRFRAME",kind..(u.flight and u.flight.spotted and " / spotted" or ""))
        else row("STRENGTH",fmt("%d / %d",u.n,u.capacity)) end
        if u.flight then
            local preparing=time<u.flight.launch
            local deadline=math.min(u.flight.arrival,u.flight.expires)
            local remaining=math.ceil((preparing and u.flight.launch or deadline)-time)
            row(preparing and "LAUNCH IN" or "FLIGHT LEFT",fmt("%02d:%02d",math.floor(remaining/60),remaining%60))
        else
            if u.action=="march" then
                local x,y=motion.position(u,t)
                row("MARCH LEFT",fmt("%.1f km",T.dist(x,y,u.objective.x,u.objective.y)*T.km))
            else row("STATUS",u.disabled and "Disabled" or u.moving and "Moving" or "Stationary") end
        end
        if u.flight and u.flight.guidance then row("GUIDANCE",u.flight.guidance)
        elseif u.role=="drone" then row("PRICE / POWER",money(team.dronePrice).." / "..team.dronePower)
        else row("TURN REQUEST",fmt("%.1f s",u.request or 60)) end
    end
end

-- Explain the last settled sighting, independently of the spectator's
-- ability to see both sides. A ridge can mask even an exposed unit.
local function visibility(g,u)
    if u.n==0 then return "Lost" end
    if u.spotted then return u.source=="drone" and "Spotted by drone" or "Spotted on ground" end
    if u.hidden then
        if u.role=="ops" then return "Stealth / 450 m" end
        local cover=u.dug and "Dug in" or u.ground=="ditch" and "Ditch" or "Woods"
        return cover.." / 850 m"
    end
    if not u.near then return "Awaiting observation" end
    for _,v in ipairs(g.teams[3-u.side].units) do
        if v.n>0 and not v.disabled and not v.aircraft and T.dist(u.px,u.py,v.px,v.py)<T.units(6000) then
            return "Ridge blocks sight"
        end
    end
    return "Beyond 6 km"
end

local function supply(u,person)
    if person and not person.alive then return person.cause or "Lost" end
    if u.n==0 then return "Lost" end
    if u.isolated==0 then return "Local supplies" end
    local left=person and person.reserve or math.huge
    if not person then
        for _,p in ipairs(u.people) do
            if p.alive then left=math.min(left,p.reserve) end
        end
    end
    return fmt("Cut off / %.1f h left",(left-u.isolated)/3600)
end

local function report(g,selected,person,time,elapsed,t)
    rect(1120,72,320,776,0x0d151e)
    rect(1120,72,2,776,white)
    for s,team in ipairs(g.teams) do
        local y=98+(s-1)*135
        local n=team.total
        local c=colors[s]
        rect(1146,y,6,16,c)
        text(1162,y+1,13,s==1 and "RED   /   OFFENSE" or "BLUE   /   DEFENSE",c)
        text(1146,y+33,28,tostring(n),white)
        right(1414,y+40,19,money(team.cash),white)
        text(1146,y+72,10,"PERSONNEL",muted)
        right(1414,y+72,10,team.broke and "BANKRUPT" or team.displaced and "SUPPLY CUT" or "RESOURCES",muted)
        rect(1146,y+96,268,6,0x293848)
        rect(1146,y+96,268*n/500,6,c)
        text(1146,y+110,9,fmt("HOME  %.0f%%",team.control*100),muted)
        right(1414,y+110,9,"WORKS  "..money(team.ledger.works),muted)
    end
    rect(1146,361,268,1,0x2b4051)
    if selected then details(g.map,selected,g.teams[selected.side],person,time,elapsed,t) else
        text(1146,382,10,"GROUPS",white)
        right(1313,382,9,"HITS / SHOTS",muted)
        right(1356,382,11,"RED",colors[1]); right(1414,382,11,"BLUE",colors[2])
        for i,role in ipairs(roles) do
            local y=412+(i-1)*25
            symbol(1156,y+5,role,muted)
            text(1178,y,10,labels[i],muted)
            local tally=g.fire[role]
            right(1313,y,10,tally and fmt("%d / %d",tally.hits,tally.shots) or "--",white)
            for s,team in ipairs(g.teams) do
                local count=0
                for _,u in ipairs(team.units) do
                    if u.n>0 and u.role==role and not (u.aircraft and u.aircraft.lost) then count=count+1 end
                end
                right(1298+s*58,y,12,tostring(count),colors[s])
            end
        end
    end
    rect(1146,592,268,1,0x2b4051)
    if selected then
        text(1146,603,10,"VISIBILITY",muted)
        right(1414,603,10,visibility(g,selected),white)
        text(1146,625,10,"SUPPLY",muted)
        right(1414,625,10,supply(selected,person),selected.isolated>0 and gold or white)
    else
        text(1146,613,11,"PROPERTY DAMAGE",muted)
        right(1414,611,14,money(g.damage),white)
    end
    rect(1146,647,268,1,0x2b4051)
    text(1146,666,11,"FIELD LOG",white)
    for i,event in ipairs(g.log) do
        local y=694+(i-1)*24
        text(1146,y,10,fmt("%03d",event.turn),muted)
        text(1188,y-1,11,event.text,colors[event.side] or white)
    end
end

local function timeline(g)
    local stats=g.stats
    local n=stats.count
    local x,y=750,740
    rect(x,y,354,92,ink,240)
    text(x+12,y+10,9,fmt("STEP  %ds",g.seconds),0x6ad9e2)
    text(x+115,y+10,9,fmt("TEMP  %d/100",g.temperature),gold)
    right(x+342,y+10,9,n>0 and fmt("AVG  %.1fs",stats.elapsed/n) or "AVG  --",white)
    line(x+12,y+66,x+342,y+66,muted,115)
    local scale=60
    for i=math.max(1,n-110),n do
        if stats.rows[i].seconds>60 then scale=600; break end
    end
    for i=math.max(2,n-109),n do
        local a,b=stats.rows[i-1],stats.rows[i]
        local xx=x+342-3*(n-i)
        line(xx-3,y+66-a.seconds*36/scale,xx,y+66-b.seconds*36/scale,0x6ad9e2,245,1.5)
        line(xx-3,y+66-a.temperature*0.36,xx,y+66-b.temperature*0.36,gold,240,1.5)
    end
    text(x+12,y+74,8,fmt("LAST %d TURNS  /  0-%ds",math.min(111,n),scale),muted)
    right(x+342,y+74,8,fmt("%d / %d REQUEST 10s OR LESS",g.urgent or 0,g.voters or 0),muted)
end

-- A pinned group shows its side's original survey. The closest estimate
-- under the pointer takes precedence over the highest-confidence lead.
local function survey(team,z,mx,my)
    local area=team.hq.survey
    if not area or z>=16 then return end
    local x,y,w,h=area.x,area.y,area.w,area.h
    local c=colors[team.side]
    rect(x,y,w,h,c,19)
    line(x,y,x+w,y,c,180)
    line(x+w,y,x+w,y+h,c,180)
    line(x,y+h,x+w,y+h,c,180)
    line(x,y,x,y+h,c,180)
    for _,dx in ipairs({0,w}) do
        for _,dy in ipairs({0,h}) do
            local a,b=x+dx,y+dy
            line(a,b,a+(dx==0 and 14 or -14)/z,b,gold,250,2/z)
            line(a,b,a,b+(dy==0 and 14 or -14)/z,gold,250,2/z)
        end
    end
    local nearest,lead,best=nil,team.hq.lead,18/z
    for _,r in ipairs(area.reports) do
        local d=mx and T.dist(mx,my,r.x,r.y)
        if d and d<best then nearest,best=r,d end
        if not lead or (r.score or r.confidence)>(lead.score or lead.confidence) then lead=r end
        circle(r.x,r.y,r.radius,gold,130)
        rect(r.x-1.5/z,r.y-1.5/z,3/z,3/z,gold,230)
    end
    local selected=nearest or lead
    local a,b=selected.x,selected.y
    local x0,y0,x1,y1=gfx.viewport()
    if a>=x0 and b>=y0 and a<=x1 and b<=y1 then
        local dx=(a>(x0+x1)/2 and -1 or 1)/z
        local dy=(b>(y0+y1)/2 and -1 or 1)/z
        circle(a,b,selected.radius,gold,255)
        circle(a,b,16/z,gold,255)
        line(a+11*dx,b+11*dy,a+38*dx,b+38*dy,gold,255,1.5/z)
        local left=a+38*dx-(dx<0 and 85/z or 0)
        rect(left,b+38*dy-10/z,85/z,20/z,ink,248)
        text(left+7/z,b+38*dy-5/z,9,fmt("%s  %.0f%%",selected.kind:upper(),
            100*(selected.score or selected.confidence)),gold)
    end
    return selected
end

function V.draw(g,t,paused,rate,zoom,mx,my,pinned,follow)
    local elapsed=g.active and t*g.seconds or 0
    local time=g.time+elapsed
    gfx.world(true)
    map.draw(g,colors,zoom,elapsed)
    if pinned then objective(g,pinned.group,t,zoom,time) end
    local hover=markers.draw(g,t,zoom,mx,my,pinned,colors)
    local estimate=pinned and survey(g.teams[pinned.group.side],zoom,mx,my)
    hover=effects(g,t,zoom,time,mx,my) or hover
    local selected=pinned or hover
    gfx.world(false)
    local u,p=selected and selected.group,selected and selected.person
    header(g,paused,rate,selected,follow,math.floor(time+1e-7))
    report(g,u,p,time,elapsed,t)
    timeline(g)
    local km=zoom<2 and 50 or zoom<5 and 20 or zoom<10 and 10 or zoom<20 and 5 or zoom<50 and 2 or zoom<100 and 1 or zoom<350 and 0.25 or 0.05
    local length=km*zoom/T.km
    rect(16,785,length+30,47,ink,230)
    text(30,795,10,km>=1 and km.." km" or fmt("%d m",km*1000),white)
    rect(30,814,length,4,white)
    rect(30+length/2,814,length/2-1,3,muted)
    rect(16,752,111,29,ink,230)
    rect(30,761,11,11,0x37835b)
    text(50,762,9,"WOODS",white)
    if estimate then
        rect(16,689,266,59,ink,240)
        text(30,701,10,fmt("%s INTEL   /   1/8 SURVEY",pinned.group.side==1 and "RED" or "BLUE"),gold)
        text(30,723,10,fmt("%s   %.0f%% confidence   +/- %.1f km",estimate.kind,
            100*(estimate.score or estimate.confidence),estimate.radius*T.km),white)
    end
    rect(0,848,1440,52,ink)
    text(24,869,10,"Wheel  Zoom    Drag  Pan    0  Reset    F  Follow",white)
    text(425,869,10,"Space  Pause    1-4  Speed    Tab  Fast march    N  Next    M  Sound",white)
    right(1414,869,10,fmt("%s   %.1fx     /     ESC   Exit",follow and pinned and "FOLLOW" or zoom<2 and "SECTOR" or zoom<6 and "GROUP" or "PATROL",zoom),gold)
    if g.result and t==1 then
        rect(396,99,328,66,ink)
        text(416,113,18,g.result:upper(),white)
        text(416,142,10,g.reason.."    /    N   Next map",gold)
    end
    return hover
end

return V
