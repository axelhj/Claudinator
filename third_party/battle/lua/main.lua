if jit and jit.opt then jit.opt.start("maxtrace=8000","maxmcode=16384") end
local B=require "battle"
local T=require "terrain"
local motion=require "motion"
local Air=require "aircraft"
local game,shown,elapsed,pinned,sounded
local speeds={[1]=1,[2]=60,[3]=300,[4]=1200}
local triggers={foot=2,ops=2,aa=2,tube=4,armor=4,plane=16}

local spare,history

local function selection()
    if not pinned then return end
    local u=shown.teams[pinned.side].units[pinned.id]
    if pinned.launch then
        if not u.flight or u.flight.launch~=pinned.launch then
            pinned=nil
            return
        end
        return {group=u,flight=u.flight}
    end
    return {group=u,person=u.people[pinned.person]}
end

local function audio(state,t,trigger)
    for _,f in ipairs(state.flights) do
        if f.launch==state.time then trigger(8) end
    end
    for _,p in ipairs(state.impacts) do if p.hit then trigger(1) end end
    for i,shot in ipairs(state.shots) do
        local progress=t-(i%4)*0.07
        if progress>=0 then trigger(triggers[shot.role]) end
        if progress>=1/1.7 and shot.heavy and shot.hit then trigger(1) end
    end
end

function start(seed,turn)
    assert(T.integer(turn,0,1000000),"invalid starting turn")
    pinned,elapsed,sounded=nil,0,{}
    spare,history=nil,nil
    game=B.new(seed)
    for _=1,turn do
        if game.result then break end
        B.step(game)
    end
    shown=game
end

local function speed(rate,state)
    if rate>4 then
        local quiet=#state.flights==0 and #state.shots==0 and #state.impacts==0
            and not state.teams[1].aircraft.route and not state.teams[2].aircraft.route
            and state.temperature<10 and state.seconds>10
        if quiet then return 6000 end
        rate=rate-4
    end
    -- Give short decisions and visible effects at least half a second on Auto.
    if rate==3 and (state.seconds<=10 or #state.shots>0 or #state.impacts>0) then
        return math.min(speeds[3],state.seconds*2)
    end
    return speeds[rate]
end

-- Advance every interval and deliver cues in order. Only the interval
-- that survives this frame needs a snapshot, curves and one-turn lookahead.
local function nextTurn(dt,rate,trigger)
    local prev=shown~=game and shown or nil
    while not game.result do
        if not game.active then B.begin(game) end
        sounded={}
        local duration=game.seconds/speed(rate,game)
        if dt<duration then
            local visible=motion.snapshot(game,spare)
            if shown~=game then spare=shown end
            shown=visible
            B.complete(game)
            if not game.result then B.begin(game) end
            motion.connect(shown,prev,game.active and game or nil)
            return dt
        end
        audio(game,1,trigger)
        history=motion.history(game,prev,history)
        prev=history
        B.complete(game)
        dt=dt-duration
    end
    shown=game
    return 0
end

function frame(dt,rate,paused,zoom,mx,my,selectGroup,follow)
    assert(dt>=0 and dt<=1 and T.integer(rate,1,8),"invalid frame time")
    local cues,played=0,{}
    local function trigger(bit)
        if not sounded[bit] and not played[bit] then cues=cues+bit; played[bit]=true end
        sounded[bit]=true
    end
    if not paused and dt>0 and not shown.result then
        if not shown.active then dt=nextTurn(dt,rate,trigger) end
        while dt>0 and not shown.result do
            local scale=speed(rate,shown)
            local remaining=(shown.seconds-elapsed)/scale
            local portion=math.min(remaining,dt)
            elapsed=elapsed+portion*scale
            dt=dt-portion
            audio(shown,elapsed/shown.seconds,trigger)
            if portion>=remaining then
                elapsed=0
                dt=nextTurn(dt,rate,trigger)
            end
        end
    end
    local t=shown.active and elapsed/shown.seconds or 1
    local view=require "view"
    local selected=selection()
    if follow and selected then
        local x,y
        if selected.flight then x,y=motion.drone(selected.flight,shown.time+elapsed)
        elseif selected.group.aircraft then x,y=Air.position(selected.group.aircraft,shown.time+elapsed)
        else x,y=view.position(selected.person or selected.group,t) end
        local dx,dy=gfx.center(x,y)
        mx,my=mx+dx,my+dy
    end
    local hover=view.draw(shown,t,paused,speed(rate,shown),zoom,mx,my,selected,follow)
    if selectGroup then
        if not hover or (selected and selected.group==hover.group and selected.person==hover.person
            and selected.flight==hover.flight) then
            pinned=nil
        else
            pinned={side=hover.group.side,id=hover.group.id,person=hover.person and hover.person.id,
                launch=hover.flight and hover.flight.launch}
        end
    end
    -- Keep close movement and effects smooth. A quiet sector moves less
    -- than one screen pixel per second at real time.
    local quiet=rate==1 and zoom<16 and #shown.shots==0 and #shown.impacts==0
        and #shown.flights==0 and not shown.teams[1].aircraft.route and not shown.teams[2].aircraft.route
    local fps=(paused or shown.result) and 0 or quiet and (zoom<3 and 1 or 6) or 30
    return cues>0 and cues or nil,fps
end

-- A headless replay may collect seek points without tying tests to specific
-- turn numbers. A shot is shown during its turn, a launch at its boundary.
local function recordScenes(events,g)
    for _,shot in ipairs(g.shots) do
        local key=shot.heavy and shot.hit and "impact" or nil
        if key and not events[key] then events[key]=g.turn-1 end
        if not events[shot.role] then events[shot.role]=g.turn-1 end
    end
    for _,f in ipairs(g.flights) do
        if f.launch==g.time and not events.drone then events.drone=g.turn end
    end
    for _,team in ipairs(g.teams) do
        local path=team.aircraft.route
        if path and path.start==g.time-g.seconds then
            local key="takeoff_"..path.fix.source
            if not events[key] then events[key]=g.turn-1 end
        end
    end
end

function finish(events)
    while not game.result do
        assert(game.time<2000000,"match exceeded time limit")
        B.step(game)
        if events then recordScenes(events,game) end
    end
    shown=game
    local stats=game.stats
    return string.format("Seed %d | Turn %d | %s (%s) | Red %d ($%d) | Blue %d ($%d) | Damage $%d | Avg step %.2fs (%d-%ds) | Avg temp %.2f (peak %d)",
        game.seed,game.turn,game.result,game.reason,B.total(game.teams[1]),game.teams[1].cash,
        B.total(game.teams[2]),game.teams[2].cash,game.damage,
        stats.elapsed/stats.count,stats.min,stats.max,stats.sum/stats.count,stats.peak)
end
