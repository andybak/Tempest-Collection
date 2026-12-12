#include "elapsed_motion.h"
#include "enemy_droid.h"
#include "integer_operations.h"
#include "object_lists.h"
#include "random_table.h"
#include "web_geometry.h"
#include "enemy_generation.h"
#include "collision.h"
#include "player_collision.h"
#include "game_effects.h"
#include <stdexcept>

namespace tempest2000 {
ConditionCodes create_enemy_droid(GameMemory& memory,ConditionCodes incoming) {
    auto flags=moved_word(memory.read_word(address::spawn_capacity),incoming.extend);if(flags.negative)return flags;
    memory.write_word(address::spawn_capacity,subtract_word(memory.read_word(address::spawn_capacity),1).value);
    const auto object=memory.read_long(address::free_objects);
    const auto lane=random_scaled(memory,memory.read_word(0xc990));
    memory.write_long(object+12,0xbe0000);memory.write_word(object+16,uint16_t(lane.value));
    memory.write_word(object+18,0x2020);memory.write_long(object+30,0);memory.write_word(object+20,3);
    memory.write_word(object+34,1);memory.write_long(object,uint32_t(-26));memory.write_word(object+50,0);memory.write_word(object+52,1);
    const auto random=random_byte(memory,0);memory.write_word(object+22,subtract_word(uint16_t(random.value),128).value);
    memory.write_word(object+24,0x0202);memory.write_word(object+48,0);memory.write_word(object+54,39);
    flags=place_on_web(memory,object).flags;flags=insert_object(memory,object,flags);
    memory.write_word(object+34,subtract_word(0,memory.read_word(object+34)).value);
    const auto remote=add_word(memory.read_word(object+12),300);memory.write_word(object+12,remote.value);
    return moved_word(0,remote.flags.extend);
}
ConditionCodes update_enemy_droid(GameMemory& memory,GameAddress object) {
    memory.write_word(object+28,subtract_word(memory.read_word(object+28),2).value);
    const auto mode=memory.read_word(object+20);if(mode>3)throw std::runtime_error("Unknown enemy droid mode");
    const auto hit=collide(memory,object,mode==3?CollisionEntry::probe_bullets:CollisionEntry::normal,0,moved_long(0,false));
    auto flags=hit.flags;
    if(mode<3 && !flags.zero)return award_enemy_bonus(memory,object,flags);
    switch(mode) {
    case 0:return start_lane_transfer(memory,object);
    case 1:return advance_lane_transfer(memory,object);
    case 2: {
        flags=compare_word(memory.read_word(0x8474),0xfffe,flags.extend);if(flags.zero)return flags;
        const auto player=check_player_collision(memory,object,true,flags);
        if(player.flags.zero)return hit_player(memory,player.player,set_message(memory,0x814616,0,0x8000,player.flags));
        memory.write_word(object+28,word_at_rate(memory,object,object+28,3).value);
        const auto delay=subtract_byte(memory.read_byte(object+18),1);memory.write_byte(object+18,delay.value);
        if(delay.value)return delay.flags;
        memory.write_byte(object+18,memory.read_byte(object+19));memory.write_word(object+20,0);
        return moved_word(0,delay.flags.extend);
    }
    case 3: {
        const auto speed=memory.read_long(0x7f56);
        if(!flags.zero) {
            collide(memory,object,CollisionEntry::splatter_bullet,hit.bullet,flags);
            const auto depth=move_at_rate(memory,object,object+12,speed<<5);memory.write_long(object+12,depth.value);
            flags=compare_word(memory.read_word(object+12),190,depth.flags.extend);
            return !flags.negative?award_enemy_bonus(memory,object,flags):flags;
        }
        const auto depth=subtract_at_rate(memory,object,object+12,speed<<1);memory.write_long(object+12,depth.value);
        flags=compare_word(memory.read_word(object+12),15,depth.flags.extend);if(!flags.negative)return flags;
        memory.write_word(object+20,0);return moved_word(0,flags.extend);
    }
    }
    throw std::runtime_error("Unresolved enemy droid path");
}
}
