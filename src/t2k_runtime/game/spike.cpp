#include "spike.h"
#include "integer_operations.h"
#include "random_table.h"
#include "object_lists.h"
#include "web_geometry.h"
#include "collision.h"
#include "player_collision.h"
#include "sound_effects.h"
#include "scoring.h"
#include "game_effects.h"

namespace tempest2000 {
ConditionCodes create_spike(GameMemory& memory,uint16_t lane,GameAddress table_entry,ConditionCodes incoming) {
    auto flags=moved_word(memory.read_word(address::spawn_capacity),incoming.extend);if(flags.negative)return flags;
    memory.write_word(address::spawn_capacity,subtract_word(memory.read_word(address::spawn_capacity),1).value);
    const auto object=memory.read_long(address::free_objects);
    memory.write_long(object,memory.read_long(0xcb24));memory.write_word(object+12,190);memory.write_word(object+14,0);
    memory.write_word(object+16,lane);memory.write_long(table_entry,object);memory.write_long(object+30,0);
    memory.write_word(object+34,4);memory.write_word(object+36,30);memory.write_word(object+40,143);
    memory.write_word(object+42,0xffff);memory.write_long(object+44,table_entry);
    memory.write_word(object+52,0);memory.write_word(object+54,6);memory.write_word(object+20,0);
    if(memory.read_word(0xe852)) {
        const auto random=random_byte(memory,0);
        if(compare_word(uint16_t(random.value),memory.read_word(0xe9ca),random.flags.extend).negative)
            memory.write_word(object+20,1);
    }
    flags=place_on_web(memory,object).flags;
    memory.write_word(0xe858,subtract_word(memory.read_word(0xe858),1).value);
    return insert_object(memory,object,flags);
}
ConditionCodes update_spike(GameMemory& memory,GameAddress object,ConditionCodes incoming) {
    const auto original_depth=memory.read_word(object+12);
    const auto tip=subtract_word(original_depth,memory.read_word(object+36));memory.write_word(object+12,tip.value);
    auto flags=tip.flags;
    if(memory.read_word(object+20))memory.write_word(object+40,memory.read_word(0xe3c0));
    if(memory.read_word(0x8474)==0xfffe) {
        if(memory.read_long(0xe326)!=0x80d474) {
            memory.write_word(object+12,original_depth);return moved_word(original_depth,flags.extend);
        }
        const auto player=check_player_collision(memory,object,true,flags);flags=player.flags;
        if(flags.zero) {
            const auto depth=memory.read_word(player.player+12);
            flags=compare_word(depth,190,flags.extend);
            if(signed_less(flags)) {
                flags=compare_word(depth,memory.read_word(object+12),flags.extend);
                if(!signed_less(flags)) {
                    memory.write_word(object+12,original_depth);
                    flags=stop_warp_audio(memory,true,flags);
                    memory.write_long(0xe326,0x80c52c);memory.write_word(0xe8d0,0);
                    return start_death_scream(memory,flags,player.player);
                }
            }
        }
    }
    flags=collide(memory,object,CollisionEntry::bullets_only,0,flags).flags;
    memory.write_word(object+12,original_depth);
    if(flags.zero)return moved_word(original_depth,flags.extend);
    memory.write_word(0xea0c,13);memory.write_word(0xea0e,2);
    memory.write_long(0xea12,(memory.read_word(object+36)&0x1ff)+524);
    flags=play_selected_effect(memory,flags,object);flags=award_score(memory,2,flags);
    query_web(memory,object,WebQuery::current_lane,0);
    const auto length=subtract_word(memory.read_word(object+36),3);memory.write_word(object+36,length.value);
    if(!length.flags.negative)return length.flags;
    memory.write_long(memory.read_long(object+44),0);
    const auto count=add_word(memory.read_word(0xe858),1);memory.write_word(0xe858,count.value);
    award_score(memory,2,count.flags);return begin_enemy_death(memory,object);
}
}
