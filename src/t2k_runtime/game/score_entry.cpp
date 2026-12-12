#include "native_buffers.h"
#include "score_entry.h"
#include "fireworks.h"
#include "hud_drawing.h"
#include "gpu_storage.h"
#include "object_lists.h"
#include "priority_drawing.h"
#include "world_drawing.h"
#include <array>
namespace tempest2000 {
namespace {
constexpr GameAddress inputs=0xf03f60,letters=0xe8d6,count=0xe8e6,capacity=0xe8e8;
constexpr GameAddress position=0xe3c8,cursor=0xe3d4,step=0xe3cc,timer=0xe3d0;
constexpr GameAddress routine=0xe326,waiting=0x8068f4,turning=0x806a08,idle=0x80e5aa;
void step_letter(GameMemory& m,uint16_t direction) {
    m.write_word(step,direction);m.write_word(timer,16);m.write_long(routine,turning);
}
}
void request_score_letters(GameMemory& m,ScorePrompt prompt) {
    constexpr uint32_t headings[][3]={{0x8140cd,0x8140de,0x8140f2},
        {0x81414a,0x81415c,0x81416c},{0x81410c,0x81411a,0x81412d}};
    const bool brag=prompt==ScorePrompt::Brag;
    m.write_word(count,brag?5:3);m.write_word(0xe99c,brag?2:3);
    for(unsigned i=0;i<3;++i)m.write_long(0xe8ea+4*i,headings[unsigned(prompt)][i]);
    m.write_long(routine,idle);m.write_word(0xe366,0);
}
void start_letter_selector(GameMemory& m) {
    initialize_objects(m,{});m.write_word(0xea8e,1);m.write_word(capacity,m.read_word(count));
    m.write_long(cursor,letters);
    for(unsigned i=0;i<m.read_word(count);++i)m.write_byte(letters+i,'.');
    m.write_byte(letters+m.read_word(count),0);m.write_long(position,0);
    m.write_long(0xf03ff8,0x50000);m.write_long(0xf03ffc,0);submit_gpu_draw(m,0x81a526);
    centered_text(m,m.read_long(0xe8ea),0x7848,40);centered_text(m,m.read_long(0xe8ee),0x7848,60);
    centered_text(m,m.read_long(0xe8f2),0x7b58,80);
    centered_text(m,0x814085,0x7b58,180);centered_text(m,0x814098,0x7b58,190);
    centered_text(m,0x8140b5,0x7b58,200);
    start_fireworks(m,0x810fb4);
    const auto layer=address::beasties+64;
    m.write_long(layer,(uint32_t(uint16_t(-8-m.read_word(0xea90)))<<16)|200);
    m.write_long(layer+4,uint32_t(60+m.read_word(0xea92))<<16);
    m.write_word(layer+8,36);m.write_word(layer+10,36);m.write_long(layer+12,0);
    m.write_long(layer+16,0x50000);m.write_word(layer+20,1);m.write_long(0xe32a,idle);
    m.write_long(0xe400,0x806a44);m.write_long(routine,waiting);
    m.write_word(0xe368,1);m.write_word(0xe36a,0);m.write_word(0xe8b2,0);m.write_word(0xe366,1);
}
void update_letter_selector(GameMemory& m,bool rotating) {
    advance_fireworks(m);
    if(rotating) {
        const auto delta=int32_t(int16_t(m.read_word(step)));
        m.write_long(position,(m.read_long(position)+delta)&0x7ff);
        m.write_word(timer,m.read_word(timer)-1);
        if(!m.read_word(timer))m.write_long(routine,waiting);
        return;
    }
    const auto pad=m.read_long((m.read_byte(0x80b0)&8)?0x848c:0x8488);
    const unsigned letter=(m.read_long(position)>>6)&31;
    if(pad&0x22002000) {
        if(letter==31) {
            m.write_byte(m.read_long(cursor),0);
            m.write_word(0xe8b2,1);m.write_long(routine,idle);return;
        }
        if(letter==30) {
            if(m.read_word(count)!=m.read_word(capacity)){
                m.write_byte(m.read_long(cursor),'.');m.write_long(cursor,m.read_long(cursor)-1);
                m.write_word(count,m.read_word(count)+1);step_letter(m,0);return;
            }
        } else {
            m.write_word(count,m.read_word(count)-1);
            if(!m.read_word(count)){m.write_word(0xe8b2,1);m.write_long(routine,idle);return;}
            m.write_long(cursor,m.read_long(cursor)+1);step_letter(m,0);return;
        }
    }
    if(pad&0x00400000)step_letter(m,4);
    else if(pad&0x00800000)step_letter(m,uint16_t(-4));
}
bool draw_letter_selector(GameMemory& m,CartridgeEeprom& saves) {
    if(m.read_word(0xe366))return false;
    m.write_long(0xf03ff8,m.read_long(0x7fb0));m.write_long(0xf03ffc,0);
    m.write_long(0xf03ff0,0x4420);m.write_long(0xf03fec,0);submit_gpu_draw(m,0x81a526);
    draw_scene_objects(m);
    const bool previous_batch=m.batch_pixel_art;
    m.batch_pixel_art=m.native_buffers && m.native_buffers->gpu_pages;
    unsigned letter=28;
    for(int x=192-int(m.read_long(position))-256;x<=384;x+=64,letter=(letter+1)&31) {
        if(x<0)continue;
        const auto ch=m.read_byte(0x814190+letter);
        if(!ch)break;
        constexpr GameAddress font=0x79d0;
        const auto page=m.read_long(font),dimensions=m.read_long(font+4);
        const uint32_t glyph[]={page,m.read_long(font+8+4*(ch-32)),dimensions,0x10000,
            0x10000u+(uint32_t(std::abs(192-x))<<11),0,0,1,uint32_t(x-8),m.read_word(0x18d36)?116u:106u};
        for(unsigned i=0;i<10;++i)m.write_long(inputs+4*i,glyph[i]);
        m.write_long(0xf03ffc,4);submit_gpu_draw(m,0x81d0da);
    }
    if(m.batch_pixel_art && !previous_batch)m.native_buffers->end_text(m.read_long(0xf03ff8));
    m.batch_pixel_art=previous_batch;
    if(m.read_long(routine)!=idle)m.write_byte(m.read_long(cursor),m.read_byte(0x814190+((m.read_long(position)>>6)&31)));
    centered_text(m,letters,0x79d0,150);
    if(m.read_word(0xe854))draw_pause_overlay(m);
    if(m.read_word(0xea58)){save_cartridge_settings(m,saves);m.write_word(0xea58,0);}
    m.write_word(0xe368,1);
    if(!m.read_word(0xe9b0) && !m.read_word(0xe8b2)){m.write_word(0xe366,1);return false;}
    m.write_word(0xea44,0);m.write_long(routine,idle);return true;
}
}
