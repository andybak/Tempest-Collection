#include "cartridge_settings.h"

namespace tempest2000 {
namespace {
constexpr unsigned settings_words = 58;
constexpr GameAddress settings = 0x803e;
constexpr GameAddress saved_copy = 0x18caa;
constexpr GameAddress defaults = 0x819ff0;
constexpr GameAddress system_flags = 0x80b0;
constexpr uint16_t signature = 0x6510;
}

void apply_region_settings(GameMemory& memory) {
    if (memory.read_byte(system_flags) & 0x40)
        memory.write_long(0x7e12, 0x814506);
    memory.write_word(0xea90, 0);
    memory.write_word(0xea92, 0);
    memory.write_byte(system_flags, memory.read_byte(system_flags) & 0xdf);
    if (memory.read_word(0x18d36)) {
        memory.write_word(0xea90, 6);
        memory.write_word(0xea92, 10);
        memory.write_word(0xea94, 40);
        memory.write_word(0xea96, 20);
        memory.write_long(0xea9a, 0x140000);
        memory.write_byte(system_flags, memory.read_byte(system_flags) | 0x20);
    }
}

void save_cartridge_settings(GameMemory& memory, CartridgeEeprom& device) {
    device.write(63, signature);
    uint16_t sum = 0;
    for (unsigned i = 0; i < settings_words; ++i) {
        const auto value = memory.read_word(settings + 2*i);
        sum += value;
        const auto shadow = saved_copy + 2*i;
        if (memory.read_word(shadow) != value) {
            memory.write_word(shadow, value);
            device.write(settings_words - 1 - i, value);
        }
    }
    device.write(62, sum);
    device.finish_write();
}

void load_cartridge_settings(GameMemory& memory, CartridgeEeprom& device) {
    if (device.read(63) != signature)
        return;
    const auto expected = device.read(62);
    uint16_t sum = 0;
    for (unsigned i = 0; i < settings_words; ++i) {
        const auto value = device.read(settings_words - 1 - i);
        memory.write_word(settings + 2*i, value);
        memory.write_word(saved_copy + 2*i, value);
        sum += value;
    }
    if (sum == expected)
        return;
    for (unsigned i = 0; i < settings_words; ++i)
        memory.write_word(settings + 2*i, memory.read_word(defaults + 2*i));
    apply_region_settings(memory);
    save_cartridge_settings(memory, device);
}

} // namespace tempest2000
