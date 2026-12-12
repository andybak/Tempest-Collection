#include "player_controls.h"
#include "integer_operations.h"
#include "object_lists.h"
#include "player_placement.h"
#include "lane_direction.h"
#include "sound_effects.h"
#include <bit>
#include <initializer_list>
#include <stdexcept>

namespace tempest2000 {
namespace {
constexpr GameAddress pad=0x8488,fire_mask=0x7fc2,jump_mask=0x7fbe;
constexpr GameAddress shot_slots=0xca6e,shot_cursor=0xcaae,slot_mask=0xe394;
constexpr GameAddress shots=0xcac2,jump=0xe85a;
}
ConditionCodes fire_player_shot(GameMemory& memory,GameAddress player,uint16_t owner,ConditionCodes incoming) {
    return fire_player_shot_with_shape(memory,player,owner,memory.read_long(0xcb0c),incoming);
}
ConditionCodes fire_player_shot_with_shape(GameMemory& memory,GameAddress player,uint16_t owner,uint32_t shape,ConditionCodes incoming) {
    const auto object=memory.read_long(address::free_objects);
    GameAddress slot=0;bool found=false;
    for(unsigned attempt=0;attempt<16384;++attempt) {
        const auto offset=uint16_t(memory.read_word(shot_cursor)&memory.read_word(slot_mask));
        slot=shot_slots+int32_t(std::bit_cast<int16_t>(offset));
        if(!memory.read_long(slot)) {found=true;break;}
        memory.write_word(shot_cursor,add_word(memory.read_word(shot_cursor),4).value);
    }
    if(!found) throw std::runtime_error("Original bullet-slot search has no free entry");
    memory.write_word(shot_cursor,add_word(memory.read_word(shot_cursor),4).value);
    memory.write_long(slot,object);memory.write_long(object+24,slot);
    memory.write_long(object,shape);
    for(unsigned offset : {4u,8u,12u,16u}) memory.write_long(object+offset,memory.read_long(player+offset));
    memory.write_long(object+28,0);memory.write_word(object+32,0);memory.write_word(object+34,1);
    memory.write_word(object+40,0x88);memory.write_word(object+42,1);memory.write_word(object+32,owner);
    memory.write_long(object+52,1);
    auto flags=incoming;
    if(!memory.read_word(0xe414)) {
        memory.write_word(0xea0c,1);flags=play_selected_effect(memory,flags,player);
    } else {
        const bool laser=memory.read_word(0xe41a)!=0;
        memory.write_long(object,uint32_t(-9));memory.write_word(object+34,5);
        memory.write_long(object+42,0x10000);
        memory.write_long(object+36,owner?0xb60000:0xb6000a);
        memory.write_long(object+46,owner?0x90009:0x70007);
        memory.write_long(object+20,0x10000);
        if(laser) memory.write_word(object+34,10);
        memory.write_word(0xea0c,laser?11:5);memory.write_word(0xea0e,1);
        flags=play_selected_effect(memory,flags,player);
    }
    return insert_object(memory,object,flags);
}
ConditionCodes update_primary_controls(GameMemory& memory,GameAddress player,ConditionCodes incoming) {
    auto flags=incoming;
    if(memory.timed_player!=player && (memory.read_long(fire_mask)&memory.read_long(pad))) {
        const auto delay=subtract_byte(memory.read_byte(player+48),1);memory.write_byte(player+48,delay.value);
        if(delay.flags.negative) {
            memory.write_byte(player+48,memory.read_byte(player+49));
            if(!(memory.read_word(shots)&0x8000) && !memory.read_word(0xe382)) {
                memory.write_word(shots,subtract_word(memory.read_word(shots),1).value);
                flags=fire_player_shot(memory,player,0,flags);
            }
        }
    }
    if(memory.timed_player!=player && memory.read_word(0xe852)) {
        const auto velocity=memory.read_long(jump);
        bool check_jump=velocity==0;
        if(velocity) {
            const auto depth=add_long(memory.read_long(player+12),velocity);memory.write_long(player+12,depth.value);
            const auto camera=add_long(subtract_long(depth.value,0x1e0000).value,memory.read_long(0xe34a)).value;
            memory.write_long(0xe33a,camera);memory.write_long(0xe346,camera);
            memory.write_long(jump,add_long(velocity,0xc11).value);
            if(!(velocity&0x80000000u) && !signed_less(compare_word(memory.read_word(player+12),30,false))) {
                memory.write_word(player+12,30);memory.write_word(player+14,0);memory.write_long(jump,0);
                memory.write_long(0xe33a,memory.read_long(0xe33a)&0xfffc0000u);
                memory.write_long(0xe346,memory.read_long(0xe346)&0xfffc0000u);
                check_jump=true;
            }
        }
        if(check_jump && memory.read_word(0x8474)!=0xfffe && memory.read_word(0xe41c)
            && (memory.read_long(jump_mask)&memory.read_long(pad))) {
            memory.write_long(jump,0xfffe0000);memory.write_word(0xea0c,6);
            flags=play_selected_effect(memory,flags,player);
        }
    }
    if(memory.timed_player==player)return flags;
    return update_claw_movement(memory,player,memory.read_long(pad));
}
ConditionCodes update_player_one(GameMemory& memory,GameAddress player,ConditionCodes incoming) {
    memory.write_word(0xea84,1);
    if(!memory.read_word(0xe9b6)) return update_primary_controls(memory,player,incoming);
    const auto original=memory.read_long(pad);
    const auto direction=choose_lane_direction(memory,player,memory.read_word(0xe390),incoming);
    auto buttons=memory.read_long(fire_mask);
    if(direction.flags.negative) memory.write_long(player+20,0);
    else buttons|=direction.flags.zero?0x00400000:0x00800000;
    memory.write_long(pad,buttons);
    const auto flags=update_primary_controls(memory,player,direction.flags);
    memory.write_long(pad,original);return moved_long(original,flags.extend);
}
ConditionCodes update_player_two(GameMemory& memory,GameAddress player,ConditionCodes incoming) {
    memory.write_word(0xea84,2);
    if(memory.read_long(pad+4)&memory.read_long(fire_mask)) {
        const auto delay=subtract_byte(memory.read_byte(player+48),1);memory.write_byte(player+48,delay.value);
        if(delay.flags.negative) {
            memory.write_byte(player+48,memory.read_byte(player+49));
            if(!(memory.read_word(shots+2)&0x8000)) {
                memory.write_word(shots+2,subtract_word(memory.read_word(shots+2),1).value);
                fire_player_shot(memory,player,0x80,incoming);
            }
        }
    }
    return update_claw_movement(memory,player,memory.read_long(pad+4));
}
}
