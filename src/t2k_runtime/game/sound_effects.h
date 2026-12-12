#pragma once
#include "game_memory.h"
#include "condition_codes.h"
namespace tempest2000 {
struct SoundEffectResult {uint16_t handle;ConditionCodes flags;};
// Original PLAYFX2: channel allocation and publication into DSP shared RAM.
// DSP command consumption, mixing and host audio are separate work.
SoundEffectResult start_sound_effect(GameMemory&,GameAddress descriptor,uint16_t priority,
                                    uint32_t volume,uint32_t pitch,ConditionCodes);
ConditionCodes play_selected_effect(GameMemory&,ConditionCodes,GameAddress emitter=0);
void release_managed_loops(GameMemory&);
void position_warp_effect(GameMemory&,uint16_t handle,int side,float depth,bool starting);
struct SoundChangeResult {uint16_t channel_offset;uint32_t volume,pitch;ConditionCodes flags;};
SoundChangeResult change_sound_effect(GameMemory&,uint32_t commands,uint16_t handle,
                                       uint32_t volume_delta,uint32_t pitch_delta);
ConditionCodes set_effects_enabled(GameMemory&,bool enabled,ConditionCodes);
ConditionCodes stop_warp_audio(GameMemory&,bool clear_running_flag,ConditionCodes);
}
