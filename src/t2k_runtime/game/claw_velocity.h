#pragma once
#include <bit>
#include <cstdint>
namespace tempest2000 {
// Original clawcon ($80CCCA) up to domove ($80CDAC). No drawing or host input policy.
struct ClawVelocityState {
    uint32_t velocity=0,acceleration=0,rotary[2]={};
};
struct ClawControl {uint32_t buttons=0;uint8_t systemFlags=0;uint16_t demo=0,whichClaw=0,swap=0;};
inline int32_t signed32(uint32_t v){return std::bit_cast<int32_t>(v);}
inline void claw_velocity(ClawVelocityState& s,const ClawControl& c){
    auto directions=(c.buttons>>16)&0xc0;
    if(!directions){s.velocity=0;return;}
    if((c.systemFlags&0x18)&&!c.demo){
        unsigned slot=c.whichClaw==1?0:1;
        if((c.whichClaw==1&&(c.systemFlags&8))||(c.whichClaw==2&&(c.systemFlags&16))){
            s.velocity=s.rotary[slot];s.rotary[slot]=0;s.acceleration=0;
            if(slot&&c.swap)s.velocity=0u-s.velocity;
            return;
        }
    }
    bool right=(directions&0x80)!=0;if(c.swap)right=!right;
    if(right){
        if(signed32(s.velocity)<0){s.velocity=0;return;}
        uint32_t next=s.velocity+s.acceleration;
        if(signed32(next)<=0x6000)s.velocity=next;
    }else{
        if(signed32(s.velocity)>0){s.velocity=0;return;}
        uint32_t next=s.velocity-s.acceleration;
        if(signed32(next)>=-0x6000)s.velocity=next;
    }
}
}
