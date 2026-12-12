#pragma once
#include "controller_input.h"

namespace tempest2000 {

// The interrupt calls the tracker synchronously and writes the video and
// interrupt registers in bus order. The host supplies these device operations.
class FrameDevices : public JaguarControllerPort {
public:
    virtual void write_background(uint32_t packed_color) = 0;
    virtual void write_palette(unsigned index, uint16_t value) = 0;
    virtual void write_interrupt_register(GameAddress reg, uint16_t value) = 0;
};

void resume_selected_tune(GameMemory&,FrameDevices&);
void play_module(GameMemory&, FrameDevices&, uint16_t index);
void run_frame_interrupt(GameMemory&, FrameDevices&, uint16_t pending);
// (collection) leave the pause menu at once, as its exit does (sound back, the saved routine resumed): before the
// front end's "paused + Option = back to title", whose Melt-O-Vision must not start paused
void leave_pause(GameMemory&);
void run_frame_interrupt(GameMemory&, FrameDevices&, uint16_t pending,bool game_due);

} // namespace tempest2000
