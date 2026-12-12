#pragma once
#include "game_memory.h"

namespace tempest2000 {

class StartupDevices {
public:
    virtual ~StartupDevices() = default;
    virtual uint16_t read_video_config() = 0;
    virtual void write_word(GameAddress reg,uint16_t value) = 0;
    virtual void write_long(GameAddress reg,uint32_t value) = 0;
};

void configure_input_timer(GameMemory&,StartupDevices&);
void initialize_cartridge_hardware(GameMemory&,StartupDevices&);

} // namespace tempest2000
