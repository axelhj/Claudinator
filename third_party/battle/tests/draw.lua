assert(not pcall(gfx.circle,0,0,-1,0))
assert(not pcall(gfx.text,0,0,11,string.rep("x",257),0))
assert(not pcall(gfx.line,0/0,0,20,20,0))
assert(not pcall(gfx.rect,0,0,10,10,0x1000000))
assert(not pcall(gfx.line,0,0,20,20,0,256))

gfx.world(true)
local calls=0
local function terrain()
    calls=calls+1
    gfx.rect(0,0,1120,776,0x112233)
end
assert(not pcall(gfx.backdrop,0,terrain))
assert(not pcall(gfx.backdrop,1,42))
gfx.backdrop(2147483645,terrain)
gfx.backdrop(2147483645,terrain)
assert(calls==1)
gfx.backdrop(2147483646,terrain)
assert(calls==2)
assert(not pcall(gfx.backdrop,42,function() error("bad map") end))
gfx.backdrop(2147483646,terrain)
assert(calls==3)
gfx.world(false)
