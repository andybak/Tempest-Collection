#include "frame_scene_updates.h"
#include "elapsed_motion.h"
#include "camera.h"
#include "level_setup.h"
#include "object_lists.h"
#include "friendly_droid.h"
#include "player_initialization.h"
#include "wave_generation.h"
#include "world_update.h"
#include "powerups.h"
#include "game_effects.h"
#include "sound_effects.h"
#include <bit>

namespace tempest2000 {
namespace {
constexpr GameAddress routine = 0xe326, web = 0xcac8;
void begin_active_play(GameMemory& m) {
    m.write_long(routine,0x80c960);
    if (m.read_word(0xe8cc)) m.write_word(0xe8d0,248);
    m.write_long(m.read_long(web),0);
}
}
void advance_exploding_player(GameMemory& m) {
    straighten_camera_roll(m,{});
    const auto claw=m.read_long(0xcb08);
    m.write_long(claw,m.read_long(0xcb14));
    m.write_long(0xe33e,m.read_long(claw+4));
    m.write_long(0xe342,m.read_long(claw+8));
    m.write_word(claw+28,m.read_word(claw+28)+12);
    m.write_word(claw+36,m.read_word(claw+36)-0x80);
    m.write_long(0xe33a,m.read_long(0xe33a)-0x11000);
    const auto depth=m.read_long(claw+12)-0x4000;
    m.write_long(claw+12,depth);
    if (!(depth&0x80000000u)) {
        move_camera(m);
        return;
    }
    m.write_word(claw+34,0);
    start_death_scream(m,{});
    m.write_long(routine,0x80c52c);
    m.write_word(0xe8d0,0);
}

void descend_with_capturing_flipper(GameMemory& m) {
    const auto flipper=m.read_long(0xdb62),claw=m.read_long(0xcb08);
    change_sound_effect(m,8,m.read_word(0xea26),0,0xffff);
    change_sound_effect(m,8,m.read_word(0xea28),0,0xfffe);
    m.write_word(flipper+12,m.read_word(flipper+12)+2);
    const auto depth=uint16_t(m.read_word(claw+12)+2);
    m.write_word(claw+12,depth);
    if(std::bit_cast<int16_t>(depth)>=190){
        m.write_long(routine,0x80c52c);
        m.write_word(0xe8d0,0);
    }
}

void advance_captured_player(GameMemory& m) {
    straighten_camera_roll(m,{});
    const auto depth=uint16_t(m.read_word(0xe33a)-8);
    m.write_word(0xe33a,depth);
    m.write_word(0xca4e,0);
    if (std::bit_cast<int16_t>(depth)>-400) return;
    m.write_long(routine,0x80e5aa);
    m.write_word(0x7d3c,m.read_word(0x7d3c)-1);
    m.write_word(0xea44,0);
    m.write_word(0xe9b4,0);
    m.write_word(0x849c,1);
}

void advance_web_arrival(GameMemory& m) {
    m.write_long(web+12,m.read_long(web+12)-0x10000);
    const auto turn=uint16_t(m.read_word(web+30)+1);
    const auto tilt=std::bit_cast<int16_t>(turn)>>1;
    m.write_word(web+32,uint16_t(tilt+128));
    m.write_word(web+30,turn&255);
    if (!(turn&255)) begin_active_play(m);
}

namespace {
void poll_superzapper(GameMemory& m) {
    const auto mask=m.read_long(0x7fc6),first=m.read_long(0x8488);
    const bool paired=m.read_word(0xe384)==2;
    const auto second=paired?m.read_long(0x848c):0;
    if (!((first|second)&mask)) return;
    if ((m.read_word(0xca68)&0x8000)||m.read_word(0xca6a)) return;
    if (paired) m.write_word(0xea50,(second&mask)!=0);
    const auto charges=uint16_t(m.read_word(0xca68)-1);
    m.write_word(0xca68,charges);
    if (!(charges&0x8000)) set_message(m,0x814621,0,0x8000,{});
    m.write_word(0xca6a,1);
    m.write_word(0xea0c,7);
    m.write_word(0xea0e,10);
    const auto first_player=m.read_long(0xcb08);
    const auto emitter=first_player && first_player<=GameMemory::ram_size-64 && (second&mask)
        ? m.read_long(first_player+56) : first_player;
    play_selected_effect(m,{},emitter);
}
}

void advance_gameplay_frame(GameMemory& m) {
    auto flags=move_camera(m);
    if (m.read_word(0xe99e)) {
        update_world_objects(m,flags);
        set_camera_targets(m,true);
        m.write_long(0xe33e,0);
        auto remaining=m.read_word(0xe9ae);
        if (remaining&0x8000) return;
        m.write_word(0xe9ae,--remaining);
        if (!remaining) {
            m.write_word(0xea44,0);m.write_word(0xe9b4,0);
            m.write_long(routine,0x80e5aa);m.write_word(0x849c,1);
        }
        return;
    }
    flags=update_wave_generation(m,flags);
    if (m.read_word(0xeaa4)&&m.read_word(0x8474)!=0xfffe) {
        if (m.read_byte(0x848a)&2) flags=skip_current_web(m,flags);
        else if (m.read_long(0x8488)&4) {
            m.write_word(0xe8c4,0xffff);
            flags=set_message(m,0x8142b0,0,0x8000,flags);
        }
    }
    poll_superzapper(m);
    update_world_objects(m,flags);
    set_camera_targets(m);
}

namespace {
void move_outward(GameMemory& m) {
    const auto speed=m.read_long(web+20);
    m.write_long(0xe33a,m.read_long(0xe33a)+speed);
    m.write_long(web+24,m.read_long(web+24)+speed);
    m.write_long(web+20,speed+m.read_long(0xe9e8));
}
}
void advance_web_departure(GameMemory& m) {
    straighten_camera_roll(m,{});
    m.write_long(0xdff4,3);
    m.write_long(0xdff8,m.read_long(0xdff8)+0x4000);
    move_outward(m);
    if (int16_t(m.read_word(0xe33a))>260) {
        m.write_long(routine,0x80d4d4);
        m.write_word(web+34,0);
    } else if (int16_t(m.read_word(0xe398))<190) {
        poll_superzapper(m);
        update_world_objects(m,{});
        set_camera_targets(m);
    }
}
void advance_hyperspace(GameMemory& m) {
    update_world_objects(m,{});
    m.write_long(0xdff8,m.read_long(0xdff8)+0x4000);
    move_outward(m);
    const auto claw=m.read_long(0xcb08);
    m.write_word(claw+36,m.read_word(claw+36)-64);
    m.write_long(0xe398,m.read_long(0xe398)+0x1000);
}
void update_warp_flash(GameMemory& m,FrameDevices& devices) {
    const auto flash=m.read_long(0xdffc);
    devices.write_background(flash);
    if (flash) m.write_long(0xdffc,flash-0x11111111u);
}
void advance_web_approach(GameMemory& m,FrameDevices& devices) {
    update_warp_flash(m,devices);
    m.write_long(0xdff8,m.read_long(0xdff8)+0x4000);
    auto charge_delay=m.read_word(0xea32);
    if (charge_delay) {
        m.write_word(0xea32,--charge_delay);
        if (!charge_delay) {
            for (int voice=0;voice<2;++voice) {
                m.write_word(0xea0c,22);m.write_word(0xea0e,101);
                play_selected_effect(m,{});
            }
        }
    }
    const auto speed=m.read_long(web+20)-m.read_long(0xe9e8);
    const auto remaining=m.read_long(web+24)-speed;
    m.write_long(web+20,speed);
    m.write_long(0xe33a,m.read_long(0xe33a)+speed);
    m.write_long(web+24,remaining);
    if (remaining) return;
    m.write_long(0xcb08,m.read_long(address::free_objects));
    auto players=m.read_word(0xe384);
    m.write_word(0xe3be,players);
    do {
        const auto claw=m.read_long(address::free_objects);
        initialize_player_claw(m,claw,players,{});
        insert_object(m,claw,{});
        m.write_word(0xe3be,--players);
    } while (players);
    create_friendly_droid(m,true,{});
    m.write_word(0xe33c,0);
    m.write_long(0xdff4,0);
    begin_active_play(m);
}

uint8_t pulse_color(GameMemory& m, uint8_t phase) {
    const auto sine = m.read_byte(0x815a46 + phase) ^ 0x80;
    const auto cosine = m.read_byte(0x815a46 + uint8_t(phase+64)) ^ 0x80;
    return uint8_t((sine & 0xf0) | (cosine >> 4));
}

uint16_t paint_web(GameMemory& m,bool psychedelic) {
    const auto object = m.read_long(web);
    const auto step=(m.read_word(0x7fce)&0x8000)?2:8;
    auto phase = uint8_t(m.read_word(0xe37e)*step);
    const auto color = psychedelic ? uint16_t(pulse_color(m,phase)) : m.read_word(0xcb34);
    if (!psychedelic) m.write_long(object,0);
    m.write_word(web+40,color);
    uint16_t last_colour=color;
    auto cursor = m.read_long(object+40);
    while (m.read_word(cursor)) {
        cursor += 2;
        for (;;) {
            phase += 2;
            const auto edge_color = psychedelic ? pulse_color(m,phase) : color;
            last_colour=edge_color;
            const auto vertex = m.read_word(cursor) & 0xff;
            cursor += 2;
            if (!vertex) break;
            m.write_word(cursor-2,uint16_t((edge_color << 8) | vertex));
        }
    }
    return last_colour;
}

namespace {
void announce_unlock(GameMemory& m) {
    m.write_word(0xea0c,21);
    for (const auto pitch : {0x160u,0x162u}) {
        m.write_word(0xea0e,101);
        m.write_long(0xea12,pitch);
        play_selected_effect(m,{});
    }
}
}

void update_game_frame_effects(GameMemory& m, FrameDevices& devices) {
    m.write_long(0xdb66,move_at_rate(m,0,0xdb66,m.read_long(0xdb6a)).value);
    const auto frames = m.read_word(0xe37e);
    const auto color = std::rotl(pulse_color(m,uint8_t(frames)),4);
    m.write_word(0xe3c0,color);
    devices.write_palette(1,uint16_t((color << 8) | 0xff));
    update_message(m,{});
    const auto target = m.read_word(0xe8d0);
    const auto current = m.read_word(0xe8ce);
    if (target != current) m.write_word(0xe8ce,uint16_t(current + (target ? 8 : -8)));
    const auto holiday = m.read_word(0x7fce);
    if (holiday & 0x8000) return;
    m.write_word(0x7fce,uint16_t(holiday-1));
    if (!holiday) paint_web(m,false);
    else if (!(frames & 3)) paint_web(m,true);
}

void update_option_selector(GameMemory& m) {
    const auto screen = m.read_long(0x83e6);
    const auto pad = m.read_long(0x8488);
    if (screen == 0x8141cc) {
        if ((pad & 0x200e0000) == 0x200e0000 && !m.read_word(0xeaa4)) {
            m.write_word(0xeaa4,1);
            announce_unlock(m);
        }
        if (pad & 0x200) {
            m.write_word(0xe9b2,1);
            m.write_long(routine,0x80e5aa);
            return;
        }
    }
    if (screen == 0x7e02) {
        if (!(m.read_byte(0x80b0) & 64) && (pad & m.read_long(0x848c) & 0x10000000)) {
            m.write_byte(0x80b0,m.read_byte(0x80b0)|64);
            announce_unlock(m);
        }
        if (m.read_byte(0x80b0) & 64) {
            m.write_long(0x7e12,0x814506);
            m.write_word(0xe850,2);
        }
    }
    m.write_word(0xe9b8,1000);
    unsigned direction = (pad | m.read_long(0x848c)) >> 16;
    if (m.read_word(0xea78)) {
        const auto rotary = m.read_long(0xea6e);
        if (rotary) {
            direction |= (rotary >> 31) ? 0x10 : 0x20;
            m.write_long(0xea6e,0);
        }
    }
    if (!(direction & 0x30)) return;
    const auto selected = m.read_word(0x7fd2);
    const auto last = m.read_word(0xe850);
    const uint16_t next = direction & 0x10 ? (selected ? uint16_t(selected-1) : last)
                                           : (selected == last ? 0 : uint16_t(selected+1));
    m.write_word(0x7fd2,next);
    m.write_long(routine,0x8048ca);
    m.write_word(0xea0c,21);
    m.write_word(0xea0e,101);
    play_selected_effect(m,{});
}

void scroll_web_selection(GameMemory& m,bool next) {
    const auto tilt=m.read_word(web+30)&0xfc;
    if(tilt)m.write_word(web+30,tilt+(tilt<127?-4:4));
    const auto x=int16_t(m.read_word(0xe332)&0xfffc);
    if(x)m.write_word(0xe332,uint16_t(x+(x<0?4:-4)));
    m.write_long(web+12,m.read_long(web+12)+(next?-0x40000:0x40000));
    m.write_word(web+28,m.read_word(web+28)+(next?-2:2));
    const auto count=uint16_t(m.read_word(web+24)+1);
    m.write_word(web+24,count);
    if(int16_t(count)<50)return;
    const int step=2-m.read_word(0xe99e);
    m.write_word(0x83ee,m.read_word(0x83ee)+(next?step:-step));
    m.write_word(0xaa2a,m.read_word(0xaa2a)+(next?step:-step));
    if(!next && int16_t(m.read_word(0xaa2a))<0) {
        m.write_word(0x83ee,0);m.write_word(0xaa2a,0);
    }
    select_web_and_wave(m);
    m.write_long(0xdffc,0xffffffff);
    refresh_level_selection(m);
    m.write_long(web+12,next?354u<<16:std::rotl(uint32_t(-46),16));
    m.write_word(web+26,next?-4:4);
    m.write_long(routine,0x8031ea);
}

void update_web_selection_input(GameMemory& m) {
    m.write_word(web+28,uint16_t(m.read_word(web+28)+1));
    const auto held = m.read_long(0x8488);
    const auto flags = m.read_byte(0x80b0);
    const auto versus = m.read_word(0xe99e);
    const bool forward = held & ((flags & 8) ? 0x20000000 : 0x00200000);
    const bool backward = held & ((flags & 8) ? 0x2000 : 0x00100000);
    if (forward || backward) {
        const auto step = uint16_t(2-versus);
        const auto wave = m.read_word(0x83ee);
        if (forward) {
            if (uint16_t(wave-step) & 0x8000) return;
            m.write_long(routine,0x8030f6);
        } else {
            if (std::bit_cast<int16_t>(uint16_t(wave+step)) >
                std::bit_cast<int16_t>(m.read_word(0xe9f6))) return;
            m.write_long(routine,0x803176);
        }
        m.write_word(web+24,0);
        return;
    }
    const bool beast = (flags & 4) && !versus && (held & 0x200);
    if (beast || (held & 0x22002000)) {
        m.write_word(0xea1e,beast ? 1 : 0);
        m.write_word(0xea44,0);
        m.write_word(0xe9b4,0);
        m.write_long(routine,0x80e5aa);
        m.write_word(0x849c,1);
        m.write_word(0xdff2,1);
        return;
    }
    if (versus || (flags & 8)) return;
    const auto x = std::bit_cast<int16_t>(m.read_word(0xe332));
    if (held & 0x00400000) {
        if (x > -80) m.write_long(0xe332,m.read_long(0xe332)-0x11000);
        m.write_word(web+30,uint16_t(m.read_word(web+30)+1));
    } else if (held & 0x00800000) {
        if (x < 80) m.write_long(0xe332,m.read_long(0xe332)+0x11000);
        m.write_word(web+30,uint16_t(m.read_word(web+30)-1));
    }
}
}
