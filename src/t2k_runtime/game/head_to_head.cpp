#include "elapsed_motion.h"
#include "head_to_head.h"
#include "integer_operations.h"
#include "object_lists.h"
#include "random_table.h"
#include "web_geometry.h"
#include "enemy_generation.h"
#include "collision.h"
#include "flipper.h"
#include "sound_effects.h"
#include "player_placement.h"
#include <bit>
#include <stdexcept>
#include <initializer_list>

namespace tempest2000 {
ConditionCodes create_head_to_head_ball(GameMemory& memory,ConditionCodes incoming) {
    const auto object=memory.read_long(address::free_objects);
    const auto lane=random_scaled(memory,memory.read_word(0xc990));
    memory.write_long(object+12,0x6e0000);memory.write_word(object+16,uint16_t(lane.value));
    memory.write_word(object+18,0xffff);memory.write_long(object+30,0);memory.write_word(object+20,0);
    memory.write_word(object+34,1);memory.write_long(object,uint32_t(-18));memory.write_long(object+50,0);
    const auto random=random_byte(memory,0);memory.write_word(object+22,subtract_word(uint16_t(random.value),128).value);
    memory.write_word(object+24,0x0404);memory.write_word(object+48,0);memory.write_word(object+54,34);
    const auto flags=place_on_web(memory,object).flags;return insert_object(memory,object,flags);
}
ConditionCodes create_head_to_head_generator(GameMemory& memory,uint16_t speed,ConditionCodes incoming) {
    const auto object=memory.read_long(address::free_objects);
    memory.write_long(object,uint32_t(-15));memory.write_long(object+12,0x6e0000);
    memory.write_long(object+16,0x30000);memory.write_word(object+20,0);
    const auto random=random_byte(memory,0);memory.write_word(object+22,subtract_word(uint16_t(random.value),128).value);
    memory.write_word(object+24,speed);memory.write_word(object+34,1);memory.write_long(object+50,0);
    memory.write_word(object+54,33);
    const auto flags=place_on_web(memory,object).flags;return insert_object(memory,object,flags);
}
ConditionCodes update_head_to_head_ball(GameMemory& memory,GameAddress object,ConditionCodes incoming) {
    memory.write_word(object+30,word_at_rate(memory,object,object+30,3).value);
    memory.write_word(object+32,word_at_rate(memory,object,object+32,1).value);
    if(!(memory.read_word(object+18)&0x8000))memory.write_word(object+18,subtract_word(memory.read_word(object+18),1).value);
    ConditionCodes flags;
    switch(memory.read_word(object+20)) {
    case 0:flags=start_lane_transfer(memory,object);break;
    case 1:flags=advance_lane_transfer(memory,object);break;
    case 2:memory.write_word(object+20,0);flags=moved_word(0,false);break;
    default:throw std::runtime_error("Unknown head-to-head ball mode");
    }
    flags=collide(memory,object,CollisionEntry::normal,0,flags).flags;
    if(!flags.zero)memory.write_word(object+48,memory.read_word(0xe9a0)&0x8000?0xfffe:2);
    const auto velocity=uint32_t(memory.read_word(object+48))<<16;
    const auto divided=(velocity>>2)|((velocity&0x80000000u)?0xc0000000u:0);
    const auto depth=move_at_rate(memory,object,object+12,divided);memory.write_long(object+12,depth.value);
    flags=compare_word(memory.read_word(object+12),190,depth.flags.extend);
    if(flags.negative) {
        flags=compare_word(memory.read_word(object+12),30,flags.extend);if(!flags.negative)return flags;
    }
    memory.write_word(object+18,30);
    flags=compare_word(memory.read_word(object+12),110,flags.extend);
    auto player=memory.read_long(0xcb08);if(signed_greater(flags))player=memory.read_long(player+56);
    const auto direction=subtract_word(0,memory.read_word(object+48));memory.write_word(object+48,direction.value);
    return hit_head_to_head_player(memory,player,direction.flags);
}
ConditionCodes fire_head_to_head_shot(GameMemory& memory,GameAddress player,uint32_t velocity,ConditionCodes incoming) {
    memory.write_word(0xea0c,1);memory.write_word(0xea0e,1);auto flags=play_selected_effect(memory,incoming,player);
    const auto object=memory.read_long(address::free_objects);
    GameAddress slot=0;bool found=false;
    for(unsigned attempt=0;attempt<16384;++attempt) {
        const auto offset=uint16_t(memory.read_word(0xcaae)&memory.read_word(0xe394));
        slot=0xca6e + int32_t(std::bit_cast<int16_t>(offset));
        if(!memory.read_long(slot)){found=true;break;}
        memory.write_word(0xcaae,add_word(memory.read_word(0xcaae),4).value);
    }
    if(!found)throw std::runtime_error("Original head-to-head bullet-slot search has no free entry");
    const auto cursor=add_word(memory.read_word(0xcaae),4);memory.write_word(0xcaae,cursor.value);
    memory.write_long(slot,object);memory.write_long(object+24,slot);memory.write_long(object,uint32_t(-14));
    for(unsigned offset:{4u,8u,12u,16u})memory.write_long(object+offset,memory.read_long(player+offset));
    memory.write_long(object+28,0);memory.write_word(object+32,0);memory.write_word(object+34,1);
    memory.write_long(object+36,velocity);memory.write_word(object+32,0);memory.write_word(object+52,1);
    memory.write_word(object+54,32);return insert_object(memory,object,moved_word(32,cursor.flags.extend));
}
ConditionCodes update_head_to_head_shot(GameMemory& memory,GameAddress object,ConditionCodes incoming) {
    memory.write_word(object+28,word_at_rate(memory,object,object+28,3).value);
    const auto kill=[&](ConditionCodes flags) {
        memory.write_long(memory.read_long(object+24),0);memory.write_word(object+50,3);return moved_word(3,flags.extend);
    };
    for(unsigned reflection=0;reflection<8;++reflection) {
        const auto velocity=memory.read_long(object+36);
        const auto depth=move_at_rate(memory,object,object+12,velocity);memory.write_long(object+12,depth.value);
        auto shield=memory.read_long(0xcb08);shield=memory.read_long(shield+56);shield=memory.read_long(shield+56);
        ConditionCodes flags;
        bool reflects=false;
        if(!(velocity&0x80000000u)) {
            shield=memory.read_long(shield+56);
            flags=compare_word(memory.read_word(object+12),memory.read_word(shield+12),depth.flags.extend);
            if(!flags.negative) {
                if(memory.read_word(0xe9a4))reflects=true;
                else if(memory.read_word(object+16)==memory.read_word(shield+16)) {
                    if(memory.read_word(shield+34))reflects=true;
                    else {const auto player=memory.read_long(memory.read_long(shield+60)+60);flags=hit_head_to_head_player(memory,player,flags);}
                }
            }
            if(!reflects) {
                flags=compare_word(memory.read_word(object+12),191,flags.extend);return flags.negative?flags:kill(flags);
            }
        } else {
            flags=compare_word(memory.read_word(object+16),memory.read_word(shield+16),depth.flags.extend);
            if(flags.zero) {
                flags=compare_word(memory.read_word(object+12),memory.read_word(shield+12),flags.extend);
                if(flags.negative) {
                    if(memory.read_word(shield+34))reflects=true;
                    else {const auto player=memory.read_long(memory.read_long(shield+60)+60);flags=hit_head_to_head_player(memory,player,flags);}
                }
            }
            if(!reflects) {
                flags=compare_word(memory.read_word(object+12),29,flags.extend);return flags.negative?kill(flags):flags;
            }
        }
        const auto reverse=subtract_long(0,velocity);memory.write_long(object+36,reverse.value);
        memory.write_word(0xea0c,19);memory.write_word(0xea0e,3);play_selected_effect(memory,reverse.flags,object);
        // A reflected shot immediately moves again in the same callback.
    }
    throw std::runtime_error("Head-to-head shot trapped between overlapping shields");
}
ConditionCodes update_head_to_head_claw(GameMemory& memory,GameAddress object,ConditionCodes incoming) {
    auto flags=moved_word(memory.read_word(object+48),incoming.extend);
    if(!flags.zero) {
        const auto shield=memory.read_long(memory.read_long(object+56)+56);memory.write_word(shield+34,0);
        if(memory.read_word(object+48)&0x8000) {
            const auto life=subtract_word(memory.read_word(object+48),1);memory.write_word(object+48,life.value);
            flags=compare_word(life.value,0xffc0,life.flags.extend);if(signed_greater(flags))return flags;
            if(!(memory.read_word(0xe9ae)&0x8000)) {
                const auto hold=add_word(memory.read_word(object+48),1);memory.write_word(object+48,hold.value);return hold.flags;
            }
            memory.write_word(object+48,150);
        }
        const auto life=subtract_word(memory.read_word(object+48),1);memory.write_word(object+48,life.value);flags=life.flags;
    }
    auto buttons=memory.read_long(0x8488);memory.write_word(0xea6c,0);memory.write_word(0xea84,1);
    if(memory.read_word(object+40)==0x8f) {
        memory.write_word(0xea84,2);buttons=memory.read_long(0x848c);memory.write_word(0xea6c,1);
    }
    const auto header=memory.read_long(object);flags=update_claw_movement(memory,object,buttons);
    memory.write_long(object+36,memory.read_long(object));memory.write_long(object,header);
    const auto shield=memory.read_long(memory.read_long(object+56)+56);
    for(unsigned offset:{4u,8u,16u})memory.write_long(shield+offset,memory.read_long(object+offset));
    if(!(buttons&memory.read_long(0x7fc2))) {
        flags=moved_word(memory.read_word(object+48),flags.extend);if(!flags.zero)return flags;
        memory.write_word(shield+34,1);return moved_word(1,flags.extend);
    }
    memory.write_word(shield+34,0);
    auto frames=memory.read_word(0xe37e);uint32_t velocity=0x40000;
    flags=compare_word(memory.read_word(object+40),0x8f,flags.extend);
    if(flags.zero) {velocity=0xfffc0000;const auto shift=add_word(frames,3);frames=shift.value;flags=shift.flags;}
    flags=moved_word(uint16_t(frames&7),flags.extend);if(!flags.zero)return flags;
    flags=moved_word(memory.read_word(0xcac2),flags.extend);if(flags.negative)return flags;
    const auto count=subtract_word(memory.read_word(0xcac2),1);memory.write_word(0xcac2,count.value);
    return fire_head_to_head_shot(memory,object,velocity,count.flags);
}
}
