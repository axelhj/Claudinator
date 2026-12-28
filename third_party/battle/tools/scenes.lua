-- Print replay offsets for the current simulation without opening SDL.
package.path="lua/?.lua"
dofile("lua/main.lua")
local seed=tonumber(arg[1] or "42")
start(seed,0)
local events={}
print(finish(events))
local names={}
for name in pairs(events) do names[#names+1]=name end
table.sort(names,function(a,b)
    if events[a]==events[b] then return a<b end
    return events[a]<events[b]
end)
for _,name in ipairs(names) do
    print(string.format("%-18s ./build/debug/battle --seed %d --turn %d",name,seed,events[name]))
end
