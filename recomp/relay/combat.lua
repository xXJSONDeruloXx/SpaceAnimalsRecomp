-- The emulator retains ownership of actor allocation and scripted transitions.
local name=os.getenv('FLIGHT_CHANNEL')
local half=memory.read_s16_be
local function float(a)return memory.readfloat(a,true)end
local function record(i)
    local boss=i>=60
    local a=boss and 0x16f110+(i-60)*0x408 or 0x163fe0+i*0x2f4
    local status=memory.read_u8(a)
    if status~=2 and status~=3 then return end
    local object=half(a+2)
    if i==60 and object==292 and status==2 then
        local core=half(a+0xc2)
        if core<=130 and core>=-130 then return a+0xc2,292,0,math.max(0,core),0,0,0 end
        return
    end
    if not boss and object==197 and i>=4 and i<=7 and half(a+0xe4)==i then
        local health=half(a+0xce)
        if status==3 and memory.read_u32_be(0x177cd0+(i-4)*4)==0 then health=0
        elseif status~=2 or health<1 or health>100 then return end
        return a+0xce,197,i,health,-float(a+12),-float(a+4),float(a+8)
    end
    if status==3 and not boss and object==200 and half(a+0xce)<=0 then
        return a+0xce,200,half(a+0xb4),0,-float(a+12),-float(a+4),float(a+8)
    end
    if status~=2 then return end
    if (boss and (object<292 or object>321)) or (not boss and object~=200) then return end
    local slot=a+(boss and 0x60 or 0xce)
    local hp=half(slot)
    if hp<=0 or hp>4096 then return end
    return slot,object,half(a+(boss and 0x4e or 0xb4)),hp,-float(a+12),-float(a+4),float(a+8)
end
local last
local exercise=os.getenv('FLIGHT_TEST') and os.getenv('FLIGHT_EXERCISE')
local exercised={}
local pilotStart
local function logTest(text)
    local out=assert(io.open(os.getenv('FLIGHT_DIR')..'/evidence/actor-transfer.log','a'))
    out:write(text,'\n');out:close()
end
return function(session,tick,rom)
    if not rom then
        local msg=comm.mmfRead(name..'Damage',4096)
        local id,frame,body,tail=msg:match('^(%d+) (%d+)\n(.-)END (%d+)')
        if tonumber(id)==session and frame==tail and frame~=last and tonumber(frame)<=tick and tick-tonumber(frame)<=3 then
            last=frame
            for line in body:gmatch('[^\n]+') do
                local m={}
                for v in line:gmatch('[-%d%.]+') do m[#m+1]=tonumber(v) end
                if #m==9 and m[1]>=0 and m[1]<64 and m[8]>=0 and m[8]<m[4] then
                    local slot,obj,kind,hp,z,x,y=record(m[1])
                    local tolerance=obj==200 and 120 or 1.5
                    if slot and obj==m[2] and kind==m[3] and hp==m[4] and
                       (obj~=200 or half(slot+0x16)==m[9]) and
                       (obj==197 or (math.abs(m[5]-z)<tolerance and math.abs(m[6]-x)<tolerance and math.abs(m[7]-y)<tolerance)) then
                        if obj==292 and m[1]==60 and kind==0 then
                            local a=slot-0xc2
                            if memory.read_u8(a+0x62)==0 then
                                memory.write_u16_be(a+0x66,0)
                                memory.write_u16_be(a+0x64,hp-m[8])
                                memory.write_u8(a+0x62,1)
                            end
                        elseif (obj==197 or obj==200) and m[8]==0 then
                            memory.write_u16_be(slot+4,0)
                            memory.write_u16_be(slot+6,1)
                            memory.write_u16_be(slot+8,hp)
                            memory.write_u8(slot+2,1)
                            if exercise then logTest('ROM final hit '..obj..' kind '..kind) end
                        elseif m[8]>0 then memory.write_s16_be(slot,m[8]) end
                        if exercise then logTest('ROM readback '..hp..' -> '..half(slot)) end
                    end
                end
            end
        end
    end
    local rows={session..' '..tick..'\n'}
    for i=0,63 do
        local slot,obj,kind,hp,z,x,y=record(i)
        if slot and math.abs(z)<500000 and math.abs(x)<500000 and math.abs(y)<500000 then
            if exercise and rom and obj==197 and os.getenv('FLIGHT_REVERSE') then
                pilotStart=pilotStart or tick
                if tick==pilotStart+20+45*(kind-4) then
                    memory.write_u16_be(slot+6,1)
                    memory.write_u16_be(slot+8,hp)
                    memory.write_u8(slot+2,1)
                    logTest('ROM test pilot '..kind..' tick '..tick)
                end
            end
            if exercise and rom and obj==200 and hp>4 and hp<511 and not exercised[i] then
                exercised[i]=tick
            elseif exercise and rom and obj==200 and hp>4 and hp<511 and tick-exercised[i]==8 then
                memory.write_s16_be(slot,math.floor(hp/2))
                logTest('ROM test hit '..tick..' slot '..i..' '..hp..' -> '..half(slot))
                hp=half(slot)
            elseif exercise and rom and obj==200 and hp==5 and exercised[i] and tick-exercised[i]==16 then
                memory.write_u16_be(slot+4,0)
                memory.write_u16_be(slot+6,1)
                memory.write_u16_be(slot+8,hp)
                memory.write_u8(slot+2,1)
                logTest('ROM test final hit '..tick..' slot '..i)
            end
            rows[#rows+1]=string.format('%d %d %d %d %.2f %.2f %.2f %d\n',i,obj,kind,hp,z,x,y,obj==200 and half(slot+0x16) or 0)
        end
    end
    local output=table.concat(rows)..'END '..tick..'\n'
    comm.mmfWrite(name..'Objects',output..string.rep(' ',8192-#output))
end
