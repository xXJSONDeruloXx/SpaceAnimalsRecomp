local name=os.getenv('FLIGHT_CHANNEL')
local base=os.getenv('FLIGHT_DIR')..'/'
local log=assert(io.open(base..'hawk.log','w'))
local function note(s) log:write(s,'\n'); log:flush() end
local r,w=memory.read_u32_be,memory.write_u32_be
local f=function(a) return memory.readfloat(a,true) end
local function wf(a,x) memory.writefloat(a,x,true) end
local combat
local function read()
    local msg=comm.mmfRead(name..'In',256)
    if not combat and msg:find('COMBAT',1,true) then combat=dofile(base..'combat.lua');note('combat channel ready') end
    local m={}
    for n in msg:gmatch('[-%d%.]+') do m[#m+1]=tonumber(n) end
    if #m==23 and m[1]==m[23] then return m end
end
local scenes={[0]='corneria',[1]='meteo',[2]='sector_x',[3]='area_6',[5]='sector_y',
    [14]='fortuna',[16]='katina',[17]='bolse',[18]='sector_z',[19]='venom_2',[9]='andross',
    [6]='venom_1',[7]='solar',[8]='zoness',[11]='macbeth',[12]='titania',[13]='aquas'}
local tick,session,speed,lastMode,lastFrame=0,-1,100,false,-1
local startFrame,origin,cutFrame,lastClock,lastTarget,introVI,wolfSeen
local introLength={[0]=3345,[1]=1704,[2]=684,[3]=1082,[5]=1220,[6]=602,[7]=1260,[8]=542,
    [11]=526,[12]=1202,[13]=1635,[14]=528,[16]=522,[17]=542,[18]=1602,[19]=420}
local paused=false
local arrival={[0]=506,[1]=480,[5]=480,[7]=400,[13]=224,[18]=440}
local function wait()
    if not paused then client.pause();paused=true end
    emu.yield()
end
local function advance()
    if paused then client.unpause();paused=false end
    emu.frameadvance()
end
local function pace(n)
    if n~=speed then client.speedmode(n);speed=n end
end
local function sound(on)
    if on~=lastMode then client.SetSoundOn(on);lastMode=on end
end
local function step(m)
    if not m or not scenes[m[3]] then sound(false);wait();return end
    local id,level,on,target=m[2],m[3],m[4]%2==1,m[5]
    local intro=m[4]%4>=2
    local bossArena=m[4]%8>=4
    local wolf=level==19 and m[4]%16>=8
    local dive=level==19 and m[4]>=32
    local transition=(level==0 or level==5) and m[4]>=16
    if session~=id then
        if level~=19 or m[20]<245 then wolfSeen=false end
        if wolf then wolfSeen=true end
        session=id
        note('load '..scenes[level]..' session '..id)
        local suffix=dive and '-dive' or transition and '-transition' or wolf and '-wolf' or intro and arrival[level] and '-arrival' or intro and '-intro' or bossArena and '-arena' or
            (level==19 and (wolfSeen or m[20]>=400)) and '-fight' or ''
        note('entry '..scenes[level]..suffix)
        savestate.load(base..scenes[level]..suffix..'.State')
        memory.usememorydomain('RDRAM')
        assert(r(0x178234)==level and r(0x177834)==7 and r(0x177854)==2,'wrong state')
        lastFrame=-1
        cutFrame=nil
        lastClock=nil
        startFrame=r(0x177db0)
        origin=m[20]
        introVI=0
    end
    local p=r(0x178280)-0x80000000
    if p<0 or p>0x3ff000 or r(0x177834)~=7 or r(0x178234)~=level then sound(false);wait();return end
    if intro then
        local length=dive and 288 or transition and 484 or wolf and 600 or arrival[level] or introLength[level]
        local offset=(dive or wolf or transition) and origin or 0
        if not length or r(p+0x1c8)~=(dive and 7 or transition and 9 or wolf and 0 or 2) or target<=0 then sound(false);wait();return end
        local lag=math.floor((m[20]-offset)*length/target)-introVI
        if lag<0 then wait();return end
        pace(lag>10 and 600 or math.max(50,math.floor(50*length/target)))
        if lag<=10 and introVI%2==0 then
            tick=tick+1
            comm.mmfSetFilename(name..(tick%2==0 and 'A' or 'B'))
            local size=comm.mmfScreenshot()
            local msg=string.format('%d %d %d 2 0 0 0 0 0 0 0 0 0 0 0 %d 0 0 0 0 %d',
                id,tick,size,offset+math.floor(introVI*target/length),tick)
            comm.mmfWrite(name..'Out',msg..string.rep(' ',256-#msg))
        end
        sound(on and os.getenv('FLIGHT_TEST')==nil)
        joypad.set({Start=false,A=false},1)
        introVI=introVI+1
        advance();return
    end
    local z=f(0x177d20)
    local delta=target-z
    local state=r(p+0x1c8)
    local arena=level>=14 or bossArena
    local frame=r(0x177db0)
    local elapsed=frame-startFrame
    local lag=m[20]-origin-elapsed
    if not arena and lastClock==m[20] and lastTarget==target and math.abs(delta)<25 then
        sound(on and os.getenv('FLIGHT_TEST')==nil)
        wait();return
    end
    if arena then delta=40*lag end
    if state~=3 then
        sound(false)
        if (state==0 and arena) or state==5 or state==9 or state==10 or state==11 or state==8 then
            if not cutFrame then cutFrame=m[20]*2 end
            if m[20]*2>=cutFrame then cutFrame=cutFrame+1;pace(100);advance() else wait() end
        else wait() end
        return
    end
    cutFrame=nil
    if arena~=(r(0x177880)==1) then sound(false);wait();return end
    if delta< -25 then sound(on and os.getenv('FLIGHT_TEST')==nil);wait();return end
    pace(delta>150 and 400 or (delta>55 and 150 or 100))
    local function down(bit) return math.floor(m[17]/2^bit)%2==1 end
    joypad.set({A=down(0),B=down(1),Z=down(6),R=down(7),['C Left']=down(2),
        ['C Down']=down(3),['C Right']=down(9),Start=false},1)
    joypad.setanalog({['X Axis']=math.floor(m[18]*80/32767),['Y Axis']=math.floor(m[19]*80/32767)},1)
    if not on then
        w(p+0x264,m[8]);w(0x161a98,m[9]);w(0x161aa8,m[10]);w(0x177da0,m[11])
        memory.write_u8(0x161a90,m[12]);memory.write_u16_be(0x161aa0,m[13])
        for i=1,3 do w(0x1778b0+i*4,m[13+i]) end
        -- Right steering decreases the remake's Y coordinate and increases N64 X.
        wf(p+0x74,-m[6])
        if level~=11 and level~=12 then wf(p+0x78,m[7]) end
        if arena then
            wf(p+0x7c,-m[21]);wf(p+0x138,-m[21])
            if m[22]>=-360 and m[22]<=360 then wf(p+0x114,(m[22]-f(p+0xe8)+180)%360-180) end
        end
    end
    sound(on and os.getenv('FLIGHT_TEST')==nil)
    if frame~=lastFrame then
        tick=tick+1
        if combat then combat(session,tick,on) end
        local size=0
        if math.abs(delta)<150 or (on and tick%3==0) then
            comm.mmfSetFilename(name..(tick%2==0 and 'A' or 'B'))
            size=comm.mmfScreenshot()
        end
        local msg=string.format('%d %d %d %d %.2f %.2f %.2f %d %d %d %d %d %d %d %d %d %.2f %d %d %d %d',
            id,tick,size,state,z,-f(p+0x74),f(p+0x78),r(p+0x264),r(0x161a98),r(0x161aa8),r(0x177da0),
            memory.read_u8(0x161a90),memory.read_s32_be(0x1778b4),memory.read_s32_be(0x1778b8),memory.read_s32_be(0x1778bc),
            origin+elapsed,-f(p+0x7c),r(0x17827c),r(0x177930),r(0x177848),tick)
        comm.mmfWrite(name..'Out',msg..string.rep(' ',256-#msg))
        if tick%30==1 then
            note(msg)
            if os.getenv('FLIGHT_TEST') then
                for i=0,63 do
                    local boss=i>=60
                    local a=boss and 0x16f110+(i-60)*0x408 or 0x163fe0+i*0x2f4
                    local hp=memory.read_s16_be(a+(boss and 0x60 or 0xce))
                    if memory.read_u8(a)==2 and (hp>0 or boss) then
                        log:write(string.format('object %d %d %d %d hp=%d xyz=%.1f %.1f %.1f\n',origin+elapsed,
                            i,memory.read_u16_be(a+2),memory.read_s16_be(a+(boss and 0x4e or 0xb4)),hp,-f(a+12),-f(a+4),f(a+8)))
                    end
                end
            end
        end
        lastFrame=frame
        lastClock=m[20];lastTarget=target
    end
    advance()
end
local function run()
    memory.usememorydomain('RDRAM')
    client.SetSoundOn(false)
    note('ready')
    while true do
        local m=read()
        if m and m[3]==-2 then client.exit();return end
        step(m)
    end
end
local ok,err=pcall(run)
if not ok then note(tostring(err));client.exit() end
