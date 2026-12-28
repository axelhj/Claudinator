-- Run from the project root: luajit tools/benchmark.lua 42
-- An optional second argument selects a different Lua source directory.
package.path=(arg[2] or "lua").."/?.lua"
require "main"
local B=require "battle"
local seed=tonumber(arg[1] or "42")
local function measure(name,run)
    collectgarbage()
    local t=os.clock()
    local result,count=run()
    local seconds=os.clock()-t
    print(string.format("%-15s %7.3f CPU s  %5d turns  %5.2f ms/turn",
        name,seconds,count,1000*seconds/count))
    return result
end

-- Drive the actual frame loop with a fixed clock, excluding drawing and SDL.
local last
package.loaded.view={draw=function(g) last=g end}
local function play(rate)
    start(seed,0)
    repeat frame(1/30,rate,false,1) until last.result
    return finish(),last.turn
end

local reference=measure("headless",function()
    local game=B.new(seed)
    while not game.result do B.step(game) end
    return game,game.turn
end)
local function check(rate)
    local result,n=play(rate)
    assert(n==reference.turn and last.time==reference.time and last.damage==reference.damage
        and last.result==reference.result and last.reason==reference.reason)
    for i,team in ipairs(last.teams) do
        assert(team.total==reference.teams[i].total and team.cash==reference.teams[i].cash)
    end
    return result,n
end
local auto=measure("Auto",function() return check(3) end)
local fast=measure("Tab + Auto",function() return check(7) end)
assert(auto==fast)
print(fast)

-- Isolate Lua drawing overhead on a fixed camera with a warm terrain cache.
-- Count submitted primitives without including SDL or GPU time.
package.loaded.view=nil
local calls,zoom=0,1
local function count() calls=calls+1 end
gfx={line=count,rect=count,circle=count,text=count,band=count,
    world=function() end,backdrop=function() end,
    viewport=function()
        return 560-560/zoom,388-388/zoom,560+560/zoom,388+388/zoom
    end}
start(seed,37)
frame(1/30,3,false,1)
for _,z in ipairs({1,16,960}) do
    zoom=z
    for _=1,50 do frame(0,3,false,z) end
    calls=0
    collectgarbage()
    local t=os.clock()
    local frames=2000
    for _=1,frames do frame(0,3,false,z) end
    print(string.format("View %3dx       %7.3f ms/frame  %5d calls/frame",
        z,1000*(os.clock()-t)/frames,calls/frames))
end
