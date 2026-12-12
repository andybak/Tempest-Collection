#include "elapsed_motion.h"
#include "fuseball.h"
#include "integer_operations.h"
#include "random_table.h"
#include "object_lists.h"
#include "web_geometry.h"
#include "collision.h"
#include "player_collision.h"
#include "game_effects.h"
#include "basic_object_updates.h"
#include <stdexcept>

namespace tempest2000 {
namespace {
uint32_t fixed(uint16_t v){return uint32_t(v)<<16;}
uint32_t sixteenth(uint32_t v){return (v>>4)|((v&0x80000000u)?0xf0000000u:0);}
ConditionCodes place_on_left_edge(GameMemory& memory,GameAddress object) {
    const auto edge=query_web(memory,object,WebQuery::current_lane,0);
    memory.write_long(object+4,fixed(edge.words[0]));memory.write_long(object+8,fixed(edge.words[1]));
    return moved_long(fixed(edge.words[1]),edge.flags.extend);
}
void initialize_fuseball(GameMemory& memory,GameAddress object) {
    memory.write_word(object+34,1);
    memory.write_word(object+40,15);memory.write_word(object+42,1);memory.write_word(object+52,1);
    memory.write_word(object+54,9);memory.write_word(object+44,0);
    memory.write_word(object+46,memory.read_word(0x7f72));memory.write_word(object+48,memory.read_word(0x7f74));
}
}
ConditionCodes spawn_fuseball(GameMemory& memory,GameAddress child,GameAddress parent,ConditionCodes incoming) {
    memory.write_long(child,memory.read_word(0xe414)?uint32_t(-4):memory.read_long(0xcb2c));
    memory.write_long(child+12,memory.read_long(parent+12));memory.write_word(child+16,memory.read_word(parent+16));
    memory.write_long(child+30,0);memory.write_word(child+18,0);
    initialize_fuseball(memory,child);const auto flags=place_on_left_edge(memory,child);
    return insert_object(memory,child,flags);
}
ConditionCodes create_fuseball(GameMemory& memory,ConditionCodes incoming) {
    auto flags=moved_word(memory.read_word(address::spawn_capacity),incoming.extend);if(flags.negative)return flags;
    memory.write_word(address::spawn_capacity,subtract_word(memory.read_word(address::spawn_capacity),1).value);
    const auto object=memory.read_long(address::free_objects);
    memory.write_long(object,memory.read_word(0xe414)?uint32_t(-4):memory.read_long(0xcb2c));
    memory.write_word(object+12,190);memory.write_word(object+14,0);
    const auto lane=random_scaled(memory,memory.read_word(0xc990));
    memory.write_word(object+18,0);memory.write_word(object+16,uint16_t(lane.value));
    memory.write_long(object+30,0);
    initialize_fuseball(memory,object);flags=place_on_left_edge(memory,object);
    flags=insert_object(memory,object,flags);
    memory.write_word(object+34,subtract_word(0,memory.read_word(object+34)).value);
    const auto remote=add_word(memory.read_word(object+12),300);memory.write_word(object+12,remote.value);
    return moved_word(0,remote.flags.extend);
}
ConditionCodes begin_fuseball_crossing(GameMemory& memory,GameAddress object,bool right,ConditionCodes incoming) {
    if(!right) {
        const auto lane=memory.read_word(object+16);
        if(!lane) {
            const auto flags=moved_word(memory.read_word(0xdb3e),incoming.extend);if(flags.zero)return flags;
            memory.write_word(object+16,uint16_t(memory.read_word(0xc990)-1));
        } else memory.write_word(object+16,subtract_word(lane,1).value);
    }
    const auto edge=query_web(memory,object,WebQuery::current_lane,0);
    const auto dx=right?subtract_word(edge.words[2],edge.words[0]).value:subtract_word(edge.words[0],edge.words[2]).value;
    const auto dy=right?subtract_word(edge.words[3],edge.words[1]).value:subtract_word(edge.words[1],edge.words[3]).value;
    memory.write_long(object+20,sixteenth(fixed(dx)));memory.write_long(object+24,sixteenth(fixed(dy)));
    memory.write_word(object+36,15);
    if(!right)memory.write_word(object+38,0);
    memory.write_word(object+44,1);
    if(right)memory.write_word(object+38,1);
    return moved_word(1,false);
}
namespace {
ConditionCodes climb_rail(GameMemory& memory,GameAddress object) {
    if(!signed_less(compare_word(memory.read_word(object+12),30,false)))
        memory.write_long(object+12,subtract_at_rate(memory,object,object+12,memory.read_long(0x7f6e)).value);
    const auto delay=subtract_byte(memory.read_byte(object+46),1);memory.write_byte(object+46,delay.value);
    if(!delay.flags.negative)return delay.flags;
    memory.write_byte(object+46,memory.read_byte(object+47));memory.write_word(object+18,0);
    memory.write_word(object+38,memory.read_word(object+16));
    auto difference=subtract_word(memory.read_word(object+16),memory.read_word(memory.read_long(0xcb08)+16));
    bool right=!signed_greater(difference.flags);
    if(memory.read_word(0xdb3e)) {
        const auto lanes=memory.read_word(0xc990),half=uint16_t((lanes>>1)|(lanes&0x8000));
        if(signed_greater(difference.flags))right=!signed_less(compare_word(difference.value,half,difference.flags.extend));
        else {difference=subtract_word(0,difference.value);right=signed_less(compare_word(difference.value,half,difference.flags.extend));}
    }
    return begin_fuseball_crossing(memory,object,right,difference.flags);
}
ConditionCodes cross_rail(GameMemory& memory,GameAddress object) {
    auto flags=compare_word(memory.read_word(object+36),4,false);
    if(!signed_less(flags) && !signed_greater(compare_word(memory.read_word(object+36),12,flags.extend))
        && !(memory.read_word(object+18)&0x8000)) {
        flags=collide(memory,object,CollisionEntry::normal,0,flags).flags;
        if(!flags.zero)return award_enemy_bonus(memory,object,flags);
    }
    flags=compare_word(memory.read_word(object+12),30,flags.extend);
    if(!signed_greater(flags) && memory.read_word(0x8474)!=0xfffe) {
        const auto player=check_player_collision(memory,object,false,flags);flags=player.flags;
        if(flags.zero)return hit_player(memory,player.player,set_message(memory,0x814616,0,0x8000,flags));
    }
    const auto delay=subtract_byte(memory.read_byte(object+48),1);memory.write_byte(object+48,delay.value);
    if(!delay.flags.negative)return delay.flags;
    memory.write_byte(object+48,memory.read_byte(object+49));
    memory.write_long(object+4,add_long(memory.read_long(object+4),memory.read_long(object+20)).value);
    memory.write_long(object+8,add_long(memory.read_long(object+8),memory.read_long(object+24)).value);
    const auto steps=subtract_word(memory.read_word(object+36),1);memory.write_word(object+36,steps.value);
    if(!steps.flags.negative)return steps.flags;
    memory.write_word(object+44,0);
    if(memory.read_word(object+38)) {
        const auto last=subtract_word(memory.read_word(0xc990),1);
        if(last.value==memory.read_word(object+16)) {
            flags=moved_word(memory.read_word(0xdb3e),last.flags.extend);if(flags.zero)return flags;
            memory.write_word(object+16,0);
        } else memory.write_word(object+16,add_word(memory.read_word(object+16),1).value);
    }
    flags=place_on_left_edge(memory,object);return moved_word(memory.read_word(object+38),flags.extend);
}
}
ConditionCodes update_fuseball(GameMemory& memory,GameAddress object,ConditionCodes incoming) {
    if(memory.read_word(0xca6c)) {
        const auto hit=collide(memory,object,CollisionEntry::normal,0,incoming);
        if(!hit.flags.zero)return award_enemy_bonus(memory,object,hit.flags);
    }
    memory.write_word(object+28,word_at_rate(memory,object,object+28,2).value);
    const auto random=random_byte(memory,0);
    auto shape=memory.read_long(random.value&1?0xcb2c:0xcb30);
    if(memory.read_word(0xe414))shape=uint32_t(-4);
    memory.write_long(object,shape);
    switch(memory.read_word(object+44)) {
    case 0:return climb_rail(memory,object);
    case 1:return cross_rail(memory,object);
    case 2:return update_basic_object(memory,object,10,{});
    default:throw std::runtime_error("Unknown fuseball mode");
    }
}
}
