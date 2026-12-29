local dir=os.getenv('FLIGHT_DIR')..'/'
local log=assert(io.open(dir..'evidence/granga-parts.txt','w'))
client.SetSoundOn(false)
client.speedmode(600)
savestate.load(dir..'corneria-arena.State')
memory.usememorydomain('RDRAM')
local a=0x16f110
local h=memory.read_s16_be
assert(h(a+2)==292)
for i=1,520 do
    if i%20==1 then
        log:write(i,' state ',h(a+0x4e),' health')
        for k=24,29 do log:write(' ',h(a+0x88+2*k)) end
        log:write('\n');log:flush()
    end
    if i%40==20 and i<260 then
        memory.write_u16_be(a+0x66,math.floor(i/40))
        memory.write_u16_be(a+0x64,10)
        memory.write_u8(a+0x62,1)
    end
    joypad.set({Start=false,A=false},1)
    emu.frameadvance()
end
log:close()
client.exit()
