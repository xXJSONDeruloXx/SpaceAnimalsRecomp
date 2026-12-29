local dir=os.getenv('FLIGHT_DIR')..'/'
local log=assert(io.open(dir..'evidence/replay-hits.txt','w'))
client.SetSoundOn(false)
client.speedmode(700)
memory.usememorydomain('RDRAM')
local h=memory.read_s16_be
local wire=''
local rows
local env=setmetatable({comm={mmfRead=function()return wire end,mmfWrite=function(_,v) rows=v end}},{__index=_G})
local function replay()
    local combat=assert(loadfile(dir..'combat.lua','t',env))()
    savestate.load(dir..'corneria-arena.State')
    for i=1,250 do
        if i==120 then wire='7 119\n60 292 0 130 0 0 0 120 0\nEND 119' end
        combat(7,i,false)
        if i==119 or i==120 or i==125 or i==250 then
            log:write(i,' ',rows:match('60 292 [^\n]+') or 'missing','\n')
            log:flush()
        end
        emu.frameadvance()
    end
    assert(h(0x16f110+0xc2)==120)
    savestate.load(dir..'corneria.State')
    local victim,initial
    for i=1,600 do
        combat(8,i,false)
        if not victim and i>100 then
            local actor=rows:match('\n(0 200 5 10 [^\n]+)')
            if actor then
                victim=0x163fe0
                initial=i
                wire='8 '..i..'\n'..actor:gsub(' (%-?%d+)$',' 0 %1')..'\nEND '..i
                log:write('queued ',wire,'\n')
            end
        end
        emu.frameadvance()
        if victim and i>initial and memory.read_u8(victim)==3 then
            log:write('dying ',i,' hp ',h(victim+0xce),'\n')
            assert(h(victim+0xce)<=0)
            return
        end
    end
    error('missing kill')
end
local ok,err=pcall(replay)
log:write(ok and 'PASS' or tostring(err),'\n');log:close()
client.exit()
