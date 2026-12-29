#define NOMINMAX
#include <windows.h>
#include "cpu.h"
#include "os/menu.h"
#include <atomic>
#include <cstdio>
#include <cmath>
#include <algorithm>
#include <string>
#include <sstream>
#include "combat.h"
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_BMP
#include "stb_image.h"

namespace {
using Ptr=uintptr_t;
thread_local const char* field;
std::atomic<Ptr> vehicle{}, controller{}, wing{}, globals{};
std::atomic<bool> requested{}, playing{};
std::atomic<bool> ready{};
std::atomic<int> loaded{-1};
std::atomic<int> buttons{}, stickX{}, stickY{};
std::atomic<int> flightDistance{};
std::atomic<Ptr> targets[512]{};
void trackTarget(Ptr actor){
    // Allocator alignment gives unrelated live actors the same low bits.
    // Mix the page number in and retain both addresses when that happens.
    unsigned start=((actor>>3)^(actor>>12))&511;
    int tombstone=-1;
    for(unsigned i=0;i<512;++i){
        auto& slot=targets[(start+i)&511];
        Ptr current=slot.load();
        if(current==actor)return;
        if(current==1&&tombstone<0)tombstone=(start+i)&511;
        if(!current&&tombstone>=0)break;
        if(!current&&(slot.compare_exchange_strong(current,actor)||current==actor))return;
    }
    if(tombstone>=0){
        Ptr free=1;
        targets[tombstone].compare_exchange_strong(free,actor);
    }
}
template<class T> T get(Ptr a){
    T v{};
    if (a>=0x7800000000ULL && a<0x8000000000ULL)
        ReadProcessMemory(GetCurrentProcess(),(void*)a,&v,sizeof(v),nullptr);
    return v;
}
bool valid(Ptr a, unsigned bytes){
    return get<unsigned short>(a+0x14)==bytes && get<Ptr>(get<Ptr>(a+8))==a;
}
template<class T> void update(Ptr a,T v){
    if (get<T>(a)!=v) WriteProcessMemory(GetCurrentProcess(),(void*)a,&v,sizeof(v),nullptr);
}
struct Mapping {
    HANDLE file{};
    char* data{};
    void open(const char* prefix,const char* suffix,int size){
        std::string name=std::string(prefix)+suffix;
        file=OpenFileMappingA(FILE_MAP_ALL_ACCESS,FALSE,name.c_str());
        if(file) data=(char*)MapViewOfFile(file,FILE_MAP_ALL_ACCESS,0,0,size);
    }
};
struct Channel {
    Mapping command,status,screen[2],objects,damage;
    combat::Matcher matcher;
    int wolfSession=-1,defeated=0;
    struct Pending { Ptr actor; int generation,id,session,tick,hp; };
    std::vector<Pending> pending;
    FILE* log{};
    Channel(){
        auto key=getenv("FLIGHT_CHANNEL");
        if(!key)return;
        command.open(key,"In",256); status.open(key,"Out",256);
        objects.open(key,"Objects",8192); damage.open(key,"Damage",4096);
        screen[0].open(key,"A",1<<20);screen[1].open(key,"B",1<<20);
        log=fopen("relay.log","w");
    }
};
void finalHit(Ptr e){
    update<int>(e+0x348,1);
    update<int>(e+0x68,10);
    update<int>(e+0x6c,1);
    update<int>(e+0x70,10);
    update<int>(e+0x60,1);
}
void syncObjects(Channel& ch,int session,int tick,bool n64){
    if(!ch.objects.data||!ch.damage.data||ch.matcher.last==tick)return;
    for(auto it=ch.pending.begin();it!=ch.pending.end();){
        Ptr e=it->actor;
        const bool same=it->session==session&&valid(e,it->id==197?0x5b0:0x600)&&
            get<int>(e+0x1c)==it->generation&&get<int>(e+0x40)==it->id;
        const int state=same?get<int>(e+0x3c):-1;
        const int hp=same?get<int>(e+0x348):-1;
        const bool confirmed=same&&(it->hp?hp==it->hp:hp<=0&&(state==0||state==3));
        if(same&&!confirmed&&tick-it->tick<8){++it;continue;}
        if(ch.log)fprintf(ch.log,"readback tick=%d id=%d expected=%d hp=%d state=%d confirmed=%d\n",
            it->tick,it->id,it->hp,hp,state,confirmed);
        it=ch.pending.erase(it);
    }
    std::istringstream input(std::string(ch.objects.data,8192));
    int sid,frame,end;
    if(!(input>>sid>>frame)||sid!=session||frame!=tick)return;
    std::vector<combat::Object> rom,native;
    std::string line;
    std::getline(input,line);
    while(std::getline(input,line)&&line.rfind("END ",0)!=0){
        combat::Object o{};
        std::istringstream row(line);
        if(!(row>>o.key>>o.id>>o.kind>>o.hp>>o.z>>o.x>>o.y>>o.generation)||rom.size()>=64)return;
        rom.push_back(o);
    }
    if(sscanf(line.c_str(),"END %d",&end)!=1||end!=tick)return;
    if(ch.wolfSession!=session){ch.defeated=0;ch.wolfSession=session;}
    if(loaded==19)for(auto& o:rom)if(o.id==197&&o.kind>=4&&o.kind<=7&&o.hp==0)
        ch.defeated|=1<<(o.kind-4);
    if(!rom.empty())for(auto& slot:targets){
        Ptr e=slot.load();
        if(e<=1)continue;
        const unsigned bytes=get<unsigned short>(e+0x14);
        if(bytes<0x2c0||!valid(e,bytes)){slot.compare_exchange_strong(e,1);continue;}
        int id=get<int>(e+0x40);
        if(id==197 && valid(e,0x5b0) && get<int>(e+0x340)==1){
            int pilot=get<int>(e+0x344);
            if(pilot>=4&&pilot<=7){
                int hp=get<int>(e+0x348);
                const int state=get<int>(e+0x3c);
                if(hp>100||hp<0||(state!=2&&!(hp==0&&(state==3||state==0))))continue;
                static int first=-1,trialSession=-1;
                if(trialSession!=session){first=tick;trialSession=session;}
                if(getenv("FLIGHT_TEST")&&getenv("FLIGHT_EXERCISE")&&!getenv("FLIGHT_REVERSE")&&loaded==19&&
                   tick-first>60+(pilot-4)*70&&hp>1){
                    finalHit(e);
                    fprintf(ch.log,"pilot test %d hp=%d tick=%d\n",pilot,hp,tick);
                    hp=1;
                }
                native.push_back({e,id,pilot,hp,-get<float>(e+0x84),-get<float>(e+0x88),get<float>(e+0x8c)});
            }
            continue;
        }
        if(id==200){
            if(bytes!=0x600)continue;
            int kind=get<int>(e+0x364),hp=get<int>(e+0x348),state=get<int>(e+0x3c);
            if(hp<0&&(state==3||state==0))hp=0;
            if(kind!=get<int>(e+0x45c)||kind<0||kind>255||hp>=255||hp<0||
               (state!=2&&!(hp==0&&(state==3||state==0))))continue;
            native.push_back({e,id,kind,hp,-get<float>(e+0x84),-get<float>(e+0x88),get<float>(e+0x8c),get<int>(e+0x1c)});
            continue;
        }
        if(id==292&&loaded==0&&bytes==0x4e8&&get<int>(e+0x360)==260&&get<int>(e+0x3c)==2){
            int core=get<int>(e+0x364);
            if(core>=-260&&core<=260)
                native.push_back({e,292,0,std::max(0,core),0,0,0,get<int>(e+0x1c)});
        }
        // The common enemy header does not represent component health.
        // Do not treat a coincidentally matching header value as boss HP.
    }
    std::ostringstream changes;
    int matches=ch.matcher.sync(session,tick,n64,native,rom,[&](const combat::Object& to,int hp){
        if(n64){
            Ptr e=to.key;
            if(to.id==197||to.id==200){
                if(!valid(e,to.id==197?0x5b0:0x600)||get<int>(e+0x40)!=to.id||get<int>(e+0x3c)!=2||
                    get<int>(e+(to.id==197?0x344:0x364))!=to.kind||get<int>(e+0x348)!=to.hp||
                    (to.id==200&&get<int>(e+0x1c)!=to.generation))return;
                if(hp==0)finalHit(e);
                else update<int>(e+0x348,hp);
                if(getenv("FLIGHT_TEST"))ch.pending.push_back({e,get<int>(e+0x1c),to.id,session,tick,hp});
            }else if(to.id==292){
                if(!valid(e,0x4e8)||get<int>(e+0x40)!=292||get<int>(e+0x3c)!=2||
                    get<int>(e+0x1c)!=to.generation||get<int>(e+0x364)!=to.hp||get<int>(e+0x60))return;
                int hit=(to.hp-hp+1)/2;
                update<int>(e+0x64,0);update<int>(e+0x68,hit);
                update<int>(e+0x6c,1);update<int>(e+0x70,hit);update<int>(e+0x60,1);
            }else return;
        }else changes<<to.key<<" "<<to.id<<" "<<to.kind<<" "<<to.hp<<" "<<to.z<<" "<<to.x<<" "<<to.y<<" "<<hp<<" "<<to.generation<<"\n";
        if(ch.log)fprintf(ch.log,"damage tick=%d id=%d from=%d to=%d destination=%s\n",tick,to.id,to.hp,hp,n64?"SAR":"ROM");
    });
    if(!changes.str().empty()){
        char msg[4096]{};
        int bytes=snprintf(msg,sizeof msg,"%d %d\n%sEND %d\n",session,tick,changes.str().c_str(),tick);
        if(bytes>0&&bytes<4096)memcpy(ch.damage.data,msg,sizeof msg);
    }
    if(matches&&ch.log&&getenv("FLIGHT_TEST")&&tick%10==0)fprintf(ch.log,"pairs %d %d\n",tick,matches);
}
}

// The remake resolves VScript members by name and a packed offset. Capture live
// component addresses from the actual calls rather than hard-coding heap addresses.
extern "C" void __real__Z12f_710bfd0894P8CPUState(CPUState*);
extern "C" void __real__Z12f_710f9aa3c0P8CPUState(CPUState*);
extern "C" void __wrap__Z12f_710bfd0894P8CPUState(CPUState*c){
    auto old=field;
    field=(const char*)c->x[2];
    __real__Z12f_710bfd0894P8CPUState(c);
    field=old;
}
extern "C" void __wrap__Z12f_710f9aa3c0P8CPUState(CPUState*c){
    if(field){
        Ptr a=c->x[0];
        unsigned off=0x38+((c->x[1]>>8)&8191);
        if(off==0x4c&&!strcmp(field,"hp"))
            trackTarget(a);
        if((off==0x38 && !strcmp(field,"movement_state")) || (off==0x190 && !strcmp(field,"rail_pos"))){
            auto n=*(unsigned short*)(a+0x14);
            if(n==0x238||n==0x208||n==0x1d8)vehicle=a;
        }
        if((off==0xa0 && !strcmp(field,"vehicle_state")) || (off==0x1cc && !strcmp(field,"resolved_position"))){
            auto n=*(unsigned short*)(a+0x14);
            if(n==0x308||n==0x2d8||n==0x2a8)controller=a;
        }
        if((off==0x38 && !strcmp(field,"falco_shield")) || (off==0x40 && !strcmp(field,"peppy_shield")))wing=a;
        if(off==0x3d8 && !strcmp(field,"global_mission_state"))globals=a;
    }
    __real__Z12f_710f9aa3c0P8CPUState(c);
}
namespace hos {
static std::string preferences(){
    auto path=getenv("FLIGHT_DIR");
    return std::string(path?path:".")+(getenv("FLIGHT_TEST")?"\\trial\\relay.ini":"\\relay.ini");
}
static std::atomic<bool>& l3(){
    static std::atomic<bool> enabled{GetPrivateProfileIntA("Relay","L3",1,preferences().c_str())!=0};
    return enabled;
}
bool relay_available(){return ready||playing;}
bool relay_l3_enabled(){return l3().load();}
void relay_set_l3(int v){
    l3()=v!=0;
    if(!WritePrivateProfileStringA("Relay","L3",v?"1":"0",preferences().c_str()))
        menu::avis("L3 setting changed for this session only",3);
}
void relay_package(const char* s){
    if(!strstr(s,"Loading ") || !strstr(s,".level.package_list"))return;
    if(strstr(s,"/frontend.level.")||strstr(s,"/mission_results_"))loaded=-1;
    if(!strstr(s,"/map_"))return;
    for(auto& slot:targets)slot=0;
    static const char* maps[]={"corneria","meteo","sector_x","area6","","sector_y","venom_1","solar","zoness","andross","","macbeth","titania","aquas","fortuna","","katina","bolse","sector_z","venom_2"};
    loaded=-1;
    if(strstr(s,"/map_fichina.level."))loaded=14;
    if(strstr(s,"/map_venom.level."))loaded=6;
    for(int i=0;i<20;i++){
        if(*maps[i]&&strstr(s,("/map_"+std::string(maps[i])+".level.").c_str()))loaded=i;
    }
}
void relay_toggle(){
    if(ready||playing)requested=!requested.load();
    else menu::avis(loaded<0 ? "Switch available during supported missions" :
                           "Waiting for matching flight positions",2);
}
const char* relay_status(){
    if(playing)return "Nintendo 64   |   F8 for remake";
    return ready ? "Remake   |   F8 for Nintendo 64" : "Remake   |   Switch unavailable";
}
void relay_input(uint64_t b,int& x,int& y){
    static const bool steering=getenv("FLIGHT_STEER")!=nullptr;
    if(steering){
        int z=flightDistance.load();
        if(z>3800&&z<4600)x=28000;
        if(z>6100&&z<6600)y=23000;
        if(z>12000&&z<12800)x=-26000;
    }
    if(b&(1<<10))requested=false;
    buttons=int(b&0xffff);stickX=x;stickY=y;
}
namespace audio_out {bool relay_playing(){return playing.load();}}
namespace vkr {
const unsigned char* relay_frame(int& width,int& height){
    static Channel ch;
    if(!ch.command.data||!ch.status.data||!ch.screen[0].data||!ch.screen[1].data)return nullptr;
    static int seq=0,lastFrame=-1,oldMode=-1,oldLevel=-2,oldSession=-1,session=0;
    static ULONGLONG lastTime=0;
    static unsigned char* image=nullptr;
    static int w=0,h=0;
    static float prev=-1;
    Ptr a=vehicle.load(),c=controller.load(),t=wing.load();
    const bool tank=loaded==11||loaded==12;
    const bool sub=loaded==13;
    const int controllerSize=tank?0x2d8:sub?0x2a8:0x308,vehicleSize=tank?0x208:sub?0x1d8:0x238;
    if((tank||sub)&&valid(a,vehicleSize)&&!valid(c,controllerSize)){
        Ptr candidate=a-(tank?0xa40:0x3c0);
        if(valid(candidate,controllerSize)&&get<Ptr>(candidate+0xa0)==get<Ptr>(a+8))c=candidate;
    }
    if(valid(c,controllerSize)) {
        auto child=get<Ptr>(get<Ptr>(c+0xa0));
        if(valid(child,vehicleSize))a=child;
    }
    Ptr missionHandle=get<Ptr>(tank?c+0x160:a+0x118);
    Ptr mission=get<Ptr>(missionHandle);
    Ptr transform=get<Ptr>(get<Ptr>(c+0xb8));
    Ptr world=globals.load();
    if(valid(c,controllerSize)){
        auto owner=get<Ptr>(get<Ptr>(c+0x58));
        if(valid(owner,0x468)&&get<Ptr>(owner+0x3d8)==missionHandle)world=owner;
    }
    if(valid(world,0x468)&&get<Ptr>(world+0x3d8)==missionHandle){
        Ptr teamManager=get<Ptr>(get<Ptr>(world+0x120));
        if(valid(teamManager,0x1a0))t=teamManager;
    }
    int level=-1,hp=0,hits=0,laser=0,bombs=0,rings=0,lives=0,team[3]={255,255,255};
    float z=0,x=0,y=0;
    bool hasTeam=valid(t,0x1a0);
    bool hasPos=valid(c,controllerSize)&&get<Ptr>(c+0xa0)==get<Ptr>(a+8);
    bool arena=false;
    static Ptr course=0;
    static float startZ=0;
    if(!sub&&!tank)course=0;
    const int clock=get<int>(world+0x94),branch=get<int>(world+0x74);
    const float forward=get<float>(c+0x1cc);
    static constexpr int lengths[]={253,240,210,193,0,240,193,200,240,0,0,238,263,112,180,0,210,207,220,0};
    const int current=loaded.load();
    const int introFrames=current>=0&&current<20?lengths[current]:0;
    const bool cinematic=valid(a,vehicleSize)&&valid(mission,0x140)&&get<int>(mission+0x3c)==loaded&&
        get<int>(a+0x38)==7&&valid(world,0x468)&&clock>0;
    static int arrival=-1;
    static bool approach=false;
    if(loaded!=19||clock<1){arrival=-1;approach=false;}
    else if(valid(a,vehicleSize)&&get<int>(a+0x38)==3&&get<float>(a+0x190)<-5000){
        approach=true;arrival=-1;
    }
    if(cinematic&&loaded==19&&approach&&std::abs(get<float>(a+0x190)+1600)<700){
        arrival=clock;approach=false;
    }
    const bool wolf=cinematic&&loaded==19&&arrival>=0&&clock>=arrival&&clock-arrival<210;
    static int transitionStart=-1,approachLevel=-1;
    if(loaded!=approachLevel||clock<1||!cinematic)transitionStart=-1;
    if(!cinematic){
        approachLevel=(loaded==0||loaded==5)&&valid(a,vehicleSize)&&get<int>(a+0x38)==3&&
            get<int>(world+0x40)==0&&get<float>(a+0x190)>(loaded==0?184000.f:207000.f)?loaded.load():-1;
    }
    if(cinematic&&loaded>=0&&loaded==approachLevel&&transitionStart<0&&
        std::abs(forward-(loaded==0?186033.f:210000.f))<2600)transitionStart=clock;
    const bool transition=cinematic&&transitionStart>=0&&clock>=transitionStart&&clock-transitionStart<470;
    static int diveStart=-1;
    if(!cinematic||loaded!=19||clock<500)diveStart=-1;
    else if(!wolf&&ch.defeated==15&&ch.wolfSession==session&&diveStart<0)diveStart=clock;
    const bool dive=diveStart>=0&&clock>=diveStart&&clock-diveStart<144;
    const bool intro=dive||transition||wolf||(cinematic&&clock<introFrames);
    // The hard route retains Venom's campaign number. Its entrance runs
    // at -172 degrees in the remake and straight down -Z on the cartridge.
    const float center=7760.25f+(forward-13824.47f)*0.140540835f;
    const bool tunnel=loaded==9&&get<int>(mission+0x3c)==19&&valid(world,0x468)&&
        get<int>(world+0x40)==1&&clock>0&&clock<340&&forward>2800&&forward<14438.5f;
    if(valid(a,vehicleSize)&&valid(mission,0x140)&&get<int>(a+0x38)==3){
        level=get<int>(mission+0x3c);
        if(tunnel)level=9;
        arena=(level==0||level==5||(level>=14&&level<=19))&&valid(world,0x468)&&
              get<int>(world+0x40)==1&&clock>0;
        z=arena?0:get<float>(a+0x190);
        if((sub||tank)&&level==loaded&&hasPos&&std::isfinite(z)){
            if(course!=a||z<startZ-1200){course=a;startZ=z;}
            z=z-startZ+(level==11?3932.8042f:level==12?200.0f:0.0f);
        }
        hp=int(get<float>(a+0xac));hits=get<int>(a+0x6c);
        laser=get<int>(a+0x64);rings=get<int>(a+0x68);
        bombs=get<int>(a+0x5c);lives=get<int>(mission+0xac);
        if(hasTeam)for(int i=0;i<3;i++)team[i]=get<int>(t+0x38+4*i);
        if(hasPos){x=get<float>(c+0x1d0);y=get<float>(c+0x1d4);}
        if(tunnel){
            z=(14438.4f-forward)/0.99026807f;
            x=(center-x)*0.99026807f;
            y+=50;
            if(std::abs(x)>320||std::abs(y-350)>300)level=-1;
        }
        if(!((arena?std::abs(forward)<30000:z>0&&z<500000)&&hp>0&&hp<=511&&hits>=0&&hits<=999&&laser>=0&&laser<=2&&
            rings>=0&&rings<=6&&bombs>=0&&bombs<=9&&lives>=0&&lives<=99))level=-1;
    }
    if(intro){level=loaded;z=dive?144.f:transition?470.f:wolf?210.f:float(introFrames);}
    const bool space=level==1||level==2||level==3||level==5||level==6||level==9;
    const float extent=arena?30000.f:space?16000.f:2500.f;
    if(level!=loaded.load()||!hasPos||!valid(transform,0x80)||!std::isfinite(x)||!std::isfinite(y)||std::abs(x)>extent||std::abs(y)>extent)level=-1;
    static int origin=0;
    const bool bossArena=arena&&(level==0||level==5);
    static bool oldIntro=false,oldArena=false;
    if(level!=oldLevel||z<prev-1200||oldIntro!=intro||oldArena!=arena){
        session++;requested=false;oldLevel=level;origin=clock;
        oldIntro=intro;oldArena=arena;
    }
    prev=z;
    flightDistance=level>=0?(arena?(clock-origin)*40:int(z)):0;
    const bool endurance=getenv("FLIGHT_TEST")&&getenv("FLIGHT_BOSS_TEST");
    if(endurance&&bossArena&&level==0&&getenv("FLIGHT_EXERCISE")){
        static int trial=-1;
        for(auto& slot:targets){
            Ptr e=slot.load();
            if(!e||!valid(e,0x4e8)||get<int>(e+0x40)!=292||get<int>(e+0x3c)!=2)continue;
            if(clock-origin>65&&trial!=session){
                trial=session;
                update<int>(e+0x64,0);update<int>(e+0x68,10);
                update<int>(e+0x6c,1);update<int>(e+0x70,10);update<int>(e+0x60,1);
            }
            if(clock%10==0&&ch.log)fprintf(ch.log,"granga %d %d %d hit=%d global=%d/%d\n",
                clock-origin,get<int>(e+0x360),get<int>(e+0x364),get<int>(e+0x60),get<int>(world+0xac),get<int>(world+0xb8));
        }
    }
    if(endurance&&level>=0&&!intro&&(!arena||level==19)&&hp>0&&hp<210)update<float>(a+0xac,255.f);
    auto now=GetTickCount64();
    int id=-1,tick=0,size=0,state=0,nh=0,score=0,nl=0,nb=0,nr=0,nteam[3]={},end=0;
    float nz=0,nx=0,ny=0,forwardN=0;
    int clockN=0,phase=0,result=0,boss=0;
    char status[257]={};
    bool ok=false;
    for(int attempt=0;attempt<3&&!ok;++attempt){
        if(attempt)SwitchToThread();
        memcpy(status,ch.status.data,256);
        ok=sscanf(status,"%d %d %d %d %f %f %f %d %d %d %d %d %d %d %d %d %f %d %d %d %d",
        &id,&tick,&size,&state,&nz,&nx,&ny,&nh,&score,&nl,&nb,&nr,&nteam[0],&nteam[1],&nteam[2],
        &clockN,&forwardN,&phase,&result,&boss,&end)==21&&tick==end&&id==session;
        if(id!=session)break;
    }
    static int previousTick=-1;
    if(ok&&tick!=previousTick){previousTick=tick;lastTime=now;}
    static ULONGLONG lastPresent=0;
    // A shader stall freezes both clocks. A stationary, aligned pair gets one
    // refresh interval to recover, but a missing emulator cannot hold the view.
    if(playing&&ok&&now-lastPresent>350&&(arena?std::abs(clockN-clock)<4:std::abs(nz-z)<120))lastTime=now;
    lastPresent=now;
    bool aligned=level>=0&&ok&&state==3&&now-lastTime<350&&(arena||std::abs(nz-z)<(playing?300:150))&&
        nh>0&&nh<=511&&score>=0&&score<1000&&nl>=0&&nl<=2&&nb>=0&&nb<=9&&nr>=0&&nr<=6;
    if(arena)aligned=aligned&&std::abs(clock-clockN)<(playing?10:5)&&std::abs(forwardN-forward)<600&&std::abs(nx-x)<600&&std::abs(ny-y)<600;
    // Short renderer stalls occasionally leave the ROM eight or nine ticks
    // behind. Let it catch up without replaying stale combat writes.
    const bool catchingUp=arena?(clock-clockN>=10&&clock-clockN<=14&&std::abs(forwardN-forward)<600&&
            std::abs(nx-x)<600&&std::abs(ny-y)<600):(z-nz>=300&&z-nz<480);
    if(playing&&requested&&!intro&&level>=0&&ok&&state==3&&nh>0&&now-lastTime<180&&
       catchingUp&&lastFrame>=0&&oldSession==session){
        static ULONGLONG start=0;
        if(now-start>1000)start=now;
        if(now-start<120){
            width=w;height=h;
            return image;
        }
    }
    if(intro)aligned=level>=0&&ok&&state==2&&now-lastTime<350&&std::abs(clock-clockN)<(playing?11:8);
    ready=aligned;
    if(playing&&requested&&!aligned)menu::avis("Back to remake  /  Encounter no longer aligned",2);
    if(!aligned)requested=false;
    static int announced=-1;
    if(aligned&&session!=announced){
        menu::avis(relay_l3_enabled()?"F8 or L3 to switch to Nintendo 64":"F8 to switch to Nintendo 64",3);
        announced=session;
    }
    bool mode=aligned&&requested;
    if(endurance&&getenv("FLIGHT_REVERSE")&&level==19&&arena&&aligned&&clock>520)
        requested=mode=clock<830;
    static int test=0;
    if(getenv("FLIGHT_TEST")&&!getenv("FLIGHT_VISIBLE_TEST")&&aligned&&(!endurance||bossArena||transition||dive||level==9)){
        const int z=level==19&&clock<500?0:arena?flightDistance.load()*2:sub||tunnel?flightDistance.load()*4:tank?(flightDistance.load()-(level==11?3932:200))*4:flightDistance.load();
        if(intro)requested=mode=dive?(clock-diveStart>=28&&clock-diveStart<96):
            transition?(clock-transitionStart>=35&&clock-transitionStart<108):
            wolf?(clock-arrival>=45&&clock-arrival<140):(clock>=85&&clock<145);
        if(test==0&&z>9500){requested=mode=true;test++;}
        if(test==1&&z>17500){requested=mode=false;test++;}
        if(test==2&&z>21500){requested=mode=true;test++;}
        if(test==3&&z>28000){requested=mode=false;test++;}
    }
    if(mode&&size>0&&size<(1<<20)&&(tick!=lastFrame||oldSession!=session)){
        int components=0,iw=0,ih=0;
        auto raw=(unsigned char*)ch.screen[tick&1].data;
        auto decoded=stbi_load_from_memory(raw,size,&iw,&ih,&components,4);
        if(decoded){
            stbi_image_free(image);image=decoded;w=iw;h=ih;lastFrame=tick;oldSession=session;
        }
    }
    float observedX=x,observedY=y;
    if(playing&&aligned&&!intro&&valid(a,vehicleSize)){
        update<float>(a+0xac,float(nh));update<int>(a+0x6c,score);
        update<int>(a+0x64,nl);update<int>(a+0x5c,nb);update<int>(a+0x68,nr);
        hp=nh;hits=score;laser=nl;bombs=nb;rings=nr;
        if(hasTeam)for(int i=0;i<3;i++)if(nteam[i]>=-2&&nteam[i]<=255){
            team[i]=nteam[i];
            update<int>(t+0x38+4*i,nteam[i]);
        }
        if(hasPos&&valid(c,controllerSize)&&valid(transform,0x80)&&std::abs(nx)<extent&&std::abs(ny)<extent&&
           std::abs(nx-x)<600&&std::abs(ny-y)<600&&
           std::abs(get<float>(transform+0x58)-forward)<250){
            if(arena&&std::abs(forwardN)<30000){
                update<float>(transform+0x58,forwardN);
                update<float>(c+0x1b4,forwardN);
                update<float>(c+0x1cc,forwardN);
            }
            // The physics transform is sampled before the controller resolves
            // collisions. Updating only its two cached vectors snaps back.
            const float worldX=tunnel?center-nx/0.99026807f:nx;
            update<float>(transform+0x5c,worldX);update<float>(c+0x1b8,worldX);update<float>(c+0x1d0,worldX);
            x=nx;
            if(!tank){
                const float worldY=tunnel?ny-50:ny;
                update<float>(transform+0x60,worldY);update<float>(c+0x1bc,worldY);update<float>(c+0x1d4,worldY);
                y=ny;
            }
        }
    }
    if(aligned&&!intro&&playing==mode)syncObjects(ch,session,tick,mode);
    float heading=float(branch);
    if(arena){
        float forwardSpeed=get<float>(a+0x13c),sideSpeed=get<float>(a+0x140);
        heading=std::hypot(forwardSpeed,sideSpeed)>100.f?
            std::atan2(sideSpeed,forwardSpeed)*57.2957795f:999.f;
        if(!std::isfinite(heading))heading=999.f;
    }
    char msg[256]={};
    ++seq;
    snprintf(msg,sizeof msg,"%d %d %d %d %.2f %.2f %.2f %d %d %d %d %d %d %d %d %d %d %d %d %d %.2f %.2f %d\n",
        seq,session,level,int(mode)+2*int(intro)+4*int(bossArena)+8*int(wolf)+16*int(transition)+32*int(dive),z,x,y,hp,hits,laser,bombs,rings,lives,team[0],team[1],team[2],
        buttons.load(),stickX.load(),stickY.load(),clock,forward,heading,seq);
    if(ch.objects.data&&ch.damage.data)memcpy(msg+244,"COMBAT",6);
    memcpy(ch.command.data,msg,256);
    playing=mode&&oldSession==session&&image;
    if(ch.log&&(seq%60==1||oldMode!=int(playing))){
        msg[strcspn(msg,"\n")]=0;
        fprintf(ch.log,"%llu %s %s | %.*s | %dx%d ready=%d pos=%d team=%d map=%d\n",now,playing?"ROM":"SAR",msg,128,status,w,h,aligned,hasPos,hasTeam,loaded.load());
        if(getenv("FLIGHT_TEST")&&hasPos){
            fprintf(ch.log,"before %.2f %.2f\n",observedX,observedY);
        }
        if(getenv("FLIGHT_TEST")&&loaded>=0){
            for(auto& slot:targets){
                Ptr e=slot.load();
                if(e<=1)continue;
                unsigned bytes=get<unsigned short>(e+0x14);
                if(bytes<0x2c0||!valid(e,bytes)){slot.compare_exchange_strong(e,1);continue;}
                int object=get<int>(e+0x40);
                fprintf(ch.log,"target %d %llx %x id=%d hp=%d xyz=%.1f %.1f %.1f\n",clock,e,bytes,object,get<int>(e+((object==197||object==200)?0x348:0x4c)),
                    -get<float>(e+0x84),-get<float>(e+0x88),get<float>(e+0x8c));
            }
            fprintf(ch.log,"probe %llx %llx %llx %llx m=%d st=%d frame=%d scroll=%d branch=%d xyz=%.1f %.1f %.1f rail=%.1f\n",
              a,c,world,transform,get<int>(mission+0x3c),get<int>(a+0x38),get<int>(world+0x94),get<int>(world+0x40),get<int>(world+0x330),
              get<float>(c+0x1cc),get<float>(c+0x1d0),get<float>(c+0x1d4),get<float>(a+0x190));
        }
        fflush(ch.log);oldMode=playing;
    }
    width=w;height=h;
    return playing?image:nullptr;
}
}
}
