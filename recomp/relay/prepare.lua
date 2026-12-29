local base=os.getenv('FLIGHT_DIR')..'/'
local intros=os.getenv('INTROS')
local log=assert(io.open(base..(intros and 'intro.log' or 'prepare.log'),'w'))
local targets={
    {14,'fortuna',12,2},{16,'katina',6,2},{17,'bolse',2,5},{18,'sector_z',3,4},
    {19,'venom_2',13,6},{9,'andross',13,6},
    {0,'corneria',9,0},{5,'sector_y',5,1},
    {1,'meteo',0,1},{2,'sector_x',4,3},{3,'area_6',1,5},{7,'solar',14,3},
    {8,'zoness',8,3},{6,'venom_1',13,6},{11,'macbeth',7,4},{12,'titania',10,4},{13,'aquas',11,2}
}
client.SetSoundOn(false)
client.speedmode(800)
memory.usememorydomain('RDRAM')
local r,w=memory.read_u32_be,memory.write_u32_be
-- Begin with a clean boot and drive the original menus to the Corneria map.
if not os.getenv('EXTRA') and not intros then
for i=1,1500 do
    local press=(i-1)%32<5
    joypad.set({Start=press,A=press},1)
    emu.frameadvance()
end
assert(r(0x177834)==4,'Expected map screen')
savestate.save(base..'map.State')
end
for _,row in ipairs(targets) do
    if os.getenv('EXTRA') and not intros and row[1]==0 then break end
    local level,label,planet,mission=table.unpack(row)
    savestate.load(base..'map.State')
    local intro=false
    for i=1,6500 do
        local g=r(0x177834)
        if g==4 then w(0x178234,level) end
        if g==7 and r(0x177854)==2 then
            local a=r(0x178280)-0x80000000
            if not intro and a>0 and a<0x3ff000 and r(a+0x1c8)==2 then
                savestate.save(base..label..'-intro.State')
                intro=i
            end
            if a>=0 and a<0x3ff000 and r(a+0x1c8)==3 then
                if r(0x178234)==level then
                    w(0x177b48,mission);w(0x177b90+4*mission,planet)
                    if not intros then savestate.save(base..label..'.State') end
                    log:write('intro ',intro and i-intro or 0,' ')
                    log:write(label,' ',level,' frame ',i,' rail ',memory.readfloat(0x177d20,true),'\n');log:flush()
                end
                break
            end
        end
        if intros or level==0 or level==5 or level==9 then
            joypad.set({Start=g~=7 and i%32<5,A=g~=7 and i%32<5},1)
        else
            joypad.set({Start=i%30<4,A=i%30<4},1)
        end
        emu.frameadvance()
    end
end
log:close()
client.exit()
