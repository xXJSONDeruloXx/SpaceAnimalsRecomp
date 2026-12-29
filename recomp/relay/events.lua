local dir=os.getenv('FLIGHT_DIR')..'/'
local log=assert(io.open(dir..'evidence/events.txt','w'))
client.SetSoundOn(false)
client.speedmode(800)
memory.usememorydomain('RDRAM')
local r,w=memory.read_u32_be,memory.write_u32_be
for _,level in ipairs({'venom_2','andross','fortuna','sector_z','bolse','katina'}) do
    if os.getenv('EXTRA') and level=='fortuna' then break end
    savestate.load(dir..level..'.State')
    local last=-1
    local cut
    for i=1,5000 do
        local p=r(0x178280)-0x80000000
        if p<0 or p>0x3ff000 or r(0x177834)~=7 then break end
        local state=r(p+0x1c8)
        if state~=last or i%500==0 then
            log:write(level,' ',i,' state ',state,' scroll ',r(0x177880),' rail ',memory.readfloat(0x177d20,true),' actors ',memory.read_s16_be(0x163fe0+0xb8),' wolf ',memory.read_u8(0x163fe0+4*0x2f4),' boss ',memory.read_u16_be(0x16f112),'\n');log:flush()
            last=state
        end
        if level=='venom_2' then
            if state~=3 and not cut then
                savestate.save(dir..'venom_2-wolf.State')
                cut=i
            elseif cut and state==3 then
                savestate.save(dir..'venom_2-fight.State')
                log:write('duration ',i-cut,'\n');log:flush()
                break
            end
        end
        if state==3 then
            w(p+0x264,255)
            if level~='andross' then memory.writefloat(p+0x7c,3000,true);memory.writefloat(p+0x74,500,true) end
        end
        joypad.set({Start=false,A=false},1)
        emu.frameadvance()
        if level=='andross' and i>800 then break end
    end
end
log:close()
client.exit()
