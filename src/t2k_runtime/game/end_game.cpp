#include "end_game.h"
#include "gpu_storage.h"
#include "random_table.h"
#include "hud_drawing.h"
#include <algorithm>
#include <bit>

namespace tempest2000 {
namespace {
constexpr GameAddress inputs=0xf03f60,mode=0xf03ffc,timer=0xdb3c;
void game_over_feedback(GameMemory& m,uint32_t scale,uint32_t angle) {
    m.write_long(0xf03ff4,0x4420);m.write_long(0xf03ff0,0x4420);
    const uint32_t args[]={m.read_long(0x7fac),384,uint16_t(240+m.read_word(0xea94)),
        scale,scale,angle,0xc00000,0x780000u+m.read_long(0xea9a),0,m.read_long(0x7fd4)};
    for(unsigned i=0;i<10;++i)m.write_long(inputs+4*i,args[i]);
    m.write_long(mode,2);submit_gpu_draw(m,0x81bbfa,false,true);
}
void draw_game_over(GameMemory& m) {
    m.write_long(0xe3d0,m.read_long(0xe3d0)+0x2000);
    game_over_feedback(m,500,(m.read_word(0xe3d0)&15u)-7);
    const auto x=m.read_word(0xe3c8),y=m.read_word(0xe3cc);
    m.write_word(0xe3c8,x+15);m.write_word(0xe3cc,y+17);
    const auto scale=[&](uint16_t phase){return 0x8000u+64*m.read_byte(0x30000+(phase&255));};
    const uint32_t sprite[]={0x83f400,0x150094,0x440091,scale(x),scale(y),0,0,1,0,0,0x600000};
    for(unsigned i=0;i<11;++i)m.write_long(inputs+4*i,sprite[i]);
    m.write_long(mode,4);submit_gpu_draw(m,0x81ca4a);
    if(!(m.read_word(timer)&0x8000)) {
        m.write_word(timer,m.read_word(timer)-1);
        if(!(m.read_word(timer)&0x8000))return;
    }
    if(m.read_long(0x8488)&0x22002000) {
        m.write_word(timer,50);m.write_long(0xe400,0x803cfa);m.write_long(0xe3c8,500);
    }
}
void clear_game_over(GameMemory& m) {
    game_over_feedback(m,m.read_long(0xe3c8),3);
    const auto y=114u+random_scaled(m,10).value;
    const auto x=186u+random_scaled(m,10).value;
    const auto screen=m.read_long(0x7fb0);
    for(unsigned row=0;row<3;++row)for(unsigned col=0;col<3;++col)
        m.write_word(screen+2*((y+row)*384+x+col),0);
    m.write_long(0xe3c8,m.read_long(0xe3c8)-2);
    m.write_word(timer,m.read_word(timer)-1);
    if(m.read_word(timer)&0x8000)m.write_word(0xe8b2,1);
}
}
void begin_game_over(GameMemory& m) {
    m.write_long(0xe326,0x80e5aa);m.write_word(0xea44,0);m.write_word(0xe9b4,0);m.write_word(0xea06,1);
    if(!m.read_word(0xe99e) && !m.read_word(0xe9b6)) {
        const auto reached=std::min<int16_t>(98,std::bit_cast<int16_t>(m.read_word(0x83ee)));
        const auto table=m.read_word(0xe852)?0xe9eeu:0xe9f2u;
        if(reached>std::bit_cast<int16_t>(m.read_word(table)))m.write_word(table,uint16_t(reached));
        m.write_word(table+2,uint16_t(reached));
    }
    m.write_long(0xe400,0x803b66);m.write_word(0xe3c8,0);m.write_long(0xe3d0,0);
    m.write_word(timer,10);m.write_word(0xe368,1);m.write_word(0xe36a,0);m.write_word(0xe8b2,0);
    m.write_word(0xe366,1);
}
bool advance_game_over(GameMemory& m,CartridgeEeprom& saves) {
    if(m.read_word(0xe366))return false;
    m.write_long(0xf03ff8,m.read_long(0x7fb0));
    if(m.read_long(0xe400)==0x803b66)draw_game_over(m);
    else clear_game_over(m);
    if(m.read_word(0xe854))draw_pause_overlay(m);
    if(m.read_word(0xea58)) {save_cartridge_settings(m,saves);m.write_word(0xea58,0);}
    m.write_word(0xe368,1);
    if(!m.read_word(0xe9b0) && !m.read_word(0xe8b2)) {
        m.write_word(0xe366,1);return false;
    }
    m.write_word(0xea44,0);m.write_long(0xe326,0x80e5aa);
    return true;
}
uint32_t final_score_value(GameMemory& m) {
    uint32_t score=0;
    const auto digits=m.read_long(0xc980);
    for(unsigned i=0;i<8;++i)score=10*score+(m.read_byte(digits+i)&15);
    return score;
}
}
