#include "random_table.h"

namespace tempest2000 {
RandomResult random_byte(GameMemory& memory, uint32_t previous_value) {
    const auto before = memory.read_word(address::random_position);
    const auto position = uint16_t(before + 1);
    memory.write_word(address::random_position, position);
    const auto byte = memory.read_byte(address::random_table + (position & 0xff));
    return {(previous_value & 0xffff0000u) | byte, moved_byte(byte, before == 0xffff)};
}

RandomResult random_scaled(GameMemory& memory, uint16_t upper_bound) {
    const auto byte = random_byte(memory, 0).value;
    const auto product = byte * uint32_t(upper_bound);
    const auto value = product >> 8;
    const bool shifted_out = (product & 0x80) != 0;
    return {value, {shifted_out, false, value == 0, false, shifted_out}};
}
}
