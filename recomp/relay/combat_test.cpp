#include "combat.h"
#include <cassert>
#include <cstdio>
int main(){
    combat::Matcher matcher;
    int changes=0;
    std::vector<combat::Object> native{{100,200,19,39,11494,-3,420}};
    std::vector<combat::Object> rom{{3,200,82,20,11494,-3,420}};
    int expected=0;
    auto run=[&](int t,bool on=false,int sid=1){
        return matcher.sync(sid,t,on,native,rom,[&](auto& o,int hp){
            assert(o.key==(on?100:3));assert(hp==expected);changes++;
        });
    };
    assert(!run(1)&&!run(2)&&run(3)==1);
    native[0].hp=19;expected=10;assert(run(4)==1&&changes==1);
    rom[0].hp=10;run(5,true);assert(changes==1);
    rom[0].hp=5;expected=10;run(6,true);assert(changes==2);
    native.push_back(native.front());assert(!run(7));
    native.pop_back();assert(!run(8)&&!run(9));
    native[0].kind++;assert(!run(10));assert(!run(11,false,2));
    rom[0].z+=5;assert(!run(12,false,2));assert(changes==2);
    rom[0]={60,292,1,100,0,0,0};native[0]={100,292,90,100,0,0,0};
    assert(!run(13)&&!run(14)&&run(15)==1);
    rom[0].hp=80;expected=80;run(16,true);assert(changes==3);
    rom[0].kind++;rom[0].hp=50;assert(!run(17,true)&&changes==3);
    rom[0]={4,197,4,100,0,0,0};native[0]={100,197,4,100,7500,-100,100};
    matcher={};
    auto pilots=[&](int t,bool n64,int value){
        int count=0;
        matcher.sync(8,t,n64,native,rom,[&](auto& o,int hp){
            assert(o.key==(n64?100:4)&&hp==value);++count;
        });
        assert(count==(value>=0));
    };
    pilots(1,false,-1);pilots(2,false,-1);pilots(3,false,-1);
    native[0].hp=90;pilots(4,false,90);
    rom[0].hp=0;pilots(5,true,0);pilots(6,true,-1);
    native[0].kind=rom[0].kind=3;
    rom[0].hp=100;pilots(7,false,-1);pilots(8,false,-1);pilots(9,false,-1);
    native[0].hp=0;pilots(10,false,-1);
    native[0]={100,200,5,10,100,20,40,123};
    rom[0]={4,200,5,10,0,20,40};
    pilots(11,false,-1);pilots(12,false,-1);pilots(13,false,-1);
    rom[0].hp=5;pilots(14,true,5);
    rom[0].hp=0;pilots(15,true,0);
    native[0].generation++;rom[0].hp=10;pilots(16,false,-1);
    native[0].kind=6;pilots(17,false,-1);pilots(18,false,-1);
    native[0].hp=0;pilots(19,false,-1);
    matcher={};
    native[0]={100,292,0,260,0,0,0,1420};
    rom[0]={60,292,0,130,0,0,0};
    int core=0;
    auto granga=[&](int tick,bool n64,int value){
        int old=core;
        matcher.sync(9,tick,n64,native,rom,[&](auto& o,int hp){
            assert(o.key==(n64?100:60)&&hp==value);++core;
        });
        assert(core-old==(value>=0));
    };
    granga(1,false,-1);granga(2,false,-1);granga(3,false,-1);
    native[0].hp=240;granga(4,false,120);
    rom[0].hp=120;granga(5,true,-1);
    rom[0].hp=110;granga(6,true,220);
    native[0].hp=220;granga(7,false,-1);
    native[0].hp=0;granga(8,false,0);
    puts("PASS position, ambiguity, session, slot reuse, scaling, bidirectional damage, boss phase, Star Wolf, allies");
}
