-- From the project root, run luajit tools/balance.lua 500.
package.path="lua/?.lua"
-- Keep compiled paths across the seed sweep on LuaJIT.
if jit and jit.opt then jit.opt.start("maxtrace=4000","maxmcode=8192") end
local B=require "battle"
local T=require "terrain"
local trials=tonumber(arg[1] or "500")
assert(T.integer(trials,1,100000),"expected a positive number of matches")
local outcomes,causes,rivers={},{},{}
local fire={}
local aviation={{sorties=0,lost=0,fuel=0,payload=0},{sorties=0,lost=0,fuel=0,payload=0}}
local steps,broke,first,firstLost=0,0,0,0
local seconds,temperature,peak=0,0,0
for seed=1,trials do
    local game=B.new(seed)
    while not game.result do
        assert(game.time<2000000,"stalled match, seed "..seed)
        B.step(game)
    end
    steps=steps+game.turn
    seconds=seconds+game.stats.elapsed
    temperature=temperature+game.stats.sum
    peak=math.max(peak,game.stats.peak)
    for side,team in ipairs(game.teams) do
        local row=aviation[side]
        row.sorties=row.sorties+team.aircraft.sorties
        if team.aircraft.lost then row.lost=row.lost+1 end
        row.fuel=row.fuel+team.ledger.fuel
        row.payload=row.payload+team.ledger.payload
    end
    for role,counts in pairs(game.fire) do
        local row=fire[role] or {shots=0,hits=0}
        row.shots=row.shots+counts.shots
        row.hits=row.hits+counts.hits
        fire[role]=row
    end
    outcomes[game.result]=(outcomes[game.result] or 0)+1
    causes[game.reason]=(causes[game.reason] or 0)+1
    local r=game.map.depth
    local row=rivers[r] or {wins=0,total=0}
    row.total=row.total+1
    if game.result=="Red wins" then row.wins=row.wins+1 end
    rivers[r]=row
    local a,b=game.teams[1].broke or math.huge,game.teams[2].broke or math.huge
    if a<math.huge or b<math.huge then broke=broke+1 end
    if a~=b then
        first=first+1
        if game.result==(a<b and "Blue wins" or "Red wins") then firstLost=firstLost+1 end
    end
end
print(string.format("%d games, %.1f turns per match",trials,steps/trials))
print(string.format("%d shared turns, %.2fs mean duration, %.2f mean temperature, %d peak",
    steps,seconds/steps,temperature/steps,peak))
for _,k in ipairs({"Red wins","Blue wins","Draw"}) do
    print(string.format("%-15s %4d  %5.1f%%",k,outcomes[k] or 0,100*(outcomes[k] or 0)/trials))
end
for k,v in pairs(causes) do print(k,v) end
for depth=0,3 do
    local row=rivers[depth]
    if row then print(string.format("River %d: Red %d/%d",depth,row.wins,row.total)) end
end
print(string.format("%d bankrupt matches, first bankrupt side lost %d/%d",broke,firstLost,first))
for side,row in ipairs(aviation) do
    print(string.format("%s aircraft | %d sorties | %d lost | mean fuel $%.0f and payload $%.0f per match",
        side==1 and "Red" or "Blue",row.sorties,row.lost,row.fuel/trials,row.payload/trials))
end
for _,role in ipairs({"foot","armor","tube","drone","plane","aa","ops"}) do
    local row=fire[role]
    if row then
        print(string.format("%-6s %d hits / %d attempts, %.1f%%",role,row.hits,row.shots,100*row.hits/row.shots))
    end
end
