-- New contacts come exclusively from the positions at a completed turn.
local T=require "terrain"
local V=require "vehicles"
local S=require "supply"
local A={radius=100}
local function infantry(u) return u.role=="foot" or u.role=="ops" end

local function radio(g,u,truck)
    local responder,nearest=nil,math.huge
    for _,v in ipairs(g.teams[u.side].units) do
        if v~=u and infantry(v) and v.n>0 and not v.dug and not v.disabled
            and not v.contact and not v.support and not v.site then
            local d=T.dist(truck.x,truck.y,v.x,v.y)
            if d<nearest then responder,nearest=v,d end
        end
    end
    if responder then
        responder.support={x=truck.x,y=truck.y,untilTime=g.time+1800}
        g:report(string.format("%02d calls group %02d",u.id,responder.id),u.side)
    end
end

function A.observe(g)
    for _,team in ipairs(g.teams) do
        for _,u in ipairs(team.units) do
            u.contact=nil
            if u.vehicle then u.vehicle.gap=math.huge end
        end
    end
    for side,team in ipairs(g.teams) do
        for _,u in ipairs(team.units) do
            if infantry(u) and u.n>0 and not u.disabled then
                for _,truck in ipairs(g.teams[3-side].units) do
                    local v=truck.vehicle
                    if v and truck.n>0 and T.dist2(truck.x,truck.y,u.x,u.y)<T.units(4000)^2 then
                        local closest,observer,visible=math.huge
                        for _,p in ipairs(u.people) do
                            if p.alive then
                                local d=T.dist(p.x,p.y,truck.x,truck.y)*T.metres
                                v.gap=math.min(v.gap,d)
                                if d<A.radius and d<closest then
                                    local sight=T.sight(g.map,p,truck)
                                    if sight or truck.moving then
                                        closest,observer,visible=d,p,sight
                                    end
                                end
                            end
                        end
                        if observer then
                            truck.spotted,truck.source=true,"infantry"
                            if not u.contact or closest<u.contact.distance then
                                u.contact={target=truck,person=observer,visible=visible,distance=closest}
                            end
                            if not v.threat or v.threat.untilTime<=g.time then
                                v.threat={x=observer.x,y=observer.y,untilTime=g.time+75,
                                    flee=g.rand()<0.85}
                                g:report(string.format("%02d detects truck %02d",u.id,truck.id),side)
                            end
                        end
                    end
                end
            end
        end
    end
end

function A.order(g,u,team,cost)
    local v=u.vehicle
    if v then
        if not V.canDrive(u,g.time) then return {action="immobile"} end
        local h=v.threat
        if h and h.flee and h.untilTime>g.time then
            local dx,dy=u.x-h.x,u.y-h.y
            local d=T.dist(0,0,dx,dy)
            if d<1e-8 then dx,dy,d=u.side==1 and -1 or 1,0,1 end
            return {action="evade",x=u.x+dx/d*T.units(1200),y=u.y+dy/d*T.units(1200)}
        end
    end
    local c=u.contact
    if c and c.target.n>0 then
        if c.visible and g.time>=u.ready and S.consume(team,u,cost) then
            return {fire=c.target,observer=c.person}
        end
        if (u.radioReady or 0)<=g.time then
            u.radioReady=g.time+600
            radio(g,u,c.target)
            return {action="radio"}
        end
        if not u.dug and c.distance>30 then
            return {action="approach",x=c.target.x,y=c.target.y}
        end
    end
end
return A
