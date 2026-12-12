#pragma once
#include "game_memory.h"
#include "integer_operations.h"
#include <vector>

namespace tempest2000 {
// Positions are evaluated from an absolute time origin. Sampling more often
// cannot accumulate rounding error. The rate changes only on a game event.
class ElapsedMotion {
public:
    ElapsedMotion(unsigned clock,unsigned units):clock_(clock),units_(units){}
    void advance(GameMemory&,uint64_t time);
    void sample(GameMemory&,uint64_t time) const;
    void set(GameMemory&,GameAddress owner,GameAddress field,int32_t rate,bool word=false);
    struct Trajectory {
        int32_t position,rate;
        int64_t remainder;
        int64_t at(uint64_t cycles,unsigned clock,unsigned units) const {
            return int64_t(position)+(remainder+int64_t(cycles)*rate*units)/clock;
        }
    };
    Trajectory trajectory(const GameMemory&,GameAddress field) const;
    void begin_commands(){++generation_;}
    void end_commands();
    void clear(){tracks_.clear();}
    uint64_t now() const{return now_;}
    unsigned clock() const{return clock_;}
    unsigned units() const{return units_;}
    template<class A> void state(A& a){a.vec(tracks_);a.pod(now_);a.pod(generation_);}
private:
    struct Track{
        GameAddress owner,field;
        uint16_t kind;
        bool word;
        uint32_t base,last;
        int32_t rate;
        uint64_t since,generation;
        int64_t remainder;
    };
    int64_t travel(const Track&,uint64_t time) const;
    bool valid(const Track&,const GameMemory&) const;
    std::vector<Track> tracks_;
    unsigned clock_,units_;
    uint64_t now_=0,generation_=0;
};
uint64_t contact_delay(ElapsedMotion::Trajectory bullet,ElapsedMotion::Trajectory target,
                       int32_t radius,unsigned clock,unsigned units,uint64_t horizon);
inline auto word_at_rate(GameMemory& m,GameAddress object,GameAddress field,int16_t velocity){
    const auto before=m.read_word(field);
    auto result=add_word(before,uint16_t(velocity));
    if(m.motion){
        m.motion->set(m,object,field,velocity,true);
        result.value=before;result.flags.negative=int16_t(before)<0;result.flags.zero=before==0;
    }
    return result;
}
inline auto move_at_rate(GameMemory& m,GameAddress owner,GameAddress field,uint32_t velocity){
    const auto before=m.read_long(field);
    auto result=add_long(before,velocity);
    if(m.motion){m.motion->set(m,owner,field,int32_t(velocity));result.value=before;result.flags.negative=int32_t(before)<0;result.flags.zero=before==0;}
    return result;
}
inline auto subtract_at_rate(GameMemory& m,GameAddress owner,GameAddress field,uint32_t velocity){
    const auto before=m.read_long(field);
    auto result=subtract_long(before,velocity);
    if(m.motion){m.motion->set(m,owner,field,int32_t(0u-velocity));result.value=before;result.flags.negative=int32_t(before)<0;result.flags.zero=before==0;}
    return result;
}
}
