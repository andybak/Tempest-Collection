#include "priority_drawing.h"
#include "draw_preparation.h"
#include "native_buffers.h"
#include "frame_scene_updates.h"
#include "gpu_storage.h"
#include "object_lists.h"
#include "random_table.h"
#include <array>
#include <bit>
#include <stdexcept>

namespace tempest2000 {
namespace {
using Position=std::array<uint32_t,3>;
constexpr GameAddress inputs=0xf03f60, mode=0xf03ffc, horse=0x81eb52, xcamel=0x81d0da;
void send(GameMemory& m,GameAddress program,uint32_t selector,std::initializer_list<uint32_t> params) {
    auto cursor=inputs;
    for (auto p:params) {m.write_long(cursor,p);cursor+=4;}
    m.write_long(mode,selector);
    submit_gpu_draw(m,program);
}
void polygon(GameMemory& m,GameAddress shape,Position pos,uint32_t angle,uint32_t center=9,double fraction=0,GameAddress claw=0) {
    prepare_solid_draw(m,shape,{pos,{center,9},angle},false,{});
    m.solid_angle_fraction=fraction;
    submit_gpu_draw(m,horse,false,false,claw);
    m.solid_angle_fraction=0;
}
void rotated_copies(GameMemory& m,GameAddress shape,Position pos,uint32_t angle,
                    unsigned count,unsigned increment,uint32_t center=9) {
    for (unsigned i=0;i<count;++i) {
        polygon(m,shape,pos,angle,center);
        angle=(angle&~255u)|uint8_t(angle+increment);
    }
}
void ring(GameMemory& m,GameAddress program,unsigned selector,Position p,uint32_t count,
          uint32_t color,uint32_t radius,uint32_t phase) {
    send(m,program,selector,{count,p[0],p[1],p[2],color,radius,phase});
}
void beam(GameMemory& m,Position from,Position to) {
    const auto frame=m.read_word(0xe37e);
    send(m,0x81e10e,0,{from[0],from[1],from[2],to[0],to[1],to[2],
                        0x80u|(frame&15u),32,1u|(frame&255u)});
}
void draw_pickup(GameMemory& m,GameAddress o,Position p) {
    const auto phase=uint8_t(m.read_word(0xe37e));
    const auto timer=m.read_word(o+48);
    if (!(timer&0x8000)) {
        ring(m,xcamel,6,p,20,pulse_color(m,phase),uint32_t(timer)<<16,phase);
        for (int shift=3;shift>=0;--shift) {
            const auto distance=std::bit_cast<int16_t>(uint16_t(300-timer))>>shift;
            ring(m,xcamel,7,p,24,pulse_color(m,uint8_t(timer)),uint32_t(distance)<<16,0);
        }
        return;
    }
    if (m.read_word(o+44)==10) polygon(m,0x68fc,p,p[2]>>16);
    for (unsigned i=0;i<4;++i) {
        ring(m,xcamel,6,p,12,pulse_color(m,uint8_t(p[2]>>16)),uint32_t(m.read_word(o+44))<<16,phase);
        p[2]-=0x80000;
    }
}
void draw_gate(GameMemory& m,GameAddress o,Position p,uint32_t angle) {
    const bool psychedelic=m.read_word(0xe8c0)!=0;
    if (!psychedelic&&((m.read_word(o+8)^m.read_word(0xe336))&0x8000)) return;
    switch (m.read_word(o+42)) {
    case 0:break;
    case 1:polygon(m,0x69a0,p,0);break;
    case 2:polygon(m,0x69a0,p,128);break;
    case 3:polygon(m,0x69f0,p,0);break;
    case 4:polygon(m,0x6a5c,p,0);break;
    default:throw std::runtime_error("Unknown gate icon");
    }
    if (psychedelic) {
        Position actual={m.read_long(o+4)-m.read_long(0xe332),m.read_long(o+8)-m.read_long(0xe336),
                         m.read_long(o+12)-m.read_long(0xe33a)};
        ring(m,xcamel,6,actual,128,pulse_color(m,uint8_t(m.read_word(0xe37e)*2))&15,
             0x130000,actual[2]>>16);
    } else {
        const auto variant=m.read_word(o+20);
        const auto shape=m.read_long(0x80600e + std::bit_cast<int16_t>(uint16_t(variant*4)));
        rotated_copies(m,shape,p,angle,8,32,18);
    }
}
void draw_duel_claw(GameMemory& m,GameAddress o,Position p,uint32_t angle) {
    const auto phase=m.read_word(o+48),frame=m.read_word(0xe37e);
    if (phase&0x8000) {
        const auto size=uint32_t(uint8_t(0-phase)),radius=size*4;
        send(m,horse,2,{p[0],p[1],p[2],radius,0,frame&255u,m.read_long(0x807494),
            m.read_long(0x807498),m.read_long(0x80749c),m.read_long(0x8074a0),
            0xf0u|((255-(size>>2))&15),255-radius});
        return;
    }
    if (phase) {
        auto r=phase;
        for (unsigned i=0;i<4;++i) {
            const auto color=pulse_color(m,uint8_t(r));
            ring(m,horse,1,p,8,color,uint32_t(r)<<16,color);
            r>>=1;
        }
        if (!(frame&4)) return;
    }
    auto index=(m.read_long(o+16)>>13)&7;
    if (m.read_word(o+40)==0x8f) index+=8;
    polygon(m,m.read_long(0x8110d2+index*4),p,angle,9,0,o);
}
void draw_duel_ball(GameMemory& m,GameAddress o,Position p) {
    if (!(m.read_word(o+18)&0x8000)) {
        auto claw=m.read_long(0xcb08);
        if (std::bit_cast<int16_t>(uint16_t(m.read_word(o+12)-110))>=0) claw=m.read_long(claw+56);
        auto z=m.read_long(claw+12);
        if (m.read_word(0xe9a2)) z=(220u<<16)-z;
        beam(m,p,{m.read_long(claw+4)-m.read_long(0xe332),m.read_long(claw+8)-m.read_long(0xe336),z-m.read_long(0xe33a)});
    }
    const auto cube=m.read_long(0xca54);
    for (unsigned i=0;i<3;++i) {
        m.write_long(inputs+4+4*i,p[i]);
        m.write_long(cube+24+4*i,m.read_word(o+28+i*2)&255);
    }
    for (unsigned i=0;i<12;++i) m.write_long(inputs+16+4*i,m.read_long(cube+4*i));
    m.write_long(inputs+64,0x88);m.write_long(0xf03fd4,0xfffffffe);
    m.write_long(mode,2);submit_gpu_draw(m,0x81afae);
}

void draw_solid(GameMemory& m,GameAddress o,bool reverse) {
    const auto x=m.read_long(o+4),z=m.read_long(o+12);
    Position p={(reverse?0u-x:x)-m.read_long(0xe332),m.read_long(o+8)-m.read_long(0xe336),
                (reverse?(220u<<16)-z:z)-m.read_long(0xe33a)};
    if (p[2]&0x80000000u) return;
    uint32_t angle=uint8_t(reverse?0-m.read_word(o+28):m.read_word(o+28));
    const auto type=uint16_t(0-m.read_word(o+2)),frame=m.read_word(0xe37e);
    const GameMemory::RoleScope role(m,role_for_solid(type));
    const auto centered=[&](GameAddress shape) {
        const auto offset=m.read_word(o+36);
        const auto center=uint16_t(m.read_word(0xe9a2)?9+offset:9-offset);
        double fraction=0;
        if(m.read_word(o+54)==2 && m.read_word(o+24)==1){
            const auto turn=int16_t(m.read_word(o+20))*m.picture_tick_fraction;
            fraction=(turn-int(turn))*(reverse?-1:1);
            if(type==23)fraction*=2;
        }
        polygon(m,shape,p,angle,uint32_t(int32_t(std::bit_cast<int16_t>(center))),fraction);
    };
    switch(type) {
    case 0:return;
    case 1:centered(0x6238);return;
    case 2:{
        const auto color=pulse_color(m,uint8_t(frame*4));
        for (unsigned i=0;i<4;++i) m.write_word(0x6398+4+i*16,color);
        polygon(m,0x6398,p,uint8_t(angle+frame*4),9,4*m.picture_tick_fraction);return;
    }
    case 3:{
        const double spin=(reverse?-4.:4.)*m.picture_tick_fraction;
        for(unsigned i=0;i<3;++i){
            polygon(m,0x6840,p,angle,9,spin-std::trunc(spin));
            angle=uint8_t(angle+0x55);
        }
        return;
    }
    case 4:
    case 6:{
        const auto saved=m.read_word(address::random_position);
        if (type==4) m.write_word(address::random_position,frame>>2);
        else angle=uint8_t(angle+frame);
        for (int i=4;i>=0;--i) {
            const auto color=m.read_byte(0x813f56+i);
            const auto part=[&](GameAddress shape) {
                m.write_byte(shape+5,color);m.write_byte(shape+21,color);
                polygon(m,shape,p,angle);
            };
            if (type==4) part((random_byte(m,0).value&1)?0x6490:0x64c4);
            else {part(0x64c4);part(0x6490);}
            angle=uint8_t(angle+0x33);
        }
        if (type==4) m.write_word(address::random_position,saved);
        return;
    }
    case 5:
    case 8:{
        const auto pulse=m.read_word(0xdb3a)&15;
        const auto shape=m.read_long(0x813f5c+4*pulse);
        if (type==8) {
            p[0]=(p[0]&0xffff0000u)|(4*pulse);
            rotated_copies(m,shape,p,uint8_t(angle+frame),2,128);
        } else {
            const auto center=m.read_word(o+34)==3?uint16_t(9-m.read_word(o+36)):9;
            polygon(m,shape,p,angle,uint32_t(int32_t(std::bit_cast<int16_t>(uint16_t(center)))));
        }
        return;
    }
    case 7:case 14:case 20:{
        const auto origin=type==14&&(m.read_word(o+36)&0x8000)?0x8300d7u:0x7300d7u;
        send(m,0x81ca4a,type==14?3:4,{0x83f400,origin,0xf000f,0x8000,0x8000,0,0,1,p[0],p[1],p[2]});
        return;
    }
    case 9:{
        const auto draw=prepare_effect_draw(m,o,0,EffectPreparation::pixel_explosion,{});
        submit_gpu_draw(m,draw.program,draw.particle_pixels);return;
    }
    case 10:draw_pickup(m,o,p);return;
    case 11:draw_gate(m,o,p,angle);return;
    case 12:draw_duel_claw(m,o,p,angle);return;
    case 13:polygon(m,0x6ad4,p,angle);return;
    case 15:rotated_copies(m,0x6c6c,p,angle,8,32);return;
    case 16:rotated_copies(m,0x6aa0,p,uint8_t(m.read_word(o+46)),3,0x55,m.read_word(o+30)&255);return;
    case 17:{
        auto radius=uint32_t(m.read_word(o+44))<<16;auto count=m.read_word(o+46);
        for (unsigned i=0;i<3;++i) {
            ring(m,horse,1,p,count,pulse_color(m,uint8_t(radius>>16)),radius,uint8_t(frame));
            p[2]-=0x40000;radius*=2;count-=2;
        }
        return;
    }
    case 18:draw_duel_ball(m,o,p);return;
    case 19:centered(0x6ca0);return;
    case 21:centered(0x6d00);return;
    case 22:centered(0x6d5c);return;
    case 23:{
        if (m.read_word(o+24)==1) angle*=2;
        constexpr GameAddress horns[]={0x6de0,0x6e9c,0x6f00,0x6f00};
        for (unsigned i=0;i<=(m.read_word(o+46)&3);++i) centered(horns[i]);
        return;
    }
    case 24:polygon(m,0x6f00,p,angle);return;
    case 25:polygon(m,0x6e9c,p,angle);return;
    case 26:
        if (m.read_word(o+20)==2) {
            m.write_long(0xf03efc,192);m.write_long(0xf03ef8,uint16_t(120+m.read_word(0xea96)));
            beam(m,{p[0],p[1],190u<<16},p);
        }
        polygon(m,0x6f64,p,angle);return;
    default:throw std::runtime_error("Unknown solid priority draw type");
    }
}
}

void draw_priority_objects(GameMemory& m,bool duel,BoltFractions* fractions) {
    m.write_long(0xf03efc,duel?NativeBuffers::duel_center_x(m,false):192);
    m.write_long(0xf03ef8,uint16_t(120+m.read_word(0xea96)));
    if (duel) m.write_word(0xe9a2,0);
    auto item=m.read_long(address::active_priority);
    while (item!=no_object) {
        const auto object=m.read_long(item);
        draw_solid(m,object,false);
        if (fractions) {
            // soldraw leaves relative Z, X and Y in D1..D3. unlinkprior
            // leaves the next list pointer in D0, ending with -1.
            *fractions={uint16_t(m.read_long(item+8)>>16),
                        uint16_t((m.read_long(object+12)-m.read_long(0xe33a))>>16),
                        uint16_t((m.read_long(object+4)-m.read_long(0xe332))>>16),
                        uint16_t((m.read_long(object+8)-m.read_long(0xe336))>>16)};
        }
        const auto next=m.read_long(item+8);
        if (duel && (next&0x80000000u)) break;
        if (!duel) remove_first_priority(m,item,{});
        item=next;
    }
    if (!duel||item==no_object) return;
    m.write_long(0xf03efc,NativeBuffers::duel_center_x(m,true));m.write_word(0xe9a2,1);
    while(item!=no_object) {
        draw_solid(m,m.read_long(item),true);
        const auto previous=m.read_long(item+4);
        remove_last_priority(m,item,{});
        item=previous;
    }
}
}

