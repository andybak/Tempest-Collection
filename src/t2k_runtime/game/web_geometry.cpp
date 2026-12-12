#include "web_geometry.h"
#include "integer_operations.h"
#include <bit>
#include <stdexcept>

namespace tempest2000 {
namespace {
constexpr GameAddress web_x = 0xc986, points = 0xc988, orientations = 0xc98c;
constexpr GameAddress lane_count = 0xc990, connected = 0xdb3e;
GameAddress indexed(GameAddress base, uint16_t word_offset) {
    return base + int32_t(std::bit_cast<int16_t>(word_offset));
}
uint16_t halve_signed_word(uint16_t value) {
    return uint16_t((value >> 1) | (value & 0x8000));
}
WebCoordinates coordinates(GameMemory& memory, uint16_t lane) {
    auto table = indexed(memory.read_long(points), uint16_t(lane << 2));
    const auto center = memory.read_word(web_x);
    WebCoordinates result{};
    auto& v = result.words;
    for (unsigned i = 0; i < 4; ++i)
        v[i] = uint16_t(subtract_word(memory.read_word(table + i * 2), i & 1 ? 8 : center).value << 2);
    const auto dx = halve_signed_word(subtract_word(v[2], v[0]).value);
    const auto dy = halve_signed_word(subtract_word(v[3], v[1]).value);
    v[4] = add_word(v[0], dx).value;
    const auto midpoint_y = add_word(v[1], dy);
    v[5] = midpoint_y.value;
    result.flags = midpoint_y.flags;
    return result;
}
}

WebCoordinates query_web(GameMemory& memory, GameAddress object, WebQuery query,
                          uint16_t requested_lane) {
    uint16_t lane = requested_lane;
    bool restore_lane = false;
    switch (query) {
    case WebQuery::current_lane: lane = memory.read_word(object + 16); break;
    case WebQuery::left_lane:
        lane = subtract_word(memory.read_word(object + 16), 1).value;
        if (lane & 0x8000) {
            if (memory.read_word(connected)) lane = add_word(lane, memory.read_word(lane_count)).value;
            else lane = memory.read_word(object + 16);
        }
        restore_lane = true;
        break;
    case WebQuery::right_lane: {
        lane = add_word(memory.read_word(object + 16), 1).value;
        const auto limit = memory.read_word(lane_count);
        if (!signed_greater(compare_word(limit, lane, false))) {
            if (memory.read_word(connected)) lane = subtract_word(lane, limit).value;
            else lane = memory.read_word(object + 16);
        }
        restore_lane = true;
        break;
    }
    case WebQuery::explicit_lane: restore_lane = true; break;
    case WebQuery::coordinates_only: break;
    default: throw std::runtime_error("Unknown original web query");
    }
    auto result = coordinates(memory, lane);
    if (restore_lane) {
        result.words[0] = lane;
        result.flags = moved_word(lane, result.flags.extend);
    }
    return result;
}

WebCoordinates place_on_web(GameMemory& memory, GameAddress object) {
    const auto lane = memory.read_word(object + 16);
    auto result = coordinates(memory, lane);
    memory.write_long(object + 4, uint32_t(result.words[4]) << 16);
    memory.write_long(object + 8, uint32_t(result.words[5]) << 16);
    const auto angle = memory.read_word(indexed(memory.read_long(orientations), uint16_t(lane << 1)));
    memory.write_word(object + 28, angle);
    result.words[4] = result.words[5] = 0; // Low words after SWAP / CLR.
    result.flags = moved_word(angle, bool(lane & 0x8000));
    return result;
}
}
