#include "elapsed_motion.h"
#include <algorithm>
namespace tempest2000 {
uint64_t contact_delay(ElapsedMotion::Trajectory bullet,ElapsedMotion::Trajectory target,
                       int32_t radius,unsigned clock,unsigned units,uint64_t horizon){
    const auto gap=[&](uint64_t t){return bullet.at(t,clock,units)-target.at(t,clock,units);};
    uint64_t lo=1,hi=horizon;
    const auto start=gap(lo);
    if(start>=radius || start<=-radius){
        const auto outside=[&](uint64_t t){return start>=radius?gap(t)>=radius:gap(t)<=-radius;};
        if(outside(hi))return 0;
        while(lo<hi){const auto mid=lo+(hi-lo)/2;if(outside(mid))lo=mid+1;else hi=mid;}
    }
    if(gap(lo)<=-radius || gap(lo)>=radius)return 0;
    return lo;
}
int64_t ElapsedMotion::travel(const Track& t,uint64_t time) const{
    return t.remainder+int64_t(time>t.since?time-t.since:0)*t.rate*units_;
}
bool ElapsedMotion::valid(const Track& t,const GameMemory& m) const{
    return (t.word?m.read_word(t.field):m.read_long(t.field))==t.last && (!t.owner ||
        (m.read_word(t.owner+54)==t.kind && !m.read_word(t.owner+50)));
}
void ElapsedMotion::advance(GameMemory& m,uint64_t time){
    now_=time;
    for(auto i=tracks_.begin();i!=tracks_.end();){
        if(!valid(*i,m)){i=tracks_.erase(i);continue;}
        const auto distance=travel(*i,time);
        i->last=i->base+uint32_t(distance/clock_);
        if(i->word){i->last=uint16_t(i->last);m.write_word(i->field,uint16_t(i->last));}
        else m.write_long(i->field,i->last);
        i->base=i->last;i->since=time;i->remainder=distance%clock_;
        ++i;
    }
}
void ElapsedMotion::end_commands(){
    std::erase_if(tracks_,[this](const Track& t){return t.generation!=generation_;});
}
void ElapsedMotion::sample(GameMemory& m,uint64_t time) const{
    for(const auto& t:tracks_)if(valid(t,m)){
        const auto value=t.base+uint32_t(travel(t,time)/clock_);
        if(t.word)m.write_word(t.field,uint16_t(value));else m.write_long(t.field,value);
    }
}
ElapsedMotion::Trajectory ElapsedMotion::trajectory(const GameMemory& m,GameAddress field) const {
    for(const auto& t:tracks_)if(t.field==field && !t.word && valid(t,m))
        return {int32_t(t.base),t.rate,t.remainder};
    return {int32_t(m.read_long(field)),0,0};
}
void ElapsedMotion::set(GameMemory& m,GameAddress owner,GameAddress field,int32_t rate,bool word){
    const auto value=word?m.read_word(field):m.read_long(field);

    for(auto& t:tracks_)if(t.field==field){
        const auto remainder=t.owner==owner && t.word==word && valid(t,m)?t.remainder:0;
        t={owner,field,owner?m.read_word(owner+54):uint16_t(0),word,value,value,rate,now_,generation_,remainder};
        return;
    }
    tracks_.push_back({owner,field,owner?m.read_word(owner+54):uint16_t(0),word,value,value,rate,now_,generation_,0});
}
}
