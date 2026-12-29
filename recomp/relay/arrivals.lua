local dir=os.getenv('FLIGHT_DIR')..'/'
local log=assert(io.open(dir..'evidence/arrivals.txt','w'))
client.SetSoundOn(false)
client.speedmode(800)
memory.usememorydomain('RDRAM')
local r=memory.read_u32_be
for _,row in ipairs({{'corneria',3345,506},{'sector_y',1220,480},{'meteo',1704,480},
        {'solar',1260,400},{'aquas',1635,224},{'sector_z',1602,440}}) do
    local level,total,tail=table.unpack(row)
    savestate.load(dir..level..'-intro.State')
    for i=0,total+10 do
        local p=r(0x178280)-0x80000000
        if r(p+0x1c8)~=2 then
            log:write(level,' remaining ',i-total+tail,' state ',r(p+0x1c8),'\n')
            log:flush()
            break
        end
        if i==total-tail then savestate.save(dir..level..'-arrival.State') end
        joypad.set({A=false,Start=false},1)
        emu.frameadvance()
    end
end
log:close()
client.exit()
