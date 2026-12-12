#include "elapsed_motion.h"
#include "pulsar.h"
#include "integer_operations.h"
#include "object_lists.h"
#include "flipper.h"
#include "collision.h"
#include "player_collision.h"
#include "game_effects.h"
#include "sound_effects.h"
#include "scoring.h"
#include "random_table.h"
#include "web_geometry.h"
#include <bit>
#include <initializer_list>

namespace tempest2000 {
ConditionCodes create_pulsar(GameMemory& memory,ConditionCodes incoming) {
    auto flags=moved_word(memory.read_word(address::spawn_capacity),incoming.extend);if(flags.negative)return flags;
    memory.write_word(address::spawn_capacity,subtract_word(memory.read_word(address::spawn_capacity),1).value);
    const auto object=memory.read_long(address::free_objects);
    memory.write_long(object,memory.read_word(0xe414)?uint32_t(-5):memory.read_long(0xc996));
    memory.write_word(object+12,190);memory.write_word(object+14,0);
    const auto lane=random_scaled(memory,memory.read_word(0xc990));memory.write_word(object+16,uint16_t(lane.value));
    memory.write_long(object+30,0);memory.write_word(object+34,1);memory.write_word(object+40,255);
    memory.write_word(object+42,1);memory.write_word(object+52,1);memory.write_word(object+54,11);
    flags=place_on_web(memory,object).flags;flags=insert_object(memory,object,flags);
    memory.write_word(object+34,subtract_word(0,memory.read_word(object+34)).value);
    const auto remote=add_word(memory.read_word(object+12),300);memory.write_word(object+12,remote.value);
    return moved_word(0,remote.flags.extend);
}
ConditionCodes split_pulsar_at_top(GameMemory& memory,GameAddress object,ConditionCodes incoming) {
    if(!memory.read_word(0xe852)) return convert_to_flipper(memory,object,incoming);
    memory.write_word(object+54,23);memory.write_word(object+44,memory.read_word(0x7fca));
    memory.write_word(object+46,1);
    const auto child=memory.read_long(address::free_objects);
    memory.write_long(child,memory.read_long(object));memory.write_word(child+54,23);
    memory.write_word(child+44,memory.read_word(0x7fca));
    // Retail writes the parent again here. Do not initialize the child's
    // direction as an inferred correction; its untouched field is observable.
    memory.write_word(object+46,0xffff);
    for(unsigned offset : {4u,8u,12u,16u,28u,32u})
        memory.write_long(child+offset,memory.read_long(object+offset));
    memory.write_word(child+42,memory.read_word(object+42));memory.write_long(child+50,memory.read_long(object+50));
    return insert_object(memory,child,incoming);
}
ConditionCodes update_pulsar(GameMemory& memory,GameAddress object) {
    const auto pulse=uint16_t(memory.read_word(0xdb3a)&15);
    if(!memory.read_word(0xe414)) {
        const auto shape=memory.read_byte(0x8158ee + pulse);
        memory.write_long(object,memory.read_long(0xc996+uint32_t(shape)*4));
    }
    const auto depth=subtract_at_rate(memory,object,object+12,memory.read_long(0x7f76));
    memory.write_long(object+12,depth.value);
    const auto lane=memory.read_word(object+16);
    const auto color=uint8_t(memory.read_word(0xcb34));
    const auto offset=int32_t(std::bit_cast<int16_t>(uint16_t(lane<<2)));
    const auto table=memory.read_long(0xcab0);
    const auto first=memory.read_long(table+offset),second=memory.read_long(table+offset+4);
    memory.write_byte(first+2,color);memory.write_byte(first+4,color);memory.write_byte(second+2,color);
    auto flags=compare_word(memory.read_word(0x8474),0xfffe,false);if(flags.zero) return flags;
    flags=collide(memory,object,CollisionEntry::normal,0,flags).flags;
    if(!flags.zero) {award_score(memory,3,flags);return begin_enemy_death(memory,object);}
    flags=compare_word(memory.read_word(object+12),30,flags.extend);
    if(signed_less(flags)) return split_pulsar_at_top(memory,object,flags);
    const auto flash=uint8_t((memory.read_word(0xe37e)&15)<<4);
    memory.write_byte(first+4,flash);
    flags=compare_word(pulse,7,false);if(!flags.zero) return flags;
    if(!memory.read_word(0xdb74)) {
        memory.write_word(0xdb74,1);memory.write_word(0xea0c,7);
        memory.write_word(0xea0e,51);memory.write_long(0xea12,500);play_selected_effect(memory,flags,object);
    }
    memory.write_byte(first+2,flash);memory.write_byte(first+4,flash);
    memory.write_byte(second+2,flash);memory.write_byte(second+4,color);
    const auto player=check_player_collision(memory,object,true,moved_word(color,false));
    if(!player.flags.zero) return player.flags;
    return hit_player(memory,player.player,set_message(memory,0x814616,0,0x8000,player.flags));
}
}
