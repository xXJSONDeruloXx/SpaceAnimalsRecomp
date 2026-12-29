local dir=os.getenv('FLIGHT_DIR')..'/'
local log=assert(io.open(dir..'evidence/arenas.txt','w'))
client.SetSoundOn(false)
client.speedmode(800)
memory.usememorydomain('RDRAM')
local r,w=memory.read_u32_be,memory.write_u32_be
local function f(a)return memory.readfloat(a,true)end
for _,stage in ipairs({'corneria','sector_y'}) do
    savestate.load(dir..stage..'.State')
    local previous=-1
    for i=1,15000 do
        local p=r(0x178280)-0x80000000
        if p<0 or p>0x3ff000 or r(0x177834)~=7 then break end
        local state=r(p+0x1c8)
        if state==9 and previous==3 then savestate.save(dir..stage..'-transition.State') end
        if state~=previous or i%1000==0 then
            log:write(stage,' ',i,' state ',state,' scroll ',r(0x177880),' rail ',f(0x177d20),' xyz ',-f(p+0x7c),' ',-f(p+0x74),' ',f(p+0x78),'\n')
            log:flush()
            previous=state
        end
        if state==3 and r(0x177880)==1 then
            savestate.save(dir..stage..'-arena.State')
            log:write('arena ',stage,' ',memory.read_u16_be(0x16f112),'\n');log:flush()
            break
        end
        if state==3 then w(p+0x264,255) end
        joypad.set({A=i%8<4,Start=false},1)
        emu.frameadvance()
    end
end
log:close()
client.exit()
