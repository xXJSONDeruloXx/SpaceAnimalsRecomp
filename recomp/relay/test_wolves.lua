local dir=os.getenv('FLIGHT_DIR')..'/'
local log=assert(io.open(dir..'evidence/pilot-test.txt','w'))
client.SetSoundOn(false)
client.speedmode(600)
savestate.load(dir..'venom_2-fight.State')
memory.usememorydomain('RDRAM')
local prev,exitStart,dive
for n=1,2600 do
    local p=memory.read_u32_be(0x178280)-0x80000000
    if p<0 or p>0x3ff000 or memory.read_u32_be(0x178234)~=19 then
        log:write('exit ',n,'\n')
        break
    end
    local state=memory.read_u32_be(p+0x1c8)
    if state==7 and not dive and memory.read_u32_be(p+0x1d0)==2 then
        dive=n
        log:write('dive ',n,'\n')
        savestate.save(dir..'venom_2-dive.State')
    end
    if state~=prev then
        log:write('scene ',n,' state ',state,'\n')
        if state~=3 and n>380 and not exitStart then
            savestate.save(dir..'venom_2-exit.State')
            exitStart=n
        end
        prev=state
    end
    if state==3 then memory.write_u32_be(p+0x264,255) end
    for i=4,7 do
        local a=0x163fe0+i*0x2f4
        if n%60==1 or n==82 then
            log:write(n,' ',i,' status ',memory.read_u8(a),' id ',memory.read_u16_be(a+2),' ai ',memory.read_u16_be(a+0xe4),' health ',memory.read_s16_be(a+0xce),' alive ',memory.read_u32_be(0x177cd0+4*(i-4)),'\n')
            log:flush()
        end
        if n==80+(i-4)*100 then
            memory.write_u16_be(a+0xd4,1)
            memory.write_u16_be(a+0xd6,100)
            memory.write_u8(a+0xd0,1)
        end
    end
    emu.frameadvance()
end
log:close()
client.exit()
