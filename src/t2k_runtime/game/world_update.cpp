#include "elapsed_motion.h"
#include "world_update.h"
#include "integer_operations.h"
#include "object_lists.h"
#include "basic_object_updates.h"
#include "game_effects.h"
#include "sound_effects.h"
#include "player_initialization.h"
#include <bit>
#include <stdexcept>

namespace tempest2000 {
ConditionCodes update_warp_audio(GameMemory& memory,bool upward,ConditionCodes incoming) {
    const auto player=memory.read_long(0xcb08);
    if(player && player<=GameMemory::ram_size-16){
        const float depth=int32_t(memory.read_long(player+12))/65536.f;
        position_warp_effect(memory,memory.read_word(0xea26),-1,depth,false);
        position_warp_effect(memory,memory.read_word(0xea28),1,depth,false);
    }
    if(!upward) {
        change_sound_effect(memory,8,memory.read_word(0xea26),0,0xffff);
        return change_sound_effect(memory,8,memory.read_word(0xea28),0,0xfffe).flags;
    }
    memory.write_long(0xea2c,add_long(memory.read_long(0xea2c),1).value);
    const auto index=uint16_t((memory.read_word(0xe33a)<<2)&255);
    const auto sine=uint16_t(int16_t(std::bit_cast<int8_t>(memory.read_byte(0x815a46+index))));
    const auto delta=uint16_t((sine>>3)|((sine&0x8000)?0xe000:0));
    const auto limit=uint16_t(memory.read_byte(0x80a9));
    const auto first=add_word(memory.read_word(0xea5e),delta);
    auto commands=compare_word(limit,first.value,first.flags.extend).negative?8u:12u;
    const auto a=change_sound_effect(memory,commands,memory.read_word(0xea26),delta,1);
    memory.write_word(0xea5e,uint16_t(a.volume));
    const auto inverse=subtract_word(0,delta);
    const auto second=add_word(memory.read_word(0xea60),inverse.value);
    commands=compare_word(limit,second.value,second.flags.extend).negative?8u:12u;
    const auto b=change_sound_effect(memory,commands,memory.read_word(0xea28),inverse.value,1);
    memory.write_word(0xea60,uint16_t(b.volume));return moved_word(uint16_t(b.volume),b.flags.extend);
}
ConditionCodes flush_sound_effects(GameMemory& memory,bool clear_running_flag,ConditionCodes incoming) {
    if(clear_running_flag)memory.write_word(0xea48,0);
    auto flags=incoming;
    if(memory.effects.enabled){
        // Retail fills each physical channel with a silent sample to evict it.
        memory.effects.stop_all();
        memory.write_word(0xea0c,29);memory.write_word(0xea0e,0);
        memory.write_word(0xea10,0);memory.write_long(0xea12,0);memory.write_word(0xea2a,0);
        return moved_long(0,false);
    }
    for(unsigned i=0;i<6;++i) {
        memory.write_word(0xea0e,300);memory.write_word(0xea0c,29);flags=play_selected_effect(memory,flags);
    }
    return flags;
}
ConditionCodes update_departing_claw(GameMemory& memory,GameAddress object,ConditionCodes incoming) {
    update_warp_audio(memory,true,incoming);
    const auto depth=move_at_rate(memory,object,object+12,memory.read_long(0xcac8+20));memory.write_long(object+12,depth.value);
    memory.write_long(0xe398,depth.value);
    auto flags=compare_word(uint16_t(depth.value>>16),190,depth.flags.extend);
    if(signed_less(flags))return update_secondary_claw(memory,object);
    flags=clear_superzapper(memory,flags);flags=set_living_claw_callbacks(memory,19,flags);
    memory.write_long(0xe398,0);return moved_long(0,flags.extend);
}
ConditionCodes update_travelling_claw(GameMemory& memory,GameAddress object,ConditionCodes incoming) {
    if(memory.read_word(object+34)!=2) {
        memory.write_word(object+34,2);memory.write_word(object+36,0);memory.write_word(object+38,0xffff);
        memory.write_word(object+44,3);memory.write_word(object+40,uint16_t(memory.read_word(object+40)|8));
    }
    const auto travel_speed=memory.read_long(0xcac8+20);
    if(!memory.motion)memory.write_long(object+12,add_long(memory.read_long(object+12),travel_speed).value);
    memory.write_word(object+28,word_at_rate(memory,object,object+28,4).value);
    const auto spacing=subtract_word(memory.read_word(object+36),0x40);memory.write_word(object+36,spacing.value);
    update_warp_audio(memory,true,spacing.flags);
    const auto combined_speed=memory.read_long(0xe398)+(memory.motion?travel_speed:0);
    const auto depth=move_at_rate(memory,object,object+12,combined_speed);memory.write_long(object+12,depth.value);
    auto flags=compare_word(uint16_t(depth.value>>16),2000,depth.flags.extend);if(signed_less(flags))return flags;
    const auto distance=memory.read_long(0xcac8+24);memory.write_word(0xcac8+34,1);
    memory.write_long(0xdff8,subtract_long(0,memory.read_long(0xdff8)).value);
    memory.write_long(0xe33a,subtract_long(memory.read_long(0xe33a),distance).value);
    memory.write_long(0xe33a,subtract_long(memory.read_long(0xe33a),distance).value);
    memory.write_long(0xe33e,0);memory.write_long(0xe342,0);
    memory.write_word(0x83ee,add_word(memory.read_word(0x83ee),1).value);
    memory.write_word(0xaa2a,add_word(memory.read_word(0xaa2a),1).value);
    memory.write_long(0xe362,0x8093d0);memory.write_long(0xdffc,0xffffffff);memory.write_word(0xea44,0);
    memory.write_long(0xe326,0x80e5aa);
    flags=stop_warp_audio(memory,true,flags);flags=flush_sound_effects(memory,true,flags);
    for(unsigned i=0;i<2;++i) {
        memory.write_word(0xea0c,9);memory.write_word(0xea0e,400);flags=play_selected_effect(memory,flags);
        memory.write_word(i?0xea28:0xea26,memory.read_word(0xea2a));
    }
    memory.write_word(0xea32,80);memory.write_long(0xea34,500);
    const auto pitch=memory.read_long(0xea2c);
    memory.write_long(0xea2c,(pitch&0xffff0000u)|uint16_t(pitch<<2));
    return set_living_claw_callbacks(memory,0xffff,moved_word(0xffff,bool(pitch&0x4000u)));
}
ConditionCodes set_living_claw_callbacks(GameMemory& memory,uint16_t type,ConditionCodes incoming) {
    memory.write_word(0xe3be,memory.read_word(0xe38e));
    auto player=memory.read_long(0xcb08);auto flags=incoming;
    // The retail loop decrements the low word of plc; zero entities is not a
    // valid initialization state and would walk past the player chain.
    const auto count=memory.read_word(0xe38e);if(!count || count>2)throw std::runtime_error("Invalid living-claw count");
    for(unsigned i=0;i<count;++i) {
        flags=moved_word(memory.read_word(player+54),flags.extend);
        if(!flags.negative)memory.write_word(player+54,type);
        player=memory.read_long(player+56);
        const auto left=subtract_word(memory.read_word(0xe3be),1);memory.write_word(0xe3be,left.value);flags=left.flags;
    }
    return flags;
}
ConditionCodes start_warp_audio(GameMemory& memory,ConditionCodes incoming) {
    release_managed_loops(memory);
    memory.write_word(0xea0c,0);memory.write_word(0xea0e,100);
    const auto pitch=memory.read_long(0xea2c);memory.write_long(0xea12,pitch);
    const auto volume=memory.read_byte(0x80a9);memory.write_word(0xea5e,volume);memory.write_word(0xea60,volume);
    auto flags=play_selected_effect(memory,moved_word(volume,incoming.extend));
    memory.write_word(0xea26,memory.read_word(0xea2a));memory.write_word(0xea0c,2);memory.write_word(0xea0e,100);
    memory.write_long(0xea12,pitch<<1);flags=play_selected_effect(memory,moved_long(pitch<<1,bool(pitch&0x80000000u)));
    memory.write_word(0xea28,memory.read_word(0xea2a));
    const auto player=memory.read_long(0xcb08);
    const float depth=player && player<=GameMemory::ram_size-16 ? int32_t(memory.read_long(player+12))/65536.f : 30.f;
    position_warp_effect(memory,memory.read_word(0xea26),-1,depth,true);
    position_warp_effect(memory,memory.read_word(0xea28),1,depth,true);
    memory.write_word(0xea48,1);return moved_word(1,flags.extend);
}
ConditionCodes begin_web_departure(GameMemory& memory,ConditionCodes incoming) {
    memory.write_word(0x8474,0xfffe);if(memory.read_word(0xea22)&0x8000)memory.write_word(0xea22,0);
    memory.write_word(0xca6a,0);auto flags=clear_superzapper(memory,incoming);
    memory.write_long(0xe326,0x80d474);memory.write_word(0xe8d0,0);
    flags=set_living_claw_callbacks(memory,18,flags);
    memory.write_long(0xcac8+20,0);memory.write_long(0xcac8+24,0);memory.write_long(0xea2c,10);
    flags=start_warp_audio(memory,flags);
    flags=compare_word(memory.read_word(0x83ee),3,flags.extend);if(signed_less(flags))return flags;
    flags=compare_word(memory.read_word(0x83ee),15,flags.extend);if(signed_greater(flags))return flags;
    flags=moved_word(memory.read_word(0xeaa2),flags.extend);if(!flags.zero)return flags;
    flags=set_message(memory,0x814635,0,0x8000,moved_long(0,false));
    memory.write_word(0xe882,250);return moved_word(250,flags.extend);
}
namespace {
ConditionCodes finish_zapper(GameMemory& memory,ConditionCodes incoming) {
    auto flags=moved_word(memory.read_word(0xca6c),incoming.extend);if(flags.zero)return flags;
    if(flags.negative) {
        flags=moved_word(memory.read_word(0xca68),flags.extend);if(!flags.negative)return flags;
    } else memory.write_word(0xca6a,0);
    return clear_superzapper(memory,flags);
}
}
ConditionCodes update_world_objects(GameMemory& memory,ConditionCodes incoming) {
    memory.write_word(0xe39c,1);
    const auto delay=subtract_byte(memory.read_byte(0xdb38),1);memory.write_byte(0xdb38,delay.value);auto flags=delay.flags;
    bool clear_pulse=false;
    if(flags.negative) {
        memory.write_byte(0xdb38,memory.read_byte(0xdb39));
        const auto pulse=add_word(memory.read_word(0xdb3a),1);memory.write_word(0xdb3a,uint16_t(pulse.value&15));
        flags=moved_word(uint16_t(pulse.value&15),pulse.flags.extend);clear_pulse=flags.zero;
    }
    if(clear_pulse)memory.write_word(0xdb74,0);
    else if(memory.read_word(0xdb3a)==7 && memory.read_word(0xdb74) && !(memory.read_word(0xdb74)&0x8000))memory.write_word(0xdb74,0xffff);
    memory.write_word(0xe39c,2);
    uint16_t furthest=0;uint32_t nearest=500;
    auto object=memory.read_long(address::active_objects);memory.write_word(0xca6c,0);
    if(memory.read_word(0xca6a) && !(memory.read_word(0xe37e)&3))memory.write_word(0xca6c,1);
    while(object!=no_object) {
        flags=moved_word(memory.read_word(object+50),flags.extend);if(flags.negative)return finish_zapper(memory,flags);
        uint16_t type=0;
        if(memory.read_word(object+34)&0x8000) {
            const auto depth=subtract_word(memory.read_word(object+12),2);memory.write_word(object+12,depth.value);
            flags=compare_word(depth.value,190,depth.flags.extend);
            if(!signed_greater(flags)) {
                if(memory.read_word(object+54)==11 && !signed_less(compare_word(uint16_t(memory.read_word(0xdb3a)&15),3,flags.extend)))
                    memory.write_word(object+12,add_word(depth.value,2).value);
                else {
                    memory.write_word(object+34,subtract_word(0,memory.read_word(object+34)).value);
                    const auto raw=memory.read_word(object+54);type=raw&0x8000?0:raw;
                }
            }
        } else {const auto raw=memory.read_word(object+54);type=raw&0x8000?0:raw;}
        if(type>=41)throw std::runtime_error("Invalid world run_vex index");
        const auto next=memory.read_long(object+60);
        const auto enemy=memory.read_word(object+52);
        if(enemy && !(enemy&0x8000)) {
            const auto depth=memory.read_word(object+12);
            if(!signed_less(compare_word(uint16_t(nearest),depth,false)))nearest=(uint32_t(memory.read_word(object+16))<<16)|depth;
            if(!signed_greater(compare_word(furthest,depth,false)))furthest=depth;
        }
        memory.write_word(0xe39c,3);memory.write_long(0xe3a0,memory.read_long(0x80eb72+type*4));memory.write_long(0xe3a4,object);
        flags=moved_word(memory.read_word(0xe382),false);
        if(flags.zero)flags=update_basic_object(memory,object,type,flags);
        object=next;memory.write_word(0xe39c,4);memory.write_long(0xe3a8,object);
    }
    memory.write_long(0xe390,nearest);memory.write_word(0xe39c,5);
    flags=moved_word(memory.read_word(0x8474),flags.extend);if(!flags.negative)return finish_zapper(memory,flags);
    flags=compare_word(memory.read_word(0x8474),0xfffe,flags.extend);if(flags.zero)return flags;
    flags=compare_word(furthest,30,flags.extend);if(signed_greater(flags))return finish_zapper(memory,flags);
    return begin_web_departure(memory,flags);
}
}
