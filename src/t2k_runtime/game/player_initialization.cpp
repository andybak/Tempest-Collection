#include "elapsed_motion.h"
#include "player_initialization.h"
#include "integer_operations.h"
#include "friendly_droid.h"
#include "head_to_head.h"
#include "basic_object_updates.h"
#include "game_effects.h"
#include <stdexcept>

namespace tempest2000 {
ConditionCodes update_waiting_claw(GameMemory& memory,GameAddress object,ConditionCodes incoming) {
    auto flags=moved_word(memory.read_word(0xea52),incoming.extend);if(!flags.zero)return flags;
    memory.write_word(0xdb76,1);
    const auto lives=subtract_word(memory.read_word(0x7d3c),1);memory.write_word(0x7d3c,lives.value);
    if(!lives.flags.negative) {
        memory.write_word(object+12,30);return prepare_resurrection(memory,object,lives.flags);
    }
    memory.write_word(object+54,0xffff);memory.write_word(object+34,0);
    memory.write_long(0xe326,0x80c52c);memory.write_word(0xe8d0,0);return moved_word(0,lives.flags.extend);
}
ConditionCodes update_exploding_claw(GameMemory& memory,GameAddress object,ConditionCodes incoming) {
    memory.write_word(object+28,word_at_rate(memory,object,object+28,12).value);
    memory.write_word(object+36,word_at_rate(memory,object,object+36,-0x80).value);
    const auto depth=subtract_at_rate(memory,object,object+12,0x4000);memory.write_long(object+12,depth.value);
    const auto flags=compare_word(memory.read_word(object+12),10,depth.flags.extend);if(!signed_less(flags))return flags;
    memory.write_word(object+54,40);memory.write_word(object+34,0);return moved_word(0,flags.extend);
}
ConditionCodes initialize_player_claw(GameMemory& memory,GameAddress object,uint16_t player,ConditionCodes incoming) {
    memory.write_long(object,memory.read_long(0xdb40));memory.write_long(object+4,0);memory.write_long(object+8,0);
    memory.write_long(object+12,0x1e0000);memory.write_long(object+16,memory.read_long(0xc992));
    memory.write_long(object+20,0);memory.write_long(object+24,0x400);memory.write_long(object+28,0);
    memory.write_word(object+32,0);memory.write_word(object+34,0);memory.write_word(object+40,255);memory.write_word(object+42,1);
    memory.write_word(object+48,0x0303);if(memory.read_word(0xea1e))memory.write_word(object+48,0x0606);
    auto flags=compare_word(memory.read_word(0xe384),2,incoming.extend);
    if(!flags.zero)memory.write_word(object+46,16);
    else {
        const auto secondary=add_word(player,14);memory.write_word(object+46,secondary.value);
        flags=compare_word(player,1,secondary.flags.extend);
        if(flags.zero) {
            memory.write_word(object+40,95);const auto lane=add_word(memory.read_word(object+16),2);
            memory.write_word(object+16,lane.value);flags=lane.flags;
        }
    }
    return prepare_resurrection(memory,object,flags);
}
ConditionCodes update_resurrecting_claw(GameMemory& memory,GameAddress object,ConditionCodes incoming) {
    if(memory.read_word(0xe99e)) {
        memory.write_long(object,uint32_t(-12));memory.write_word(object+34,1);memory.write_word(object+54,30);
        auto flags=compare_word(memory.read_word(object+40),0x8f,incoming.extend);if(!flags.zero)return flags;
        if(memory.read_word(0xe9a4)) {
            memory.write_word(object+34,0);memory.write_word(object+54,0);
            const auto shield=memory.read_long(memory.read_long(object+56)+56);memory.write_word(shield+34,0);
        }
        const auto level=uint16_t(memory.read_word(0xaa2a)&15);
        const auto speed=memory.read_word(0x8124a4+level*4),balls=memory.read_word(0x8124a6+level*4);
        if(!(speed&0x8000))flags=create_head_to_head_generator(memory,speed,moved_word(speed,false));
        if(!(balls&0x8000))for(uint32_t i=0;i<=balls;++i)flags=create_head_to_head_ball(memory,flags);
        flags=set_message(memory,0x814189,0,0x8000,moved_long(0,false));
        memory.write_word(0xcac0,16);return moved_word(16,flags.extend);
    }
    memory.write_word(object+34,17);
    const auto scale=add_word(memory.read_word(object+36),0x40);memory.write_word(object+36,scale.value);
    auto flags=scale.flags;
    if(flags.zero) {
        if(memory.read_long(0xcb08)==memory.read_long(object))memory.write_long(0xe85a,0);
        if(memory.read_word(0xe414) && memory.read_word(object+46)!=21)memory.write_word(object+34,16);
        else memory.write_word(object+34,1);
        memory.write_word(object+54,memory.read_word(object+46));memory.write_word(object+52,0xffff);
    }
    return update_secondary_claw(memory,object);
}
ConditionCodes update_secondary_claw(GameMemory& memory,GameAddress object) {
    const auto type=memory.read_word(object+46);
    if(type==17 || type>=41)throw std::runtime_error("Invalid recursive resurrection callback");
    // The original dispatch shifts a valid table index by two before entering
    // the secondary callback; no carry is possible for these indices.
    return update_basic_object(memory,object,type,moved_word(uint16_t(type<<2),false));
}
}
