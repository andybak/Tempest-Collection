#include "wave_generation.h"
#include "integer_operations.h"
#include "object_lists.h"
#include "enemy_generation.h"
#include "tanker.h"
#include "fuseball.h"
#include "spiker.h"
#include "pulsar.h"
#include "mirror.h"
#include "enemy_droid.h"
#include "scoring.h"
#include <stdexcept>

namespace tempest2000 {
namespace {
constexpr GameAddress wave_entries=0x18bea,duration=0x18be8,timer=0x8474;
}
ConditionCodes initialize_wave(GameMemory& memory,GameAddress data,ConditionCodes incoming) {
    auto destination=wave_entries;
    memory.write_word(destination,0xffff);destination+=2;
    memory.write_word(duration,memory.read_word(data));data+=2;
    auto period=memory.read_word(data);data+=2;
    memory.write_word(destination,period);destination+=2;
    memory.write_word(destination,memory.read_word(data));destination+=2;data+=2;
    memory.write_word(destination,uint16_t(period>>1));destination+=2;
    while(true) {
        const auto marker=memory.read_word(data);data+=2;
        if(marker&0x8000) {
            // The retail sentinel goes in the next type slot. Other bytes
            // in that final record are deliberately retained.
            memory.write_word(destination+4,marker);break;
        }
        memory.write_word(destination,marker);destination+=2;
        period=memory.read_word(data);data+=2;
        memory.write_word(destination,period);destination+=2;
        memory.write_word(destination,memory.read_word(data));destination+=2;data+=2;
        memory.write_word(destination,uint16_t(period>>1));destination+=2;
    }
    memory.write_word(timer,0);return moved_word(0,bool(period&1));
}
ConditionCodes create_wave_enemy(GameMemory& memory,uint16_t kind,ConditionCodes incoming) {
    switch(kind) {
    case 0:return create_flipper(memory,incoming);
    case 1:return create_tanker(memory,TankerContents::flippers,incoming);
    case 2:return create_spiker(memory,incoming);
    case 3:return create_fuseball(memory,incoming);
    case 4:return create_pulsar(memory,incoming);
    case 5:return create_tanker(memory,TankerContents::fuseballs,incoming);
    case 6:return create_tanker(memory,TankerContents::pulsars,incoming);
    case 7:return create_flipper_variant(memory,FlipperVariant::super_two,incoming);
    case 8:return create_mirror(memory,incoming);
    case 9:return create_enemy_droid(memory,incoming);
    case 10:return create_flipper_variant(memory,FlipperVariant::beast,incoming);
    case 11:return create_flipper_variant(memory,FlipperVariant::super_three,incoming);
    default:throw std::runtime_error("Unknown wave factory selector");
    }
}
ConditionCodes launch_wave_entry(GameMemory& memory,GameAddress entry,uint16_t kind,ConditionCodes incoming) {
    auto flags=incoming;
    if(!memory.read_word(0xe852) && signed_greater(compare_word(kind,6,flags.extend))) {
        memory.write_word(entry+2,0x7fff);memory.write_word(entry+6,0x7fff);
        return moved_word(0x7fff,flags.extend);
    }
    flags=compare_word(memory.read_word(0xe858),memory.read_word(address::spawn_capacity),flags.extend);
    if(!flags.negative)return flags; // Original BPL, rather than overflow-corrected BGE.
    memory.write_word(entry+6,memory.read_word(entry+2));
    create_wave_enemy(memory,kind,moved_long(0,false));
    // Factory failure flags are not consumed here: the original decrements
    // duration after every permitted launch attempt, successful or otherwise.
    const auto remaining=subtract_word(memory.read_word(duration),1);memory.write_word(duration,remaining.value);
    if(!remaining.flags.negative)return remaining.flags;
    memory.write_word(timer,0xffff);return moved_word(0xffff,remaining.flags.extend);
}
ConditionCodes update_wave_generation(GameMemory& memory,ConditionCodes incoming) {
    auto flags=moved_word(memory.read_word(timer),incoming.extend);if(flags.negative)return flags;
    if(memory.read_word(0xdff2)&0x8000) {
        flags=award_extra_life(memory,flags);memory.write_word(0xdff2,0);
    }
    auto entry=wave_entries;
    auto remaining=subtract_word(memory.read_word(entry+6),1);memory.write_word(entry+6,remaining.value);flags=remaining.flags;
    if(flags.negative)flags=launch_wave_entry(memory,entry,memory.read_word(entry+4),flags);
    while(true) {
        entry+=8;
        const auto kind=memory.read_word(entry+4);flags=moved_word(kind,flags.extend);
        if(flags.negative)return flags;
        remaining=subtract_word(memory.read_word(entry+6),1);memory.write_word(entry+6,remaining.value);flags=remaining.flags;
        if(flags.negative)flags=launch_wave_entry(memory,entry,kind,flags);
    }
}
}
