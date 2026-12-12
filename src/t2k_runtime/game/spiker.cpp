#include "elapsed_motion.h"
#include "spiker.h"
#include "spike.h"
#include "integer_operations.h"
#include "object_lists.h"
#include "random_table.h"
#include "web_geometry.h"
#include "enemy_generation.h"
#include "collision.h"
#include "scoring.h"
#include "game_effects.h"
#include <stdexcept>

namespace tempest2000 {
namespace {
constexpr GameAddress table=0xc9ae,scratch=0xc9fe,available=0xe34e;
ConditionCodes attach_to_spike(GameMemory& memory,GameAddress object,GameAddress spike) {
    memory.write_long(object+16,memory.read_long(spike+16));memory.write_word(object+44,1);
    memory.write_long(object+24,spike);memory.write_word(object+36,memory.read_word(0x7f66));
    return place_on_web(memory,object).flags;
}
}
ConditionCodes create_spiker(GameMemory& memory,ConditionCodes incoming) {
    auto flags=moved_word(memory.read_word(address::spawn_capacity),incoming.extend);if(flags.negative)return flags;
    flags=moved_word(memory.read_word(available),flags.extend);if(flags.negative)return moved_word(0,flags.extend);
    memory.write_word(address::spawn_capacity,subtract_word(memory.read_word(address::spawn_capacity),1).value);
    memory.write_word(available,subtract_word(memory.read_word(available),1).value);
    const auto object=memory.read_long(address::free_objects);
    memory.write_long(object,memory.read_long(0xcb28));memory.write_word(object+12,190);memory.write_word(object+14,0);
    const auto lane=random_scaled(memory,memory.read_word(0xc990));memory.write_word(object+16,uint16_t(lane.value));
    memory.write_long(object+30,0);memory.write_word(object+34,1);memory.write_word(object+40,143);
    memory.write_word(object+42,1);memory.write_word(object+52,1);memory.write_word(object+54,7);memory.write_word(object+44,0);
    flags=place_on_web(memory,object).flags;return insert_object(memory,object,flags);
}
ConditionCodes select_spike(GameMemory& memory,GameAddress object) {
    const auto count=memory.read_word(0xc990);if(!count)throw std::runtime_error("Unvalidated zero-lane spike search");
    uint16_t free_count=0,shortest=200;GameAddress chosen=0;
    for(uint32_t lane=0;lane<count;++lane) {
        const auto spike=memory.read_long(table+lane*4);
        if(!spike) {memory.write_word(scratch+free_count*2,uint16_t(lane));free_count=uint16_t(free_count+1);}
        else {
            const auto length=memory.read_word(spike+36);
            if(!signed_less(compare_word(shortest,length,false))){chosen=spike;shortest=length;}
        }
    }
    if(free_count) {
        if(memory.read_word(address::spawn_capacity)&0x8000) {
            if(shortest==200) {memory.write_word(object+50,1);return moved_word(1,false);}
        } else {
            // The retail bound is count-1, including the zero-bound RNG call.
            const auto random=random_scaled(memory,uint16_t(free_count-1));
            const auto lane=memory.read_word(scratch+random.value*2);
            chosen=memory.read_long(address::free_objects);create_spike(memory,lane,table+uint32_t(lane)*4,random.flags);
        }
    }
    if(!chosen)throw std::runtime_error("Spike search has no defined shortest entry");
    return attach_to_spike(memory,object,chosen);
}
ConditionCodes climb_spike(GameMemory& memory,GameAddress object) {
    fire_enemy_shot(memory,object,false,{});
    const auto velocity=memory.read_long(0x7f62);
    const auto depth=subtract_at_rate(memory,object,object+12,velocity);memory.write_long(object+12,depth.value);
    auto flags=compare_word(memory.read_word(object+12),40,depth.flags.extend);
    if(!signed_less(flags)) {
        const auto spike=memory.read_long(object+24);
        const auto height=subtract_word(subtract_word(190,memory.read_word(object+12)).value,memory.read_word(spike+36));
        flags=height.flags;if(!signed_greater(flags))return flags;
        const auto length=add_long(velocity,memory.read_long(spike+36));
        flags=compare_word(uint16_t(length.value>>16),150,length.flags.extend);
        if(signed_less(flags))memory.write_long(spike+36,length.value);
        const auto duration=subtract_word(memory.read_word(object+36),1);memory.write_word(object+36,duration.value);
        if(!duration.flags.negative)return duration.flags;flags=duration.flags;
    }
    memory.write_word(object+44,2);return moved_word(2,flags.extend);
}
ConditionCodes descend_spike(GameMemory& memory,GameAddress object) {
    fire_enemy_shot(memory,object,false,{});
    const auto depth=move_at_rate(memory,object,object+12,memory.read_long(0x7f62));memory.write_long(object+12,depth.value);
    const auto flags=compare_word(memory.read_word(object+12),190,depth.flags.extend);if(signed_less(flags))return flags;
    memory.write_word(object+12,190);memory.write_word(object+14,0);memory.write_word(object+44,0);
    return moved_word(0,flags.extend);
}
ConditionCodes update_spiker(GameMemory& memory,GameAddress object,ConditionCodes incoming) {
    const auto roll=word_at_rate(memory,object,object+28,4);memory.write_word(object+28,roll.value);
    const auto flags=collide(memory,object,CollisionEntry::normal,0,roll.flags).flags;
    if(!flags.zero) {
        const auto next=add_word(memory.read_word(available),1);memory.write_word(available,next.value);
        award_score(memory,0,next.flags);return begin_enemy_death(memory,object);
    }
    switch(memory.read_word(object+44)) {
    case 0:return select_spike(memory,object);
    case 1:return climb_spike(memory,object);
    case 2:return descend_spike(memory,object);
    default:throw std::runtime_error("Unknown spiker mode");
    }
}
}
