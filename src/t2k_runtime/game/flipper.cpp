#include "elapsed_motion.h"
#include "flipper.h"
#include "enemy_generation.h"
#include "collision.h"
#include "player_collision.h"
#include "game_effects.h"
#include "scoring.h"
#include "sound_effects.h"
#include "web_geometry.h"
#include "integer_operations.h"
#include <bit>
#include <stdexcept>

namespace tempest2000 {
namespace {
constexpr GameAddress speed=0x7f56,head_to_head=0xe99e;
ConditionCodes kill_flipper(GameMemory& memory,GameAddress object,ConditionCodes flags) {
    award_score(memory,0,flags);return begin_enemy_death(memory,object);
}
}
ConditionCodes hit_head_to_head_player(GameMemory& memory,GameAddress player,ConditionCodes incoming) {
    auto flags=moved_word(memory.read_word(0xe9ae),incoming.extend);if(!flags.negative) return flags;
    flags=moved_word(memory.read_word(player+48),flags.extend);if(!flags.zero) return flags;
    memory.write_word(player+48,0xffff);flags=play_large_explosion(memory,flags,player);
    const bool first=player==memory.read_long(0xcb08);
    const auto score=first?0xe9acu:0xe9aau,dirty=first?0xe9a8u:0xe9a6u;
    const auto increment=add_word(memory.read_word(score),1);memory.write_word(score,increment.value);
    memory.write_word(dirty,1);flags=compare_word(increment.value,4,increment.flags.extend);
    if(!flags.zero) return flags;
    GameAddress text=0x833c;
    if(first && memory.read_word(0xe9a4)) text=0x814667;
    else {
        memory.write_byte(text+7,first?'2':'1');
        const auto wins=first?0xea1cu:0xea1au;
        const auto won=add_word(memory.read_word(wins),1);memory.write_word(wins,won.value);flags=won.flags;
    }
    memory.write_word(0xe9ae,180);return set_message(memory,text,0,0x8000,flags);
}
ConditionCodes catch_player(GameMemory& memory,GameAddress enemy,GameAddress player,ConditionCodes incoming) {
    auto flags=compare_word(memory.read_word(0x8474),0xfffe,incoming.extend);if(flags.zero) return flags;
    release_managed_loops(memory);
    memory.write_word(0xea0c,25);memory.write_word(0xea0e,101);flags=play_selected_effect(memory,flags,enemy);
    memory.write_word(0xea26,memory.read_word(0xea2a));memory.write_word(0xea0e,101);
    flags=play_selected_effect(memory,flags,enemy);memory.write_word(0xea28,memory.read_word(0xea2a));
    if(memory.read_word(0xe384)==2 && memory.read_word(0x7d3c)) {
        memory.write_word(player+54,13);memory.write_word(player+52,0);memory.write_word(enemy+54,14);
        return moved_word(14,flags.extend);
    }
    flags=set_message(memory,0x814600,0,0x8000,flags);
    memory.write_long(0xdb62,enemy);memory.write_long(0xe326,0x80c4f2);memory.write_word(0xe352,1);
    return moved_word(1,flags.extend);
}
ConditionCodes turn_into_pulsar(GameMemory& memory,GameAddress object) {
    memory.write_word(object+34,1);memory.write_word(object+38,0);memory.write_word(object+54,11);
    return place_on_web(memory,object).flags;
}
ConditionCodes convert_to_flipper(GameMemory& memory,GameAddress object,ConditionCodes incoming) {
    memory.write_word(object+34,3);memory.write_long(object+36,0);memory.write_word(object+24,0);
    memory.write_word(object+26,memory.read_word(0x7f5c));memory.write_word(object+42,1);
    memory.write_word(object+44,0);memory.write_word(object+52,1);memory.write_word(object+54,2);
    return plan_flipper_turn(memory,object,incoming);
}
namespace {
ConditionCodes hit_or_catch(GameMemory& memory,GameAddress object,GameAddress player,ConditionCodes flags) {
    if(!memory.read_word(head_to_head)) return catch_player(memory,object,player,flags);
    flags=hit_head_to_head_player(memory,player,flags);return kill_flipper(memory,object,flags);
}
ConditionCodes start_flip(GameMemory& memory,GameAddress object,ConditionCodes flags) {
    memory.write_word(object+24,1);return plan_flipper_turn(memory,object,flags);
}
ConditionCodes ride_rail(GameMemory& memory,GameAddress object,uint16_t behavior) {
    const auto collision=collide(memory,object,behavior==5?CollisionEntry::probe_bullets:CollisionEntry::normal,0,{});
    auto flags=collision.flags;
    if(!flags.zero) {
        if(behavior!=5 || !memory.read_word(object+46)) return kill_flipper(memory,object,flags);
        const auto level=memory.read_word(object+46);
        memory.write_word(object+46,subtract_word(level,1).value);
        const auto shape=uint32_t(add_word(level,23).value&255);
        const auto header=0u-shape;
        const auto bullet=collision.bullet;
        memory.write_word(bullet+34,1);memory.write_long(bullet,header);memory.write_word(bullet+54,38);
        memory.write_long(memory.read_long(bullet+24),0);
        return moved_long(0,shape!=0);
    }
    if(behavior!=1) flags=fire_enemy_shot(memory,object,false,flags);
    const auto velocity=memory.read_long(speed);
    const bool away=behavior==1 && (memory.read_word(object+46)&0x8000);
    const auto moved=away?move_at_rate(memory,object,object+12,velocity):subtract_at_rate(memory,object,object+12,velocity);
    memory.write_long(object+12,moved.value);
    flags=compare_word(memory.read_word(object+12),away?190:30,moved.flags.extend);
    if(away?signed_less(flags):signed_greater(flags)) return flags;
    memory.write_word(object+12,away?190:30);memory.write_word(object+14,0);
    return start_flip(memory,object,flags);
}
ConditionCodes flip_toward_target(GameMemory& memory,GameAddress object) {
    if(memory.read_word(object+44)==3) {
        const auto depth=subtract_at_rate(memory,object,object+12,memory.read_long(speed));
        memory.write_long(object+12,depth.value);
        if(!signed_greater(compare_word(memory.read_word(object+12),30,depth.flags.extend)))
            memory.write_word(object+44,4);
        else {
            const auto delay=subtract_byte(memory.read_byte(object+46),1);memory.write_byte(object+46,delay.value);
            if(delay.flags.negative) memory.write_byte(object+46,memory.read_byte(object+47));
        }
    }
    const auto roll=add_word(memory.read_word(object+28),memory.read_word(object+20));
    memory.write_word(object+28,roll.value);
    const auto phase=uint16_t(uint8_t(roll.value+128));
    const auto difference=subtract_word(memory.read_word(object+22),phase);
    auto flags=difference.flags;
    if(flags.zero) {
        memory.write_word(object+24,2);memory.write_word(object+36,0);
        memory.write_word(0xea0c,28);memory.write_word(0xea0e,2);play_selected_effect(memory,flags,object);
        return place_on_web(memory,object).flags;
    }
    const auto signed_byte=std::bit_cast<int8_t>(uint8_t(difference.value));
    auto distance=uint16_t(int16_t(signed_byte));
    if(signed_byte<0) {const auto absolute=subtract_word(0,distance);distance=absolute.value;flags=absolute.flags;}
    flags=compare_word(distance,52,flags.extend);
    if(!signed_greater(flags)) {
        flags=collide(memory,object,CollisionEntry::normal,0,flags).flags;
        return !flags.zero?kill_flipper(memory,object,flags):flags;
    }
    const auto lane=memory.read_word(object+38);flags=moved_word(lane,flags.extend);if(flags.negative) return flags;
    const auto player=check_player_collision_at_lane(memory,object,lane,flags);
    if(player.flags.zero) return hit_or_catch(memory,object,player.player,player.flags);
    return player.flags;
}
ConditionCodes stopped_flipper(GameMemory& memory,GameAddress object,uint16_t behavior) {
    const auto remaining=memory.read_word(object+48);
    if(behavior>=1 && behavior<=4 && remaining) {
        const bool right=!(remaining&0x8000);
        memory.write_word(object+48,right?subtract_word(remaining,1).value:add_word(remaining,1).value);
        auto flags=begin_flipper_turn(memory,object,right);
        flags=compare_word(memory.read_word(object+24),2,flags.extend);
        if(!flags.zero) return flags;
        return begin_flipper_turn(memory,object,!right);
    }
    auto flags=collide(memory,object,CollisionEntry::normal,0,{}).flags;
    if(!flags.zero) return kill_flipper(memory,object,flags);
    const auto previous_lane=memory.read_word(object+38);
    if(previous_lane&0x8000) {
        if(previous_lane==0xfffe) return turn_into_pulsar(memory,object);
        memory.write_word(object+24,0);flags=compare_word(memory.read_word(object+44),3,flags.extend);
        return flags.zero?start_flip(memory,object,flags):flags;
    }
    const auto player=check_player_collision(memory,object,false,flags);
    if(player.flags.zero) return hit_or_catch(memory,object,player.player,player.flags);
    flags=player.flags;
    if(memory.read_word(0xea1e)) return plan_flipper_turn(memory,object,flags);
    const auto pause=subtract_byte(memory.read_byte(object+26),1);memory.write_byte(object+26,pause.value);
    if(!pause.flags.negative) return pause.flags;
    memory.write_byte(object+26,memory.read_byte(object+27));return plan_flipper_turn(memory,object,pause.flags);
}
}
ConditionCodes update_flipper(GameMemory& memory,GameAddress object,ConditionCodes incoming) {
    const auto zap=memory.read_word(0xca6c);
    if(zap && !(zap&0x8000)) {
        const auto flags=collide(memory,object,CollisionEntry::force_zap,0,incoming).flags;
        return kill_flipper(memory,object,flags);
    }
    const auto mode=memory.read_word(object+24),behavior=memory.read_word(object+44);
    if(behavior>=6 && mode!=1) throw std::runtime_error("Unknown flipper behavior selector");
    switch(mode) {
    case 0:return ride_rail(memory,object,behavior);
    case 1:return flip_toward_target(memory,object);
    case 2:return stopped_flipper(memory,object,behavior);
    default:throw std::runtime_error("Unknown flipper motion selector");
    }
}
}
