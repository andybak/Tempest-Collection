#include "native_buffers.h"
#include "title_screen.h"
#include "hud_drawing.h"
#include "gpu_storage.h"
#include "gpu_framebuffer.h"
#include "object_lists.h"
#include "level_setup.h"
#include "world_drawing.h"
#include <bit>
#include <algorithm>
#include <stdexcept>

namespace tempest2000 {
namespace {
constexpr GameAddress screen2=0x134800, screen3=0x50000, inputs=0xf03f60;
constexpr GameAddress return_only=0x80e5aa, video_screen=0xf03ff8;
constexpr GameAddress llama=0x81a526;

void add_title_layer(GameMemory& m,GameAddress record,GameAddress image,uint16_t x_fraction,uint16_t top=44) {
    const auto x=uint16_t(-8-m.read_word(0xea90)), y=uint16_t(top+m.read_word(0xea92));
    m.write_long(record,(uint32_t(x)<<16)|x_fraction);
    m.write_long(record+4,uint32_t(y)<<16);
    m.write_word(record+8,36);
    m.write_word(record+10,36);
    m.write_word(record+12,0);
    m.write_word(record+14,0);
    m.write_long(record+16,image);
    m.write_word(record+20,1); // transparent bitmap
    m.write_long(0xe32a,return_only);
}


}

void prepare_version_screen(GameMemory& m,uint16_t incoming_x_fraction) {
    m.write_long(0xe326,return_only);
    initialize_beasties(m,{});
    m.write_long(video_screen,screen2);
    add_title_layer(m,address::beasties,screen2,incoming_x_fraction);
    m.write_long(video_screen,screen3);
    m.write_long(0xf03ffc,0);
    submit_gpu_draw(m,llama);
    const auto logo_y=uint16_t(m.read_word(0x18d36)?115:105);
    copy_framebuffer_rectangle(m,0x898000,screen3,{4,84,197,65,92,logo_y},FramebufferCopy::picture);
    const auto shift=m.read_word(0xea96);
    centered_text(m,0x814064,0x7848,uint16_t(182+shift));
    centered_text(m,0x814074,0x7848,uint16_t(202+shift));
    centered_text(m,0x814033,0x7b58,30);
    add_title_layer(m,address::beasties+64,screen3,30);
    m.write_long(0x7fd4,0xf80000);
    m.write_long(0xe400,0x803f04);
    for (GameAddress addr : {0xe844u,0xe848u,0xe3d0u,0xe3c8u,0xe3ccu}) m.write_long(addr,0);
    m.write_word(0xe3dc,0);
    m.write_word(0xe8a6,1);
    m.write_word(0xe8a8,1);
    m.write_word(0xe9b8,250);
}

namespace {
void draw_feedback_pass(GameMemory& m,uint32_t angle,bool history) {
    const auto sine=[&](uint16_t phase) {
        return int32_t(std::bit_cast<int8_t>(m.read_byte(0x815a46+(phase&255))));
    };
    const auto z_phase=m.read_word(0xe3dc);
    m.write_word(0xe3dc,z_phase+1);
    m.write_long(0xf03ff4,0x4420);
    m.write_long(0xf03ff0,0x4420);
    const uint32_t feedback[]={
        m.read_long(0x7fac),384,uint16_t(240+m.read_word(0xea94)),494,494,
        angle,
        uint32_t(0xc10000+sine(z_phase)*2048),
        0x7c0000u+sine(m.read_word(0xe37e))*4096+m.read_long(0xea96),
        0,m.read_long(0x7fd4)
    };
    for (unsigned i=0;i<10;++i) m.write_long(inputs+i*4,feedback[i]);
    m.write_long(0xf03ffc,2);
    submit_gpu_draw(m,0x81bbfa,false,history);

}

void draw_feedback_subject(GameMemory& m) {
    if(!m.read_word(0xe8a6)) {
        m.write_long(0xe844,m.read_long(0xe844)+0x40000);
        m.write_long(0xe848,m.read_long(0xe848)+0x60100);
        draw_pyramid(m,64,80,192,120);return;
    }
    m.write_long(0xf03fd0,m.read_byte(0x80b0));
    const auto logo_scale=[&](GameAddress phase) {
        return 0x14000u+uint32_t(m.read_byte(0x30000+(m.read_word(phase)&255)))*128;
    };
    const uint32_t logo[]={
        0x820000,0x10001,0x6c0120,logo_scale(0xe3c8),logo_scale(0xe3cc),
        0,0,1,0,m.read_word(0x18d36)?0xff740000u:0xff940000u,0x1100000
    };
    for (unsigned i=0;i<11;++i) m.write_long(inputs+i*4,logo[i]);
    m.write_long(0xf03ffc,4);
    submit_gpu_draw(m,0x81ca4a);
    m.write_long(0xe3c8,m.read_long(0xe3c8)+0x40000);
    m.write_long(0xe3cc,m.read_long(0xe3cc)+0x31230);
    m.write_long(0xe3d0,m.read_long(0xe3d0)+0x8415);
    m.write_long(0xe3d4,m.read_long(0xe3d4)+0xe8d2);
}

}
void draw_version_feedback_pass(GameMemory& m) {
    const auto sine=std::bit_cast<int8_t>(m.read_byte(0x815a46+(m.read_word(0xe3d4)&255)));
    draw_feedback_pass(m,uint32_t(sine>>5),true);
}
void finish_version_logo_frame(GameMemory& m) {draw_feedback_subject(m);}
void draw_version_logo_frame(GameMemory& m) {
    draw_version_feedback_pass(m);
    finish_version_logo_frame(m);
}
void draw_title_feedback(GameMemory& m,uint32_t angle,bool history) {
    draw_feedback_pass(m,angle,history);
    draw_feedback_subject(m);
}

uint16_t prepare_high_score_screen(GameMemory& m,uint16_t incoming_x_fraction) {
    m.write_long(0xe326,return_only);
    m.write_word(0xe366,0);
    initialize_beasties(m,{});
    m.write_long(video_screen,screen2);
    add_title_layer(m,address::beasties,screen2,incoming_x_fraction);
    add_title_layer(m,address::beasties+64,screen3,uint16_t(-8-m.read_word(0xea90)));
    m.write_long(video_screen,screen3);
    m.write_long(0xf03ffc,0);
    submit_gpu_draw(m,llama);
    m.write_word(0xea8e,0);
    copy_framebuffer_rectangle(m,0x898000,screen3,{1,1,223,79,70,18},FramebufferCopy::picture);
    const bool pal=m.read_word(0x18d36)!=0;
    constexpr GameAddress scores=0x80bc, font=0x7b58;
    centered_text(m,scores,font,pal?113:103);
    for (unsigned i=0;i<9;++i)
        centered_text(m,scores+64*(i+1),font,uint16_t((pal?140:120)+i*10));
    for (GameAddress addr=0xe332;addr<=0xe346;addr+=4) m.write_long(addr,0);
    m.write_word(0xe8d2,15);
    m.write_word(0xe8d4,0);
    const auto saved_web=m.read_word(0xaa2a);
    m.write_word(0xe360,0);
    m.write_word(0xaa2a,14);
    initialize_objects(m,{});
    m.write_word(0xea16,1);
    set_up_web(m);
    m.write_long(0xcac8+12,110u<<16);
    m.write_word(0xcac8+34,1);
    add_title_layer(m,address::beasties+64,screen3,110);
    m.write_long(0xe400,0x806d2c);
    m.write_word(0xe9b8,800);
    m.write_word(0xea06,0);
    m.write_word(0xe9b6,0);
    return saved_web;
}

namespace {
int32_t credit_sine(GameMemory& m,unsigned angle) {
    return std::bit_cast<int8_t>(m.read_byte(0x815a46+(angle&255)));
}
}
void build_ring_stars(GameMemory& m,int scale) {
    auto star=0x31004u;
    m.write_long(0x31000,256);
    // DBRA starts at 32: each ring stores 33 points, including its closing point.
    for (int ring=7;ring>=0;--ring) {
        for(int point=32;point>=0;--point,star+=32) {
            const unsigned angle=8*point;
            // At the closing point the word index reaches 256. ADD.B
            // wraps only the low byte for cosine and retains bit eight.
            const auto cosine=(angle&0xff00)|((angle+64)&255);
            const auto x=std::bit_cast<int8_t>(m.read_byte(0x815a46+angle));
            const auto y=std::bit_cast<int8_t>(m.read_byte(0x815a46+cosine));
            m.write_long(star,uint32_t(x*scale*128));
            m.write_long(star+4,uint32_t(y*scale*128));
            const unsigned ripple=((angle+64)*4)&255;
            m.write_long(star+8,(uint32_t(ring)<<22)+uint32_t(std::abs(credit_sine(m,ripple)))*32768);
            m.write_word(star+12,uint16_t(((7-ring)<<13)|((m.read_byte(0x30000+ripple)&0xf0)<<4)));
        }
    }
}

namespace {
void draw_result_feedback(GameMemory& m,uint8_t angle) {
    m.write_long(0xf03ff4,0x4420);m.write_long(0xf03ff0,0x4420);
    const uint32_t feedback[]={m.read_long(0x7fac),384,uint16_t(240+m.read_word(0xea94)),
        492,492,angle,0xc00000,0x780000u+m.read_long(0xea9a),0,m.read_long(0x7fd4)};
    for(unsigned i=0;i<10;++i)m.write_long(inputs+4*i,feedback[i]);
    m.write_long(0xf03ffc,2);submit_gpu_draw(m,0x81bbfa,false,true);
}
void draw_duel_background(GameMemory& m) {
    const auto wave=credit_sine(m,m.read_word(0xe37e));
    draw_result_feedback(m,uint8_t(wave>>5));
    if(int16_t(m.read_word(0xea56))>=0)m.write_word(0xea56,m.read_word(0xea56)-1);
    else if(m.read_long(0x848c)&0x22002000)m.write_word(0xe9b8,0xffff);
    m.write_long(0xe844,m.read_long(0xe844)+0x40000);m.write_long(0xe848,m.read_long(0xe848)+0x60100);
    draw_pyramid(m,64,80,192+(wave>>1),120);
}
bool draw_text_page(GameMemory& m,GameAddress text,int x,int y) {
    constexpr GameAddress line=0x18c6a;
    const uint32_t args[]={line,0x7b58,0,0,0x10000,0x10000,0,0};
    for(unsigned i=0;i<8;++i)m.write_long(inputs+4*i,args[i]);
    m.write_long(inputs+36,0);
    for (;;) {
        GameAddress font=m.read_long(inputs+4),out=line;
        const auto advance=m.read_word(font+6)+2;
        int width=0;
        unsigned separator=0;
        for(;;) {
            auto c=m.read_byte(text++);
            if(c=='*'||c=='/'||c=='~') {separator=c;break;}
            if(c=='^') {font=m.read_long(0x811128+4*(m.read_byte(text++)-'0'));continue;}
            if(c=='>') {x=10*(m.read_byte(text)-'0')+m.read_byte(text+1)-'0';text+=2;continue;}
            m.write_byte(out++,c);width+=advance;
            if(x+width<350-advance)continue;
            do {
                m.write_byte(--out,0);width-=advance;
            } while(m.read_byte(--text)!=' ');
            ++text;separator='/';break;
        }
        m.write_byte(out,0);
        if(width) {
            m.write_long(inputs+32,(uint32_t(y)<<16)|uint16_t(x));
            submit_gpu_draw(m,0x81de12);
        }
        if(separator=='*')return true;
        y+=m.read_word(font+4)+2+(separator=='~'?6:0);
        if(y>(m.read_word(0x18d36)?250:220))return false;
    }
}

void draw_beastly_background(GameMemory& m) {
    m.write_word(0xe9b8,7000);draw_result_feedback(m,0);
    m.write_word(0xe87c,2*credit_sine(m,m.read_word(0xe37e)>>2));
    constexpr GameAddress polygons=0x7e5e;
    m.write_long(0xf03ffc,2);
    for(unsigned i=0;i<4;++i){m.write_long(inputs,polygons+i*24);submit_gpu_draw(m,0x81ca4a);}
    m.write_word(0xe3e0,m.read_word(0xe3e0)+(int16_t(m.read_word(0xe87a))>>4));
    m.write_word(0xe3ec,m.read_word(0xe3ec)+(int16_t(m.read_word(0xe87c))>>4));
    const auto phase=uint16_t(m.read_word(0xe3e8)+1);m.write_word(0xe3e8,phase);
    const uint16_t colour=((128+credit_sine(m,phase+64))&240)|((128+credit_sine(m,phase))>>4);
    const auto light=[&](unsigned index){return uint16_t(m.read_byte(0x30000+(index&255))<<8);};
    for(unsigned i=0;i<4;++i){
        const auto p=polygons+24*i;const auto angle=m.read_word(0xe3ec)+64*i;
        m.write_word(p+22,colour);m.write_word(p+16,m.read_word(0xe876));m.write_word(p+18,m.read_word(0xe878));
        m.write_word(p+4,light(angle));m.write_word(p+12,light(angle+64));m.write_word(p+20,light(m.read_word(0xe3e0)));
    }
    const auto buttons=m.read_long(0x8488)&0x22002000;const auto pad=m.read_byte(0x8489);
    const int vertical=(pad&16)?-1:bool(pad&32),horizontal=(pad&64)?-1:bool(pad&128);
    if(buttons==0x22002000){
        m.write_word(0xe87a,m.read_word(0xe87a)+vertical);m.write_word(0xe87c,m.read_word(0xe87c)+horizontal);
    }else if(!buttons){
        if(vertical)m.write_word(0xe878,std::clamp(int(int16_t(m.read_word(0xe878)))+4*vertical,0,239));
        if(horizontal)m.write_word(0xe876,std::clamp(int(int16_t(m.read_word(0xe876)))+4*horizontal,0,383));
    }
}
void draw_credits_background(GameMemory& m,GameAddress callback,float frame_fraction=0) {
    if(!m.sampling_picture){
        if(callback==0x806eee) {
            const auto remaining=uint16_t(m.read_word(0xe3c8)-1);
            m.write_word(0xe3c8,remaining);
            if(remaining==1) {m.write_long(0xe400,0x806f16);m.write_word(0xe3cc,0);}
        } else if(callback==0x806f16) {
            const auto z=m.read_long(0xe3d0)-0x4000;
            m.write_long(0xe3d0,z);
            if(std::bit_cast<int32_t>(z)<=0x220000)m.write_long(0xe400,0x806f3c);
        } else {
            m.write_byte(0xe3d4,m.read_byte(0xe3d4)+2);m.write_byte(0xe3d5,m.read_byte(0xe3d5)+3);
        }
    }
    m.write_long(0xf03ffc,0);m.write_long(0xf03ff0,0x4420);m.write_long(0xf03fec,0);
    submit_gpu_draw(m,llama);
    if(!m.sampling_picture){
        m.write_long(0xdff8,m.read_long(0xdff8)+0x8000);
        m.write_long(0xe3d8,m.read_long(0xe3d8)+0x18000);
    }
    const auto phase=m.read_word(0xe3d8);
    const auto orbit=[&](unsigned offset){
        if(!m.sampling_picture)return uint32_t(credit_sine(m,phase+offset)*16384);
        const float angle=phase+offset+float(m.read_word(0xe3da))/65536.f+1.5f*frame_fraction;
        const auto key=unsigned(angle);
        const auto first=credit_sine(m,key),second=credit_sine(m,key+1);
        return uint32_t(int32_t((first+(second-first)*(angle-key))*16384));
    };
    const uint32_t stars[]={orbit(0),orbit(64),
                            m.read_long(0xdb66),0x31000,m.read_long(0xdff4),m.read_long(0xdff8)};
    for(unsigned i=0;i<6;++i)m.write_long(inputs+4+4*i,stars[i]);
    m.write_long(0xf03ffc,3);submit_gpu_draw(m,llama);

    const auto image=m.read_word(0xe9ec);
    const uint32_t scale=(m.read_word(0xe3c8)&255)*16384;
    const uint32_t shape[]={image<2?0x898000u:0x83f400u,image==0?0x5b00d2u:image==1?0xecu:0x030007u,
        image==0?0x6b006cu:image==1?0x38004au:0x730086u,scale,scale,
        uint32_t(credit_sine(m,m.read_byte(0xe3d4))*1024),uint32_t(credit_sine(m,m.read_byte(0xe3d5))*1024),
        1,0,0};
    m.write_long(0xf03ffc,4);
    const bool previous_batch=m.batch_pixel_art;
    m.batch_pixel_art=m.native_buffers && m.native_buffers->gpu_pages;
    for(unsigned layer=0;layer<=m.read_word(0xe3cc);++layer) {
        for(unsigned i=0;i<10;++i)m.write_long(inputs+4*i,shape[i]);
        const auto z=m.read_long(0xe3d0)+layer*0x200000;
        if(z&0x80000000u)continue;
        m.write_long(inputs+40,z);submit_gpu_draw(m,0x81ca4a);
    }
    if(m.batch_pixel_art && !previous_batch)m.native_buffers->end_text(m.read_long(video_screen));
    m.batch_pixel_art=previous_batch;
}
}
void draw_credits_picture(GameMemory& m,GameAddress callback,float phase){draw_credits_background(m,callback,phase);}
void prepare_beastly_result(GameMemory& m) {
    m.write_long(video_screen,screen3);
    for(unsigned i=0;i<384*280*2;i+=4)m.write_long(screen3+i,0);
    centered_text(m,0x8140cd,0x7b58,20);
    const auto ended=draw_text_page(m,m.read_word(0xea1e)?0x8148bf:0x8147cb,40,40);
    const uint16_t y=m.read_word(0x18d36)?210:200;
    centered_text(m,ended?0x813fec:0x813fd0,0x7b58,y);
    add_title_layer(m,address::beasties+64,screen3,y,60);
    m.write_long(0x7fd4,0xff0000);m.write_long(0xe400,0x8027e6);
    m.write_long(0xe326,return_only);m.write_long(0xe32a,return_only);
    m.write_word(0xe87a,32);m.write_word(0xe87c,48);
    for(auto a:{0xe3e8,0xe3ec,0xe3e0})m.write_word(a,0);
    const auto top=88+(m.read_word(0x18d36)?m.read_word(0xea96):0);
    m.write_word(0xe876,191);m.write_word(0xe878,top+31);
    for(auto off:{8,24,32,48})m.write_word(0x7e5e + off,223);
    for(auto off:{34,50,58,74})m.write_word(0x7e5e + off,top+63);
    for(unsigned i=0;i<4;++i){m.write_word(0x7e5e + i*24+16,191);m.write_word(0x7e5e + i*24+18,top+31);}
    m.write_byte(0x80b0,m.read_byte(0x80b0)|4);m.write_word(0x7d3c,0xffff);m.write_word(0xe9b8,8000);
}
void prepare_duel_result(GameMemory& m) {
    m.write_word(0xe366,0);m.write_long(video_screen,screen3);
    for(unsigned offset=0;offset<384*280*2;offset+=4)m.write_long(screen3+offset,0);
    const auto p1=uint8_t('0'+m.read_word(0xea1a)),p2=uint8_t('0'+m.read_word(0xea1c));
    m.write_byte(0x834b+11,p1);m.write_byte(0x834b+26,p2);
    centered_text(m,0x834b,0x7b58,50);
    m.write_word(0xea18,m.read_word(0xea18)-1);
    const bool last=int16_t(m.read_word(0xea18))<0;
    centered_text(m,last?0x81499b:0x8149a7,0x7b58,170);m.write_word(0xea56,last?100:0xffff);
    uint16_t fraction=170;
    if(last){m.write_byte(0x833c+7,p2<p1?'1':'2');centered_text(m,0x833c,0x7848,110);fraction=110;}
    add_title_layer(m,address::beasties+64,screen3,fraction,60);m.write_word(0xea8e,1);
    m.write_long(0x7fd4,0xf70000);m.write_long(0xe400,0x8028b8);
    m.write_long(0xe326,return_only);m.write_word(0xe9b8,500);
}
void prepare_credits_screen(GameMemory& m,uint16_t incoming_x_fraction) {
    m.write_long(0xe326,return_only);m.write_word(0xe366,0);
    m.write_word(0xe9ec,(m.read_word(0xe9ec)-1)&3);
    initialize_beasties(m,{});
    m.write_long(video_screen,screen2);
    add_title_layer(m,address::beasties,screen2,incoming_x_fraction);
    add_title_layer(m,address::beasties+64,screen3,uint16_t(-8-m.read_word(0xea90)));
    m.write_long(0xe400,0x806eee);
    m.write_word(0xe3c8,32);m.write_word(0xe3cc,3);m.write_word(0xe3d4,0);
    m.write_long(0xe3d0,0x400000);m.write_long(0xdb6a,0x1c000);
    m.write_long(0xdff4,6);m.write_long(0xdff8,0);m.write_long(0xe32a,0x80da10);
    m.write_long(0xe3d8,0);build_ring_stars(m,200);
    m.write_long(video_screen,screen3);m.write_long(0xf03ffc,0);submit_gpu_draw(m,llama);
    centered_text(m,0x8149c5,0x7b58,m.read_word(0x18d36)?28:18);
    draw_text_page(m,0x8146dc,46,36+(m.read_word(0x18d36)?m.read_word(0xea96):0));
    add_title_layer(m,address::beasties+64,screen3,m.read_word(0x18d36)?28:18);
    m.write_word(0xe9b8,500);
}

VersionExit leave_version_screen(GameMemory& m) {
    m.write_word(0xe9b6,1);
    const auto reset=m.read_word(0xe9b0);
    if (reset&0x8000) {
        m.write_word(0xe9b0,0);
        return VersionExit::HighScores;
    }
    return reset?VersionExit::Reset:VersionExit::Options;
}

void leave_high_score_screen(GameMemory& m,uint16_t saved_web) {
    m.write_word(0xea16,0);
    m.write_word(0xaa2a,saved_web);
    m.write_word(0xe360,1);
}

TitleAttractPhase begin_attract(GameMemory& m) {
    m.write_word(0xdb76,0);
    m.write_word(0xe368,1);
    m.write_word(0xe36a,0);
    m.write_word(0xe416,0);
    m.write_word(0xe9b2,0);
    m.write_word(0xe366,1); // wait for frame publication
    return TitleAttractPhase::ReleaseButtons;
}

TitleAttractPhase advance_attract(GameMemory& m, CartridgeEeprom& saves,TitleAttractPhase phase) {
    if (phase==TitleAttractPhase::Finished || m.read_word(0xe366)) return phase;
    m.write_long(video_screen,m.read_long(0x7fb0));
    switch (m.read_long(0xe400)) {
    case 0x806eee:case 0x806f16:case 0x806f3c:
        draw_credits_background(m,m.read_long(0xe400));break;
    case 0x804534:
        m.write_word(0xcac8+28,m.read_word(0xcac8+28)+3);
        m.write_word(0xcac8+30,m.read_word(0xcac8+30)+1);
        draw_web_selection(m,false);
        draw_option_labels(m);
        break;
    case 0x8027e6:draw_beastly_background(m);break;
    case 0x8028b8:draw_duel_background(m);break;
    case 0x804900:draw_option_menu(m);break;
    case 0x803f04:draw_version_logo_frame(m);break;
    case 0x806d2c:draw_high_score_background(m);break;
    default:throw std::runtime_error("Unreconstructed attract drawing callback");
    }
    if (m.read_word(0xe854)) draw_pause_overlay(m);
    if (m.read_word(0xea58)) {
        save_cartridge_settings(m,saves);
        m.write_word(0xea58,0);
    }
    m.write_word(0xe368,1);
    constexpr uint32_t buttons=0x22002000;
    if (m.read_word(0xe416))
        throw std::runtime_error("Unvalidated forced attract exit on version screen");
    if (phase==TitleAttractPhase::ReleaseButtons) {
        if (!(m.read_long(0x8488)&buttons)) phase=TitleAttractPhase::AwaitSelection;
    } else if (!m.read_word(0xe854)) {
        const auto remaining=uint16_t(m.read_word(0xe9b8)-1);
        m.write_word(0xe9b8,remaining);
        if (remaining&0x8000) m.write_word(0xe9b0,0xffff);
        if (m.read_word(0xe9b2)||m.read_word(0xe9b0)) phase=TitleAttractPhase::Finished;
        else if (const auto pressed=(m.read_long(0x8488)|m.read_long(0x848c))&buttons) {
            m.write_long(0xe8c6,pressed);
            phase=TitleAttractPhase::Finished;
        }
    }
    if (phase==TitleAttractPhase::Finished) {
        m.write_word(0xea44,0);
        m.write_long(0xe326,return_only);
    } else m.write_word(0xe366,1);
    return phase;
}
}

