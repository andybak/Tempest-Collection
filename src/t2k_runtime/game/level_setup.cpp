#include "gpu_storage.h"
#include "gpu_framebuffer.h"
#include "friendly_droid.h"
#include "player_initialization.h"
#include "hud_drawing.h"
#include "level_setup.h"
#include "game_effects.h"
#include "object_lists.h"
#include "wave_generation.h"
#include <algorithm>
#include <bit>

namespace tempest2000 {
namespace {
constexpr GameAddress web=0xcac8, current_wave=0x83ee, current_web=0xaa2a;
constexpr GameAddress web_color=0xcb34, flipper_color=0xcb36;
constexpr GameAddress modern_mode=0xe852, duel=0xe99e, beastly=0xea1e, pal=0x18d36;
int signed_word(uint16_t value) { return std::bit_cast<int16_t>(value); }

void draw_star_pattern(GameMemory& m,uint32_t x_phase,uint32_t y_phase,uint32_t x_step,uint32_t y_step) {
    constexpr GameAddress field=0x31000;
    m.write_long(field,256);
    for (unsigned i=0;i<256;++i) {
        const auto x=m.read_byte(0x815a46+uint8_t(x_phase>>16)),y=m.read_byte(0x815a46+uint8_t(y_phase>>16));
        const auto record=field+4+i*32;
        m.write_long(record,uint32_t(int32_t(std::bit_cast<int8_t>(x)))<<16);
        m.write_long(record+4,uint32_t(int32_t(std::bit_cast<int8_t>(y)))<<16);
        m.write_long(record+8,(255-i)<<17);
        const auto color=((x+128)&0xf0)|(((y+128)>>4)&15);
        m.write_word(record+12,uint16_t(color<<8));
        x_phase+=x_step;
        y_phase+=y_step;
    }
}

std::pair<unsigned,unsigned> star_steps(GameMemory& m) {
    uint16_t level=m.read_word(current_wave);
    if (level==31) level=163;
    const unsigned x=((level&255)+1)*2;
    return {x,x+(m.read_byte(address::random_table+x)&127)+4};
}
void prepare_star_field(GameMemory& m) {
    const auto [x,y]=star_steps(m);
    draw_star_pattern(m,0,64u<<16,x<<16,y<<16);
}

void assign_web_assets(GameMemory& m) {
    const auto number=m.read_word(current_web);
    unsigned index;
    if (m.read_word(duel)) index=m.read_byte(0x812494+(number&15))-1;
    else {
        if (signed_word(m.read_word(0xea22))<0) m.write_word(0xea22,0);
        index=uint16_t((number&m.read_word(0xe8d2))+m.read_word(0xe8d4));
    }
    const auto entry=0x84aau+signed_word(uint16_t(index<<7));
    const auto source=m.read_long(0x7d3eu+signed_word(uint16_t(index<<2)));
    m.write_long(0xcab0,entry+32);
    m.write_long(0xc98c,m.read_long(entry+4));
    m.write_long(0xc988,m.read_long(entry+8));
    m.write_word(0xc990,m.read_word(entry+12));
    m.write_long(0xc992,m.read_long(entry+14));
    m.write_word(0xc986,m.read_word(entry+18));
    m.write_word(0xc984,m.read_word(entry+20));
    m.write_word(0xdb3e,m.read_word(entry+22));
    m.write_word(web+54,0);
    m.write_long(web,m.read_long(entry));
    m.write_long(web+46,source);
}

void apply_wave_difficulty(GameMemory& m,uint16_t level,uint32_t extra_speed) {
    const auto rotation=m.read_byte(0x811134+((m.read_word(modern_mode)?16:level)>>4));
    m.write_word(0x7f5a,rotation);
    const auto crossing=m.read_byte(0x8153f2+rotation);
    m.write_word(0x7f74,uint16_t(crossing*257));
    const auto pause=m.read_byte(0x8153fa+crossing);
    m.write_word(0x7f5c,uint16_t(pause*257));
    const auto delay_offset=(signed_word(level)>>1)&0xfffe;
    m.write_word(0xdb38,m.read_word(0x815862+delay_offset));
    m.write_word(0x7fcc,m.read_word(0x81589a+delay_offset)&255);
    const auto speed_offset=uint16_t(level*2)&0xfffc;
    m.write_long(0x7f62,m.read_long(0x8154e2+speed_offset)+extra_speed);
    const auto enemy_speed=[&](GameAddress table) {
        const auto speed=m.read_long(table+speed_offset)+extra_speed;
        return m.read_word(pal)?speed+(speed>>2):speed;
    };
    m.write_long(0x7f56,enemy_speed(0x8155c2));
    m.write_long(0x7f5e,enemy_speed(0x8156a2));
    m.write_long(0x7f6e,enemy_speed(0x815782));
    m.write_long(0xe9e8,m.read_long(0x815402+speed_offset));
}

void color_level_objects(GameMemory& m) {
    const auto offset=m.read_word(duel)?0:((m.read_word(current_web)&127)>>3)&30;
    const auto color=m.read_word(0x8158d2+offset);
    auto flipper=m.read_word(0x8158e0+offset);
    m.write_word(web_color,color);
    m.write_word(flipper_color,flipper);
    for (const auto shape : {0x6238u,0x6d00u,0x6d5cu}) {
        m.write_word(shape+4,flipper);
        m.write_word(shape+52,flipper);
        flipper+=4;
        m.write_word(shape+20,flipper);
        m.write_word(shape+36,flipper);
    }
    const auto object=m.read_long(web);
    m.write_long(object,1);
    m.write_word(web+40,color);
    auto cursor=m.read_long(object+40);
    while (m.read_word(cursor)) {
        cursor+=2;
        while (auto vertex=m.read_word(cursor)&255) {
            m.write_word(cursor,uint16_t(color<<8|vertex));
            cursor+=2;
        }
        cursor+=2;
    }
}
}

void select_web_and_wave(GameMemory& m) {
    assign_web_assets(m);
    auto level=m.read_word(current_wave);
    if (!m.read_word(0xea16)) m.write_word(0xea06,m.read_byte(0x811118+((level>>4)&7)));
    for (unsigned i=0;i<16;++i) m.write_long(0xca6e + 4*i,0);
    m.write_word(0xcaae,0);
    m.write_word(0xe858,m.read_word(modern_mode)?21:18);
    m.write_long(0xcac2,0x70007);
    m.write_word(0xcac0,32);
    m.write_word(0xca68,1);
    m.write_word(0xca6a,0);
    m.write_word(0xca6c,0);
    for (unsigned i=0;i<20;++i) m.write_long(0xc9ae + 4*i,0);
    initialize_objects(m,{});

    uint32_t extra_speed=0;
    GameAddress wave_data;
    if (!m.read_word(modern_mode)&&signed_word(level)>=48) {
        wave_data=m.read_long(0x8121fa+(level&15)*4);
        extra_speed=uint32_t(level-48)<<9;
        level=48+(level&15);
    } else {
        wave_data=m.read_long(0x812036+signed_word(uint16_t(level*4)));
        if (!wave_data) {
            level=0;
            m.write_word(current_wave,0);
            wave_data=m.read_long(0x812036);
        }
    }
    initialize_wave(m,wave_data,{});
    m.write_word(0xdb3a,0);
    apply_wave_difficulty(m,level,extra_speed);
    color_level_objects(m);

    const auto wave=signed_word(m.read_word(current_wave));
    m.write_word(0xe9cc,2*std::clamp(wave-16,0,127));
    m.write_word(0xe9ca,2*std::min(wave,127));
    m.write_word(0xe9c8,4*std::min(wave,63));
    m.write_word(0xcac6,m.read_word(beastly)?7:std::min(wave>>3,3));
    prepare_star_field(m);
    for (auto addr : {0xe352u,0xdb74u,0xe34eu,0xe41au,0xe41eu,0xe41cu}) m.write_word(addr,0);
    uint32_t shot_speed=m.read_word(pal)?0x43333:0x38000;
    if (m.read_word(beastly)) shot_speed>>=1;
    m.write_long(0xe870,shot_speed);
    m.write_long(0xea9e,shot_speed);
    clear_superzapper(m,{});
    if (m.read_word(modern_mode)) {
        m.write_word(0xe394,28);
        m.write_word(0xe396,7);
    }
}

void refresh_level_selection(GameMemory& m) {
    const auto wave=m.read_word(current_wave);
    uint32_t bonus=uint16_t(wave*200+2600)*uint32_t(wave);
    for (int i=7;i>=0;--i) {
        m.write_byte(0xc978+i,uint8_t(bonus%10));
        bonus/=10;
    }
    m.write_long(0xc980,0xc978);
    unsigned first=8;
    for(unsigned i=0;i<8;++i) {
        const auto digit=m.read_byte(0xc978+i);
        if(digit && first==8)first=i;
        m.write_byte(0x8367+i,'0'+digit);
    }
    if(first==8) {first=6;m.write_byte(0x8367+6,'n');}
    m.write_long(0xe9ba,0x8367+first);
    const auto [x,y]=star_steps(m);
    const uint32_t step=0x60000+(uint32_t(wave)<<14);
    const uint32_t y_phase=(uint32_t(64+(wave&127))<<16)|uint16_t(64+256*y);
    draw_star_pattern(m,(256*x)<<16,y_phase,step,step);
}
void set_up_web(GameMemory& m) {
    m.write_long(web+4,0);
    m.write_long(web+8,0);
    m.write_long(web+12,366u<<16);
    m.write_long(web+28,0);
    m.write_word(web+32,0);
    m.write_word(web+34,1);
    m.write_word(web+40,m.read_word(web_color));
    m.write_word(web+42,0xfffe);
    select_web_and_wave(m);
}
namespace {
void create_duel_players(GameMemory& m) {
    m.write_long(0xcb08,m.read_long(address::free_objects));
    for (unsigned player=0;player<2;++player) {
        const auto o=m.read_long(address::free_objects);
        for (auto offset:{0,4,8,20,28,32,50}) m.write_long(o+offset,0);
        m.write_long(o+12,(player?190u:30u)<<16);
        m.write_long(o+16,m.read_long(0xc992)+2*player);
        m.write_long(o+24,0x400);m.write_long(o+36,m.read_long(0xdb40));
        m.write_word(o+40,player?0x8f:255);m.write_word(o+42,1);
        m.write_word(o+48,150);m.write_word(o+54,17);
        insert_object(m,o,{});
    }
    for (unsigned depth:{34u,186u}) {
        const auto o=m.read_long(address::free_objects);
        m.write_long(o,uint32_t(-13));
        for (auto offset:{4,8,16,50}) m.write_long(o+offset,0);
        m.write_long(o+12,depth<<16);
        for (auto offset:{20,28,34}) m.write_word(o+offset,0);
        m.write_word(o+54,31);
        insert_object(m,o,{});
    }
}

void initialize_duel_scores(GameMemory& m) {
    for (bool second:{false,true}) {
        m.write_long(0xe844,second?0x840000:0x40000);
        m.write_long(0xe848,second?0xd60100:0x560100);
        draw_pyramid(m,19,20,second?48:16,52);
    }
    for (bool second:{false,true}) {
        for (int i=4;i>=0;--i) {
            const auto x=uint16_t(second?298-26*i:42+26*i);
            copy_framebuffer_rectangle(m,0x50000,0x50000,{uint16_t(second?32:0),32,26,32,x,0},FramebufferCopy::screen);
            m.anchor_hud(x,0,26,32,second?1:-1);
        }
    }
    m.write_long(0xe9a6,0);m.write_long(0xe9aa,0xffffffff);
    m.write_word(0xe9ae,0xffff);m.write_word(0xcac0,8);
}
}
void prepare_web_selection(GameMemory& m,uint16_t x_fraction,uint16_t y_fraction) {
    m.write_word(0xe854,0);m.write_long(0xe37a,0);m.write_word(0xe8b0,0);
    m.write_long(0xe326,0x80e5aa);m.write_word(0xe366,0);m.write_word(0xe368,1);
    uint16_t limit=(m.read_word(0xe9ee)&254)+1;
    if (!m.read_word(modern_mode))limit=m.read_word(duel)?15:m.read_word(0xe9f2);
    m.write_word(0xe9f6,limit);
    auto wave=int16_t(limit)>15?limit:0;
    m.write_word(current_wave,wave);m.write_word(current_web,wave);
    const auto make_layer=[&](GameAddress record,unsigned type,unsigned y,
                              uint16_t xf,uint16_t yf,GameAddress image) {
        const auto left=uint16_t(-8-m.read_word(0xea90));
        m.write_long(record,(uint32_t(left)<<16)|xf);
        m.write_long(record+4,(uint32_t(y+m.read_word(0xea92))<<16)|yf);
        m.write_word(record+8,36);m.write_word(record+10,36);
        m.write_word(record+12,0);m.write_word(record+14,type);
        m.write_long(record+16,image);m.write_word(record+20,1);
    };
    make_layer(address::beasties,0,44,x_fraction,y_fraction,m.read_long(0xf03ff8));
    m.write_long(0xf03ff8,0x50000);m.write_long(0xf03ffc,0);
    submit_gpu_draw(m,0x81a526);
    if(!m.read_word(duel))m.write_long(0xe9ba,0);
    centered_text(m,0x814675,0x7b58,36);
    make_layer(address::beasties+64,8,60,36,uint16_t(44+m.read_word(0xea92)),0x50000);
    m.write_word(0xea8e,1);
    for(auto a:{0xe332,0xe336,0xe33a,0xe33e,0xe342,0xe346})m.write_long(a,0);
    m.write_long(0xf03fdc,0xff00);m.write_long(0xf03fd8,1100);
    m.write_word(0xdff8,26);m.write_long(0xdff4,4);m.write_long(0xdb6a,0x60000);
    if (wave) {
        wave=(wave-1)&0xfffe;
        m.write_word(current_wave,wave);m.write_word(current_web,wave);
    }
    initialize_objects(m,{});set_up_web(m);refresh_level_selection(m);
    m.write_long(web+12,410u<<16);m.write_long(0xe374,0x802e26);
    m.write_long(0xe326,0x802f3a);m.write_long(0xe32a,0x80da10);
    m.write_word(0xe36a,0);m.write_word(0xe366,0);m.write_word(0xe368,1);
}
bool start_game_life(GameMemory& m) {
    m.write_long(0xf03fdc,0xff00);m.write_long(0xf03fd8,1300);
    m.write_long(0xc980,0xc970);m.write_word(0xdb76,1);
    m.write_word(0xdff8,0);m.write_long(0xdff4,0);m.write_long(0xdb6a,0x20000);
    m.write_word(0xea8e,1);
    if (m.read_word(0x7d3c)&0x8000) {m.write_word(0xeaa6,1);return false;}
    draw_remaining_lives(m);
    initialize_objects(m,{});
    set_up_web(m);
    const bool duel=m.read_word(0xe99e)!=0;
    const auto screen=m.read_long(0xf03ff8);
    if (duel) {
        create_duel_players(m);
        m.write_long(0xf03ff8,0x50000);m.write_long(0xf03ffc,0);
        submit_gpu_draw(m,0x81a526);
    }
    // The foreground keeps the upper words left by level setup as fractional layer coordinates.
    constexpr auto layer=address::beasties+64;
    const auto x=uint16_t(-8-m.read_word(0xea90)),y=uint16_t(60+m.read_word(0xea92));
    m.write_long(layer,(uint32_t(x)<<16)|(duel?186:m.read_word(0xe870)));
    m.write_long(layer+4,(uint32_t(y)<<16)|m.read_word(0x31008+255*32));
    m.write_word(layer+8,36);m.write_word(layer+10,36);m.write_word(layer+12,0);
    m.write_word(layer+14,duel?7:8);m.write_long(layer+16,0x50000);m.write_word(layer+20,1);
    if (duel) {
        initialize_duel_scores(m);
        m.write_long(0xf03ff8,screen);
    } else {
        m.write_long(0xcb08,m.read_long(address::free_objects));
        auto players=m.read_word(0xe384);
        m.write_word(0xe3bc,players);
        do {
            const auto claw=m.read_long(address::free_objects);
            initialize_player_claw(m,claw,players,{});
            insert_object(m,claw,{});
            create_friendly_droid(m,true,{});
            m.write_word(0xe3bc,--players);
        } while (players);
    }
    m.write_long(0xe326,0x80c7ee);m.write_long(0xdff4,0);m.write_long(0xe374,0x80f05e);
    m.write_word(0xea44,m.read_word(0xe9b4));m.write_word(0xe36a,0);
    return true;
}

}

