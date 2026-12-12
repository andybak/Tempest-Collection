#pragma once
#include "condition_codes.h"
#include <cstdint>

namespace tempest2000 {
template<class T> struct IntegerResult { T value; ConditionCodes flags; };

inline constexpr IntegerResult<uint16_t> add_word(uint16_t left, uint16_t right) {
    const auto wide = uint32_t(left) + right;
    const auto value = uint16_t(wide);
    const bool carry = wide > 0xffff;
    return {value, {carry, bool(value & 0x8000), value == 0,
        bool((~(left ^ right) & (left ^ value)) & 0x8000), carry}};
}
inline constexpr IntegerResult<uint16_t> subtract_word(uint16_t left, uint16_t right) {
    const auto value = uint16_t(uint32_t(left) - right);
    const bool borrow = left < right;
    return {value, {borrow, bool(value & 0x8000), value == 0,
        bool(((left ^ right) & (left ^ value)) & 0x8000), borrow}};
}
inline constexpr IntegerResult<uint8_t> add_byte(uint8_t left, uint8_t right) {
    const auto wide = unsigned(left) + right;
    const auto value = uint8_t(wide);
    const bool carry = wide > 0xff;
    return {value, {carry, bool(value & 0x80), value == 0,
        bool((~(left ^ right) & (left ^ value)) & 0x80), carry}};
}
inline constexpr IntegerResult<uint8_t> subtract_byte(uint8_t left, uint8_t right) {
    const auto value=uint8_t(unsigned(left)-right);
    const bool borrow=left<right;
    return {value,{borrow,bool(value&0x80),value==0,
        bool(((left^right)&(left^value))&0x80),borrow}};
}
inline constexpr IntegerResult<uint32_t> add_long(uint32_t left, uint32_t right) {
    const auto wide = uint64_t(left) + right;
    const auto value = uint32_t(wide);
    const bool carry = wide > 0xffffffffULL;
    return {value, {carry, bool(value & 0x80000000u), value == 0,
        bool((~(left ^ right) & (left ^ value)) & 0x80000000u), carry}};
}
inline constexpr IntegerResult<uint32_t> subtract_long(uint32_t left, uint32_t right) {
    const auto value = left - right;
    const bool borrow = left < right;
    return {value, {borrow, bool(value & 0x80000000u), value == 0,
        bool(((left ^ right) & (left ^ value)) & 0x80000000u), borrow}};
}
inline constexpr ConditionCodes compare_word(uint16_t left, uint16_t right, bool extend) {
    auto flags = subtract_word(left, right).flags;
    flags.extend = extend;
    return flags;
}
inline constexpr bool signed_less(ConditionCodes flags) { return flags.negative != flags.overflow; }
inline constexpr bool signed_greater(ConditionCodes flags) { return !flags.zero && !signed_less(flags); }
}
