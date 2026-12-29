local dir=os.getenv('FLIGHT_DIR')..'/'
local log=assert(io.open(dir..'evidence/final-check.txt','w'))
client.SetSoundOn(false)
client.speedmode(800)
memory.usememorydomain('RDRAM')
local r,w=memory.read_u32_be,memory.write_u32_be
savestate.load(dir..'evidence/andross-paused.State')
for i=1,2400 do
    local p=r(0x178280)-0x80000000
    if p<0 or p>0x3ff000 or r(0x177834)~=7 then break end
    if i%200==1 or i==40 or i==2400 then
        log:write(i,' clock ',r(0x177db0),' state ',r(p+0x1c8),' mode ',r(0x177880),' z ',memory.readfloat(0x177d20,true),
            ' hp ',r(p+0x264),' x ',memory.readfloat(p+0x74,true),' boss ',memory.read_u16_be(0x16f112),'\n');log:flush()
        if i==401 or i==1601 then client.screenshot(dir..'andross'..i..'.png') end
    end
    if r(0x177db0)>6 and i<200 and not saved and r(0x177854)==2 and r(p+0x1c8)==3 then
        savestate.save(dir..'andross-playing.State')
        saved=true
    end
    joypad.set({A=i%6<3,Start=i>55 and i<63},1)
    joypad.setanalog({['X Axis']=i%400>200 and 20 or -20,['Y Axis']=0},1)
    emu.frameadvance()
end
log:close()
client.exit()
