#include "frame_interrupt.h"
#include "elapsed_motion.h"
#include "score_entry.h"
#include "bonus_course.h"
#include "display_list.h"
#include "frame_timing.h"
#include "frame_scene_updates.h"
#include "game_effects.h"
#include "music_control.h"
#include "scene_transitions.h"
#include "sound_effects.h"
#include "world_update.h"
#include "tracker_voices.h"
#include "module_tracker.h"
#include <bit>
#include <stdexcept>
#include <string>

namespace tempest2000 {
namespace {
constexpr GameAddress routine = 0xe326, saved_routine = 0xe37a, paused = 0xe854;
constexpr GameAddress idle = 0x80e5aa, pause_press = 0x80dede, pause_menu = 0x80df4a;
constexpr GameAddress button_release = 0x80df28, pause_exit = 0x80e1b2;
constexpr GameAddress pad1 = 0x8488, pad2 = 0x848c, players = 0xe384, versus = 0xe99e;
constexpr GameAddress volume = 0x80a8, stopped = 0xea30, tune = 0xea06, last_tune = 0xea08;
constexpr GameAddress adjust = 0xe9f8, tune_on = 0xea3a, fx_on = 0xea3c;
constexpr uint32_t pause_key = 0x10000000;

uint32_t active_buttons(GameMemory& m) {
    auto held = m.read_long(pad1);
    if (m.read_word(versus) || m.read_word(players) == 2)
        held |= m.read_long(pad2);
    return held;
}

void set_volume(GameMemory& m, uint8_t value, unsigned channel = 0) {
    change_music_volume(m,value,static_cast<uint16_t>(channel),true,{});
}

void keypad_options(GameMemory& m, FrameDevices& devices, uint32_t held) {
    constexpr GameAddress debounce = 0xea42;
    if (m.read_word(debounce)) {
        if (!((m.read_long(pad1) | m.read_long(pad2)) & 0x000f00ff))
            m.write_word(debounce,0);
        return;
    }
    if (held & 0x000e0000) m.write_word(0xe350,0);
    else if (held & 0xe0) m.write_word(0xe350,1);
    else if (held & 0x0e) m.write_word(0xe350,2);
    else if (held & 0x10) {
        if (m.read_word(stopped)) {
            m.write_byte(volume,m.read_byte(0xea40));
            resume_selected_tune(m,devices);
        } else {
            m.write_word(stopped,1);
            m.write_byte(0xea40,m.read_byte(volume));
            m.write_byte(volume,0);
            m.write_word(debounce,10);
            m.write_word(0xea58,1);
            stop_module_voices(m);
        }
    } else if (m.read_byte(pad1+3) & 4) {
        m.write_word(0xe8c4,0xffff);
        set_message(m,0x8142b0,0,0x8000,{});
    }
}

void check_pause(GameMemory& m, FrameDevices& devices) {
    const auto held = active_buttons(m);
    if ((held & 0x10001) == 0x10001) {
        m.write_word(0xe9b0,1);
        m.write_word(0xe9b6,0);
    }
    auto pause_buttons = held;
    if (m.read_word(0xea0a)) {
        pause_buttons &= 0x22002000;
        if (pause_buttons) {
            m.write_word(0xe9b0,1);
            m.write_word(0xea46,1);
        }
    }
    keypad_options(m,devices,held);
    if (m.read_long(routine) == idle || !m.read_word(0xea44) ||
        m.read_long(saved_routine) || !(pause_buttons & pause_key)) return;
    set_volume(m,0);
    flush_sound_effects(m,false,{});
    m.write_word(adjust,0xffff);
    m.write_long(saved_routine,m.read_long(routine));
    m.write_long(routine,pause_press);
    m.write_word(paused,1);
}

void update_tune_request(GameMemory& m, FrameDevices& devices) {
    const auto request = m.read_word(tune);
    if (!request) return;
    if (!(request & 0x8000)) {
        if (m.read_word(0xe9b6) || request == m.read_word(last_tune)) {
            m.write_word(tune,0);
            return;
        }
        m.write_word(last_tune,request);
        m.write_word(0xea04,50);
        m.write_word(tune,uint16_t(0-request));
        start_music_fade(m,false,{});
    } else if (m.read_word(stopped)) {
        m.write_word(0xea04,0xffff);
    } else {
        const auto count = uint16_t(m.read_word(0xea04)-1);
        m.write_word(0xea04,count);
        if (count & 0x8000) {
            m.write_word(tune,0);
            play_module(m,devices,uint16_t(0-request-1));
        }
    }
}

void adjust_volume(GameMemory& m, FrameDevices& devices, bool effects) {
    const auto addr = volume + unsigned(effects);
    const auto direction = m.read_byte(0xea5b);
    if (direction & 0x10) {
        if (!effects && !m.read_byte(addr) && m.read_word(stopped)) {
            m.write_word(stopped,0);
            const auto index = uint16_t(m.read_word(last_tune)-1);
            m.write_word(tune,0);
            play_module(m,devices,index);
        }
        if (m.read_byte(addr) != 255) {
            m.write_byte(addr,uint8_t(m.read_byte(addr)+1));
            if (effects) m.write_word(stopped,0);
        }
    } else if (direction & 0x20) {
        if (m.read_byte(addr)) m.write_byte(addr,uint8_t(m.read_byte(addr)-1));
        else if (!effects) {
            m.write_word(stopped,1);
            stop_module_voices(m);
        }
    }
}

void run_pause_menu(GameMemory& m, FrameDevices& devices) {
    const auto frames = uint16_t(m.read_word(0xea24)+1);
    m.write_word(0xea24,frames);
    auto held = m.read_long(pad1);
    if (!m.read_word(versus) || m.read_word(players) != 2) held |= m.read_long(pad2);
    m.write_long(0xea5a,held);
    if (held & 0x80008) m.write_word(0xea38,0);
    if (held & 0x20000000) {
        m.write_long(routine,button_release);
        if (m.read_word(tune_on)) {
            set_volume(m,0);
            m.write_word(tune_on,0);
            m.write_word(adjust,0xffff);
        } else {
            m.write_word(tune_on,1);
            m.write_word(fx_on,0);
            m.write_word(adjust,0);
        }
    }
    if (held & 0x02000000) {
        m.write_long(routine,button_release);
        if (m.read_word(fx_on)) {
            m.write_word(adjust,0xffff);
            m.write_word(fx_on,0);
        } else {
            m.write_word(fx_on,1);
            set_volume(m,0);
            m.write_word(tune_on,0);
            set_effects_enabled(m,true,{});
            m.write_word(adjust,1);
        }
    }
    if (!(m.read_word(adjust) & 0x8000)) {
        if (m.read_word(tune_on)) {
            adjust_volume(m,devices,false);
            set_volume(m,m.read_byte(volume));
        } else if (m.read_word(fx_on)) {
            if (!(frames & 31)) {
                m.write_word(0xea0c,11);
                play_selected_effect(m,{});
            }
            set_volume(m,m.read_byte(volume+1),1);
            adjust_volume(m,devices,true);
        }
    }
    if ((m.read_long(pad1) | m.read_long(pad2)) & pause_key) {
        set_volume(m,m.read_byte(volume));
        set_effects_enabled(m,true,{});
        m.write_long(routine,pause_exit);
        m.write_word(0xea58,1);
        if (m.read_word(0xea48)) start_warp_audio(m,{});
    }
}

void dispatch(GameMemory& m, FrameDevices& devices, GameAddress target) {
    switch (target) {
    case idle: return;
    case 0x805958:
        if(!m.read_word(0xe854)) {
            m.write_word(0xe3c8,m.read_word(0xe3c8)-1);
            if(m.read_word(0xe3c8)&0x8000)m.write_word(0xe8b2,0xffff);
        }
        return;
    case 0x805444:{
        m.write_long(0x83ea,m.read_long(0x83ea)+m.read_long(0x7d34));
        const auto pressed=m.read_long(pad1)&0x22002000u;
        if(pressed){
            m.write_long(0xe9e2,pressed);m.write_long(routine,idle);m.write_word(0xe8b2,1);
        }
        return;
    }
    case 0x804c92:update_tunnel_course(m);return;
    case 0x805978:update_gate_course(m,devices);return;
    case 0x8068f4:case 0x806a08:update_letter_selector(m,target==0x806a08);return;
    case 0x80d474: advance_web_departure(m); return;
    case 0x80d4d4: advance_hyperspace(m); return;
    case 0x80d518: advance_web_approach(m,devices); return;
    case 0x80c592: advance_exploding_player(m); return;
    case 0x80c4f2: descend_with_capturing_flipper(m); return;
    case 0x80c52c: advance_captured_player(m); return;
    case 0x80c7ee: advance_web_arrival(m); return;
    case 0x80c960: advance_gameplay_frame(m); return;
    case 0x80da10: update_game_frame_effects(m,devices); return;
    case 0x80476a: update_option_selector(m); return;
    case 0x8048ca:
        if (!((m.read_long(pad1) | m.read_long(pad2)) & 0x00300000))
            m.write_long(routine,0x80476a);
        return;
    case 0x802f68: update_web_selection_input(m); return;
    case 0x802f3a: {
        constexpr GameAddress web = 0xcac8;
        m.write_word(web+30,uint16_t(m.read_word(web+30)+2));
        m.write_word(web+32,uint16_t(m.read_word(web+32)+1));
        m.write_word(web+12,uint16_t(m.read_word(web+12)-1));
        const auto roll = uint8_t(m.read_byte(web+29)+1);
        m.write_byte(web+29,roll);
        if (!roll) m.write_long(routine,0x802f68);
        return;
    }
    case 0x8030f6: scroll_web_selection(m,false); return;
    case 0x803176: scroll_web_selection(m,true); return;
    case 0x8031ea: {
        constexpr GameAddress web = 0xcac8;
        const auto velocity = uint32_t(m.read_word(web+26)) << 16;
        m.write_long(web+12,m.read_long(web+12)+velocity);
        const auto count = uint16_t(m.read_word(web+24)-1);
        m.write_word(web+24,count);
        if (!count) m.write_long(routine,0x802f68);
        return;
    }
    case 0x806016: {
        const auto count = uint16_t(m.read_word(0xe3c8)-1);
        m.write_word(0xe3c8,count);
        if (count & 0x8000) {
            m.write_word(0xe8b2,1);
            m.write_word(0xe368,1);
        }
        return;
    }
    case 0x806034: advance_meltovision_counter(m,{}); return;
    case pause_press:
        if (!((m.read_long(pad1) | m.read_long(pad2)) & pause_key)) {
            m.write_long(routine,pause_menu);
            m.write_word(0xea38,1);
            m.write_word(tune_on,0);
            m.write_word(fx_on,0);
            if (m.read_word(0xea48)) stop_warp_audio(m,false,{});
            set_effects_enabled(m,false,{});
        }
        return;
    case button_release:
        if (!((m.read_long(pad1) | m.read_long(pad2)) & 0x22000000))
            m.write_long(routine,pause_menu);
        return;
    case pause_menu: run_pause_menu(m,devices); return;
    case pause_exit: {
        const auto angle = m.read_word(0xe388) & 0xfe;
        if (angle) m.write_word(0xe388,uint16_t(angle + (angle < 128 ? -2 : 2)));
        else if (!(active_buttons(m) & pause_key)) {
            m.write_long(routine,m.read_long(saved_routine));
            m.write_long(saved_routine,0);
            m.write_word(paused,0);
        }
        return;
    }
    default: throw std::runtime_error("Unreconstructed frame callback " + std::to_string(target));
    }
}

void prepare_video_tick(GameMemory& m, FrameDevices& devices) {
    prepare_frame_display(m,{});
    update_warp_flash(m,devices);
    if (advance_frame_music_gate(m,{}).requested) {
        advance_module_tracker(m);
        publish_tracker_voices(m);
    }
}
void advance_scene_timers(GameMemory& m,FrameDevices& devices){
    if (!m.read_word(paused)) {
        m.write_word(0xe37e,uint16_t(m.read_word(0xe37e)+1));
        dispatch(m,devices,m.read_long(0xe32a));
    }
    if (!m.read_word(0xe382)) {
        dispatch(m,devices,m.read_long(routine));
        m.write_word(0xeaa8,0);
    }
}
void finish_video_tick(GameMemory& m,FrameDevices& devices){
    check_pause(m,devices);
    update_tune_request(m,devices);
    if (!(m.read_byte(0x80b0) & 1))
        m.write_word(address::beasties,uint16_t((m.read_word(0xe37e)&1)-8-m.read_word(0xea90)));
}
}

void leave_pause(GameMemory& m) {
    if (!m.read_word(paused)) return;
    set_volume(m,m.read_byte(volume));
    set_effects_enabled(m,true,{});
    m.write_word(0xe388,m.read_word(0xe388)&~0xfeu);
    m.write_long(routine,m.read_long(saved_routine));
    m.write_long(saved_routine,0);
    m.write_word(paused,0);
}

void play_module(GameMemory& m, FrameDevices& devices, uint16_t index) {
    stop_module_voices(m);
    const auto offset = std::bit_cast<int16_t>(uint16_t(index << 2));
    initialize_module_tracker(m,m.read_long(0x8d6800 + offset));
    m.write_long(0x5eb0,2);
    const auto result = change_music_volume(m,m.read_byte(volume),0,true,{});
    m.write_long(0xea00,result.volume);
    hold_music_volume(m,{});
    m.write_long(0xf1b35c,0);
    m.write_byte(0x40a0,m.read_byte(0x40a0) | 8);
    devices.write_interrupt_register(0xf000e0,m.read_byte(0x40a0));
    m.write_byte(0x5ec7,0xff);
    m.write_word(0x5eb4,1);
}

void resume_selected_tune(GameMemory& m,FrameDevices& devices) {
    set_volume(m,m.read_byte(volume));
    m.write_word(0xea42,10);m.write_word(stopped,0);
    const auto index=uint16_t(m.read_word(last_tune)-1);
    m.write_word(tune,0);m.write_word(0xea58,1);
    play_module(m,devices,index);
}
void run_frame_interrupt(GameMemory& m, FrameDevices& devices,uint16_t pending,bool game_due) {
    if(pending&1)prepare_video_tick(m,devices);
    if(game_due){
        if(m.motion)m.motion->begin_commands();
        advance_scene_timers(m,devices);
        if(m.motion)m.motion->end_commands();
    }
    if(pending&1)finish_video_tick(m,devices);
    if(!pending && game_due)return;
    if (pending & 8) poll_controller_timer(m,devices);
    const auto ack = uint16_t((pending<<8) | m.read_byte(0x40a0));
    devices.write_interrupt_register(0xf000e0,ack);
    devices.write_interrupt_register(0xf000e2,ack);
}

void run_frame_interrupt(GameMemory& m,FrameDevices& devices,uint16_t pending){
    run_frame_interrupt(m,devices,pending,(pending&1)!=0);
}
} // namespace tempest2000
