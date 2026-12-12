#pragma once
#include "game_memory.h"
#include "condition_codes.h"
namespace tempest2000 {
ConditionCodes set_message(GameMemory&,GameAddress text,uint32_t x_velocity,uint32_t y_velocity,ConditionCodes);
ConditionCodes update_message(GameMemory&,ConditionCodes);
ConditionCodes clear_superzapper(GameMemory&,ConditionCodes);
ConditionCodes start_death_scream(GameMemory&,ConditionCodes,GameAddress emitter=0);
ConditionCodes play_large_explosion(GameMemory&,ConditionCodes,GameAddress emitter=0);
ConditionCodes hit_player(GameMemory&,GameAddress player,ConditionCodes);
ConditionCodes defer_death_conversion(GameMemory&,GameAddress object,ConditionCodes);
ConditionCodes randomize_death_phase(GameMemory&,GameAddress object);
ConditionCodes begin_sphere_death(GameMemory&,GameAddress object);
ConditionCodes begin_enemy_death(GameMemory&,GameAddress object);
ConditionCodes begin_ring_explosion(GameMemory&,GameAddress object,ConditionCodes);
ConditionCodes begin_vector_explosion(GameMemory&,GameAddress object);
ConditionCodes begin_pixel_explosion(GameMemory&,GameAddress object,uint32_t source,uint32_t dimensions,
                                    uint32_t velocity,uint32_t expansion,ConditionCodes);
ConditionCodes convert_death_effect(GameMemory&,GameAddress object);
ConditionCodes update_enemy_shot(GameMemory&,GameAddress object);
ConditionCodes apply_shot_player_hit(GameMemory&,GameAddress shot,GameAddress player,ConditionCodes);
ConditionCodes update_pulsar_spark(GameMemory&,GameAddress object,ConditionCodes incoming = {});
ConditionCodes begin_tanker_death(GameMemory&,GameAddress object);
ConditionCodes award_enemy_bonus(GameMemory&,GameAddress object,ConditionCodes);
ConditionCodes convert_scored_bonus(GameMemory&,GameAddress object,uint16_t kind,ConditionCodes);
}
