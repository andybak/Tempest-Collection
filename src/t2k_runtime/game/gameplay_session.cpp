#include "gameplay_session.h"
#include "game_effects.h"
#include "hud_drawing.h"
#include "level_setup.h"
#include "world_drawing.h"

namespace tempest2000 {
namespace {
constexpr GameAddress idle=0x80e5aa,sync=0xe366,screen_ready=0xe368,routine=0xe326;
void finish_life(GameMemory& m) {
    m.write_word(0xea44,0);m.write_long(routine,idle);m.write_word(0x849c,0);
}
bool change_level(GameMemory& m) {
    m.write_long(routine,idle);
    if (m.read_word(0xe852)) {
        if (int16_t(m.read_word(0x83ee))>=99) {
            m.write_word(0xea44,0);m.write_word(0xe9b4,0);m.write_word(0x849c,1);m.write_word(0xea20,1);
            return false;
        }
        if (m.read_word(0xe8c4)&0x8000)return true;
    }
    return false;
}
void advance_to_next_web(GameMemory& m) {
    select_web_and_wave(m);
    if (m.read_word(0xdff2)) {
        m.write_word(0xdff2,0xffff);
        const auto score=m.read_long(0xc980);
        unsigned carry=0;
        for (int i=7;i>=0;--i) {
            auto digit=m.read_byte(0xc978+i)+m.read_byte(score+i)+carry;
            carry=digit>=10;
            m.write_byte(score+i,uint8_t(digit-10*carry));
        }
    }
    m.write_long(routine,0x80d518);m.write_word(sync,1);
    m.write_word(0xea44,m.read_word(0xe9b4));m.write_word(0xdb76,1);
    for (auto a:{0xe332,0xe336,0xe33e,0xe342}) m.write_long(a,0);
    m.write_word(0xeaa2,0);set_message(m,0x814646,0,0x8000,{});m.write_word(0xe882,250);
}
}
void enter_gameplay_loop(GameMemory& m) {
    m.write_word(sync,1);m.write_word(screen_ready,1);m.write_word(0xea44,m.read_word(0xe9b4));
}
namespace {
GameRoute next_game_route(GameMemory& m) {
    m.write_word(0xea44,0);
    if (m.read_word(0xea20)) return GameRoute::BeastlyUnlocked;
    if (m.read_word(0xe9b6) || m.read_word(0xe9b0)) return GameRoute::TitleReset;
    if (m.read_word(0xe99e)) return GameRoute::DuelResult;
    if (m.read_word(0xeaa6)) return GameRoute::GameOver;
    return GameRoute::Playing;
}
GameRoute begin_player_life(GameMemory& m,bool reset_camera=true) {
    if(reset_camera)for(auto a:{0xe332,0xe336,0xe33a})m.write_long(a,0);
    m.write_word(0xe9b4,1);
    m.write_word(0xeaa6,0);
    if(m.read_long(0x849e)!=0x808d38)throw std::runtime_error("Unknown cartridge life entry");
    if(!start_game_life(m))return next_game_route(m);
    enter_gameplay_loop(m);
    return GameRoute::Playing;
}
}
GameRoute resume_after_campaign(GameMemory& m) {return begin_player_life(m);}
GameRoute start_duel_rematch(GameMemory& m) {return begin_player_life(m,false);}
GameRoute start_selected_game(GameMemory& m) {
    m.write_long(0xc980,0xc970);
    m.write_long(0xc970,0);m.write_long(0xc974,0);
    m.write_word(0x7d3c,3);m.write_word(0xea54,3);m.write_word(0xe8c4,2);
    for(auto a:{0xe9d0,0xe9d2,0xe9d4})m.write_word(a,0);
    return begin_player_life(m);
}
GameRoute continue_after_life(GameMemory& m) {
    const auto route=next_game_route(m);
    return route==GameRoute::Playing?begin_player_life(m):route;
}
WebChoice begin_web_choice(GameMemory& m,uint16_t x_fraction,uint16_t y_fraction) {
    WebChoice choice{m.read_word(0xe8cc),WebChoicePhase::Selecting,{}};
    m.write_word(0x7d3c,0xffff);m.write_word(0xe8cc,0);
    prepare_web_selection(m,x_fraction,y_fraction);
    enter_gameplay_loop(m);
    return choice;
}
WebChoice begin_web_choice_after_menu(GameMemory& m) {
    m.write_word(0xe9b6,0);
    // FFade leaves its fixed-point Y centre in D0. The level selector
    // exchanges D0's halves when constructing the first display layer.
    const auto fade_center_y=0x780000u+m.read_long(0xea9a);
    return begin_web_choice(m,uint16_t(fade_center_y>>16),0);
}
void advance_web_choice(GameMemory& m,CartridgeEeprom& saves,WebChoice& choice) {
    if(choice.phase==WebChoicePhase::Selecting) {
        if(advance_gameplay_loop(m,saves)==GameplayFrame::LifeEnded) {
            choice.fade=begin_meltovision(m);
            choice.phase=WebChoicePhase::Fading;
        }
    } else if(choice.phase==WebChoicePhase::Fading) {
        resume_meltovision(m,saves,choice.fade);
        if(!choice.fade.finished)return;
        m.write_word(0x7d3c,3);m.write_word(0xea54,3);
        m.write_word(0xe8cc,choice.saved_solid_web);
        if(m.read_word(0xe9b0))choice.phase=WebChoicePhase::Reset;
        else {
            start_selected_game(m);
            choice.phase=WebChoicePhase::Playing;
        }
    }
}

namespace {
GameplayFrame publish_gameplay_frame(GameMemory& m,CartridgeEeprom& save) {
        if (m.read_word(0xe854)) draw_pause_overlay(m);
        if (m.read_word(0xea58)) {save_cartridge_settings(m,save);m.write_word(0xea58,0);}
        m.write_word(screen_ready,1);
        if (!m.read_word(0x849c)) return GameplayFrame::Published;

    finish_life(m);return GameplayFrame::LifeEnded;
}
}
GameplayFrame resume_game_after_bonus(GameMemory& m,CartridgeEeprom& saves,uint32_t saved_camera_depth) {
    m.write_word(0xea64,0);m.write_word(0xea32,1);m.write_long(0xea34,500);
    m.write_long(0xe33a,saved_camera_depth);advance_to_next_web(m);
    m.write_long(0xe362,0);
    return publish_gameplay_frame(m,saves);
}
GameplayFrame advance_gameplay_loop(GameMemory& m,CartridgeEeprom& save) {
    if (m.read_word(sync)) return GameplayFrame::WaitingForDisplay;
    m.write_word(sync,1);
    m.write_long(0xf03ff8,m.read_long(0x7fb0));
    switch(m.read_long(0xe374)) {
    case 0x80f05e:draw_world(m);break;
    case 0x802e26:draw_web_selection(m,true);break;
    default:throw std::runtime_error("Unreconstructed foreground draw callback");
    }
    if (!m.read_word(0xe9b0)) {
        if (const auto next=m.read_long(0xe362)) {
            if (m.read_word(0xe9b6)) {
                m.write_long(0xe362,0);m.write_word(0xe9b0,1);
                finish_life(m);return GameplayFrame::LifeEnded;
            }
            if (next!=0x8093d0) throw std::runtime_error("Unreconstructed foreground scene callback");
            if(change_level(m))return GameplayFrame::BonusRequested;
            if(!m.read_word(0xea20))advance_to_next_web(m);
            m.write_long(0xe362,0);
        }
        return publish_gameplay_frame(m,save);
    }
    finish_life(m);return GameplayFrame::LifeEnded;
}
}
