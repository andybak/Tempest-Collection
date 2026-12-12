#include "startup_tables.h"
#include "hud_drawing.h"
#include "gpu_framebuffer.h"
#include "object_lists.h"
#include "vector_geometry.h"
#include "world_update.h"
#include "sound_effects.h"
#include "music_control.h"
#include <algorithm>
#include <bit>
#include <stdexcept>

namespace tempest2000 {
namespace {
void clear_startup_screens(GameMemory& m) {
    // CPU clrscreen always programs 280 rows, in either video region.
    for (GameAddress screen : {0x100000u,0x134800u,0x50000u}){
        m.issue_blit(BlitTransfer::FillPixels,384,280);
        for (unsigned i=0;i<384*280*2;i+=4) m.write_long(screen+i,0);
        m.wait_for_cpu_blit();
    }
}

// The level formatter first writes raw digits backwards into linebuff, then
// suppresses leading zeros when copying ASCII into the fixed-width menu row.
void format_level(GameMemory& m,GameAddress dest,uint8_t stored,unsigned width) {
    unsigned level=std::min<unsigned>(unsigned(stored)+1,99);
    constexpr GameAddress end=0x18c74;
    for (unsigned i=0;i<width;++i) {
        m.write_byte(end-1-i,uint8_t(level%10));
        level/=10;
    }
    auto cursor=end-width;
    while (cursor<end && !m.read_byte(cursor)) ++cursor;
    while (cursor<end) m.write_byte(dest++,uint8_t('0'+m.read_byte(cursor++)));
}

void expand_keys(GameMemory& m) {
    unsigned count=0;
    for (;count<4;++count) {
        const auto entry=0x8098+4*count;
        const auto level=m.read_byte(entry+3);
        if (!level) break;
        const auto text=0x8376+20*count;
        m.write_long(0x83ce + 4*count,text);
        for (unsigned i=0;i<3;++i) {
            const auto letter=m.read_byte(entry+i);
            m.write_byte(text+i,letter?letter:' ');
        }
        format_level(m,text+11,level,2);
    }
    m.write_word(0x8478,uint16_t(count-1));
    m.write_long(0x83ce + 4*count,0);
}

uint32_t divide_word(uint32_t value,uint16_t divisor) {
    const auto quotient=value/divisor;
    if (quotient>0xffff) return value;
    return ((value%divisor)<<16)|quotient;
}

void expand_scores(GameMemory& m) {
    for (unsigned i=0;i<10;++i) {
        const auto record=0x803e + 8*i, row=0x80bc+64*i;
        for (unsigned j=3;j<63;++j) m.write_byte(row+j,' ');
        auto text=row+4;
        if (!i) {
            text=row+2;
            for (unsigned j=0;j<6;++j) {
                const auto letter=m.read_byte(0x803e + 80+j);
                if (!letter) break;
                m.write_byte(text++,letter);
            }
            m.write_byte(text++,' ');
            m.write_byte(text++,'(');
        }
        for (unsigned j=0;j<3;++j) {
            const auto letter=m.read_byte(record+4+j);
            m.write_byte(text++,letter?letter:' ');
        }
        if (!i) m.write_byte(text++,')');
        m.write_byte(text++,' ');
        const auto score=m.read_long(record);
        uint32_t top=uint16_t(divide_word(score,10000));
        auto bottom=score-top*10000;
        auto dest=text+7;
        for (unsigned digit=0;digit<4;++digit) {
            const auto packed=divide_word(bottom,10);
            m.write_byte(--dest,uint8_t('0'+(packed>>16)));
            bottom=uint16_t(packed);
        }
        do {
            m.write_byte(--dest,uint8_t('0'+top%10));
            top/=10;
        } while (top);
        text+=9;
        for (const char letter : {'l','v','l'}) m.write_byte(text++,letter);
        format_level(m,text+1,m.read_byte(record+7),3);
        m.write_byte(text+4,0);
    }
}

void initialize_vector_pools(GameMemory& m) {
    m.write_long(0x84a2,0xefac);
    m.write_long(0x84a6,0x14d68);
    m.write_long(0xe32e,0xaa34);
}

void build_object_models(GameMemory& m) {
    struct Model { GameAddress source,slot; };
    constexpr Model models[]={
        {0x813b46,0xca5c}, // ev
        {0x813bbb,0xca60}, // la_routine
        {0x813c08,0xca64}, // pu
        {0x81397e,0xcb0c}, // shot
        {0x813f45,0xca58}, // chevre
        {0x81399a,0xcb10}, // flipper
        {0x8139b9,0xcb14}, // zap
        {0x8139ec,0xcb18}, // fliptank
        {0x813a3b,0xcb1c}, // fusetank
        {0x813aa8,0xcb20}, // pulstank
        {0x813af9,0xcb24}, // spike
        {0x813b0a,0xcb28}, // spiker
        {0x813cab,0xcb2c}, // fuse1
        {0x813d03,0xcb30}, // fuse2
        {0x813d5b,0xcab4}, // b250
        {0x813daf,0xcab8}, // b500
        {0x813dfa,0xcabc}, // b750
        {0x813ef3,0xca50}, // oneup
    };
    VectorParameters p{{0,1,1},{0,0,0},0,0,0};
    for (auto model:models) {
        if (model.source==0x81397e) p.center={9,9,0};
        m.write_long(model.slot,build_vector_3d(m,model.source,p).object);
    }
    for (unsigned i=0;;++i) {
        const auto source=m.read_long(0x7e1a+4*i);
        m.write_long(0xc996+4*i,build_vector_3d(m,source,p).object);
        if (source==0x813e3f) break;
    }
    p.scale[0]=1;
    p.center={2,2,2};
    m.write_long(0xca54,build_vector_3d(m,0x8124e4,p).object);
}

void initialize_score_image(GameMemory& m) {
    auto dest=GameAddress(0x169b40);
    for (unsigned line=0;line<18;++line) {
        for (unsigned digit=0;digit<8;++digit)
            for (unsigned x=0;x<32;x+=4) {
                m.write_long(dest,m.read_long(0x855e80+640*line+x));
                dest+=4;
            }
    }
}

}

void apply_fire_buttons(GameMemory& m) {
    for (unsigned i=0;i<3;++i) {
        const auto choice=m.read_word(0x80aa+2*i);
        m.write_byte(0x8002+16*i,uint8_t(choice+65));
        const auto offset=std::bit_cast<int16_t>(uint16_t(choice<<2));
        m.write_long(0x7fbe + 4*i,m.read_long(0x8146d0+offset));
    }
}

void initialize_cartridge_assets(GameMemory& m,StartupDevices& devices,CartridgeEeprom& saves) {
    load_cartridge_settings(m,saves);
    configure_input_timer(m,devices);
    apply_fire_buttons(m);
    expand_keys(m);
    expand_scores(m);
    for (unsigned i=0;i<256;++i)
        m.write_byte(0x30000+i,m.read_byte(0x815a46+i)^0x80);
    if (!m.read_byte(0x80a8)) {
        m.write_word(0xea30,1);
        m.write_byte(0xea40,0x80);
    }
    initialize_objects(m,{});
    initialize_priorities(m,{});
    initialize_score_image(m);
    draw_remaining_lives(m);
    initialize_vector_pools(m);
    devices.write_word(0xf00400,0);
    devices.write_word(0xf00408,0);
    devices.write_word(0xf0040a,0xffff);
    devices.write_word(0xf00402,0x88ff);
    devices.write_word(0xf00028,0x06c1);
    clear_startup_screens(m);
    initialize_vector_pools(m);
    build_claw_geometry(m);
    build_web_geometry(m,{{0,1,1},{9,9,0},0,0,0});
    build_object_models(m);
    m.write_word(0xe360,1);
    m.write_word(0xe418,1);
    m.write_long(0xe370,0x100000);
    m.write_long(0x30100,0);
    m.write_long(0x849e,0x808d38);
    m.write_word(0xaa2a,0);
    m.write_word(0x83ee,0);
    m.write_long(0xf03fdc,0xff00);
    m.write_long(0xf03fd8,1300);
}
void refresh_score_tables(GameMemory& m) {expand_scores(m);expand_keys(m);}
void refresh_key_table(GameMemory& m) {expand_keys(m);}

void reset_level_selection(GameMemory& m) {
    m.write_word(0x83ee,0); // cwave
    m.write_word(0xaa2a,0); // cweb
    for (GameAddress addr=0xe9ee;addr<=0xe9f4;addr+=2) m.write_word(addr,15);
}

void begin_title_reset(GameMemory& m) {
    if (m.read_word(0xea48)) stop_warp_audio(m,true,{});
    flush_sound_effects(m,true,{});
    if (m.read_word(0xe9b0)) reset_level_selection(m);
    change_music_volume(m,m.read_byte(0x80a9),1,true,{});
    apply_region_settings(m);
    m.write_long(0x7fd4,0xf80000);
    clear_startup_screens(m);
    m.write_word(0xea06,1); // request the theme at the next music dispatch
}

TitleResetRoute resume_title_reset(GameMemory& m) {
    constexpr uint32_t resetButtons=0x10001, optionButton=0x200;
    const auto held=m.read_long(0x8488)|m.read_long(0x848c);
    if ((held&(resetButtons|optionButton))==(resetButtons|optionButton))
        return TitleResetRoute::ConfirmErase;
    if (held&resetButtons) return TitleResetRoute::WaitForRelease;

    m.write_word(0xea16,0); // unblock transitions
    m.write_word(0xe9b0,0);
    m.write_word(0xe99e,0); // exit head-to-head
    m.write_long(0xea7a,0x2000);
    m.write_long(0xea7e,0x2000);
    m.write_word(0xe360,1);
    m.write_word(0x7fce,0xffff);
    for (GameAddress addr : {0xeaa8u,0xe8d0u,0xe8ceu,0xea8eu,0xe8ccu,0xea6cu,
                             0xe8b0u,0xea64u,0xea44u,0xe9b4u,0xe854u})
        m.write_word(addr,0);
    m.write_long(0xe362,0); // scheduled routine
    m.write_long(0xe87e,0); // active message
    for (GameAddress addr : {0xe9c6u,0xea1eu,0xea20u}) m.write_word(addr,0);
    if (!(m.read_word(0x8476)&0x8000)) reset_level_selection(m);
    m.write_word(0x8476,0xffff);
    m.write_word(0xea0a,0);
    m.write_word(0xea22,0);
    if (m.read_word(0xea46)) {
        m.write_word(0xea46,0);
        return TitleResetRoute::Options;
    }
    apply_region_settings(m);
    return TitleResetRoute::VersionScreen;
}
} // namespace tempest2000
