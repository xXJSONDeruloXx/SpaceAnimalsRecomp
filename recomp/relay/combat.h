#pragma once
#include <cmath>
#include <algorithm>
#include <cstdint>
#include <vector>

// A slot number alone is transient in both engines. Only link objects with
// matching identities and world positions over successive N64 updates.
namespace combat {
struct Object {
    uint64_t key;
    int id,kind,hp;
    float z,x,y;
    int generation=0;
};
inline bool nearby(const Object& a,const Object& b) {
    if(a.id==292&&a.generation)return b.id==292&&a.kind==0&&b.kind==0&&b.key==60;
    if(a.id==197)return b.id==197&&a.kind>=4&&a.kind<=7&&a.kind==b.kind;
    if(a.id==200&&b.id==200&&a.generation){
        // Allow several ticks of motion only for matching script types.
        float dz=a.z-b.z,dx=a.x-b.x,dy=a.y-b.y;
        return a.kind==b.kind&&dz*dz+dx*dx+dy*dy<160.f*160.f;
    }
    return a.id==b.id && std::abs(a.z-b.z)<1.5f && std::abs(a.x-b.x)<1.5f && std::abs(a.y-b.y)<1.5f;
}
struct Link {
    Object n{},s{};
    int count=0,maxN=0,maxS=0;
};
struct Matcher {
    Link links[64]{};
    int last=-1,session=-1;
    template<class Send> int sync(int sid,int tick,bool n64,const std::vector<Object>& native,
                                   const std::vector<Object>& rom,Send send){
        if(session!=sid){*this=Matcher{};session=sid;}
        if(last==tick)return 0;
        if(last+3<tick)for(auto& l:links)l={};
        last=tick;
        int matches=0;
        bool seen[64]{};
        for(auto& n:rom){
            if(n.key>=64||n.hp<0||n.hp>4096||n.hp==511)continue;
            bool boss=n.id>=292&&n.id<=321;
            bool pilot=n.id==197;
            if(!boss&&n.id!=200&&!pilot)continue;
            const Object* found=nullptr;
            for(auto& s:native)if(nearby(s,n)){
                if(found){found=nullptr;break;}
                found=&s;
            }
            if(!found)continue;
            const auto& s=*found;
            const bool backpack=n.id==292&&s.generation&&n.key==60&&n.kind==0;
            if(s.hp<0||s.hp>4096)continue;
            if(std::count_if(rom.begin(),rom.end(),[&](auto& v){return nearby(s,v);})!=1)continue;
            auto& l=links[n.key];
            if(!l.count || l.n.id!=n.id || (!pilot&&!backpack&&(std::abs(l.n.z-n.z)>120 || std::abs(l.n.x-n.x)>120 ||
               std::abs(l.n.y-n.y)>120)) || l.n.kind!=n.kind || l.s.key!=s.key ||
               l.s.kind!=s.kind || l.s.generation!=s.generation || l.n.generation!=n.generation ||
               n.hp>l.maxN || s.hp>l.maxS){
                if(!s.hp||!n.hp||(boss&&!backpack&&s.hp!=n.hp))continue;
                l={n,s,1,backpack?130:n.hp,backpack?260:s.hp};
            }else if(++l.count>=3){
                matches++;
                const auto& from=n64?n:s;
                const auto& to=n64?s:n;
                int old=n64?l.n.hp:l.s.hp;
                int src=n64?l.maxN:l.maxS,dst=n64?l.maxS:l.maxN;
                // Require a live pair before a lethal hit. Boss phases stay local.
                if((pilot||backpack||(s.id==200&&s.generation&&l.maxN<255&&l.maxS<255)||from.hp>0)&&from.hp<old&&to.hp>0){
                    int value=(from.hp*dst+src-1)/src;
                    if(value<to.hp)send(to,value);
                }
                l.n=n;l.s=s;
            }
            seen[n.key]=true;
        }
        for(unsigned i=0;i<64;i++)if(!seen[i])links[i]={};
        return matches;
    }
};
}
