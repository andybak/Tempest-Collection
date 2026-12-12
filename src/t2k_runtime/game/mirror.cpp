#include "elapsed_motion.h"
#include "mirror.h"
#include "integer_operations.h"
#include "object_lists.h"
#include "random_table.h"
#include "web_geometry.h"
#include "collision.h"
#include "player_collision.h"
#include "game_effects.h"
#include "sound_effects.h"

namespace tempest2000 {
ConditionCodes create_mirror(GameMemory& memory,ConditionCodes incoming) {
    auto flags=moved_word(memory.read_word(address::spawn_capacity),incoming.extend);if(flags.negative)return flags;
    memory.write_word(address::spawn_capacity,subtract_word(memory.read_word(address::spawn_capacity),1).value);
    const auto object=memory.read_long(address::free_objects);memory.write_long(object,uint32_t(-13));
    const auto lane=random_scaled(memory,memory.read_word(0xc990));memory.write_word(object+16,uint16_t(lane.value));
    memory.write_word(object+12,190);memory.write_long(object+20,memory.read_long(0x7f6e));
    memory.write_word(object+34,1);memory.write_word(object+50,0);memory.write_word(object+52,1);
    memory.write_word(object+54,36);memory.write_word(object+24,4);
    flags=place_on_web(memory,object).flags;flags=insert_object(memory,object,flags);
    memory.write_word(object+34,subtract_word(0,memory.read_word(object+34)).value);
    const auto remote=add_word(memory.read_word(object+12),300);memory.write_word(object+12,remote.value);
    return moved_word(0,remote.flags.extend);
}
ConditionCodes update_mirror(GameMemory& memory,GameAddress object) {
    const auto roll=word_at_rate(memory,object,object+28,1);memory.write_word(object+28,roll.value);
    auto flags=compare_word(memory.read_word(object+12),70,roll.flags.extend);
    if(signed_greater(flags)) {
        const auto depth=subtract_at_rate(memory,object,object+12,memory.read_long(object+20));
        memory.write_long(object+12,depth.value);flags=depth.flags;
    }
    const auto collision=collide(memory,object,CollisionEntry::probe_bullets,0,flags);flags=collision.flags;
    if(flags.zero)return flags;
    const auto life=subtract_word(memory.read_word(object+24),1);memory.write_word(object+24,life.value);
    if(life.flags.negative)return award_enemy_bonus(memory,object,life.flags);
    const auto depth=move_at_rate(memory,object,object+12,memory.read_long(object+20)<<4);
    memory.write_long(object+12,depth.value);flags=compare_word(memory.read_word(object+12),190,depth.flags.extend);
    if(signed_greater(flags))return award_enemy_bonus(memory,object,flags);
    memory.write_word(0xea0c,19);memory.write_word(0xea0e,3);flags=play_selected_effect(memory,flags,object);
    const auto bullet=collision.bullet;
    memory.write_word(bullet+34,1);memory.write_long(bullet,uint32_t(-7));memory.write_word(bullet+54,37);
    memory.write_long(memory.read_long(bullet+24),0);return moved_long(0,flags.extend);
}
ConditionCodes update_reflected_shot(GameMemory& memory,GameAddress object,bool absorbs_shots) {
    uint32_t speed;
    if(absorbs_shots) {
        const auto roll=word_at_rate(memory,object,object+28,4);memory.write_word(object+28,roll.value);
        collide(memory,object,CollisionEntry::bullets_only,0,roll.flags);
        speed=memory.read_long(0xe870);speed=(speed>>1)|(speed&0x80000000u);
    } else speed=memory.read_long(0xe870);
    const auto depth=subtract_at_rate(memory,object,object+12,speed);memory.write_long(object+12,depth.value);
    const auto player=check_player_collision(memory,object,false,depth.flags);
    if(player.flags.zero)return apply_shot_player_hit(memory,object,player.player,player.flags);
    const auto flags=compare_word(memory.read_word(object+12),1,player.flags.extend);
    if(!flags.negative)return flags; // Original BPL, including CMP overflow cases.
    memory.write_word(object+50,3);return moved_word(3,flags.extend);
}
}
