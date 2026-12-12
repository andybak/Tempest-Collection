#include "lane_direction.h"
#include "integer_operations.h"
namespace tempest2000 {
LaneDirection choose_lane_direction(GameMemory& memory,GameAddress object,uint16_t target,ConditionCodes incoming) {
    const auto current=memory.read_word(object+16);
    if(current==target && memory.read_word(0xe9b6))
        return {0xffff,moved_word(0xffff,incoming.extend)};
    auto difference=subtract_word(current,target);
    uint16_t result;
    if(!memory.read_word(0xdb3e)) result=signed_greater(difference.flags) ? 0 : 1;
    else {
        const auto lanes=memory.read_word(0xc990);
        const auto halfway=uint16_t((lanes>>1)|(lanes&0x8000));
        if(signed_greater(difference.flags)) {
            difference=subtract_word(difference.value,halfway);
            result=signed_less(difference.flags) ? 0 : 1;
        } else {
            difference=subtract_word(0,difference.value);
            difference=subtract_word(difference.value,halfway);
            result=signed_less(difference.flags) ? 1 : 0;
        }
    }
    return {result,moved_word(result,difference.flags.extend)};
}
}
