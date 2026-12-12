#include "bonus_course.h"
#include "native_buffers.h"
#include "elapsed_motion.h"
#include "particle_renderer.h"
#include "photon_field.h"
#include "gpu_storage.h"
#include "gpu_framebuffer.h"
#include "hud_drawing.h"
#include "title_screen.h"
#include "world_drawing.h"
#include "frame_scene_updates.h"
#include "object_lists.h"
#include "sound_effects.h"
#include "scoring.h"
#include "camera.h"
#include "random_table.h"
#include <bit>
#include <algorithm>
#include <cstdlib>
#include <cmath>

namespace tempest2000 {
namespace {
constexpr GameAddress ground=0x83ea,speed=0x7d34,psychedelic=0xe8c0,input=0xf03f60,mode=0xf03ffc;
constexpr GameAddress course=0xe8aa,gate_delay=0xe8ae,gate_distance=0x7fda;
constexpr GameAddress x_axis=0x7ce0,y_axis=0x7cfc;
int32_t signed_value(uint32_t value){return std::bit_cast<int32_t>(value);}
void set_bonus_layer(GameMemory& m,uint16_t y,uint16_t x_fraction,uint16_t y_fraction) {
    const auto layer=address::beasties+128;
    m.write_long(layer,(uint32_t(uint16_t(-8-m.read_word(0xea90)))<<16)|x_fraction);
    m.write_long(layer+4,(uint32_t(uint16_t(y+m.read_word(0xea92)))<<16)|y_fraction);
    m.write_word(layer+8,36);m.write_word(layer+10,36);m.write_word(layer+12,0);
    m.write_word(layer+14,8);m.write_long(layer+16,0x50000+64*768);m.write_word(layer+20,1);
}
void begin_draw_loop(GameMemory& m) {
    m.write_word(0xe368,1);m.write_word(0xe36a,0);m.write_word(0xe8b2,0);m.write_word(0xe366,1);
}
void steer_axis(GameMemory& m,GameAddress axis,unsigned buttons) {
    const auto value=m.read_long(axis),velocity=m.read_long(axis+4),accel=m.read_long(axis+8);
    const auto limit=m.read_long(axis+24),maximum=m.read_long(axis+16),minimum=m.read_long(axis+20);
    auto next=velocity;
    if(buttons&1) {
        if(minimum!=maximum && signed_value(value-minimum)<0){m.write_long(axis+4,0);return;}
        if(signed_value(velocity+limit)>=0)next-=accel;
    } else if(buttons&2) {
        if(minimum!=maximum && signed_value(value-maximum)>=0){m.write_long(axis+4,0);return;}
        if(signed_value(velocity-limit)<0)next+=accel;
    } else {
        const auto friction=m.read_long(axis+12);
        const auto magnitude=signed_value(velocity)<0?0u-velocity:velocity;
        if(signed_value(magnitude-friction)<0){m.write_long(axis+4,0);return;}
        next-=signed_value(velocity)<0?0u-friction:friction;
    }
    m.write_long(axis+4,next);m.write_long(axis,move_at_rate(m,0,axis,next).value);
}
void spawn_next_gate(GameMemory& m) {
    const auto distance=m.read_long(gate_distance)-m.read_long(speed);
    m.write_long(gate_distance,distance);
    if(signed_value(distance)>=0)return;
    m.write_word(gate_distance,m.read_word(gate_distance)+12);
    if(m.read_word(gate_delay)&0x8000)return;
    m.write_word(gate_delay,m.read_word(gate_delay)-1);
    if(!(m.read_word(gate_delay)&0x8000))return;
    const auto command=m.read_long(course);
    m.write_word(gate_delay,m.read_byte(command));
    int x=std::bit_cast<int8_t>(m.read_byte(command+1)),y=std::bit_cast<int8_t>(m.read_byte(command+2));
    if(m.read_word(psychedelic)){x=-x;m.write_word(gate_delay,8);}
    const auto type=m.read_byte(command+3);
    if(type&128){m.write_word(gate_delay,0xffff);return;}
    m.write_long(course,command+4);
    const auto object=m.read_long(address::free_objects);
    m.write_long(object,0xfffffff5);m.write_long(object+4,uint32_t(x)<<16);m.write_long(object+8,uint32_t(y)<<16);
    m.write_long(object+12,0xff0000);m.write_word(object+42,type);m.write_word(object+34,1);
    m.write_word(object+50,0);m.write_word(object+54,27);m.write_word(object+20,0);
    m.write_word(0x7fd8,m.read_word(0x7fd8)-1);
    if(m.read_word(0x7fd8)&0x8000){m.write_word(object+20,1);m.write_word(0x7fd8,2);}
    insert_object(m,object,{});
}
void feedback(GameMemory& m,uint32_t x_scale,uint32_t y_scale,bool history=false) {
    m.write_long(0xf03ff4,0x4420);m.write_long(0xf03ff0,0x4420);
    const uint32_t args[]={m.read_long(0x7fac),384,uint16_t(240+m.read_word(0xea94)),x_scale,y_scale,
        m.read_word(0xe3d0)&255u,0xc00000,0x780000u+m.read_long(0xea9a),0,m.read_long(0x7fd4)};
    for(unsigned i=0;i<10;++i)m.write_long(input+4*i,args[i]);
    m.write_long(mode,2);submit_gpu_draw(m,0x81bbfa,false,history);
}
void begin_victory(GameMemory& m,BonusCourse& run) {
    // BlitBlock retains the incoming X coordinate when clearing this strip.
    for(unsigned i=64*768;i<112*768;i+=4)m.write_long(0x50000+i,0);
    m.write_word(0xea0c,21);
    for(auto pitch:{0x160u,0x162u}) {
        m.write_word(0xea0e,101);m.write_long(0xea12,pitch);play_selected_effect(m,{});
    }
    m.write_long(0xf03ff8,0x50000);centered_text(m,0x814281,0x7848,75);
    if(int16_t(m.read_word(0x83ee))<90) {
        m.write_word(0x83ee,m.read_word(0x83ee)+4);m.write_word(0xaa2a,m.read_word(0xaa2a)+4);
        set_bonus_layer(m,442,75,0);
    }
    award_score(m,11,{});m.write_long(0xe400,0x8058b4);m.write_long(0xe326,0x805958);
    m.write_word(0xe3d4,0);m.write_word(0xe8a6,0);m.write_word(0xe8a8,0);m.write_word(0xe3c8,400);
    m.write_word(0xea44,m.read_word(0xe9b4));begin_draw_loop(m);run.phase=BonusPhase::Victory;
}
void draw_victory_picture(GameMemory& m,uint16_t frame) {
    const int32_t x=std::bit_cast<int8_t>(m.read_byte(0x815a46+(frame&255)))*32;
    const int32_t y=std::bit_cast<int8_t>(m.read_byte(0x815a46+((frame+64)&255)))*64;
    const uint32_t scale=0x6000+x*2;
    const uint32_t args[]={0x820000,0x6e0089,0x4400b2,scale,scale,uint32_t(x),uint32_t(y),1,0,0,0x220000};
    m.write_long(0x7fd4,0xe50000);m.write_long(mode,4);
    for(unsigned i=0;i<11;++i)m.write_long(input+4*i,args[i]);
    submit_gpu_draw(m,0x81ca4a,true);
}
void draw_victory(GameMemory& m) {
    const auto frame=m.read_word(0xe37e);
    // (collection) through the GPU feedback history, as the title: on the CPU at 4K this zoom took 35-45 ms a frame
    draw_title_feedback(m,uint8_t(std::abs(int((frame>>2)&127)-63)-31),true);
    m.write_long(0xe3d0,0x220000);m.write_byte(0xe3d4,m.read_byte(0xe3d4)+1);
    m.write_byte(0xe3d5,m.read_byte(0xe3d4)+64);
    draw_victory_picture(m,frame);
}
void draw_gates(GameMemory& m,bool precise_ground=false) {
    const auto frame=m.read_word(0xe37e);
    if(m.read_word(psychedelic)) {
        feedback(m,468,484,true);
        const auto pulse=uint32_t(std::abs(int(frame&127)-63));
        const uint32_t args[]={0,0,0x400000,pulse+4,0,frame&255u,128,16,2,8,pulse_color(m,uint8_t(frame))&0xf0u,pulse};
        for(unsigned i=0;i<12;++i)m.write_long(input+4*i,args[i]);
        m.write_long(mode,4);submit_gpu_draw(m,0x81e10e);
    } else {
        m.write_long(mode,0);m.write_long(0xf03ff0,0x4420);m.write_long(0xf03fec,0);submit_gpu_draw(m,0x81a526);
        const uint32_t stars[]={0,0,m.read_long(0xe33a)+m.read_long(0xdb66),0x31000,m.read_long(0xdff4),m.read_long(0xdff8)};
        for(unsigned i=0;i<6;++i)m.write_long(input+4+4*i,stars[i]);
        m.write_long(mode,3);submit_gpu_draw(m,0x81a526);
        const uint32_t args[]={0x884000,m.read_long(0xe8a2),(precise_ground?m.read_long(ground)&0x01ffffffu:uint32_t(m.read_word(ground)&511)<<16),
            m.read_long(0xe896),0,m.read_long(0xe89a),frame&255u};
        for(unsigned i=0;i<7;++i)m.write_long(input+4*i,args[i]);
        m.write_long(mode,1);submit_gpu_draw(m,0x81e10e);
    }
    draw_scene_objects(m);
}
constexpr GameAddress tunnel_axis=0x7d18, ring_table=0x31000, generators=0x7f7a;
constexpr GameAddress depth=0xe3dc, collapse=0xe3d4, celebration=0xe8be, trail=0xe8b6;
constexpr GameAddress trail_index=0xe8b4, trail_table=0x16ae40;
void initialize_tunnel(GameMemory& m) {
    m.write_word(0xe366,0);m.write_long(0xea6e,0);m.write_word(0xea3e,200);m.write_word(0xea06,4);
    const auto level=m.read_word(0xe9d2);
    m.write_long(0xe3c8,m.read_long(0x8151ba+4*(level&7)));m.write_long(0xe3d8,uint32_t((level>>4)&3)<<16);
    m.write_word(0xe9d2,level+1);
    for(unsigned i=0;i<64;++i){
        const auto row=ring_table+16*i;
        m.write_long(row,32);m.write_long(row+4,(i<<24)|0x20ff00);
        m.write_long(row+8,(2*i<<24)|0x30b000);m.write_long(row+12,0xe2408f00);
    }
    m.write_long(depth,0);m.write_word(collapse,0xffff);m.write_word(celebration,0xffff);
    m.write_long(tunnel_axis,0);m.write_long(tunnel_axis+4,0);
    for(unsigned i=0;i<6;++i)m.write_long(0xe332+4*i,0);
    for(unsigned i=0;i<512;i+=4)m.write_long(trail_table+i,0);
    m.write_word(trail_index,0);m.write_long(trail,0x30000);m.write_word(0xdb60,0);
    m.write_word(0xe8ba,0);m.write_word(0xe8bc,63);m.write_word(0xe8b0,1);
    m.write_long(0xe326,0x804c92);m.write_long(0xe400,0x804dec);
    m.write_word(0xea44,m.read_word(0xe9b4));begin_draw_loop(m);
}
void tunnel_generators(GameMemory& m) {
    const unsigned count=int16_t(m.read_word(celebration))<0?2:3;
    m.write_word(0x7faa,m.read_word(0x7faa)-1);
    if(int16_t(m.read_word(0x7faa))<0){
        m.write_word(0x7faa,800);
        for(unsigned i=0;i<count;++i){
            const auto p=generators+16*i;
            m.write_word(p+2,4*(1+(random_byte(m,0).value&15)));
            m.write_word(p+6,4*(1+(random_byte(m,0).value&7)));
            m.write_word(p+10,2*random_byte(m,0).value);
            m.write_word(p+14,16+(random_byte(m,0).value&127));
        }
    }
    m.write_word(0xdb60,m.read_word(0xdb60)+m.read_word(0xe8ba));
    for(unsigned i=0;i<count;++i){
        const auto p=generators+16*i;
        for(unsigned j=0;j<8;j+=4){
            auto velocity=int16_t(m.read_word(p+j+2));
            auto next=int16_t(m.read_word(p+j)+velocity);
            if(next<0 || next>(j?4094:4095)){velocity=-velocity;next=int16_t(next+velocity);}
            m.write_word(p+j,next);m.write_word(p+j+2,velocity);
        }
        for(unsigned j=8;j<16;j+=4)m.write_word(p+j,m.read_word(p+j)+m.read_word(p+j+2));
    }
}
void tunnel_stars(GameMemory& m) {
    m.write_long(mode,0);m.write_long(0xf03ff0,0x4420);m.write_long(0xf03fec,0);submit_gpu_draw(m,0x81a526);
    m.write_long(input,32);m.write_long(input+20,84);m.write_long(mode,1);
    const auto dx=m.read_word(0xe9da),dy=m.read_word(0xe9de);
    uint16_t x=dx,y=dy;
    for(int layer=15;layer>=0;--layer){
        if(m.photons){
            const auto multiplier=uint32_t(16-layer);
            m.photons->plane_fraction_x=float((m.read_long(0xe9da)*multiplier)&0x1fffff)/2097152.f;
            m.photons->plane_fraction_y=float((m.read_long(0xe9de)*multiplier)&0x1fffff)/2097152.f;
        }
        m.write_long(input+8,(x>>5)&511);m.write_long(input+12,(y>>5)&511);x+=dx;y+=dy;
        m.write_long(input+16,layer+1);
        m.write_long(input+4,(uint32_t(pulse_color(m,uint8_t(dy+4*layer)))<<8)|(0x70+8*(15-layer)));
        submit_gpu_draw(m,0x81f6a2);
    }
}
void finish_tunnel_course(GameMemory& m) {
    m.write_word(celebration,300);m.write_word(0xea0c,21);
    for(auto pitch:{0x160u,0x162u}){
        m.write_word(0xea0e,101);m.write_long(0xea12,pitch);play_selected_effect(m,{});
    }
    if(int16_t(m.read_word(0x83ee))>=90)return;
    m.write_word(0x83ee,m.read_word(0x83ee)+4);m.write_word(0xaa2a,m.read_word(0xaa2a)+4);
    for(unsigned i=64*768;i<112*768;i+=4)m.write_long(0x50000+i,0);
    const auto target=m.read_long(0xf03ff8);m.write_long(0xf03ff8,0x50000);
    // The trail loop leaves its final depth in the upper half of D1.
    centered_text(m,0x814281,0x7848,75);set_bonus_layer(m,442,75,uint16_t(29-m.read_word(trail)));m.write_long(0xf03ff8,target);
}
void advance_tunnel_ring(GameMemory& m) {
    const unsigned index=m.read_word(depth)&63;
    auto dst=ring_table+16*index+4;
    const bool won=int16_t(m.read_word(celebration))>=0;
    for(unsigned i=0;i<(won?3u:2u);++i){
        const auto p=generators+16*i;
        m.write_byte(dst+3,won && i==0?128:0);
        m.write_byte(dst+2,((m.read_word(p+4)>>4)&240)|(m.read_word(p)>>8));
        m.write_byte(dst,m.read_byte(p+8));m.write_byte(dst+1,16+std::abs(int(m.read_byte(p+12)&63)-31));dst+=4;
    }
    if(m.read_word(0xe854))return;
    if(!won){
        m.write_byte(dst+3,m.read_byte(0xdb60));
        if((index&15)==15){
            m.write_long(0xe3d8,m.read_long(0xe3d8)+0x800);
            const auto cmd=m.read_long(0xe3c8);m.write_long(0xe3c8,cmd+1);
            m.write_word(0xe8ba,int8_t(m.read_byte(cmd))*64);
            m.write_word(0xe8bc,m.read_word(0xe8bc)-1);
            if(int16_t(m.read_word(0xe8bc))<0)finish_tunnel_course(m);
        }
        m.write_byte(dst+2,(index&15)>13?0xf0:0x8f);m.write_word(dst,0xe240);
        if(int16_t(m.read_word(collapse))<0){
            const auto gate=ring_table+16*((index+8)&63)+12;
            int distance=std::abs(int(uint8_t(-m.read_word(tunnel_axis)))-int(uint8_t(-m.read_byte(gate+3))));
            if(distance>127)distance=255-distance;
            if(distance<=32){
                m.write_byte(gate+2,0);m.write_word(gate,0xdc20);award_score(m,7+(m.read_word(trail)>>3),{});
                const auto next=m.read_long(trail)+0x8000;if(int32_t(next)<=0x1fffff)m.write_long(trail,next);
            }else{
                const auto next=m.read_long(trail)-0x10000;
                if(int32_t(next)<0){m.write_word(collapse,32);m.write_long(0xe33e,0);m.write_long(0xe342,0);}
                else m.write_long(trail,next);
            }
        }
    }
    m.write_long(depth,m.read_long(depth)+0x10000);
}
void draw_tunnel_arcs(GameMemory& m,uint32_t position,uint16_t fraction=0){
    m.write_long(input,ring_table);m.write_long(input+4,0);m.write_long(input+8,position);
    m.write_long(input+12,m.read_long(0xe332));m.write_long(input+16,m.read_long(0xe336));m.write_long(mode,2);
    m.write_long(0xf03fd0,m.read_byte(0x80b0));
    if(fraction){
        const auto dst=m.read_long(0xf03ff8);
        render_ox_tunnel_arcs(m,dst,fraction);
        if(m.native_buffers)m.native_buffers->flush(m,dst);
    }
    else submit_gpu_draw(m,0x81e10e);
}

void draw_tunnel_trail(GameMemory& m,bool won){
    m.write_long(mode,3);
    const auto frame=m.read_word(0xe37e);
    for(unsigned i=0;i<=m.read_word(trail);++i){
        const auto p=trail_table+16*((m.read_word(trail_index)-1-i)&31);
        m.write_long(input+12,(30u-i)<<16);
        if(!m.read_long(p))continue;
        m.write_long(input+4,m.read_long(p+4));m.write_long(input+8,m.read_long(p+8));
        m.write_long(input+32,m.read_long(p+12));m.write_long(input+28,pulse_color(m,uint8_t(frame-8*i)));
        m.write_long(input,won?0x814a84:0x814a0e);
        unsigned scale=3;
        if(!i){m.write_long(input,0x814a4c);scale=1+(random_byte(m,0).value&7);m.write_long(input+32,random_byte(m,0).value&31);m.write_long(input+28,0x88);}
        for(unsigned k=16;k<=24;k+=4)m.write_long(input+k,scale);
        submit_gpu_draw(m,0x81e10e);
    }
}

void draw_tunnel_course(GameMemory& m){
    tunnel_stars(m);advance_tunnel_ring(m);
    draw_tunnel_arcs(m,m.read_long(depth));
    const bool paused=m.read_word(0xe854)!=0,won=int16_t(m.read_word(celebration))>=0;
    if(!paused && !won && int16_t(m.read_word(collapse))>=0){
        for(unsigned i=0;i<64;++i)m.write_byte(ring_table+16*i+3,m.read_word(collapse));
        m.write_word(collapse,m.read_word(collapse)-1);
        if(int16_t(m.read_word(collapse))<0)m.write_word(0xe8b2,0xffff);
        return;
    }
    if(!paused && won){m.write_word(tunnel_axis,m.read_word(tunnel_axis)+6);m.write_long(tunnel_axis+4,0);m.write_word(trail,31);}
    const auto angle=uint8_t(-m.read_word(tunnel_axis)),phase=uint8_t(255-angle);
    const auto x=uint32_t(int8_t(m.read_byte(0x815a46+phase))>>3)*32768u;
    const auto y=uint32_t(int8_t(m.read_byte(0x815a46+uint8_t(phase+64)))>>3)*32768u;
    m.write_long(0xe33e,0u-x);m.write_long(0xe342,0u-y);
    if(m.read_long(0xe326)!=0x80df4a){m.write_long(0xe9da,m.read_long(0xe9da)-x);m.write_long(0xe9de,m.read_long(0xe9de)-y);}
    if(!paused){
        const auto ptr=m.read_word(trail_index);const auto p=trail_table+16*(ptr&31);
        m.write_long(p,30u<<16);m.write_long(p+4,x);m.write_long(p+8,y);m.write_long(p+12,angle);m.write_word(trail_index,ptr+1);
    }
    draw_tunnel_trail(m,won);
    const auto frame=m.read_word(0xe37e);
    if(m.read_word(0xea3e)){centered_text(m,0x8149f6,0x7b58,180+(m.read_word(0x18d36)?m.read_word(0xea96):0));m.write_word(0xea3e,m.read_word(0xea3e)-1);}
    if(won){draw_victory_picture(m,frame);if(!paused){m.write_word(celebration,m.read_word(celebration)-1);if(int16_t(m.read_word(celebration))<0)m.write_word(0xe8b2,1);}}
    draw_score_overlay(m);draw_active_message(m);
}

}
void position_gate_camera(GameMemory& m){
    const auto x=m.read_long(x_axis),y=m.read_long(y_axis);
    m.write_long(0xe89a,x);m.write_long(0xe332,x-0xa00000);
    m.write_long(0xe336,uint32_t(signed_value(y)>>3));m.write_long(0xe896,0u-y);
}
void sample_bonus_steering(GameMemory& m){
    if(!m.motion)return;
    if(!bonus_motion_picture(m) || m.read_word(0xe854) || m.read_word(0xe382)){
        m.bonus_steering_time=m.motion->now();return;
    }
    const auto now=m.motion->now();
    const auto elapsed=now-m.bonus_steering_time;
    m.bonus_steering_time=now;
    const auto control=m.claw_input && !m.read_word(0xe9b6)?m.claw_input->bonus_input():BonusInput{};
    const auto steer=[&](GameAddress axis,unsigned buttons,unsigned index){
        const int64_t limit=int32_t(m.read_long(axis+24));
        const int64_t previous=int32_t(m.read_long(axis+4));
        const int direction=(buttons&1)?-1:(buttons&2)?1:0;
        const double stick=index==1?control.vertical:control.horizontal;
        const double thrust=direction?double(direction):(control.proportional_thrust?stick:0.);
        const int64_t accel=thrust!=0?std::llround(thrust*int32_t(m.read_long(axis+8))):
            (previous>0?-1:previous<0?1:0)*int64_t(int32_t(m.read_long(axis+12)));
        const auto numerator=m.bonus_accel_remainder[index]+accel*int64_t(elapsed)*60;
        int64_t velocity=previous+numerator/m.motion->clock();
        m.bonus_accel_remainder[index]=numerator%m.motion->clock();
        velocity=std::clamp(velocity,-limit,limit);
        if(thrust==0 && ((previous<=0 && velocity>=0) || (previous>=0 && velocity<=0))){
            velocity=0;m.bonus_accel_remainder[index]=0;
        }
        if(!direction && !control.proportional_thrust && stick!=0){
            velocity=std::llround(stick*limit);
            m.bonus_accel_remainder[index]=0;
        }
        auto value=int32_t(m.read_long(axis));
        if(index!=1 && control.spinner_steps!=0){
            value=signed_value(uint32_t(value)+uint32_t(std::llround(control.spinner_steps*limit)));
            m.write_long(axis,uint32_t(value));
        }
        const auto low=int32_t(m.read_long(axis+20)),high=int32_t(m.read_long(axis+16));
        if(low<high){
            value=std::clamp(value,low,high);m.write_long(axis,uint32_t(value));
            if((value==low && velocity<0) || (value==high && velocity>0))velocity=0;
        }
        m.write_long(axis+4,uint32_t(velocity));
        m.motion->set(m,0,axis,int32_t(velocity));
    };
    const bool rotor=m.read_byte(0x80b0)&8;
    const auto delta=m.read_long(0xea6e);
    if(rotor)m.write_long(0xea6e,0);
    if(m.read_long(0xe326)==0x804c92){
        if(rotor && control.horizontal==0 && control.spinner_steps==0){
            m.write_long(tunnel_axis+4,m.read_long(tunnel_axis+4)+delta);
            m.motion->set(m,0,tunnel_axis,int32_t(m.read_long(tunnel_axis+4)));
        }else steer(tunnel_axis,m.read_byte(0x8489)>>6,2);
    }else{
        const auto pad=m.read_byte(rotor?0x848d:0x8489);
        steer(x_axis,pad>>6,0);
        const auto vertical=rotor?((m.read_byte(0x8488)>>5)&1)|((m.read_byte(0x848a)>>3)&2):0;
        steer(y_axis,vertical?vertical:(pad>>4)&3,1);
        if(rotor){
            m.write_long(0xea8a,m.read_long(0xea8a)+delta);
            m.motion->set(m,0,x_axis,int32_t(m.read_long(x_axis+4)+2*m.read_long(0xea8a)));
        }
        position_gate_camera(m);
    }
}
bool bonus_motion_picture(const GameMemory& m){
    const auto draw=m.read_long(0xe400),update=m.read_long(0xe326);
    return (draw==0x806120 && update==0x805978) || (draw==0x804dec && update==0x804c92);
}
void draw_bonus_motion_picture(GameMemory& m,uint32_t ring_fraction){
    if(m.read_long(0xe400)==0x806120){
        position_gate_camera(m);
        draw_gates(m,true);
        return;
    }
    const auto ptr=m.read_word(trail_index);
    const auto latest=trail_table+16*((ptr-1)&31);
    const uint32_t phase=m.read_long(tunnel_axis);
    const auto component=[&](unsigned offset){
        const unsigned key=((phase>>16)+255+offset)&255;
        const int a=int8_t(m.read_byte(0x815a46+key)),b=int8_t(m.read_byte(0x815a46+((key+1)&255)));
        return uint32_t(a*4096+(b-a)*int32_t(phase&65535)/16);
    };
    const auto x=component(0),y=component(64);
    m.write_long(latest+4,x);m.write_long(latest+8,y);
    m.write_long(0xe9da,m.read_long(0xe9da)-uint32_t(int64_t(int32_t(x))*ring_fraction/65536));
    m.write_long(0xe9de,m.read_long(0xe9de)-uint32_t(int64_t(int32_t(y))*ring_fraction/65536));
    tunnel_stars(m);draw_tunnel_arcs(m,m.read_long(depth),uint16_t(ring_fraction));
    const bool won=int16_t(m.read_word(celebration))>=0;
    if(!won && int16_t(m.read_word(collapse))>=0)return;
    draw_tunnel_trail(m,won);
    if(m.read_word(0xea3e))centered_text(m,0x8149f6,0x7b58,180+(m.read_word(0x18d36)?m.read_word(0xea96):0));
    if(won)draw_victory_picture(m,m.read_word(0xe37e));
    draw_score_overlay(m);draw_active_message(m);
}
BonusCourse start_bonus_course(GameMemory& m) {
    m.bonus_steering_time=m.motion?m.motion->now():0;
    for(auto& remainder:m.bonus_accel_remainder)remainder=0;
    BonusCourse run;run.saved_camera_depth=m.read_long(0xe33a);
    m.write_word(0xe8c4,2);
    for(unsigned y=0;y<32;++y)for(unsigned x=192;x<384;++x)m.write_word(0x50000+2*(y*384+x),0);
    m.write_word(0xea64,1);
    const unsigned variant=(m.read_word(0xaa2a)>>4)&3;
    if(variant&1){run.tunnel=true;initialize_tunnel(m);return run;}
    const bool alternate=variant==2;
    m.write_word(psychedelic,alternate?1:0);m.write_long(0x7fd4,alternate?0xff0000:0xe90000);
    m.write_word(0xe3d0,alternate?3:1);m.write_long(speed,alternate?0xa000:0x8000);
    if(alternate)m.write_word(0xe8c2,3);
    const auto level_addr=alternate?0xe9d4u:0xe9d0u;
    const auto level=m.read_word(level_addr);m.write_word(level_addr,level+1);
    m.write_long(0xea4a,0x200);m.write_word(0xea8e,1);m.write_long(0xea6e,0);
    m.write_long(x_axis+4,0);m.write_long(0xea8a,0);m.write_word(0xea4e,1);m.write_word(0xe366,0);
    m.write_word(0xea06,3);m.write_long(course,m.read_long(0x814ada+4*(level&7)));
    m.write_long(speed,m.read_long(speed)+uint16_t(level<<9));
    initialize_objects(m,{});initialize_priorities(m,{});
    m.write_long(0xe400,0x806120);m.write_long(0xe32a,0x80da10);
    build_ring_stars(m,400);m.write_word(0xdff8,26);m.write_long(0xdff4,5);m.write_long(0xdb6a,0x30000);
    m.write_long(0xe896,0x40000);m.write_long(0xe89a,0xa00000);m.write_long(0xe89e,0x400000);m.write_long(0xe8a2,0x140000);
    m.write_long(y_axis,0x80000);m.write_long(y_axis+4,0x80000);
    for(unsigned i=64*768;i<112*768;i+=4)m.write_long(0x50000+i,0);
    m.write_long(mode,0);submit_gpu_draw(m,0x81a526);
    set_bonus_layer(m,uint16_t(262+(m.read_word(0x18d36)?26:0)),0,0);
    copy_framebuffer_rectangle(m,0x83f400,0x50000,{250,110,40,39,172,64},FramebufferCopy::picture);
    m.write_long(0xe332,0);m.write_long(0xe336,0x4000);m.write_long(0xe33a,0);
    m.write_word(gate_delay,0);m.write_long(0xe326,0x805978);
    m.write_word(0xea44,m.read_word(0xe9b4));begin_draw_loop(m);
    return run;
}
void update_tunnel_course(GameMemory& m){
    if(m.motion)sample_bonus_steering(m);
    else if(m.read_byte(0x80b0)&8){
        const auto velocity=m.read_long(tunnel_axis+4)+m.read_long(0xea6e);
        m.write_long(0xea6e,0);m.write_long(tunnel_axis+4,velocity);m.write_long(tunnel_axis,m.read_long(tunnel_axis)+velocity);
    }else steer_axis(m,tunnel_axis,m.read_byte(0x8489)>>6);
    tunnel_generators(m);
    if(int16_t(m.read_word(celebration))>=0){m.write_long(0xe332,0);m.write_long(0xe336,0);}
    move_camera(m);
}
void update_gate_course(GameMemory& m,FrameDevices& devices) {
    if(m.motion)sample_bonus_steering(m);
    else{
        if(m.read_byte(0x80b0)&8) {
            m.write_long(0xea8a,m.read_long(0xea8a)+m.read_long(0xea6e));m.write_long(0xea6e,0);
            const auto next=m.read_long(x_axis)+2*m.read_long(0xea8a);
            if(signed_value(next-m.read_long(x_axis+20))>=0 && signed_value(next-m.read_long(x_axis+16))<0)
                m.write_long(x_axis,next);
            m.write_long(0xe89a,m.read_long(x_axis));m.write_long(0xe332,m.read_long(x_axis)-0xa00000);
            steer_axis(m,y_axis,((m.read_byte(0x8488)>>5)&1)|((m.read_byte(0x848a)>>3)&2));
            m.write_long(0xe336,uint32_t(signed_value(m.read_long(y_axis))>>3));m.write_long(0xe896,0u-m.read_long(y_axis));
        }
        const auto pad=m.read_byte((m.read_byte(0x80b0)&8)?0x848d:0x8489);
        steer_axis(m,x_axis,pad>>6);m.write_long(0xe89a,m.read_long(x_axis));m.write_long(0xe332,m.read_long(x_axis)-0xa00000);
        steer_axis(m,y_axis,(pad>>4)&3);
        m.write_long(0xe336,uint32_t(signed_value(m.read_long(y_axis))>>3));m.write_long(0xe896,0u-m.read_long(y_axis));
    }
    m.write_long(ground,move_at_rate(m,0,ground,m.read_long(speed)).value);update_warp_flash(m,devices);
    update_scene_objects(m);spawn_next_gate(m);
    if(m.read_word(psychedelic) && m.read_word(0x7fd4)!=0xf0)m.write_long(0x7fd4,(m.read_long(0x7fd4)-0xc000)&0xffffff);
}
void advance_bonus_course(GameMemory& m,CartridgeEeprom& saves,BonusCourse& run) {
    if(run.phase==BonusPhase::Fading) {
        resume_meltovision(m,saves,run.fade);
        if(run.fade.finished){m.write_long(0xdffc,0xffffffff);if(!run.tunnel)m.write_long(0xdff4,2);run.phase=BonusPhase::Finished;}
        return;
    }
    if(run.phase==BonusPhase::Finished || m.read_word(0xe366))return;
    m.write_long(0xf03ff8,m.read_long(0x7fb0));
    switch(m.read_long(0xe400)) {
    case 0x804dec:draw_tunnel_course(m);break;
    case 0x806120:draw_gates(m);break;
    case 0x8058b4:draw_victory(m);break;
    case 0x806086:feedback(m,500,500,true);break;
    default:throw std::runtime_error("Unknown bonus course draw callback");
    }
    if(m.read_word(0xe854))draw_pause_overlay(m);
    if(m.read_word(0xea58)){save_cartridge_settings(m,saves);m.write_word(0xea58,0);}
    m.write_word(0xe368,1);
    if(!m.read_word(0xe9b0) && !m.read_word(0xe8b2)){m.write_word(0xe366,1);return;}
    m.write_word(0xea44,0);m.write_long(0xe326,0x80e5aa);m.write_word(address::beasties+140,0xffff);
    if(run.tunnel)m.write_word(0xe8b0,0);
    if(!m.read_word(0xe9b0)) {
        if(run.tunnel || run.phase==BonusPhase::Victory){run.fade=begin_meltovision_without_overlay(m);run.phase=BonusPhase::Fading;return;}
        m.write_long(0xdffc,0xffffffff);m.write_long(0xdff4,2);
        m.write_long(0xe332,0);m.write_long(0xe336,0);m.write_long(0xe33a,0);m.write_word(0xea44,0);
        if(!(m.read_word(0xe8b2)&0x8000)){begin_victory(m,run);return;}
    }
    run.phase=BonusPhase::Finished;
}
}
