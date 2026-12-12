#pragma once
#include "game_memory.h"
#include "condition_codes.h"
namespace tempest2000 {
ConditionCodes create_picture_effect(GameMemory&,GameAddress picture,uint32_t source,uint32_t dimensions,ConditionCodes);
ConditionCodes increment_powerup(GameMemory&,ConditionCodes);
ConditionCodes enable_particle_laser(GameMemory&,ConditionCodes);
ConditionCodes enable_jump(GameMemory&,ConditionCodes);
ConditionCodes add_powerup_droid(GameMemory&,bool check_existing,ConditionCodes);
ConditionCodes award_powerup_points(GameMemory&,ConditionCodes);
ConditionCodes skip_current_web(GameMemory&,ConditionCodes);
ConditionCodes surprise_powerup(GameMemory&,ConditionCodes);
ConditionCodes activate_powerup_zapper(GameMemory&,ConditionCodes,GameAddress player=0);
ConditionCodes start_yes_audio(GameMemory&,ConditionCodes,GameAddress player=0);
ConditionCodes update_powerup(GameMemory&,GameAddress object,ConditionCodes);
}
