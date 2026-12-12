#include "game_mode_menu.h"
#include "level_setup.h"
#include "object_lists.h"
#include "sound_effects.h"
#include "startup_tables.h"
#include <algorithm>

namespace tempest2000 {
namespace {
constexpr GameAddress selection=0x7fd2, table=0x83e6, flags=0x80b0;
constexpr GameAddress game_types=0x8141cc, settings=0x7e02, display=0x7fde;
constexpr GameAddress controls=0x814590, rotary=0x8026, duel=0x814356;
constexpr GameAddress team=0x81436e, key_offer=0x814386, keys=0x83c6, rounds=0x81439a;

void choose(GameMemory& m,GameModeMenu& menu) {
    m.write_long(0xe326,0x80476a);m.write_long(0xea6e,0);
    m.write_word(0xe9b8,500);
    menu.phase=MenuPhase::Choosing;
    menu.input=begin_attract(m);
}
void open_choice(GameMemory& m,GameModeMenu& menu,GameAddress which,uint16_t initial,uint16_t last) {
    m.write_long(table,which);m.write_word(selection,initial);m.write_word(0xe850,last);
    choose(m,menu);
}
void choose_game(GameMemory& m,GameModeMenu& menu) {
    if(m.read_word(0xe9b0)) {menu.phase=MenuPhase::Finished;return;}
    m.write_word(0xe852,0);m.write_word(0xe8d4,0);m.write_word(0xe8d2,15);
    open_choice(m,menu,game_types,2,3);
}
void player_configuration(GameMemory& m,unsigned players,unsigned entities) {
    m.write_word(0xe384,players);m.write_word(0xe38e,entities);
    m.write_word(0xe394,entities==1?28:60);m.write_word(0xe396,entities==1?7:15);
}
void fade(GameMemory& m,GameModeMenu& menu,MenuPhase next) {
    menu.fade=begin_meltovision(m);menu.phase=next;
}
void display_strings(GameMemory& m) {
    const auto options=m.read_byte(flags);
    m.write_long(display+8,options&1?0x81453e:0x814534);
    m.write_long(display+12,options&2?0x814557:0x81454b);
}
void rotary_strings(GameMemory& m,StartupDevices& bus) {
    const auto options=m.read_byte(flags);
    m.write_long(rotary+8,options&8?0x8145d4:0x8145ca);
    m.write_long(rotary+12,options&16?0x8145e8:0x8145de);
    configure_input_timer(m,bus);
}
void rebind_fire_button(GameMemory& m,unsigned action) {
    unsigned button=0;
    while(button<3 && !(m.read_long(0x8146d0+4*button)&m.read_long(0xe8c6)))++button;
    if(button==3)return;
    unsigned old=0;
    while(old<3 && m.read_word(0x80aa+2*old)!=button)++old;
    if(old==3)throw std::runtime_error("Invalid cartridge button assignment");
    if(old==action)return;
    m.write_word(0x80aa+2*old,m.read_word(0x80aa+2*action));
    m.write_word(0x80aa+2*action,button);
    apply_fire_buttons(m);
}
void begin_display_setup(GameMemory& m,GameModeMenu& menu) {
    display_strings(m);m.write_word(0xea16,1);
    m.write_word(0xdff8,26);m.write_long(0xdff4,4);m.write_long(0xdb6a,0x60000);
    for(auto a:{0xe332,0xe336,0xe33a,0xe33e,0xe342,0xe346})m.write_long(a,0);
    menu.saved_web=m.read_word(0xaa2a);m.write_word(0xaa2a,14);
    initialize_objects(m,{});set_up_web(m);refresh_level_selection(m);
    m.write_long(0xe32a,0x80da10);m.write_long(0xcac8+12,110u<<16);m.write_word(0xcac8+34,1);
    m.write_long(0xe400,0x804534);
    open_choice(m,menu,display,0,2);
}
void finish_mode(GameMemory& m,GameModeMenu& menu,bool duel_path) {
    if(duel_path) {m.write_word(selection,0);player_configuration(m,1,1);}
    apply_selected_mode(m,duel_path);
    menu.phase=MenuPhase::Finished;
}
void accept_choice(GameMemory& m,StartupDevices& bus,CartridgeEeprom& saves,GameModeMenu& menu) {
    m.write_word(0xea0c,27);m.write_word(0xea0e,101);play_selected_effect(m,{});
    const auto selected=m.read_word(selection);
    const bool reset=m.read_word(0xe9b0)!=0;
    switch(m.read_long(table)) {
    case game_types:
        if(reset) {fade(m,menu,MenuPhase::DuelFade);return;}
        if(m.read_word(0xe9b2)) {open_choice(m,menu,settings,0,1);return;}
        if(selected==3) {open_choice(m,menu,duel,0,2);return;}
        player_configuration(m,1,1);
        menu.saved_mode=selected;
        if(selected==2) {
            m.write_word(0x8476,0xffff);
            if(!(m.read_word(0x8478)&0x8000)) {open_choice(m,menu,key_offer,1,1);return;}
        } else if(selected) {open_choice(m,menu,team,0,2);return;}
        fade(m,menu,MenuPhase::GameFade);return;
    case duel:
        if(!reset && selected==2) {choose_game(m,menu);return;}
        if(!reset) {
            m.write_word(0xe9a4,selected);m.write_word(0xe99e,1);m.write_word(0xea18,0);
            if(!selected) {open_choice(m,menu,rounds,0,2);return;}
        }
        fade(m,menu,MenuPhase::DuelFade);return;
    case rounds:
        m.write_word(0xea18,selected*2);m.write_word(0xea1a,0);m.write_word(0xea1c,0);
        fade(m,menu,MenuPhase::DuelFade);return;
    case team:
        if(selected==2) {player_configuration(m,2,2);m.write_word(0xea52,0);}
        else if(selected)player_configuration(m,1,2);
        m.write_word(selection,menu.saved_mode);fade(m,menu,MenuPhase::GameFade);return;
    case key_offer:
        if(!selected) {open_choice(m,menu,keys,0,m.read_word(0x8478));return;}
        m.write_word(selection,menu.saved_mode);fade(m,menu,MenuPhase::GameFade);return;
    case keys:
        m.write_word(0x8476,selected);
        m.write_word(0xe9ee,std::min(99,1+int(m.read_byte(0x809b+4*selected))));
        m.write_word(selection,menu.saved_mode);fade(m,menu,MenuPhase::GameFade);return;
    case settings:
        if(reset) {fade(m,menu,MenuPhase::DuelFade);return;}
        save_cartridge_settings(m,saves);
        if(!selected) {fade(m,menu,MenuPhase::DisplayEnter);return;}
        if(selected==1) {apply_fire_buttons(m);open_choice(m,menu,controls,0,3);return;}
        if(selected==2) {
            rotary_strings(m,bus);m.write_word(0xe414,0xffff);open_choice(m,menu,rotary,0,2);return;
        }
        choose_game(m,menu);return;
    case display:
        m.write_word(0xea16,0);
        if(reset || selected>1) {save_cartridge_settings(m,saves);fade(m,menu,MenuPhase::DisplayExit);return;}
        m.write_byte(flags,m.read_byte(flags)^(1u<<selected));display_strings(m);choose(m,menu);return;
    case controls:
        if(reset || selected==3) {
            save_cartridge_settings(m,saves);
            if(reset)fade(m,menu,MenuPhase::DuelFade);else choose_game(m,menu);
        } else {rebind_fire_button(m,selected);choose(m,menu);}
        return;
    case rotary:
        if(reset) {fade(m,menu,MenuPhase::RotaryReset);return;}
        if(selected==2) {save_cartridge_settings(m,saves);menu=begin_game_mode_menu(m);return;}
        m.write_byte(flags,m.read_byte(flags)^(selected==1?16:8));rotary_strings(m,bus);choose(m,menu);return;
    default:throw std::runtime_error("Unknown original game selection table");
    }
}
}
void apply_selected_mode(GameMemory& m,bool duel) {
    const auto mode=m.read_word(selection);
    m.write_word(0xe414,duel||mode?0xffff:0);m.write_word(0xe350,0);
    if(mode==2) {
        m.write_word(0xe852,0xffff);m.write_word(0xe8cc,1);
        m.write_word(0xe8d4,16);m.write_word(0xe8d2,31);
    }
}
GameModeMenu begin_game_mode_menu(GameMemory& m) {
    GameModeMenu menu;
    m.write_long(0xe326,0x80e5aa);m.write_long(0xe400,0x804900);
    for(auto a:{0xe3c8,0xe3cc,0xe3d0,0xe844,0xe848})m.write_long(a,0);
    choose_game(m,menu);
    return menu;
}
void advance_game_mode_menu(GameMemory& m,StartupDevices& bus,CartridgeEeprom& saves,GameModeMenu& menu) {
    if(menu.phase==MenuPhase::Choosing) {
        menu.input=advance_attract(m,saves,menu.input);
        if(menu.input==TitleAttractPhase::Finished)accept_choice(m,bus,saves,menu);
        return;
    }
    if(menu.phase==MenuPhase::Finished)return;
    resume_meltovision(m,saves,menu.fade);
    if(!menu.fade.finished)return;
    switch(menu.phase) {
    case MenuPhase::DisplayEnter:begin_display_setup(m,menu);break;
    case MenuPhase::DisplayExit:m.write_word(0xaa2a,menu.saved_web);menu=begin_game_mode_menu(m);break;
    case MenuPhase::RotaryReset:finish_mode(m,menu,true);menu=begin_game_mode_menu(m);break;
    case MenuPhase::GameFade:finish_mode(m,menu,false);break;
    case MenuPhase::DuelFade:finish_mode(m,menu,true);break;
    default:break;
    }
}
}
