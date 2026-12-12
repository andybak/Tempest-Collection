#pragma once
#include "game_memory.h"
#include "condition_codes.h"
namespace tempest2000 {
struct MusicVolumeResult {uint32_t volume;ConditionCodes flags;};
MusicVolumeResult change_music_volume(GameMemory&,uint32_t value,uint16_t channel,bool absolute,ConditionCodes);
ConditionCodes hold_music_volume(GameMemory&,ConditionCodes);
ConditionCodes start_music_fade(GameMemory&,bool upward,ConditionCodes);
}
