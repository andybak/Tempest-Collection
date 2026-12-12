#include "enemy_generation.h"
#include "integer_operations.h"
#include "object_lists.h"
#include "web_geometry.h"
#include "collision.h"
#include "random_table.h"
#include <bit>
#include <initializer_list>
#include <stdexcept>

namespace tempest2000 {
namespace {
constexpr GameAddress fire_delay=0x7f68, wave_timer=0x8474, enemy_shots=0xcac6;
constexpr GameAddress capacity=0xcac0, shot_shape=0xcb0c, flipper_shape=0xcb10;
constexpr GameAddress solid_mode=0xe414, flipper_color=0xcb36;
constexpr GameAddress flip_pause=0x7f5c, flip_speed=0x7f5a;
constexpr GameAddress lanes=0xc990, connected=0xdb3e, orientations=0xc98c;
constexpr GameAddress won=0xe9ae, practice=0xe9a4, shot_owner=0xe9a0;
uint32_t fixed(uint16_t word) {return uint32_t(word)<<16;}
uint32_t divide_sixteen(uint32_t value) {return (value>>4)|((value&0x80000000u)?0xf0000000u:0);}
}
ConditionCodes fire_enemy_shot(GameMemory& memory,GameAddress parent,bool bypass_delay,ConditionCodes incoming) {
    auto flags=incoming;
    if(!bypass_delay) {
        const auto delay=subtract_byte(memory.read_byte(fire_delay),1);
        memory.write_byte(fire_delay,delay.value);flags=delay.flags;
        if(!flags.negative) return flags;
        const auto reset=memory.read_byte(fire_delay+1);
        memory.write_byte(fire_delay,reset);
    }
    flags=compare_word(memory.read_word(wave_timer),0xfffe,flags.extend);
    if(flags.zero) return flags;
    flags=moved_word(memory.read_word(enemy_shots),flags.extend);
    if(flags.negative) return flags;
    flags=compare_word(memory.read_word(parent+12),90,flags.extend);
    if(!signed_greater(flags)) return flags;
    const auto child=memory.read_long(address::free_objects);
    memory.write_word(enemy_shots,subtract_word(memory.read_word(enemy_shots),1).value);
    memory.write_word(capacity,subtract_word(memory.read_word(capacity),1).value);
    memory.write_word(child+20,0);
    memory.write_long(child,memory.read_word(solid_mode)?uint32_t(-3):memory.read_long(shot_shape));
    for(unsigned offset : {4u,8u,12u,16u}) memory.write_long(child+offset,memory.read_long(parent+offset));
    memory.write_long(child+28,0);memory.write_word(child+32,0);
    memory.write_word(child+34,1);memory.write_word(child+40,0x48);
    memory.write_word(child+42,0);memory.write_word(child+44,0);
    memory.write_word(child+52,1);memory.write_word(child+54,8);
    return insert_object(memory,child,flags);
}
ConditionCodes spawn_flipper(GameMemory& memory,GameAddress child,GameAddress parent,ConditionCodes incoming) {
    for(unsigned offset : {4u,8u,12u}) memory.write_long(child+offset,memory.read_long(parent+offset));
    memory.write_long(child,memory.read_word(solid_mode)?0xffffffffu:memory.read_long(flipper_shape));
    memory.write_long(child+16,memory.read_long(parent+16));
    memory.write_word(child+28,memory.read_word(parent+28));
    memory.write_long(child+30,0);memory.write_word(child+34,3);
    memory.write_word(child+36,0);memory.write_word(child+40,memory.read_word(flipper_color));
    memory.write_word(child+24,0);memory.write_word(child+26,memory.read_word(flip_pause));
    memory.write_word(child+42,1);memory.write_word(child+44,0);
    memory.write_word(child+52,1);memory.write_word(child+54,2);
    return insert_object(memory,child,incoming);
}
namespace {
ConditionCodes create_base_flipper(GameMemory& memory,ConditionCodes incoming) {
    auto flags=moved_word(memory.read_word(capacity),incoming.extend);
    if(flags.negative) return flags;
    memory.write_word(capacity,subtract_word(memory.read_word(capacity),1).value);
    const auto child=memory.read_long(address::free_objects);
    memory.write_long(child,memory.read_word(solid_mode)?0xffffffffu:memory.read_long(flipper_shape));
    memory.write_word(child+12,190);memory.write_word(child+14,0);
    const auto random=random_scaled(memory,memory.read_word(lanes));
    memory.write_word(child+16,uint16_t(random.value));
    memory.write_long(child+30,0);memory.write_word(child+34,3);
    memory.write_long(child+36,0);memory.write_word(child+40,memory.read_word(flipper_color));
    memory.write_word(child+26,memory.read_word(flip_pause));memory.write_word(child+42,1);
    memory.write_word(child+54,2);memory.write_word(child+24,0);
    memory.write_word(child+44,0);memory.write_word(child+52,1);
    flags=place_on_web(memory,child).flags;
    flags=insert_object(memory,child,flags);
    memory.write_word(child+34,subtract_word(0,memory.read_word(child+34)).value);
    // The final ADD, not the negated draw type, supplies X to CLR D0.
    const auto depth=add_word(memory.read_word(child+12),300);
    memory.write_word(child+12,depth.value);
    return moved_word(0,depth.flags.extend);
}
}
ConditionCodes create_flipper(GameMemory& memory,ConditionCodes incoming) {
    auto flags=incoming;
    bool super_flipper=false;
    if(memory.read_word(0xe852)) {
        const auto random=random_byte(memory,0);
        flags=compare_word(uint16_t(random.value),memory.read_word(0xe9cc),random.flags.extend);
        super_flipper=flags.negative; // Retail BMI, including overflow behavior.
    }
    return create_flipper_variant(memory,super_flipper?FlipperVariant::super_two:FlipperVariant::ordinary,flags);
}
ConditionCodes create_flipper_variant(GameMemory& memory,FlipperVariant variant,ConditionCodes incoming) {
    if(variant>FlipperVariant::beast) throw std::runtime_error("Unknown original flipper variant");
    auto flags=create_base_flipper(memory,incoming);
    if(variant==FlipperVariant::ordinary || flags.negative) return flags;
    const auto child=memory.read_long(address::active_objects);
    memory.write_word(child+44,variant==FlipperVariant::beast?5:variant==FlipperVariant::super_three?3:2);
    if(variant==FlipperVariant::beast) memory.write_word(child+46,2);
    memory.write_word(child+26,0xffff);
    memory.write_long(child,variant==FlipperVariant::beast?uint32_t(-23):variant==FlipperVariant::super_three?uint32_t(-22):uint32_t(-21));
    memory.write_word(child+48,0);
    if(variant==FlipperVariant::super_three) {
        memory.write_word(child+24,2);return moved_word(2,flags.extend);
    }
    return moved_word(0,flags.extend);
}
ConditionCodes begin_flipper_turn(GameMemory& memory,GameAddress object,bool right) {
    const auto old_lane=memory.read_word(object+16);
    const auto last=uint16_t(memory.read_word(lanes)-1);
    if(!memory.read_word(connected)) {
        if(last==0) throw std::runtime_error("Flipper turn has no neighboring lane");
        if(right && old_lane==last) right=false;
        else if(!right && old_lane==0) right=true;
    }
    const auto geometry=query_web(memory,object,WebQuery::current_lane,0);
    const auto destination=right ? (old_lane==last?0:uint16_t(old_lane+1))
                                 : (old_lane==0?last:uint16_t(old_lane-1));
    memory.write_word(object+16,destination);
    const auto angle=memory.read_word(memory.read_long(orientations)
        +int32_t(std::bit_cast<int16_t>(uint16_t(destination<<1))))&0xff;
    memory.write_word(object+22,uint16_t(angle));memory.write_word(object+24,1);
    memory.write_word(object+36,right?uint16_t(-9):9);
    auto speed=memory.read_word(flip_speed);
    bool extend=bool(destination&0x8000);
    if(memory.read_word(object+44)==2) {extend=bool(speed&0x8000);speed=uint16_t(speed<<1);}
    if(!right) {const auto negated=subtract_word(0,speed);speed=negated.value;extend=negated.flags.extend;}
    memory.write_word(object+20,speed);
    const auto x=geometry.words[right?2:0],y=geometry.words[right?3:1];
    memory.write_long(object+4,fixed(x));memory.write_long(object+8,fixed(y));
    return moved_long(fixed(y),extend);
}
namespace {
enum class Turn { stop,left,right };
struct TargetChoice {Turn turn;uint16_t distance;ConditionCodes flags;};
TargetChoice inspect_flipper_target(GameMemory& memory,GameAddress object,GameAddress player) {
    const auto current=memory.read_word(object+16),target=memory.read_word(player+16);
    memory.write_word(object+38,current);
    auto difference=subtract_word(current,target);
    const auto raw=difference.value;
    if(!raw) return {Turn::stop,500,moved_word(500,difference.flags.extend)};
    // MOVE.W of the difference clears V before the original BGT/BLT.
    bool left=!(raw&0x8000);
    if(memory.read_word(connected)) {
        const auto count=memory.read_word(lanes);
        const auto half=uint16_t((count>>1)|(count&0x8000));
        if(left) {
            difference=subtract_word(difference.value,half);
            left=signed_less(difference.flags);
        } else {
            difference=subtract_word(0,difference.value);
            difference=subtract_word(difference.value,half);
            left=!signed_less(difference.flags);
        }
    }
    if(memory.read_word(object+44)==3) left=!left;
    auto flags=moved_word(raw,difference.flags.extend);
    auto distance=raw;
    if(flags.negative) {
        const auto absolute=subtract_word(0,raw);distance=absolute.value;flags=absolute.flags;
    }
    return {left?Turn::left:Turn::right,distance,flags};
}
ConditionCodes execute_choice(GameMemory& memory,GameAddress object,Turn turn,ConditionCodes incoming) {
    if(turn!=Turn::stop) return begin_flipper_turn(memory,object,turn==Turn::right);
    memory.write_word(object+24,2);memory.write_word(object+36,0);
    return moved_word(500,incoming.extend);
}
}
ConditionCodes plan_flipper_turn(GameMemory& memory,GameAddress object,ConditionCodes incoming) {
    auto player=memory.read_long(0xcb08);
    if(memory.read_word(0xe99e)) {
        if(!signed_less(compare_word(memory.read_word(object+12),110,incoming.extend)))
            player=memory.read_long(player+56);
    } else if(memory.read_word(0xe384)==2) {
        TargetChoice first{Turn::stop,500,incoming},second{Turn::stop,500,incoming};
        if(memory.read_word(player+52)) first=inspect_flipper_target(memory,object,player);
        second.flags=first.flags;
        player=memory.read_long(player+56);
        if(memory.read_word(player+52)) second=inspect_flipper_target(memory,object,player);
        const auto comparison=compare_word(second.distance,first.distance,second.flags.extend);
        if(signed_less(comparison)) return execute_choice(memory,object,second.turn,comparison);
        if(signed_greater(comparison)) return execute_choice(memory,object,first.turn,comparison);
        if(second.distance==500) return execute_choice(memory,object,Turn::stop,comparison);
        const auto random=random_byte(memory,0);
        return execute_choice(memory,object,random.value&1?first.turn:second.turn,random.flags);
    }
    const auto selected=inspect_flipper_target(memory,object,player);
    return execute_choice(memory,object,selected.turn,selected.flags);
}
ConditionCodes start_lane_transfer(GameMemory& memory,GameAddress object) {
    const auto current=query_web(memory,object,WebQuery::current_lane,0);
    for(unsigned attempt=0;attempt<2;++attempt) {
        const auto left=bool(memory.read_word(object+22)&0x8000);
        const auto next=query_web(memory,object,left?WebQuery::left_lane:WebQuery::right_lane,0);
        if(current.words[4]==next.words[4] && current.words[5]==next.words[5]) {
            memory.write_word(object+22,subtract_word(0,memory.read_word(object+22)).value);continue;
        }
        memory.write_long(object+36,divide_sixteen(fixed(next.words[4])-fixed(current.words[4])));
        memory.write_long(object+40,divide_sixteen(fixed(next.words[5])-fixed(current.words[5])));
        memory.write_word(object+46,next.words[0]);memory.write_word(object+44,16);
        memory.write_word(object+20,1);
        // Last shift is ASR.L #4 of the Y vector; subsequent MOVEs retain X.
        const auto dy=fixed(next.words[5])-fixed(current.words[5]);
        return moved_word(1,bool(dy&8));
    }
    throw std::runtime_error("Generator has no distinct adjacent lane");
}
ConditionCodes advance_lane_transfer(GameMemory& memory,GameAddress object) {
    const auto delay=subtract_byte(memory.read_byte(object+24),1);
    memory.write_byte(object+24,delay.value);
    if(!delay.flags.negative) return delay.flags;
    memory.write_byte(object+24,memory.read_byte(object+25));
    memory.write_long(object+4,add_long(memory.read_long(object+4),memory.read_long(object+36)).value);
    const auto y=add_long(memory.read_long(object+8),memory.read_long(object+40));
    memory.write_long(object+8,y.value);
    if(memory.read_word(object+44)==8) memory.write_word(object+16,memory.read_word(object+46));
    const auto steps=subtract_word(memory.read_word(object+44),1);
    memory.write_word(object+44,steps.value);
    if(steps.value) return steps.flags;
    memory.write_word(object+20,2);return moved_word(2,steps.flags.extend);
}
ConditionCodes generate_flipper_pair(GameMemory& memory,GameAddress object,ConditionCodes incoming) {
    memory.write_word(object+20,0);
    auto flags=moved_word(memory.read_word(won),incoming.extend);
    if(!flags.negative) return flags;
    flags=compare_word(memory.read_word(capacity),1,flags.extend);
    if(!signed_greater(flags)) return flags;
    memory.write_word(capacity,subtract_word(memory.read_word(capacity),2).value);
    auto child=memory.read_long(address::free_objects);
    spawn_flipper(memory,child,object,flags);place_on_web(memory,child);begin_flipper_turn(memory,child,true);
    memory.write_long(child+44,0x10001);memory.write_word(child+48,3);memory.write_word(child+38,0xffff);
    child=memory.read_long(address::free_objects);
    spawn_flipper(memory,child,object,flags);place_on_web(memory,child);
    memory.write_long(child+44,memory.read_word(practice)?0x10001:0x1ffff);
    memory.write_word(child+48,uint16_t(-3));flags=begin_flipper_turn(memory,child,false);
    memory.write_long(child,uint32_t(-19));memory.write_word(child+38,0xffff);
    return moved_word(0xffff,flags.extend);
}
ConditionCodes update_head_to_head_generator(GameMemory& memory,GameAddress object) {
    memory.write_word(object+28,add_word(memory.read_word(object+28),1).value);
    ConditionCodes flags;
    switch(memory.read_word(object+20)) {
    case 0: flags=start_lane_transfer(memory,object);break;
    case 1: flags=advance_lane_transfer(memory,object);break;
    case 2: flags=generate_flipper_pair(memory,object);break;
    default: throw std::runtime_error("Unknown head-to-head generator mode");
    }
    flags=collide(memory,object,CollisionEntry::normal,0,flags).flags;
    if(flags.zero) return flags;
    flags=moved_word(memory.read_word(practice),flags.extend);if(!flags.zero) return flags;
    flags=moved_word(memory.read_word(shot_owner),flags.extend);
    const auto depth=memory.read_word(object+12);
    if(flags.negative) {
        flags=compare_word(depth,60,flags.extend);if(flags.negative) return flags;
        const auto step=subtract_word(depth,1);memory.write_word(object+12,step.value);return step.flags;
    }
    flags=compare_word(depth,160,flags.extend);if(!flags.negative) return flags;
    const auto step=add_word(depth,1);memory.write_word(object+12,step.value);return step.flags;
}
}
