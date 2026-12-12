#include "elapsed_motion.h"
#include "powerups.h"
#include "integer_operations.h"
#include "object_lists.h"
#include "player_collision.h"
#include "game_effects.h"
#include "scoring.h"
#include "sound_effects.h"
#include "random_table.h"
#include "friendly_droid.h"
#include "world_update.h"
#include <stdexcept>
#include <bit>

namespace tempest2000 {
ConditionCodes create_picture_effect(GameMemory& memory,GameAddress picture,uint32_t source,uint32_t dimensions,ConditionCodes incoming) {
    auto flags=moved_word(memory.read_word(address::free_object_counter),incoming.extend);if(flags.negative)return flags;
    const auto object=memory.read_long(address::free_objects);
    memory.write_long(object+16,picture);memory.write_long(object+36,source);memory.write_long(object+40,dimensions);
    const auto divide=[](uint32_t v){return (v>>5)|((v&0x80000000u)?0xf8000000u:0);};
    const auto vx=divide(memory.read_long(0xe33e)),vy=divide(memory.read_long(0xe342));
    memory.write_long(object+4,0);memory.write_long(object+8,0);memory.write_word(object+12,210);
    memory.write_long(object+20,vx);memory.write_long(object+24,vy);memory.write_long(object,memory.read_long(0xca50));
    memory.write_word(object+34,15);memory.write_word(object+46,150);memory.write_word(object+54,35);memory.write_word(object+52,0);
    return insert_object(memory,object,moved_word(0,bool(memory.read_long(0xe342)&16)));
}
ConditionCodes increment_powerup(GameMemory& memory,ConditionCodes incoming) {
    const auto flags=compare_word(memory.read_word(0xe41e),7,incoming.extend);if(flags.zero)return flags;
    const auto next=add_word(memory.read_word(0xe41e),1);memory.write_word(0xe41e,next.value);return next.flags;
}
ConditionCodes enable_particle_laser(GameMemory& memory,ConditionCodes incoming) {
    memory.write_word(0xe41a,1);const auto player=memory.read_long(0xcb08);
    auto speed=memory.read_word(0x18d36)?0x56666u:0x48000u;memory.write_word(player+48,0x0202);
    bool extend=incoming.extend;
    if(memory.read_word(0xea1e)){extend=bool(speed&1);speed>>=1;memory.write_word(player+48,0x0404);}
    memory.write_long(0xe870,speed);return moved_long(speed,extend);
}
ConditionCodes enable_jump(GameMemory& memory,ConditionCodes incoming) {
    memory.write_word(0xe41c,1);return moved_word(1,incoming.extend);
}
ConditionCodes add_powerup_droid(GameMemory& memory,bool check_existing,ConditionCodes incoming) {
    if(check_existing && (memory.read_word(0xea22)&0x8000))return surprise_powerup(memory,moved_word(memory.read_word(0xea22),incoming.extend));
    memory.write_word(0xe394,0x3c);const auto slots=add_word(memory.read_word(0xe396),8);memory.write_word(0xe396,slots.value);
    return create_friendly_droid(memory,false,slots.flags);
}
ConditionCodes award_powerup_points(GameMemory& memory,ConditionCodes incoming) {
    const auto flags=create_picture_effect(memory,0x898000,0x540004,0x4100c5,incoming);return award_score(memory,12,flags);
}
ConditionCodes skip_current_web(GameMemory& memory,ConditionCodes incoming) {
    auto flags=set_message(memory,0x814266,0,0x8000,moved_long(0,false));memory.write_word(0xeaa2,1);
    flags=award_score(memory,13,flags);flags=create_picture_effect(memory,0x820000,0x6e0089,0x2a00b2,flags);
    return begin_web_departure(memory,flags);
}
ConditionCodes surprise_powerup(GameMemory& memory,ConditionCodes incoming) {
    auto flags=moved_word(memory.read_word(0xdff2),incoming.extend);if(!flags.zero)return award_powerup_points(memory,flags);
    const auto random=random_byte(memory,0);flags=compare_word(uint16_t(random.value),8,random.flags.extend);
    if(signed_greater(flags))return award_powerup_points(memory,flags);
    memory.write_word(0xca6a,1);memory.write_word(0xe9c6,1);
    // This is an executed fallthrough into douttah in the retail bytes,
    // regardless of the neighboring comment describing a cheat-only entry.
    return skip_current_web(memory,moved_word(1,flags.extend));
}
ConditionCodes activate_powerup_zapper(GameMemory& memory,ConditionCodes incoming,GameAddress player) {
    if(!player)player=memory.read_long(0xcb08);
    auto flags=moved_word(memory.read_word(0xe8c4),incoming.extend);
    if(!flags.negative){const auto next=subtract_word(memory.read_word(0xe8c4),1);memory.write_word(0xe8c4,next.value);flags=next.flags;}
    flags=create_picture_effect(memory,0x820000,0x6e0089,0x2a00b2,flags);
    for(unsigned i=0;i<2;++i){memory.write_word(0xea0c,21);memory.write_word(0xea0e,90);flags=play_selected_effect(memory,flags,player);}
    memory.write_word(0xca6a,1);flags=moved_word(memory.read_word(0xca68),flags.extend);if(!flags.negative)return flags;
    memory.write_word(0xca68,0);return moved_word(0,flags.extend);
}
ConditionCodes start_yes_audio(GameMemory& memory,ConditionCodes incoming,GameAddress player) {
    release_managed_loops(memory);
    if(!player)player=memory.read_long(0xcb08);
    memory.write_word(0xea0c,23);memory.write_word(0xea0e,101);auto flags=play_selected_effect(memory,incoming,player);
    memory.write_word(0xea26,memory.read_word(0xea2a));memory.write_word(0xea0e,101);flags=play_selected_effect(memory,flags,player);
    const auto handle=memory.read_word(0xea2a);memory.write_word(0xea28,handle);return moved_word(handle,flags.extend);
}
ConditionCodes update_powerup(GameMemory& memory,GameAddress object,ConditionCodes incoming) {
    auto flags=moved_word(memory.read_word(object+48),incoming.extend);
    if(!flags.negative){const auto size=subtract_word(memory.read_word(object+48),4);memory.write_word(object+48,size.value);return size.flags;}
    flags=compare_word(memory.read_word(object+44),10,flags.extend);
    if(!flags.zero) {
        const auto age=add_word(memory.read_word(object+44),5);memory.write_word(object+44,age.value);
        flags=compare_word(age.value,255,age.flags.extend);if(signed_less(flags))return flags;
        memory.write_word(object+50,1);return moved_word(1,flags.extend);
    }
    const auto player=check_player_collision(memory,object,true,flags);flags=player.flags;
    bool collect=false;
    if(flags.zero) {
        const auto gap=subtract_word(memory.read_word(object+12),memory.read_word(player.player+12));flags=gap.flags;
        collect=!flags.negative && !signed_greater(compare_word(gap.value,32,flags.extend));
    }
    if(!collect) {
        const auto depth=subtract_at_rate(memory,object,object+12,0x18000);memory.write_long(object+12,depth.value);
        flags=compare_word(uint16_t(depth.value>>16),30,depth.flags.extend);
        return signed_less(flags)?begin_ring_explosion(memory,object,flags):flags;
    }
    memory.write_word(0xea0c,9);memory.write_word(0xea0e,3);memory.write_long(0xea12,428);flags=play_selected_effect(memory,flags,player.player);
    const auto wave=memory.read_word(0x8474);
    if(wave!=0xfffe && memory.read_word(0xea22)==1) {
        memory.write_word(0xea22,0xffff);memory.write_word(object+44,11);
        flags=set_message(memory,0x814238,0,0x8000,moved_long(0,false));return add_powerup_droid(memory,false,flags);
    }
    if(wave==0xfffe) {
        if(!memory.read_word(0xea22)) {
            memory.write_word(object+44,11);flags=set_message(memory,0x814272,0,0x8000,moved_long(0,false));
            flags=stop_warp_audio(memory,false,flags);flags=start_yes_audio(memory,flags,player.player);
            memory.write_word(0xea22,1);return moved_word(1,flags.extend);
        }
        memory.write_word(0xe41e,1);
    }
    auto kind=memory.read_word(0xe41e);
    if(kind==4 && (memory.read_word(0xea22)&0x8000)) {
        memory.write_word(0xe41e,add_word(kind,1).value);kind=add_word(kind,1).value;
    }
    if(kind>=8)throw std::runtime_error("Unknown power-up action selector");
    GameAddress text;
    if(kind==5) {
        auto count=memory.read_word(0xe8c4);if(count&0x8000)count=0;
        const auto index=uint16_t(count<<2);
        text=memory.read_long(0x8142be + int32_t(std::bit_cast<int16_t>(index)));memory.write_word(0xe9ce,1);
    } else text=memory.read_long(0x8141e8+kind*4);
    flags=set_message(memory,text,0,0x8000,moved_long(0,false));
    flags=moved_word(uint16_t(kind<<2),false);
    switch(kind) {
    case 0:flags=enable_particle_laser(memory,flags);break;
    case 1:case 3:case 6:case 7:flags=surprise_powerup(memory,flags);break;
    case 2:flags=enable_jump(memory,flags);break;
    case 4:flags=add_powerup_droid(memory,true,flags);break;
    case 5:flags=activate_powerup_zapper(memory,flags,player.player);break;
    }
    memory.write_word(object+44,11);return increment_powerup(memory,moved_word(11,flags.extend));
}
}
