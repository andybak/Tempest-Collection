#include "camera.h"
#include "integer_operations.h"
#include <bit>
#include <initializer_list>

namespace tempest2000 {
namespace {
constexpr GameAddress camera_x=0xe332, camera_y=0xe336, camera_z=0xe33a;
constexpr GameAddress target_x=0xe33e, target_y=0xe342, target_z=0xe346;
constexpr GameAddress base_z=0xe34a, view=0xe350, views=0x81591e;
constexpr GameAddress first_claw=0xcb08, players=0xe384, roll=0xe386;
constexpr GameAddress roll_speed=0xe38c, jump=0xe85a, head_to_head=0xe99e;
uint16_t half_word(uint16_t value) {return uint16_t((value>>1)|(value&0x8000));}
ConditionCodes compare_long(uint32_t left,uint32_t right,bool extend) {
    auto flags=subtract_long(left,right).flags;flags.extend=extend;return flags;
}
}
ConditionCodes set_camera_targets(GameMemory& memory,bool force_two_players) {
    auto claw=memory.read_long(first_claw);
    auto x=memory.read_word(claw+4),y=memory.read_word(claw+8);
    if(force_two_players || memory.read_word(players)!=1) {
        claw=memory.read_long(claw+56);
        x=add_word(half_word(subtract_word(x,memory.read_word(claw+4)).value),memory.read_word(claw+4)).value;
        y=add_word(half_word(subtract_word(y,memory.read_word(claw+8)).value),memory.read_word(claw+8)).value;
    }
    x=half_word(x);y=half_word(y);
    const auto selected=memory.read_word(view);
    const auto preset=views+int32_t(std::bit_cast<int16_t>(uint16_t(selected<<3)));
    x=add_word(x,memory.read_word(preset)).value;
    const auto shifted_y=add_word(y,memory.read_word(preset+2));
    memory.write_word(target_z,memory.read_word(preset+4));
    memory.write_long(base_z,memory.read_long(target_z));
    const auto final_x=selected==1 ? memory.read_word(preset) : x;
    const auto final_y=selected==1 ? memory.read_word(preset+2) : shifted_y.value;
    memory.write_word(target_x,final_x);memory.write_word(target_y,final_y);
    return moved_word(final_y,shifted_y.flags.extend);
}
ConditionCodes move_camera(GameMemory& memory) {
    const auto rolled=add_word(memory.read_word(roll),memory.read_word(roll_speed));
    auto flags=rolled.flags;
    memory.write_word(roll,rolled.value);
    for(const auto axis : {camera_x,camera_y}) {
        const auto current=memory.read_long(axis),target=memory.read_long(axis+12);
        if(current==target) continue;
        auto speed=memory.read_long(jump) ? 0x8000u : 0x4000u;
        // Retail uses BPL on the subtraction N flag, not a signed BGE.
        if(subtract_long(target,current).flags.negative) speed=0u-speed;
        const auto moved=add_long(current,speed);
        memory.write_long(axis,moved.value);flags=moved.flags;
    }
    auto depth=memory.read_long(target_z);
    if(memory.read_word(head_to_head)) {
        const auto adjusted=subtract_long(depth,0x100000);depth=adjusted.value;flags=adjusted.flags;
    }
    const auto current=memory.read_long(camera_z);
    if(current==depth) return compare_long(current,depth,flags.extend);
    const auto speed=subtract_long(depth,current).flags.negative ? 0xffff8000u : 0x8000u;
    const auto moved=add_long(current,speed);memory.write_long(camera_z,moved.value);
    return moved.flags;
}
ConditionCodes straighten_camera_roll(GameMemory& memory,ConditionCodes incoming) {
    auto angle=uint16_t(memory.read_word(roll)&0xfe);
    if(!angle) return moved_word(0,incoming.extend);
    if(angle>=0x80) angle=add_word(angle,4).value;
    const auto corrected=subtract_word(angle,2);
    memory.write_word(roll,corrected.value);
    return moved_word(corrected.value,corrected.flags.extend);
}
}
