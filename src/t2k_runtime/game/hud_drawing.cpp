#include "hud_drawing.h"
#include "frame_scene_updates.h"
#include "gpu_storage.h"
#include "gpu_framebuffer.h"
#include <algorithm>
#include <array>
#include <bit>

namespace tempest2000 {
namespace {
constexpr GameAddress digits=0x83f400, overlay=0x50000, screen=0xf03ff8, inputs=0xf03f60;
}

namespace {
void prepare_text(GameMemory& m,GameAddress font) {
    m.write_long(inputs+4,font);
    m.write_long(inputs+8,0);
    m.write_long(inputs+12,0);
    m.write_long(inputs+16,0x10000);
    m.write_long(inputs+20,0x10000);
    m.write_long(inputs+24,0);
    m.write_long(inputs+28,0);
    m.write_long(inputs+36,0);
}
uint16_t atari_text_width(GameMemory& m,GameAddress text) {
    uint16_t width=0;
    for (auto p=text;m.read_byte(p);++p) width+=17;
    return width;
}

}

void centered_text(GameMemory& m,GameAddress text,GameAddress font,uint16_t y) {
    prepare_text(m,font);m.write_long(inputs,text);
    const auto advance=uint16_t(m.read_word(font+6)+2);
    uint16_t width=0;
    for (auto p=text;m.read_byte(p);++p) width+=advance;
    width-=advance>>1;
    const auto x=uint16_t(192-(width>>1));
    m.write_long(inputs+32,(uint32_t(y)<<16)|x);
    submit_gpu_draw(m,0x81de12);
}

void draw_option_menu(GameMemory& m) {
    m.write_long(0xf03fd0,m.read_byte(0x80b0));
    m.write_long(0xf03ff4,0x4220);
    m.write_long(0xf03ff0,0x4420);
    const uint32_t ripple[]={0x860380,m.read_long(0xe3c8),0x4000,m.read_long(0xe3cc),
                             0x4000,0x10000,0x10000};
    for (unsigned i=0;i<7;++i) m.write_long(inputs+4*i,ripple[i]);
    m.write_long(0xe3c8,ripple[1]+0x10000);
    m.write_long(0xe3cc,ripple[3]+0x12000);
    m.write_long(0xf03ffc,1);
    submit_gpu_draw(m,0x81bbfa);
    draw_option_labels(m);
}

void draw_option_labels(GameMemory& m) {
    const bool pal=m.read_word(0x18d36)!=0;
    const auto menu=m.read_long(0x83e6);
    if (menu==0x8141cc) centered_text(m,0x81400a,0x7b58,23);
    m.write_long(0xe844,m.read_long(0xe844)+0x40000);
    m.write_long(0xe848,m.read_long(0xe848)+0x60100);
    draw_pyramid(m,25,40,57,uint16_t(105+30*m.read_word(0x7fd2)+(pal?20:0)));
    prepare_text(m,0x7848);
    const auto draw_line=[&](GameAddress text,uint16_t x,uint16_t y) {
        m.write_long(inputs,text);
        m.write_long(inputs+32,(uint32_t(y)<<16)|x);
        submit_gpu_draw(m,0x81de12);
    };
    for (unsigned i=0;i<2;++i) {
        const auto text=m.read_long(menu+4*i);
        if (text) draw_line(text,uint16_t(196-(atari_text_width(m,text)>>1)),uint16_t(48+20*i+(pal?10:0)));
    }
    for (unsigned i=0;i<5;++i) {
        const auto text=m.read_long(menu+8+4*i);
        if (!text) break;
        draw_line(text,96,uint16_t(100+30*i+(pal?20:0)));
    }
}

void draw_pause_overlay(GameMemory& m) {
    prepare_text(m,0x79d0);
    if (m.read_word(0xea38)) {
        m.write_long(inputs+32,0x490074);m.write_long(inputs,0x8141c4);
        submit_gpu_draw(m,0x81de12);
    }
    const auto selection=m.read_word(0xe9f8);
    if (selection&0x8000) return;
    const auto framebuffer=m.read_long(screen);
    for (unsigned y=100;y<164;++y)
        for (unsigned x=64;x<316;++x) m.write_word(framebuffer+2*(384*y+x),0x30);
    centered_text(m,0x814691,0x7b58,104);
    centered_text(m,m.read_long(0x8146c8+4*selection),0x7b58,160);
    const auto width=uint16_t(m.read_byte(0x80a8+selection)>>2);
    m.write_long(0xe844,m.read_long(0xe844)+0x40000);
    m.write_long(0xe848,m.read_long(0xe848)+0x50100);
    draw_pyramid(m,width,uint16_t(width-(width>>2)),192,136);
}

void draw_demo_prompt(GameMemory& m) {
    if (!m.read_word(0xe9b6) || m.read_long(0xe400)==0x804534) return;
    centered_text(m,0x813fb8,0x79d0,50);
    const auto vertical_offset=m.read_word(0x18d36)?m.read_word(0xea96):0;
    centered_text(m,0x813fbd,0x7b58,uint16_t(180+vertical_offset));
}

void draw_remaining_lives(GameMemory& m) {
    const auto remaining=std::bit_cast<int16_t>(uint16_t(m.read_word(0x7d3c)-1));
    FramebufferRectangle rect{148,111,26,17,48,30};
    for (int i=0;i<=std::min<int>(remaining,7);++i) {
        copy_framebuffer_rectangle(m,digits,overlay,rect,FramebufferCopy::picture);
        rect.dest_x+=32;
    }
    rect.source_x+=32;
    copy_framebuffer_rectangle(m,digits,overlay,rect,FramebufferCopy::picture);
    rect.dest_x+=32;
    copy_framebuffer_rectangle(m,digits,overlay,rect,FramebufferCopy::picture);
    m.anchor_hud(48,30,rect.dest_x+rect.width-48,rect.height,-1);
}

void draw_pyramid(GameMemory& m,uint16_t width,uint16_t height,uint16_t cx,uint16_t cy) {
    const auto c1=pulse_color(m,uint8_t(m.read_word(0xe844)));
    const auto c2=pulse_color(m,uint8_t(m.read_word(0xe848)));
    m.write_word(0xe85e,c1);m.write_word(0xe860,c2);
    const auto left=uint16_t(cx-(width>>1)),right=uint16_t(left+width);
    const auto top=uint16_t(cy-2*(height/3)),bottom=uint16_t(top+height);
    m.write_word(0xe83c,cx);m.write_word(0xe840,cy);
    struct Vertex { uint16_t x,y,intensity,color; };
    const Vertex l{left,bottom,0x5fff,c1},r{right,bottom,0x5fff,c1};
    const Vertex t{cx,top,0x5fff,c2},center{cx,cy,0xffff,0x88};
    GameAddress p=0x7ebe;
    for (auto v : {l,t,center,t,r,center,r,l,center}) {
        for (auto component : {v.x,v.y,v.intensity,v.color}) {m.write_word(p,component);p+=2;}
    }
    m.write_long(0xf03ffc,2);
    for (auto triangle : {0x7ebeu,0x7ed6u,0x7eeeu}) {
        m.write_long(inputs,triangle);
        submit_gpu_draw(m,0x81ca4a,false,false,0,triangle!=0x7eeeu);
    }
}

void draw_score_overlay(GameMemory& m) {
    if (m.read_word(0xe9ce)) {
        m.write_word(0xe9ce,0);
        const auto remaining=m.read_word(0xe8c4);
        if (remaining!=2) {
            const auto saved=m.read_long(screen);
            m.write_long(screen,overlay);
            m.write_long(0xe844,0x40000);
            m.write_long(0xe848,0x560100);
            const auto cx=uint16_t(352-(2-remaining)*32);
            draw_pyramid(m,31,20,cx,20);
            m.anchor_hud(cx-17,5,35,26,1);
            m.write_long(screen,saved);
        }
    }
    if (!m.read_word(0xdb76)) return;
    m.write_word(0xdb76,0);
    const auto score=m.read_long(0xc980);
    FramebufferRectangle rect{148,89,16,19,48,10};
    unsigned i=0;
    while (i<8 && !m.read_byte(score+i)) ++i;
    if (i==8) copy_framebuffer_rectangle(m,digits,overlay,rect,FramebufferCopy::picture);
    for (;i<8;++i) {
        rect.source_x=uint16_t(148+(m.read_byte(score+i)&15)*16);
        copy_framebuffer_rectangle(m,digits,overlay,rect,FramebufferCopy::picture);
        rect.dest_x+=16;
    }
    m.anchor_hud(48,10,std::max(16,int(rect.dest_x)-48),rect.height,-1);
    draw_remaining_lives(m);
}

void draw_active_message(GameMemory& m) {
    const auto text=m.read_long(0xe87e);
    if (!text) return;
    const auto place_line=[&](GameAddress line,unsigned y) {
        const auto width=atari_text_width(m,line);
        m.write_long(inputs,line);
        m.write_long(inputs+32,(y<<16)|uint16_t(192-(width>>1)));
    };
    m.write_long(inputs+4,0x7848);
    m.write_long(inputs+8,0);m.write_long(inputs+12,0);
    m.write_long(inputs+16,m.read_long(0xe88e));
    m.write_long(inputs+20,m.read_long(0xe892));
    const auto phase=int((m.read_word(0xe37e)*2)&255)-127;
    const auto wave=(phase<0?-phase:phase)-63;
    // The swap retains the previous packed text origin's Y in the low word.
    const auto shear=std::bit_cast<int32_t>((uint32_t(uint16_t(wave))<<16)|80u)>>6;
    m.write_long(inputs+24,uint32_t(shear));
    m.write_long(inputs+28,uint32_t((-shear)>>1));
    place_line(text,80);
    m.write_long(inputs+36,0);
    submit_gpu_draw(m,0x81de12);
    if (text==0x814646 || text==0x814621) {
        place_line(text==0x814646?0x814652:0x81462e,100);
        submit_gpu_draw(m,0x81de12);
    }
}
}

