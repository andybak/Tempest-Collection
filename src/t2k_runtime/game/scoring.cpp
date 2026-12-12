#include "scoring.h"
#include "integer_operations.h"
#include "object_lists.h"
#include "sound_effects.h"
#include <stdexcept>
#include <bit>

namespace tempest2000 {
namespace {
constexpr GameAddress lives=0x7d3c,last_lives=0xea54,no_extra=0xe8b0;
constexpr GameAddress holiday=0x7fce,score_dirty=0xdb76;
constexpr GameAddress score_pointer=0xc980,score_table=0x813f9c;
constexpr GameAddress head_to_head=0xe99e,beast_mode=0xea1e;
uint32_t divide_thirty_two(uint32_t value) {return (value>>5)|((value&0x80000000u)?0xf8000000u:0);}
}
ConditionCodes award_extra_life(GameMemory& memory,ConditionCodes incoming) {
    memory.write_word(lives,add_word(memory.read_word(lives),1).value);
    const auto total=add_word(memory.read_word(last_lives),1);
    memory.write_word(last_lives,total.value);
    memory.write_word(0xea0c,24);memory.write_word(0xea0e,3);
    auto flags=play_selected_effect(memory,total.flags,memory.read_long(0xcb08));
    flags=moved_word(memory.read_word(no_extra),flags.extend);
    if(!flags.zero) return flags;
    memory.write_word(holiday,50);memory.write_word(score_dirty,1);
    flags=moved_word(memory.read_word(address::free_object_counter),flags.extend);
    if(flags.negative) return flags;
    const auto object=memory.read_long(address::free_objects);
    const auto vx=divide_thirty_two(memory.read_long(0xe33e));
    const auto vy=divide_thirty_two(memory.read_long(0xe342));
    memory.write_long(object+4,0);memory.write_long(object+8,0);
    memory.write_word(object+12,210);memory.write_long(object+20,vx);memory.write_long(object+24,vy);
    memory.write_long(object,memory.read_long(0xca50));
    memory.write_word(object+36,0);memory.write_word(object+38,30);
    memory.write_word(object+42,0xffff);memory.write_word(object+44,4);
    memory.write_word(object+34,2);memory.write_word(object+28,0);
    memory.write_word(object+54,12);memory.write_word(object+52,0);memory.write_word(object+46,150);
    if(memory.read_word(0xe414)) memory.write_word(object+34,7);
    return insert_object(memory,object,flags);
}
ConditionCodes add_score_digits(GameMemory& memory,GameAddress score,uint16_t digit,uint16_t repeat,ConditionCodes incoming) {
    if(digit>7) throw std::runtime_error("Unvalidated score digit index");
    if(memory.read_word(beast_mode)) repeat=repeat?uint16_t(repeat<<1):1;
    auto flags=incoming;
    for(uint32_t iteration=0;iteration<uint32_t(repeat)+1;++iteration) {
        auto position=digit;
        while(true) {
            const auto increment=add_byte(memory.read_byte(score+position),1);
            memory.write_byte(score+position,increment.value);flags=increment.flags;
            // Digits are bytes; CMP.B and BLT use signed byte semantics.
            if(std::bit_cast<int8_t>(increment.value)<10) break;
            memory.write_byte(score+position,0);
            const auto previous=subtract_word(position,1);position=previous.value;flags=previous.flags;
            if(flags.negative) break;
            if(position==3 && (memory.read_byte(score+position)&1)) flags=award_extra_life(memory,flags);
        }
    }
    memory.write_word(score_dirty,1);
    return moved_word(1,flags.extend);
}
ConditionCodes award_score(GameMemory& memory,uint16_t kind,ConditionCodes incoming) {
    const auto h2h=moved_word(memory.read_word(head_to_head),incoming.extend);
    if(!h2h.zero) return h2h;
    if(kind>=14) throw std::runtime_error("Unresolved score table index");
    const auto index=uint16_t(kind<<1);
    return add_score_digits(memory,memory.read_long(score_pointer),memory.read_byte(score_table+index),
        memory.read_byte(score_table+index+1),moved_word(0,false));
}
}
