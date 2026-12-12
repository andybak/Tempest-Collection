#include "elapsed_motion.h"
#include "tanker.h"
#include "integer_operations.h"
#include "object_lists.h"
#include "random_table.h"
#include "web_geometry.h"
#include "enemy_generation.h"
#include "fuseball.h"
#include "game_effects.h"
#include "scoring.h"
#include "sound_effects.h"
#include "collision.h"
#include <stdexcept>

namespace tempest2000 {
ConditionCodes create_tanker_with_shape(GameMemory& memory,uint32_t shape,uint16_t contents,ConditionCodes incoming) {
    auto flags=compare_word(memory.read_word(address::spawn_capacity),2,incoming.extend);
    if(signed_less(flags))return moved_word(0xffff,flags.extend);
    memory.write_word(address::spawn_capacity,subtract_word(memory.read_word(address::spawn_capacity),3).value);
    const auto object=memory.read_long(address::free_objects);
    memory.write_long(object,shape);memory.write_word(object+12,190);memory.write_word(object+14,0);
    const auto random=random_scaled(memory,uint16_t(memory.read_word(0xc990)-2));
    memory.write_word(object+16,uint16_t(random.value+1));memory.write_long(object+30,0);
    memory.write_word(object+34,1);memory.write_word(object+40,128);memory.write_word(object+42,1);
    memory.write_word(object+44,contents);memory.write_word(object+52,1);memory.write_word(object+54,5);
    flags=place_on_web(memory,object).flags;flags=insert_object(memory,object,flags);
    memory.write_word(object+34,subtract_word(0,memory.read_word(object+34)).value);
    const auto depth=add_word(memory.read_word(object+12),300);memory.write_word(object+12,depth.value);
    return moved_word(0,depth.flags.extend);
}
ConditionCodes create_tanker(GameMemory& memory,TankerContents contents,ConditionCodes incoming) {
    if(contents>TankerContents::pulsars)throw std::runtime_error("Unknown tanker contents");
    const auto kind=uint16_t(contents);
    const uint32_t shapes[]={uint32_t(-2),uint32_t(-6),uint32_t(-8)};
    const auto shape=memory.read_word(0xe414)?shapes[kind]:memory.read_long(0xcb18+kind*4);
    return create_tanker_with_shape(memory,shape,kind,incoming);
}
ConditionCodes maybe_super_flipper(GameMemory& memory,GameAddress object,uint16_t direction,ConditionCodes incoming) {
    auto flags=moved_word(memory.read_word(0xe852),incoming.extend);if(flags.zero)return flags;
    auto random=random_byte(memory,0);flags=compare_word(uint16_t(random.value),memory.read_word(0xe9c8),random.flags.extend);
    if(!flags.negative)return flags;
    memory.write_word(object+44,2);memory.write_word(object+26,0xffff);
    random=random_byte(memory,0);auto steps=uint16_t((random.value&3)+1);
    if(direction)steps=subtract_word(0,steps).value;
    memory.write_word(object+48,steps);memory.write_long(object,uint32_t(-21));
    random=random_byte(memory,0);flags=compare_word(uint16_t(random.value),memory.read_word(0xe9ca),random.flags.extend);
    if(!flags.negative)return flags;
    memory.write_word(object+44,3);memory.write_word(object+46,0x0404);memory.write_long(object,uint32_t(-22));
    return moved_long(uint32_t(-22),flags.extend);
}
ConditionCodes release_tanker_contents(GameMemory& memory,GameAddress object,TankerContents contents) {
    auto child=memory.read_long(address::free_objects);
    switch(contents) {
    case TankerContents::flippers:
        spawn_flipper(memory,child,object,{});begin_flipper_turn(memory,child,true);
        maybe_super_flipper(memory,child,0,{});memory.write_word(child+38,0xffff);
        child=memory.read_long(address::free_objects);
        spawn_flipper(memory,child,object,{});begin_flipper_turn(memory,child,false);
        maybe_super_flipper(memory,child,1,{});memory.write_word(child+38,0xffff);
        break;
    case TankerContents::fuseballs:
        memory.write_word(object+16,add_word(memory.read_word(object+16),1).value);
        spawn_fuseball(memory,child,object,{});begin_fuseball_crossing(memory,child,true,{});
        memory.write_word(object+16,subtract_word(memory.read_word(object+16),1).value);
        child=memory.read_long(address::free_objects);
        spawn_fuseball(memory,child,object,{});begin_fuseball_crossing(memory,child,false,{});
        break;
    case TankerContents::pulsars: {
        spawn_flipper(memory,child,object,{});begin_flipper_turn(memory,child,true);
        const auto shape=memory.read_word(0xe414)?uint32_t(-5):memory.read_long(0xc996+12);
        memory.write_long(child,shape);memory.write_word(child+26,0xffff);
        memory.write_word(child+40,255);memory.write_word(child+38,0xfffe);
        child=memory.read_long(address::free_objects);
        spawn_flipper(memory,child,object,{});begin_flipper_turn(memory,child,false);
        memory.write_long(child,shape);memory.write_word(child+26,0xffff);
        memory.write_word(child+40,255);memory.write_word(child+38,0xfffe);
        break;
    }
    default:throw std::runtime_error("Unknown tanker contents");
    }
    return begin_tanker_death(memory,object);
}
ConditionCodes open_tanker(GameMemory& memory,GameAddress object,ConditionCodes incoming) {
    auto flags=award_score(memory,1,incoming);
    memory.write_word(0xea0c,17);memory.write_word(0xea0e,3);memory.write_long(0xea12,60);
    flags=play_selected_effect(memory,flags,object);
    memory.write_word(0xea0c,17);memory.write_word(0xea0e,3);memory.write_long(0xea12,61);
    play_selected_effect(memory,flags,object);
    return release_tanker_contents(memory,object,static_cast<TankerContents>(memory.read_word(object+44)));
}
ConditionCodes update_tanker(GameMemory& memory,GameAddress object,ConditionCodes incoming) {
    auto flags=collide(memory,object,CollisionEntry::normal,0,incoming).flags;
    if(!flags.zero)return open_tanker(memory,object,flags);
    const auto depth=subtract_at_rate(memory,object,object+12,memory.read_long(0x7f5e));
    memory.write_long(object+12,depth.value);flags=compare_word(memory.read_word(object+12),30,depth.flags.extend);
    if(signed_greater(flags))return flags;
    memory.write_word(object+12,30);memory.write_word(object+14,0);
    return open_tanker(memory,object,flags);
}
}
