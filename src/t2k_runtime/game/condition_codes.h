#pragma once
#include <cstdint>

namespace tempest2000 {

// Explicit results for original helpers whose callers may consume CCR bits.
// These are semantic return values, not a processor or instruction interpreter.
struct ConditionCodes {
    bool extend = false;
    bool negative = false;
    bool zero = false;
    bool overflow = false;
    bool carry = false;

    static constexpr ConditionCodes from_bits(uint16_t bits) {
        return {bool(bits & 16), bool(bits & 8), bool(bits & 4), bool(bits & 2), bool(bits & 1)};
    }
    constexpr uint16_t bits() const {
        return (extend ? 16 : 0) | (negative ? 8 : 0) | (zero ? 4 : 0)
             | (overflow ? 2 : 0) | (carry ? 1 : 0);
    }
};

inline constexpr ConditionCodes moved_long(uint32_t value, bool extend) {
    return {extend, bool(value & 0x80000000u), value == 0, false, false};
}
inline constexpr ConditionCodes moved_word(uint16_t value, bool extend) {
    return {extend, bool(value & 0x8000), value == 0, false, false};
}
inline constexpr ConditionCodes moved_byte(uint8_t value, bool extend) {
    return {extend, bool(value & 0x80), value == 0, false, false};
}

} // namespace tempest2000
