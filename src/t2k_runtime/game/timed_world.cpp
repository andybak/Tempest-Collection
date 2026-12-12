#include "timed_world.h"
#include "player_placement.h"
#include "object_lists.h"
#include "camera.h"
#include <algorithm>
#include <bit>

namespace tempest2000 {
namespace {
int32_t part(int32_t delta,uint32_t fraction){
    return int32_t(int64_t(delta)*fraction/65536);
}
void move_word(GameMemory& m,GameAddress address,int32_t delta,uint32_t phase){
    m.write_word(address,uint16_t(m.read_word(address)+part(delta,phase)));
}
void pose(GameMemory& m,GameAddress o,uint32_t phase){
    if(m.read_word(o+50) || !m.read_word(o+34))return;
    if(int16_t(m.read_word(o+34))<0)return; // waiting for the spawn reveal
    auto roll=[&](int32_t delta){move_word(m,o+28,delta,phase);};
    switch(m.read_word(o+54)){

    case 2:if(m.read_word(o+24)==1)roll(int16_t(m.read_word(o+20)));break;
    case 15:case 16:{
        if(m.timed_player==o)break;
        auto velocity=m.read_long(o+20);
        m.write_long(o+20,uint32_t(part(int32_t(velocity),phase)));
        move_claw_on_web(m,o);
        m.write_long(o+20,velocity);
        break;
    }
    case 30:{
        if(int16_t(m.read_word(o+48))<0)break;
        // Duel keeps the solid draw identifier in the claw header. Its shield
        // follows the same rim position, including in the opposite view.
        const auto header=m.read_long(o),velocity=m.read_long(o+20);
        m.write_long(o+20,uint32_t(part(int32_t(velocity),phase)));
        move_claw_on_web(m,o);
        m.write_long(o,header);m.write_long(o+20,velocity);
        const auto shield=m.read_long(m.read_long(o+56)+56);
        for(unsigned offset:{4u,8u,16u})m.write_long(shield+offset,m.read_long(o+offset));
        break;
    }
    case 24:move_word(m,o+44,1,phase);break;
    case 25:
        if(int16_t(m.read_word(o+48))>=0)move_word(m,o+48,-4,phase);
        else if(m.read_word(o+44)!=10) move_word(m,o+44,5,phase);
        break;
    case 26:move_word(m,o+30,3,phase);break;
    case 29:
        if(int16_t(m.read_word(o+32))<0) move_word(m,o+36,int16_t(m.read_word(o+38)),phase);
        break;

    }
}
}
void advance_world_picture(GameMemory& m,uint32_t phase){
    if(!phase)return;

    if(m.read_long(0xe326)!=0x80c960)return;
    // The camera advances a signed fixed distance towards its current target.
    const auto x=m.read_long(0xe332),y=m.read_long(0xe336),z=m.read_long(0xe33a);
    const auto angle=m.read_word(0xe388);
    move_camera(m);
    const uint32_t base[]={x,y,z};
    for(unsigned i=0;i<3;++i){
        const auto addr=0xe332+4*i;
        m.write_long(addr,base[i]+uint32_t(part(int32_t(m.read_long(addr)-base[i]),phase)));
    }
    m.write_word(0xe388,uint16_t(angle+part(int16_t(m.read_word(0xe388)-angle),phase)));
    for(auto o=m.read_long(address::active_objects);o!=no_object;o=m.read_long(o+60))pose(m,o,phase);
}
}
