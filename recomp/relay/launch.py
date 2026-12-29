import hashlib, mmap, msvcrt, os, shutil, subprocess, sys, uuid
import time
from pathlib import Path
here=Path(__file__).resolve().parent
full=here.parent/'build/full'
rom=Path(os.environ.get('RELAY_ROM',here/'game.z64')).resolve()
emulator=Path(os.environ.get('RELAY_HAWK',here/'Hawk/EmuHawk.exe')).resolve()
test='--test' in sys.argv
def trace_test(args,env,hawk,maps_in):
    label=sys.argv[sys.argv.index('--trace')+1]
    if not label.isalnum():raise ValueError(label)
    start=time.monotonic()
    seen=False
    last=cycles=0
    playable=None
    options=dict(env=env,cwd=full,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
    with subprocess.Popen(args,**options) as game:
        try:
            limit=480 if '--boss-test' in sys.argv else 240
            while game.poll() is None and hawk.poll() is None and time.monotonic()-start<limit:
                time.sleep(.05)
                parts=maps_in[:].partition(b'\0')[0].split()
                if len(parts)!=23 or parts[0]!=parts[-1]:continue
                seen=True
                if int(parts[2])<0 or int(parts[3])%4>=2:continue
                if '--boss-test' in sys.argv and int(parts[3])<4 and int(parts[2])!=9:continue
                if playable is None:playable=time.monotonic()
                mode=int(parts[3])%2
                if last==1 and mode==0:cycles+=1
                last=mode
                if cycles>=2 or time.monotonic()-playable>60:break
        finally:
            if game.poll() is None:game.terminate()
            game.wait()
    if seen:
        (here/'evidence').mkdir(exist_ok=True)
        for path,suffix in [(full/'relay.log',''),(here/'hawk.log','-hawk')]:
            shutil.copyfile(path,here/'evidence'/(label+suffix+'.log'))
    print(label,'returns including fallbacks',cycles,flush=True)
    if seen:
        subprocess.run([sys.executable,here/'audit.py',here/'evidence'/(label+'.log')],check=True)
def launch():
    if hashlib.sha1(rom.read_bytes()).hexdigest()!='09f0d105f476b00efa5303a3ebc42e60a7753b7a':
        raise ValueError('This build requires your US 1.1 ROM.')
    exe=full/'RelayFull.exe'
    if not exe.exists():
        raise FileNotFoundError('RelayFull.exe is missing. See relay/README.md for build instructions.')
    if not emulator.is_file():
        raise FileNotFoundError('Set RELAY_HAWK to the path of EmuHawk.exe.')
    (here/'evidence').mkdir(exist_ok=True)
    key='Flight'+uuid.uuid4().hex
    env=dict(os.environ,FLIGHT_CHANNEL=key,FLIGHT_DIR=str(here),RECOMP_REFRESH='60')
    for flag in ('FLIGHT_TEST','FLIGHT_STEER','FLIGHT_VISIBLE_TEST','FLIGHT_EXERCISE','FLIGHT_BOSS_TEST','FLIGHT_REVERSE'):
        env.pop(flag,None)
    maps=[mmap.mmap(-1,n,key+s) for s,n in [('In',256),('Out',256),('A',1<<20),('B',1<<20),
                                           ('Objects',8192),('Damage',4096)]]
    fresh='--corneria' in sys.argv
    save=here/('trial' if test else 'corneria-campaign' if fresh else 'campaign')
    save.mkdir(exist_ok=True)
    target=save/'save_game_data.save'
    if test or not target.exists():
        seed='corneria-start.save' if fresh else 'sector-start.save'
        if test or (here/seed).is_file():
            shutil.copyfile(here/seed,target)
    env['RECOMP_SAVE_DIR']=str(save)
    if test:
        if '--stage' in sys.argv:
            import json
            d=json.loads((here/'sector-start.save').read_bytes())
            campaign=d['segments'][0]['exported_objects'][0]['entities'][0]['children'][-1]
            stage=int(sys.argv[sys.argv.index('--stage')+1])
            campaign['components'][0]['next_mapno']=stage
            routes={1:(0,'corneria_to_meteo'),5:(1,'corneria_to_sector_y'),14:(3,'meteo_to_fichina'),
                    16:(5,'sector_y_to_katina'),13:(4,'sector_y_to_aquas'),7:(8,'fichina_to_solar'),
                    2:(9,'fichina_to_sector_x'),8:(10,'aquas_to_zoness'),11:(11,'solar_to_macbeth'),
                    12:(12,'sector_x_to_titania'),18:(19,'zoness_to_sector_z'),17:(15,'titania_to_bolse'),
                    3:(21,'sector_z_to_area_6'),6:(22,'bolse_to_venom'),19:(23,'area_6_to_venom'),9:(23,'area_6_to_venom')}
            path,name=routes[stage]
            campaign['components'][0]['current_path']=path
            campaign['children'][0]['components'][0]['path']='k_path_'+name
            campaign['children'][-1]['components'][0]['mapno']='k_mapno_'+'cn as sx cl sb sw bm sn zo and tr mc ti ac r360 bs kt bo sz bm03'.split()[stage]
            target.write_text(json.dumps(d),encoding='utf-8')
        if '--meteo' in sys.argv: shutil.copyfile(here/'meteo-start.save',target)
        if '--steer' in sys.argv:env['FLIGHT_STEER']='1'
        if '--exercise' in sys.argv:env['FLIGHT_EXERCISE']='1'
        if '--reverse' in sys.argv:env['FLIGHT_REVERSE']='1'
        if '--boss-test' in sys.argv:env['FLIGHT_BOSS_TEST']='1'
        env.update(FLIGHT_TEST='1',RECOMP_VOLUME='0',RECOMP_WINDOW_HIDDEN='1',
                   RECOMP_SNAPSHOT_DIR=str(here),RECOMP_SNAPSHOT_EVERY='600',
                   RECOMP_KEY_SCRIPT=','.join(f'{j/10:.1f}:A,{j/10+1.8:.1f}:-A,{j/10+2:.1f}:A,{j/10+2.2:.1f}:-A' for j in range(200,2500,24)))
        if '--visible' in sys.argv:
            del env['RECOMP_WINDOW_HIDDEN']
            env['FLIGHT_VISIBLE_TEST']='1'
    startup=subprocess.STARTUPINFO()
    startup.dwFlags=subprocess.STARTF_USESHOWWINDOW
    startup.wShowWindow=7  # SW_SHOWMINNOACTIVE
    hawk=subprocess.Popen([emulator,'--lua='+str(here/'sync.lua'),rom],
                          env=env,cwd=emulator.parent,startupinfo=startup)
    try:
        args=[exe,'--refresh','60']
        if test:args+=['--resolution','720']
        if test and '--trace' in sys.argv:
            trace_test(args,env,hawk,maps[0])
        else:
            subprocess.run(args,env=env,cwd=full,check=True,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
    finally:
        maps[0][:]=(b'1 0 -2 '+(b'0 '*19)+b'1\n').ljust(256)
        try:hawk.wait(4)
        except subprocess.TimeoutExpired:hawk.terminate()
if __name__=='__main__':
    try:
        with (here/'relay.lock').open('a+b') as lock:
            try: msvcrt.locking(lock.fileno(),msvcrt.LK_NBLCK,1)
            except OSError: raise RuntimeError('Star Fox Relay is already running.') from None
            launch()
    except Exception as error:
        if sys.stderr is not None: raise
        import ctypes
        ctypes.windll.user32.MessageBoxW(None,str(error),'Star Fox Relay',0x10)
        sys.exit(1)
