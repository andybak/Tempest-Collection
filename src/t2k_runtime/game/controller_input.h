#pragma once
#include "game_memory.h"
#include "condition_codes.h"
#include <array>
namespace tempest2000 {
class JaguarControllerPort {
public:
    virtual ~JaguarControllerPort() = default;
    virtual uint32_t scan_row(uint16_t select) = 0;
};
enum class JaguarButton : uint8_t {
    Pause, A, Up, Down, Left, Right, B, Star, Seven, Four, One,
    C, Zero, Eight, Five, Two, Option, Hash, Nine, Six, Three
};
struct JaguarPad {
    uint32_t buttons=0;
    void press(JaguarButton button,bool held);
    // The two rotary contacts occupy the left/right pins of the first row.
    bool rotary=false;
    uint8_t rotary_phase=3;
};
class ControllerMatrix : public JaguarControllerPort {
public:
    std::array<JaguarPad,2> pads{};
    uint32_t scan_row(uint16_t select) override;
};
void poll_controller_timer(GameMemory& memory, JaguarControllerPort& port);
struct RotarySample {uint32_t movement;ConditionCodes flags;};
RotarySample increase_rotary_sensitivity(GameMemory&,GameAddress sensitivity,ConditionCodes);
RotarySample decrease_rotary_sensitivity(GameMemory&,GameAddress sensitivity,ConditionCodes);
RotarySample decode_rotary_phase(GameMemory&,GameAddress previous_phase,GameAddress sensitivity,
                                uint32_t raw_input,ConditionCodes);
}
