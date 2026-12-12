#include "elapsed_motion.h"
#include "bonus_gate.h"
#include "integer_operations.h"
#include "object_lists.h"
#include "random_table.h"
#include "game_effects.h"
#include "sound_effects.h"
#include "scoring.h"
#include <stdexcept>

namespace tempest2000 {
ConditionCodes apply_bonus_gate_effect(GameMemory& memory,uint16_t type,ConditionCodes incoming,uint32_t preserved_input) {
    switch(type) {
    case 0:return incoming; // Actual rrts selector.
    case 1:memory.write_long(0x7d00,0xfff80000);return moved_long(0xfff80000,incoming.extend);
    case 2:memory.write_long(0x7d00,0x80000);return moved_long(0x80000,incoming.extend);
    case 3: {
        memory.write_long(0xea4a,add_long(memory.read_long(0xea4a),5).value);
        memory.write_word(0xea4e,uint16_t(memory.read_word(0xea4e)^1));
        const auto velocity=memory.read_long(0x7d34);
        const auto increase=(velocity>>3)|((velocity&0x80000000u)?0xe0000000u:0);
        const auto next=add_long(velocity,increase);memory.write_long(0x7d34,next.value);
        auto flags=moved_word(memory.read_word(0xe8c0),next.flags.extend);
        if(flags.zero)flags=set_message(memory,0x81465b,0,0x8000,moved_long(0,flags.extend));
        // MOVE.L restores the caller's value and sets N/Z; this is not MOVEM.
        return moved_long(preserved_input,flags.extend);
    }
    case 4:
        memory.write_long(0xe400,0x806086);memory.write_long(0xe326,0x806016);
        memory.write_word(0xe3c8,150);memory.write_long(0xe3d0,0);memory.write_long(0x7fd4,0xf80000);
        return moved_long(0xf80000,incoming.extend);
    default:throw std::runtime_error("Unknown bonus gate effect selector");
    }
}
ConditionCodes update_bonus_gate(GameMemory& memory,GameAddress object,ConditionCodes incoming) {
    memory.write_word(object+28,word_at_rate(memory,object,object+28,1).value);
    const auto depth=subtract_at_rate(memory,object,object+12,memory.read_long(0x7d34));memory.write_long(object+12,depth.value);
    auto flags=compare_word(uint16_t(depth.value>>16),2,depth.flags.extend);if(signed_greater(flags))return flags;
    const auto distance=[&](GameAddress view,GameAddress coordinate) {
        auto gap=subtract_word(memory.read_word(view),memory.read_word(coordinate));
        if(gap.flags.negative)gap=subtract_word(0,gap.value);return gap;
    };
    const auto dx=distance(0xe332,object+4);flags=compare_word(dx.value,8,dx.flags.extend);
    bool missed=!flags.negative;uint16_t combined=0;
    if(!missed) {
        const auto dy=distance(0xe336,object+8);flags=compare_word(dy.value,8,dy.flags.extend);missed=!flags.negative;
        if(!missed)combined=add_word(dx.value,dy.value).value;
    }
    if(missed) {
        memory.write_word(0xea44,0);memory.write_long(0xe400,0x806086);memory.write_long(0xe326,0x806034);
        memory.write_word(0xe3c8,150);memory.write_word(0xe3d0,1);memory.write_long(0x7fd4,0xf80000);
    } else {
        const auto random=random_byte(memory,0);
        const uint16_t displacement=random.value&1?32:0xffe0;
        const auto type=memory.read_word(object+42);
        flags=apply_bonus_gate_effect(memory,type,moved_word(uint16_t(type<<2),false));
        const auto sample=add_word(memory.read_word(0xea4e),26);
        memory.write_word(0xea0c,sample.value);memory.write_long(0xea12,memory.read_long(0xea4a));memory.write_word(0xea0e,100);
        flags=play_selected_effect(memory,flags,object);
        memory.write_long(0xea12,memory.read_long(0xea4a));memory.write_word(0xea0e,100);flags=play_selected_effect(memory,flags,object);
        if(memory.read_word(0xe8c0)) {
            memory.write_long(0x7fd4,0x1c0000);
            const auto turn=add_word(memory.read_word(0xe8c2),1);memory.write_word(0xe8c2,turn.value);
            const auto angle=subtract_word(uint16_t(turn.value&7),3);memory.write_word(0xe3d0,angle.value);
            const auto score=add_word(uint16_t(combined>>2),4);
            flags=award_score(memory,score.value,score.flags);
        } else {
            const auto child=memory.read_long(address::free_objects);
            memory.write_long(child+4,memory.read_long(object+4));
            memory.write_word(child+4,add_word(memory.read_word(child+4),displacement).value);
            memory.write_long(child+8,memory.read_long(object+8));memory.write_long(child+12,memory.read_long(object+12));
            memory.write_word(child+50,0);const auto ahead=add_word(memory.read_word(child+12),255);memory.write_word(child+12,ahead.value);
            flags=insert_object(memory,child,ahead.flags);
            auto band=uint16_t(combined>>2);if(band>2)band=2;
            const auto kind=add_word(subtract_word(0,band).value,2);
            flags=convert_scored_bonus(memory,child,kind.value,kind.flags);
        }
    }
    memory.write_word(object+50,1);memory.write_word(object+54,0);return moved_word(0,flags.extend);
}
}
