#pragma once
#include "cartridge_boot.h"
#include "cartridge_settings.h"

namespace tempest2000 {
void apply_fire_buttons(GameMemory&);
void initialize_cartridge_assets(GameMemory&,StartupDevices&,CartridgeEeprom&);
void refresh_score_tables(GameMemory&);
void refresh_key_table(GameMemory&);
void reset_level_selection(GameMemory&);
void begin_title_reset(GameMemory&);
enum class TitleResetRoute { WaitForRelease, ConfirmErase, VersionScreen, Options };
TitleResetRoute resume_title_reset(GameMemory&);
}
