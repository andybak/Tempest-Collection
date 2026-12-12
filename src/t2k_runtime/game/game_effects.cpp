#include "elapsed_motion.h"
#include "game_effects.h"
#include "integer_operations.h"
#include "random_table.h"
#include "sound_effects.h"
#include "scoring.h"
#include "web_geometry.h"
#include "collision.h"
#include "player_collision.h"

namespace tempest2000 {
namespace {
constexpr GameAddress message=0xe87e,timer_one=0xe882,timer_two=0xe884;
constexpr GameAddress message_vx=0xe886,message_vy=0xe88a,message_x=0xe88e,message_y=0xe892;
constexpr GameAddress solid_mode=0xe414,t2k_mode=0xe852,head_to_head=0xe99e;
constexpr GameAddress pickup_counter=0x7fcc,bonus_number=0xe41e;
}
ConditionCodes set_message(GameMemory& memory,GameAddress text,uint32_t vx,uint32_t vy,ConditionCodes incoming) {
    memory.write_word(timer_one,100);memory.write_word(timer_two,50);
    memory.write_long(message_vx,vx);memory.write_long(message_vy,vy);
    memory.write_long(message_x,0x10000);memory.write_long(message_y,0x10000);
    memory.write_long(message,text);return moved_long(text,incoming.extend);
}
ConditionCodes update_message(GameMemory& memory,ConditionCodes incoming) {
    auto flags=moved_long(memory.read_long(message),incoming.extend);if(flags.zero) return flags;
    const auto time=memory.read_word(timer_one);
    if(!(time&0x8000)) {
        const auto next=subtract_word(time,1);memory.write_word(timer_one,next.value);return next.flags;
    }
    memory.write_long(message_x,add_long(memory.read_long(message_x),memory.read_long(message_vx)).value);
    memory.write_long(message_y,add_long(memory.read_long(message_y),memory.read_long(message_vy)).value);
    const auto next=subtract_word(memory.read_word(timer_two),1);memory.write_word(timer_two,next.value);
    if(!next.flags.negative) return next.flags;
    memory.write_long(message,0);return moved_long(0,next.flags.extend);
}
ConditionCodes clear_superzapper(GameMemory& memory,ConditionCodes incoming) {
    memory.write_word(0xca6a,0);memory.write_word(0xe86e,0);memory.write_word(0xe9c6,0);
    memory.write_word(0xe418,1);return moved_word(1,incoming.extend);
}
ConditionCodes hit_player(GameMemory& memory,GameAddress player,ConditionCodes incoming) {
    memory.write_word(0xe8d0,0);memory.write_long(player+20,0);
    if(memory.read_word(0x7d3c) && memory.read_word(0xe384)==2) {
        memory.write_word(player+54,20);memory.write_word(player+52,0);
    } else memory.write_long(0xe326,0x80c592); // Original zap_player continuation identity.
    memory.write_long(player,memory.read_long(0xcb14));memory.write_word(player+36,0);
    auto flags=clear_superzapper(memory,incoming);
    memory.write_word(0xe41a,0);memory.write_word(0xe41c,0);memory.write_word(bonus_number,0);
    memory.write_long(0xe870,memory.read_long(0xea9e));
    memory.write_word(player+38,uint16_t(-17));memory.write_word(player+44,3);
    memory.write_word(player+34,2);
    return start_death_scream(memory,flags,player);
}
ConditionCodes start_death_scream(GameMemory& memory,ConditionCodes incoming,GameAddress emitter) {
    auto flags=moved_word(memory.read_word(0xe352),incoming.extend);if(!flags.zero) return flags;
    memory.write_word(0xe352,1);
    return play_large_explosion(memory,flags,emitter);
}
ConditionCodes play_large_explosion(GameMemory& memory,ConditionCodes incoming,GameAddress emitter) {
    auto flags=incoming;
    memory.write_word(0xea0c,10);memory.write_word(0xea0e,50);memory.write_long(0xea12,200);
    flags=play_selected_effect(memory,flags,emitter?emitter:memory.read_long(0xcb08));
    flags=moved_word(memory.read_word(head_to_head),flags.extend);if(!flags.zero) return flags;
    memory.write_word(0xea0c,10);memory.write_word(0xea0e,50);memory.write_long(0xea12,196);
    return play_selected_effect(memory,flags,emitter?emitter:memory.read_long(0xcb08));
}
ConditionCodes defer_death_conversion(GameMemory& memory,GameAddress object,ConditionCodes incoming) {
    memory.write_word(object+54,0);memory.write_word(object+34,9);
    return moved_word(9,incoming.extend);
}
ConditionCodes randomize_death_phase(GameMemory& memory,GameAddress object) {
    const auto random=random_byte(memory,0);
    memory.write_word(object+46,uint16_t((random.value&15)<<4));
    return defer_death_conversion(memory,object,moved_word(0,false));
}
ConditionCodes begin_sphere_death(GameMemory& memory,GameAddress object) {
    memory.write_word(object+48,1);return randomize_death_phase(memory,object);
}
ConditionCodes begin_tanker_death(GameMemory& memory,GameAddress object) {
    memory.write_word(object+48,2);return randomize_death_phase(memory,object);
}
ConditionCodes award_enemy_bonus(GameMemory& memory,GameAddress object,ConditionCodes incoming) {
    if(!memory.read_word(solid_mode)) {
        const auto dx=subtract_long(memory.read_long(0xe33e),memory.read_long(object+4)).value;
        const auto dy=subtract_long(memory.read_long(0xe342),memory.read_long(object+8)).value;
        const auto divide=[](uint32_t v){return (v>>5)|((v&0x80000000u)?0xf8000000u:0);};
        memory.write_long(object+20,divide(dx));memory.write_long(object+24,divide(dy));
        const auto random=random_scaled(memory,3);award_score(memory,uint16_t(random.value+4),random.flags);
        memory.write_long(object,memory.read_long(0xcab4+random.value*4));
        memory.write_word(object+36,0);memory.write_word(object+38,30);memory.write_word(object+42,0);
        memory.write_word(object+44,4);memory.write_word(object+34,2);memory.write_word(object+28,0);
        memory.write_word(object+54,10);memory.write_word(object+52,0);memory.write_word(object+46,150);
        memory.write_word(0xea0c,8);memory.write_word(0xea0e,3);return play_selected_effect(memory,incoming,object);
    }
    const auto random=random_scaled(memory,3);return convert_scored_bonus(memory,object,uint16_t(random.value),random.flags);
}
ConditionCodes convert_scored_bonus(GameMemory& memory,GameAddress object,uint16_t kind,ConditionCodes incoming) {
    auto flags=award_score(memory,uint16_t(kind+4),incoming);
    if(!memory.read_word(0xea64)) {
        memory.write_word(0xea0c,8);memory.write_word(0xea0e,3);flags=play_selected_effect(memory,flags,object);
    }
    const auto entry=0x8153da+uint32_t(kind)*8;
    flags=begin_pixel_explosion(memory,object,memory.read_long(entry),memory.read_long(entry+4),0x8000,0x20000,moved_word(0,false));
    memory.write_long(object+24,0x80000);memory.write_word(object+54,28);memory.write_word(object+34,6);
    return moved_word(6,flags.extend);
}
ConditionCodes begin_enemy_death(GameMemory& memory,GameAddress object) {
    memory.write_word(0xea0c,16);memory.write_word(0xea0e,2);
    const auto random=random_byte(memory,0);
    memory.write_long(0xea12,(random.value&255)+128);
    play_selected_effect(memory,moved_long(0,false),object);
    return begin_sphere_death(memory,object);
}
ConditionCodes begin_ring_explosion(GameMemory& memory,GameAddress object,ConditionCodes incoming) {
    memory.write_word(object+34,11);memory.write_word(object+46,16);
    memory.write_word(object+44,0);memory.write_word(object+54,24);
    const auto flags=moved_word(memory.read_word(head_to_head),incoming.extend);
    if(flags.zero) return flags;
    memory.write_word(object+34,1);memory.write_long(object,uint32_t(-17));
    return moved_long(uint32_t(-17),flags.extend);
}
ConditionCodes begin_vector_explosion(GameMemory& memory,GameAddress object) {
    memory.write_long(object,memory.read_long(0xcb14));memory.write_word(object+40,0xc8);
    memory.write_word(object+34,1);memory.write_word(object+52,0);memory.write_word(object+54,3);
    const auto random=random_byte(memory,0);memory.write_word(object+28,uint16_t(random.value));
    return moved_word(uint16_t(random.value),random.flags.extend);
}
ConditionCodes begin_pixel_explosion(GameMemory& memory,GameAddress object,uint32_t source,uint32_t dimensions,
                                      uint32_t velocity,uint32_t expansion,ConditionCodes incoming) {
    memory.write_word(object+34,5);memory.write_word(object+52,0);memory.write_word(object+54,22);
    memory.write_long(object+42,expansion);memory.write_long(object+36,source);
    memory.write_long(object+46,dimensions);memory.write_long(object+20,velocity);
    return moved_long(velocity,incoming.extend);
}
ConditionCodes convert_death_effect(GameMemory& memory,GameAddress object) {
    auto flags=query_web(memory,object,WebQuery::current_lane,0).flags;
    if(!memory.read_word(solid_mode)) return begin_vector_explosion(memory,object);
    if(memory.read_word(0xe86e) && memory.read_word(t2k_mode)) return begin_ring_explosion(memory,object,flags);
    const auto countdown=subtract_byte(memory.read_byte(pickup_counter),1);
    memory.write_byte(pickup_counter,countdown.value);flags=countdown.flags;
    bool powerup=false;
    if(flags.negative) {
        memory.write_byte(pickup_counter,memory.read_byte(pickup_counter+1));
        powerup=memory.read_word(t2k_mode) && !memory.read_word(head_to_head);
    }
    if(!powerup) {
        if(memory.read_word(object+48)==2) {
            memory.write_word(object+48,1);
            const auto original_phase=memory.read_long(object+46);
            flags=begin_pixel_explosion(memory,object,0x9e0000,0x180018,0x10000,0x10000,flags);
            memory.write_long(object+46,original_phase);memory.write_word(object+34,13);
            return moved_word(13,flags.extend);
        }
        memory.write_word(object+48,0);return begin_ring_explosion(memory,object,flags);
    }
    memory.write_word(0xea0c,9);memory.write_word(0xea0e,3);flags=play_selected_effect(memory,flags,object);
    flags=place_on_web(memory,object).flags;
    memory.write_word(object+34,1);memory.write_word(object+48,300);memory.write_word(object+44,10);
    memory.write_word(object+46,memory.read_word(bonus_number));memory.write_long(object,uint32_t(-10));
    memory.write_word(object+52,0);memory.write_word(object+54,25);
    flags=compare_word(memory.read_word(0x83ee),3,flags.extend);
    if(signed_greater(flags)) return flags;
    return set_message(memory,0x814208,0,0x8000,flags);
}
ConditionCodes update_enemy_shot(GameMemory& memory,GameAddress object) {
    memory.write_word(object+28,word_at_rate(memory,object,object+28,4).value);
    memory.write_byte(object+41,add_byte(memory.read_byte(object+41),0x30).value);
    const auto depth=subtract_at_rate(memory,object,object+12,memory.read_long(0x7f6a));
    memory.write_long(object+12,depth.value);
    auto flags=collide(memory,object,CollisionEntry::restricted_zap,0,depth.flags).flags;
    bool killed=!flags.zero;
    if(!killed) {
        const uint16_t threshold=memory.read_word(object+20)?10:30;
        flags=compare_word(threshold,memory.read_word(object+12),flags.extend);
        if(!flags.negative) {
            memory.write_word(object+30,add_word(memory.read_word(object+30),13).value);
            const auto tumble=add_word(memory.read_word(object+32),15);memory.write_word(object+32,tumble.value);
            memory.write_word(object+50,2);return moved_word(2,tumble.flags.extend);
        }
        const auto collision=check_player_collision(memory,object,false,flags);flags=collision.flags;
        if(!flags.zero) return flags;
        return apply_shot_player_hit(memory,object,collision.player,flags);
    }
    memory.write_word(0xcac6,add_word(memory.read_word(0xcac6),1).value);
    return begin_enemy_death(memory,object);
}
ConditionCodes apply_shot_player_hit(GameMemory& memory,GameAddress shot,GameAddress player,ConditionCodes incoming) {
    auto flags=compare_word(memory.read_word(0x8474),0xfffe,incoming.extend);if(flags.zero)return flags;
    flags=set_message(memory,0x81460c,0,0x8000,flags);flags=hit_player(memory,player,flags);
    memory.write_word(0xcac6,add_word(memory.read_word(0xcac6),1).value);return begin_enemy_death(memory,shot);
}
ConditionCodes update_pulsar_spark(GameMemory& memory,GameAddress object,ConditionCodes incoming) {
    const auto player=check_player_collision(memory,object,false,incoming);
    if(player.flags.zero) {
        const auto flags=set_message(memory,0x814616,0,0x8000,player.flags);
        return hit_player(memory,player.player,flags);
    }
    auto flags=collide(memory,object,CollisionEntry::normal,0,player.flags).flags;
    if(!flags.zero) {award_score(memory,0,flags);return begin_enemy_death(memory,object);}
    const auto delay=subtract_byte(memory.read_byte(object+44),1);memory.write_byte(object+44,delay.value);
    if(!delay.flags.negative) return delay.flags;
    memory.write_byte(object+44,memory.read_byte(object+45));
    const auto last=uint16_t(memory.read_word(0xc990)-1);
    bool left=bool(memory.read_word(object+46)&0x8000);
    while(true) {
        const auto step=left?subtract_word(memory.read_word(object+16),1):add_word(memory.read_word(object+16),1);
        memory.write_word(object+16,step.value);
        const bool inside=left?!step.flags.negative:!compare_word(last,step.value,step.flags.extend).negative;
        if(inside) break;
        if(memory.read_word(0xdb3e)) {memory.write_word(object+16,left?last:0);break;}
        memory.write_word(object+46,subtract_word(0,memory.read_word(object+46)).value);left=!left;
    }
    return place_on_web(memory,object).flags;
}
}
