#include "player_placement.h"
#include "integer_operations.h"
#include "web_geometry.h"
#include "vector_transform.h"
#include <bit>

namespace tempest2000 {
namespace {
constexpr GameAddress lane_vertices = 0xcab0, web_color = 0xcb34;
constexpr GameAddress web_object = 0xcac8, claw_polygons = 0xdb40;
constexpr GameAddress span = 0xdb6e, span_y = 0xdb72;
constexpr GameAddress connected_web = 0xdb3e, web_lane_count = 0xc990;
constexpr GameAddress web_orientations = 0xc98c, system_flags_address = 0x80b0;
constexpr GameAddress which_player = 0xea84, reversed_controls = 0xea6c;
constexpr GameAddress rotary_accumulators = 0xea6e, demo_mode = 0xe9b6;
GameAddress vertex(GameMemory& memory, uint16_t lane_offset, unsigned edge) {
    return memory.read_long(memory.read_long(lane_vertices)
        + int32_t(std::bit_cast<int16_t>(lane_offset)) + edge * 4);
}
}

std::optional<ClawPoseBlend> next_claw_pose(GameMemory& m,GameAddress claw,GameAddress shape,bool wire,bool reverse) {
    if(!claw)return {};
    const auto position=m.read_long(claw+16);
    const unsigned step=wire?0x1000:0x2000;
    const unsigned fraction=position&(step-1);
    if(!fraction)return {};
    const unsigned count=0x10000/step,frame=(position&0xffff)/step,next=(frame+1)%count;
    const auto model=[&](unsigned n){
        if(wire)return m.read_long(claw_polygons+4*(n<8?7-n:n-8));
        const bool second=m.read_word(claw+40)==(m.read_word(0xe99e)?0x8f:95);
        return m.read_long(0x8110d2+4*(n+(second?8:0)));
    };
    if(shape!=model(frame))return {};
    auto angle=m.read_word(claw+28);
    double dx=0,dy=0;
    if(next==0){
        unsigned lane=(position>>16)+1;
        if(lane>=m.read_word(web_lane_count)){
            if(!m.read_word(connected_web))return {};
            lane=0;
        }
        const auto target=query_web(m,claw,WebQuery::coordinates_only,uint16_t(lane));
        dx=double(int16_t(target.words[4]))*65536-int32_t(m.read_long(claw+4));
        dy=double(int16_t(target.words[5]))*65536-int32_t(m.read_long(claw+8));
        // Preserve any rotation offset applied on top of the lane orientation.
        const auto angles=m.read_long(web_orientations);
        angle+=m.read_word(angles+2*lane)-m.read_word(angles+2*(position>>16));
    }
    if(reverse){angle=uint16_t(0-angle);dx=-dx;}
    const auto target=model(next);
    const auto vertices=wire?m.read_long(target+36):target+4+16*m.read_long(target);
    return ClawPoseBlend{vertices,double(fraction)/step,sample_rotation_sine(m,angle),
        sample_rotation_sine(m,angle+64),dx,dy,wire && next<8?-1:1,wire && (frame<8)!=(next<8)};
}

ConditionCodes select_claw_polygon(GameMemory& memory, GameAddress object) {
    const auto position = memory.read_long(object + 16);
    const auto phase = uint16_t(position >> 10);
    auto index = uint16_t(phase & 0x1c);
    const auto scale = phase & 0x20 ? 1u : 0xffffffffu;
    if (!(phase & 0x20)) index = uint16_t(0x1c - index);
    const auto polygon = memory.read_long(claw_polygons + index);
    memory.write_long(object, polygon);
    const auto lane = memory.read_word(object + 16);
    const auto angle = memory.read_word(memory.read_long(web_orientations)
        + int32_t(std::bit_cast<int16_t>(uint16_t(lane << 1))));
    memory.write_word(object + 28, angle);
    memory.write_long(polygon + 4, scale);
    return moved_long(scale, bool(lane & 0x8000));
}

ConditionCodes move_claw_on_web(GameMemory& memory, GameAddress object) {
    const auto old_lane = memory.read_word(object + 16);
    for (unsigned edge = 0; edge < 2; ++edge)
        memory.write_byte(vertex(memory, uint16_t(old_lane << 2), edge) + 2,
                          uint8_t(memory.read_word(web_color)));
    const auto advance = add_long(memory.read_long(object + 16), memory.read_long(object + 20));
    auto position = advance.value;
    bool accept = true;
    if (advance.flags.negative) {
        if (memory.read_word(connected_web))
            position = (uint32_t(uint16_t(memory.read_word(web_lane_count) - 1)) << 16) | (position & 0xffff);
        else accept = false;
    } else if (!signed_less(compare_word(uint16_t(position >> 16), memory.read_word(web_lane_count), false))) {
        if (memory.read_word(connected_web)) position &= 0xffff;
        else accept = false;
    }
    if (accept) memory.write_long(object + 16, position);
    const auto lane = memory.read_word(object + 16);
    for (unsigned edge = 0; edge < 2; ++edge) {
        const auto pointer = vertex(memory, uint16_t(lane << 2), edge);
        memory.write_byte(pointer + 2, memory.read_byte(object + 41));
        memory.write_byte(pointer + 4, uint8_t(memory.read_word(web_object + 40)));
    }
    const auto coordinates = query_web(memory, object, WebQuery::current_lane, 0);
    const auto x = coordinates.words[4], y = coordinates.words[5];
    memory.write_word(span_y, y);
    const auto centered_x = add_word(uint16_t(x << 2), 128).value;
    memory.write_word(span + 2, uint16_t(centered_x << 7));
    memory.write_long(object + 4, uint32_t(x) << 16);
    memory.write_long(object + 8, uint32_t(y) << 16);
    const auto flags = compare_word(memory.read_word(object + 34), 17, bool(centered_x & 0x0200));
    if (flags.zero) return flags;
    return select_claw_polygon(memory, object);
}

ConditionCodes update_claw_movement(GameMemory& memory, GameAddress object, uint32_t buttons) {
    auto* input=memory.read_word(which_player)==1?memory.claw_input:
        (memory.read_word(0xe99e)?memory.second_claw_input:nullptr);
    if(input && !memory.read_word(demo_mode)){
        if(const auto velocity=input->velocity(memory,object)){
            memory.write_long(object+20,uint32_t(*velocity));
            return move_claw_on_web(memory,object);
        }
    }
    const auto directions = (buttons >> 16) & 0xc0;
    if (!directions) {
        memory.write_long(object + 20, 0);
        return move_claw_on_web(memory, object);
    }
    const auto system_flags = memory.read_byte(system_flags_address);
    const auto player = memory.read_word(which_player);
    const bool swap = memory.read_word(reversed_controls) != 0;
    const bool rotary = (player == 1 && (system_flags & 8))
                     || (player == 2 && (system_flags & 16));
    if (rotary && !memory.read_word(demo_mode)) {
        const auto accumulator = rotary_accumulators + (player == 2 ? 4 : 0);
        const auto velocity = memory.read_long(accumulator);
        memory.write_long(object + 20, velocity);
        memory.write_long(accumulator, 0);
        memory.write_long(object + 24, 0);
        if (player == 2 && swap) memory.write_long(object + 20, 0u - velocity);
        return move_claw_on_web(memory, object);
    }
    const auto velocity = memory.read_long(object + 20);
    const auto acceleration = memory.read_long(object + 24);
    const bool right = bool(directions & 0x80) != swap;
    if (right) {
        if (velocity & 0x80000000u) memory.write_long(object + 20, 0);
        else {
            const auto next = add_long(velocity, acceleration).value;
            if (std::bit_cast<int32_t>(next) <= 0x6000) memory.write_long(object + 20, next);
        }
    } else {
        if (std::bit_cast<int32_t>(velocity) > 0) memory.write_long(object + 20, 0);
        else {
            const auto next = subtract_long(velocity, acceleration).value;
            if (std::bit_cast<int32_t>(next) >= -0x6000) memory.write_long(object + 20, next);
        }
    }
    return move_claw_on_web(memory, object);
}
}
