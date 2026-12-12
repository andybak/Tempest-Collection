#include "tracker_voices.h"
#include <bit>

namespace tempest2000 {
namespace {
constexpr GameAddress voices = 0xf1b800, driver = 0x5ea0;
}

void stop_module_voices(GameMemory& m) {
    m.write_byte(driver+0x27,0);
    for (unsigned i = 0; i < 4; ++i) {
        m.write_long(voices+32*i,0xfffffffc);
        m.write_long(voices+32*i+4,0);
        m.write_word(driver+0x28+2*i,0xffff);
    }
    m.write_long(0xf1b35c,0xffffffff);
}

void publish_tracker_voices(GameMemory& m) {
    for (unsigned i = 0; i < 4; ++i) {
        const auto channel = 0x52ce + 52*i;
        const auto command = 0x509e + 8*i;
        const auto gain = driver+4*i;
        const auto voice = voices+32*i;
        const auto period = m.read_word(channel+24);
        if (period) {
            const auto offset = std::bit_cast<int16_t>(uint16_t((period-108)*2));
            m.write_long(voice+12,m.read_word(0x5852+offset));
        }
        m.write_word(gain+2,m.read_word(channel+26)>>1);
        m.write_long(voice+4,m.read_long(gain));

        const auto start = m.read_long(command);
        if (start & 0x80000000) continue;
        m.write_long(command,0xffffffff);
        m.write_word(gain,0);
        m.write_long(voice+4,m.read_long(gain));
        m.write_long(voice,0xfffffffc);
        m.write_long(voice+16,start);
        if (!start) continue;
        m.write_long(voice+8,m.read_long(command+4)>>8);
        const auto loop_length = uint32_t(m.read_word(channel+16))<<9;
        m.write_long(voice+20,loop_length);
        const auto loop_start = m.read_long(channel+12);
        if (loop_start != start || loop_length != 512) {
            m.write_long(voice+28,loop_start);
            m.write_word(gain,0x8000);
            m.write_long(voice+4,m.read_long(gain));
        }
        m.write_long(voice+24,0u-m.read_long(voice+12));
        m.write_long(voice+24,0);
        m.write_long(voice,28);
    }
    if (!m.read_word(driver+20)) return;
    const auto ceiling = std::bit_cast<int32_t>(m.read_long(driver+30));
    auto next = std::bit_cast<int32_t>(m.read_long(driver+16) + m.read_word(0x52cc));
    if (next > ceiling) {
        next = ceiling;
        m.write_word(driver+20,0);
    } else if (next < 0) {
        next = 0;
        m.write_word(driver+20,0);
    }
    m.write_word(0x52cc,uint16_t(next));
}
}
