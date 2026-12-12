#include "controller_input.h"
#include <array>
#include <bit>

namespace tempest2000 {
namespace {
constexpr std::array<std::array<uint16_t,4>,2> row_select{{
    {0x81fe,0x81fd,0x81fb,0x81f7},
    {0x817f,0x81bf,0x81df,0x81ef}
}};
constexpr int rotation[2][4] = {{-4,-8,12,8}, {-8,-12,8,4}};

uint32_t read_row(JaguarControllerPort& port, unsigned player, unsigned row) {
    auto value = port.scan_row(row_select[player][row]);
    if (player == 0) {
        value |= 0xf0fffffc;
    } else {
        value |= 0x0ffffff3;
        const auto buttons = std::rotl(static_cast<uint8_t>(value),2);
        value = (value & 0xffffff00) | buttons;
    }
    return std::rotl(value,rotation[player][row]);
}

void poll_buttons(GameMemory& memory, JaguarControllerPort& port) {
    for (unsigned player = 0; player < 2; ++player) {
        uint32_t released = 0xffffffff;
        for (unsigned row = 0; row < 4; ++row)
            released &= read_row(port,player,row);
        const auto held = ~released;
        const auto old = memory.read_long(0x8488 + 4*player);
        memory.write_long(0x8488 + 4*player,held);
        memory.write_long(0x8494 + 4*player,held & ~old);
    }
}
}

void JaguarPad::press(JaguarButton button,bool held) {
    const auto mask=uint32_t(1)<<static_cast<unsigned>(button);
    if(held)buttons|=mask;
    else buttons&=~mask;
}
uint32_t ControllerMatrix::scan_row(uint16_t select) {
    for(unsigned player=0;player<2;++player){
        for(unsigned row=0;row<4;++row){
            if(select!=row_select[player][row])continue;
            const auto& pad=pads[player];
            // Row zero includes Pause on a separate contact. Each other row
            // has one action contact followed by its four keypad contacts.
            const unsigned base=row?1+5*row:0;
            const unsigned action=row?base:1;
            uint32_t actions=((pad.buttons>>action)&1)<<1;
            if(!row)actions|=pad.buttons&1;
            uint32_t directions=(pad.buttons>>(action+1))&15;
            if(!row && pad.rotary)directions=(directions&3)|((~pad.rotary_phase&3)<<2);
            return ~((actions<<(player*2))|(directions<<(24+player*4)));
        }
    }
    throw std::invalid_argument("Unsupported Jaguar controller row");
}
void poll_controller_timer(GameMemory& memory, JaguarControllerPort& port) {
    if (memory.read_word(0xea78) == 0) {
        poll_buttons(memory,port);
        return;
    }
    const auto count = memory.read_word(0xea76);
    if ((count & 7) == 0)
        poll_buttons(memory,port);
    memory.write_word(0xea76,static_cast<uint16_t>(count+1));
    for (unsigned player = 0; player < 2; ++player) {
        if (!(memory.read_byte(0x80b0) & (8u << player)))
            continue;
        const auto input = read_row(port,player,0) >> 16;
        const auto sample = decode_rotary_phase(memory,0xea68+2*player,
            0xea7a+4*player,input,{});
        const auto accumulator = 0xea6e + 4*player;
        memory.write_long(accumulator,memory.read_long(accumulator) + sample.movement);
    }
}

} // namespace tempest2000
