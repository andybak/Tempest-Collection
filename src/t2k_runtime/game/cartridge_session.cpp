#include "cartridge_session.h"
#include "sound_effects.h"
#include "end_game.h"
#include "level_setup.h"
#include "random_table.h"
#include "gpu_framebuffer.h"
#include "object_lists.h"
#include <bit>

namespace tempest2000 {
namespace {
void enter_menu(GameMemory& m,CartridgeSession& session) {
    set_effects_enabled(m,false,{});
    set_effects_enabled(m,true,{});
    session.menu=begin_game_mode_menu(m);
    session.scene=CartridgeScene::Menu;
}
void enter_attract_game(GameMemory& m,CartridgeSession& session) {
    m.write_word(0xe9b0,0);
    reset_level_selection(m);
    m.write_word(0xe9b6,1);m.write_word(0xea0a,1);
    m.write_word(0x7d3c,3);m.write_word(0xea54,3);
    m.write_word(0x7fd2,2);apply_selected_mode(m,false);
    const auto level=uint16_t(7+(random_byte(m,0).value&15));
    m.write_word(0x83ee,level);m.write_word(0xaa2a,level);
    for(unsigned offset=0;offset<384*280*2;offset+=4)m.write_long(0x50000+offset,0);
    m.write_word(0xe384,1);m.write_word(0xe394,28);m.write_word(0xe396,7);m.write_word(0xe38e,1);
    m.write_word(0xe854,0);m.write_long(0xe37a,0);m.write_word(0xe8b0,0);
    m.write_long(0xe32a,0x80da10);
    set_up_web(m);refresh_level_selection(m);
    start_selected_game(m);session.scene=CartridgeScene::Playing;
}
void show_final_scores(GameMemory& m,CartridgeSession& s,uint16_t fraction) {
    s.saved_web=prepare_high_score_screen(m,fraction);
    s.scores_after_game=true;s.input=begin_attract(m);s.scene=CartridgeScene::HighScores;
}
void poll_letter_release(GameMemory& m,CartridgeSession& s) {
    if((m.read_long(0x8488)|m.read_long(0x848c))&0x22002000)return;
    start_letter_selector(m);s.scene=CartridgeScene::Letters;
}
void ask_for_letters(GameMemory& m,CartridgeSession& s,ScorePrompt prompt) {
    s.prompt=prompt;request_score_letters(m,prompt);
    s.scene=CartridgeScene::LetterRelease;poll_letter_release(m,s);
}
void update_level_key(GameMemory& m) {
    const auto level=m.read_word(0xe9ee);
    if(int16_t(level)<=16)return;
    const int last=int16_t(m.read_word(0x8478));
    GameAddress slot=0x8098;
    bool matched=false;
    for(int i=0;i<=last+1;++i,slot+=4) {
        matched=m.read_byte(slot)==m.read_byte(0xe8d6) && m.read_byte(slot+1)==m.read_byte(0xe8d7)
            && m.read_byte(slot+2)==m.read_byte(0xe8d8);
        if(matched || i>last)break;
    }
    if(matched && m.read_byte(slot+3)>=level)return;
    if(!matched && last==3) {
        unsigned lowest=100;
        for(unsigned i=0;i<4;++i) {
            const auto candidate=0x8098+4*i;
            if(m.read_byte(candidate+3)<=lowest){lowest=m.read_byte(candidate+3);slot=candidate;}
        }
        if(lowest==100 || lowest>=level)return;
    }
    for(unsigned j=0;j<3;++j)m.write_byte(slot+j,m.read_byte(0xe8d6+j));
    m.write_byte(slot+3,uint8_t((level-1)&0xfe));refresh_key_table(m);
}
void finish_score_display(GameMemory& m,CartridgeEeprom& saves,CartridgeSession& s) {
    save_cartridge_settings(m,saves);refresh_score_tables(m);
    if(m.read_word(0xe9b0)){save_cartridge_settings(m,saves);reset_cartridge_session(m,s);}
    else show_final_scores(m,s,0);
}
void finish_initials(GameMemory& m,CartridgeEeprom& saves,CartridgeSession& s) {
    if(s.score_rank<10) {
        if(m.read_word(0xe9b0)){save_cartridge_settings(m,saves);reset_cartridge_session(m,s);return;}
        const auto row=0x803e + 8*s.score_rank;
        for(unsigned j=0;j<3;++j)m.write_byte(row+4+j,m.read_byte(0xe8d6+j));
        m.write_byte(row+7,uint8_t(m.read_word(0xe9f0)));
        if(!s.score_rank){ask_for_letters(m,s,ScorePrompt::Brag);return;}
    }
    finish_score_display(m,saves,s);
}
void record_final_score(GameMemory& m,CartridgeEeprom& saves,CartridgeSession& s) {
    m.write_word(0xdb76,0);
    if(!m.read_word(0xe852)){show_final_scores(m,s,0);return;}
    const auto score=final_score_value(m);
    unsigned rank=0;
    while(rank<10 && std::bit_cast<int32_t>(score-m.read_long(0x803e + 8*rank))<0)++rank;
    s.score_rank=rank;
    if(rank<10) {
        for(unsigned i=9;i>rank;--i) {
            const auto dest=0x803e + 8*i;
            m.write_long(dest,m.read_long(dest-8));m.write_long(dest+4,m.read_long(dest-4));
        }
        m.write_long(0x803e + 8*rank,score);
    } else if(int16_t(m.read_word(0xe9ee))<=15) {show_final_scores(m,s,uint16_t(score>>16));return;}
    const auto key=m.read_word(0x8476);
    if(!(key&0x8000)) {
        const auto source=0x8098+uint16_t(key<<2);
        for(unsigned j=0;j<3;++j)m.write_byte(0xe8d6+j,m.read_byte(source+j));
        m.write_byte(0xe8d9,0);m.write_byte(source+3,uint8_t((m.read_word(0xe9ee)-1)&0xfe));
        refresh_key_table(m);finish_initials(m,saves,s);return;
    }
    if(rank==10 && m.read_word(0x8478)==3) {
        const auto minimum=(m.read_word(0xe9ee)-1)&0xfffe;
        bool eligible=false;
        for(unsigned i=0;i<4;++i)eligible|=m.read_byte(0x809b+4*i)<minimum;
        if(!eligible){finish_score_display(m,saves,s);return;}
    }
    ask_for_letters(m,s,rank==10?ScorePrompt::Key:ScorePrompt::Initials);
}
void poll_erase_release(GameMemory& m,CartridgeSession& s) {
        if(m.read_long(0x8488)&0x10001)return;
        m.write_word(0xe9b0,0);m.write_long(0xe400,0x804900);
        for(auto position:{0xe3c8,0xe3cc,0xe3d0,0xe844,0xe848})m.write_long(position,0);
        m.write_long(0x83e6,0x8143b2);m.write_word(0x7fd2,0);m.write_word(0xe850,1);
        m.write_long(0xe326,0x80476a);m.write_long(0xea6e,0);m.write_word(0xe9b8,500);
        s.input=begin_attract(m);s.scene=CartridgeScene::EraseConfirmation;
}
void poll_reset(GameMemory& m,CartridgeSession& session) {
    switch(resume_title_reset(m)) {
    case TitleResetRoute::WaitForRelease:return;
    case TitleResetRoute::ConfirmErase:m.write_long(0xe326,0x80e5aa);session.scene=CartridgeScene::EraseRelease;poll_erase_release(m,session);return;
    case TitleResetRoute::Options:enter_menu(m,session);return;
    case TitleResetRoute::VersionScreen:
        prepare_version_screen(m,0);
        session.input=begin_attract(m);
        session.scene=CartridgeScene::Version;
        return;
    }
}
uint16_t fade_center_fraction(GameMemory& m) {
    return uint16_t((0x780000u+m.read_long(0xea9a))>>16);
}
}
void reset_cartridge_session(GameMemory& m,CartridgeSession& session) {
    session={};
    begin_title_reset(m);
    poll_reset(m,session);
}
void boot_cartridge_session(GameMemory& m,StartupDevices& bus,CartridgeEeprom& saves,CartridgeSession& session) {
    initialize_cartridge_hardware(m,bus);
    initialize_cartridge_assets(m,bus,saves);
    reset_cartridge_session(m,session);
}
void advance_cartridge_session(GameMemory& m,StartupDevices& bus,FrameDevices& frame_devices,CartridgeEeprom& saves,CartridgeSession& s) {
    GameRoute route=GameRoute::Playing;
    switch(s.scene) {
    case CartridgeScene::Reset:poll_reset(m,s);return;
    case CartridgeScene::EraseRelease:
        poll_erase_release(m,s);return;
    case CartridgeScene::EraseConfirmation:
        s.input=advance_attract(m,saves,s.input);
        if(s.input!=TitleAttractPhase::Finished)return;
        m.write_word(0xea0c,27);m.write_word(0xea0e,101);play_selected_effect(m,{});
        if(m.read_word(0x7fd2)){
            for(unsigned i=0;i<58;++i)m.write_word(0x803e + 2*i,m.read_word(0x819ff0+2*i));
            apply_region_settings(m);save_cartridge_settings(m,saves);refresh_score_tables(m);
            apply_fire_buttons(m);configure_input_timer(m,bus);resume_selected_tune(m,frame_devices);
        }
        reset_cartridge_session(m,s);return;
    case CartridgeScene::Version:
    case CartridgeScene::Credits:
    case CartridgeScene::HighScores:
        s.input=advance_attract(m,saves,s.input);
        if(s.input!=TitleAttractPhase::Finished)return;
        if(s.scene==CartridgeScene::HighScores)leave_high_score_screen(m,s.saved_web);
        s.fade=begin_meltovision(m);
        s.scene=s.scene==CartridgeScene::Version?CartridgeScene::VersionFade:
                s.scene==CartridgeScene::Credits?CartridgeScene::CreditsFade:CartridgeScene::HighScoreFade;
        return;
    case CartridgeScene::VersionFade:
    case CartridgeScene::CreditsFade:
    case CartridgeScene::HighScoreFade:
        resume_meltovision(m,saves,s.fade);
        if(!s.fade.finished)return;
        if(s.scene==CartridgeScene::VersionFade) {
            switch(leave_version_screen(m)) {
            case VersionExit::Options:enter_menu(m,s);return;
            case VersionExit::Reset:reset_cartridge_session(m,s);return;
            case VersionExit::HighScores:
                s.saved_web=prepare_high_score_screen(m,fade_center_fraction(m));
                s.input=begin_attract(m);s.scene=CartridgeScene::HighScores;return;
            }
        }
        if(s.scores_after_game) {
            save_cartridge_settings(m,saves);reset_cartridge_session(m,s);return;
        }
        if(m.read_word(0xe9b0)&0x8000) {
            m.write_word(0xe9b0,0);
            if(s.scene==CartridgeScene::CreditsFade)enter_attract_game(m,s);
            else {
                prepare_credits_screen(m,fade_center_fraction(m));
                s.input=begin_attract(m);s.scene=CartridgeScene::Credits;
            }
        }
        else if(m.read_word(0xe9b0))reset_cartridge_session(m,s);
        else enter_menu(m,s);
        return;
    case CartridgeScene::ResetFade:
        resume_meltovision(m,saves,s.fade);
        if(s.fade.finished)reset_cartridge_session(m,s);
        return;
    case CartridgeScene::Menu:
        advance_game_mode_menu(m,bus,saves,s.menu);
        if(s.menu.phase!=MenuPhase::Finished)return;
        m.write_word(0xe9b6,0);
        if(m.read_word(0xe9b0)&0x8000)enter_attract_game(m,s);
        else if(m.read_word(0xe9b0))reset_cartridge_session(m,s);
        else {s.choice=begin_web_choice_after_menu(m);s.scene=CartridgeScene::LevelChoice;}
        return;
    case CartridgeScene::LevelChoice:
        advance_web_choice(m,saves,s.choice);
        if(s.choice.phase==WebChoicePhase::Reset)reset_cartridge_session(m,s);
        else if(s.choice.phase==WebChoicePhase::Playing)s.scene=CartridgeScene::Playing;
        return;
    case CartridgeScene::GameOver: {
        if(!advance_game_over(m,saves))return;
        if(m.read_word(0xe9b0)==1){reset_cartridge_session(m,s);return;}
        record_final_score(m,saves,s);
        return;
    }
    case CartridgeScene::LetterRelease:poll_letter_release(m,s);return;
    case CartridgeScene::Letters:
        if(draw_letter_selector(m,saves)){s.fade=begin_meltovision(m);s.scene=CartridgeScene::LetterFade;}
        return;
    case CartridgeScene::LetterFade:
        resume_meltovision(m,saves,s.fade);
        if(!s.fade.finished)return;
        if(s.prompt==ScorePrompt::Brag) {
            for(unsigned j=0;j<10;++j)m.write_byte(0x808e + j,m.read_byte(0xe8d6+j));
            finish_score_display(m,saves,s);
        } else {update_level_key(m);finish_initials(m,saves,s);}
        return;
    case CartridgeScene::BeastlyUnlocked:
        s.input=advance_attract(m,saves,s.input);
        if(s.input==TitleAttractPhase::Finished){s.fade=begin_meltovision(m);s.scene=CartridgeScene::BeastlyFade;}
        return;
    case CartridgeScene::BeastlyFade:
        resume_meltovision(m,saves,s.fade);
        if(!s.fade.finished)return;
        m.write_word(0xea20,0);s.scene=CartridgeScene::Playing;route=resume_after_campaign(m);break;
    case CartridgeScene::DuelIntroFade:
        resume_meltovision(m,saves,s.fade);
        if(!s.fade.finished)return;
        for(auto screen:{0x100000u,0x134800u,0x50000u})
            for(unsigned i=0;i<384*280*2;i+=4)m.write_long(screen+i,0);
        if(m.read_word(0xe9a4) || int16_t(m.read_word(0xea18))<0){reset_cartridge_session(m,s);return;}
        prepare_duel_result(m);s.input=begin_attract(m);s.scene=CartridgeScene::DuelResult;return;
    case CartridgeScene::DuelResult:
        s.input=advance_attract(m,saves,s.input);
        if(s.input!=TitleAttractPhase::Finished)return;
        if(int16_t(m.read_word(0xe9b0))>0){reset_cartridge_session(m,s);return;}
        m.write_word(0xe9b0,0);s.fade=begin_meltovision(m);s.scene=CartridgeScene::DuelResultFade;return;
    case CartridgeScene::DuelResultFade:
        resume_meltovision(m,saves,s.fade);
        if(!s.fade.finished)return;
        if(int16_t(m.read_word(0xe9b0))>0){reset_cartridge_session(m,s);return;}
        m.write_word(0xe9b0,0);
        if(int16_t(m.read_word(0xea18))<0){reset_cartridge_session(m,s);return;}
        initialize_objects(m,{});m.write_word(0x83ee,(m.read_word(0x83ee)+1)&15);
        m.write_word(0xaa2a,m.read_word(0x83ee));m.write_long(0xe32a,0x80da10);
        s.scene=CartridgeScene::Playing;route=start_duel_rematch(m);break;
    case CartridgeScene::Bonus:
        advance_bonus_course(m,saves,s.bonus);
        if(s.bonus.phase!=BonusPhase::Finished)return;
        s.scene=CartridgeScene::Playing;
        if(resume_game_after_bonus(m,saves,s.bonus.saved_camera_depth)!=GameplayFrame::LifeEnded)return;
        route=continue_after_life(m);break;
    case CartridgeScene::Playing: {
        const auto frame=advance_gameplay_loop(m,saves);
        if(frame==GameplayFrame::BonusRequested){s.bonus=start_bonus_course(m);s.scene=CartridgeScene::Bonus;return;}
        if(frame!=GameplayFrame::LifeEnded)return;
        route=continue_after_life(m);break;
    }
    default:throw std::runtime_error("Cartridge foreground scene is not reconstructed");
    }
        switch(route) {
        case GameRoute::Playing:return;
        case GameRoute::TitleReset:s.fade=begin_meltovision(m);s.scene=CartridgeScene::ResetFade;return;
        case GameRoute::BeastlyUnlocked:prepare_beastly_result(m);s.input=begin_attract(m);s.scene=CartridgeScene::BeastlyUnlocked;return;
        case GameRoute::GameOver:begin_game_over(m);s.scene=CartridgeScene::GameOver;return;
        case GameRoute::DuelResult:{
            const unsigned y=m.read_word(0xea8e)?8:0;
            m.write_word(0xea8e,0);
            copy_framebuffer_rectangle(m,0x50000,m.read_long(0xf03ff8),{0,0,384,32,0,uint16_t(y)},FramebufferCopy::transparent_screen);
            m.write_word(address::beasties+76,0xffff);
            s.fade=begin_meltovision_without_overlay(m);s.scene=CartridgeScene::DuelIntroFade;return;
        }
        }
}
}
