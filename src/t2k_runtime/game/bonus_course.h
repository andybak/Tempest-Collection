#pragma once
#include "scene_transitions.h"
#include "frame_interrupt.h"
namespace tempest2000 {
enum class BonusPhase { Course, Victory, Fading, Finished };
struct BonusCourse {
    uint32_t saved_camera_depth=0;
    BonusPhase phase=BonusPhase::Course;
    bool tunnel=false;
    MeltovisionRun fade{};
};
void sample_bonus_steering(GameMemory&);
void position_gate_camera(GameMemory&);
bool bonus_motion_picture(const GameMemory&);
void draw_bonus_motion_picture(GameMemory&,uint32_t ring_fraction);
BonusCourse start_bonus_course(GameMemory&);
void update_tunnel_course(GameMemory&);
void update_gate_course(GameMemory&,FrameDevices&);
void advance_bonus_course(GameMemory&,CartridgeEeprom&,BonusCourse&);
}
