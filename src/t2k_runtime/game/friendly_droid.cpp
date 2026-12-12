#include "friendly_droid.h"
#include "integer_operations.h"
#include "object_lists.h"
#include "web_geometry.h"
#include "lane_direction.h"
#include "player_controls.h"

namespace tempest2000 {
ConditionCodes prepare_resurrection(GameMemory& memory,GameAddress object,ConditionCodes incoming) {
    memory.write_word(object+36,0xf000);memory.write_word(object+44,2);
    memory.write_word(object+54,17);memory.write_word(object+34,0);
    memory.write_word(object+38,0xffff);memory.write_word(object+52,0);
    return moved_word(0,incoming.extend);
}
ConditionCodes create_friendly_droid(GameMemory& memory,bool check_mode,ConditionCodes incoming) {
    auto flags=incoming;
    if(check_mode) {
        flags=compare_word(memory.read_word(0xe384),2,flags.extend);if(flags.zero)return flags;
        flags=compare_word(memory.read_word(0xe38e),2,flags.extend);if(!flags.zero)return flags;
    }
    const auto object=memory.read_long(address::free_objects);
    const auto count=subtract_word(memory.read_word(address::free_object_counter),1);
    memory.write_word(address::free_object_counter,count.value);
    // Retail decrements ofree here and again in insertobject.
    memory.write_long(object,memory.read_long(0xca54));memory.write_word(object+12,20);
    const auto lane=add_word(memory.read_word(0xc992),2);memory.write_word(object+16,lane.value);
    memory.write_word(object+18,0);memory.write_long(object+20,0);memory.write_long(object+24,0);
    memory.write_long(object+28,0);memory.write_word(object+32,0);memory.write_word(object+34,0);
    memory.write_word(object+40,136);memory.write_word(object+42,0xffff);memory.write_word(object+44,0);
    memory.write_word(object+52,0);memory.write_word(object+46,21);memory.write_word(object+54,17);
    flags=place_on_web(memory,object).flags;flags=prepare_resurrection(memory,object,flags);
    return insert_object(memory,object,flags);
}
ConditionCodes begin_friendly_droid_movement(GameMemory& memory,GameAddress object,bool right) {
    const auto current=query_web(memory,object,WebQuery::current_lane,0);
    const auto next=query_web(memory,object,right?WebQuery::right_lane:WebQuery::left_lane,0);
    const auto dx=subtract_long(uint32_t(next.words[4])<<16,uint32_t(current.words[4])<<16).value;
    const auto dy=subtract_long(uint32_t(next.words[5])<<16,uint32_t(current.words[5])<<16).value;
    const auto divided=[](uint32_t value){return (value>>4)|((value&0x80000000u)?0xf0000000u:0);};
    memory.write_long(object+20,divided(dx));memory.write_long(object+24,divided(dy));
    memory.write_word(object+48,next.words[0]);memory.write_word(object+44,16);
    return moved_word(16,bool(dy&8));
}
ConditionCodes update_friendly_droid(GameMemory& memory,GameAddress object,ConditionCodes incoming) {
    memory.write_word(0xea84,0);
    memory.write_word(object+28,add_word(memory.read_word(object+28),1).value);
    memory.write_word(object+30,add_word(memory.read_word(object+30),2).value);
    const auto yaw=add_word(memory.read_word(object+32),3);memory.write_word(object+32,yaw.value);
    memory.write_word(object+40,memory.read_word(0xe3c0));
    auto flags=compare_word(memory.read_word(0xe38e),2,yaw.flags.extend);
    if(!flags.zero && memory.read_word(0x8474)==0xfffe) {
        memory.write_word(object+50,1);return moved_word(1,flags.extend);
    }
    const auto delay=subtract_byte(memory.read_byte(0x7fb4),1);memory.write_byte(0x7fb4,delay.value);
    flags=delay.flags;
    if(delay.flags.negative) {
        memory.write_byte(0x7fb4,memory.read_byte(0x7fb5));
        if(!memory.read_word(0xe382) && !(memory.read_word(0xcac4)&0x8000) && memory.read_word(object+34)==1) {
            const auto shots=subtract_word(memory.read_word(0xcac4),1);memory.write_word(0xcac4,shots.value);
            flags=fire_player_shot_with_shape(memory,object,0x80,memory.read_long(0xca58),shots.flags);
        }
    }
    flags=moved_word(memory.read_word(object+44),flags.extend);
    if(flags.zero) {
        const auto direction=choose_lane_direction(memory,object,memory.read_word(0xe390),flags);
        return begin_friendly_droid_movement(memory,object,!direction.flags.zero);
    }
    memory.write_long(object+4,add_long(memory.read_long(object+4),memory.read_long(object+20)).value);
    memory.write_long(object+8,add_long(memory.read_long(object+8),memory.read_long(object+24)).value);
    const auto steps=subtract_word(memory.read_word(object+44),1);memory.write_word(object+44,steps.value);
    flags=compare_word(steps.value,8,steps.flags.extend);if(!flags.zero)return flags;
    const auto lane=memory.read_word(object+48);memory.write_word(object+16,lane);return moved_word(lane,flags.extend);
}
}
