#pragma once
#include "draw_preparation.h"
#include "cartridge_settings.h"
namespace tempest2000 {
DrawPreparation prepare_meltovision_frame(GameMemory&,GameAddress preserved_a1,ConditionCodes);
ConditionCodes advance_meltovision_counter(GameMemory&,ConditionCodes);
struct MeltovisionRun { uint16_t saved_reset; bool finished; };
MeltovisionRun begin_meltovision(GameMemory&);
MeltovisionRun begin_meltovision_without_overlay(GameMemory&);
void resume_meltovision(GameMemory&,CartridgeEeprom&,MeltovisionRun&);
}
