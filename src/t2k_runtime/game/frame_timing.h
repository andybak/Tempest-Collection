#pragma once
#include "game_memory.h"
#include "condition_codes.h"
namespace tempest2000 {
struct MusicTickRequest {bool requested;ConditionCodes flags;};
// Original Frame gate before NT_VBL; a true request requires the native audio
// driver. This helper does not replace that call with a successful no-op.
MusicTickRequest advance_frame_music_gate(GameMemory&,ConditionCodes);
}
