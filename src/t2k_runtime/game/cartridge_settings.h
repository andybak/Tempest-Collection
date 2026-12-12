#pragma once
#include "game_memory.h"

namespace tempest2000 {

// A Jaguar cartridge save has 64 addressable 16-bit words.
class CartridgeEeprom {
public:
    virtual ~CartridgeEeprom() = default;
    virtual uint16_t read(unsigned address) = 0;
    virtual void write(unsigned address, uint16_t value) = 0;
    virtual void finish_write() {}
};

void apply_region_settings(GameMemory& memory);
void save_cartridge_settings(GameMemory& memory, CartridgeEeprom& device);
void load_cartridge_settings(GameMemory& memory, CartridgeEeprom& device);

} // namespace tempest2000
